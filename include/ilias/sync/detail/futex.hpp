// INTERNAL!!
#pragma once

#include <ilias/defines.hpp>
#include <version> // feature_test
#include <cstdint> // std::uint32_t
#include <atomic> // std::atomic
#include <mutex> // std::mutex

ILIAS_NS_BEGIN

namespace sync {

// The native size of the platform futex
#if   defined(_WIN32) && defined(_MSVC_STL_VERSION)
using FutexWord = std::uint8_t;  // Windows, MSVC STL
#elif defined(_WIN32) && defined(_LIBCPP_VERSION)
using FutexWord = std::uint64_t; // Windows, libc++
#else 
using FutexWord = std::uint32_t; // Linux, MacOS, ... （4 bytes）
#endif // _WIN32

// For optimization the size purposes, the std::mutex is too large (almost 40 bytes in linux). 
class FutexMutex final {
public:
    constexpr FutexMutex() = default;
    constexpr FutexMutex(const FutexMutex &) = delete;

    // Keep trival dtor in release
#if !defined(NDEBUG)
    ~FutexMutex() noexcept {
        ILIAS_ASSERT(std::atomic_ref{mState} == Unlocked, "Destroyed locked mutex, this is a bug!");
    }
#endif // NDEBUG

    auto lock() noexcept -> void {
        std::atomic_ref state{mState};
        State expected = Unlocked;

        // Fast path, try to acquire the lock
        if (state.compare_exchange_strong(expected, Locked, std::memory_order_acquire, std::memory_order_relaxed)) { // If failed, use the relaxed memory order
            return;
        }

        // Wait until the lock is released
        while (state.exchange(LockedWithWaiters, std::memory_order_acquire) != Unlocked) {
            state.wait(LockedWithWaiters, std::memory_order_relaxed);
        }
    }

    auto unlock() noexcept -> void {
        std::atomic_ref state{mState};
        auto prev = state.exchange(Unlocked, std::memory_order_release);
        ILIAS_ASSERT(prev != Unlocked, "Unlock an unlocked mutex is Prohhibited");
        if (prev == LockedWithWaiters) {
            state.notify_one();
        }
    }
private:
    enum State : FutexWord {
        Unlocked          = 0,
        Locked            = 1,
        LockedWithWaiters = 2, // There might has waiters (used in slow path)
    };
    alignas(State) State mState{Unlocked};
};

} // namespace sync

ILIAS_NS_END
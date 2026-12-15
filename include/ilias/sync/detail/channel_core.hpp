/**
 * @file channel_core.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief Provide some core utils (such as lifetime smart pointer) for channel
 * @version 0.1
 * @date 2026-07-17
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#pragma once

#include <ilias/sync/detail/futex.hpp> // FutexMutex
#include <ilias/detail/intrusive.hpp> // Rc
#include <memory> // std::unique_ptr
#include <atomic>

ILIAS_NS_BEGIN

namespace sync {

class ChannelBase;

template <typename T>
concept Channel = std::is_base_of_v<ChannelBase, T> && std::is_final_v<T> && requires(T t) {
    t.onSenderClose();
    t.onReceiverClose();
};

template <typename T>
concept Sendable = std::is_move_constructible_v<T> && (!std::is_reference_v<T>);

/**
 * @brief The base class of channel, manage the lifetime of channel
 * 
 */
class ChannelBase {
public:
    constexpr ChannelBase() = default;
    constexpr ChannelBase(const ChannelBase &) = delete;

#if !defined(NDEBUG)
    ~ChannelBase() {
        ILIAS_ASSERT(mWeaks.load() == 0 && mSenders.load() == 0 && mReceivers.load() == 0, "ChannelBase is not released correctly?");
    }
#endif // NDEBUG

private:
    auto onRefWeak() -> void {
        mWeaks.fetch_add(1, std::memory_order_relaxed);
    }

    template <typename T>
    auto onDerefWeak() -> void {
        if (mWeaks.fetch_sub(1, std::memory_order_release) == 1) { // Last one
            std::atomic_thread_fence(std::memory_order_acquire);
            delete static_cast<T *>(this);
        }
    }

    std::atomic_size_t mWeaks {2}; // 2 for sender and receiver
    std::atomic_size_t mSenders {0}; // number of senders now
    std::atomic_size_t mReceivers {0}; // number of receivers now
template <Channel T>
friend class WeakSender;
template <Channel T>
friend class WeakReceiver;
friend class ChanWeakTraits;
friend class ChanSenderTraits;
friend class ChanReceiverTraits;
};

class ChanSenderTraits {
public:
    // Impl for Rc<Channel>, for multi sender
    template <Channel T>
    static auto ref(T *ptr) -> void {
        ptr->mSenders.fetch_add(1, std::memory_order_relaxed);
    }

    template <Channel T>
    static auto deref(T *ptr) -> void {
        auto n = ptr->mSenders.fetch_sub(1, std::memory_order_release);
        if (n != 1) {
            return;
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        ptr->onSenderClose();
        ptr->template onDerefWeak<T>();
    }

    template <Channel T>
    static auto useCount(T *ptr) -> std::size_t {
        return ptr->mSenders.load(std::memory_order_relaxed);
    }

    // Impl for unique_ptr<Channel>, for single sender
    template <Channel T>
    auto operator()(T *ptr) -> void {
        ptr->onSenderClose();
        ptr->template onDerefWeak<T>();
    }
};

class ChanReceiverTraits {
public:
    // Impl for Rc<Channel> for multi receiver
    template <Channel T>
    static auto ref(T *ptr) -> void {
        ptr->mReceivers.fetch_add(1, std::memory_order_relaxed);
    }

    template <Channel T>
    static auto deref(T *ptr) -> void {
        auto n = ptr->mReceivers.fetch_sub(1, std::memory_order_release);
        if (n != 1) {
            return;
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        ptr->onReceiverClose();
        ptr->template onDerefWeak<T>();
    }

    template <Channel T>
    static auto useCount(T *ptr) -> std::size_t {
        return ptr->mReceivers.load(std::memory_order_relaxed);
    }

    // Impl for unique_ptr<Channel>, for single receiver
    template <Channel T>
    auto operator()(T *ptr) -> void {
        ptr->onReceiverClose();
        ptr->template onDerefWeak<T>();
    }
};

class ChanWeakTraits {
public:
    template <Channel T>
    static auto ref(T *ptr) -> void {
        ptr->onRefWeak();
    }

    template <Channel T>
    static auto deref(T *ptr) -> void {
        ptr->template onDerefWeak<T>();
    }

    template <Channel T>
    static auto useCount(T *ptr) -> std::size_t {
        return ptr->mWeaks.load(std::memory_order_relaxed);
    }
};

// Smart pointer for the sender and receiver
template <Channel T>
using MultiSender = intrusive::Rc<T, ChanSenderTraits>;

template <Channel T>
using MultiReceiver = intrusive::Rc<T, ChanReceiverTraits>;

template <Channel T>
using SingleSender = std::unique_ptr<T, ChanSenderTraits>;

template <Channel T>
using SingleReceiver = std::unique_ptr<T, ChanReceiverTraits>;

template <Channel T>
class WeakSender final {
public:
    WeakSender(const WeakSender &) = default;
    WeakSender(WeakSender &&) = default;
    WeakSender() = default;

    // From shared
    WeakSender(const MultiSender<T> &ptr) : mPtr(ptr.get()) {}

    // Back to shared
    auto lock() const -> MultiSender<T> {
        if (!mPtr || mPtr->mSenders.load(std::memory_order_relaxed) == 0) { // Already expired
            return {};
        }
        return {mPtr.get()};
    }

    // Operator
    auto operator <=>(const WeakSender &) const = default;
    auto operator =(const WeakSender &) -> WeakSender & = default;
    auto operator =(WeakSender &&) -> WeakSender & = default;

    explicit operator bool() const noexcept {
        return mPtr != nullptr;
    }
private:
    intrusive::Rc<T, ChanWeakTraits> mPtr;
};

template <Channel T>
class WeakReceiver final {
public:
    WeakReceiver(const WeakReceiver &) = default;
    WeakReceiver(WeakReceiver &&) = default;
    WeakReceiver() = default;

    // From shared
    WeakReceiver(const MultiReceiver<T> &ptr) : mPtr(ptr.get()) {}

    // Back to shared
    auto lock() const -> MultiReceiver<T> {
        if (!mPtr || mPtr->mReceivers.load(std::memory_order_relaxed) == 0) { // Already expired
            return {};
        }
        return {mPtr.get()};
    }

    // Operator
    auto operator <=>(const WeakReceiver &) const = default;
    auto operator =(const WeakReceiver &) -> WeakReceiver & = default;
    auto operator =(WeakReceiver &&) -> WeakReceiver & = default;

    explicit operator bool() const noexcept {
        return mPtr != nullptr;
    }
private:
    intrusive::Rc<T, ChanWeakTraits> mPtr;
};

} // namespace sync

ILIAS_NS_END
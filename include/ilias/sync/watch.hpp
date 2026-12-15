/**
 * @file watch.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief The multi producer multi consumer channel retaining only the latest value.
 * @version 0.1
 * @date 2026-12-06
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#pragma once

#include <ilias/sync/detail/channel_core.hpp>
#include <ilias/sync/detail/queue.hpp>
#include <ilias/result.hpp> // Result
#include <shared_mutex> // std::shared_mutex
#include <concepts> // std::is_reference_v
#include <cstdint> // std::uint64_t
#include <memory> // std::shared_ptr
#include <atomic> // std::atomic
#include <mutex> // std::unique_lock

ILIAS_NS_BEGIN

namespace watch {

ILIAS_EXPORT_BEGIN
/**
 * @brief Sendable for watch channel, just a normal destructible type (no reference)
 * 
 */
template <typename T>
concept Sendable = 
    !std::is_reference_v<T> 
    && std::destructible<T>
    && std::is_move_constructible_v<T>;

enum class RecvError {
    Closed
};

ILIAS_EXPORT_END

// Impl
namespace detail {

// Basic wakeup
class ChannelImpl : public sync::ChannelBase {
public:
    // Impl ChannelBase
    auto onSenderClose() {
        senderClosed.store(true);
        receivers.wakeupAll();
    }

    auto onReceiverClose() {
        receiverClosed.store(true);
        senders.wakeupAll();
    }

    std::atomic_uint64_t version {0}; // Current version (changed: mVersion != chan->version, unchanged: mVersion == chan->version)
    std::atomic_bool     senderClosed {false};
    std::atomic_bool     receiverClosed {false};
    std::shared_mutex    mutex;
    sync::WaitQueue      receivers; // Used to notify the receivers value changed and closed
    sync::WaitQueue      senders; // Used to notify the senders closed
};

// Channel data
template <Sendable T>
class Channel final : public ChannelImpl {
public:
    // Construct the inner value
    template <typename ...Args>
    Channel(Args &&...args) : value(std::forward<Args>(args)...) {}

    T value;
};

// Wait only for version changed
class RecvAwaiter final : public sync::WaitAwaiter<RecvAwaiter> {
public:
    RecvAwaiter(ChannelImpl *chan, std::uint64_t version) : sync::WaitAwaiter<RecvAwaiter>(chan->receivers), mChan(chan), mVersion(version) {}

    auto await_ready() const -> bool {
        return onWakeup(); // Fast path
    }

    auto await_resume() const -> Result<void, RecvError> {
        // When value is not changed, channel closed, report error
        if (mVersion == mChan->version && mChan->senderClosed.load()) {
            return Err(RecvError::Closed);
        }
        return {};
    }

    auto onWakeup() const -> bool { // Wakeup on version changed
        return mVersion != mChan->version || mChan->senderClosed.load();
    }
private:
    ChannelImpl  *mChan;
    std::uint64_t mVersion;
};

template <Sendable T>
using ChanSender = sync::MultiSender<Channel<T> >;

template <Sendable T>
using ChanReceiver = sync::MultiReceiver<Channel<T> >;

} // namespace detail

// MARK: Public API

ILIAS_EXPORT_BEGIN

template <Sendable T>
class Sender;

template <Sendable T>
class Receiver;

template <Sendable T>
class Pair {
public:
    Sender<T>   sender;
    Receiver<T> receiver;
};

/**
 * @brief The reference of the watch channel, it is an raii guard, lock the channel
 * @note Do't let it alive across the await point, it may cause deadlock
 * 
 * @tparam T 
 */
template <Sendable T>
class Ref {
public:
    Ref(Ref &&) = default;
    Ref() = delete;

    // Access
    auto get() const noexcept -> const T * {
        ILIAS_ASSERT(mLock, "Used after move?");
        return std::addressof(mValue);
    }

    auto operator ->() const noexcept -> const T * {
        ILIAS_ASSERT(mLock, "Used after move?");
        return std::addressof(mValue);
    }

    auto operator *() const noexcept -> const T & {
        ILIAS_ASSERT(mLock, "Used after move?");
        return mValue;
    }

    // Clone the T
    auto clone() const noexcept(std::is_nothrow_copy_constructible_v<T>) -> T requires(std::copy_constructible<T>) {
        ILIAS_ASSERT(mLock, "Used after move?");
        return T{mValue};
    }
private:
    // Lock the channel and get the value reference
    Ref(detail::Channel<T> *chan) : mLock(chan->mutex), mValue(chan->value) {}

    std::shared_lock<std::shared_mutex> mLock;
    const T &mValue;
friend class Sender<T>;
friend class Receiver<T>;
};

/**
 * @brief The receiver of the watch channel, used to watch the value changed
 * 
 * @tparam T 
 */
template <Sendable T>
class Receiver {
public:
    Receiver(const Receiver &) = default;
    Receiver(Receiver &&) = default;
    Receiver() = default;

    auto close() noexcept { mChan.reset(); }

    /**
     * @brief Borrow current value, it will lock the write part of the channel
     * 
     * @return Ref<T> 
     */
    auto borrow() const -> Ref<T> {
        ILIAS_ASSERT(mChan, "Receiver is invalid");
        return {mChan.get()};
    }

    /**
     * @brief Borrow the current value and mark we have seen the value
     * 
     * @return Ref<T> 
     */
    auto borrowAndUpdate() -> Ref<T> {
        ILIAS_ASSERT(mChan, "Receiver is invalid");
        Ref<T> ref{mChan.get()};
        mVersion = mChan->version.load();
        return ref;
    }

    /**
     * @brief Check current value is changed
     * 
     * @return true 
     * @return false 
     */
    auto isChanged() const -> bool {
        if (!mChan) {
            return false;
        }
        return mChan->version.load() != mVersion;
    }

    /**
     * @brief Check current channel is closed
     * 
     * @return true 
     * @return false 
     */
    auto isClosed() const -> bool {
        if (!mChan) {
            return true;
        }
        return mChan->senderClosed.load();
    }

    /**
     * @brief Mark the receiver, that we have never seen the value
     * 
     */
    auto markChanged() noexcept -> void {
        if (!mChan) {
            return;   
        }
        // Unsigned
        mVersion = mChan->version.load() - 1;
    }

    /**
     * @brief Mark the receiver, that we have seen the value
     * 
     */
    auto markUnchanged() noexcept -> void {
        if (!mChan) {
            return;   
        }
        mVersion = mChan->version.load();
    }

    /**
     * @brief Wait until the value changed
     * 
     * @return Result<void, RecvError>
     */
    [[nodiscard]]
    auto changed() const -> detail::RecvAwaiter {
        ILIAS_ASSERT(mChan, "Receiver is invalid");
        return {mChan.get(), mVersion};
    }

    // Operator
    auto operator =(Receiver &&) noexcept -> Receiver & = default;
    auto operator =(const Receiver &) noexcept -> Receiver & = default;
    auto operator ==(const Receiver &other) const -> bool = default;

    operator bool() const noexcept {
        return static_cast<bool>(mChan);
    }
private:
    Receiver(detail::ChanReceiver<T> chan) : mChan(std::move(chan)), mVersion(mChan->version) {}

    detail::ChanReceiver<T> mChan;
    std::uint64_t mVersion = 0; // The current version we have seen
template <Sendable U, typename ...Args> requires(std::constructible_from<U, Args...>)
friend auto channel(Args &&...args) -> Pair<U>;
friend class Sender<T>;
};

/**
 * @brief Sender, used to change to value of the channel
 * 
 * @tparam T 
 */
template <Sendable T>
class Sender {
public:
    Sender(const Sender &) = default;
    Sender(Sender &&) = default;
    Sender() = default;

    auto close() noexcept { mChan.reset(); }

    /**
     * @brief Send the value to the channel
     * 
     * @param value 
     * @return Result<void, T> (err when the channel is closed)
     */
    auto send(T value) -> Result<void, T> {
        if (!mChan || mChan->receiverClosed.load()) {
            return Err(std::move(value));
        }
        {
            std::scoped_lock locker{mChan->mutex};
            if constexpr (std::is_move_assignable_v<T>) {
                mChan->value = std::move(value); // Move assign
            }
            else {
                static_assert(std::is_nothrow_move_constructible_v<T>, "T at least need to be move nothrow constructible");
                std::destroy_at(std::addressof(mChan->value)); // Destroy old value
                std::construct_at(std::addressof(mChan->value), std::move(value)); // Construct new value
            }
            mChan->version.fetch_add(1);
        }
        mChan->receivers.wakeupAll();
        return {};
    }

    /**
     * @brief Check the channel is closed
     * 
     * @return true 
     * @return false 
     */
    auto isClosed() const -> bool {
        if (!mChan) {
            return true;
        }
        return mChan->receiverClosed.load();
    }

    /**
     * @brief Borrow current value, it will lock the write part of the channel
     * 
     * @return Ref<T> 
     */
    auto borrow() const -> Ref<T> {
        ILIAS_ASSERT(mChan, "Sender is invalid");
        return {mChan.get()};
    }

    // TODO:
    // auto subscribe() const -> Receiver<T> {
    //     return {mChan};
    // }

    // Operator
    auto operator =(Sender &&) noexcept -> Sender & = default;
    auto operator =(const Sender &other) noexcept -> Sender & = default;
    auto operator ==(const Sender &other) const -> bool = default;

    // Check if the channel is closed
    explicit operator bool() const noexcept {
        return static_cast<bool>(mChan);
    }
private:
    Sender(detail::ChanSender<T> chan) : mChan(std::move(chan)) {}

    detail::ChanSender<T> mChan;
template <Sendable U, typename ...Args> requires(std::constructible_from<U, Args...>)
friend auto channel(Args &&...args) -> Pair<U>;
};

/**
 * @brief Create a watch channel
 * 
 * @tparam T The type of the value
 * @tparam Args The arguments to construct the value
 */
template <Sendable T, typename ...Args> requires(std::constructible_from<T, Args...>)
inline auto channel(Args &&...args) -> Pair<T> {
    auto ptr = new detail::Channel<T>{std::forward<Args>(args)...};
    return {
        .sender = Sender<T> {
            detail::ChanSender<T>{ptr}
        },
        .receiver = Receiver<T> {
            detail::ChanReceiver<T>{ptr}
        }
    };
}

} // namespace watch

ILIAS_EXPORT_END

ILIAS_NS_END

// Formatter for Ref<T>
#if !defined(ILIAS_NO_FORMAT)
// Ref<Formattable T>
template <ilias::detail::Formattable<char> T>
struct ilias::fmtlib::formatter<ilias::watch::Ref<T> > {
    constexpr auto parse(auto &ctxt) {
        return mInner.parse(ctxt);
    }

    auto format(const ilias::watch::Ref<T> &ref, auto &ctxt) const {
        return mInner.format(*ref, ctxt);
    }

    ilias::fmtlib::formatter<T> mInner;
};
#endif // ILIAS_NO_FORMAT
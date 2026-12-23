// INTERNAL !!!
#pragma once
#include <ilias/runtime/exception.hpp> // ExceptionPtr
#include <ilias/runtime/executor.hpp> // Executor
#include <ilias/runtime/tracing.hpp> // TracingSubscriber
#include <ilias/runtime/capture.hpp> // CaptureSource, StackFrame
#include <ilias/runtime/token.hpp> // StopToken
#include <ilias/runtime/await.hpp> // Awaitable
#include <coroutine> // std::coroutine_handle<>
#include <utility> // std::exchange
#include <memory> // std::allocator_arg_t

#if defined(_MSC_VER) || defined(__clang__) || defined(__GNUC__)
    #define ILIAS_USE_CORO_ABI 1
#endif // _MSVC_ || __clang__ || __GNUC__

ILIAS_NS_BEGIN

// Runtime internal coroutine classes
namespace runtime {

// Memory pool for coroutines
ILIAS_API extern auto allocate(std::size_t n) -> void *;
ILIAS_API extern auto deallocate(void *ptr, std::size_t n) noexcept -> void;

// Forward declarations
class CoroPromise;

// Helper class to switch between coroutines
class SwitchCoroutine {
public:
    constexpr SwitchCoroutine(std::coroutine_handle<> handle) : mHandle(handle) {}

    constexpr auto await_ready() noexcept { return false; }
    constexpr auto await_suspend(std::coroutine_handle<>) noexcept { return mHandle; }
    constexpr auto await_resume() noexcept {}
private:
    std::coroutine_handle<> mHandle;
};

// Helper class to suspend the coroutine at the beginning
class InitialSuspend {
public:
    constexpr InitialSuspend(CoroPromise &promise) : mPromise(promise) {}

    constexpr auto await_ready() noexcept { return false; }
    constexpr auto await_suspend(std::coroutine_handle<> handle) noexcept {}
    auto await_resume() noexcept;
private:
    CoroPromise &mPromise;
};

// Helper class to suspend the coroutine at the end, and switch to previous
class FinalSuspend {
public:
    constexpr FinalSuspend(CoroPromise &promise) : mPromise(promise) {}

    constexpr auto await_ready() noexcept { return false; }
    auto await_suspend(std::coroutine_handle<> handle) noexcept;
    [[noreturn]]
    auto await_resume() noexcept { ILIAS_UNREACHABLE(); } // UNREACHABLE here, we can't resume an done coroutine
private:
    CoroPromise &mPromise;
};

// See https://devblogs.microsoft.com/oldnewthing/20220103-00/?p=106109
// HACK: Use this to optimize the size of the coroutine handle
class FrameABI {
public:
    void (*resume)(FrameABI *) noexcept = nullptr;  // Internally we did throw on resume
    void (*destroy)(FrameABI *) noexcept = nullptr;
    // std::byte promise [];

    // Extract the promise from the frame
    template <typename T>
    auto promise() noexcept -> T & {
        auto *ptr = reinterpret_cast<std::byte *>(this) + sizeof(FrameABI);
        return *reinterpret_cast<T *>(ptr);
    }

    auto asHandle() noexcept -> std::coroutine_handle<> {
        return std::coroutine_handle<>::from_address(this);
    }

    // Get the frame from the coroutine handle
    static auto from(std::coroutine_handle<> handle) -> FrameABI * {
        return reinterpret_cast<FrameABI *>(handle.address());
    }
};

// Helper class
class AllocBase {
public:
    using DeallocateHandler = void (*)(void *, std::size_t) noexcept;

    // TODO: Alloc support

    // promise_type promise;
    // DeallocateHandler dealloc;
    // Alloc alloc;

    // Memory pool for coroutines (maybe.)
    auto operator new(std::size_t n) -> void * {
        return allocate(n);
    }

    auto operator delete(void *ptr, std::size_t n) noexcept -> void {
        return deallocate(ptr, n);
    }
};

ILIAS_EXPORT_BEGIN

// Forward declarations
class CoroContext;
class CoroHandle;

// Handler for stopped and completion
using StoppedHandler = void (*)(CoroContext &) noexcept;
using CompletionHandler = void (*)(CoroContext &) noexcept;

// MARK: CoroContext
// The Runtime environment for coroutines.
//
// Cancellation invariants:
// - stop_requested and stopped are different states. stop() only requests
//   cooperative cancellation through the context's StopSource; it does not
//   complete or destroy the coroutine by itself.
// - A coroutine enters the stopped state only when an awaiter observes the
//   request while the coroutine is suspended and calls CoroHandle::setStopped().
// - Once isStopped() becomes true, the coroutine must not be resumed or scheduled
//   again. The stopped handler is the single handoff point to the owner/awaiter.
// - Stopped is not the same as completed: final_suspend and the completion
//   handler are used for normal/exceptional completion, while mStoppedHandler is
//   used for cooperative cancellation.
// - Contexts built with std::nostopstate are intentionally not cancellable.
// - Contexts should be Pinned to memory before any coroutine runs
class CoroContext {
public:
    CoroContext() = default;
    CoroContext(CoroContext &&) = default;
    CoroContext(const CoroContext &) = delete;
    CoroContext(std::nostopstate_t) : mStopSource(std::nostopstate) {}

    // Request to stop the coroutine, It is not MT-safe
    ILIAS_API
    auto stop() noexcept -> bool;

    // Set the coroutine to stopped state
    // See more in CoroHandle::setStopped()
    ILIAS_API
    auto setStopped() noexcept -> void;

    // Check if the coroutine is stopped
    auto isStopped() const noexcept -> bool {
        return reinterpret_cast<std::uintptr_t>(mStoppedHandler) == static_cast<std::uintptr_t>(-1);
    }

    auto executor() const noexcept -> Executor & {
        ILIAS_ASSERT(mExecutor, "The coroutine is not associated with an executor");
        return *mExecutor;
    }

    auto stopSource() const noexcept -> const StopSource & {
        return mStopSource;
    }

    auto userdata() const noexcept -> void * {
        return mUser;
    }

    auto setExecutor(Executor &executor) noexcept -> void {
        mExecutor = &executor;
    }

    auto setStoppedHandler(StoppedHandler handler) noexcept -> void {
        ILIAS_ASSERT(!isStopped(), "The coroutine is already stopped");
        mStoppedHandler = handler;
    }

    auto setUserdata(void *user) noexcept -> void {
        mUser = user;
    }

    // TRACING: Get the trace context
    auto tracing() const noexcept -> const TraceContext & {
        return mTraceContext;
    }

    auto tracing() noexcept -> TraceContext & {
        return mTraceContext;
    }

    // Other operator
    auto operator =(CoroContext &&) -> CoroContext & = delete;
    auto operator =(const CoroContext &) -> CoroContext & = delete;
private:
    StopSource     mStopSource;               // Used to request cooperative cancellation
    Executor      *mExecutor = nullptr;
    StoppedHandler mStoppedHandler = nullptr; // Called when coroutine is stopped (-1 at stopped sentinel, avoid use the bool)
    // bool           mStopped;               // The coroutine is actually stopped
    void          *mUser = nullptr;           // The user data, useful in the callback
    [[ILIAS_NO_UNIQUE_ADDRESS]]
    TraceContext   mTraceContext;             // The context used for tracing
friend class CoroHandle;
};

ILIAS_EXPORT_END

// MARK: CoroPromise
// The common part of all stackless coroutines
class CoroPromise : public AllocBase {
public:
    CoroPromise(const CoroPromise &) = delete;
    CoroPromise() = default;

    // std coroutine interface
    auto initial_suspend() noexcept -> InitialSuspend { // NOLINT
        return {*this};
    }

    auto final_suspend() noexcept -> FinalSuspend { // NOLINT
        return {*this};
    }

    auto unhandled_exception() noexcept -> void { // NOLINT
        mException = ExceptionPtr::currentException();
    }

    // co_await for raw awaitable (like std::suspend_never, Task<T>, etc)
    // We apply the environment on here
    template <RawAwaitable T, bool Forward = true>
    auto await_transform(T &&awaitable, [[maybe_unused]] CaptureSource source = {}) -> decltype(auto) { // NOLINT
        if constexpr (requires { awaitable.setContext(*mContext, source); }) { // It support setContext & with source
            awaitable.setContext(*mContext, source);
        }
        else if constexpr (requires { awaitable.setContext(*mContext); }) { // It support setContext
            awaitable.setContext(*mContext);
        }
#if ILIAS_CORO_TRACE
        if constexpr (requires { typename T::SkipTracing; }) {
            return std::forward<T>(awaitable);
        }
        else {
            static_assert(Forward || std::move_constructible<std::decay_t<T> >, "Awaitable must be move_constructible, it will be moved to the awaiter");
            return TracingAwaitable<T, Forward> { std::forward<T>(awaitable), mContext->tracing(), source }; // Wrap it with tracing
        }
#else
        return std::forward<T>(awaitable);
#endif // ILIAS_CORO_TRACE
    }

    // co_await for can be converted to raw awaitable
    template <IntoRawAwaitable T>
    auto await_transform(T &&object, CaptureSource source = {}) { // NOLINT
        auto awaitable = IntoRawAwaitableTrait<T>::into(std::forward<T>(object));
        return await_transform<decltype(awaitable), false>(std::move(awaitable), source); // Move into inner if necessary
    }

    // Disable co_await std::suspend_always{}; It willn't able to wakeup
    auto await_transform(std::suspend_always) = delete;

    // Our runtime interface
    auto takeException() noexcept -> ExceptionPtr {
        return std::exchange(mException, nullptr);
    }

    auto rethrowIfAny() -> void {
        return takeException().rethrowIfAny();
    }
private:
    // Doing sth before the coroutine starts
    auto init() const noexcept -> void {
        ILIAS_ASSERT(mContext, "Coroutine context must be set before coroutine starts");
#if ILIAS_CORO_TRACE
        // TRACING: Push the frame, we are start now
        mContext->tracing().resume();
        mContext->tracing().pushFrame(mCreation);
#endif // ILIAS_CORO_TRACE
    }

    // Doing sth after the coroutine done
    auto final() const noexcept -> std::coroutine_handle<> {
        if (mCompletionHandler) {
            mCompletionHandler(*mContext);
        }
#if ILIAS_CORO_TRACE
        // TRACING: Cleanup the frame belong to us
        mContext->tracing().popFrame();
#endif // ILIAS_CORO_TRACE
        return mPrevAwaiting;
    }

    CoroContext       *mContext = nullptr;
    [[ILIAS_NO_UNIQUE_ADDRESS]] // The ExceptionPtr will be empty class if disabled
    ExceptionPtr       mException = nullptr;
    CompletionHandler  mCompletionHandler = nullptr; // Called when coroutine is completed, stopped is not completed for promise
protected: // protected ...
    [[ILIAS_NO_UNIQUE_ADDRESS]] // The CaptureSource will be std::monostate if disabled, so add it
    CaptureSource           mCreation; // The source of the coroutine creation
    std::coroutine_handle<> mPrevAwaiting = std::noop_coroutine(); // write by Generator :(
friend class InitialSuspend;
friend class FinalSuspend;
friend class CoroHandle;
};

// MARK: CoroHandle
// The common part handle of all stackless coroutines
ILIAS_EXPORT
class CoroHandle {
public:
    // From type erased handle and promise reference
    CoroHandle(std::coroutine_handle<> handle, [[maybe_unused]] CoroPromise &promise) noexcept : mHandle(handle) {
#if ILIAS_USE_CORO_ABI == 0
        mPromise = &promise;
#endif // ILIAS_USE_CORO_ABI
    }

    // From typed handle
    template <typename T> requires (std::is_base_of_v<CoroPromise, T>)
    CoroHandle(std::coroutine_handle<T> handle) noexcept : CoroHandle(handle, handle.promise()) {
        ILIAS_ASSERT(&promise() == &handle.promise(), "Coroutine frame abi mismatch");
    }

    // Other
    CoroHandle(std::nullptr_t) noexcept {}
    CoroHandle() noexcept = default;

    // std coroutine interface
    auto done() const noexcept -> bool {
        return mHandle.done();
    }

    auto resume() const noexcept -> void {
        ILIAS_ASSERT(!context().isStopped(), "Cannot resume a stopped coroutine");
        return mHandle.resume();
    }

    auto destroy() const noexcept -> void {
        return mHandle.destroy();
    }

    // Get the promise of the coroutine
    template <typename T = CoroPromise>
    auto promise() const noexcept -> T & {
        ILIAS_ASSERT(mHandle, "Can't get promise from null handle");
#if ILIAS_USE_CORO_ABI
        auto *frame = FrameABI::from(mHandle);
        return frame->promise<T>();
#else
        return static_cast<T &>(*mPromise);
#endif // ILIAS_USE_CORO_ABI
    }

    // Our runtime interface
    auto context() const noexcept -> CoroContext & {
        ILIAS_ASSERT(mHandle, "Can't get context from null handle");
        return *promise().mContext; // Context must be set before coroutine starts
    }

    // Get the executor of the coroutine
    auto executor() const noexcept -> Executor & {
        return *context().mExecutor; // Executor must not be null
    }

    // Set the context of the coroutine
    auto setContext(CoroContext &ctxt) const noexcept -> void {
        promise().mContext = &ctxt;
    }

    // Transition the context from stop-requested to stopped.
    // This may only be called once, after a stop request has been observed by a
    // suspended coroutine. The stopped handler owns the follow-up action, such
    // as notifying a parent awaiter or releasing a spawned task.
    auto setStopped() const noexcept -> void {
        auto &ctxt = context();
        ILIAS_ASSERT(ctxt.mStoppedHandler, "Stopped handler must be set, double call on CoroHandle::setStopped() ?");
        ILIAS_ASSERT(ctxt.mStopSource.stop_possible(), "Stop source must be possible to stop, invalid state ?");
        ILIAS_ASSERT(ctxt.mStopSource.stop_requested(), "Stop source must be requested, invalid state ?");
        ILIAS_ASSERT(!ctxt.isStopped(), "Cannot set stopped twice");
        return ctxt.setStopped();
    }

    // Set the completion handler, it will be called when coroutine is completed, stopped is not completed
    auto setCompletionHandler(CompletionHandler handler) const noexcept -> void {
        promise().mCompletionHandler = handler;
    }

    // Set the previous awaiting coroutine, when the coroutine is completed, it will resume the previous awaiting coroutine
    auto setPrevAwaiting(CoroHandle h) const noexcept -> void {
        promise().mPrevAwaiting = h.mHandle;
    }

    // Resume in the executor
    auto schedule() const noexcept -> void {
        ILIAS_ASSERT(!context().isStopped(), "Cannot schedule a stopped coroutine");
        return executor().schedule(mHandle);
    }

    // Get the stop source from the environment
    auto stopToken() const noexcept -> StopToken {
        return context().mStopSource.get_token();
    }

    auto takeException() const noexcept -> ExceptionPtr {
        return promise().takeException();
    }

    auto isStopRequested() const noexcept -> bool {
        return context().mStopSource.stop_requested();
    }

    // Get the std coroutine handle
    auto toStd() const noexcept -> std::coroutine_handle<> {
        return mHandle;
    }

    // Allow comparison
    auto operator <=>(const CoroHandle &other) const noexcept = default;

    // Check if the handle is valid
    explicit operator bool() const noexcept {
        return static_cast<bool>(mHandle);
    }
private:
    std::coroutine_handle<> mHandle; // The std coroutine handle
#if ILIAS_USE_CORO_ABI == 0
    CoroPromise            *mPromise = nullptr; // The promise of the coroutine
#endif // ILIAS_USE_CORO_ABI
};

// Impl
inline auto InitialSuspend::await_resume() noexcept {
    return mPromise.init();
}

inline auto FinalSuspend::await_suspend(std::coroutine_handle<>) noexcept {
    return mPromise.final();
}

} // namespace runtime

// MARK: This Coro
// Some builtin function for access the environment
namespace this_coro {

using runtime::CoroContext;
using runtime::CoroHandle;
using runtime::StopRegistration;
using runtime::StackFrame;
using runtime::StopToken;
using runtime::Executor;

struct AwaiterBase {
    using SkipTracing = void;

    constexpr
    auto await_ready() noexcept { return true; }
    auto await_suspend(CoroHandle) noexcept {}
    auto setContext(CoroContext &ctxt) noexcept { mCtxt = &ctxt; }

    CoroContext *mCtxt = nullptr;
};

ILIAS_EXPORT_BEGIN

// Get the stop token from the current coroutine ctxt
[[nodiscard]] 
inline auto stopToken() noexcept {
    struct Awaiter : AwaiterBase {
        auto await_resume() noexcept -> StopToken {
            return mCtxt->stopSource().get_token();
        }
    };

    return Awaiter{};
}

// Check current coroutine is requested to stop
[[nodiscard]] 
inline auto isStopRequested() noexcept {
    struct Awaiter : AwaiterBase {
        auto await_resume() noexcept -> bool {
            return mCtxt->stopSource().stop_requested();
        }
    };

    return Awaiter{};
}

// Get the executor
[[nodiscard]] 
inline auto executor() noexcept {
    struct Awaiter : AwaiterBase {
        auto await_resume() noexcept -> Executor & {
            return mCtxt->executor();
        }
    };

    return Awaiter{};
}

// Arrive the context stop point, it will stop when the stop was requested
[[nodiscard]] 
inline auto stopPoint() noexcept {
    struct Awaiter {
        auto await_ready() const noexcept { // If stop requested, enter the stopped state (never resume)
            return !mStopped;
        }
        auto await_suspend(CoroHandle h) noexcept {
            h.setStopped();
        }
        auto await_resume() const noexcept {
            ILIAS_ASSUME(!mStopped, "Coro is stopped, but still resume"); // LCOV_EXCL_LINE
        }
        auto setContext(CoroContext &ctxt) noexcept { 
            mStopped = ctxt.stopSource().stop_requested(); 
        }

        bool mStopped = false;
    };

    return Awaiter{};
}

// Yield the current coroutine, it will be resumed in the executor
[[nodiscard]] 
inline auto yield() noexcept {
    struct Awaiter {
        auto await_ready() noexcept { return false; }
        auto await_suspend(CoroHandle h) noexcept { h.schedule(); }
        auto await_resume() noexcept {}
    };

    return Awaiter{};
}

// Get the current virtual callstack (empty on disabled)
[[nodiscard]]
inline auto stacktrace() noexcept {
    // We don't use AwaitBase here, because SkipTracing has side-effect
    // It will cause we doesn't observe the aw
    struct Awaiter {
        auto await_ready() noexcept { return true; }
        auto await_suspend(CoroHandle h) noexcept {}
        auto await_resume() const noexcept {
            return mCtxt->tracing().stacktrace();
        }
        auto setContext(CoroContext &ctxt) noexcept { mCtxt = &ctxt; }

        CoroContext *mCtxt = nullptr;
    };

    return Awaiter{};
}

// Get the current name from the coroutine context
[[nodiscard]]
inline auto name() noexcept {
    struct Awaiter : AwaiterBase {
        auto await_resume() noexcept {
            return mCtxt->tracing().name();
        }
    };

    return Awaiter {};
}

// Set the name to the current coroutine context
[[nodiscard]]
inline auto setName(std::string_view name) noexcept {
    struct Awaiter : AwaiterBase {
        auto await_resume() noexcept {
            mCtxt->tracing().setName(name);
        }

        std::string_view name;
    };

    Awaiter awaiter {};
    awaiter.name = name;
    return awaiter;
}

// Suspend forever until the stop was requested
[[nodiscard]]
inline auto suspendForever() noexcept {
    struct Awaiter {
        auto await_ready() noexcept { return false; }
        auto await_suspend(CoroHandle h) noexcept {
            caller = h;
            reg.register_(h.stopToken(), [this]() noexcept -> void {
                caller.setStopped();
            });
        }
        [[noreturn]]
        auto await_resume() noexcept { 
            ILIAS_ASSERT(false, "This should never be called, internal error???"); // LCOV_EXCL_LINE
            ILIAS_UNREACHABLE(); // LCOV_EXCL_LINE
        }

        StopRegistration reg;
        CoroHandle caller;
    };
    return Awaiter {};
}

// For compatibility
/// @copydoc stopPoint
[[nodiscard, deprecated("Use stopPoint() instead")]]
inline auto stopped() noexcept {
    return stopPoint();
}

ILIAS_EXPORT_END

} // namespace this_coro

ILIAS_NS_END

// Interop with std...
template <>
struct std::hash<ilias::runtime::CoroHandle> {
    auto operator()(const ilias::runtime::CoroHandle &h) const noexcept -> std::size_t {
        return std::hash<std::coroutine_handle<> >{}(h.toStd());
    }
};

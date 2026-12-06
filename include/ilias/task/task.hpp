/**
 * @file task.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief The task class, provide the stackless coroutine support
 * @version 0.3
 * @date 2024-08-09
 * 
 * @copyright Copyright (c) 2024
 * 
 */
#pragma once

#include <ilias/runtime/exception.hpp> // ExceptionPtr
#include <ilias/runtime/executor.hpp> // Executor
#include <ilias/runtime/tracing.hpp> // TracingSubscriber
#include <ilias/runtime/token.hpp> // StopToken
#include <ilias/runtime/await.hpp> // Awaitable
#include <ilias/runtime/coro.hpp> // CoroPromise
#include <ilias/detail/option.hpp> // Option
#include <ilias/result.hpp> // Result
#include <ilias/log.hpp>
#include <coroutine>
#include <variant> // std::variant
#include <chrono> // std::chrono::duration
#include <memory> // std::addressof

// HALO attribute for clang
#if __has_cpp_attribute(clang::coro_await_elidable)
    #define ILIAS_CORO_AWAIT_ELIDABLE clang::coro_await_elidable
#else
    #define ILIAS_CORO_AWAIT_ELIDABLE
#endif // __has_cpp_attribute(clang::coro_await_elidable)

#if __has_cpp_attribute(clang::coro_await_elidable_argument)
    #define ILIAS_CORO_ELIDABLE_ARGUMENT clang::coro_await_elidable_argument
#else
    #define ILIAS_CORO_ELIDABLE_ARGUMENT
#endif // __has_cpp_attribute(clang::coro_await_elidable_argument)

// Lifetime attribute for clang
#if __has_cpp_attribute(clang::coro_return_type)
    #define ILIAS_CORO_RETURN_TYPE clang::coro_return_type
#else
    #define ILIAS_CORO_RETURN_TYPE
#endif // __has_cpp_attribute(clang::coro_return_type)

ILIAS_NS_BEGIN

namespace task {

// Runtime
using runtime::StopSource;
using runtime::StopRegistration;
using runtime::CoroHandle;
using runtime::CoroPromise;
using runtime::CoroContext;
using runtime::CaptureSource;
using runtime::ExceptionPtr;

// Forward declaration
class Null {};

// MARK: TaskPromise
// The return value part of the task promise
template <typename T>
class TaskPromiseBase : public CoroPromise {
public:
    // co_return
    auto return_value(T value) noexcept(std::is_nothrow_move_constructible_v<T>) {
        mValue.emplace(std::move(value));
    }

    template <typename U>
    auto return_value(U &&value) noexcept(std::is_nothrow_constructible_v<T, U>) {
        mValue.emplace(std::forward<U>(value));
    }

    auto value() -> T {
        this->rethrowIfAny();
        ILIAS_ASSERT(mValue, "The task completed without a value or exception, did you missing a co_return?");
        return std::move(*mValue);
    }
private:
    std::optional<T> mValue;
};

// Reference version
template <typename T>
class TaskPromiseBase<T &> : public CoroPromise {
public:
    auto return_value(T &value) noexcept {
        mValue = std::addressof(value);
    }

    // Disable co_return T{};
    auto return_value(T &&) = delete;

    auto value() -> T & {
        this->rethrowIfAny();
        ILIAS_ASSERT(mValue, "The task completed without a value or exception, did you missing a co_return?");
        return *mValue;
    }
private:
    T *mValue = nullptr;
};

// Void version
template <>
class TaskPromiseBase<void> : public CoroPromise {
public:
    auto return_void() noexcept {}
    auto value() { this->rethrowIfAny(); }
};

template <typename T>
class TaskPromise final : public TaskPromiseBase<T> {
public:
    using handle_type = std::coroutine_handle<TaskPromise<T> >;

    // Build the task object here, we use capture source to capture the task creation position
    auto get_return_object(CaptureSource where = {}) noexcept -> Task<T> {
        this->mCreation = where;
        return {handle()};
    }

    auto handle() noexcept -> handle_type {
        return handle_type::from_promise(*this);
    }
};

// MARK: TaskHandle
// The task handle
template <typename T = Null>
class TaskHandle; 

// The type erased task handle
template <>
class TaskHandle<Null> : public CoroHandle {
public:
    template <typename T>
    TaskHandle(std::coroutine_handle<TaskPromise<T> > h) : CoroHandle(h) {}
    TaskHandle(std::nullptr_t) {}
    TaskHandle() = default;
    TaskHandle(const TaskHandle &) = default;
};

template <typename T>
class TaskHandle final : public TaskHandle<Null> {
public:
    using promise_type = TaskPromise<T>;

    TaskHandle(std::coroutine_handle<promise_type> h) : TaskHandle<Null>(h) {}
    TaskHandle(std::nullptr_t) {}
    TaskHandle(const TaskHandle &) = default;

    auto value() const -> T {
        return promise<promise_type>().value();
    }

    /**
     * @brief Cast the task handle to another type
     * @note It is UB if the task is not the same type
     * 
     * @param h 
     * @return TaskHandle<T> 
     */
    static auto cast(TaskHandle<> h) -> TaskHandle<T> {
        auto &promise = h.promise<promise_type>();
        auto handle = std::coroutine_handle<promise_type>::from_promise(promise);
        return handle;
    }
};

// Awaiter
class TaskAwaiterBase {
public:
    TaskAwaiterBase(TaskAwaiterBase &&other) noexcept : 
        mTask(std::exchange(other.mTask, nullptr)) 
    {

    }

    auto await_ready() const noexcept -> bool {
        mTask.resume();
        return mTask.done();
    }

    auto await_suspend(CoroHandle caller) noexcept -> void {
        mTask.setPrevAwaiting(caller);
    }

    // Get the inner task handle from the awaiter (you just borrow it)
    auto task() const noexcept -> TaskHandle<> {
        return mTask;
    }
protected:
    TaskAwaiterBase(TaskHandle<> task) noexcept : mTask(task) { }
    ~TaskAwaiterBase() {
        if (mTask) {
            mTask.destroy();
        }
    }

    TaskHandle<> mTask; // The task we use to wait for (take ownership)
};

template <typename T>
class TaskAwaiter final : public TaskAwaiterBase {
public:
    TaskAwaiter(TaskHandle<T> task) noexcept : TaskAwaiterBase(task) { }

    /**
     * @brief Get the result of the task
     * 
     * @return T>
     */
    auto await_resume() const -> T {
        ILIAS_ASSERT(mTask.done(), "The task is not done, maybe call resume() twice or forget co_return in the coroutine?");
        return TaskHandle<T>::cast(mTask).value();
    }
};

// Environment for the task, it bind the task with this (take ownership)
class TaskContext : public CoroContext {
public:
    template <typename ...Super>
    TaskContext(TaskHandle<> task, Super ...super) : CoroContext(super...), mTask(task) {
        if (mTask) {
            mTask.setContext(*this);
        }
    }

    TaskContext(TaskContext &&other) noexcept : CoroContext(std::move(other)) {
        mTask = std::exchange(other.mTask, nullptr);
        if (mTask) { // rebind the context
            mTask.setContext(*this);
        }
    }

    ~TaskContext() {
        if (mTask) {
            mTask.destroy();
        }
    }

    // Bind a new task on it, destroy the previous one
    auto setTask(TaskHandle<> newTask) noexcept {
        if (mTask) {
            mTask.destroy();
        }
        if (newTask) {
            newTask.setContext(*this);
        }
        mTask = newTask;
    }

    // Get the inner task handle from the awaiter (you just borrow it)
    auto task() const noexcept {
        return mTask;
    }

    // Operator
    auto operator =(const TaskContext &) = delete;
    auto operator =(TaskContext &&) = delete;
protected:
    TaskHandle<> mTask; // The task we use to wait for (take ownership)
};

// Environment for the blocking wait task (borrow the task ownship)
class TaskRefBlockingContext final : private CoroContext {
public:
    TaskRefBlockingContext(TaskHandle<> task, CaptureSource source) : CoroContext(std::nostopstate), mTask(task), mSource(source) {
        auto *executor = runtime::Executor::currentThread();
        ILIAS_ASSERT(executor, "The current thread has no executor");

        mTask.setCompletionHandler(TaskRefBlockingContext::onComplete);
        mTask.setContext(*this);
        this->setExecutor(*executor);
        this->tracing().pushFrame("wait", source); // TRACING: trace the blocking point
    }
    TaskRefBlockingContext(const TaskRefBlockingContext &) = delete;

    // Enter the eventloop and wait for the task to complete
    auto enter() noexcept -> void {
        this->tracing().spawn(mSource); // TRACING: blocking wait is also spawn
        mTask.resume();
        if (!mTask.done()) {
            executor().run(mStopExecutor.get_token());            
        }
        ILIAS_ASSERT(mTask.done(), "??? INTERNAL BUG");
    }

    template <typename T>
    auto value() -> T {
        return TaskHandle<T>::cast(mTask).value();
    }
private:
    static auto onComplete(CoroContext &_self) noexcept -> void { // Break the event loop
        auto &self = static_cast<TaskRefBlockingContext &>(_self);
        self.tracing().complete(); // TRACING: completion
        self.mStopExecutor.request_stop();
    }
    
    TaskHandle<> mTask; // The task we use to wait for (borrow)
    StopSource   mStopExecutor; // The stop source of the executor
    [[ILIAS_NO_UNIQUE_ADDRESS]]
    CaptureSource mSource; // The source location of the blocking wait
};

// Awaiter for blocking
template <std::invocable Fn>
class TaskBlockingAwaiter final : public runtime::CallableImpl<TaskBlockingAwaiter<Fn> > {
public:
    using T = std::invoke_result_t<Fn>;

    TaskBlockingAwaiter(Fn fn) : mFn(std::move(fn)) {}
    TaskBlockingAwaiter(TaskBlockingAwaiter &&) = default;

    auto await_ready() const noexcept { return false; }
    auto await_suspend(CoroHandle caller) {
        if (caller.isStopRequested()) {
            caller.setStopped();
            return;
        }
        mHandle = caller;
        runtime::threadpool::submit(*this);
    }
    auto await_resume() -> T {
        mException.rethrowIfAny();
        if constexpr (std::is_same_v<T, void>) {
            return;
        }
        else {
            return std::move(*mValue);
        }
    }
    auto operator()() noexcept {
        ILIAS_TRY_EXCEPTION {
            mValue = makeOption([&]() -> decltype(auto) { return mFn(); });
        }
        ILIAS_CATCH (...) {
            mException = ExceptionPtr::currentException();
        }
        mHandle.schedule();
    }
private:
    [[ILIAS_NO_UNIQUE_ADDRESS]]
    ExceptionPtr mException;
    CoroHandle mHandle;
    Option<T> mValue;
    [[ILIAS_NO_UNIQUE_ADDRESS]]
    Fn mFn; // The function to call
};

// Functor for the toTask(xxx) & xxx() | toTask
class ToTask {
public:
    template <Awaitable T>
    static auto impl([[ILIAS_CORO_ELIDABLE_ARGUMENT]] T awaitable) -> Task<AwaitableResult<T> > {
        co_return co_await std::move(awaitable);
    }

    template <typename T>
    static auto impl([[ILIAS_CORO_ELIDABLE_ARGUMENT]] Task<T> task) -> Task<T> {
        return task;
    }

    // Impl toTask(xxx())
    template <Awaitable T>
    auto operator()([[ILIAS_CORO_ELIDABLE_ARGUMENT]] T awaitable) const {
        return impl(std::move(awaitable));
    }

    // Impl xxx() | toTask
    template <Awaitable T>
    friend auto operator |([[ILIAS_CORO_ELIDABLE_ARGUMENT]] T awaitable, const ToTask &) {
        return impl(std::move(awaitable));
    }
};

// Functor for blockingWait(xxx) && xxx() | blockingWait
class BlockingWait {
public:
    // Impl blockingWait(xxx())
    template <Awaitable T>
    auto operator()(T awaitable) const -> decltype(auto) {
        return ToTask::impl(std::move(awaitable)).wait();
    }

    // Impl xxx() | blockingWait
    template <Awaitable T>
    friend auto operator |(T awaitable, const BlockingWait &) -> decltype(auto) {
        return ToTask::impl(std::move(awaitable)).wait();
    }
};

} // namespace task

ILIAS_EXPORT_BEGIN

/**
 * @brief The lazy task class, respresent a task that is not started yet, it take the ownership of the coroutine
 * 
 * @tparam T The return type of the task (default: void)
 */
template <typename T>
class [[nodiscard]] [[ILIAS_CORO_AWAIT_ELIDABLE]] Task final {
public:
    using promise_type = task::TaskPromise<T>;
    using handle_type = std::coroutine_handle<promise_type>;
    using value_type = T;
   
    Task(Task &&other) noexcept : mHandle(other._leak()) {}
    Task(std::nullptr_t) noexcept {}
    Task(const Task &) = delete; // Disable copy
    Task() = default;
    ~Task() { clear(); }

    /**
     * @brief Clear the inernal coroutine handle
     * 
     */
    auto clear() noexcept -> void {
        if (mHandle) {
            mHandle.destroy();
            mHandle = nullptr;
        }
    }

    /**
     * @brief Run the task and block until the task is done, return the value
     * 
     * @return T 
     */
    auto wait(runtime::CaptureSource source = {}) -> T {
        ILIAS_ASSERT(mHandle, "Task is null");
        ILIAS_ASSERT(!mHandle.done(), "Task is done, can't wait again");
        task::TaskRefBlockingContext context{mHandle, source};
        context.enter();
        ILIAS_ASSUME(mHandle.done(), "The task should be done");
        return context.value<T>();
    }

    /**
     * @brief Leak the std coroutine handle
     * @note It is internal function, you should not use it outside the library
     * 
     * @return handle_type 
     */
    auto _leak() noexcept -> handle_type { // NOLINT(readability-identifier-naming)
        return std::exchange(mHandle, nullptr);
    }

    /**
     * @brief Get the std coroutine handle
     * @note It is internal function, you should not use it it outside the library
     * 
     * @return handle_type 
     */
    auto _handle() const noexcept -> handle_type { // NOLINT(readability-identifier-naming)
        return mHandle;
    }

    /**
     * @brief Set the context of the task, call on await_transform
     * @note It is internal function, called by runtime
     * 
     * @param context 
     */
    auto setContext(runtime::CoroContext &context) noexcept -> void {
        ILIAS_ASSERT(mHandle, "Task is null");
        task::TaskHandle<T> handle{mHandle};
        handle.setContext(context);
    }

    // Swap with other task
    auto swap(Task<T> &other) noexcept -> void {
        return std::swap(mHandle, other.mHandle);
    }

    // Operator
    auto operator =(Task<T> &&other) noexcept -> Task & { swap(other); return *this; }
    auto operator <=>(const Task<T> &other) const noexcept = default;

    // Impl co_await
    auto operator co_await() && noexcept -> task::TaskAwaiter<T> {
        ILIAS_ASSERT(mHandle, "Task is null");
        return task::TaskAwaiter<T>{_leak()};
    }

    // Check the task is valid
    explicit operator bool() const noexcept {
        return static_cast<bool>(mHandle);
    }
private:
    Task(handle_type handle) noexcept : mHandle(handle) {}

    handle_type mHandle;
friend class task::TaskPromise<T>;
};

// Awaiting a blocking task by using given callable
template <std::invocable Fn>
[[nodiscard]]
inline auto blocking(Fn fn) {
    return task::TaskBlockingAwaiter<Fn>{std::move(fn)};
}

// Sleep for a duration
[[nodiscard]]
inline auto sleep(std::chrono::nanoseconds duration) -> Task<void> {
    if (duration.count() < 0) {
        duration = std::chrono::nanoseconds::zero();
    }
    return runtime::Executor::currentThread()->sleep(duration);
}

// Sleep until a time point
template <typename Clock, typename Duration>
[[nodiscard]]
inline auto sleepUntil(std::chrono::time_point<Clock, Duration> timepoint) -> Task<void> {
    return sleep(timepoint - Clock::now());
}

// Invoke the given callable, avoid dangling if the callable has member (lambda capture)
template <std::invocable Fn> requires (Awaitable<std::invoke_result_t<Fn> >)
inline auto coInvoke(Fn fn) {
    if constexpr (std::is_function_v<Fn> || std::is_empty_v<Fn>) { // We didn't need to capture the function
        return fn();
    }
    else {
        auto wrapper = [](Fn fn) -> Task<AwaitableResult<std::invoke_result_t<Fn> > > {
            co_return co_await fn();
        };
        return wrapper(std::move(fn));
    }
}

// Convert any awaitable types to Task<T>
constexpr inline task::ToTask toTask{}; // NOLINT(readability-identifier-naming)

// Blocking wait an awaitable complete
constexpr inline task::BlockingWait blockingWait{}; // NOLINT(readability-identifier-naming)

ILIAS_EXPORT_END

ILIAS_NS_END

// Interop with std...
template <typename T>
struct std::hash<ilias::task::TaskHandle<T> > {
    auto operator()(const ilias::task::TaskHandle<T> &handle) const -> std::size_t {
        return std::hash<ilias::runtime::CoroHandle>{}(handle);
    }
};
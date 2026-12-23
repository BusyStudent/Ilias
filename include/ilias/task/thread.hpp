/**
 * @file thread.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief The thread class, used to run a task in a separate thread.
 * @version 0.1
 * @date 2025-10-11
 * 
 * @copyright Copyright (c) 2025
 * 
 */
#pragma once

#include <ilias/runtime/exception.hpp>
#include <ilias/runtime/executor.hpp>
#include <ilias/runtime/token.hpp>
#include <ilias/runtime/coro.hpp>
#include <ilias/detail/option.hpp> // Option<T>
#include <ilias/task/task.hpp>
#include <concepts> // std::invocable
#include <memory> // std::unique_ptr
#include <thread> // std::thread
#include <tuple> // std::tuple
#include <mutex> // std::mutex

ILIAS_NS_BEGIN

namespace task {

using runtime::StopToken;
using runtime::StopSource;
using runtime::CoroHandle;
using runtime::CoroContext;
using runtime::Executor;
using runtime::ExceptionPtr;

// The common code part of Thread
class ThreadBase {
public:
    struct Deleter {
        auto operator()(ThreadBase *self) -> void {
            self->destroy();
        }
    };

    ThreadBase(const ThreadBase &) = delete;

    // Try blocking join the thread
    auto blockingJoin() -> void {
        mThread.join();
    }

    // Send the stop request to the thread
    auto stop() -> bool {
        return mSource.request_stop();
    }

    // Destroy tne thread, it will try to send stop request to the thread and then wait for the thread to exit.
    auto destroy() -> void { 
        if (mThread.joinable()) {
            mSource.request_stop();
            mThread.join();
        } 
        return mDestroy(*this); 
    }

    // Try suspend the caller, return false if the thread is already completed.
    auto tryAwait(CoroHandle handle) noexcept -> bool {
        std::scoped_lock locker{mMutex};
        if (mCompleted) { // The mValue is ready
            return false;
        }
        mHandle = handle;
        return true;
    }

    // Set the executor type used in the thread
    template <typename T>
    auto setExecutorType() noexcept -> void {
        mCreateExecutor = []() -> std::unique_ptr<Executor> {
            return std::make_unique<T>();
        };
    }

    // Start the thread
    ILIAS_API
    auto start() -> void;

    ILIAS_API
    auto setName(std::string_view name) -> void;
protected:
    ThreadBase() = default;
    ~ThreadBase() = default;

    std::unique_ptr<Executor> (*mCreateExecutor)() = nullptr; // Create the executor (nullptr on builtin, the PlatformContext)
    void       (*mInvoke)(ThreadBase &self) = nullptr; // Call the operation
    void       (*mDestroy)(ThreadBase &self) noexcept = nullptr; // Destroy the thread state
    [[ILIAS_NO_UNIQUE_ADDRESS]] // Empty when no exception
    ExceptionPtr mException; // The exception that the invoke throwed
    CoroContext  mContext;   // The context of the coroutine
private:
    StopSource   mSource;
    CoroHandle   mHandle; // For the coroutine who await this thread
    std::thread  mThread; // the thread that runs the task
    std::mutex   mMutex; // Used to locked the mHandle & mCompleted
    bool         mCompleted = false;
};

// The state object used for Thread<T>. hold the return value of the task.
template <typename T>
class ThreadState : public ThreadBase {
public:
    auto value() -> Option<T> {
        mException.rethrowIfAny();
        return std::move(mValue);
    }

    auto invoke(Task<T> task) -> void {
        auto &context = this->mContext;
        auto handle = TaskHandle<T>{task._handle()};

        // Configure
        context.setUserdata(&mLoopSource);
        context.setStoppedHandler(&ThreadState::onCompletion);
        handle.setCompletionHandler(&ThreadState::onCompletion);
        handle.setContext(context);

        // Start it
        handle.resume();

        if (!handle.done()) {
            // Enter eventloop
            context.executor().run(mLoopSource.get_token());
        }
        if (context.isStopped()) {
            return;
        }
        ILIAS_ASSERT(handle.done(), "Task should be done when the eventloop exit");

        // Store the result
        this->mException = handle.takeException();
        if (this->mException) { // Exception happended
            return;
        }
        this->mValue = makeOption([&]() -> decltype(auto) {
            return handle.value();
        });
    }
private:
    static auto onCompletion(CoroContext &_self) noexcept -> void {
        auto *source = static_cast<StopSource *>(_self.userdata());
        source->request_stop();
    }

    Option<T> mValue; // the return value of the task
    StopSource mLoopSource;
};

template <typename Fn, typename ...Args> requires (std::invocable<Fn, Args...>)
class ThreadCallable final : public ThreadState<typename std::invoke_result_t<Fn, Args...>::value_type> {
public:
    ThreadCallable(Fn fn, Args &&...args) : mFn(std::move(fn)), mArgs(std::forward<Args>(args)...) {
        this->mInvoke = &ThreadCallable::onInvoke;
        this->mDestroy = &ThreadCallable::onDestroy;
    }
private:
    static auto onInvoke(ThreadBase &_self) -> void {
        auto &self = static_cast<ThreadCallable &>(_self);
        return self.invoke(std::apply(self.mFn, self.mArgs));
    }

    static auto onDestroy(ThreadBase &self) noexcept -> void {
        delete static_cast<ThreadCallable *>(&self);
    }

    Fn                  mFn;
    std::tuple<Args...> mArgs;
    StopSource          mLoopSource; // Used to stop the eventloop
};

template <typename T>
class ThreadTask final : public ThreadState<T> {
public:
    ThreadTask(Task<T> task) : mTask(std::move(task)) {
        ILIAS_ASSERT(mTask, "Task should not be null");
        this->mInvoke = &ThreadTask::onInvoke;
        this->mDestroy = &ThreadTask::onDestroy;
    }
private:
    static auto onInvoke(ThreadBase &_self) -> void {
        auto &self = static_cast<ThreadTask &>(_self);
        return self.invoke(std::move(self.mTask));
    }

    static auto onDestroy(ThreadBase &self) noexcept -> void {
        delete static_cast<ThreadTask *>(&self);
    }

    Task<T> mTask;
};

// The RAII object that holds the thread handle
template <typename T>
using ThreadHandle = std::unique_ptr<ThreadState<T>, ThreadBase::Deleter>;

// For co_await Thread<T>
template <typename T>
class ThreadAwaiter {
public:
    ThreadAwaiter(ThreadHandle<T> handle) : mHandle(std::move(handle)) {}
    ThreadAwaiter(ThreadAwaiter &&) = default;

    auto await_ready() const noexcept { return false; }

    auto await_suspend(CoroHandle caller) noexcept -> bool {
        mCaller = caller;
        if (!mHandle->tryAwait(caller)) { // The thread completed, wakeup
            return false;
        }
        // Forward the stop request to the thread
        mRegistration.register_(caller.stopToken(), [this]() noexcept {
            mHandle->stop();
        });
        return true;
    }

    auto await_resume() -> Option<T> {
        return mHandle->value();
    }
private:
    ThreadHandle<T> mHandle;
    CoroHandle      mCaller;
    StopRegistration mRegistration;
};

} // namespace task

ILIAS_EXPORT_BEGIN

/**
 * @brief The tags used to create a thread (specific executor)
 * 
 * @tparam T 
 */
template <typename T> requires (std::is_base_of_v<runtime::Executor, T>)
class UseExecutor {};

/**
 * @brief The thread class, used to run a task in a separate thread. 
 * @note It will stop & `BLOCKING!!!` join the thread when destroyed, use `join()` to await it before destroyed
 * 
 * @tparam T 
 */
template <typename T>
class Thread {
public:
    Thread(Thread &&) = default;
    Thread() = default;

    /**
     * @brief Start an new thread by given callable and args
     * 
     * @param fn 
     * @param args 
     */
    template <typename Fn, typename ...Args> requires (std::invocable<Fn, Args...>)
    explicit Thread(Fn fn, Args &&...args) : mHandle(new task::ThreadCallable<Fn, Args...>(std::move(fn), std::forward<Args>(args)...)) {
        mHandle->start();
    }

    /**
     * @brief Start an new thread by given callable and args, with sepecific executor
     * 
     * @tparam E 
     * @tparam Fn 
     * @tparam Args 
     */
    template <typename E, typename Fn, typename ...Args> requires (std::invocable<Fn, Args...>)
    explicit Thread(UseExecutor<E>, Fn fn, Args &&...args) : mHandle(new task::ThreadCallable<Fn, Args...>(std::move(fn), std::forward<Args>(args)...)) {
        mHandle->template setExecutorType<E>();
        mHandle->start();
    }

    /**
     * @brief Start an new thread by given task
     * 
     * @param task The task to run in a new thread
     */
    explicit Thread(Task<T> task) : mHandle(new task::ThreadTask<T>(std::move(task))) {
        mHandle->start();
    }

    /**
     * @brief Start an new thread by given task, with specific executor
     * 
     * @tparam E The executor type
     * @param task The task to run in a new thread
     */
    template <typename E>
    explicit Thread(UseExecutor<E>, Task<T> task) : mHandle(new task::ThreadTask<T>(std::move(task))) {
        mHandle->template setExecutorType<E>();
        mHandle->start();
    }

    /**
     * @brief Check the thread is joinable
     * 
     * @return bool
     */
    auto joinable() const noexcept { return bool(mHandle); }

    /**
     * @brief Send an stop request to the thread
     * 
     */
    auto stop() noexcept { return mHandle->stop(); }

    /**
     * @brief Set thread name for debugging
     * 
     * @param name 
     */
    auto setName(std::string_view name) { return mHandle->setName(name); }

    /**
     * @brief Blocking current thread until the thread is done, return the result of the task
     * @warning Use with caution in async environment, it will `BLOCK!!!` the current executor, use co_await join() instead
     * 
     * @return Option<T>, nullopt on stopped 
     */
    auto blockingJoin() -> Option<T> { 
        ILIAS_ASSERT(joinable(), "Can't join a non-joinable thread");
        auto ptr = std::exchange(mHandle, nullptr);
        ptr->blockingJoin();
        return ptr->value();
    }

    /**
     * @brief Join the thread, if the caller receives a stop request, it will forward the stop request to the thread
     * 
     * @return task::ThreadAwaiter<T> 
     */
    auto join() -> task::ThreadAwaiter<T> {
        ILIAS_ASSERT(joinable(), "Can't join a non-joinable thread");
        return {std::exchange(mHandle, nullptr)};
    }

    auto operator =(const Thread &) -> Thread & = delete;
    auto operator =(Thread &&) -> Thread & = default;

    /**
     * @brief Join the thread, as same as co_await thread.join()
     * 
     * @return co_await 
     */
    auto operator co_await() && -> task::ThreadAwaiter<T> { 
        return join();
    }

    /**
     * @brief Check the thread is joinable
     * 
     */
    explicit operator bool() const noexcept { return joinable(); }
private:
    Thread(task::ThreadState<T> *state) : mHandle(state) {}

    task::ThreadHandle<T> mHandle;
};

template <typename Fn, typename ...Args>
Thread(Fn fn, Args &&...args) -> Thread<typename std::invoke_result_t<Fn, Args...>::value_type>;

template <typename E, typename Fn, typename ...Args>
Thread(UseExecutor<E>, Fn fn, Args &&...args) -> Thread<typename std::invoke_result_t<Fn, Args...>::value_type>;

template <typename T>
Thread(Task<T>) -> Thread<T>;

template <typename E, typename T>
Thread(UseExecutor<E>, Task<T>) -> Thread<T>;

template <typename E>
auto useExecutor() -> UseExecutor<E> {
    return {};
}

ILIAS_EXPORT_END

ILIAS_NS_END
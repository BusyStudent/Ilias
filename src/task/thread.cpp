#include <ilias/task/thread.hpp> // Thread
#include <ilias/platform.hpp> // PlatformContext
#include <type_traits> // std::is_same_v
#include <utility> // std::exchange
#include <atomic> // std::atomic_ref

#if defined(_WIN32)
    #include <ilias/detail/win32defs.hpp>
#endif // _WIN32

ILIAS_NS_BEGIN

using namespace task;

// MARK: Thread
auto ThreadBase::start() -> void {
    if (!mCreateExecutor) {
        setExecutorType<PlatformContext>();
    }
    std::thread thread{[this]() {
        // Make the executor
        ILIAS_TRY_EXCEPTION {
            auto executor = mCreateExecutor();
            executor->install();

            // Start
            this->mContext.setExecutor(*executor);

            // Bind the stop callback
            runtime::StopCallback callback{mSource.get_token(), [this]() {
                this->mContext.stop(); // Forward it
            }};

            mInvoke(*this);
        }
        ILIAS_CATCH(...) {
            mException = runtime::ExceptionPtr::currentException();
        }

        // Ok try wakeup the awaiter
        auto caller = [&]() {
            std::scoped_lock locker{mMutex};
            mCompleted = true;
            return mHandle;
        }();

        if (!caller) {
            return;
        }
        caller.executor().schedule([caller, this]() { // Back to the caller thread
            if (this->mContext.isStopped() && caller.isStopRequested()) {
                caller.setStopped();
                return;
            }
            caller.resume();
        });
    }};
    mThread.swap(thread);
}

auto ThreadBase::setName(std::string_view name) -> void {

#if defined(_WIN32)
    HANDLE winHandle = [](auto handle) {
        using T = std::thread::native_handle_type;
        if constexpr (std::is_same_v<T, HANDLE>) { // MSVC and libc++'s Win32 backend
            return handle;
        }
#if defined(__MINGW32__) && defined(__WINPTHREADS_VERSION)
        // MinGW can also use a Win32 backend, which does not expose pthread APIs.
        else if constexpr (std::is_same_v<T, ::pthread_t>) {
            return ::pthread_gethandle(handle);
        }
#endif // __MINGW32__ && __WINPTHREADS_VERSION
        else {
            static_assert(std::is_same_v<decltype(handle), void>, "Unsupport thread handle type");
        }
    }(mThread.native_handle());

    win32::setThreadName(winHandle, name);
#else
    ::pthread_setname_np(mThread.native_handle(), std::string {name}.c_str());
#endif // _WIN32

}

ILIAS_NS_END

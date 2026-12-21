#include <ilias/net/addrinfo.hpp>
#include <ilias/net/system.hpp>
#include <ilias/io/system_error.hpp>
#include <ilias/io/error.hpp>
#include <latch>

#if defined(_WIN32)
    #include <ilias/detail/win32defs.hpp>
    #include <VersionHelpers.h>
#endif

#if defined(__MINGW32__) // Polyfill for mingw missing function
    extern "C" {
        extern INT WSAAPI GetAddrInfoExCancel(LPHANDLE lpHandle);
        extern INT WSAAPI GetAddrInfoExOverlappedResult(LPOVERLAPPED lpOverlapped);
    }
#endif // __MINGW32__

ILIAS_NS_BEGIN


auto GaiCategory::name() const noexcept -> const char * {
    return "getaddrinfo";
}

auto GaiCategory::message(int value) const -> std::string {
    
#if defined(_WIN32) // In windows, the getaddrinfo return Win32 error codes
    return SystemError(value).toString();
#else
    return ::gai_strerror(value);
#endif

}

auto GaiCategory::instance() noexcept -> const GaiCategory & {
    static constinit GaiCategory instance;
    return instance;
}

auto AddressInfo::fromHostnameBlocking(std::string_view name, std::string_view service, std::optional<addrinfo_t> hints) -> IoResult<AddressInfo> {
    addrinfo_t *info = nullptr;
    int err = 0;

#if defined(_WIN32)
    auto wname = win32::toWide(name);
    auto wservice = win32::toWide(service);
    err = ::GetAddrInfoExW(
        wname.c_str(), 
        wservice.c_str(), 
        NS_ALL, 
        nullptr, 
        hints ? &hints.value() : nullptr, 
        &info, 
        nullptr, 
        nullptr, 
        nullptr, 
        nullptr
    );
#else
    std::string nameStr{name};
    std::string serviceStr{service};
    const auto *servicePtr = serviceStr.empty() ? nullptr : serviceStr.c_str();
    err = ::getaddrinfo(nameStr.c_str(), servicePtr, hints ? &hints.value() : nullptr, &info);
#endif // _WIN32

    if (err != 0) {

#ifdef EAI_SYSTEM
        if (err == EAI_SYSTEM) {
            return Err(SystemError::fromErrno());
        }
#endif // EAI_SYSTEM

        return Err(GaiError(err));
    }
    return AddressInfo(info);

}

auto AddressInfo::fromHostname(std::string_view name, std::string_view service, std::optional<addrinfo_t> hints) -> IoTask<AddressInfo> {

#if defined(_WIN32)
    struct Awaiter : public OVERLAPPED {
        auto await_ready() -> bool {
            auto callback = [](DWORD dwError, DWORD dwBytes, OVERLAPPED *_self) {
                auto self = static_cast<Awaiter *>(_self); // Post back to the executor thread
                self->suspend.wait();
                self->handle.executor().post(onComplete, self);
            };

            ::memset(static_cast<OVERLAPPED *>(this), 0, sizeof(OVERLAPPED));
            err = ::GetAddrInfoExW(
                name.c_str(), 
                service.c_str(), 
                NS_ALL, 
                nullptr, 
                hints ? &hints.value() : nullptr, 
                &info,
                nullptr, 
                this, 
                callback, 
                &namedHandle
            );
            return err != ERROR_IO_PENDING;
        }

        auto await_suspend(runtime::CoroHandle caller) {
            handle = caller;
            reg.register_<&Awaiter::onStopRequested>(caller.stopToken(), this);
            suspend.count_down(); // We are now suspended
        }

        auto await_resume() -> IoResult<AddressInfo> {
            if (err != 0) {
                return Err(GaiError(err));
            }
            return AddressInfo {info};
        } 

        auto onStopRequested() -> void {
            ::GetAddrInfoExCancel(&namedHandle);
        }

        static auto onComplete(void *_self) -> void {
            auto self = static_cast<Awaiter *>(_self);
            self->err = ::GetAddrInfoExOverlappedResult(self);
            if (self->err == ERROR_OPERATION_ABORTED) {
                self->handle.setStopped();
                return;                
            }
            self->handle.resume();
        }

        // Args
        std::wstring name;
        std::wstring service;
        std::optional<addrinfo_t> hints;

        // State
        runtime::CoroHandle handle;
        runtime::StopRegistration reg;
        std::latch suspend {1};
        HANDLE namedHandle = nullptr;
        addrinfo_t *info = nullptr;
        int err = 0;
    };

    if (::IsWindows8OrGreater()) { // We can use GetAddrInfoExW Async
        Awaiter awaiter;
        awaiter.name = win32::toWide(name);
        awaiter.service = win32::toWide(service);
        awaiter.hints = hints;
        co_return co_await awaiter;
    }

#elif defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34)) // glibc >= 2.34, use getaddrinfo_a
    std::string nameStr{name};
    std::string serviceStr{service};

    ::gaicb request {
        .ar_name = nameStr.c_str(),
        .ar_service = serviceStr.empty() ? nullptr : serviceStr.c_str(),
        .ar_request = hints ? &hints.value() : nullptr
    };
    struct Awaiter {
        auto await_ready() const noexcept { return false; }

        auto await_suspend(runtime::CoroHandle caller) {
            ::memset(&event, 0, sizeof(event));
            handle = caller;
            event.sigev_notify = SIGEV_THREAD; //< Use callback
            event.sigev_value.sival_ptr = this;
            event.sigev_notify_function = [](::sigval val) {
                auto *self = static_cast<Awaiter *>(val.sival_ptr);
                self->handle.schedule();
            };
            int ret = ::getaddrinfo_a(GAI_NOWAIT, &cb, 1, &event);
            reg.register_<&Awaiter::onStopRequested>(caller.stopToken(), this);
            if (ret != 0) { // Error happened
                handle.schedule();
            }
        }

        auto await_resume() const -> IoResult<AddressInfo> {
            auto err = ::gai_error(cb);
            if (err != 0) {
                return Err(GaiError(err));
            }
            return AddressInfo(cb->ar_result);
        }

        auto onStopRequested() const -> void {
            [[maybe_unused]] auto ret = ::gai_cancel(cb);
        }

        ::gaicb *cb;
        ::sigevent event;
        runtime::CoroHandle handle;
        runtime::StopRegistration reg;
    };
    co_return co_await Awaiter { .cb = &request };
#endif // __GLIBC__

    // Fallback to the synchronous version for platforms other than Windows and GNU/Linux.
    // This is because no native asynchronous implementation is available for these platforms.
    // We use thread pool to execute the blocking call.
    co_return co_await blocking([&]() {
        return fromHostnameBlocking(name, service, hints);
    });
}

ILIAS_NS_END
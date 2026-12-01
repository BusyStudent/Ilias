/**
 * @file cstdio.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief Wrapper for the standard input/output/error streams.
 * @version 0.1
 * @date 2026-03-01
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#pragma once

#include <ilias/io/fd_utils.hpp>
#include <ilias/io/context.hpp>
#include <ilias/io/error.hpp>
#include <ilias/io/ext.hpp>
#include <ilias/io/fd.hpp>

#if defined(_WIN32)
    #define ILIAS_STDIN_FILENO  ::GetStdHandle(STD_INPUT_HANDLE)
    #define ILIAS_STDOUT_FILENO ::GetStdHandle(STD_OUTPUT_HANDLE)
    #define ILIAS_STDERR_FILENO ::GetStdHandle(STD_ERROR_HANDLE)
#else
    #define ILIAS_STDIN_FILENO  STDIN_FILENO
    #define ILIAS_STDOUT_FILENO STDOUT_FILENO
    #define ILIAS_STDERR_FILENO STDERR_FILENO
#endif

ILIAS_EXPORT
ILIAS_NS_BEGIN

// Internal...
enum class StdioKind {
    In,
    Out,
    Err,
};

/**
 * @brief The implmentation of the standard input/output/error streams.
 * 
 * @tparam Kind 
 */
template <StdioKind Kind>
class StdioWrapper final : public StreamExt<StdioWrapper<Kind> > {
public:
    StdioWrapper(StdioWrapper &&) = default;
    StdioWrapper() = default;

    // Readable
    auto read(MutableBuffer buffer) -> IoTask<size_t> requires(Kind == StdioKind::In) {
        auto &h = handle();
        if (!h) {
            co_return Err(h.error());
        }
        co_return co_await h->read(buffer, std::nullopt);
    }

    // Writable
    auto write(Buffer buffer) -> IoTask<size_t> requires(Kind != StdioKind::In) {
        auto &h = handle();
        if (!h) {
            co_return Err(h.error());
        }
        co_return co_await h->write(buffer, std::nullopt);
    }

    auto shutdown() requires(Kind != StdioKind::In) {
        IoResult<void> value{};
        return just(value); // No-op
    }

    auto flush() -> IoTask<void> requires(Kind != StdioKind::In) {

#if defined(_WIN32)
        // https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-flushfilebuffers
        auto &h = handle();
        if (!h) {
            co_return Err(h.error());
        }
        if (!::FlushFileBuffers(h->fd())) {
            auto err = ::GetLastError();
            if (err == ERROR_INVALID_HANDLE && ::GetFileType(h->fd()) == FILE_TYPE_CHAR) {
                // We can't flush a 'real' console handle, so we treat it as success
                co_return {};
            }
            co_return Err(SystemError(err));
        }
#endif // _WIN32
        co_return {}; // No-op
    }

    // Get the file descriptor
    auto fd() const -> fd_t {
        auto &h = handle();
        if (!h) {
            return FileDescriptor::invalid();
        }
        return h->fd();
    }

    // Check the file descriptor is a tty
    auto isTty() const -> bool {
        auto &h = handle();
        if (!h) {
            return false;
        }
        return fd_utils::type(h->fd()) == IoDescriptor::Tty;
    }


    // Operators
    auto operator <=>(const StdioWrapper &) const noexcept = default;
    auto operator =(StdioWrapper &&) -> StdioWrapper & = default;

    // Check if the stream is valid
    explicit operator bool() const {
        return static_cast<bool>(handle());
    }

    static auto make() -> StdioWrapper {
        return {};
    }
private:
    auto handle() const -> IoResult<IoHandle<fd_t> > & { // Lazy initialization
        if (mHandle == Err(IoError::Ok)) {
            fd_t fd {};
            switch (Kind) {
                case StdioKind::In:  fd = ILIAS_STDIN_FILENO;  break;
                case StdioKind::Out: fd = ILIAS_STDOUT_FILENO; break;
                case StdioKind::Err: fd = ILIAS_STDERR_FILENO; break;
            }
            if (fd == FileDescriptor::invalid()) { // Invalid file descriptor
                mHandle = Err(IoError::BadFileDescriptor);   
            }
            else {
                mHandle = IoHandle<fd_t>::make(fd, IoDescriptor::Tty);
            }
        }
        return mHandle;
    }

    // IoHandle<fd_t> mHandle;
    mutable IoResult<IoHandle<fd_t> > mHandle = Err(IoError::Ok); // Using Ok to mark not initialized
};


// Standard streams
using Stdin  = StdioWrapper<StdioKind::In>;
using Stdout = StdioWrapper<StdioKind::Out>;
using Stderr = StdioWrapper<StdioKind::Err>;

ILIAS_NS_END
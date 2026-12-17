// INTERNAL!!!
/**
 * @file compiler.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief Compiler attribute detection
 * @version 0.1
 * @date 2026-12-16
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#pragma once

#include <ilias/detail/config.hpp>

// MARK: Bug
// GCC PR C++/124584:
// Destructors of tuple-protocol structured bindings may be skipped
// when they cross a coroutine suspension point.
// See more info: https://gcc.gnu.org/bugzilla/show_bug.cgi?id=124584
#if defined(__GNUC__) && !defined(__clang__)
    #if (__GNUC__ == 15 && __GNUC_MINOR__ <= 3) || (__GNUC__ == 16 && __GNUC_MINOR__ < 2)
        #warning "ilias: Your GCC version is affected by GCC PR C++/124584.           \
            Coroutine structured bindings may have incorrect object lifetime cleanup, \
            potentially causing deadlocks and undefined behavior.                     \
            Please upgrade to GCC 16.2+ or use GCC 14.x."
        #define ILIAS_GCC_PR124584_AFFECTED 
    #endif // __GNUC__ == 15 && __GNUC_MINOR__ <= 3) || (__GNUC__ == 16 && __GNUC_MINOR__ < 2)
#endif // __GNUC__

// MARK: Compiler
#if   defined(_MSC_VER)
    #define ILIAS_NO_UNIQUE_ADDRESS msvc::no_unique_address
    #define ILIAS_ATTRIBUTE(x)  __declspec(x)
    #define ILIAS_UNREACHABLE() __assume(0)
    #define ILIAS_TRAP()        __debugbreak()
#elif defined(__GNUC__)
    #define ILIAS_ATTRIBUTE(x)  __attribute__((x))
    #define ILIAS_UNREACHABLE() __builtin_unreachable()
    #define ILIAS_TRAP()        __builtin_trap()
#else
    #define ILIAS_ATTRIBUTE(x)  // no-op
    #define ILIAS_UNREACHABLE() ::abort()
    #define ILIAS_TRAP()        ::abort()
#endif // _MSC_VER

#if  !defined(ILIAS_NO_UNIQUE_ADDRESS)
    #define ILIAS_NO_UNIQUE_ADDRESS no_unique_address
#endif // ILIAS_NO_UNIQUE_ADDRESS

// Because clang-cl may define _MSC_VER, so we check it on here
#if  !defined(__GNUC__)
    #define ILIAS_GNUC(...) // no-op
#else
    #define ILIAS_GNUC(...) __VA_ARGS__
#endif // __GNUC__

// MARK: Exception
#if !defined(__cpp_exceptions) || defined(ILIAS_NO_EXCEPTIONS)
    #define ILIAS_TRY_EXCEPTION if constexpr(true)
    #define ILIAS_THROW(...) ::abort()
    #define ILIAS_CATCH(...) if constexpr(false)
#else
    #define ILIAS_TRY_EXCEPTION try
    #define ILIAS_THROW(...) throw(__VA_ARGS__)
    #define ILIAS_CATCH(...) catch(__VA_ARGS__)
#endif // __cpp_exceptions || ILIAS_NO_EXCEPTIONS

// MARK: HALO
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

#if __has_cpp_attribute(clang::coro_return_type)
    #define ILIAS_CORO_RETURN_TYPE clang::coro_return_type
#else
    #define ILIAS_CORO_RETURN_TYPE
#endif // __has_cpp_attribute(clang::coro_return_type)

#if __has_cpp_attribute(clang::coro_wrapper)
    #define ILIAS_CORO_WRAPPER clang::coro_wrapper
#else
    #define ILIAS_CORO_WRAPPER
#endif // __has_cpp_attribute(clang::coro_wrapper)

// MARK: GSL
#if __has_cpp_attribute(gsl::Pointer)
    #define ILIAS_GSL_POINTER(x) gsl::Pointer(x)
#else
    #define ILIAS_GSL_POINTER(x)
#endif // __has_cpp_attribute(gsl::Pointer)

#if __has_cpp_attribute(gsl::Owner)
    #define ILIAS_GSL_OWNER(x) gsl::Owner(x)
#else
    #define ILIAS_GSL_OWNER(x) 
#endif // __has_cpp_attribute(gsl::Owner)
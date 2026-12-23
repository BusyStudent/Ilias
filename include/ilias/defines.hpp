#pragma once

/**
  ___ _ _             ____              _   _                
 |_ _| (_) __ _ ___  |  _ \ _   _ _ __ | |_(_)_ __ ___   ___ 
  | || | |/ _` / __| | |_) | | | | '_ \| __| | '_ ` _ \ / _ \
  | || | | (_| \__ \ |  _ <| |_| | | | | |_| | | | | | |  __/
 |___|_|_|\__,_|___/ |_| \_\\__,_|_| |_|\__|_|_| |_| |_|\___|

 * @file defines.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief for defined some macros and basic platform detection
 * @version 0.3
 * @date 2024-07-18
 * 
 * @copyright Copyright (c) 2024
 * 
 */

#include <ilias/detail/config.hpp>
#include <ilias/detail/compiler.hpp>
#define _ILIAS_DEFINES_H_

// Platform detection
#if   defined(_WIN32)
    #define ILIAS_DLL_EXPORT ILIAS_ATTRIBUTE(dllexport)
    #define ILIAS_DLL_IMPORT ILIAS_ATTRIBUTE(dllimport)
    #define ILIAS_ERROR_T    std::uint32_t
    #define ILIAS_SOCKET_T   std::uintptr_t
    #define ILIAS_FD_T       void *
#elif defined(__linux__)
    #define ILIAS_DLL_EXPORT ILIAS_ATTRIBUTE(visibility("default"))
    #define ILIAS_DLL_IMPORT // no-op
    #define ILIAS_ERROR_T    int
    #define ILIAS_SOCKET_T   int
    #define ILIAS_FD_T       int
#else
    #error "Unsupported platform"
#endif // _WIN32

// Library mode
#if   defined(ILIAS_STATIC)    // Static library, no-op
    #define ILIAS_API
#elif defined(ILIAS_DLL)       // Dynamic library
    #if defined(_ILIAS_SOURCE) 
        #define ILIAS_API ILIAS_DLL_EXPORT
    #else
        #define ILIAS_API ILIAS_DLL_IMPORT
    #endif // _ILIAS_SOURCE
#else
    #error "Library mode not specified"
#endif // ILIAS_STATIC

// Module: export public declarations explicitly. A wholly public header can
// place ILIAS_EXPORT before ILIAS_NS_BEGIN; mixed headers export only their API
// declarations or public regions. Keep module export separate from ILIAS_API.
#if   defined(ILIAS_MODULE)
    #define ILIAS_EXPORT_BEGIN export {
    #define ILIAS_EXPORT_END }
    #define ILIAS_EXPORT export
#else
    #define ILIAS_EXPORT_BEGIN
    #define ILIAS_EXPORT_END
    #define ILIAS_EXPORT
#endif // ILIAS_MODULE

// Utils macro
#define ILIAS_NS_BEGIN namespace ilias {
#define ILIAS_NS_END }

// Assume macro
#define ILIAS_ASSUME(cond, ...) do {        \
        ILIAS_ASSERT(cond, ##__VA_ARGS__);  \
        if (!(cond)) {                      \
            ILIAS_UNREACHABLE();            \
        }                                   \
    } while (false)

// Import subpart
#include <ilias/detail/format.hpp>
#include <ilias/detail/assert.hpp>

// Import std headers
#if !defined(ILIAS_MODULE)
#include <cstdint>
#endif // ILIAS_MODULE

ILIAS_EXPORT
ILIAS_NS_BEGIN

// Basic platform types
using fd_t     = ILIAS_FD_T;
using error_t  = ILIAS_ERROR_T;
using socket_t = ILIAS_SOCKET_T;

// Forward declaration
template <typename T = void>
class Task;

template <typename T = void>
class Fiber;

template <typename T = void>
class Thread;

template <typename T>
class Generator;

ILIAS_NS_END

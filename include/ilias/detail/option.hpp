/**
 * @file option.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief Provides a void-safe wrapper for optional, FUCK void
 * @version 0.1
 * @date 2025-08-09
 * 
 * @copyright Copyright (c) 2025
 * 
 */

#pragma once
#include <ilias/defines.hpp>
#include <functional> // std::reference_wrapper
#include <concepts> // std::invocable
#include <optional> // std::optional
#include <variant> // std::monostate

ILIAS_NS_BEGIN

namespace detail {
    template <typename T>
    struct OptionImpl {
        using type = T;
    };

    // std::optional<T &> require C++26...
    template <typename T>
    struct OptionImpl<T &> {
        using type = std::reference_wrapper<T>;
    };

    template <>
    struct OptionImpl<void> {
        using type = std::monostate;
    };
} // namespace detail

// For replace the fucking void to std::monostate :( and the reference...
template <typename T>
using Option = std::optional<typename detail::OptionImpl<T>::type>;

// Create an option with 'value'
template <std::invocable Fn>
inline auto makeOption(Fn &&fn) -> Option<std::invoke_result_t<Fn> > {
    using T = std::invoke_result_t<Fn>;

    if  constexpr (std::is_void_v<T>) {
        fn();
        return std::monostate{};
    }
    else if constexpr (std::is_reference_v<T>) {
        return std::reference_wrapper<std::remove_reference_t<T> >{fn()};
    }
    else {
        return fn();
    }
}

// Unwrap an Option<T> 's value, if void, return the void
template <typename T>
inline auto unwrapOption(std::optional<T> opt) -> T {
    ILIAS_ASSUME(opt.has_value(), "The option should has value");
    return std::move(*opt);
}

template <typename T>
inline auto unwrapOption(std::optional<std::reference_wrapper<T> > opt) -> T & {
    ILIAS_ASSUME(opt.has_value(), "The option should has value");
    return opt->get();
}

inline auto unwrapOption(std::optional<std::monostate> opt) -> void {
    ILIAS_ASSUME(opt.has_value(), "The option should has value");
}


ILIAS_NS_END
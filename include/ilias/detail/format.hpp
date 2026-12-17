// INTERNAL!!!
/**
 * @file format.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief The format utils for std::format and fmtlib (optional features)
 * @version 0.1
 * @date 2026-08-14
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#pragma once

// Get the std
#include <version>
#include <concepts>
#include <string_view> // std::string_view

// Format check
#if   defined(ILIAS_USE_FMT)
    #define ILIAS_FMT_NAMESPACE ::fmt
    #include <fmt/format.h>
    #include <fmt/chrono.h>
#elif defined(__cpp_lib_format)
    #define ILIAS_FMT_NAMESPACE ::std
    #include <format>
#else
    #define ILIAS_NO_FORMAT
#endif // ILIAS_USE_FMT

// Formatter macro
#define ILIAS_FORMATTER(...)                               \
    template <>                                            \
    struct ilias::fmtlib::formatter<__VA_ARGS__> :         \
        ::ilias::detail::DefaultFormatter

// Mark a type is formattable, generate the fmtlib bridge and ostream operator<<.
// Invoke in an exported public region; the macro must not nest export declarations.
#define ILIAS_FORMATTABLE(...)                                                        \
    inline auto _ilias_implToString(const __VA_ARGS__ &t) {                           \
        return ::ilias::detail::toStringImpl(t);                                      \
    }                                                                                 \
                                                                                      \
    template <typename Stream> requires(                                              \
        requires(Stream &stream) { stream << std::string_view{}; }                    \
    )                                                                                 \
    inline auto operator <<(Stream &stream, const __VA_ARGS__ &t) -> decltype(auto) { \
        auto str = _ilias_implToString(t);                                            \
        return stream << std::string_view{str};                                       \
    }

// Impl the formatter for IntoString concept
ILIAS_NS_BEGIN

#if !defined(ILIAS_NO_FORMAT)
// MARK: Formatting
namespace fmtlib = ILIAS_FMT_NAMESPACE;

// Formatter with default parse and redirect some formatting function to the fmtlib namespace
namespace detail {

// The Helper class for formatting (compatible with fmtlib::formatter and std::formatter)
struct DefaultFormatter {
    using format_parse_context = fmtlib::format_parse_context;
    using format_context = fmtlib::format_context;

    constexpr auto parse(auto &ctxt) const noexcept {
        return ctxt.begin();
    }

    // Redirect the format_to
    template <typename It, typename ...Args>
    static auto format_to(It &&it, fmtlib::format_string<Args...> fmt, Args &&...args) { // NOLINT
        return fmtlib::format_to(it, fmt, std::forward<Args>(args)...);
    }

    // Redirect the format
    template <typename ...Args>
    static auto format(fmtlib::format_string<Args...> fmt, Args &&...args) {
        return fmtlib::format(fmt, std::forward<Args>(args)...);
    }
};

#if __cpp_lib_format_ranges >= 202207L // P2286
template <typename T, typename Char>
concept Formattable = std::formattable<T, Char>;
#else
// Fallback implementation for fmtlib::formattable
template <typename T, typename Char>
concept Formattable = std::is_default_constructible_v<fmtlib::formatter<T, Char> >;
#endif // __cpp_lib_format_ranges >= 202207L

} // namespace detail

#endif // ILIAS_NO_FORMAT

// MARK: ToString
namespace detail {

// Generic toString implementation, used by macros
template <typename T>
inline auto toStringImpl(const T &t) {
    if constexpr (requires { t.toString(); }) {
        return t.toString();
    }
    else if constexpr (requires { toString(t); }) {
        return toString(t);
    }
    else {
        static_assert(sizeof(T) == 0, "The type is not formattable");
    }
}

} // namespace detail

// Common Concepts
template <typename T>
concept IntoString = requires (const T &t) {
    { _ilias_implToString(t) } -> std::convertible_to<std::string_view>;
};

ILIAS_NS_END

#if !defined(ILIAS_NO_FORMAT)
// Make formatter for all type with InfoString concept
template <ilias::IntoString T>
class ilias::fmtlib::formatter<T> { // NOLINT(bugprone-std-namespace-modification)
public:
    constexpr auto parse(auto &ctxt) {
        return mInner.parse(ctxt);
    }

    auto format(const T &value, auto &ctxt) const {
        auto str = _ilias_implToString(value);
        return mInner.format(std::string_view{str}, ctxt);
    }
private:
    ilias::fmtlib::formatter<std::string_view> mInner;
};
#endif // ILIAS_NO_FORMAT

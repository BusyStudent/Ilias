/**
 * @file endpoint.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief For wrapping sockaddr_storage
 * @version 0.1
 * @date 2024-07-18
 * 
 * @copyright Copyright (c) 2024
 * 
 */

#pragma once

#include <ilias/detail/overloads.hpp> // Overloads
#include <ilias/net/address.hpp>
#include <ilias/net/system.hpp>
#include <ilias/result.hpp>
#include <charconv> // std::from_chars
#include <concepts>
#include <cstring>
#include <compare>
#include <variant>

ILIAS_EXPORT
ILIAS_NS_BEGIN

/**
 * @brief The concept of endpoint
 * 
 * @tparam T 
 */
template <typename T>
concept Endpoint = requires(T t) {
    t.family();
    t.data();
    t.length();
};

template <typename T>
concept MutableEndpoint = requires(T t) {
    t.family();
    t.data();
    t.bufsize();
};

/**
 * @brief The endpoint of a unix domain socket
 * 
 */
class UnixEndpoint : public ::sockaddr_un {
public:
    constexpr UnixEndpoint() = default;

    /**
     * @brief Construct a new Unix Endpoint object by raw ::sockaddr_un
     * 
     * @param addr The network-format unix endpoint address
     */
    constexpr UnixEndpoint(::sockaddr_un addr) : ::sockaddr_un{addr} {}

    /**
     * @brief Construct a new Unix Endpoint object based on path
     * 
     * @param path The path of the unix endpoint (must be shorter than sizeof(sun_path) - 1)
     */
    UnixEndpoint(std::string_view path) : ::sockaddr_un{} {
        auto maxlen = sizeof(sun_path) - 1;
        auto len = path.size() >= maxlen ? maxlen : path.size();
        ::memcpy(sun_path, path.data(), len);
        sun_path[len] = '\0';
        sun_family = AF_UNIX;
    }

    template <size_t N>
    UnixEndpoint(const char (&path)[N]) : ::sockaddr_un{} {
        static_assert(N < sizeof(sun_path), "The path is too long!");
        ::memcpy(sun_path, path, N - 1);
        sun_path[N] = '\0';
        sun_family = AF_UNIX;
    }

    // Impl Endpoint
    /**
     * @brief Get the data of the endpoint
     * 
     * @return void* 
     */
    auto data() -> void * {
        return this;
    }

    /**
     * @brief Get the data of the endpoint
     * 
     * @return const void* 
     */
    auto data() const -> const void * {
        return this;
    }

    /**
     * @brief Get the family of the endpoint
     * 
     * @return int 
     */
    auto family() const -> int {
        return AF_UNIX;
    }

    /**
     * @brief Get the length of the endpoint
     * 
     * @return socklen_t 
     */
    auto length() const -> ::socklen_t {
        return sizeof(::sockaddr_un);
    }

    /**
     * @brief Get the maximum buffer size of the endpoint
     * 
     * @return socklen_t 
     */
    auto bufsize() const -> ::socklen_t {
        return sizeof(::sockaddr_un);
    }

    /**
     * @brief Get the path of the endpoint
     * 
     * @return std::string_view 
     */
    auto path() const -> std::string_view {
        if (!isValid()) {
            return {};
        }
        if (isAbstract()) {
            return {sun_path, sizeof(sun_path)};
        }
        return {sun_path, ::strnlen(sun_path, sizeof(sun_path))};
    }

    /**
     * @brief Convert the endpoint to string
     * 
     * @return std::string 
     */
    auto toString() const -> std::string {
        return std::string{path()};
    }

    /**
     * @brief Check if the endpoint is valid
     * 
     * @return true 
     * @return false 
     */
    auto isValid() const -> bool {
        return sun_family == AF_UNIX;
    }

    /**
     * @brief Check if the endpoint is abstract path
     * 
     * @return true 
     * @return false 
     */
    auto isAbstract() const -> bool {
        return sun_path[0] == '\0';
    }

    // Operator
    auto operator ==(const UnixEndpoint &rhs) const -> bool {
        return path() == rhs.path();
    }

    /**
     * @brief Parse a string to unix endpoint
     * 
     * @param path 
     * @return Result<UnixEndpoint> 
     */
    static auto fromString(std::string_view path) -> Result<UnixEndpoint, std::errc> {
        if (path.size() >= sizeof(sun_path)) {
            return Err(std::errc::invalid_argument);
        }
        return UnixEndpoint{path};
    }

        /**
     * @brief Copy endpoint from network-format data
     * 
     * @param buf network-format data, must be at least sizeof(::sockaddr_un)
     * @return UnixEndpoint 
     */
    static auto fromBytes(Buffer buf) -> Result<UnixEndpoint, std::errc> {
        if (buf.size() < sizeof(::sockaddr_un)) {
            return Err(std::errc::invalid_argument);
        }
        ::sockaddr_un addr;
        ::memcpy(&addr, buf.data(), sizeof(::sockaddr_un));
        return UnixEndpoint{addr};
    }
};

/**
 * @brief The endpoint of internet4 socket
 * 
 */
class IPEndpoint4 : public ::sockaddr_in {
public:
    constexpr IPEndpoint4(const IPEndpoint4 &) = default;

    /**
     * @brief Construct a new IPEndpoint4 object
     * 
     * @param addr The network-format ipv4 endpoint (must be valid)
     */
    constexpr IPEndpoint4(::sockaddr_in addr) : ::sockaddr_in{addr} {
        ILIAS_ASSERT(addr.sin_family == AF_INET, "sin_family is not AF_INET");
    }

    /**
     * @brief Construct a new IPEndpoint4 object
     *
     * @param addr The addr in network byte order
     * @param port The port number in host byte order
     * 
     */
    constexpr IPEndpoint4(::in_addr addr, uint16_t port) : ::sockaddr_in{.sin_family = AF_INET} {
        sin_addr = addr;
        sin_port = hostToNetwork(port);
    }

    /**
     * @brief Get the address part of the endpoint
     * 
     * @return IPAddress4 
     */
    auto address() const -> IPAddress4 {
        return sin_addr;
    }

    /**
     * @brief Get the port part of the endpoint
     * 
     * @return uint16_t 
     */
    auto port() const -> uint16_t {
        return networkToHost(sin_port);
    }

    // Impl Endpoint
    /**
     * @brief Get the family of the endpoint
     * 
     * @return int 
     */
    auto family() const -> int {
        return AF_INET;
    }

    /**
     * @brief Get the data storage of the endpoint
     * 
     * @return const ::sockaddr_in* 
     */
    auto data() const -> const ::sockaddr_in * {
        return this;
    }

    /**
     * @brief Get the length of the endpoint
     * 
     * @return ::socklen_t 
     */
    auto length() const -> ::socklen_t {
        return sizeof(::sockaddr_in);
    }

    /**
     * @brief Convert the endpoint to string
     * 
     * @return std::string 
     */
    auto toString() const -> std::string {
        std::string s;
        s += address().toString();
        s += ':';
        s += std::to_string(port());
        return s;
    }

    // Operator
    auto operator ==(const IPEndpoint4 &rhs) const -> bool {
        return address() == rhs.address() && sin_port == rhs.sin_port;
    }

    auto operator <=>(const IPEndpoint4 &rhs) const {
        if (address() != rhs.address()) {
            return address() <=> rhs.address();
        }
        if (sin_port != rhs.sin_port) { // Compared in network order
            return sin_port <=> rhs.sin_port;
        }
        return std::strong_ordering::equal;
    }

    /**
     * @brief Copy endpoint from network-format data
     * 
     * @param buf 
     * @return Result<IPEndpoint4, std::errc> 
     */
    static auto fromBytes(Buffer buf) -> Result<IPEndpoint4, std::errc> {
        if (buf.size() < sizeof(::sockaddr_in)) {
            return Err(std::errc::invalid_argument);
        }
        ::sockaddr_in addr;
        ::memcpy(&addr, buf.data(), sizeof(::sockaddr_in));
        if (addr.sin_family != AF_INET) {
            return Err(std::errc::invalid_argument);
        }
        return IPEndpoint4{addr};
    }
};

/**
 * @brief The endpoint of internet6 socket
 * 
 */
class IPEndpoint6 : public ::sockaddr_in6 {
public:
    constexpr IPEndpoint6(const IPEndpoint6 &) = default;

    /**
     * @brief Construct a new IPEndpoint6 object
     * 
     * @param addr The network-format ipv6 endpoint (must be valid)
     */
    constexpr IPEndpoint6(::sockaddr_in6 addr) : ::sockaddr_in6{addr} {
        ILIAS_ASSERT(addr.sin6_family == AF_INET6, "sin6_family is not AF_INET6");
    }

    /**
     * @brief Construct a new IPEndpoint4 object
     *
     * @param addr The addr in network byte order
     * @param port The port number in host byte order
     * @param scopeId The scope id (default = 0)
     * 
     */
    constexpr IPEndpoint6(::in6_addr addr, uint16_t port, uint32_t scopeId = 0) : ::sockaddr_in6{.sin6_family = AF_INET6} {
        sin6_addr = addr;
        sin6_scope_id = scopeId;
        sin6_port = hostToNetwork(port);
    }
    /**
     * @brief Get the address part of the endpoint
     * 
     * @return IPAddress6 
     */
    auto address() const -> IPAddress6 {
        return sin6_addr;
    }

    /**
     * @brief Get the port part of the endpoint (host byte order)
     * 
     * @return uint16_t 
     */
    auto port() const -> uint16_t {
        return networkToHost(sin6_port);
    }

    // Impl Endpoint
    /**
     * @brief Get the family of the endpoint
     * 
     * @return int 
     */
    auto family() const -> int {
        return AF_INET6;
    }

    /**
     * @brief Get the data storage of the endpoint
     * 
     * @return const ::sockaddr_in6* 
     */
    auto data() const -> const ::sockaddr_in6 * {
        return this;
    }

    /**
     * @brief Get the length of the endpoint
     * 
     * @return ::socklen_t 
     */
    auto length() const -> ::socklen_t {
        return sizeof(::sockaddr_in6);
    }

    /**
     * @brief Get the scope id of the endpoint
     * 
     * @return uint32_t 
     */
    auto scopeId() const -> uint32_t {
        return sin6_scope_id;
    }
    
    /**
     * @brief Convert the endpoint to string
     * 
     * @return std::string 
     */
    auto toString() const -> std::string {
        // TODO: Maybe we need add scopeId?
        std::string s;
        s += '[';
        s += address().toString();
        s += ']';
        s += ':';
        s += std::to_string(port());
        return s;
    }

    // Operator
    auto operator ==(const IPEndpoint6 &rhs) const -> bool {
        return address() == rhs.address() && 
            scopeId() == rhs.scopeId() &&
            sin6_port == rhs.sin6_port;
    }

    auto operator <=>(const IPEndpoint6 &rhs) const {
        if (address() != rhs.address()) {
            return address() <=> rhs.address();
        }
        if (scopeId() != rhs.scopeId()) {
            return scopeId() <=> rhs.scopeId();
        }
        if (sin6_port != rhs.sin6_port) {
            return sin6_port <=> rhs.sin6_port;
        }
        return std::strong_ordering::equal;
    }

    /**
     * @brief Copy endpoint from network-format data
     * 
     * @param buf 
     * @return Result<IPEndpoint6, std::errc> 
     */
    static auto fromBytes(Buffer buf) -> Result<IPEndpoint6, std::errc> {
        if (buf.size() < sizeof(::sockaddr_in6)) {
            return Err(std::errc::invalid_argument);
        }
        ::sockaddr_in6 addr;
        ::memcpy(&addr, buf.data(), sizeof(::sockaddr_in6));
        if (addr.sin6_family != AF_INET6) {
            return Err(std::errc::invalid_argument);
        }
        return IPEndpoint6{addr};
    }
};


/**
 * @brief The endpoint of a internet socket (ipv4 or ipv6 or invalid).
 * 
 */
class IPEndpoint {
public:
    constexpr IPEndpoint() = default;
    constexpr IPEndpoint(const IPEndpoint &) = default;

    /**
     * @brief Construct a new IPEndpoint object
     * 
     * @param addr The network-format ipv4 endpoint
     */
    constexpr IPEndpoint(::sockaddr_in addr) : mAddr4{addr} {}

    /**
     * @brief Construct a new IPEndpoint object
     * 
     * @param addr The network-format ipv6 endpoint
     */
    constexpr IPEndpoint(::sockaddr_in6 addr) : mAddr6{addr} {}

    /**
     * @brief Construct a new IPEndpoint object by string
     * 
     * @param str The endpoint in string format (address4:port) or ([address6]:port)
     */
    template <typename T> requires (std::convertible_to<T, std::string_view>)
    IPEndpoint(const T &str) : IPEndpoint{fromString(str).value_or(IPEndpoint{})} {}

    /**
     * @brief Construct a new IPEndpoint object by address and port
     * 
     * @param addr The wrapped ipv4/ipv6 address
     * @param port The port number in host byte order
     */
    IPEndpoint(const IPAddress &addr, uint16_t port) {
        *this = std::visit(Overloads {
            [&](IPAddress4 addr) -> IPEndpoint { return IPEndpoint4{addr, port}; },
            [&](IPAddress6 addr) -> IPEndpoint { return IPEndpoint6{addr, port}; },
            [&](std::monostate) -> IPEndpoint { return {}; }
        }, addr.toVariant());
    }


    /**
     * @brief Convert endpoint to string
     * 
     * @return std::string (ip:port) on ipv4, ([ip]:port) on ipv6
     */
    auto toString() const -> std::string {
        switch (family()) {
            case AF_INET: return IPEndpoint4{cast<::sockaddr_in>()}.toString();
            case AF_INET6: return IPEndpoint6{cast<::sockaddr_in6>()}.toString();
            default: return {};
        }
    }

    /**
     * @brief Convert the endpoint to an variant that represent the endpoint
     * 
     * @return std::variant<std::monostate, IPEndpoint4, IPEndpoint6> 
     */
    auto toVariant() const -> std::variant<std::monostate, IPEndpoint4, IPEndpoint6> {
        switch (family()) {
            case AF_INET: return IPEndpoint4{cast<::sockaddr_in>()};
            case AF_INET6: return IPEndpoint6{cast<::sockaddr_in6>()};
            default: return std::monostate{};
        }
    }

    /**
     * @brief Get The address part of endpoint
     * 
     * @return IPAddress 
     */
    auto address() const -> IPAddress {
        switch (family()) {
            case AF_INET: return IPAddress{cast<::sockaddr_in>().sin_addr};
            case AF_INET6: return IPAddress{cast<::sockaddr_in6>().sin6_addr};
            default: return IPAddress{};
        }
    }

    /**
     * @brief Get the address part of endpoint and cast to IPv4
     * 
     * @return IPAddress4 
     */
    auto address4() const -> IPAddress4 {
        ILIAS_ASSERT(family() == AF_INET);
        return cast<::sockaddr_in>().sin_addr;
    }

    /**
     * @brief Get the address part of endpoint and cast to IPv6
     * 
     * @return IPAddress6 
     */
    auto address6() const -> IPAddress6 {
        ILIAS_ASSERT(family() == AF_INET6);
        return cast<::sockaddr_in6>().sin6_addr;
    }

    /**
     * @brief Get the endpoint of the IPv4
     * 
     * @return IPEndpoint4 
     */
    auto endpoint4() const -> IPEndpoint4 {
        ILIAS_ASSERT(family() == AF_INET);
        return cast<::sockaddr_in>();
    }

    /**
     * @brief Get the endpoint of the IPv6
     * 
     * @return IPEndpoint6 
     */
    auto endpoint6() const -> IPEndpoint6 {
        ILIAS_ASSERT(family() == AF_INET6);
        return cast<::sockaddr_in6>();
    }

    /**
     * @brief Get the port part of the endpoint
     * 
     * @return uint16_t 
     */
    auto port() const -> uint16_t {
        switch (family()) {
            case AF_INET: return networkToHost(cast<::sockaddr_in>().sin_port);
            case AF_INET6: return networkToHost(cast<::sockaddr_in6>().sin6_port);
            default: return 0;
        }
    }

    // Impl Endpoint
    /**
     * @brief Get the endpoint length in bytes
     * 
     * @return socklen_t 
     */
    auto length() const -> socklen_t {
        switch (family()) {
            case AF_INET: return sizeof(::sockaddr_in);
            case AF_INET6: return sizeof(::sockaddr_in6);
            default: return 0;
        }
    }

    /**
     * @brief Get the family of the endpoint
     * 
     * @return int 
     */
    auto family() const -> int {
        return mData.sa_family;
    }

    /**
     * @brief Get the raw data pointer of the endpoint
     * 
     * @return const void* 
     */
    auto data() const -> const void * {
        return &mData;
    }

    /**
     * @brief Get the raw data pointer of the endpoint
     * 
     * @return void* 
     */
    auto data() -> void * {
        return &mData;
    }

    /**
     * @brief Cast to network-format data to another typr
     * 
     * @tparam T 
     * @return const T& 
     */
    template <typename T>
    auto cast() const -> const T & {
        return reinterpret_cast<const T &>(mData);
    }

    /**
     * @brief Cast to network-format data to another typr
     * 
     * @tparam T 
     * @return T& 
     */
    template <typename T>
    auto cast() -> T & {
        return reinterpret_cast<T &>(mData);
    }

    /**
     * @brief Check if the endpoint is valid
     * 
     * @return true 
     * @return false 
     */
    auto isValid() const -> bool {
        return family() != AF_UNSPEC;
    }

    /**
     * @brief Get the maximum buffer size of the endpoint (the max sizeof address you can store in it)
     * 
     * @return socklen_t 
     */
    auto bufsize() const -> socklen_t {
        static_assert(sizeof(::sockaddr_in6) >= sizeof(::sockaddr_in));
        return sizeof(::sockaddr_in6);
    }

    /**
     * @brief Compare two ip endpoint
     * 
     * @param other 
     */
    auto operator ==(const IPEndpoint &other) const {
        return toVariant() == other.toVariant();
    }

    /**
     * @brief Compare two ip endpoint
     * 
     * @param other
     * @return std::strong_ordering
     */
    auto operator <=>(const IPEndpoint &other) const {
        return toVariant() <=> other.toVariant();
    }

    /**
     * @brief Parse endpoint from string
     * 
     * @param buffer The endpoint in string format (address4:port) or ([address6]:port)
     * @return Result<IPEndpoint> 
     */
    static auto fromString(std::string_view buffer) -> Result<IPEndpoint, std::errc> {
        // Split to addr and port
        auto pos = buffer.rfind(':');
        if (pos == std::string_view::npos || pos < 4) { // 4 is the minimum length of [::]:port
            return Err(std::errc::invalid_argument);
        }

        // Parse the port
        auto portStr = buffer.substr(pos + 1);
        uint16_t port = 0;
        if (auto [ptr, ec] = std::from_chars(portStr.data(), portStr.data() + portStr.size(), port); ec != std::errc{}) {
            return Err(ec);
        }
        else if (ptr != portStr.data() + portStr.size()) { // The port may contain non-numeric characters like [::]:20char
            return Err(std::errc::invalid_argument);
        }

        // Parse the address
        auto addrStr = buffer.substr(0, pos);
        if (addrStr.front() == '[' && addrStr[pos - 1] == ']') {
            // IPV6
            addrStr = addrStr.substr(1, pos - 2);
        }
        ILIAS_TRY(auto addr, IPAddress::fromString(addrStr));
        return IPEndpoint{addr, port};
    }

    /**
     * @brief Copy endpoint from network-format data
     * 
     * @param buf network-format data, must be at least sizeof(::sockaddr_in) or sizeof(::sockaddr_in6)
     * @return IPEndpoint 
     */
    static auto fromBytes(Buffer buf) -> Result<IPEndpoint, std::errc> {
        switch (buf.size()) {
            case sizeof(::sockaddr_in): {
                ILIAS_TRY(auto endpoint, IPEndpoint4::fromBytes(buf));
                return endpoint;
            }
            case sizeof(::sockaddr_in6): {
                ILIAS_TRY(auto endpoint, IPEndpoint6::fromBytes(buf));
                return endpoint;
            }
            default: return Err(std::errc::invalid_argument);
        }
    }

    /**
     * @brief Check if the endpoint is valid
     * 
     * @return true 
     * @return false 
     */
    explicit operator bool() const noexcept {
        return isValid();
    }
private:
    union {
        ::sockaddr     mData { .sa_family = AF_UNSPEC };
        ::sockaddr_in  mAddr4;
        ::sockaddr_in6 mAddr6;
    };
};

/**
 * @brief A const view of an endpoint
 * 
 */
class EndpointView {
public:
    /**
     * @brief Construct a new empty Endpoint View object
     * 
     */
    EndpointView() = default;

    /**
     * @brief Construct a new empty Endpoint View object
     * 
     */
    EndpointView(std::nullptr_t) : mAddr(nullptr), mLength(0) { }

    /**
     * @brief Construct a new Endpoint View object
     * 
     * @param addr The pointer to the endpoint
     * @param len The length to the endpoint
     */
    EndpointView(const ::sockaddr *addr, ::socklen_t len) : mAddr(addr), mLength(len) { }

    /**
     * @brief Construct a new Endpoint View object from any endpoint like object
     * 
     * @tparam T must has Endpoint concept
     * @param ep The const reference to the endpoint
     */
    template <Endpoint T>
    EndpointView(const T &ep) : mAddr(reinterpret_cast<const ::sockaddr*>(ep.data())), mLength(ep.length()) { }

    /**
     * @brief Construct a new Endpoint View object from any endpoint like object's ptr
     * 
     * @tparam T must has Endpoint concept
     * @param ep The const pointer to the endpoint (can be nullptr)
     */
    template <Endpoint T>
    EndpointView(T *ep) {
        if (ep) {
            mAddr = reinterpret_cast<const ::sockaddr*>(ep->data());
            mLength = ep->length();
        }
    }

    /**
     * @brief Construct a new Endpoint View object by copying from another view
     * 
     */
    EndpointView(const EndpointView &) = default;

    /**
     * @brief Get the data pointer to the endpoint
     * 
     * @return const ::sockaddr* 
     */
    auto data() const -> const ::sockaddr * {
        return mAddr;
    }

    /**
     * @brief Get the length of the endpoint
     * 
     * @return ::socklen_t 
     */
    auto length() const -> ::socklen_t {
        return mLength;
    }

    /**
     * @brief Compare with another EndpointView
     * 
     */
    auto operator <=>(const EndpointView &) const noexcept = default;

    /**
     * @brief Check if the view is not empty
     * 
     * @return true 
     * @return false 
     */
    explicit operator bool() const noexcept {
        return mAddr != nullptr;
    }
private:
    const ::sockaddr *mAddr = nullptr;
    ::socklen_t       mLength = 0;
};

/**
 * @brief A view for receiving endpoint's data
 * 
 */
class MutableEndpointView {
public:
    /**
     * @brief Construct a new empty Mutable Endpoint View object
     * 
     */
    MutableEndpointView() = default;

    /**
     * @brief Construct a new empty Mutable Endpoint View object
     * 
     */
    MutableEndpointView(std::nullptr_t) {}

    /**
     * @brief Construct a new Mutable Endpoint View object
     * 
     * @param addr The pointer to the mutable endpoint
     * @param bufsize The max buffer size of the endpoint to store
     */
    MutableEndpointView(::sockaddr *addr, ::socklen_t bufsize) : mAddr(addr), mBufSize(bufsize) { }

    /**
     * @brief Construct a new Endpoint View object from any endpoint like object
     * 
     * @tparam T must has Endpoint concept
     * @param ep The mutable reference to the endpoint
     */
    template <MutableEndpoint T>
    MutableEndpointView(T &ep) : mAddr(reinterpret_cast<::sockaddr*>(ep.data())), mBufSize(ep.bufsize()) { }

    /**
     * @brief Construct a new Endpoint View object from any endpoint like object's ptr
     * 
     * @tparam T must has Endpoint concept
     * @param ep The mutable pointer to the endpoint (can be nullptr)
     */
    template <MutableEndpoint T>
    MutableEndpointView(T *ep) {
        if (ep) {
            mAddr = reinterpret_cast<::sockaddr*>(ep->data());
            mBufSize = ep->bufsize();
        }
    }

    /**
     * @brief Construct a new Mutable Endpoint View object by copying from another view
     * 
     */
    MutableEndpointView(const MutableEndpointView &) = default;

    /**
     * @brief Get the data pointer to the endpoint
     * 
     */
    auto data() const -> ::sockaddr * {
        return mAddr;
    }

    /**
     * @brief Get the bufsize of the endpoint
     * 
     * @return ::socklen_t 
     */
    auto bufsize() const -> ::socklen_t {
        return mBufSize;
    }

    /**
     * @brief Compare with another MutableEndpointView
     * 
     */
    auto operator <=>(const MutableEndpointView &) const noexcept = default;

    /**
     * @brief Check if the view is not empty
     * 
     * @return true 
     * @return false 
     */
    explicit operator bool() const noexcept {
        return mAddr != nullptr;
    }
private:
    ::sockaddr *mAddr = nullptr;
    ::socklen_t mBufSize = 0;
};

// Mark all formattable
ILIAS_FORMATTABLE(IPEndpoint);
ILIAS_FORMATTABLE(IPEndpoint4);
ILIAS_FORMATTABLE(IPEndpoint6);
ILIAS_FORMATTABLE(UnixEndpoint);

ILIAS_NS_END

// Interop with std
template <>
struct std::hash<ilias::UnixEndpoint> {
    auto operator()(const ilias::UnixEndpoint &endpoint) const noexcept -> size_t {
        return std::hash<std::string_view>{}(endpoint.path());
    }
};

template <>
struct std::hash<ilias::IPEndpoint4> {
    auto operator()(const ilias::IPEndpoint4 &endpoint) const noexcept -> size_t {
        // IPAddress4 is uint32_t
        // port is uint16_t
        // combine to uint64_t
        auto val = 
            static_cast<uint64_t>(endpoint.address().toUint32NetworkOrder()) << 16 |
            static_cast<uint64_t>(endpoint.sin_port); // Use the network order
        return std::hash<uint64_t>{}(val);
    }
};

template <>
struct std::hash<ilias::IPEndpoint6> {
    auto operator()(const ilias::IPEndpoint6 &endpoint) const noexcept -> size_t {
        auto combine = [](size_t &seed, auto val) {
            std::hash<decltype(val)> hasher;
            seed ^= hasher(val) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        };

        // Hash combine
        size_t cur = 0;
        combine(cur, endpoint.address());
        combine(cur, endpoint.sin6_port);
        combine(cur, endpoint.sin6_scope_id);
        return cur;
    }
};

template <>
struct std::hash<ilias::IPEndpoint> {
    auto operator()(const ilias::IPEndpoint &endpoint) const noexcept -> size_t {
        auto var = endpoint.toVariant();
        return std::hash<decltype(var)>{}(var);
    }
};

// Formatter for endpoints... (maybe faster?) 
#if !defined(ILIAS_NO_FORMAT)
ILIAS_FORMATTER(ilias::UnixEndpoint) {
    auto format(const ilias::UnixEndpoint &endpoint, auto &ctxt) const {
        return format_to(ctxt.out(), "{}", endpoint.path());
    }
};

ILIAS_FORMATTER(ilias::IPEndpoint4) {
    auto format(const ilias::IPEndpoint4 &endpoint, auto &ctxt) const {
        return format_to(ctxt.out(), "{}:{}", endpoint.address(), endpoint.port());
    }
};

ILIAS_FORMATTER(ilias::IPEndpoint6) {
    auto format(const ilias::IPEndpoint6 &endpoint, auto &ctxt) const {
        return format_to(ctxt.out(), "[{}]:{}", endpoint.address(), endpoint.port());
    }
};

ILIAS_FORMATTER(ilias::IPEndpoint) {
    auto format(const ilias::IPEndpoint &endpoint, auto &ctxt) const {
        auto it = ctxt.out();
        switch (endpoint.family()) {
            case AF_INET: return format_to(it, "{}", endpoint.endpoint4());
            case AF_INET6: return format_to(it, "{}", endpoint.endpoint6());
            default: return it; // Invalid, as empty string
        }
    }
};

// Debug use
ILIAS_FORMATTER(ilias::EndpointView) {
    auto format(const ilias::EndpointView &endpoint, auto &ctxt) const {
        if (!endpoint) {
            return format_to(ctxt.out(), "EndpointView(null)");
        }
        auto buf = ilias::makeBuffer(endpoint.data(), endpoint.length());
        auto family = endpoint.data()->sa_family;
        switch (family) {
            case AF_INET6:
            case AF_INET: return format_to(ctxt.out(), "EndpointView({})", ilias::IPEndpoint::fromBytes(buf).value());
            case AF_UNIX: return format_to(ctxt.out(), "EndpointView({})", ilias::UnixEndpoint::fromBytes(buf).value());
            default: return format_to(ctxt.out(), "EndpointView(.family = {}, .len = {})", family, buf.size());
        }
    }
};

ILIAS_FORMATTER(ilias::MutableEndpointView) {
    auto format(const ilias::MutableEndpointView &endpoint, auto &ctxt) const {
        if (!endpoint) {
            return format_to(ctxt.out(), "MutableEndpointView(null)");
        }
        return format_to(ctxt.out(), "MutableEndpointView(.ptr = {}, .bufsize = {})", static_cast<void *>(endpoint.data()), endpoint.bufsize());
    }
};
#endif // ILIAS_NO_FORMAT
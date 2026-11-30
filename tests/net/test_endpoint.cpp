#include <ilias/net/endpoint.hpp>
#include <ilias/testing.hpp>
#include <unordered_set>
using namespace ilias;

// Check concept
static_assert(Endpoint<IPEndpoint4>);
static_assert(Endpoint<IPEndpoint6>);
static_assert(Endpoint<IPEndpoint>);

// Mutable check
static_assert(MutableEndpoint<IPEndpoint>);

TEST(Endpoint4, Construct) { // NOLINT
    IPEndpoint4 endpoint{IPAddress4::loopback(), 80};
    EXPECT_EQ(endpoint.address(), IPAddress4::loopback());
    EXPECT_EQ(endpoint.port(), 80);
}

TEST(Endpoint4, Hash) { // NOLINT
    std::unordered_set<IPEndpoint4> ipsets{};
    ipsets.insert({IPAddress4::loopback(), 80});
    ipsets.insert({IPAddress4::broadcast(), 80});

    EXPECT_TRUE(ipsets.contains({IPAddress4::loopback(), 80}));
    EXPECT_TRUE(ipsets.contains({IPAddress4::broadcast(), 80}));
    EXPECT_FALSE(ipsets.contains({IPAddress4::any(), 80}));
}

TEST(Endpoint4, ToString) { // NOLINT
    IPEndpoint4 endpoint{IPAddress4::loopback(), 80};
    EXPECT_EQ(endpoint.toString(), "127.0.0.1:80");
}

TEST(Endpoint6, Construct) { // NOLINT
    IPEndpoint6 endpoint{IPAddress6::loopback(), 80};
    EXPECT_EQ(endpoint.address(), IPAddress6::loopback());
    EXPECT_EQ(endpoint.port(), 80);
    EXPECT_EQ(endpoint.scopeId(), 0);

    IPEndpoint6 endpoint2{IPAddress6::any(), 80, 42}; // with scope id
    EXPECT_EQ(endpoint2.address(), IPAddress6::any());
    EXPECT_EQ(endpoint2.port(), 80);
    EXPECT_EQ(endpoint2.scopeId(), 42);
}

TEST(Endpoint6, Hash) { // NOLINT
    std::unordered_set<IPEndpoint6> ipsets{};
    ipsets.insert({IPAddress6::loopback(), 80});

    EXPECT_TRUE(ipsets.contains({IPAddress6::loopback(), 80}));
    EXPECT_FALSE(ipsets.contains({IPAddress6::any(), 80}));
}

TEST(Endpoint6, ToString) { // NOLINT
    IPEndpoint6 endpoint{IPAddress6::loopback(), 80};
    EXPECT_EQ(endpoint.toString(), "[::1]:80");
}

TEST(Endpoint, Parse4) { // NOLINT
    IPEndpoint endpoint1("127.0.0.1:8080");
    EXPECT_TRUE(endpoint1.isValid());
    EXPECT_EQ(endpoint1.address(), "127.0.0.1");
    EXPECT_EQ(endpoint1.port(), 8080);
    std::cout << endpoint1.toString() << '\n';

    IPEndpoint endpoint2("127.0.0.1:11451");
    EXPECT_TRUE(endpoint2.isValid());
    EXPECT_EQ(endpoint2.address(), "127.0.0.1");
    EXPECT_EQ(endpoint2.port(), 11451);
    std::cout << endpoint2.toString() << '\n';


    IPEndpoint endpoint3("127.0.0.1:65535");
    EXPECT_TRUE(endpoint3.isValid());
    EXPECT_EQ(endpoint3.address(), "127.0.0.1");
    EXPECT_EQ(endpoint3.port(), 65535);
    std::cout << endpoint3.toString() << '\n';

    // False test cases
    IPEndpoint endpoint4("127.0.0.1:65536");
    EXPECT_FALSE(endpoint4.isValid());
    std::cout << endpoint4.toString() << '\n';

    IPEndpoint endpoint5("127.0.0.1:8080:8080");
    EXPECT_FALSE(endpoint5.isValid());
    std::cout << endpoint5.toString() << '\n';

    IPEndpoint endpoint6("127asdlllll:askasjajskajs");
    EXPECT_FALSE(endpoint6.isValid());
    std::cout << endpoint6.toString() << '\n';

    IPEndpoint endpoint7("127.0.0.1"); // Only IP address
    EXPECT_FALSE(endpoint7.isValid());
    std::cout << endpoint7.toString() << '\n';

    IPEndpoint endpoint8("127.0.0.1:"); // Only port
    EXPECT_FALSE(endpoint8.isValid());
    std::cout << endpoint8.toString() << '\n';

    IPEndpoint endpoint9(":8080"); // Only port
    EXPECT_FALSE(endpoint9.isValid());
    std::cout << endpoint9.toString() << '\n';

    IPEndpoint endpoint10("127.0.0.1:8080:8080"); // Too many colons
    EXPECT_FALSE(endpoint10.isValid());
    std::cout << endpoint10.toString() << '\n';

    IPEndpoint endpoint11("127.0.0.1.11.11.11.11.11.11.11.11:8080"); // Too long
    EXPECT_FALSE(endpoint11.isValid());
    std::cout << endpoint11.toString() << '\n';

    IPEndpoint endpoint12(":"); // Only :
    EXPECT_FALSE(endpoint12.isValid());
    std::cout << endpoint12.toString() << '\n';

    IPEndpoint endpoint13("127.0.0.1:8080char"); // Char after port
    EXPECT_FALSE(endpoint13.isValid());
}

TEST(Endpoint, Parse6) { // NOLINT
    IPEndpoint endpoint1("[::1]:8080");
    EXPECT_TRUE(endpoint1.isValid());
    EXPECT_EQ(endpoint1.address(), "::1");
    EXPECT_EQ(endpoint1.port(), 8080);
    std::cout << endpoint1.toString() << '\n';

    IPEndpoint endpoint2("[::1]:11451");
    EXPECT_TRUE(endpoint2.isValid());
    EXPECT_EQ(endpoint2.address(), "::1");
    EXPECT_EQ(endpoint2.port(), 11451);
    std::cout << endpoint2.toString() << '\n';

    IPEndpoint endpoint3("[::1]:65535");
    EXPECT_TRUE(endpoint3.isValid());
    EXPECT_EQ(endpoint3.address(), "::1");
    EXPECT_EQ(endpoint3.port(), 65535);
    std::cout << endpoint3.toString() << '\n';

    // False test cases
    IPEndpoint endpoint4("[::1]:65536");
    EXPECT_FALSE(endpoint4.isValid());
    std::cout << endpoint4.toString() << '\n';

    IPEndpoint endpoint5("[askasjajskajs]:8080");
    EXPECT_FALSE(endpoint5.isValid());
    std::cout << endpoint5.toString() << '\n';

    IPEndpoint endpoint6("[]:1145");
    EXPECT_FALSE(endpoint6.isValid());
    std::cout << endpoint6.toString() << '\n';

    IPEndpoint endpoint7("[aslakkkkkkkkkkkkkkkkkkkkasllaskjlask伯纳斯卡扣设计::1]:8080:8080");
    EXPECT_FALSE(endpoint7.isValid());
    std::cout << endpoint7.toString() << '\n';
}

TEST(Endpoint, Access4) { // NOLINT
    IPEndpoint endpoint("127.0.0.1:8080");
    EXPECT_TRUE(endpoint.isValid());
    EXPECT_EQ(endpoint.address4(), IPAddress4::loopback());
    EXPECT_EQ(endpoint.port(), 8080);
}

TEST(Endpoint, Access6) { // NOLINT
    IPEndpoint endpoint("[::1]:8080");
    EXPECT_TRUE(endpoint.isValid());
    EXPECT_EQ(endpoint.address6(), IPAddress6::loopback());
    EXPECT_EQ(endpoint.port(), 8080);
}

TEST(Endpoint, Compare) { // NOLINT
    EXPECT_EQ(IPEndpoint(IPAddress4::loopback(), 8080), "127.0.0.1:8080");
    EXPECT_EQ(IPEndpoint("127.0.0.1:8080"), "127.0.0.1:8080");
    EXPECT_EQ(IPEndpoint("[::1]:8080"), "[::1]:8080");
    EXPECT_NE(IPEndpoint("[::1]:8080"), "127.0.0.1:8080");
    EXPECT_EQ(IPEndpoint{}, IPEndpoint{});

    // Put in set
    std::set<IPEndpoint> endpoints{};
    endpoints.insert({IPAddress4::loopback(), 8080});
    endpoints.insert({IPAddress6::loopback(), 8080});
    EXPECT_TRUE(endpoints.contains("127.0.0.1:8080"));
    EXPECT_TRUE(endpoints.contains("[::1]:8080"));
    EXPECT_FALSE(endpoints.contains(IPEndpoint{}));
}

TEST(Endpoint, Invalid) { // NOLINT
    IPEndpoint endpoint7;
    EXPECT_FALSE(endpoint7.isValid());
}

TEST(Endpoint, ToString) { // NOLINT
    IPEndpoint endpoint(IPAddress4::any(), 8080);
    EXPECT_EQ(endpoint.toString(), "0.0.0.0:8080");

#if !defined(ILIAS_NO_FORMAT)
    EXPECT_EQ(fmtlib::format("{}", endpoint), "0.0.0.0:8080");
#endif

    IPEndpoint endpoint2(IPAddress6::any(), 8080);
    EXPECT_EQ(endpoint2.toString(), "[::]:8080");

#if !defined(ILIAS_NO_FORMAT)
    EXPECT_EQ(fmtlib::format("{}", endpoint2), "[::]:8080");
#endif
}

TEST(Endpoint, Hash) { // NOLINT
    std::unordered_set<IPEndpoint> ipsets{};
    ipsets.insert({IPAddress4::loopback(), 80});
    ipsets.insert({IPAddress6::loopback(), 80});
    EXPECT_TRUE(ipsets.contains("127.0.0.1:80"));
    EXPECT_TRUE(ipsets.contains("[::1]:80"));
    EXPECT_FALSE(ipsets.contains(IPEndpoint{}));
}
#include <ilias/sync/watch.hpp>
#include <ilias/testing.hpp>
#include <memory>

ILIAS_TEST(Watch, Basic) {
    auto [sender, receiver] = ilias::watch::channel<int>(42);

    // Test copy
    auto s2 = sender;
    auto r3 = receiver;

    // Check init val
    EXPECT_EQ(*sender.borrow(), 42);
    EXPECT_EQ(*receiver.borrow(), 42);
    EXPECT_FALSE(receiver.isChanged());

    // Check changed
    EXPECT_TRUE(sender.send(1145));
    EXPECT_EQ(*sender.borrow(), 1145);
    EXPECT_EQ(*receiver.borrow(), 1145);
    EXPECT_TRUE(receiver.isChanged());

    // Waiter
    EXPECT_TRUE(co_await receiver.changed());

    // Check 
    EXPECT_EQ(*receiver.borrowAndUpdate(), 1145);
    EXPECT_FALSE(receiver.isChanged());

    co_return;
}

TEST(Watch, Borrow) { // NOLINT
    auto [sender, receiver] = ilias::watch::channel<int>(42);

    EXPECT_FALSE(receiver.isChanged());
    EXPECT_TRUE(sender.send(1145));

    EXPECT_TRUE(receiver.isChanged());
    EXPECT_EQ(*receiver.borrow(), 1145);
    EXPECT_TRUE(receiver.isChanged());

    EXPECT_TRUE(receiver.isChanged());
    EXPECT_EQ(*receiver.borrowAndUpdate(), 1145);
    EXPECT_FALSE(receiver.isChanged()); // We have mark it as changed
}

ILIAS_TEST(Watch, Closed) {
    {
        auto [sender, receiver] = ilias::watch::channel<int>(42);
        sender.close();
        EXPECT_FALSE(sender.send(1145));

        // The value is not updated and the sender is closed
        EXPECT_FALSE(co_await receiver.changed());
    }

    {
        auto [sender, receiver] = ilias::watch::channel<int>(42);
        EXPECT_TRUE(sender.send(1145));
        sender.close();

        // The sender is closed, but we didn't read the newest value
        EXPECT_TRUE(receiver.isChanged());
        EXPECT_TRUE(co_await receiver.changed());

        EXPECT_EQ(*receiver.borrowAndUpdate(), 1145);
        EXPECT_FALSE(receiver.isChanged());
        EXPECT_FALSE(co_await receiver.changed());
    }
}

#if !defined(ILIAS_NO_FORMAT)

TEST(Watch, Format) { // NOLINT
    struct Dummy {};

    auto [sender, receiver] = ilias::watch::channel<int>(42);

    EXPECT_EQ(ilias::fmtlib::format("{}", receiver.borrow()), "42");

    // Static check
    static_assert(ilias::detail::Formattable<int, char>);
    static_assert(ilias::detail::Formattable<ilias::watch::Ref<int>, char>);

    static_assert(!ilias::detail::Formattable<Dummy, char>);
    static_assert(!ilias::detail::Formattable<ilias::watch::Ref<Dummy>, char>);
}

#endif // ILIAS_NO_FORMAT
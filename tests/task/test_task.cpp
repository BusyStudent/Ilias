#include <ilias/task/generator.hpp>
#include <ilias/task/when_all.hpp>
#include <ilias/task/when_any.hpp>
#include <ilias/task/spawn.hpp>
#include <ilias/task/task.hpp>
#include <ilias/testing.hpp>
#include <ilias/result.hpp>
#include <gtest/gtest.h>
#include "subscriber.hpp"
#include <atomic>

using namespace ilias;
using namespace std::literals;

template <typename T>
auto returnInput(T val) -> Task<T> {
    co_return val;
}

template <typename T>
auto throwInput(T val) -> Task<void> {
    throw val;
    co_return;
}

auto testOk() -> Task<Result<int, double> > {
    auto ok = []() -> Task<Result<int, int> > {
        co_await sleep(1ms); // Add more complexity
        co_return 42;
    };
    // TRYV
    ILIAS_CO_TRYV(co_await ok());
    // TRY
    ILIAS_CO_TRY(auto v, co_await ok());
    ILIAS_CO_TRY(auto u, co_await ok());
    assert(v == u);
    co_return v;
}

auto testErr() -> Task<Result<void, int> > {
    auto err = []() -> Task<Result<void, int> > {
        co_await sleep(1ms);
        co_return Err(114514);
    };
    ILIAS_CO_TRYV(co_await err());
    co_return {};
}

auto testReference(int &ref) -> Task<int &> {
    co_return ref;
}

auto testTask() -> Task<void> {
    EXPECT_EQ(co_await returnInput(42), 42);
    EXPECT_EQ(co_await testOk(), 42);
    EXPECT_EQ(co_await testErr(), Err(114514));
    EXPECT_EQ(co_await just(0), 0);

    int ref = 42;
    EXPECT_EQ(&co_await testReference(ref), &ref);

    // Test the debug set name
#if ILIAS_CORO_TRACE
    co_await this_coro::setName("testTask");
    EXPECT_EQ(co_await this_coro::name(), "testTask");
#endif // ILIAS_CORO_TRACE

    // Test exception handling
    try {
        co_await throwInput(42);
        ILIAS_TRAP(); // Should never reach this line
    }
    catch (int &val) {
        EXPECT_EQ(val, 42);
    }

    co_await sleep(10ms);
    co_await sleep(20ms);
    co_await sleepUntil(std::chrono::system_clock::now() + 30ms); // Check for using time point
    co_return;
}

TEST(Task, DefaultConstructor) {
    testTask().wait();
}

TEST(Task, Spawn) {
    auto handle = spawn(testTask());
    auto val = std::move(handle).wait();
    EXPECT_TRUE(val.has_value());
    
    auto handle2 = spawn(testTask());
    handle2.stop();
    auto val2 = std::move(handle2).wait();
    EXPECT_FALSE(val2.has_value());
}

TEST(Task, SpawnCallable) {
    spawn([]() -> Task<void> {
        co_return;
    }).wait();
    
    spawn([i = 42]() -> Task<int> {
        assert(i == 42);
        co_return i;
    }).wait();
    
    // Check lifetime
    // When the spawn task is completed, the argument & captured value should be destroyed
    auto value = std::make_shared<int>(42);
    auto weak = std::weak_ptr {value};
    auto handle = spawn([value = std::move(value)]() -> Task<int> {
        co_return *value;
    });
    auto stopHandle = StopHandle {handle};
    auto val = std::move(handle).wait();
    EXPECT_TRUE(weak.expired());
    EXPECT_EQ(val, 42);
}

TEST(Task, SpawnAwait) {
    auto fn = []() -> Task<void> {
        co_await spawn(testTask());
    };
    blockingWait(fn());
}

TEST(Task, SpawnBlocking) {
    auto val = spawnBlocking([]() -> int {
        return 42;
    }).wait().value();
    EXPECT_EQ(val, 42);
    
    EXPECT_THROW(spawnBlocking([]() {
        std::cout << "Hello Exception!" << std::endl;
        throw std::exception();
    }).wait(), std::exception);
}

ILIAS_TEST(Task, FireAndForget) {
    auto fn = []() -> FireAndForget {
        co_await sleep(10ms);
    };
    fn();
    co_await this_coro::yield();
}


ILIAS_TEST(Task, Generator) {
    auto range = [](int start, int end) -> Generator<int> {
        for (int i = start; i < end; ++i) {
            co_yield i;
        }
    };

    // Test reference
    auto rangeReference = [](int start, int end) -> Generator<const std::atomic<int> &> {
        for (int i = start; i < end; ++i) {
            co_yield std::atomic<int>{i};
        }
    };
    
    ILIAS_FOR_AWAIT(int i, range(0, 10)) {
        EXPECT_TRUE(i >= 0 && i < 10);
    }

    {
        auto gen = range(0, 10);
        ILIAS_FOR_AWAIT(int i, gen) {
            EXPECT_TRUE(i >= 0 && i < 10);
        }
    }

    {
        Generator<int> gen{};
        gen = range(0, 10);
        ILIAS_FOR_AWAIT(int i, gen) {
            EXPECT_TRUE(i >= 0 && i < 10);
        }
    }

    // Check reference
    {
        ILIAS_FOR_AWAIT(auto &ref, rangeReference(0, 10)) {
            EXPECT_TRUE(ref >= 0 && ref < 10);
        }
    }
}

TEST(TaskDeathTest, WhenAll) {
    // Throw multiple exception
    auto body = []() -> Task<void> {
        co_await whenAll(throwInput(42), throwInput(42));
    };
    ASSERT_DEATH({
        body().wait();
    }, "");
}

ILIAS_TEST(Task, WhenAll) {
    {
        auto [a, b] = co_await whenAll(returnInput(42), returnInput(43));
        EXPECT_EQ(a, 42);
        EXPECT_EQ(b, 43);
    }
    {
        auto [a, b] = co_await whenAll(returnInput(42), sleep(10ms));
        EXPECT_EQ(a, 42);
    }
    {
        auto [a, b] = co_await whenAll(sleep(10ms), returnInput(42));
        EXPECT_EQ(b, 42);
    }
    {
        auto [a, b] = co_await whenAll(sleep(10ms), sleep(20ms));
    }
    {
        // Check when all on multi blocking task
        auto blockingSleep = []() {
            std::this_thread::sleep_for(100ms);
        };
        auto [a, b, c, d] = co_await whenAll(blocking(blockingSleep), blocking(blockingSleep), blocking(blockingSleep), blocking(blockingSleep));
    }
    {
        // Check when all on exception
        EXPECT_THROW(co_await whenAll(this_coro::suspendForever(), throwInput(42), sleep(20ms)), int);
    }

    // Check stopping
    auto handle = spawn([]() -> Task<void> {
        auto _ = co_await whenAll(sleep(10ms), sleep(20ms));
        ILIAS_TRAP(); // should not be reached
    });
    handle.stop();
    EXPECT_TRUE(!co_await std::move(handle));
}

ILIAS_TEST(Task, WhenAny) {
    {
        auto [a, b] = co_await whenAny(returnInput(42), returnInput(43));
        EXPECT_TRUE(a);
        EXPECT_EQ(a, 42);
        EXPECT_FALSE(b);
    }
    {
        auto [a, b] = co_await whenAny(sleep(10ms), returnInput(42));
        EXPECT_FALSE(a);
        EXPECT_EQ(b, 42);
    }
    {
        auto [a, b] = co_await whenAny(sleep(10ms), sleep(20ms));
        EXPECT_TRUE(a);
        EXPECT_FALSE(b);
    }

    // Check exception
    EXPECT_THROW(co_await whenAny(sleep(20ms), throwInput(42)), int);

    // Check stopping
    auto handle = spawn([&]() -> Task<void> {
        auto _ = co_await whenAny(sleep(10ms), sleep(20ms));
        ILIAS_TRAP(); // should not be reached
    });
    handle.stop();
    EXPECT_TRUE(!co_await std::move(handle));
    co_return;
}

ILIAS_TEST(Task, Executor) {
    auto &&executor = co_await this_coro::executor();
    executor.schedule([]() {
        std::cout << "Hello from executor!" << '\n';
    });
    executor.schedule([i = 114514]() {
        std::cout << "Hello from executor with value " << i << '\n';
    });
    executor.schedule([a = std::string("Hello World")]() {
        std::cout << "Hello from executor with value " << a << '\n';
    });
    co_await this_coro::yield(); // Return to the executor
    co_return;
}

ILIAS_TEST(Task, Stacktrace) {
    auto fn = []() -> Task<void> {
        auto trace = co_await this_coro::stacktrace() ;
        std::cout << trace.toString() << '\n';
    };
    std::cout << "Stacktrace for basic fn" << '\n';
    co_await fn();

    // Check spawn
    std::cout << "Stacktrace for spawn fn" << '\n';
    auto handle = spawn(fn());
    co_await std::move(handle);

    // Check with whenAny & whenAll
    std::cout << "Stacktrace for whenAny" << '\n';
    std::ignore = co_await whenAll(fn());

    std::cout << "Stacktrace for whenAny" << '\n';
    std::ignore = co_await whenAny(fn());
}

auto main(int argc, char** argv) -> int {
    ::testing::InitGoogleTest(&argc, argv);
    EventLoop loop;
    Subscriber sub;
    loop.install();
    sub.install();
    return RUN_ALL_TESTS();
}
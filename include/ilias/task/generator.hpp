/**
 * @file generator.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief The generator class, provide the coroutine support of yield
 * @version 0.1
 * @date 2025-01-14
 * 
 * @copyright Copyright (c) 2025
 * 
 */
#pragma once

#include <ilias/runtime/executor.hpp>
#include <ilias/runtime/token.hpp>
#include <ilias/runtime/coro.hpp>
#include <ilias/detail/option.hpp> // Option<T>
#include <ilias/macros.hpp> // ILIAS_FOR_AWAIT
#include <ilias/log.hpp>
#include <coroutine>
#include <optional> // std::optional
#include <vector> // std::vector

ILIAS_NS_BEGIN

namespace task {

using runtime::CoroHandle;
using runtime::CoroPromise;
using runtime::CoroContext;
using runtime::CaptureSource;
using runtime::SwitchCoroutine;

// Value
template <typename T>
class GeneratorPromiseBase : public CoroPromise {
public:
    // Std coroutines
    auto return_void() const noexcept {}

    auto yield_value(T value) -> SwitchCoroutine {
        mValue.emplace(std::move(value));
        return { std::exchange(this->mPrevAwaiting, std::noop_coroutine()) }; // Return the coroutine by co_await us
    }

    auto value() -> Option<T> & {
        return mValue;
    }
private:
    Option<T> mValue;
};

// For handle reference
template <typename T>
class GeneratorPromiseBase<T &> : public CoroPromise {
public:
    auto return_void() const noexcept {}

    // std::string str{"42"};
    // co_yield str;
    auto yield_value(T &value) noexcept -> SwitchCoroutine {
        mValue.emplace(value);
        return { std::exchange(this->mPrevAwaiting, std::noop_coroutine()) }; // Return the coroutine by co_await us
    }

    // co_yield std::string{"42"};
    auto yield_value(T &&value) noexcept -> SwitchCoroutine {
        return yield_value(static_cast<T &>(value)); // NOLINT(readability-redundant-casting)
    }

    auto value() -> Option<T &> & {
        return mValue;
    }
private:
    Option<T &> mValue;
};

// Promsie
template <typename T>
class GeneratorPromise final : public GeneratorPromiseBase<T> {
public:
    using handle_type = std::coroutine_handle<GeneratorPromise<T> >;

    auto get_return_object(CaptureSource where = {}) noexcept -> Generator<T> {
        this->mCreation = where;
        return { handle() };
    }

    auto handle() noexcept -> handle_type {
        return handle_type::from_promise(*this);
    }
};

// Handle
template <typename T>
class GeneratorHandle final : public CoroHandle {
public:
    using handle_type = std::coroutine_handle<GeneratorPromise<T> >;
    using promise_type = GeneratorPromise<T>;

    GeneratorHandle(handle_type handle) : CoroHandle(handle) {}
    GeneratorHandle() = default;

    auto value() const noexcept -> Option<T> & {
        return promise<promise_type>().value();
    }
};

/**
 * @brief The awaiter used to execute the generator
 * 
 * @tparam T 
 */
template <typename T>
class [[nodiscard]] GeneratorAwaiter {
public:
    GeneratorAwaiter(GeneratorHandle<T> gen) : mGen(gen) {}

    auto await_ready() const noexcept -> bool {
        mGen.value() = std::nullopt; // Clear the previous value
        mGen.resume();
        return mGen.done() || static_cast<bool>(mGen.value()); // Done? or value yielded
    }

    auto await_suspend(CoroHandle caller) const noexcept -> void {
        mGen.setPrevAwaiting(caller);
    }

    auto await_resume() const -> void { 
        mGen.takeException().rethrowIfAny();
    }
protected:
    GeneratorHandle<T> mGen; // The handle of the generator, doesn't take the ownership
};

/**
 * @brief The iterator used to execute the generator
 * 
 * @tparam T 
 */
template <typename T>
class GeneratorIterator {
public:
    GeneratorIterator() = default;
    GeneratorIterator(GeneratorHandle<T> gen) : mGen(gen) {}

    auto operator *() const -> std::remove_reference_t<T> & { // In order to remove the reference_wrapper if T is reference
        ILIAS_ASSERT(mGen.value(), "The generator doesn't yield a value");
        return *mGen.value();
    }

    auto operator ->() const -> std::remove_reference_t<T> * {
        auto &ref = operator *();
        return std::addressof(ref);
    }

    // Check end?
    [[nodiscard]]
    auto operator ==(std::default_sentinel_t) const noexcept -> bool {
        return mGen.done();
    }

    [[nodiscard]]
    auto operator !=(std::default_sentinel_t) const noexcept -> bool {
        return !mGen.done();
    }

    /**
     * @brief Try to move to the next
     * 
     * @return GeneratorAwaiter<T> 
     */
    [[nodiscard]]
    auto operator ++() -> GeneratorAwaiter<T> {
        return {mGen};
    }
private:
    GeneratorHandle<T> mGen;
friend class Generator<T>;
};

/**
 * @brief The awaiter used to executor the generator, and return the iterator
 * 
 * @tparam T 
 */
template <typename T>
class GeneratorBeginAwaiter final : public GeneratorAwaiter<T> {
public:
    using Base = GeneratorAwaiter<T>;
    using Base::Base;
    
    [[nodiscard]]
    auto await_resume() -> GeneratorIterator<T> {
        Base::await_resume();
        return {this->mGen};
    }

    // Set the context of the coroutine, call by the await_transform
    auto setContext(runtime::CoroContext &ctxt) -> void {
        this->mGen.setContext(ctxt);
    }
};

} // namespace task

ILIAS_EXPORT_BEGIN

/**
 * @brief The Generator class, used to produce value by yield
 * 
 * @tparam T The type of the value to be yielded (can't be void)
 */
template <typename T>
class Generator {
public:
    using iterator = task::GeneratorIterator<T>;
    using promise_type = task::GeneratorPromise<T>;
    using handle_type = std::coroutine_handle<promise_type>;
    using value_type = T;

    static_assert(!std::is_void_v<T>, "Generator can't be used with void type");

    Generator() = default;
    Generator(std::nullptr_t) noexcept {}
    Generator(Generator &&other) noexcept : mHandle(std::exchange(other.mHandle, nullptr)) {}
    ~Generator() noexcept { clear(); }

    auto clear() noexcept -> void {
        if (mHandle) {
            mHandle.destroy();
            mHandle = nullptr;
        }
    }

    [[nodiscard("Don't forget to use co_await ")]]
    auto begin() -> task::GeneratorBeginAwaiter<T> {
        ILIAS_ASSERT(mHandle, "Generator is null");
        return {mHandle};
    }

    [[nodiscard]]
    auto end() -> std::default_sentinel_t {
        return std::default_sentinel;
    }

    /**
     * @brief Collect the generated value to a container
     * 
     * @tparam Container 
     * @return Task<Container> 
     */
    template <typename Container = std::vector<T> > requires(!std::is_reference_v<T>)
    auto collect() -> Task<Container> {
        Container ret;
        ILIAS_FOR_AWAIT(T &var, *this) {
            ret.emplace_back(std::move(var));
        }
        co_return ret;
    }

    // Swap with other generator
    auto swap(Generator &other) noexcept -> void {
        return std::swap(mHandle, other.mHandle);
    }

    auto operator =(Generator &&other) noexcept -> Generator & {
        if (&other == this) {
            return *this;
        }
        swap(other);
        return *this;
    }

    auto operator =(std::nullptr_t) noexcept -> Generator & {
        clear();
        return *this;
    }

    // Compare
    auto operator <=>(const Generator &other) const noexcept = default;

    // Check Generator is valid
    explicit operator bool() const noexcept {
        return static_cast<bool>(mHandle);
    }
private:
    Generator(handle_type handle) : mHandle(handle) {}

    handle_type mHandle;
friend class task::GeneratorPromise<T>;
};

ILIAS_EXPORT_END

ILIAS_NS_END

// Interop with std
template <typename T>
struct std::hash<ilias::task::GeneratorHandle<T> > {
    auto operator ()(const ilias::task::GeneratorHandle<T> &gen) const noexcept -> std::size_t {
        return std::hash<ilias::runtime::CoroHandle>{}(gen);
    }
};
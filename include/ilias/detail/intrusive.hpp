// INTERNAL!!!
#pragma once

#include <ilias/defines.hpp>
#include <concepts>
#include <utility> // std::forward
#include <memory> // std::pointer_traits

ILIAS_NS_BEGIN

namespace intrusive {

///
///   +---------------------------------------+
///   |                                       |
///   v                                       |
/// Sentinel -> Node1 -> Node2 -> Node3 ------+
///
class ListNodeBase {
public:
    ListNodeBase() = default;
    ListNodeBase(const ListNodeBase &) = delete;
    ListNodeBase(ListNodeBase &&other) noexcept {
        if (!other.isLinked()) {
            mNext = this;
            mPrev = this;
            return;
        }
        // Take from other
        mPrev = other.mPrev;
        mNext = other.mNext;

        // Bind the neighbors to self
        mPrev->mNext = this;
        mNext->mPrev = this;

        // Unbind other
        other.mPrev = &other;
        other.mNext = &other;
    }
    ~ListNodeBase() {
        unlink();
    }

    // Check self is linked in a chain
    [[nodiscard]]
    auto isLinked() const noexcept -> bool {
        return mPrev != this || mNext != this;
    }

    // Unlink self from this chain
    auto unlink() noexcept -> void {
        if (!isLinked()) {
            return;
        }
        mPrev->mNext = mNext;
        mNext->mPrev = mPrev;
        mPrev = this;
        mNext = this;
    }

    // Insert self after the where node
    auto insertAfter(ListNodeBase *where) noexcept -> void {
        unlink();

        // where -> this -> next
        mNext = where->mNext;
        mPrev = where;

        where->mNext = this;
        mNext->mPrev = this;
    }

    // Insert self before the where node
    auto insertBefore(ListNodeBase *where) noexcept -> void {
        unlink();

        // prev -> this -> where
        mNext = where;
        mPrev = where->mPrev;

        where->mPrev = this;
        mPrev->mNext = this;
    }

    // Internal Traverse, make sure only this class can to link & unlink
    auto next() const noexcept {
        return mNext;
    }

    auto prev() const noexcept {
        return mPrev;
    }

    auto operator =(const ListNodeBase &) = delete;
    auto operator =(ListNodeBase &&) = delete;
private:
    ListNodeBase *mPrev = this;
    ListNodeBase *mNext = this;
};

/// The List Sentinel
class ListBase : public ListNodeBase {
public:
    ListBase() = default;
    ListBase(ListBase &&) = default;
    ~ListBase() { clear(); }

    // Check the list is empty
    [[nodiscard]]
    auto empty() const -> bool {
        return next() == this;
    }

    // Clear the whole list
    auto clear() -> void {
        while (!empty()) {
            next()->unlink();
        }
    }

    // Get the size of the list, O(n), only for debug
    [[nodiscard]]
    auto size() const -> std::size_t {
        std::size_t n = 0;
        for (const auto *cur = next(); cur != this; cur = cur->next()) {
            n += 1;
        }
        return n;
    }
};

// User API
template <typename T>
class ListNode : protected ListNodeBase {
public:
    ListNode() = default;
    ListNode(ListNode &&) = default;
    ~ListNode() = default;

    // Re-export it
    using ListNodeBase::isLinked;
    using ListNodeBase::unlink;

template <typename U>
friend class List;
};

// MARK: List
/// The instrusive list, it doesn't take the ownship of the nodes
template <typename T>
class List final : protected ListBase {
public:
    static_assert(std::is_base_of_v<ListNode<T>, T>, "The element T must be derived from ListNode<T>");

    List() = default;
    List(List &&) = default;
    ~List() = default;

    template <bool Const>
    struct Iterator {
        using Ptr = std::conditional_t<Const, const ListNodeBase *, ListNodeBase *>;
        using Element = std::conditional_t<Const, const T, T>;

        auto operator ++() -> Iterator & { mCur = mCur->next(); return *this; }
        auto operator --() -> Iterator & { mCur = mCur->prev(); return *this; }
        auto operator *() const -> Element & { return static_cast<Element &>(*mCur); }
        auto operator ->() const -> Element * { return static_cast<Element *>(mCur); }
        auto operator <=>(const Iterator &) const noexcept = default;

        Ptr mCur = nullptr;
    };

    // For STL
    using iterator = Iterator<false>;
    using const_iterator = Iterator<true>;

    // Re-export it
    using ListBase::clear;
    using ListBase::empty;
    using ListBase::size;

    // Iterate the list
    auto begin() -> iterator { return {next()}; }
    auto end() -> iterator { return {this}; }

    auto begin() const -> const_iterator { return {next()}; }
    auto end() const -> const_iterator { return {this}; }

    // Insert
    auto push_back(T &node) -> void { static_cast<ListNode<T> &>(node).insertBefore(this); }
    auto push_front(T &node) -> void { static_cast<ListNode<T> &>(node).insertAfter(this); }

    auto pop_front() -> void {
        ILIAS_ASSERT(!empty());
        next()->unlink();
    }

    auto pop_back() -> void {
        ILIAS_ASSERT(!empty());
        prev()->unlink();
    }

    // Access
    auto front() -> T & { 
        ILIAS_ASSERT(!empty()); 
        return *begin(); 
    }
    auto back() -> T & { 
        ILIAS_ASSERT(!empty()); 
        return *(--end());
    }

    auto front() const -> const T & { 
        ILIAS_ASSERT(!empty()); 
        return *begin();
    }
    auto back() const -> const T & { 
        ILIAS_ASSERT(!empty());
        return *(--end()); 
    }

    // Erase current position, unlink the node
    auto erase(iterator position) -> iterator {
        auto next = position;
        ++next;
        position->unlink();
        return next;
    }
};

// MARK: RefCounted
/// The refcounted object, note that it's not thread safe
template <typename T>
class RefCounted {
public:
    RefCounted(const RefCounted &) = delete;

    // Add refcount 
    auto ref() noexcept {
        mCount += 1;
    }

    // Count down refcount
    auto deref() noexcept {
        ILIAS_ASSERT(mCount != 0, "Can't deref with refcount == 0, invalid state?");
        if (--mCount == 0) {
            delete static_cast<T*>(this);
        }
    }

    // Get the refcount
    [[nodiscard]]
    auto useCount() const noexcept {
        return mCount;
    }

    
    // Get the refcount, STL compatible
    [[nodiscard]]
    auto use_count() const noexcept { // NOLINT
        return mCount;
    }
protected:
    RefCounted() = default; // Disallow instantiated directly
    ~RefCounted() = default; // Disallow to delete it by base class
private:
    std::size_t mCount = 0;
};

// MARK: Rc
/// The smart pointer of the refcounted object, The Traits type used to custom how to ref/deref the object
template <typename T, typename Traits = void>
class Rc final {
public:
    Rc(const Rc &other) noexcept : Rc(other.mPtr) {}
    Rc(Rc &&other) noexcept : mPtr(std::exchange(other.mPtr, nullptr)) {}
    Rc(std::nullptr_t) noexcept {}
    Rc(T *obj) noexcept { reset(obj); }
    Rc() noexcept = default;
    ~Rc() noexcept { reset(); }

    // Clear the Rc, and take the ownhip of the newObject (nullptr is ok)
    auto reset(T *newObject = nullptr) noexcept -> void {
        if (newObject) {
            doRef(newObject);
        }
        if (mPtr) {
            doDeref(mPtr);
        }
        mPtr = newObject;
    }

    // Get the raw pointer
    [[nodiscard]]
    auto get() const noexcept -> T * {
        return mPtr;
    }

    // Get the refcount value
    [[nodiscard]]
    auto useCount() const noexcept -> std::size_t {
        return mPtr ? doCount(mPtr) : 0;
    }

    // Get the refcount value, STL compatible
    [[nodiscard]]
    auto use_count() const noexcept -> std::size_t { // NOLINT(readability-identifier-naming)
        return useCount();
    }

    // Swap
    auto swap(Rc &other) noexcept -> void {
        return std::swap(mPtr, other.mPtr);
    }

    // Operators...
    auto operator <=>(const Rc &other) const noexcept = default;

    auto operator =(const Rc &other) noexcept -> Rc & {
        if (this != &other) {
            reset(other.mPtr);
        }
        return *this;
    }
    
    auto operator =(Rc &&other) noexcept -> Rc & {
        if (this != &other) {
            swap(other);
        }
        return *this;
    }

    // Access
    auto operator ->() const noexcept -> T * {
        return mPtr;
    }
    auto operator *() const noexcept ->  T & {
        return *mPtr;
    }

    // Check the rc is empty?
    explicit operator bool() const noexcept {
        return mPtr != nullptr;
    }
private:
    // Proxy here
    static auto doRef(T *ptr) noexcept -> void {
        if constexpr (std::is_same_v<Traits, void>) {
            return ptr->ref();
        }
        else {
            return Traits::ref(ptr);
        }
    }

    static auto doDeref(T *ptr) noexcept -> void {
        if constexpr (std::is_same_v<Traits, void>) {
            return ptr->deref();
        }
        else {
            return Traits::deref(ptr);
        }
    }

    static auto doCount(T *ptr) noexcept -> std::size_t {
        if constexpr (std::is_same_v<Traits, void>) {
            return ptr->useCount();
        }
        else {
            return Traits::useCount(ptr);
        }
    }

    T *mPtr = nullptr;
};

} // namespace intrusive

ILIAS_NS_END

// Interop with std
template <typename T, typename Traits>
struct std::pointer_traits<ilias::intrusive::Rc<T, Traits> > {
    using pointer = ilias::intrusive::Rc<T, Traits>;
    using element_type = T;
    using difference_type = ptrdiff_t;

    template<typename U>
    using rebind = ilias::intrusive::Rc<U, Traits>;

    static auto to_address(const pointer &p) noexcept { // NOLINT
        return p.get();
    }
};

template <typename T, typename Traits>
struct std::hash<ilias::intrusive::Rc<T, Traits> > {
    auto operator()(const ilias::intrusive::Rc<T, Traits> &p) const noexcept -> std::size_t {
        return std::hash<T*>{}(p.get());
    }
};
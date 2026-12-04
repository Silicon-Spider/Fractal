// engine/include/t5d/inline_vector.hpp - Fractal's own (spec 3.3 item 1); not copied.
//
// A sequence that keeps up to N elements inside the object and goes to the heap
// only beyond that. A Multiverse's timeline table is one: a handle per timeline,
// nearly always one to four of them, and it was a std::vector, so that every copy
// of a position allocated (G1a, docs/gates/G1a-item-1-estimate.md). It keeps the
// same contents and the same uses; only where the handles live changes.
//
// The interface is the part of std::vector a Multiverse uses: a size, elements
// read and written by index or through begin() and end(), reserve, push_back,
// assign from a range and clear, and insert_front for a timeline added below the
// others. Copies copy the elements; moves move them, or take the heap block, and
// leave the source empty. clear() keeps a heap block for reuse, as std::vector's
// does. Elements must copy and move without throwing, so that nothing is ever
// half-copied or half-moved; the only thing that can throw is the heap block's
// allocation, which every member asks for before it changes anything, so nothing
// has changed when it does.
//
// The heap block comes from Alloc, a fresh one each time: its allocators must be
// interchangeable (is_always_equal), as std::allocator and t5d/pool.hpp's are, so
// the sequence keeps none. With the pools, a block comes from the pool of the
// thread that grows the sequence and goes back to the pool of the thread that
// frees it; a block larger than the pools' largest (t5d/pool.hpp: 1024 bytes, 64
// handles of 16) comes from the heap and goes back to it.

#ifndef T5D_INLINE_VECTOR_HPP
#define T5D_INLINE_VECTOR_HPP

#include <cstddef>
#include <iterator>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace t5d::detail {

template <class T, std::size_t N, class Alloc = std::allocator<T>>
class InlineVector {
  static_assert(N >= 1, "InlineVector: at least one element inside");
  static_assert(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>,
                "InlineVector: elements must move without throwing");
  static_assert(std::is_nothrow_copy_constructible_v<T>, "InlineVector: elements must copy without throwing");
  static_assert(std::allocator_traits<Alloc>::is_always_equal::value,
                "InlineVector: its allocators must be interchangeable");
  static_assert(std::is_same_v<typename std::allocator_traits<Alloc>::value_type, T>,
                "InlineVector: an allocator of its elements");

 public:
  using value_type = T;
  using size_type = std::size_t;
  using iterator = T*;
  using const_iterator = const T*;
  static constexpr std::size_t inline_capacity = N;

  InlineVector() noexcept : data_(inside()) {}
  InlineVector(const InlineVector& other) : InlineVector() { assign(other.begin(), other.end()); }
  InlineVector(InlineVector&& other) noexcept : InlineVector() { take_from(other); }
  InlineVector& operator=(const InlineVector& other) {
    if (this != &other) assign(other.begin(), other.end());
    return *this;
  }
  InlineVector& operator=(InlineVector&& other) noexcept {
    if (this != &other) {
      clear();
      release();
      take_from(other);
    }
    return *this;
  }
  ~InlineVector() {
    clear();
    release();
  }

  std::size_t size() const noexcept { return size_; }
  bool empty() const noexcept { return size_ == 0; }
  // Elements held without allocating: N inside, or what the heap block holds.
  std::size_t capacity() const noexcept { return capacity_; }
  // Whether the elements live inside the object.
  bool is_inline() const noexcept { return data_ == inside(); }

  T* data() noexcept { return data_; }
  const T* data() const noexcept { return data_; }
  T& operator[](std::size_t i) noexcept { return data_[i]; }
  const T& operator[](std::size_t i) const noexcept { return data_[i]; }
  T* begin() noexcept { return data_; }
  T* end() noexcept { return data_ + size_; }
  const T* begin() const noexcept { return data_; }
  const T* end() const noexcept { return data_ + size_; }

  // Room for n elements; never shrinks.
  void reserve(std::size_t n) {
    if (n > capacity_) grow_to(n);
  }

  void push_back(T value) {
    if (size_ == capacity_) grow_to(next_capacity());
    ::new (static_cast<void*>(data_ + size_)) T(std::move(value));
    ++size_;
  }

  // Inserts before the first element, moving the others up by one.
  void insert_front(T value) {
    if (size_ == capacity_) grow_to(next_capacity());
    if (size_ == 0) {
      ::new (static_cast<void*>(data_)) T(std::move(value));
      size_ = 1;
      return;
    }
    ::new (static_cast<void*>(data_ + size_)) T(std::move(data_[size_ - 1]));
    ++size_;
    for (std::size_t i = size_ - 2; i > 0; --i) data_[i] = std::move(data_[i - 1]);
    data_[0] = std::move(value);
  }

  // The elements of [first, last), in place of these; the range must not be part
  // of this sequence. A larger block, if one is needed, is found before anything
  // is destroyed.
  template <class It>
  void assign(It first, It last) {
    const auto n = static_cast<std::size_t>(std::distance(first, last));
    if (n > capacity_) {
      Alloc a;
      T* fresh = std::allocator_traits<Alloc>::allocate(a, n);  // the one step that can throw
      std::uninitialized_copy(first, last, fresh);
      clear();
      release();
      data_ = fresh;
      capacity_ = n;
    } else {
      clear();
      std::uninitialized_copy(first, last, data_);
    }
    size_ = n;
  }

  // Destroys every element; keeps the heap block, if any.
  void clear() noexcept {
    std::destroy_n(data_, size_);
    size_ = 0;
  }

  friend bool operator==(const InlineVector& a, const InlineVector& b) noexcept {
    if (a.size_ != b.size_) return false;
    for (std::size_t i = 0; i < a.size_; ++i) {
      if (!(a.data_[i] == b.data_[i])) return false;
    }
    return true;
  }

 private:
  // Where the inside elements go. No std::launder: it asks for an object at the
  // address, and an empty sequence has none there.
  T* inside() noexcept { return reinterpret_cast<T*>(inside_); }
  const T* inside() const noexcept { return reinterpret_cast<const T*>(inside_); }

  std::size_t next_capacity() const noexcept { return capacity_ * 2; }

  // Moves the elements to a heap block of n (> capacity_) and frees the old block, if any.
  void grow_to(std::size_t n) {
    Alloc a;
    T* fresh = std::allocator_traits<Alloc>::allocate(a, n);  // the one step that can throw
    std::uninitialized_move_n(data_, size_, fresh);
    std::destroy_n(data_, size_);
    release();
    data_ = fresh;
    capacity_ = n;
  }

  // Frees the heap block, if any, and points back inside. The elements must be gone.
  void release() noexcept {
    if (!is_inline()) {
      Alloc a;  // any one frees what another allocated
      std::allocator_traits<Alloc>::deallocate(a, data_, capacity_);
      data_ = inside();
      capacity_ = N;
    }
  }

  // Takes other's elements into this, which is empty and inside; other is left empty.
  void take_from(InlineVector& other) noexcept {
    if (other.is_inline()) {
      std::uninitialized_move_n(other.data_, other.size_, data_);
      size_ = other.size_;
      other.clear();
      return;
    }
    data_ = other.data_;
    size_ = other.size_;
    capacity_ = other.capacity_;
    other.data_ = other.inside();
    other.size_ = 0;
    other.capacity_ = N;
  }

  T* data_;
  std::size_t size_ = 0;
  std::size_t capacity_ = N;
  alignas(T) unsigned char inside_[N * sizeof(T)];
};

}  // namespace t5d::detail

#endif  // T5D_INLINE_VECTOR_HPP

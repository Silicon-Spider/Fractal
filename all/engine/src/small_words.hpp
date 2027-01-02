// engine/src/small_words.hpp - Fractal's own (spec 3.3 item 6b); not copied.
//
// A run of 64-bit words that keeps up to N of them inside the object and goes to
// the heap only beyond that. The hypercuboid generator's bit sets (one axis's
// subset of values) and boxes (a subset per axis) are such runs, nearly always of
// one to eight words, and were std::vectors: each copy, each temporary and each
// new box was a heap allocation. They keep the same contents and the same uses;
// only where the words live changes.
//
// The interface is the part of std::vector<std::uint64_t> the generator uses: a
// size and words, read and written by index or through data(), begin() and end(),
// and assign(n, v) or assign(from, n). A run does not grow word by word. Copies and moves keep the
// words, and a moved-from run is empty.

#ifndef T5D_SMALL_WORDS_HPP
#define T5D_SMALL_WORDS_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace t5d::detail {

template <std::size_t N>
class SmallWords {
  static_assert(N >= 1, "SmallWords: at least one word inside");

 public:
  using value_type = std::uint64_t;
  using size_type = std::size_t;
  using iterator = std::uint64_t*;
  using const_iterator = const std::uint64_t*;

  SmallWords() noexcept = default;
  SmallWords(std::size_t n, std::uint64_t value) { assign(n, value); }
  SmallWords(const SmallWords& other) { copy_from(other); }
  SmallWords(SmallWords&& other) noexcept { take_from(other); }
  SmallWords& operator=(const SmallWords& other) {
    if (this != &other) copy_from(other);
    return *this;
  }
  SmallWords& operator=(SmallWords&& other) noexcept {
    if (this != &other) take_from(other);
    return *this;
  }
  ~SmallWords() = default;

  std::size_t size() const noexcept { return size_; }
  bool empty() const noexcept { return size_ == 0; }
  // Words this run holds without allocating: N inside, or what its heap block holds.
  std::size_t capacity() const noexcept { return heap_ ? heap_capacity_ : N; }
  // Whether the words live inside the object.
  bool is_inline() const noexcept { return !heap_; }

  std::uint64_t* data() noexcept { return heap_ ? heap_.get() : inside_.data(); }
  const std::uint64_t* data() const noexcept { return heap_ ? heap_.get() : inside_.data(); }
  std::uint64_t& operator[](std::size_t i) noexcept { return data()[i]; }
  const std::uint64_t& operator[](std::size_t i) const noexcept { return data()[i]; }
  iterator begin() noexcept { return data(); }
  iterator end() noexcept { return data() + size_; }
  const_iterator begin() const noexcept { return data(); }
  const_iterator end() const noexcept { return data() + size_; }

  // n words, each `value`.
  void assign(std::size_t n, std::uint64_t value) {
    make_room(n);
    size_ = n;
    std::fill_n(data(), n, value);
  }
  // The n words from `from`, which lie outside this run.
  void assign(const std::uint64_t* from, std::size_t n) {
    make_room(n);
    size_ = n;
    std::copy_n(from, n, data());
  }
  void clear() noexcept { size_ = 0; }

  friend bool operator==(const SmallWords& a, const SmallWords& b) noexcept {
    return std::equal(a.begin(), a.end(), b.begin(), b.end());
  }

 private:
  // Room for n words; what was held is not kept (every caller overwrites it).
  void make_room(std::size_t n) {
    if (n <= capacity()) return;
    heap_.reset(new std::uint64_t[n]);
    heap_capacity_ = n;
  }
  void copy_from(const SmallWords& other) {
    make_room(other.size_);
    size_ = other.size_;
    std::copy_n(other.data(), other.size_, data());
  }
  void take_from(SmallWords& other) noexcept {
    if (other.heap_) {
      heap_ = std::move(other.heap_);
      heap_capacity_ = other.heap_capacity_;
    } else {
      heap_.reset();
      heap_capacity_ = 0;
      std::copy_n(other.inside_.data(), other.size_, inside_.data());
    }
    size_ = other.size_;
    other.heap_capacity_ = 0;
    other.size_ = 0;
  }

  std::array<std::uint64_t, N> inside_{};
  std::unique_ptr<std::uint64_t[]> heap_;
  std::size_t heap_capacity_ = 0;
  std::size_t size_ = 0;
};

}  // namespace t5d::detail

#endif  // T5D_SMALL_WORDS_HPP

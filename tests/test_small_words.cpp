// tests/test_small_words.cpp - Fractal's own tests of engine/src/small_words.hpp (spec 3.3
// item 6b): the run of words the turn generator keeps its bit sets and boxes in.
//
// The generator's pins (tests/test_legality.cpp) hold its output to the engine as
// copied, and they exercise the inline case on every position. Runs longer than their
// inline size are rarer there, so both cases are tested here directly, against a
// std::vector doing the same.

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "../engine/src/small_words.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using t5d::detail::SmallWords;

namespace {

template <std::size_t N>
bool same(const SmallWords<N>& words, const std::vector<std::uint64_t>& expected) {
  if (words.size() != expected.size()) return false;
  for (std::size_t i = 0; i < expected.size(); ++i) {
    if (words[i] != expected[i]) return false;
  }
  std::size_t n = 0;
  for (const std::uint64_t w : words) {
    if (w != expected[n++]) return false;
  }
  return n == expected.size() && (expected.empty() || words.data() == &words[0]);
}

}  // namespace

TEST(small_words_hold_what_a_vector_holds) {
  t5d_test::Rng rng(64);
  for (int round = 0; round < 400; ++round) {
    // Sizes on both sides of the inline size, and zero.
    const std::size_t n = static_cast<std::size_t>(rng.below(9));
    const std::uint64_t fill = rng.next();
    SmallWords<4> a(n, fill);
    std::vector<std::uint64_t> v(n, fill);
    CHECK(same(a, v));
    CHECK_EQ(a.is_inline(), n <= 4);
    CHECK(a.capacity() >= n);
    for (std::size_t i = 0; i < n; ++i) {
      const std::uint64_t w = rng.next();
      a[i] = w;
      v[i] = w;
    }
    CHECK(same(a, v));

    // A copy holds the same words, and is independent of its original.
    SmallWords<4> b = a;
    CHECK(same(b, v));
    CHECK(b == a);
    if (n > 0) {
      b[0] ^= 1u;
      CHECK(!(b == a));
      CHECK(same(a, v));
    }

    // Assigning another size: smaller, larger, across the inline size both ways.
    const std::size_t m = static_cast<std::size_t>(rng.below(9));
    b.assign(m, 7u);
    CHECK(same(b, std::vector<std::uint64_t>(m, 7u)));
    b = a;
    CHECK(same(b, v));

    // A move takes the words and leaves an empty run; the empty run can be used again.
    SmallWords<4> c = std::move(b);
    CHECK(same(c, v));
    CHECK(b.empty());  // a moved-from run is empty, by its contract
    b.assign(3, 9u);
    CHECK(same(b, std::vector<std::uint64_t>(3, 9u)));
    SmallWords<4> d(5, 1u);
    d = std::move(c);
    CHECK(same(d, v));
    CHECK(c.empty());

    // Assignment to itself changes nothing.
    SmallWords<4>& same_run = d;
    d = same_run;
    CHECK(same(d, v));

    d.clear();
    CHECK(d.empty());
    CHECK_EQ(d.size(), std::size_t{0});
  }

  // A vector of runs, as the generator keeps its boxes: growth moves them, and none is lost.
  std::vector<SmallWords<2>> runs;
  std::vector<std::vector<std::uint64_t>> expected;
  for (std::uint64_t i = 0; i < 100; ++i) {
    const std::size_t n = static_cast<std::size_t>(i % 5);
    runs.emplace_back(n, i);
    expected.emplace_back(n, i);
  }
  for (std::size_t i = 0; i < runs.size(); ++i) CHECK(same(runs[i], expected[i]));
}

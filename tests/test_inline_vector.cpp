// tests/test_inline_vector.cpp - Fractal's own tests of engine/include/t5d/inline_vector.hpp
// (spec 3.3 item 1): the sequence a Multiverse keeps its timeline table in, up to four
// handles inside the object and the heap beyond.
//
// The generator's pins (tests/test_legality.cpp) and the copied suite hold every
// Multiverse to what it was as copied, and they exercise tables of one to a few
// timelines on every position. Tables that cross the inline size are rarer there, so
// each operation is tested here directly, against a std::vector doing the same, on
// handles whose use counts show that nothing is copied twice, lost or left behind.
// Each case runs on its own, so that one right answer can't hide another's absence.

#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <new>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "synthetic.hpp"
#include "t5d/inline_vector.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/pool.hpp"
#include "t5d/state.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

namespace {

using Handle = std::shared_ptr<const int>;
using Table = t5d::detail::InlineVector<Handle, 4>;

// The heap blocks CountingAllocator has out, and a switch to make its next
// allocation fail.
long g_counted_blocks = 0;
bool g_fail_next = false;

// An interchangeable allocator, as InlineVector asks for, that counts its blocks
// and can be told to fail: for what a table frees, and for what it does when it
// cannot grow.
template <class T>
struct CountingAllocator {
  using value_type = T;
  using is_always_equal = std::true_type;
  CountingAllocator() noexcept = default;
  template <class U>
  CountingAllocator(const CountingAllocator<U>&) noexcept {}
  T* allocate(std::size_t n) {
    if (g_fail_next) {
      g_fail_next = false;
      throw std::bad_alloc();
    }
    ++g_counted_blocks;
    return std::allocator<T>().allocate(n);
  }
  void deallocate(T* p, std::size_t n) noexcept {
    --g_counted_blocks;
    std::allocator<T>().deallocate(p, n);
  }
  template <class U>
  friend bool operator==(const CountingAllocator&, const CountingAllocator<U>&) noexcept {
    return true;
  }
};
using Counted = t5d::detail::InlineVector<Handle, 4, CountingAllocator<Handle>>;

template <class AnyTable>
bool same(const AnyTable& table, const std::vector<Handle>& expected) {
  if (table.size() != expected.size() || table.empty() != expected.empty()) return false;
  if (table.capacity() < table.size()) return false;
  if (table.is_inline() != (table.capacity() == 4)) return false;
  for (std::size_t i = 0; i < expected.size(); ++i) {
    if (table[i] != expected[i]) return false;
  }
  std::size_t n = 0;
  for (const Handle& h : table) {
    if (h != expected[n++]) return false;
  }
  return n == expected.size();
}

// n distinct handles, each held by the returned vector alone.
std::vector<Handle> handles(std::size_t n, int base) {
  std::vector<Handle> out;
  for (std::size_t i = 0; i < n; ++i) out.push_back(std::make_shared<const int>(base + static_cast<int>(i)));
  return out;
}

bool counts_are(const std::vector<Handle>& hs, long count) {
  for (const Handle& h : hs) {
    if (h.use_count() != count) return false;
  }
  return true;
}

}  // namespace

TEST(inline_vector_holds_what_a_vector_holds_at_every_size) {
  // Built by push_back, by insert_front and by assign, at sizes 0 to 12: across the
  // inline size and two heap growths.
  for (std::size_t n = 0; n <= 12; ++n) {
    const std::vector<Handle> hs = handles(n, 100);
    {
      Table pushed;
      for (const Handle& h : hs) pushed.push_back(h);
      CHECK(same(pushed, hs));
      CHECK_EQ(pushed.is_inline(), n <= 4);
      CHECK(counts_are(hs, 2));
    }
    CHECK(counts_are(hs, 1));
    {
      Table fronted;
      for (std::size_t i = n; i > 0; --i) fronted.insert_front(hs[i - 1]);
      CHECK(same(fronted, hs));
      CHECK(counts_are(hs, 2));
    }
    CHECK(counts_are(hs, 1));
    {
      Table assigned;
      assigned.assign(hs.begin(), hs.end());
      CHECK(same(assigned, hs));
      CHECK(counts_are(hs, 2));
      assigned.clear();
      CHECK(same(assigned, {}));
      CHECK(counts_are(hs, 1));
    }
  }
}

TEST(inline_vector_insert_front_keeps_the_order_on_both_sides_of_the_inline_size) {
  t5d_test::Rng rng(41);
  for (int round = 0; round < 300; ++round) {
    const std::size_t n = static_cast<std::size_t>(rng.below(10));
    const std::vector<Handle> hs = handles(n + 1, 1000 * round);
    Table table;
    std::vector<Handle> model;
    for (std::size_t i = 0; i < n; ++i) {
      table.push_back(hs[i]);
      model.push_back(hs[i]);
    }
    table.insert_front(hs[n]);
    model.insert(model.begin(), hs[n]);
    CHECK(same(table, model));
    model.clear();
    CHECK(counts_are(hs, 2));
  }
}

TEST(inline_vector_copies_share_and_moves_take) {
  for (std::size_t n = 0; n <= 9; ++n) {
    const std::vector<Handle> hs = handles(n, 7);
    Table a;
    a.assign(hs.begin(), hs.end());

    Table copy(a);  // copy construction
    CHECK(same(copy, hs) && same(a, hs));
    CHECK(counts_are(hs, 3));

    Table assigned;
    assigned.push_back(std::make_shared<const int>(-1));
    assigned = a;  // copy assignment over a held element
    CHECK(same(assigned, hs) && same(a, hs));
    CHECK(counts_are(hs, 4));

    const Handle* before = n > 4 ? a.data() : nullptr;
    Table moved(std::move(a));  // move construction: a heap block is taken, inline elements moved
    CHECK(same(moved, hs));
    CHECK(a.empty() && a.is_inline());
    if (n > 4) CHECK(moved.data() == before);
    CHECK(counts_are(hs, 4));

    Table target;
    for (const Handle& h : handles(6, 50)) target.push_back(h);  // a heap block to be freed
    target = std::move(moved);  // move assignment
    CHECK(same(target, hs));
    CHECK(moved.empty() && moved.is_inline());
    CHECK(counts_are(hs, 4));

    Table& alias = target;
    target = std::move(alias);  // self move leaves it as it was
    CHECK(same(target, hs));
    Table& copy_alias = copy;
    copy = copy_alias;  // and self copy
    CHECK(same(copy, hs));

    // A moved-from table is usable.
    a.push_back(hs.empty() ? std::make_shared<const int>(0) : hs[0]);
    CHECK_EQ(a.size(), 1u);
  }
}

TEST(inline_vector_assignment_and_move_release_what_they_replace) {
  // The table assigned to holds handles of its own, inside it (1 or 3) or in a heap
  // block (6): they are let go, its block is freed, and a table moved from is empty,
  // inside itself, and as good as new.
  for (const std::size_t held : {std::size_t{1}, std::size_t{3}, std::size_t{6}}) {
    for (std::size_t n = 0; n <= 9; ++n) {
      const std::vector<Handle> hs = handles(n, 7);
      const std::vector<Handle> old_a = handles(held, 900);
      const std::vector<Handle> old_b = handles(held, 950);
      {
        Counted source;
        source.assign(hs.begin(), hs.end());

        Counted copied;
        copied.assign(old_a.begin(), old_a.end());
        copied = source;  // copy assignment
        CHECK(same(copied, hs) && same(source, hs));
        CHECK(counts_are(old_a, 1));
        CHECK(counts_are(hs, 3));

        Counted target;
        target.assign(old_b.begin(), old_b.end());
        target = std::move(source);  // move assignment
        CHECK(same(target, hs));
        CHECK(same(source, {}));
        CHECK(counts_are(old_b, 1));
        CHECK(counts_are(hs, 3));

        Counted taken(std::move(target));  // move construction
        CHECK(same(taken, hs));
        CHECK(same(target, {}));
        CHECK(counts_are(hs, 3));

        // Tables moved from take elements again, across the inline size.
        const std::vector<Handle> more = handles(5, 40);
        for (const Handle& h : more) {
          source.push_back(h);
          target.insert_front(h);
        }
        CHECK(same(source, more));
        CHECK(same(target, {more[4], more[3], more[2], more[1], more[0]}));
      }
      CHECK(counts_are(hs, 1));
      CHECK_EQ(g_counted_blocks, 0L);  // every block the tables took is freed
    }
  }
}

TEST(inline_vector_a_failed_allocation_changes_nothing) {
  // Every member finds its room before it changes anything, so when the heap
  // refuses, the table is as it was: same elements, same room, same use counts.
  const std::vector<Handle> four = handles(4, 10);
  const std::vector<Handle> six = handles(6, 20);
  const std::vector<Handle> nine = handles(9, 30);
  const Handle extra = std::make_shared<const int>(99);
  {
    Counted full;  // four inside: the next element needs a heap block
    full.assign(four.begin(), four.end());
    g_fail_next = true;
    CHECK_THROWS_AS(full.push_back(extra), std::bad_alloc);
    g_fail_next = true;
    CHECK_THROWS_AS(full.insert_front(extra), std::bad_alloc);
    g_fail_next = true;
    CHECK_THROWS_AS(full.reserve(9), std::bad_alloc);
    CHECK(same(full, four));
    CHECK(full.is_inline());
    CHECK(counts_are(four, 2));
    CHECK_EQ(extra.use_count(), 1L);

    Counted larger;
    larger.assign(six.begin(), six.end());  // a heap block of six
    Counted largest;
    largest.assign(nine.begin(), nine.end());
    g_fail_next = true;
    CHECK_THROWS_AS(full = larger, std::bad_alloc);  // from inside to a block
    CHECK(same(full, four));
    CHECK(counts_are(four, 2));
    CHECK(counts_are(six, 2));
    const Handle* block = larger.data();
    g_fail_next = true;
    CHECK_THROWS_AS(larger = largest, std::bad_alloc);  // from a block to a larger one
    CHECK(same(larger, six));
    CHECK(larger.data() == block);
    CHECK(counts_are(six, 2));
    CHECK(counts_are(nine, 2));
    CHECK(!g_fail_next);  // each refusal was asked for once and happened
    full = larger;  // and the same assignments go through when the heap gives
    larger = largest;
    CHECK(same(full, six));
    CHECK(same(larger, nine));
  }
  CHECK(counts_are(four, 1) && counts_are(six, 1) && counts_are(nine, 1));
  CHECK_EQ(g_counted_blocks, 0L);
}

namespace {

// The position at the first action start of a synthetic game that has timelines
// within [least, most]; null if the game passed through none.
const t5d::GameState* with_timelines(const t5d::synthetic::Game& game, int least, int most) {
  for (const t5d::synthetic::Snapshot& s : game.snapshots) {
    const int count = s.state.multiverse().timeline_count();
    if (count >= least && count <= most) return &s.state;
  }
  return nullptr;
}

// A game that passes through positions of one to more than six timelines, kept at
// every board count on the way.
t5d::synthetic::Game a_branching_game() {
  t5d::synthetic::Spec spec;
  spec.variant = "Standard - Turn Zero";
  spec.seed = 4401;
  spec.target_active = 8;
  spec.branch_percent = 40;
  spec.target_boards = 70;
  for (int boards = 2; boards <= 70; ++boards) spec.snapshots.push_back(boards);
  spec.max_actions = 400;
  return t5d::synthetic::play_until_reached(spec, 8);
}

}  // namespace

TEST(multiverse_timeline_table_is_inside_to_four_timelines_and_a_copy_beyond_has_room_for_one_more) {
  // The ruled form (spec 3.3 item 1): up to four timelines inside the position. A
  // copy of a larger table takes one block with room for the timeline a move may
  // add, so that adding it takes no second block.
  static_assert(t5d::TimelineTable::inline_capacity == 4, "the timeline table holds four handles inside");
  const t5d::synthetic::Game game = a_branching_game();
  const t5d::GameState* four = with_timelines(game, 4, 4);
  const t5d::GameState* more = with_timelines(game, 5, 64);
  REQUIRE(four != nullptr);
  REQUIRE(more != nullptr);
  for (const t5d::synthetic::Snapshot& s : game.snapshots) {
    const t5d::Multiverse& original = s.state.multiverse();
    const t5d::Multiverse copy(original);
    const std::size_t count = static_cast<std::size_t>(original.timeline_count());
    CHECK(copy == original);
    CHECK_EQ(copy.timelines().size(), count);
    CHECK_EQ(original.timelines().is_inline(), count <= 4);
    CHECK_EQ(copy.timelines().is_inline(), count <= 4);
    if (count > 4) {
      CHECK_EQ(copy.timelines().capacity(), count + 1);
    }
  }
}
TEST(inline_vector_reserve_and_clear_keep_their_room) {
  Table t;
  t.reserve(3);
  CHECK(t.is_inline() && t.capacity() == 4);
  t.reserve(9);
  CHECK(!t.is_inline() && t.capacity() == 9);
  const std::vector<Handle> hs = handles(9, 0);
  const Handle* block = t.data();
  for (const Handle& h : hs) t.push_back(h);
  CHECK(t.data() == block);  // no growth within the reserved room
  t.clear();
  CHECK(t.empty() && t.capacity() == 9 && t.data() == block);
  CHECK(counts_are(hs, 1));
  t.assign(hs.begin(), hs.begin() + 2);
  CHECK(same(t, {hs[0], hs[1]}));
  CHECK(t.data() == block);
}

TEST(inline_vector_equality_compares_elements) {
  const std::vector<Handle> hs = handles(6, 3);
  Table a;
  Table b;
  CHECK(a == b);
  a.assign(hs.begin(), hs.end());
  b.assign(hs.begin(), hs.end() - 1);
  CHECK(!(a == b));
  b.push_back(hs.back());
  CHECK(a == b);
  b[2] = hs[0];
  CHECK(!(a == b));
}

TEST(inline_vector_with_the_pools_holds_the_same_and_reuses_its_blocks) {
  // The timeline table's form (spec 3.3 item 1): beyond four, a block from the pools.
  using Pooled = t5d::detail::InlineVector<Handle, 4, t5d::detail::PoolAllocator<Handle>>;
  namespace pool = t5d::detail::pool;
  const std::int64_t base = pool::heap_blocks();
  bool held = true;
  pool::Stats after{};
  std::thread worker([&] {
    for (int round = 0; round < 50; ++round) {
      for (std::size_t n = 0; n <= 12; ++n) {
        const std::vector<Handle> hs = handles(n, round * 100);
        Pooled table;
        for (const Handle& h : hs) table.push_back(h);
        Pooled copy(table);
        Pooled fronted;
        for (std::size_t i = n; i > 0; --i) fronted.insert_front(hs[i - 1]);
        held = held && table.size() == n && copy.size() == n && fronted.size() == n &&
               table.is_inline() == (n <= 4);
        for (std::size_t i = 0; i < n; ++i) held = held && table[i] == hs[i] && copy[i] == hs[i] && fronted[i] == hs[i];
      }
    }
    after = pool::stats();
  });
  worker.join();
  CHECK(held);
  // Blocks asked for in a round: none to four elements; from five to eight, one each
  // for the pushed table, the copy and the fronted one (3 x 4 sizes); from nine to
  // twelve, two each for the two that grow twice and one for the copy (5 x 4 sizes):
  // 32 a round, 1,600 in all. From the heap come only the most that are ever out at
  // once in each size: three of 128 bytes (eight handles: the two grown tables and
  // the copy of eight), two of 256 (sixteen: the two grown tables), and one each for
  // the copies of 5, 6, 7, 9, 10, 11 and 12 handles. Every other one is a block reused.
  CHECK_EQ(after.fresh, 12u);
  CHECK_EQ(after.reused, 1588u);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(inline_vector_with_the_pools_assignment_and_move_free_what_they_replace) {
  using Pooled = t5d::detail::InlineVector<Handle, 4, t5d::detail::PoolAllocator<Handle>>;
  namespace pool = t5d::detail::pool;
  const std::int64_t base = pool::heap_blocks();
  bool held = true;
  std::thread worker([&] {
    for (std::size_t n = 0; n <= 12; ++n) {
      const std::vector<Handle> hs = handles(n, 60);
      const std::vector<Handle> old = handles(6, 70);
      {
        Pooled source;
        source.assign(hs.begin(), hs.end());
        Pooled copied;
        copied.assign(old.begin(), old.end());
        copied = source;
        Pooled target;
        target.assign(old.begin(), old.end());
        target = std::move(source);
        Pooled taken(std::move(copied));
        held = held && same(target, hs) && same(taken, hs) && same(source, {}) && same(copied, {}) &&
               counts_are(old, 1) && counts_are(hs, 3);
      }
      held = held && counts_are(hs, 1);
    }
    pool::trim();
    held = held && pool::heap_blocks() == base;  // nothing of the tables' is left out, here or on the heap
  });
  worker.join();
  CHECK(held);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(timeline_table_grown_on_one_thread_and_freed_on_another_stays_with_the_thread_that_frees_it) {
  // The table keeps no allocator: its block comes from the pool of the thread that
  // grows it and goes to the pool of the thread that frees it, with nothing sent back
  // to the first. (With std::allocator in its place, neither pool would see a block.)
  namespace pool = t5d::detail::pool;
  const std::int64_t base = pool::heap_blocks();
  std::promise<t5d::TimelineTable> grown;
  std::promise<void> freed;
  pool::Stats grower{};
  pool::Stats freer{};
  bool had_block = false;
  std::thread growing([&] {
    t5d::TimelineTable table;
    for (int i = 0; i < 6; ++i) table.push_back(t5d::TimelineRef());
    grown.set_value(std::move(table));
    freed.get_future().wait();
    grower = pool::stats();
  });
  std::thread freeing([&] {
    {
      const t5d::TimelineTable table = grown.get_future().get();
      had_block = table.size() == 6 && !table.is_inline();
    }
    freer = pool::stats();
  });
  freeing.join();
  freed.set_value();
  growing.join();
  CHECK(had_block);
  CHECK_EQ(grower.fresh, 1u);
  CHECK_EQ(grower.waiting_bytes, 0u);
  CHECK_EQ(grower.kept_blocks, 0u);
  CHECK_EQ(freer.kept_blocks, 1u);
  CHECK_EQ(freer.fresh, 0u);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(multiverse_copy_takes_no_block_to_four_timelines_and_one_from_the_pools_beyond) {
  namespace pool = t5d::detail::pool;
  const t5d::synthetic::Game game = a_branching_game();
  const t5d::GameState* four = with_timelines(game, 4, 4);
  const t5d::GameState* more = with_timelines(game, 5, 64);
  REQUIRE(four != nullptr);
  REQUIRE(more != nullptr);
  pool::Stats start{};
  pool::Stats after_four{};
  pool::Stats after_first{};
  pool::Stats after_second{};
  bool inside = false;
  bool outside = false;
  std::thread worker([&] {
    (void)t5d::detail::PoolAllocator<int>();  // take the pool first, so its counts start here
    start = pool::stats();
    {
      const t5d::Multiverse copy(four->multiverse());
      inside = copy.timelines().is_inline() && copy == four->multiverse();
    }
    after_four = pool::stats();
    {
      const t5d::Multiverse copy(more->multiverse());
      outside = !copy.timelines().is_inline() && copy == more->multiverse();
    }
    after_first = pool::stats();
    {
      const t5d::Multiverse copy(more->multiverse());
      outside = outside && copy == more->multiverse();
    }
    after_second = pool::stats();
  });
  worker.join();
  CHECK(inside);
  CHECK(outside);
  CHECK_EQ(after_four.fresh + after_four.reused, start.fresh + start.reused);  // no block for four
  CHECK_EQ(after_first.fresh, start.fresh + 1);  // one for the table of more
  CHECK_EQ(after_first.kept_blocks, start.kept_blocks + 1);  // kept when the copy went
  CHECK_EQ(after_second.fresh, after_first.fresh);  // and the second copy has it again
  CHECK_EQ(after_second.reused, after_first.reused + 1);
}

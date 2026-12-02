// tests/test_pool.cpp - Fractal's own tests of t5d/pool.hpp (spec 3.3 item 1): the
// per-thread pools behind the rules engine's handles.
//
// The generator's pins (tests/test_legality.cpp) and the copied suite hold every
// position to what it was as copied, built with the pools, on one thread. These hold
// the pools' own promises, each case on threads of its own so that its pools' counts
// start from zero: a freed block serves the next object of its size; a block freed on
// another thread goes back to its pool; an object outlives the thread that made it,
// and its memory serves nothing else while it lives; a later thread takes over an
// ended thread's pool, and two threads alive at once never share one; a pool keeps
// no more than its bound, on its own lists and waiting from other threads; a thread
// that ends or trims with blocks waiting frees them; and a thread can still make and
// free objects while it ends, after its pool is gone or before it ever had one. Each
// case run wholly on threads of its own ends with every block back on the heap
// (pool::heap_blocks), so a pool that loses or keeps a block past its thread's end
// fails it.
//
// Threads hand over by promises and joins, never by timing. pool::heap_blocks counts
// every thread's blocks, so it is read only while no other thread is using a pool.
// Two cases put several threads on one pool's stack at once, to give a fault in its
// atomic steps the chance to show; right code cannot fail them, whatever the timing.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <future>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#include "synthetic.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/pool.hpp"
#include "t5d/state.hpp"
#include "test_framework.hpp"

namespace pool = t5d::detail::pool;
using t5d::detail::make_pooled;

namespace {

struct Payload {
  explicit Payload(std::uint64_t v) noexcept : words{v, ~v, v * 3, v ^ 0x5A5A5A5A5A5A5A5Aull} {}
  bool intact(std::uint64_t v) const noexcept {
    return words[0] == v && words[1] == ~v && words[2] == v * 3 && words[3] == (v ^ 0x5A5A5A5A5A5A5A5Aull);
  }
  std::array<std::uint64_t, 4> words;
};
using PayloadRef = std::shared_ptr<const Payload>;

std::vector<PayloadRef> make_many(std::size_t n, std::uint64_t base) {
  std::vector<PayloadRef> out;
  out.reserve(n);
  for (std::size_t i = 0; i < n; ++i) out.push_back(make_pooled<const Payload>(base + i));
  return out;
}

bool all_intact(const std::vector<PayloadRef>& v, std::uint64_t base) {
  for (std::size_t i = 0; i < v.size(); ++i) {
    if (!v[i]->intact(base + i)) return false;
  }
  return true;
}

template <class F>
void on_a_thread(F&& f) {
  std::thread t(std::forward<F>(f));
  t.join();
}

// Restores the bound when a case that changes it ends.
struct BoundGuard {
  std::size_t saved = pool::bound();
  ~BoundGuard() { pool::set_bound(saved); }
};

// A larger object, for a second size of block: twelve words beside Payload's four.
struct Wide {
  std::array<std::uint64_t, 12> words{};
};

}  // namespace

TEST(pool_a_freed_block_serves_the_next_object_of_its_size) {
  const std::int64_t base = pool::heap_blocks();
  pool::Stats freed{};
  pool::Stats after{};
  bool same_block = false;
  on_a_thread([&] {
    PayloadRef a = make_pooled<const Payload>(1);
    const void* where = a.get();
    a.reset();
    freed = pool::stats();
    PayloadRef b = make_pooled<const Payload>(2);
    same_block = b.get() == where && b->intact(2);
    after = pool::stats();
  });
  CHECK(same_block);
  CHECK_EQ(freed.kept_blocks, 1u);
  CHECK(freed.kept_bytes > 0);
  CHECK_EQ(after.fresh, 1u);
  CHECK_EQ(after.reused, 1u);
  CHECK_EQ(after.kept_blocks, 0u);
  CHECK_EQ(after.kept_bytes, 0u);  // what is taken from a list is no longer counted as kept
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_a_block_freed_on_another_thread_goes_back_to_its_pool) {
  constexpr std::size_t kN = 50;
  const std::int64_t base = pool::heap_blocks();
  std::promise<std::vector<PayloadRef>> made;
  std::promise<void> released;
  pool::Stats waiting{};
  pool::Stats after{};
  std::thread owner([&] {
    made.set_value(make_many(kN, 100));
    released.get_future().wait();
    waiting = pool::stats();
    std::vector<PayloadRef> again = make_many(kN, 200);  // from the blocks given back
    after = pool::stats();
  });
  {
    std::vector<PayloadRef> held = made.get_future().get();
    CHECK(all_intact(held, 100));
    on_a_thread([&] { held.clear(); });  // released on a third thread, the owner alive
  }
  released.set_value();
  owner.join();
  CHECK(waiting.waiting_bytes > 0);
  CHECK_EQ(after.fresh, kN);  // the first kN only
  CHECK_EQ(after.taken_back, kN);
  CHECK_EQ(after.reused, kN);
  CHECK_EQ(after.waiting_bytes, 0u);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_an_object_outlives_the_thread_that_made_it_and_its_memory_serves_nothing_else) {
  constexpr std::size_t kN = 200;
  const std::int64_t base = pool::heap_blocks();
  std::vector<PayloadRef> held;
  pool::Stats ending{};
  on_a_thread([&] {
    std::vector<PayloadRef> made = make_many(2 * kN, 1000);
    made.resize(kN);  // half dropped: the maker ends with their blocks kept
    ending = pool::stats();
    held = std::move(made);
  });  // the maker has ended
  CHECK_EQ(ending.kept_blocks, kN);
  CHECK_EQ(pool::heap_blocks(), base + static_cast<std::int64_t>(kN));  // its kept blocks freed
  CHECK(all_intact(held, 1000));
  std::set<const void*> live;
  for (const PayloadRef& p : held) live.insert(p.get());
  // Other threads make and free many objects of the same size meanwhile.
  bool aliased = false;
  for (int round = 0; round < 3; ++round) {
    on_a_thread([&] {
      for (int i = 0; i < 20; ++i) {
        std::vector<PayloadRef> churn = make_many(kN, 5000);
        for (const PayloadRef& p : churn) aliased = aliased || live.count(p.get()) != 0;
      }
    });
  }
  CHECK(!aliased);
  CHECK(all_intact(held, 1000));
  held.clear();  // released here, long after the maker ended
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_a_later_thread_takes_over_an_ended_threads_pool) {
  constexpr std::size_t kN = 30;
  const std::int64_t base = pool::heap_blocks();
  std::vector<PayloadRef> held;
  std::vector<PayloadRef> early;
  pool::Hub* first = nullptr;
  on_a_thread([&] {
    first = t5d::detail::PoolAllocator<int>().hub();
    held = make_many(kN, 7);
    early = make_many(kN, 1007);
  });
  early.clear();  // while the pool has no thread: to the heap, and nothing counted as waiting
  CHECK_EQ(pool::heap_blocks(), base + static_cast<std::int64_t>(kN));
  std::promise<pool::Hub*> taken;
  std::promise<void> released;
  pool::Stats at_start{};
  pool::Stats after{};
  std::thread later([&] {
    pool::Hub* const mine = t5d::detail::PoolAllocator<int>().hub();
    at_start = pool::stats();
    taken.set_value(mine);
    released.get_future().wait();
    std::vector<PayloadRef> again = make_many(kN, 8);
    after = pool::stats();
  });
  pool::Hub* second = taken.get_future().get();
  CHECK(first != nullptr);
  CHECK(second == first);  // the most recently given back
  CHECK_EQ(at_start.waiting_bytes, 0u);
  CHECK(all_intact(held, 7));
  held.clear();  // late releases reach the thread that took the pool over
  released.set_value();
  later.join();
  CHECK_EQ(after.taken_back, kN);
  CHECK_EQ(after.fresh, 0u);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_two_threads_alive_at_once_never_share_a_pool) {
  // An earlier thread has ended and given its pool back; the next thread takes it, and
  // a second thread started while the first is alive must get another.
  constexpr std::size_t kN = 40;
  const std::int64_t base = pool::heap_blocks();
  on_a_thread([] { (void)make_pooled<const Payload>(0); });
  struct Side {
    std::promise<pool::Hub*> hub;
    std::promise<void> go;
    std::promise<void> made;
    std::promise<void> end;
    pool::Stats stats{};
    bool intact = false;
  };
  Side a;
  Side b;
  const auto run = [](Side& side, std::uint64_t seed) {
    side.hub.set_value(t5d::detail::PoolAllocator<int>().hub());
    side.go.get_future().wait();
    const std::vector<PayloadRef> mine = make_many(kN, seed);
    side.intact = all_intact(mine, seed);
    side.stats = pool::stats();
    side.made.set_value();
    side.end.get_future().wait();
    side.intact = side.intact && all_intact(mine, seed);
  };
  std::thread first([&] { run(a, 300); });
  pool::Hub* const hub_a = a.hub.get_future().get();
  std::thread second([&] { run(b, 400); });  // the first is alive, parked
  pool::Hub* const hub_b = b.hub.get_future().get();
  a.go.set_value();
  a.made.get_future().wait();  // each makes its objects while the other is parked
  b.go.set_value();
  b.made.get_future().wait();
  a.end.set_value();
  b.end.set_value();
  first.join();
  second.join();
  CHECK(hub_a != nullptr);
  CHECK(hub_b != nullptr);
  CHECK(hub_a != hub_b);
  CHECK(a.intact);
  CHECK(b.intact);
  CHECK_EQ(a.stats.fresh, kN);
  CHECK_EQ(b.stats.fresh, kN);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_a_thread_that_ends_or_trims_with_blocks_waiting_frees_them) {
  constexpr std::size_t kN = 50;
  const std::int64_t base = pool::heap_blocks();
  for (const bool trims : {false, true}) {
    std::promise<std::vector<PayloadRef>> made;
    std::promise<void> released;
    pool::Stats waiting{};
    pool::Stats after{};
    std::int64_t blocks_after_trim = -1;
    std::thread owner([&] {
      made.set_value(make_many(kN, 500));
      released.get_future().wait();
      waiting = pool::stats();
      if (trims) {
        pool::trim();
        blocks_after_trim = pool::heap_blocks();  // every other thread is joined or waiting on this one
      }
      after = pool::stats();
    });  // it ends without allocating again: nothing took the waiting blocks back
    {
      std::vector<PayloadRef> held = made.get_future().get();
      on_a_thread([&] { held.clear(); });
    }
    released.set_value();
    owner.join();
    CHECK(waiting.waiting_bytes > 0);
    CHECK_EQ(waiting.taken_back, 0u);
    if (trims) {
      CHECK_EQ(after.waiting_bytes, 0u);
      CHECK_EQ(blocks_after_trim, base);
    } else {
      CHECK(after.waiting_bytes > 0);  // still waiting when the thread ended
    }
    CHECK_EQ(pool::heap_blocks(), base);
  }
}

TEST(pool_what_waits_from_other_threads_is_within_the_bound) {
  // The owner is parked while another thread releases its objects: nothing takes the
  // blocks back meanwhile, so only the bound can stop them piling up.
  constexpr std::size_t kN = 100;
  BoundGuard guard;
  const std::int64_t base = pool::heap_blocks();
  for (const std::size_t bound : {std::size_t{1024}, std::size_t{0}}) {
    pool::set_bound(bound);
    std::promise<std::vector<PayloadRef>> made;
    std::promise<void> released;
    pool::Stats parked{};
    pool::Stats after{};
    std::thread owner([&] {
      made.set_value(make_many(kN, 600));
      released.get_future().wait();
      parked = pool::stats();
      const std::vector<PayloadRef> again = make_many(kN, 700);
      after = pool::stats();
    });
    {
      std::vector<PayloadRef> held = made.get_future().get();
      on_a_thread([&] { held.clear(); });
    }
    released.set_value();
    owner.join();
    CHECK(parked.waiting_bytes <= bound);
    CHECK_EQ(parked.kept_bytes, 0u);
    if (bound > 0) {
      CHECK(parked.waiting_bytes > 0);
      CHECK(after.taken_back > 0);
    } else {
      CHECK_EQ(after.taken_back, 0u);
    }
    CHECK(after.taken_back < kN);  // the rest went to the heap as they were released
    CHECK_EQ(after.fresh + after.taken_back, 2 * kN);  // each object: a block taken back, or a fresh one
    CHECK_EQ(after.waiting_bytes, 0u);
    CHECK_EQ(pool::heap_blocks(), base);
  }
}

TEST(pool_blocks_taken_back_are_kept_within_the_bound_too) {
  // The owner's own lists are full to the bound with blocks of one size when it takes
  // back blocks of another: one serves the request, the rest go to the heap.
  constexpr std::size_t kSmall = 100;
  constexpr std::size_t kWide = 8;
  BoundGuard guard;
  pool::set_bound(1024);
  const std::int64_t base = pool::heap_blocks();
  std::promise<std::vector<PayloadRef>> made;
  std::promise<void> released;
  pool::Stats full{};
  pool::Stats parked{};
  pool::Stats after{};
  std::thread owner([&] {
    made.set_value(make_many(kSmall, 800));
    {
      std::vector<std::shared_ptr<const Wide>> wide;
      for (std::size_t i = 0; i < kWide; ++i) wide.push_back(make_pooled<const Wide>());
    }
    full = pool::stats();  // the eight wide blocks, freed here
    released.get_future().wait();
    parked = pool::stats();
    const PayloadRef one = make_pooled<const Payload>(1);  // its list is empty: the waiting ones are taken back
    after = pool::stats();
  });
  {
    std::vector<PayloadRef> held = made.get_future().get();
    on_a_thread([&] { held.clear(); });
  }
  released.set_value();
  owner.join();
  CHECK_EQ(full.kept_blocks, kWide);
  CHECK_EQ(full.kept_bytes, pool::bound());  // the case's premise: eight wide blocks fill the bound
  CHECK(parked.waiting_bytes > 0);
  CHECK(after.taken_back > 1);
  CHECK_EQ(after.kept_blocks, kWide);
  CHECK_EQ(after.kept_bytes, pool::bound());
  CHECK_EQ(after.returned - parked.returned, after.taken_back - 1);  // all but the one in use
  CHECK_EQ(after.fresh, kSmall + kWide);  // nothing new from the heap for the one
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_releases_from_several_threads_at_once_lose_no_block) {
  // Four threads release onto one pool's stacks at the same time, while its owner
  // keeps allocating and so keeps taking the stacks back.
  constexpr std::size_t kReleasers = 4;
  constexpr std::size_t kEach = 20000;
  BoundGuard guard;
  pool::set_bound(std::size_t{64} << 20);  // nothing is turned away: every block must come back
  const std::int64_t base = pool::heap_blocks();
  std::atomic<bool> go{false};
  std::atomic<std::size_t> ready{0};
  std::vector<std::promise<std::vector<PayloadRef>>> handed(kReleasers);
  bool intact = false;
  pool::Stats after{};
  std::vector<std::thread> releasers;
  std::vector<std::future<std::vector<PayloadRef>>> taking;
  for (std::size_t r = 0; r < kReleasers; ++r) taking.push_back(handed[r].get_future());
  for (std::size_t r = 0; r < kReleasers; ++r) {
    releasers.emplace_back([&, r] {
      std::vector<PayloadRef> mine = taking[r].get();
      ready.fetch_add(1);
      while (!go.load()) std::this_thread::yield();
      mine.clear();
    });
  }
  std::thread owner([&] {
    for (std::size_t r = 0; r < kReleasers; ++r) handed[r].set_value(make_many(kEach, r * kEach));
    while (ready.load() != kReleasers) std::this_thread::yield();
    go.store(true);
    const std::vector<PayloadRef> again = make_many(kReleasers * kEach, 9000000);  // while they release
    intact = all_intact(again, 9000000);
    after = pool::stats();
  });
  owner.join();
  for (std::thread& t : releasers) t.join();
  CHECK(intact);
  CHECK(after.fresh >= kReleasers * kEach);
  CHECK_EQ(after.fresh + after.reused, 2 * kReleasers * kEach);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_releases_while_the_owner_ends_lose_no_block) {
  // The owner ends while four threads are releasing its objects: each block either
  // reaches its stack before it closes, and is freed with it, or goes to the heap.
  constexpr std::size_t kReleasers = 4;
  constexpr std::size_t kEach = 200;
  const std::int64_t base = pool::heap_blocks();
  std::size_t leaking_rounds = 0;
  for (int round = 0; round < 1000; ++round) {
    std::atomic<bool> go{false};
    std::atomic<std::size_t> ready{0};
    std::vector<std::promise<std::vector<PayloadRef>>> handed(kReleasers);
    std::vector<std::future<std::vector<PayloadRef>>> taking;
    for (std::size_t r = 0; r < kReleasers; ++r) taking.push_back(handed[r].get_future());
    std::vector<std::thread> releasers;
    for (std::size_t r = 0; r < kReleasers; ++r) {
      releasers.emplace_back([&, r] {
        std::vector<PayloadRef> mine = taking[r].get();
        ready.fetch_add(1);
        while (!go.load()) std::this_thread::yield();
        mine.clear();
      });
    }
    std::thread owner([&] {
      for (std::size_t r = 0; r < kReleasers; ++r) handed[r].set_value(make_many(kEach, r));
      while (ready.load() != kReleasers) std::this_thread::yield();
      go.store(true);
    });  // and ends at once
    owner.join();
    for (std::thread& t : releasers) t.join();
    if (pool::heap_blocks() != base) ++leaking_rounds;
  }
  CHECK_EQ(leaking_rounds, 0u);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_size_classes_meet_at_their_edges) {
  // 1 to 16 bytes share a block size, 17 to 32 the next, and so on to 1024; a larger
  // request is the heap's and the pool keeps nothing of it.
  using Bytes = t5d::detail::PoolAllocator<unsigned char>;
  const std::int64_t base = pool::heap_blocks();
  bool aligned = true;
  bool edges = true;
  bool large_untouched = false;
  std::int64_t large_blocks = 0;
  on_a_thread([&] {
    Bytes bytes;
    const auto kept_after = [&](std::size_t n) {
      unsigned char* p = bytes.allocate(n);
      aligned = aligned && reinterpret_cast<std::uintptr_t>(p) % 16 == 0;
      p[0] = 1;
      p[n - 1] = 2;
      bytes.deallocate(p, n);
      const std::size_t kept = pool::stats().kept_bytes;
      pool::trim();
      return kept;
    };
    edges = kept_after(1) == 16 && kept_after(16) == 16 && kept_after(17) == 32 && kept_after(32) == 32 &&
            kept_after(1009) == 1024 && kept_after(1024) == 1024;
    // Within a class the freed block comes back; across the edge it does not.
    unsigned char* first = bytes.allocate(1);
    bytes.deallocate(first, 1);
    unsigned char* same = bytes.allocate(16);
    edges = edges && same == first;
    bytes.deallocate(same, 16);
    unsigned char* next = bytes.allocate(17);
    edges = edges && next != first;
    bytes.deallocate(next, 17);
    pool::trim();
    const pool::Stats before = pool::stats();
    const std::int64_t blocks = pool::heap_blocks();
    unsigned char* large = bytes.allocate(1025);
    large_blocks = pool::heap_blocks() - blocks;
    bytes.deallocate(large, 1025);
    const pool::Stats after = pool::stats();
    large_untouched = after.fresh == before.fresh && after.reused == before.reused &&
                      after.kept_bytes == before.kept_bytes && after.returned == before.returned &&
                      pool::heap_blocks() == blocks;
  });
  CHECK(aligned);
  CHECK(edges);
  CHECK_EQ(large_blocks, 1);
  CHECK(large_untouched);
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_an_allocation_too_large_to_count_is_refused) {
  t5d::detail::PoolAllocator<std::uint64_t> words;
  const std::size_t too_many = std::numeric_limits<std::size_t>::max() / sizeof(std::uint64_t) + 1;
  CHECK_THROWS_AS((void)words.allocate(too_many), std::bad_array_new_length);
}

TEST(pool_an_allocator_carried_to_another_thread_takes_from_the_heap_and_frees_to_its_maker) {
  // A container keeps the allocator it was made with. Used on another thread, it
  // takes nothing from its maker's lists (only a pool's own thread does), and what
  // it frees goes back to its maker's stack. A copy made on another thread draws on
  // that thread's pool.
  using Ints = std::vector<int, t5d::detail::PoolAllocator<int>>;
  pool::trim();  // this thread's pool takes part: start it with nothing kept
  const std::int64_t base = pool::heap_blocks();
  {
    std::promise<Ints> made;
    std::promise<void> used;
    pool::Stats handed{};
    pool::Stats after{};
    std::thread maker([&] {
      Ints v;
      v.reserve(8);
      for (int i = 0; i < 8; ++i) v.push_back(i);
      handed = pool::stats();
      made.set_value(std::move(v));
      used.get_future().wait();
      after = pool::stats();
    });
    Ints original = made.get_future().get();
    const pool::Stats mine_before = pool::stats();
    const Ints copy(original);  // on this thread: from this thread's pool
    const pool::Stats mine_after = pool::stats();
    original.push_back(8);  // grows past its room here: a block from the heap, the old one to its maker
    used.set_value();
    maker.join();
    CHECK_EQ(copy.size(), 8u);
    CHECK_EQ(original.size(), 9u);
    CHECK_EQ(original[8], 8);
    CHECK_EQ((mine_after.fresh + mine_after.reused) - (mine_before.fresh + mine_before.reused), 1u);
    CHECK_EQ(after.fresh, handed.fresh);
    CHECK_EQ(after.reused, handed.reused);
    CHECK(after.waiting_bytes > handed.waiting_bytes);
  }
  pool::trim();
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_keeps_no_more_than_its_bound) {
  BoundGuard guard;
  pool::set_bound(1024);
  const std::int64_t base = pool::heap_blocks();
  pool::Stats after{};
  pool::Stats trimmed{};
  on_a_thread([&] {
    { std::vector<PayloadRef> v = make_many(100, 0); }
    after = pool::stats();
    pool::trim();
    trimmed = pool::stats();
  });
  CHECK(after.kept_bytes <= 1024);
  CHECK(after.kept_bytes > 0);
  CHECK(after.returned > 0);
  CHECK_EQ(after.kept_blocks + after.returned, 100u);
  CHECK_EQ(trimmed.kept_bytes, 0u);
  CHECK_EQ(trimmed.kept_blocks, 0u);
  CHECK_EQ(pool::heap_blocks(), base);
}

namespace {

std::atomic<int> g_late_done{0};
std::atomic<int> g_late_had_no_pool{0};

// Made before the thread's pool, so ended after it: its destructor runs once the
// pool is gone.
struct LateUser {
  ~LateUser() {
    g_late_had_no_pool.store(t5d::detail::PoolAllocator<int>().hub() == nullptr ? 1 : 2);
    std::vector<PayloadRef> v = make_many(10, 42);
    g_late_done.store(all_intact(v, 42) ? 1 : 2);
  }
  void touch() noexcept {}
};
// One to a thread that asks for it, made when it first asks. (A thread_local at file
// scope would be made with every other of this file on a thread's first use of any.)
LateUser& late_user() {
  thread_local LateUser user;
  return user;
}

std::atomic<int> g_first_done{0};
PayloadRef g_first_kept;  // written by the ending thread, read after it is joined

// The thread's first use of the pools is in this destructor, as the thread ends: it
// takes a pool then, and the pool must still be given back before the thread is gone.
struct FirstUser {
  ~FirstUser() {
    std::vector<PayloadRef> v = make_many(10, 77);
    g_first_done.store(all_intact(v, 77) ? 1 : 2);
    g_first_kept = v[3];
  }
  void touch() noexcept {}
};
FirstUser& first_user() {
  thread_local FirstUser user;
  return user;
}

}  // namespace

TEST(pool_a_thread_makes_and_frees_objects_while_it_ends) {
  g_late_done.store(0);
  g_late_had_no_pool.store(0);
  const std::int64_t base = pool::heap_blocks();
  std::vector<PayloadRef> outlive;
  on_a_thread([&] {
    late_user().touch();
    outlive = make_many(5, 9);  // the pool is taken after the LateUser was made
  });
  CHECK_EQ(g_late_done.load(), 1);
  CHECK_EQ(g_late_had_no_pool.load(), 1);  // the pool was gone when it ran
  CHECK(all_intact(outlive, 9));
  outlive.clear();
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_a_thread_that_first_uses_the_pools_while_it_ends_leaves_nothing_behind) {
  // This holds the C++ runtime to running a thread-exit destructor that was
  // registered during the thread's exit (the pool's, registered by FirstUser's). If
  // a platform's runtime did not, the nine blocks the pool kept would stay.
  g_first_done.store(0);
  const std::int64_t base = pool::heap_blocks();
  on_a_thread([] { first_user().touch(); });
  CHECK_EQ(g_first_done.load(), 1);
  CHECK_EQ(pool::heap_blocks(), base + 1);  // the one object handed out
  CHECK(g_first_kept != nullptr && g_first_kept->intact(80));
  g_first_kept.reset();
  CHECK_EQ(pool::heap_blocks(), base);
}

TEST(pool_positions_made_on_threads_that_end_are_read_and_released_elsewhere) {
  // A game wide enough that its timeline table is past the four handles a position
  // holds inside itself, so the table's own block crosses threads with the rest.
  t5d::synthetic::Spec spec;
  spec.variant = "Standard - Turn Zero";
  spec.seed = 9157;
  spec.target_active = 6;
  spec.branch_percent = 40;
  spec.target_boards = 60;
  spec.snapshots = {10, 25, 45};
  spec.max_actions = 400;
  const t5d::synthetic::Game here = t5d::synthetic::play_until_reached(spec, 8);
  REQUIRE(here.state.multiverse().timeline_count() > 4);
  REQUIRE(!here.state.multiverse().timelines().is_inline());
  const std::int64_t base = pool::heap_blocks();
  std::optional<t5d::synthetic::Game> there;
  on_a_thread([&] { there = t5d::synthetic::play_until_reached(spec, 8); });
  CHECK(there.has_value());
  const auto same = [&] {
    if (!(there->state.multiverse() == here.state.multiverse())) return false;
    if (there->state.zobrist() != here.state.zobrist()) return false;
    if (there->snapshots.size() != here.snapshots.size()) return false;
    for (std::size_t i = 0; i < here.snapshots.size(); ++i) {
      if (!(there->snapshots[i].state.multiverse() == here.snapshots[i].state.multiverse())) return false;
    }
    return true;
  };
  CHECK(same());
  // Another game played on another thread meanwhile leaves them as they were.
  t5d::synthetic::Spec other = spec;
  other.seed = 9158;
  on_a_thread([&] { (void)t5d::synthetic::play_until_reached(other, 8); });
  CHECK(same());
  // A third thread copies the position made on the first, moves the copy and assigns
  // it, and then releases everything the first thread made: all of it equal to the
  // game played here, and every block back on the heap once that thread has ended.
  bool copies_equal = false;
  pool::Stats releaser{};
  on_a_thread([&] {
    const auto equal = [&](const t5d::GameState& s) {
      return s.multiverse() == here.state.multiverse() && s.zobrist() == here.state.zobrist() &&
             !s.multiverse().timelines().is_inline();
    };
    {
      t5d::GameState copy(there->state);
      copies_equal = equal(copy);
      t5d::GameState moved(std::move(copy));
      copies_equal = copies_equal && equal(moved);
      t5d::GameState assigned(there->start);
      assigned = std::move(moved);
      copies_equal = copies_equal && equal(assigned);
    }
    there.reset();
    releaser = pool::stats();
  });
  CHECK(copies_equal);
  CHECK(releaser.kept_blocks >= 1);  // the copies' tables at least: a table's block stays with the thread that frees it
  CHECK_EQ(pool::heap_blocks(), base);
  // Positions made here and released on a thread that then ends come back here: this
  // thread's own lists are empty, so its next game takes them back, and plays out
  // the same.
  std::optional<t5d::synthetic::Game> mine = t5d::synthetic::play_until_reached(other, 8);
  const std::uint64_t played = mine->state.zobrist();
  pool::trim();
  const pool::Stats before = pool::stats();
  on_a_thread([&] { mine.reset(); });
  const pool::Stats waiting = pool::stats();
  CHECK(waiting.waiting_bytes > 0);
  CHECK(waiting.waiting_bytes <= pool::bound());
  const t5d::synthetic::Game again = t5d::synthetic::play_until_reached(other, 8);
  CHECK(pool::stats().taken_back > before.taken_back);
  CHECK_EQ(again.state.zobrist(), played);
}

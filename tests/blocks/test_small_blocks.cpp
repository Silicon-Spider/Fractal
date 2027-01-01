// Tests of the programs' own operator new and delete (fractal/small_blocks.hpp): sizes and alignment, what comes round
// again, threads and what is left when they end, the bound, memory running out, and the faults the checked build catches.
//
// A program of its own, built twice: fractal-blocktests, and fractal-blocktests-checked with FRACTAL_CHECK_BLOCKS. It
// cannot be part of fractal-tests, where test_net_file.cpp replaces operator new. It lives in a directory of its own
// because tools/run_tests.py holds every file of tests/ to fractal-tests.
//
// The compiler may leave out a new-expression whose block nobody looks at. So these tests call the functions, and through
// pointers it cannot see into.

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "fractal/small_blocks.hpp"
#include "test_framework.hpp"

namespace sb = fractal::small_blocks;

#ifndef __cpp_sized_deallocation
// Clang before 19 leaves the sized form undeclared unless it is asked for it. The programs' own is there all the same.
void operator delete(void* p, std::size_t n) noexcept;
#endif

namespace {

void* (*volatile take)(std::size_t) = [](std::size_t n) { return ::operator new(n); };
void (*volatile give)(void*) = [](void* p) { ::operator delete(p); };
void (*volatile give_sized)(void*, std::size_t) = [](void* p, std::size_t n) { ::operator delete(p, n); };

std::uintptr_t address(const void* p) { return reinterpret_cast<std::uintptr_t>(p); }

// Blocks with a pattern of their own each, which must still be there when they are freed.
struct Held {
  unsigned char* p;
  std::size_t n;
  unsigned char tag;
};
Held hold(std::size_t n, unsigned char tag) {
  auto* p = static_cast<unsigned char*>(take(n));
  std::memset(p, tag, n);
  return {p, n, tag};
}
bool whole(const Held& h) {
  return std::all_of(h.p, h.p + h.n, [&](unsigned char b) { return b == h.tag; });
}

// How many of the `known` free blocks of n bytes the calling thread is given when it takes many more than that (something
// else may have left free blocks of the size too). They are freed again, and then the size has thousands of free blocks: so
// each test that asks this has a size of its own (small_blocks.hpp says which there are).
std::size_t found_again(const std::set<const void*>& known, std::size_t n) {
  const std::size_t count = known.size() + 5000;
  std::vector<void*> got;
  got.reserve(count);
  std::size_t seen = 0;
  for (std::size_t k = 0; k < count; ++k) {
    got.push_back(take(n));
    seen += known.count(got.back());
  }
  for (void* p : got) give(p);
  return seen;
}

// What the checked build reported, in place of ending the program.
std::vector<std::string>* reports = nullptr;
void note(const char* what, const void*) noexcept { reports->push_back(what); }

}  // namespace

// Every size that is kept holds on to the most it ever had in use, so their number is a bound on memory too: between 256
// and 1,024 bytes, where a search's blocks are of every length, there are eight and not forty-eight.
TEST(blocks_are_of_few_sizes) {
  std::set<std::size_t> all, middle;
  for (std::size_t n = 1; n <= sb::kLargest; ++n) {
    all.insert(sb::block_bytes(n));
    if (n > 256 && n <= 1024) middle.insert(sb::block_bytes(n));
  }
  CHECK_EQ(all.size(), std::size_t{44});
  CHECK_EQ(middle.size(), std::size_t{8});
}

TEST(blocks_every_size_is_aligned_apart_and_large_enough) {
  std::vector<std::size_t> sizes;
  for (std::size_t n = 0; n <= 2100; ++n) sizes.push_back(n);
  for (std::size_t n = 2048; n <= 70000; n += n / 7) {
    for (std::size_t k : {n - 1, n, n + 1}) sizes.push_back(k);
  }
  for (std::size_t k : {sb::kLargest - 1, sb::kLargest, sb::kLargest + 1}) sizes.push_back(k);
  std::vector<Held> held;
  unsigned char tag = 1;
  for (const std::size_t n : sizes) {
    held.push_back(hold(n, tag));
    tag = static_cast<unsigned char>(tag % 250 + 1);
    const Held& h = held.back();
    CHECK_EQ(address(h.p) % 16, std::uintptr_t{0});
    CHECK_EQ(sb::is_small(h.p), n <= sb::kLargest);
    if (n <= sb::kLargest) {
      const std::size_t need = std::max<std::size_t>(n, 1);
      CHECK(sb::block_bytes(n) >= need);
      CHECK(sb::block_bytes(n) <= std::max(need + 15, need + need / 4));
    }
  }
  std::vector<std::pair<std::uintptr_t, std::size_t>> spans;
  for (const Held& h : held) spans.emplace_back(address(h.p), std::max<std::size_t>(h.n, 1));
  std::sort(spans.begin(), spans.end());
  for (std::size_t k = 1; k < spans.size(); ++k) CHECK(spans[k - 1].first + spans[k - 1].second <= spans[k].first);
  for (const Held& h : held) {
    CHECK(whole(h));
    if (h.n % 2 == 0) give(h.p); else give_sized(h.p, h.n);
  }
  give(nullptr);
}

TEST(blocks_a_freed_block_is_the_next_one_of_its_size) {
  for (const unsigned n : {1u, 16u, 17u, 100u, 1024u, 1025u, 5000u, 32768u}) {
    void* const a = take(n);
    void* const b = take(n);
    CHECK_NE(a, b);
    give(a);
    give(b);
    CHECK_EQ(take(n), b);
    CHECK_EQ(take(n), a);
    give(a);
    give(b);
  }
}

// Random taking and freeing against the patterns: nothing that is handed out overlaps or is changed by the allocator.
TEST(blocks_hold_their_contents_through_random_use) {
  std::mt19937 rng(7);
  std::vector<Held> held;
  std::size_t broken = 0;
  for (int step = 0; step < 200000; ++step) {
    const bool grow = step / 20000 % 2 == 0;  // ten stretches, each either mostly taking or mostly freeing
    if (held.empty() || rng() % 8 < (grow ? 5u : 3u)) {
      const unsigned shape = rng() % 16;
      const std::size_t n = shape < 12 ? rng() % 400 : shape < 15 ? rng() % 6000 : rng() % 50000;
      held.push_back(hold(n, static_cast<unsigned char>(rng())));
    } else {
      std::swap(held[rng() % held.size()], held.back());
      if (!whole(held.back())) ++broken;
      give(held.back().p);
      held.pop_back();
    }
  }
  for (const Held& h : held) {
    if (!whole(h)) ++broken;
    give_sized(h.p, h.n);
  }
  CHECK_EQ(broken, std::size_t{0});
}

TEST(blocks_the_other_forms_of_new_and_delete_go_together) {
  struct alignas(64) Wide {
    unsigned char b[192];
  };
  std::vector<std::unique_ptr<Wide>> wide;
  std::vector<std::unique_ptr<Wide[]>> rows;
  for (int k = 0; k < 200; ++k) {
    wide.push_back(std::make_unique<Wide>());
    rows.push_back(std::make_unique<Wide[]>(static_cast<std::size_t>(k % 5 + 1)));
    CHECK_EQ(address(wide.back().get()) % 64, std::uintptr_t{0});
    CHECK_EQ(address(rows.back().get()) % 64, std::uintptr_t{0});
  }
  for (const std::size_t a : {std::size_t{32}, std::size_t{64}, std::size_t{256}, std::size_t{4096}}) {
    void* const p = ::operator new(100, std::align_val_t{a});
    CHECK_EQ(address(p) % a, std::uintptr_t{0});
    CHECK(!sb::is_small(p));
    ::operator delete(p, std::align_val_t{a});
  }
  void* const quiet = ::operator new(100, std::nothrow);
  CHECK(sb::is_small(quiet));
  ::operator delete(quiet, std::nothrow);
  void* const row = ::operator new[](100);
  CHECK(sb::is_small(row));
  ::operator delete[](row);
}

// A thread ends with blocks in its lists: later threads have them, and no slab is taken for those.
TEST(blocks_a_thread_that_ends_hands_its_blocks_over) {
  constexpr std::size_t kSize = 1024;
  constexpr std::size_t kCount = 1000;
  std::set<const void*> first;
  const auto use = [&](std::set<const void*>& into) {
    std::vector<void*> got;
    for (std::size_t k = 0; k < kCount; ++k) got.push_back(take(kSize));
    into.insert(got.begin(), got.end());
    for (void* p : got) give(p);
  };
  std::thread([&] { use(first); }).join();
  CHECK_EQ(first.size(), kCount);
  const std::size_t before = sb::committed();
  for (int round = 0; round < 50; ++round) {
    std::set<const void*> next;
    std::thread([&] { use(next); }).join();
  }
  CHECK(sb::committed() <= before + 2 * sb::kSlabBytes);  // the sets' own nodes may need some; 50 MB went through
  CHECK_EQ(found_again(first, kSize), first.size());
}

// A thread that only frees, and one whose thread_local objects free after its lists have been handed over.
TEST(blocks_freed_by_a_thread_that_never_took_any_or_is_ending_are_not_lost) {
  constexpr std::size_t kSize = 896, kOther = 768;
  std::vector<void*> blocks;
  for (int k = 0; k < 300; ++k) blocks.push_back(take(kSize));
  const std::set<const void*> known(blocks.begin(), blocks.end());
  std::thread([&] { for (void* p : blocks) give(p); }).join();
  CHECK_EQ(found_again(known, kSize), known.size());

  static std::set<const void*> late;
  struct Keeper {
    std::vector<void*> held;
    ~Keeper() {
      for (void* p : held) give(p);
      void* const p = take(kOther);  // and a block can still be had
      give(p);
    }
  };
  std::thread([] {
    thread_local Keeper keeper;  // made before the thread's first small block, so destroyed after the hand-over
    void* (*volatile plain)(std::size_t) = take;
    (void)keeper.held.size();
    std::vector<void*> got;
    for (int k = 0; k < 300; ++k) got.push_back(plain(kOther));
    late.insert(got.begin(), got.end());
    keeper.held = std::move(got);
  }).join();
  CHECK_EQ(late.size(), std::size_t{300});
  CHECK_EQ(found_again(late, kOther), late.size());
}

// The bound on what a thread keeps, whatever it did before: while it lives, another thread is given all that it freed but
// two batches. It goes through its own batch put aside again and again, and that batch's count is kept in a block which
// its user had written over.
TEST(blocks_a_thread_keeps_two_batches_of_a_size_and_no_more) {
  constexpr std::size_t kSize = 512;
  const std::size_t batch = sb::batch_blocks(kSize);
  std::set<const void*> known;
  std::mutex lock;
  std::condition_variable turned;
  bool freed = false, looked = false;
  std::size_t broken = 0;
  std::thread other([&] {
    std::vector<Held> held;
    const auto take_to = [&](std::size_t count) {
      while (held.size() < count) {
        held.push_back(hold(kSize, static_cast<unsigned char>(1 + held.size() % 7)));
        known.insert(held.back().p);
      }
    };
    const auto free_to = [&](std::size_t count) {
      while (held.size() > count) {
        if (!whole(held.back())) ++broken;
        give(held.back().p);
        held.pop_back();
      }
    };
    take_to(8 * batch);
    for (std::size_t round = 0; round < 30; ++round) {  // over one batch's edge, over two, and far
      free_to(5 * batch + round);
      take_to(7 * batch - round);
      free_to(5 * batch - round);
      take_to(8 * batch);
    }
    free_to(5 * batch + batch / 4);  // leaves three quarters of a batch, and one put aside
    take_to(6 * batch + batch / 2);  // half of that one too: nothing from the stock, which would set the count right
    free_to(0);
    std::unique_lock<std::mutex> guard(lock);
    freed = true;
    turned.notify_all();
    turned.wait(guard, [&] { return looked; });
  });
  {
    std::unique_lock<std::mutex> guard(lock);
    turned.wait(guard, [&] { return freed; });
    CHECK_EQ(broken, std::size_t{0});
    CHECK(known.size() >= 8 * batch);
    CHECK(found_again(known, kSize) + 2 * batch >= known.size());
    looked = true;
  }
  turned.notify_all();
  other.join();
}

// A block taken by a thread_local object's destructor, after the lists have been handed over, comes off a whole batch: the
// rest of the batch is there for others.
TEST(blocks_taken_by_an_ending_thread_leave_the_rest_of_their_batch) {
  constexpr std::size_t kSize = 448;
  std::vector<void*> blocks;
  for (std::size_t k = 0; k < 6 * sb::batch_blocks(kSize); ++k) blocks.push_back(take(kSize));
  const std::set<const void*> known(blocks.begin(), blocks.end());
  std::thread([&] { for (void* p : blocks) give(p); }).join();  // six whole batches in the stock
  struct Taker {
    int count = 0;
    ~Taker() {
      std::array<void*, 4> got{};
      for (int k = 0; k < count; ++k) got[static_cast<std::size_t>(k)] = take(kSize);
      for (int k = 0; k < count; ++k) give(got[static_cast<std::size_t>(k)]);
    }
  };
  std::thread([] {
    thread_local Taker taker;  // as Keeper above: destroyed after the hand-over
    taker.count = 4;
    give(take(16));
  }).join();
  CHECK_EQ(found_again(known, kSize), known.size());
}

// Many threads put whole batches of one size in the stock and take them out, all at once: no block is ever given to two.
TEST(blocks_of_one_stock_used_by_many_threads_at_once_are_given_once) {
  constexpr std::size_t kSize = 1280, kThreads = 8;
  const std::size_t count = 5 * sb::batch_blocks(kSize);
  std::atomic<std::size_t> ready{0}, broken{0};
  std::vector<std::thread> threads;
  for (std::size_t t = 0; t < kThreads; ++t) {
    threads.emplace_back([&, t] {
      std::vector<void*> got(count);
      ready.fetch_add(1);
      while (ready.load() < kThreads) std::this_thread::yield();
      for (std::size_t round = 0; round < 3000; ++round) {
        for (std::size_t k = 0; k < count; ++k) {
          got[k] = take(kSize);
          const std::size_t mine = (round * count + k) * kThreads + t;
          std::memcpy(static_cast<unsigned char*>(got[k]) + 512, &mine, sizeof mine);
        }
        for (std::size_t k = 0; k < count; ++k) {
          const std::size_t mine = (round * count + k) * kThreads + t;
          if (std::memcmp(static_cast<unsigned char*>(got[k]) + 512, &mine, sizeof mine) != 0) broken.fetch_add(1);
          give(got[k]);
        }
      }
    });
  }
  for (std::thread& t : threads) t.join();
  CHECK_EQ(broken.load(), std::size_t{0});
}

// Many threads take slabs at once, each of a size of its own: no slab is cut up for two of them.
TEST(blocks_of_slabs_taken_by_many_threads_at_once_are_apart) {
  constexpr std::array<std::size_t, 12> kSizes{5120, 6144, 7168, 8192, 10240, 12288, 14336, 16384, 20480, 24576, 28672, 32768};
  std::atomic<std::size_t> ready{0}, holding{0}, broken{0};
  std::vector<std::thread> threads;
  for (std::size_t t = 0; t < kSizes.size(); ++t) {
    threads.emplace_back([&, t] {
      const std::size_t count = 12 * sb::kSlabBytes / kSizes[t];
      std::vector<Held> held;
      held.reserve(count);
      ready.fetch_add(1);
      while (ready.load() < kSizes.size()) std::this_thread::yield();
      for (std::size_t k = 0; k < count; ++k) held.push_back(hold(kSizes[t], static_cast<unsigned char>(t + 1)));
      holding.fetch_add(1);
      while (holding.load() < kSizes.size()) std::this_thread::yield();
      for (const Held& h : held) {
        if (!whole(h)) broken.fetch_add(1);
      }
      for (const Held& h : held) give(h.p);
    });
  }
  for (std::thread& t : threads) t.join();
  CHECK_EQ(broken.load(), std::size_t{0});
}

// One thread takes, another frees, for long: what goes one way comes back through the stock.
TEST(blocks_that_one_thread_takes_and_another_frees_come_round) {
  constexpr std::size_t kSize = 640, kAtOnce = 500;
  std::mutex lock;
  std::condition_variable turned;
  std::vector<Held> between;
  bool done = false;
  std::size_t broken = 0;
  between.reserve(kAtOnce);
  std::thread other([&] {
    std::vector<Held> mine;
    mine.reserve(kAtOnce);
    for (;;) {
      {
        std::unique_lock<std::mutex> guard(lock);
        turned.wait(guard, [&] { return done || !between.empty(); });
        if (between.empty()) return;
        std::swap(mine, between);
      }
      turned.notify_all();
      for (const Held& h : mine) {
        if (!whole(h)) ++broken;
        give(h.p);
      }
      mine.clear();
    }
  });
  const std::size_t before = sb::committed();
  std::vector<Held> batch;
  batch.reserve(kAtOnce);
  for (int round = 0; round < 400; ++round) {  // 200,000 blocks, 128 MB in all
    for (std::size_t k = 0; k < kAtOnce; ++k) batch.push_back(hold(kSize, static_cast<unsigned char>(round + static_cast<int>(k))));
    std::unique_lock<std::mutex> guard(lock);
    turned.wait(guard, [&] { return between.empty(); });
    std::swap(batch, between);
    guard.unlock();
    turned.notify_all();
  }
  {
    const std::lock_guard<std::mutex> guard(lock);
    done = true;
  }
  turned.notify_all();
  other.join();
  CHECK_EQ(broken, std::size_t{0});
  CHECK(sb::committed() - before <= 16 * sb::kSlabBytes);
}

// Many threads at once, each freeing what others took, started and ended again and again.
TEST(blocks_pass_between_many_threads_that_start_and_end) {
  constexpr std::size_t kSlots = 512, kThreads = 8;
  std::array<std::atomic<Held*>, kSlots> slots{};
  std::atomic<std::size_t> broken{0};
  const auto drop = [&](Held* h) {
    if (h == nullptr) return;
    if (!whole(*h)) broken.fetch_add(1);
    give(h->p);
    delete h;
  };
  for (unsigned round = 0; round < 12; ++round) {
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < kThreads; ++t) {
      threads.emplace_back([&, t] {
        std::mt19937 rng(round * 100 + t);
        for (int k = 0; k < 20000; ++k) {
          const std::size_t n = rng() % 64 == 0 ? rng() % 40000 : rng() % 600;
          auto* h = new Held(hold(n, static_cast<unsigned char>(rng())));
          drop(slots[rng() % kSlots].exchange(h, std::memory_order_acq_rel));
        }
      });
    }
    for (std::thread& t : threads) t.join();
  }
  for (auto& s : slots) drop(s.exchange(nullptr));
  CHECK_EQ(broken.load(), std::size_t{0});
}

TEST(blocks_past_the_bound_come_from_malloc) {
  constexpr std::size_t kSize = 30000;
  const std::size_t before = sb::committed();
  sb::set_limit(before);
  std::vector<Held> held;
  for (int k = 0; k < 400; ++k) held.push_back(hold(kSize, static_cast<unsigned char>(k)));
  CHECK_EQ(sb::committed(), before);
  CHECK(!sb::is_small(held.back().p));
  for (const Held& h : held) {
    CHECK(whole(h));
    give(h.p);
  }
  sb::set_limit(sb::kRange);
  held.clear();
  for (int k = 0; k < 400; ++k) held.push_back(hold(kSize, static_cast<unsigned char>(k)));
  CHECK(sb::committed() > before);
  CHECK(sb::is_small(held.back().p));
  for (const Held& h : held) give(h.p);
}

TEST(blocks_when_memory_runs_out_the_handler_is_called_and_then_bad_alloc_thrown) {
  const std::size_t too_much = std::numeric_limits<std::size_t>::max() / 4;
  CHECK_THROWS_AS(take(too_much), std::bad_alloc);
  CHECK(::operator new(too_much, std::nothrow) == nullptr);
  static int calls;
  calls = 0;
  std::set_new_handler([] {
    if (++calls == 3) std::set_new_handler(nullptr);
  });
  CHECK_THROWS_AS(take(too_much), std::bad_alloc);
  CHECK_EQ(calls, 3);
  CHECK(std::get_new_handler() == nullptr);
}

TEST(blocks_the_checked_build_catches_wrong_frees_and_late_writes) {
  if (!sb::checked()) return;
  std::vector<std::string> said;
  said.reserve(16);
  reports = &said;
  const sb::FaultHandler before = sb::set_fault_handler(&note);
  auto* const a = static_cast<unsigned char*>(take(200));
  auto* const b = static_cast<unsigned char*>(take(200));
  CHECK_EQ(static_cast<int>(a[0]), 0xCD);
  CHECK_EQ(static_cast<int>(a[199]), 0xCD);
  give(a + 16);  // inside a block
  REQUIRE_EQ(said.size(), std::size_t{1});
  CHECK_EQ(said[0], std::string("freed, but no block starts there"));
  give_sized(a, 300);
  REQUIRE_EQ(said.size(), std::size_t{2});
  CHECK_EQ(said[1], std::string("freed with a size that is not its own"));
  give_sized(a, 200);
  REQUIRE_EQ(said.size(), std::size_t{2});
  give(a);  // at once
  REQUIRE_EQ(said.size(), std::size_t{3});
  CHECK_EQ(said[2], std::string("freed twice, or never handed out"));
  give(b);
  give(a);  // with another freed between
  std::thread([&] { give(b); }).join();  // and on another thread
  REQUIRE_EQ(said.size(), std::size_t{5});
  CHECK_EQ(said[4], said[2]);
  // The double frees were left undone: the two blocks are still two.
  b[150] = 1;  // after it was freed
  void* const c = take(200);
  CHECK_EQ(c, static_cast<void*>(b));
  REQUIRE_EQ(said.size(), std::size_t{6});
  CHECK_EQ(said[5], std::string("written to after it was freed"));
  CHECK_EQ(take(200), static_cast<void*>(a));
  CHECK_EQ(said.size(), std::size_t{6});
  give(a);
  give(b);
  CHECK_EQ(said.size(), std::size_t{6});
  sb::set_fault_handler(before);
  reports = nullptr;
}

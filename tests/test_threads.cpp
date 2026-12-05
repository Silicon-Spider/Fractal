// tests/test_threads.cpp - the tests of Lazy SMP (include/fractal/engine.hpp, "The threads";
// docs/SPEC.md 6, NA8; 12.1, NM16's "a Lazy SMP run returns a legal turn" and NM17's "thread on
// the Lazy SMP tests"). The suite the thread-sanitiser job is for: it STARTS THREADS, and it is
// never left out of that job (docs/gates/G1c-driver.md, ruling 37).
//
// New code, written for Fractal from the spec's text and the session's design brief. It reads
// the copied engine through its public headers and the positions of tests/engine_helpers.hpp;
// it implements no rule, and takes no position or test from any other implementation or
// engine. Every check is made on the test's own thread, after the threads it waits for are
// joined (the runner's failure counter is a plain int). Searches are kept to a few hundred
// nodes, so that the suite stays short under the sanitiser.
//
// The cases, each isolated, each printing one line of what it compared:
//  1. A Lazy SMP run returns a legal turn (replayed and submitted) with 2, 4 and 8 threads on
//     four positions, under a node limit and under a depth; every thread started is joined.
//  2. stop() from another thread ends every worker: one end record, no thread alive.
//  3. Two engines in one process do not share a table: a one-thread engine searching while a
//     four-thread engine searches the same position gives the records a one-thread engine
//     gives alone.
//  4. Many short searches in a row leak no thread and keep no pooled block.
//  5. A helper that throws: the main thread's answer stands, the failure is counted.
//  6. The node clock with several threads reads no clock; its soft limit is compared with the
//     sum over the threads; the end record's nodes are that sum.
//  7. The table's generation advances once a go, whatever the thread count (the engine owns it;
//     no search thread writes it), and a new game sets it back to 0.
//  8. The wall clock's hard limit, with 2 and 4 threads, stops the main thread at the poll that
//     reads the clock past it (a fake clock).
//  9. The node clock's hard limit, with 2 and 4 threads, caps the sum over the threads where the
//     soft limit cannot end the search first.
// 10. The node counts: each thread's count in the end record, the main thread's first, summing
//     to its nodes; every helper searched; an info record's nodes the main thread's plus the
//     helpers' (equal with one thread).
// 11. The node cap N with 2, 4 and 8 threads on four positions: the threads' nodes sum to at
//     most N + t (the shared count; the header comment's rule).
// 12. Each thread, helpers included, has trimmed its handle pool when it ends (the seam
//     on_thread_end, after the trim).
//
// Every wait is bounded and every case holds a watchdog (tests/engine_helpers.hpp).

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "engine_helpers.hpp"
#include "fractal/engine.hpp"
#include "t5d/pool.hpp"
#include "test_framework.hpp"

using namespace fractal_engine_test;

namespace {

void setup(Engine& e, int threads) {
  if (auto err = e.set_option("Hash", "64")) throw std::runtime_error(*err);
  if (auto err = e.set_option("Threads", std::to_string(threads))) throw std::runtime_error(*err);
}

}  // namespace

TEST(threads_lazy_smp_returns_legal_turns) {
  const Watchdog dog("threads_lazy_smp_returns_legal_turns");
  int turns = 0;
  std::uint64_t nodes = 0;
  for (const int t : {2, 4, 8}) {
    Engine e;
    setup(e, t);
    for (const char* v : {"Very Small", "Very Small - Open", "Small", "Standard - Turn Zero"}) {
      REQUIRE(!e.set_position(position_of(v)));
      for (const GoLimits& l : {nodes_limit(300), depth_limit(1)}) {
        Collector c;
        REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
        const EndRecord& r = c.ends.back();
        REQUIRE_EQ(r.kind, EndKind::Turn);
        CHECK_EQ(r.threads, t);
        CHECK_EQ(r.helper_failures, 0);
        REQUIRE(r.turn.has_value());
        CHECK(legal_turn(e.position().turn_start, *r.turn));
        nodes += r.nodes;
        ++turns;
      }
    }
    CHECK_EQ(e.live_threads(), 0);
    CHECK_EQ(e.threads_started(), e.threads_joined());
    CHECK_EQ(e.threads_started(), static_cast<std::uint64_t>(8 * t));
  }
  CHECK_EQ(turns, 24);
  std::printf("  %d Lazy SMP runs with 2, 4 and 8 threads on 4 positions (nodes 300, depth 1): every turn legal, %llu nodes in all, "
              "every thread joined\n",
              turns, static_cast<unsigned long long>(nodes));
}

TEST(threads_stop_from_another_thread) {
  const Watchdog dog("threads_stop_from_another_thread");
  int runs = 0;
  for (const int t : {2, 4}) {
    Engine e;
    setup(e, t);
    REQUIRE(!e.set_position(position_of("Small")));
    Collector c;
    REQUIRE(!e.go(infinite(), c.sink()));
    std::thread stopper([&]() {
      c.wait_infos(1);
      e.stop();
    });
    stopper.join();
    e.wait();
    CHECK_EQ(c.end_count(), std::size_t{1});
    CHECK(c.info_count() >= 1);
    CHECK(c.ends.back().stopped);
    CHECK(!e.thinking());
    CHECK_EQ(e.live_threads(), 0);
    CHECK_EQ(e.threads_started(), static_cast<std::uint64_t>(t));
    CHECK_EQ(e.threads_joined(), static_cast<std::uint64_t>(t));
    ++runs;
  }
  CHECK_EQ(runs, 2);
  std::printf("  %d infinite Lazy SMP searches (2 and 4 threads) stopped from another thread: one end record each, every worker joined\n",
              runs);
}

TEST(threads_two_engines_do_not_share_a_table) {
  const Watchdog dog("threads_two_engines_do_not_share_a_table");
  const GamePosition p = position_of("Small");
  // Alone: one thread, 400 nodes.
  Engine alone;
  setup(alone, 1);
  REQUIRE(!alone.set_position(p));
  Collector a;
  REQUIRE_EQ(run_go(alone, a, nodes_limit(400)), std::size_t{1});
  // The same, while a four-thread engine searches the same position on its own table.
  Engine busy;
  setup(busy, 4);
  REQUIRE(!busy.set_position(p));
  Engine quiet;
  setup(quiet, 1);
  REQUIRE(!quiet.set_position(p));
  Collector b;
  Collector q;
  REQUIRE(!busy.go(infinite(), b.sink()));
  CHECK(b.wait_infos(1));  // the busy engine's table holds entries of this position by now
  REQUIRE_EQ(run_go(quiet, q, nodes_limit(400)), std::size_t{1});
  busy.stop();
  busy.wait();
  CHECK_EQ(b.end_count(), std::size_t{1});
  CHECK(transcript(q) == transcript(a));
  std::printf("  a one-thread search of 400 nodes beside a four-thread engine on the same position: its records equal a lone "
              "engine's (%zu bytes)\n",
              transcript(a).size());
}

TEST(threads_many_short_searches_leak_nothing) {
  const Watchdog dog("threads_many_short_searches_leak_nothing");
  Engine e;
  setup(e, 4);
  REQUIRE(!e.set_position(position_of("Very Small")));
  Collector c;
  REQUIRE_EQ(run_go(e, c, nodes_limit(20)), std::size_t{1});
  const std::int64_t blocks = t5d::detail::pool::heap_blocks();
  constexpr int kRuns = 60;
  int ended = 0;
  for (int k = 0; k < kRuns; ++k) {
    if (run_go(e, c, nodes_limit(20), k % 3 == 0) == 1) ++ended;
    CHECK_EQ(e.live_threads(), 0);
  }
  CHECK_EQ(ended, kRuns);
  CHECK_EQ(e.threads_started(), static_cast<std::uint64_t>(4 * (kRuns + 1)));
  CHECK_EQ(e.threads_joined(), e.threads_started());
  // Every search thread ended with its go, freeing what its pool kept; the blocks the pools hold
  // are what they held after the first go.
  CHECK_EQ(t5d::detail::pool::heap_blocks(), blocks);
  std::printf("  %d short Lazy SMP searches (4 threads, a third stopped at once): %llu threads started and joined, none alive, "
              "the pools' heap blocks %lld before and after\n",
              kRuns, static_cast<unsigned long long>(e.threads_started()), static_cast<long long>(blocks));
}

TEST(threads_a_helper_that_throws) {
  const Watchdog dog("threads_a_helper_that_throws");
  fractal::EngineSeams s;
  s.on_thread = [](int i) {
    if (i == 2) throw std::runtime_error("planted in a helper");
  };
  Engine e(s);
  setup(e, 3);
  REQUIRE(!e.set_position(position_of("Very Small")));
  Collector c;
  REQUIRE_EQ(run_go(e, c, depth_limit(2)), std::size_t{1});
  const EndRecord& r = c.ends.back();
  CHECK_EQ(r.kind, EndKind::Turn);
  CHECK_EQ(r.helper_failures, 1);
  REQUIRE(r.turn.has_value());
  CHECK(legal_turn(e.position().turn_start, *r.turn));
  CHECK_EQ(e.live_threads(), 0);
  std::printf("  a helper of three threw: the main thread's legal turn stands, 1 helper failure counted\n");
}

namespace {

// A clock seam that throws when read, counting the reads.
fractal::EngineSeams throwing_clock(std::atomic<int>& reads) {
  fractal::EngineSeams s;
  s.clock_us = [&reads]() -> std::int64_t {
    reads.fetch_add(1);
    throw std::runtime_error("the clock was read");
  };
  return s;
}

std::uint64_t sum_of(const std::vector<std::uint64_t>& v) { return std::accumulate(v.begin(), v.end(), std::uint64_t{0}); }

}  // namespace

TEST(threads_node_clock) {
  const Watchdog dog("threads_node_clock");
  int runs = 0;
  for (const int t : {2, 4}) {
    std::atomic<int> reads{0};
    Engine e(throwing_clock(reads));
    setup(e, t);
    REQUIRE(!e.set_option("Nodestime", "20"));
    REQUIRE(!e.set_position(position_of("Small")));
    Collector c;
    GoLimits l;
    l.clocks[0].time = 400;  // MoveOverhead 30: hard 74 ms, 1,480 nodes; soft 9 ms, 180 nodes
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    CHECK_EQ(r.kind, EndKind::Turn);
    CHECK_EQ(reads.load(), 0);
    REQUIRE(r.time.has_value());
    CHECK_EQ(*r.time, static_cast<std::int64_t>(r.nodes / 20));
    // The sum over the threads: at least the main thread's own last iteration.
    REQUIRE(!c.infos.empty());
    CHECK(r.nodes >= c.infos.back().nodes);
    CHECK_EQ(sum_of(r.thread_nodes), r.nodes);
    // The soft limit is compared with the sum (the info's nodes): every iteration before the
    // last stayed under it, and the cap of 1,480 + t holds the whole.
    for (std::size_t k = 0; k + 1 < c.infos.size(); ++k) CHECK(c.infos[k].nodes < 180);
    CHECK(r.nodes <= 1480 + static_cast<std::uint64_t>(t));
    ++runs;
    std::printf("  Nodestime 20 with %d threads: no clock read, %llu nodes over the threads, time %lld ms = nodes / 20, %zu "
                "iterations\n",
                t, static_cast<unsigned long long>(r.nodes), static_cast<long long>(*r.time), c.infos.size());
  }
  CHECK_EQ(runs, 2);
}

TEST(threads_generation_once_a_go) {
  const Watchdog dog("threads_generation_once_a_go");
  int gos = 0;
  for (const int t : {1, 2, 4, 8, 16}) {
    Engine e;
    setup(e, t);
    REQUIRE(!e.set_position(position_of("Very Small")));
    REQUIRE(!e.prepare());
    CHECK_EQ(e.table_generation(), 0);
    for (int k = 1; k <= 3; ++k) {
      Collector c;
      REQUIRE_EQ(run_go(e, c, k == 2 ? depth_limit(2) : nodes_limit(200)), std::size_t{1});
      CHECK_EQ(e.table_generation(), k);
      ++gos;
    }
    REQUIRE(!e.new_game());
    CHECK_EQ(e.table_generation(), 0);
    Collector c;
    REQUIRE_EQ(run_go(e, c, nodes_limit(200)), std::size_t{1});
    CHECK_EQ(e.table_generation(), 1);
    ++gos;
  }
  CHECK_EQ(gos, 20);
  std::printf("  %d gos with 1, 2, 4, 8 and 16 threads: the table's generation advanced by one each, and a new game set it "
              "back to 0\n",
              gos);
}

TEST(threads_wall_clock_hard_limit) {
  const Watchdog dog("threads_wall_clock_hard_limit");
  int compared = 0;
  for (const int t : {2, 4}) {
    // A fake clock that stands still, then jumps a day ahead after 60 reads. Only the main
    // thread and go()'s caller read it.
    std::atomic<int> reads{0};
    fractal::EngineSeams seams;
    seams.clock_us = [&reads]() -> std::int64_t {
      const int n = reads.fetch_add(1) + 1;
      return n > 60 ? std::int64_t{86400} * 1000000 : 0;
    };
    Engine e(seams);
    setup(e, t);
    REQUIRE(!e.set_option("MoveOverhead", "0"));
    REQUIRE(!e.set_position(position_of("Small")));
    Collector c;
    // wtime 40,000: soft 1,000 ms, hard 8,000 ms. `nodes 20000` is only a backstop: a search the
    // hard limit failed to stop ends there, and the bound below fails, rather than running on to
    // the end of a deep iteration.
    GoLimits l = nodes_limit(20000);
    l.clocks[0].time = 40000;
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.stopped);
    REQUIRE_EQ(r.thread_nodes.size(), static_cast<std::size_t>(t));
    // The main thread stopped at the poll that read the jump: its polls, the start's read and
    // the iterations' reads come to 60.
    CHECK(r.thread_nodes[0] <= 62);
    CHECK(legal_turn(e.position().turn_start, *r.turn));
    compared += 4;
    std::printf("  %d threads, the clock past the hard limit at its 61st read: the main thread stopped at %llu nodes, %llu "
                "over the threads\n",
                t, static_cast<unsigned long long>(r.thread_nodes[0]), static_cast<unsigned long long>(r.nodes));
  }
  CHECK_EQ(compared, 8);
}

TEST(threads_node_clock_hard_limit) {
  const Watchdog dog("threads_node_clock_hard_limit");
  int compared = 0;
  for (const int t : {2, 4}) {
    std::atomic<int> reads{0};
    Engine e(throwing_clock(reads));
    setup(e, t);
    REQUIRE(!e.set_option("Nodestime", "20"));
    REQUIRE(!e.set_position(position_of("Small")));
    Collector c;
    GoLimits l;
    l.movetime = 45;  // MoveOverhead 30: soft = hard = 15 ms, 300 nodes
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.stopped);
    CHECK(r.nodes <= 300 + static_cast<std::uint64_t>(t));
    CHECK_EQ(reads.load(), 0);
    compared += 3;
    std::printf("  Nodestime 20, movetime 45, %d threads: the hard limit of 300 nodes held the sum to %llu\n", t,
                static_cast<unsigned long long>(r.nodes));
  }
  CHECK_EQ(compared, 6);
}

TEST(threads_node_counts_are_the_sum) {
  const Watchdog dog("threads_node_counts_are_the_sum");
  int compared = 0;
  for (const int t : {1, 2, 4}) {
    Engine e;
    setup(e, t);
    REQUIRE(!e.set_position(position_of("Small")));
    Collector c;
    REQUIRE_EQ(run_go(e, c, nodes_limit(3000)), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    REQUIRE_EQ(r.thread_nodes.size(), static_cast<std::size_t>(t));
    CHECK_EQ(sum_of(r.thread_nodes), r.nodes);
    for (int k = 1; k < t; ++k) CHECK(r.thread_nodes[static_cast<std::size_t>(k)] > 0);  // every helper searched
    REQUIRE(!c.infos.empty());
    for (const InfoRecord& i : c.infos) CHECK(i.nodes >= i.main_nodes);
    const InfoRecord& last = c.infos.back();
    if (t == 1) {
      CHECK_EQ(last.nodes, last.main_nodes);
    } else {
      CHECK(last.nodes > last.main_nodes);  // the helpers' polls are in it
    }
    compared += 4;
    std::string counts;
    for (const std::uint64_t n : r.thread_nodes) counts += (counts.empty() ? "" : " + ") + std::to_string(n);
    std::printf("  nodes 3000, %d thread(s): the counts %s sum to %llu; the last info %llu nodes, the main thread's %llu\n", t,
                counts.c_str(), static_cast<unsigned long long>(r.nodes), static_cast<unsigned long long>(last.nodes),
                static_cast<unsigned long long>(last.main_nodes));
  }
  CHECK_EQ(compared, 12);
}

TEST(threads_node_cap) {
  const Watchdog dog("threads_node_cap");
  constexpr std::uint64_t kCap = 300;
  int gos = 0;
  std::uint64_t most_over = 0;
  for (const int t : {2, 4, 8}) {
    Engine e;
    setup(e, t);
    for (const char* v : {"Very Small", "Small", "Standard - Turn Zero", "Misc - Timeline Battleground"}) {
      REQUIRE(!e.set_position(position_of(v)));
      for (int k = 0; k < 5; ++k) {
        Collector c;
        REQUIRE_EQ(run_go(e, c, nodes_limit(kCap)), std::size_t{1});
        const EndRecord& r = c.ends.back();
        REQUIRE_EQ(r.kind, EndKind::Turn);
        REQUIRE_EQ(r.thread_nodes.size(), static_cast<std::size_t>(t));
        // The rule: the threads' nodes sum to at most N + t.
        CHECK(r.nodes <= kCap + static_cast<std::uint64_t>(t));
        CHECK(r.nodes > r.thread_nodes[0]);  // the helpers' nodes are in the sum
        CHECK(legal_turn(e.position().turn_start, *r.turn));
        if (r.nodes > kCap) most_over = std::max(most_over, r.nodes - kCap);
        ++gos;
      }
    }
  }
  CHECK_EQ(gos, 60);
  std::printf("  %d gos of nodes 300 with 2, 4 and 8 threads on 4 positions: the sum at most 300 + t each time, at most %llu "
              "over\n",
              gos, static_cast<unsigned long long>(most_over));
}

TEST(threads_each_thread_trims_its_pool) {
  const Watchdog dog("threads_each_thread_trims_its_pool");
  struct Seen {
    int ends = 0;
    std::size_t kept_bytes = 0;
    std::size_t waiting_bytes = 0;
    std::uint64_t served = 0;
  };
  constexpr int kThreads = 4;
  std::mutex m;
  std::vector<Seen> seen(kThreads);
  fractal::EngineSeams seams;
  seams.on_thread_end = [&m, &seen](int i) {
    const t5d::detail::pool::Stats st = t5d::detail::pool::stats();
    std::lock_guard<std::mutex> l(m);
    Seen& s = seen[static_cast<std::size_t>(i)];
    ++s.ends;
    s.kept_bytes += st.kept_bytes;
    s.waiting_bytes += st.waiting_bytes;
    s.served += st.fresh + st.reused;
  };
  Engine e(seams);
  setup(e, kThreads);
  REQUIRE(!e.set_position(position_of("Small")));
  Collector c;
  REQUIRE_EQ(run_go(e, c, depth_limit(2)), std::size_t{1});
  REQUIRE_EQ(run_go(e, c, nodes_limit(400)), std::size_t{1});
  std::lock_guard<std::mutex> l(m);
  int threads = 0;
  for (const Seen& s : seen) {
    CHECK_EQ(s.ends, 2);
    CHECK_EQ(s.kept_bytes, std::size_t{0});
    CHECK_EQ(s.waiting_bytes, std::size_t{0});
    CHECK(s.served > 0);  // the pool was used: there was something to trim
    ++threads;
  }
  CHECK_EQ(threads, kThreads);
  std::printf("  2 gos with %d threads: every thread, the %d helpers included, ended with its pool trimmed (0 bytes kept, 0 "
              "waiting), each having served %llu blocks or more\n",
              kThreads, kThreads - 1,
              static_cast<unsigned long long>(std::min_element(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) {
                                                return a.served < b.served;
                                              })->served));
}

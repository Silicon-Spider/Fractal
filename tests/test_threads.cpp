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
//  4. Many short searches in a row leak no thread and keep no pooled block; each go starts 1 to
//     4 threads (a stop at once or the cap may come before every helper is started).
//  5. A helper that throws: the main thread's answer stands, the failure is counted.
//  6. The node clock with several threads reads no clock; its soft limit is compared with the
//     sum over the threads; the end record's nodes are that sum.
//  7. The table's generation advances once a go, whatever the thread count (the engine owns it;
//     no search thread writes it), and a new game sets it back to 0.
//  8. The wall clock's hard limit, with 2 and 4 threads, stops the search at the first poll, of
//     any thread, that reads the clock past it (a fake clock).
//  9. The node clock's hard limit, with 2 and 4 threads, caps the sum over the threads where the
//     soft limit cannot end the search first.
// 10. The node counts: each thread's count in the end record, the main thread's first, summing
//     to its nodes; every helper searched; an info record's nodes the main thread's plus the
//     helpers' (equal with one thread).
// 11. The node cap N with 2, 4 and 8 threads on four positions: the threads' nodes sum to at
//     most N + t (the shared count; the header comment's rule).
// 12. Each thread, helpers included, has trimmed its handle pool when it ends (the seam
//     on_thread_end, after the trim).
// 13. The hard limit seen by a helper alone: a clock that is past the limit only on a helper's
//     thread ends the go there, the main thread's own reads all before the limit; a node backstop
//     makes a search that missed it fail a check, not the watchdog.
// 14. stop() before the helpers start (from the main thread's start seam, 8 threads): no helper
//     is started, none searches, the counts are 0 and no failure; the engine searches after.
//     A helper that finds stop() called at its own start does not search either.
// 15. Quiescence on every thread (the sixth delegate's condition 16): the options the engine builds
//     every thread's Search with have quiescence on, at the search's default; a search of depth 1
//     under them counts every node but the root as a q-node (a node of depth 0 is the q-root); and
//     gos of depth 1 with 2 and 4 threads search q-nodes, counted from the end record's per-thread
//     nodes by that identity.
// 16. A new game clears every thread's history and killers (G1c-heuristics, the engine's one edit):
//     with 2 threads and history and killers on by the engine's defaults (no seam sets a switch: the
//     heuristics piece's last commit turned every one on by default), the helper searches ALONE - a fake
//     clock holds the main thread at its first poll after the helper was started until the helper
//     has ended - so that each go's records, the helper's count among them, are a function of the
//     table, which the new game empties, and of each search's history and killers. After gos on
//     two positions, the one searched next among them, and a new game, a go gives the records a
//     new engine's first go gives.
// 17. The root's mate check (search.hpp) takes no node of a cap that threads share: with more looks
//     than the cap has nodes, the nodes still pass the cap.
// 18. The main thread alone runs it: on a mate in one the helper enters a node.
// 19. It goes on where a helper has used up the cap they share, which halts the run: the mate is found.
// 20. NM16's count of mates in one under `--jobs` (tools/bench/mates_in_one.hpp): three threads print what one prints,
//     in whatever order they finish.
//
// Cases 10 to 13 hold what a helper did, and whether a helper gets to search, or to poll, before
// the main thread ends the go is thread timing's choice (a helper that starts after the run has
// halted does not search: engine.cpp, Engine::helper). Each of them repeats its go, at most 20
// times, until the helpers took part, and then requires what it holds of them; what it holds of
// every go is checked on every try. A fault in what they guard fails all 20 tries.
//
// Every wait is bounded and every case holds a watchdog (tests/engine_helpers.hpp).

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "engine_helpers.hpp"
#include "fractal/engine.hpp"
#include "mates_in_one.hpp"
#include "own_dir.hpp"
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
        const std::uint64_t before = e.threads_started();
        REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
        // Every helper starts when nothing halts the run while they are being started (a depth
        // limit); under a cap the helpers already started may reach it first, and then no more
        // are started (engine.hpp, "The threads"): 1 to t.
        const std::uint64_t started = e.threads_started() - before;
        if (l.depth) {
          CHECK_EQ(started, static_cast<std::uint64_t>(t));
        } else {
          CHECK(started >= 1 && started <= static_cast<std::uint64_t>(t));
        }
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
    CHECK(e.threads_started() >= static_cast<std::uint64_t>(4 * t + 4));  // depth 1: t each; nodes: 1 or more
    CHECK(e.threads_started() <= static_cast<std::uint64_t>(8 * t));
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
    const std::uint64_t before = e.threads_started();
    if (run_go(e, c, nodes_limit(20), k % 3 == 0) == 1) ++ended;
    CHECK_EQ(e.live_threads(), 0);
    // A stop at once, or the cap reached by the helpers already started, ends the starting of
    // helpers (engine.hpp, "The threads"): each go starts its main thread and at most 3 helpers.
    const std::uint64_t started = e.threads_started() - before;
    CHECK(started >= 1 && started <= 4);
  }
  CHECK_EQ(ended, kRuns);
  CHECK(e.threads_started() >= static_cast<std::uint64_t>(kRuns + 1));
  CHECK(e.threads_started() <= static_cast<std::uint64_t>(4 * (kRuns + 1)));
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
    // A fake clock that stands still, then jumps a day ahead after 60 reads. Every search
    // thread's poll and go()'s caller read it.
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
    // The search stopped at the poll that read the jump: the threads' polls, the start's read
    // and the iterations' reads come to 60, so the main thread's polls are at most that.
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
    // Whether every helper searches, and polls before the main thread's last complete iteration,
    // is thread timing's choice: a helper that starts after the main thread has reached the limit
    // does not search (engine.cpp, Engine::helper), and on a busy machine one may start that late.
    // So the go is repeated, each time on a fresh engine, at most 20 times, until every helper
    // searched and the last info record holds the helpers' polls; then both are required. A fault
    // (a helper's count not reported, helpers' polls not in the info record) fails all 20 tries.
    // Everything else is checked on every go.
    int tries = 0;
    std::vector<std::uint64_t> counts;
    InfoRecord last;
    std::uint64_t nodes = 0;
    for (; tries < 20; ++tries) {
      Engine e;
      setup(e, t);
      REQUIRE(!e.set_position(position_of("Small")));
      Collector c;
      REQUIRE_EQ(run_go(e, c, nodes_limit(3000)), std::size_t{1});
      const EndRecord& r = c.ends.back();
      REQUIRE_EQ(r.kind, EndKind::Turn);
      REQUIRE_EQ(r.thread_nodes.size(), static_cast<std::size_t>(t));
      CHECK_EQ(sum_of(r.thread_nodes), r.nodes);
      REQUIRE(!c.infos.empty());
      for (const InfoRecord& i : c.infos) CHECK(i.nodes >= i.main_nodes);
      if (t == 1) CHECK_EQ(c.infos.back().nodes, c.infos.back().main_nodes);
      counts = r.thread_nodes;
      last = c.infos.back();
      nodes = r.nodes;
      bool every_helper = true;
      for (int k = 1; k < t; ++k) every_helper = every_helper && counts[static_cast<std::size_t>(k)] > 0;
      if (every_helper && (t == 1 || last.nodes > last.main_nodes)) break;
    }
    REQUIRE(tries < 20);
    for (int k = 1; k < t; ++k) CHECK(counts[static_cast<std::size_t>(k)] > 0);  // every helper searched
    if (t == 1) {
      CHECK_EQ(last.nodes, last.main_nodes);
    } else {
      CHECK(last.nodes > last.main_nodes);  // the helpers' polls are in it
    }
    compared += 4;
    std::string sum;
    for (const std::uint64_t n : counts) sum += (sum.empty() ? "" : " + ") + std::to_string(n);
    std::printf("  nodes 3000, %d thread(s), go %d of at most 20: the counts %s sum to %llu; the last info %llu nodes, the main "
                "thread's %llu\n",
                t, tries + 1, sum.c_str(), static_cast<unsigned long long>(nodes), static_cast<unsigned long long>(last.nodes),
                static_cast<unsigned long long>(last.main_nodes));
  }
  CHECK_EQ(compared, 12);
}

TEST(threads_node_cap) {
  const Watchdog dog("threads_node_cap");
  constexpr std::uint64_t kCap = 300;
  int gos = 0;
  std::uint64_t most_over = 0;
  int most_tries = 0;
  for (const int t : {2, 4, 8}) {
    Engine e;
    setup(e, t);
    for (const char* v : {"Very Small", "Small", "Standard - Turn Zero", "Misc - Timeline Battleground"}) {
      REQUIRE(!e.set_position(position_of(v)));
      for (int k = 0; k < 5; ++k) {
        // Whether a helper searches before the cap is reached is thread timing's choice (a helper
        // that starts after it does not search: engine.cpp, Engine::helper). So the go is repeated,
        // at most 20 times, until a helper's nodes are in the sum; then that is required. A fault
        // (the helpers' nodes left out of the sum) fails all 20 tries. The cap and the turn are
        // checked on every go.
        int tries = 0;
        bool summed = false;
        for (; tries < 20 && !summed; ++tries) {
          Collector c;
          REQUIRE_EQ(run_go(e, c, nodes_limit(kCap)), std::size_t{1});
          const EndRecord& r = c.ends.back();
          REQUIRE_EQ(r.kind, EndKind::Turn);
          REQUIRE_EQ(r.thread_nodes.size(), static_cast<std::size_t>(t));
          // The rule: the threads' nodes sum to at most N + t.
          CHECK(r.nodes <= kCap + static_cast<std::uint64_t>(t));
          CHECK(legal_turn(e.position().turn_start, *r.turn));
          if (r.nodes > kCap) most_over = std::max(most_over, r.nodes - kCap);
          summed = r.nodes > r.thread_nodes[0];
        }
        REQUIRE(summed);  // the helpers' nodes are in the sum
        most_tries = std::max(most_tries, tries);
        ++gos;
      }
    }
  }
  CHECK_EQ(gos, 60);
  std::printf("  %d gos of nodes 300 with 2, 4 and 8 threads on 4 positions: the sum at most 300 + t each time, at most %llu "
              "over; a helper's nodes in it within %d go(s) of at most 20\n",
              gos, static_cast<unsigned long long>(most_over), most_tries);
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
  // Whether each helper is started in both gos, and searches (uses its pool) in one of them, is
  // thread timing's choice: under the node limit a helper is not started once the cap is reached,
  // and one that starts after the main thread has ended its search does not search
  // (engine.cpp, Engine::helper). So the two gos are repeated, each time on a fresh engine, at most
  // 20 times, until every thread ended twice having served blocks; then that is required. A fault
  // (a helper that never trims, or never reaches its end seam) fails all 20 tries. On every try,
  // every thread that ended had trimmed its pool, and the main thread ended twice.
  int tries = 0;
  for (; tries < 20; ++tries) {
    {
      std::lock_guard<std::mutex> l(m);
      seen.assign(kThreads, Seen{});
    }
    Engine e(seams);
    setup(e, kThreads);
    REQUIRE(!e.set_position(position_of("Small")));
    Collector c;
    REQUIRE_EQ(run_go(e, c, depth_limit(2)), std::size_t{1});
    REQUIRE_EQ(run_go(e, c, nodes_limit(400)), std::size_t{1});
    std::lock_guard<std::mutex> l(m);
    CHECK_EQ(seen[0].ends, 2);
    bool every = true;
    for (const Seen& s : seen) {
      CHECK_EQ(s.kept_bytes, std::size_t{0});
      CHECK_EQ(s.waiting_bytes, std::size_t{0});
      every = every && s.ends == 2 && s.served > 0;
    }
    if (every) break;
  }
  REQUIRE(tries < 20);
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
  std::printf("  2 gos with %d threads (try %d of at most 20): every thread, the %d helpers included, ended with its pool trimmed "
              "(0 bytes kept, 0 waiting), each having served %llu blocks or more\n",
              kThreads, tries + 1, kThreads - 1,
              static_cast<unsigned long long>(std::min_element(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) {
                                                return a.served < b.served;
                                              })->served));
}

namespace {

// Which search thread this is (the on_thread seam's index; -1: not a search thread).
thread_local int tl_search_thread = -1;

}  // namespace

TEST(threads_the_hard_limit_seen_by_a_helper) {
  const Watchdog dog("threads_the_hard_limit_seen_by_a_helper");
  int runs = 0;
  for (const int t : {2, 4}) {
    // The clock is past the hard limit (a day on) on a helper's thread only; on the main thread
    // and go()'s caller it stands at 0, never past it. So only a helper's poll can see the limit.
    // When a helper first polls is thread timing's choice: one may start late on a busy machine,
    // or poll before the main thread reads the clock at all. So the go is repeated, each time on a
    // fresh engine, at most 20 times, until a helper read the clock while the main thread had read
    // it at least once and fewer than 5,000 times (half the bound below, so that a helper's halt
    // holds the go under it); then that go must have stopped under the bound. A fault (a helper
    // that does not poll the clock, or whose halt does not end the go) fails all 20 tries. The
    // stop, the threads joined and the turn are checked on every go.
    int tries = 0;
    int past = 0;
    int main_before = 0;
    std::uint64_t nodes = 0;
    for (; tries < 20; ++tries) {
      std::atomic<int> main_reads{0};
      std::atomic<int> helper_past{0};
      std::atomic<int> main_at_first_past{-1};  // the main thread's reads when a helper first read the clock
      fractal::EngineSeams seams;
      seams.on_thread = [](int i) { tl_search_thread = i; };
      seams.clock_us = [&]() -> std::int64_t {
        if (tl_search_thread >= 1) {
          int none = -1;
          main_at_first_past.compare_exchange_strong(none, main_reads.load());
          helper_past.fetch_add(1);
          return std::int64_t{86400} * 1000000;
        }
        if (tl_search_thread == 0) main_reads.fetch_add(1);
        return 0;
      };
      Engine e(seams);
      setup(e, t);
      REQUIRE(!e.set_option("MoveOverhead", "0"));
      REQUIRE(!e.set_position(position_of("Small")));
      Collector c;
      // movetime 100,000 ms: a hard limit, so that every poll reads the clock. `nodes 20000` is a
      // backstop: a search that misses the limit runs to it, and the bound below fails.
      GoLimits l = nodes_limit(20000);
      l.movetime = 100000;
      REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
      const EndRecord& r = c.ends.back();
      CHECK(r.stopped);
      CHECK_EQ(e.live_threads(), 0);
      if (r.turn) CHECK(legal_turn(e.position().turn_start, *r.turn));
      past = helper_past.load();
      main_before = main_at_first_past.load();
      nodes = r.nodes;
      if (past > 0 && main_before >= 1 && main_before < 5000) break;
    }
    REQUIRE(tries < 20);
    CHECK(past > 0);
    CHECK(main_before > 0);
    CHECK(nodes < 10000);
    ++runs;
    std::printf("  %d threads, the clock past the hard limit on the helpers' threads only (go %d of at most 20: %d reads there, "
                "the first after %d of the main thread's, all before it): ended at %llu nodes, under the backstop of 20,000\n",
                t, tries + 1, past, main_before, static_cast<unsigned long long>(nodes));
  }
  CHECK_EQ(runs, 2);
}

TEST(threads_stop_before_the_helpers_start) {
  const Watchdog dog("threads_stop_before_the_helpers_start");
  constexpr int kThreads = 8;
  std::atomic<Engine*> self{nullptr};
  std::atomic<bool> stop_at_start{true};
  fractal::EngineSeams seams;
  seams.on_thread = [&self, &stop_at_start](int i) {
    if (i == 0 && stop_at_start.load()) self.load()->stop();
  };
  Engine e(seams);
  self.store(&e);
  setup(e, kThreads);
  REQUIRE(!e.set_position(position_of("Very Small")));
  Collector c;
  REQUIRE_EQ(run_go(e, c, depth_limit(3)), std::size_t{1});
  const EndRecord& r = c.ends.back();
  CHECK(r.stopped);
  CHECK_EQ(r.helper_failures, 0);
  REQUIRE_EQ(r.thread_nodes.size(), static_cast<std::size_t>(kThreads));
  std::uint64_t helpers = 0;
  for (int k = 1; k < kThreads; ++k) helpers += r.thread_nodes[static_cast<std::size_t>(k)];
  CHECK_EQ(helpers, std::uint64_t{0});
  CHECK_EQ(r.nodes, r.thread_nodes[0]);
  CHECK_EQ(e.threads_started(), std::uint64_t{1});  // the main thread alone
  CHECK_EQ(e.threads_joined(), std::uint64_t{1});
  CHECK_EQ(e.live_threads(), 0);
  // The engine searches after it, every helper with it.
  stop_at_start.store(false);
  Collector again;
  REQUIRE_EQ(run_go(e, again, depth_limit(2)), std::size_t{1});
  const EndRecord& a = again.ends.back();
  REQUIRE_EQ(a.kind, EndKind::Turn);
  CHECK(legal_turn(e.position().turn_start, *a.turn));
  CHECK_EQ(e.threads_started(), static_cast<std::uint64_t>(1 + kThreads));
  CHECK_EQ(e.threads_joined(), e.threads_started());
  // A helper started that finds stop() called before its search: it does not search, its count
  // is 0, and it is not a failure (stop() from helper 1's own start seam, two threads).
  fractal::EngineSeams one;
  std::atomic<Engine*> other{nullptr};
  one.on_thread = [&other](int i) {
    if (i == 1) other.load()->stop();
  };
  Engine two(one);
  other.store(&two);
  setup(two, 2);
  REQUIRE(!two.set_position(position_of("Very Small")));
  Collector d;
  REQUIRE_EQ(run_go(two, d, infinite()), std::size_t{1});
  const EndRecord& h = d.ends.back();
  CHECK(h.stopped);
  CHECK_EQ(h.helper_failures, 0);
  REQUIRE_EQ(h.thread_nodes.size(), std::size_t{2});
  CHECK_EQ(h.thread_nodes[1], std::uint64_t{0});
  CHECK_EQ(two.threads_started(), std::uint64_t{2});
  CHECK_EQ(two.live_threads(), 0);
  std::printf("  stop() before the helpers start, %d threads: 1 thread started, the helpers' counts 0, no failure, %llu "
              "node(s) in all; then a go of %d threads to a legal turn; a helper stopped at its own start searched %llu "
              "nodes\n",
              kThreads, static_cast<unsigned long long>(r.nodes), kThreads, static_cast<unsigned long long>(h.thread_nodes[1]));
}

TEST(threads_quiescence_q_nodes_on_gos_of_two_and_four_threads) {
  const Watchdog dog("threads_quiescence_q_nodes_on_gos_of_two_and_four_threads");
  int gos = 0;
  int helpers_searched = 0;
  std::uint64_t go_q_nodes = 0;
  std::uint64_t helper_q_nodes = 0;
  int turns = 0;
  for (const int t : {2, 4}) {
    Engine e;
    setup(e, t);
    // The options every thread's Search is built with (src/engine.cpp, build()): quiescence on.
    const fractal::SearchOptions o = e.search_options();
    turns = o.quiescence_turns;
    CHECK(o.quiescence_turns > 0);
    CHECK_EQ(o.quiescence_turns, fractal::SearchOptions{}.quiescence_turns);
    for (const char* v : {"Very Small", "Small", "Standard - Turn Zero", "Misc - Timeline Battleground"}) {
      REQUIRE(!e.set_position(position_of(v)));
      // One search of depth 1 under those options, on this thread: its q-nodes are its nodes less
      // the root.
      {
        fractal::Search alone(e.net(), o);
        const fractal::SearchOutcome out = alone.run(e.position().turn_start, 1);
        CHECK(out.counters.q_nodes > 0);
        CHECK_EQ(out.counters.q_nodes + 1, out.counters.nodes);
      }
      Collector c;
      REQUIRE_EQ(run_go(e, c, depth_limit(1)), std::size_t{1});
      const EndRecord& r = c.ends.back();
      REQUIRE_EQ(r.kind, EndKind::Turn);
      REQUIRE_EQ(r.thread_nodes.size(), static_cast<std::size_t>(t));
      REQUIRE_EQ(r.thread_q_nodes.size(), static_cast<std::size_t>(t));
      CHECK_EQ(r.depth_asked, 1);
      // Each thread that searched was given depth 1 and entered the root once: the rest of its nodes
      // are q-nodes, which the end record's per-thread q-node counts hold on every thread.
      std::uint64_t q_nodes = 0;
      for (std::size_t k = 0; k < r.thread_nodes.size(); ++k) {
        if (r.thread_nodes[k] == 0) {  // a helper that did not search: the main thread had ended
          CHECK_EQ(r.thread_q_nodes[k], std::uint64_t{0});
          continue;
        }
        CHECK_EQ(r.thread_q_nodes[k] + 1, r.thread_nodes[k]);
        q_nodes += r.thread_nodes[k] - 1;
        if (k > 0) {
          helper_q_nodes += r.thread_nodes[k] - 1;
          ++helpers_searched;
        }
      }
      CHECK(q_nodes > 0);
      go_q_nodes += q_nodes;
      ++gos;
    }
  }
  CHECK_EQ(gos, 8);
  CHECK(go_q_nodes > 0);
  CHECK(helper_q_nodes > 0);  // the helpers, summed over the 8 gos, searched q-nodes
  std::printf("  %d gos of depth 1 with 2 and 4 threads on 4 positions, quiescence %d on every thread: %llu q-nodes searched, %llu of "
              "them on the %d helpers that searched\n",
              gos, turns, static_cast<unsigned long long>(go_q_nodes), static_cast<unsigned long long>(helper_q_nodes), helpers_searched);
}

TEST(threads_a_new_game_clears_every_threads_history_and_killers) {
  const Watchdog dog("threads_a_new_game_clears_every_threads_history_and_killers");
  // The gate: the main thread waits, at a clock read made after its helper was started (the
  // engine's count of threads started), until that helper's search has ended (its end seam), so
  // that the helper searches alone; every wait is bounded.
  //
  // The count the main thread reads at its start must hold the main thread itself. Engine::go
  // counts the main thread after it has started it, on the caller's thread, so the main thread
  // can reach its start seam first; the count read there would then lack it, the caller's
  // increment would look like a helper's start, and the main thread's first clock read, which
  // comes before any helper is started, would wait its whole bound for a helper that does not
  // exist yet (seen once in CI's thread-sanitiser job, run 50780641091). So the test's thread
  // notes the count before each go, and the main thread's start seam waits, bounded, until the
  // count has passed it: its own start has then been counted, and no helper is started before
  // the seam returns.
  struct Gate {
    std::mutex m;
    std::condition_variable cv;
    std::thread::id main;
    std::uint64_t before_go = 0;  // the engine's count before this go, noted by the test's thread
    std::uint64_t started_before = 0;
    bool helper_ended = false;
    bool timed_out = false;
    Engine* engine = nullptr;
  };
  const auto make = [](Gate& g) {
    fractal::EngineSeams seams;
    seams.on_thread = [&g](int index) {
      if (index != 0) return;
      std::uint64_t before = 0;
      {
        std::lock_guard<std::mutex> l(g.m);
        before = g.before_go;
      }
      // Until the go's caller has counted this thread (see the gate's comment); bounded.
      const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(120);
      bool counted = true;
      while (g.engine->threads_started() == before) {
        if (std::chrono::steady_clock::now() >= until) {
          counted = false;
          break;
        }
        std::this_thread::yield();
      }
      std::lock_guard<std::mutex> l(g.m);
      if (!counted) g.timed_out = true;
      g.main = std::this_thread::get_id();
      g.started_before = g.engine->threads_started();
      g.helper_ended = false;
    };
    // No search_options seam: every thread's Search takes the engine's defaults, history and
    // killers on among them.
    seams.on_thread_end = [&g](int index) {
      if (index == 0) return;
      {
        std::lock_guard<std::mutex> l(g.m);
        g.helper_ended = true;
      }
      g.cv.notify_all();
    };
    seams.clock_us = [&g]() -> std::int64_t {
      std::unique_lock<std::mutex> l(g.m);
      if (std::this_thread::get_id() == g.main && g.engine->threads_started() > g.started_before && !g.helper_ended) {
        if (!g.cv.wait_for(l, std::chrono::seconds(120), [&g]() { return g.helper_ended; })) g.timed_out = true;
      }
      return 0;  // the hard limit never passes
    };
    return seams;
  };
  // A go: depth 4 under a movetime the fake clock never reaches (so that the clock is read).
  GoLimits limits;
  limits.depth = 4;
  limits.movetime = 1000000;
  const auto records = [&limits](Gate& g, Engine& e, const char* variant, std::uint64_t& helper_nodes) {
    REQUIRE(!e.set_position(position_of(variant)));
    {
      // No go is running: every thread of an earlier go was counted before that go ended.
      std::lock_guard<std::mutex> l(g.m);
      g.before_go = e.threads_started();
    }
    Collector c;
    REQUIRE_EQ(run_go(e, c, limits), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.thread_nodes.size(), std::size_t{2});
    helper_nodes = r.thread_nodes[1];
    // Every count of the end record and the main thread's info records (the time is the fake
    // clock's, always 0).
    std::string text = transcript(c);
    for (const std::uint64_t n : r.thread_nodes) text += " " + std::to_string(n);
    return text;
  };
  Gate g_used;
  Engine used(make(g_used));
  g_used.engine = &used;
  setup(used, 2);
  CHECK(used.search_options().history);  // every thread's Search: history and killers on (the defaults)
  CHECK(used.search_options().killers);
  CHECK(used.search_options().branches_last_root);  // and the order's own (search.hpp, BRANCHES LAST and NEUTRAL BOARDS)
  CHECK(used.search_options().branches_last_below);
  CHECK(used.search_options().neutral_landing);
  CHECK(used.search_options().neutral_optional);
  CHECK(used.search_options().root_mate_check);  // the main thread's: the engine switches it off for the helpers
  std::uint64_t helper = 0;
  (void)records(g_used, used, "Very Small", helper);
  const std::uint64_t first_helper = helper;
  (void)records(g_used, used, "Focused - Just Pawns", helper);  // the position searched after the new game: its history tells most
  REQUIRE(!used.new_game());
  std::uint64_t after_helper = 0;
  const std::string after = records(g_used, used, "Focused - Just Pawns", after_helper);
  Gate g_fresh;
  Engine fresh(make(g_fresh));
  g_fresh.engine = &fresh;
  setup(fresh, 2);
  std::uint64_t fresh_helper = 0;
  const std::string clean = records(g_fresh, fresh, "Focused - Just Pawns", fresh_helper);
  CHECK(!g_used.timed_out);
  CHECK(!g_fresh.timed_out);
  CHECK(first_helper > 0);
  CHECK(after_helper > 0);  // the helper searched, with history on
  CHECK_EQ(after_helper, fresh_helper);
  CHECK(after == clean);
  // The helper searched alone, so its go is reproduced: the same go again on a new engine.
  Gate g_again;
  Engine again(make(g_again));
  g_again.engine = &again;
  setup(again, 2);
  std::uint64_t again_helper = 0;
  CHECK(records(g_again, again, "Focused - Just Pawns", again_helper) == clean);
  CHECK(!g_again.timed_out);
  std::printf("  2 threads, the helper searching alone at depth 4 with history and killers on (%llu, %llu and %llu helper nodes): after two gos and a new "
              "game, the records equal a new engine's\n",
              static_cast<unsigned long long>(first_helper), static_cast<unsigned long long>(after_helper),
              static_cast<unsigned long long>(fresh_helper));
}

TEST(threads_the_mate_check_takes_no_node_of_the_cap) {
  const Watchdog dog("threads_the_mate_check_takes_no_node_of_the_cap");
  // Under a cap of N nodes with more than one thread every poll of the stop predicate takes one node from the count that the
  // threads share, and N of them answer "go on": each of those is a node entered, and each thread's first root is one more.
  // The root's mate check asks whether to stop before each move it plays, twenty at the standard start, and enters no node.
  // Were it to ask through the poll, it would use up a cap of 15 by itself. So the nodes are more than the cap, every time.
  constexpr std::uint64_t kCap = 15;
  int gos = 0;
  std::uint64_t most_looks = 0;
  for (const int t : {2, 4}) {
    Engine e;
    setup(e, t);
    REQUIRE(!e.set_position(position_of("Standard - Turn Zero")));
    for (int k = 0; k < 10; ++k) {
      Collector c;
      REQUIRE_EQ(run_go(e, c, nodes_limit(kCap)), std::size_t{1});
      const EndRecord& r = c.ends.back();
      REQUIRE_EQ(r.kind, EndKind::Turn);
      CHECK(r.nodes > kCap);
      CHECK(r.nodes <= kCap + static_cast<std::uint64_t>(t));
      CHECK(r.mate_check.looks >= 1);
      most_looks = std::max(most_looks, r.mate_check.looks);
      CHECK(legal_turn(e.position().turn_start, *r.turn));
      ++gos;
    }
  }
  CHECK(most_looks > kCap);  // in some go the check looked more often than the cap has nodes
  std::printf("  %d gos of nodes 15 with 2 and 4 threads: more than 15 nodes each time, and up to %llu looks by the check\n", gos, static_cast<unsigned long long>(most_looks));
}

TEST(threads_the_mate_check_is_the_main_threads_alone) {
  const Watchdog dog("threads_the_mate_check_is_the_main_threads_alone");
  // A mate in one under two threads. The helper's search has the check off: it enters its first root, a node, before it asks
  // whether to stop. A helper that ran the check would ask that first, find the mate and enter none. So where a helper has
  // read the clock, which only its polls do, it must have a node. The main thread's check is held at its looks (its reads of
  // the clock after the one before the helper's start) until the helper has read it, or a second has passed; whether the
  // helper starts in time is thread timing's choice, so the go is repeated, at most 20 times.
  int tries = 0;
  bool seen = false;
  for (; tries < 20 && !seen; ++tries) {
    std::atomic<int> main_reads{0};
    std::atomic<int> helper_reads{0};
    fractal::EngineSeams seams;
    seams.on_thread = [](int i) { tl_search_thread = i; };
    seams.clock_us = [&]() -> std::int64_t {
      if (tl_search_thread == 1) helper_reads.fetch_add(1);
      if (tl_search_thread == 0 && main_reads.fetch_add(1) >= 1) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        while (helper_reads.load() == 0 && std::chrono::steady_clock::now() < until) std::this_thread::yield();
      }
      return 0;
    };
    Engine e(seams);
    setup(e, 2);
    REQUIRE(!e.set_position(position_of_state(mate_in_one())));
    Collector c;
    GoLimits l = nodes_limit(20000);
    l.movetime = 100000;  // a hard limit, so that every look and every poll reads the clock
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.turn_from == fractal::RootTurn::MateCheck);
    CHECK_EQ(r.helper_failures, 0);
    REQUIRE_EQ(r.thread_nodes.size(), std::size_t{2});
    CHECK_EQ(r.thread_nodes[0], std::uint64_t{0});
    if (helper_reads.load() > 0) {
      seen = true;
      CHECK(r.thread_nodes[1] >= 1);
    }
  }
  REQUIRE(seen);
  std::printf("  a mate in one with two threads (go %d of at most 20): the main thread's answer with no node of its own, while the helper searched\n", tries);
}

TEST(threads_the_mate_check_goes_on_past_a_cap_that_the_helpers_use_up) {
  const Watchdog dog("threads_the_mate_check_goes_on_past_a_cap_that_the_helpers_use_up");
  // A mate in one, two threads, and a cap of 20 nodes that they share. The main thread is held at its looks until the helper
  // has ended, which it does by using up the cap: that halts the run, and every poll then says stop. The check enters no node,
  // so it goes on to the mate all the same. (Whether the helper starts in time is thread timing's choice: at most 20 tries.)
  int tries = 0;
  bool used_up = false;
  for (; tries < 20 && !used_up; ++tries) {
    std::atomic<int> main_reads{0};
    std::atomic<bool> helper_ended{false};
    fractal::EngineSeams seams;
    seams.on_thread = [](int i) { tl_search_thread = i; };
    seams.on_thread_end = [&helper_ended](int i) {
      if (i == 1) helper_ended.store(true);
    };
    seams.clock_us = [&]() -> std::int64_t {
      if (tl_search_thread == 0 && main_reads.fetch_add(1) >= 1) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!helper_ended.load() && std::chrono::steady_clock::now() < until) std::this_thread::yield();
      }
      return 0;
    };
    Engine e(seams);
    setup(e, 2);
    REQUIRE(!e.set_position(position_of_state(mate_in_one())));
    Collector c;
    GoLimits l = nodes_limit(20);
    l.movetime = 100000;  // a hard limit, so that every look reads the clock
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.turn_from == fractal::RootTurn::MateCheck);
    REQUIRE_EQ(r.thread_nodes.size(), std::size_t{2});
    used_up = r.thread_nodes[1] > 20;
  }
  REQUIRE(used_up);
  std::printf("  the helper used up a cap of 20 nodes while the main thread was checking, and the mate was found (go %d of at most 20)\n", tries);
}

namespace {

// The text of `fractal-searchcheck --mates all` over `set` under `jobs` jobs, its lines with seconds left out; the exit status.
std::pair<int, std::string> mates_mode(const std::vector<t5d::GameState>& set, int jobs, const fractal_mates::Seams& seams = {}) {
  const fractal_test::OwnDir dir("mates_mode");
  const std::string path = (dir.path() / "text.txt").string();
  std::FILE* out = std::fopen(path.c_str(), "w");
  if (out == nullptr) throw std::runtime_error("cannot write " + path);
  const int status = fractal_mates::run_program({"--mates", "all", "--records", dir.path().string(), "--jobs", std::to_string(jobs)},
                                                [&set](const std::string&) { return set; }, out, seams);
  std::fclose(out);
  std::ifstream in(path);
  std::string text;
  for (std::string line; std::getline(in, line);) {
    const bool seconds = line.starts_with("  <50") || line.starts_with("  50-99") || line.starts_with("  100-199") || line.starts_with("  200+") || line.starts_with("search nodes:");
    if (!seconds && !line.starts_with("fractal-searchcheck --mates")) text += line + "\n";
  }
  return {status, text};
}

}  // namespace

TEST(threads_the_mates_mode_side_by_side_prints_the_same) {
  const Watchdog dog("threads_the_mates_mode_side_by_side_prints_the_same");
  // NM16's count of mates in one (tools/bench/mates_in_one.hpp, --jobs): each position's verdict depends on nothing examined
  // before it, so three threads, each with a search of its own, print what one prints, in the same order.
  std::vector<t5d::GameState> set;
  for (const char* v : {"Very Small", "Very Small - Open", "Small", "Focused - Just Kings", "Focused - Just Pawns"}) set.push_back(position_of(v).turn_start);
  set.insert(set.begin() + 2, mate_in_one());
  const auto one = mates_mode(set, 1);
  const auto three = mates_mode(set, 3);
  CHECK_EQ(one.first, 0);
  CHECK_EQ(three.first, 0);
  CHECK_EQ(three.second, one.second);
  CHECK(one.second.find("found at depth one: 1\n") != std::string::npos);
  // The same where a position begun first is finished after three others: the verdicts are taken in the positions' order.
  std::atomic<int> looked{0};
  fractal_mates::Seams late;
  late.on_outcome = [&looked](fractal::SearchOutcome&) {
    if (looked.fetch_add(1) != 0) return;
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (looked.load() < 4 && std::chrono::steady_clock::now() < until) std::this_thread::yield();
  };
  const auto disordered = mates_mode(set, 3, late);
  CHECK_EQ(disordered.first, 0);
  CHECK_EQ(disordered.second, one.second);
  // A search that throws, here at a position in the middle of a turn, is an error of the run under either: exit 2.
  set.push_back(mid_turn_of(position_of("Very Small")).state);
  CHECK_EQ(mates_mode(set, 1).first, 2);
  CHECK_EQ(mates_mode(set, 3).first, 2);
  std::printf("  six positions, one job and three: the same %zu characters; a search that throws ends either with exit 2\n", one.second.size());
}

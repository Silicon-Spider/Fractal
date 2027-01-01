// tests/test_engine.cpp - the tests of the engine object (include/fractal/engine.hpp; docs/SPEC.md
// 6, NA7; 11, NE2 and NE4) and of the memory division (G1b.md ruling 11).
//
// New code, written for Fractal from the spec's text and the session's design brief. It reads
// the copied engine through its public headers and the positions of tests/engine_helpers.hpp
// (the tiny set-ups' starts and three hand-built boards); it implements no rule, and takes no
// position or test from any other implementation or engine. Every engine here runs on one
// thread unless a case says otherwise, with Hash at its least (64 MiB) so that the table stays
// small; the engine's searches run on threads of their own, so this suite STARTS THREADS.
// Every check is made on the test's own thread, after wait() (the runner's failure counter is a
// plain int).
//
// The cases, each isolated, each printing one line of what it compared:
//  1. The options: names in any case, values refused out of range or not integers and nothing
//     changed, an unknown name refused, everything refused while a search runs.
//  2. One end record a go, in every way a go can end: depth, nodes, stop at once, stop later,
//     a mid-turn position (bounded and infinite), a mated root, a stalemated root, an EvalFile
//     that does not exist (refused at setoption, the engine still usable), and a go refused
//     while one runs (no end record for it).
//  3. The turn returned is legal (replayed and submitted), over the tiny set-ups at several
//     limits.
//  4. `nodes N` with one thread is the search's own node-limited outcome: the same turn, result,
//     depth and node count as a Search built with the engine's options and node limit N.
//  5. A proven mate ends an infinite search only at stop: the engine waits, the end record
//     comes once, after stop().
//  6. Failures: an exception on the main thread, in the info sink, in the end sink; the engine
//     is usable after each.
//  7. The engine destroyed while thinking delivers its end record once.
//  8. NE4, determinism: the same script twice under `nodes`, and under Nodestime with a clock
//     given, byte for byte, by two engines whose clock seams throw when read; a third engine
//     under Nodestime with the real clock gives the same bytes.
//  9. The wall clock: the hard limit stops a search mid-iteration, the soft limit after a
//     complete iteration, a clock of zero still returns a legal turn; a fake clock, no sleep.
// 10. A new game makes the engine a fresh one: the same records as a new engine's, and every
//     thread's evaluator cache emptied.
// 11. The memory division: its sum is at most H wherever H can hold it; the table of H = 64,
//     256 and 1024 MiB by 1, 4 and 16 threads; the cache's reserve above an entry's size; the
//     engine's table holds the entries the division gives, every thread's evaluator the cache's
//     entries, and both are rebuilt when Threads or Hash is set.
// 12. A valid EvalFile is read and searched with, and the empty value brings the bootstrap net
//     back.
// 13. What the clock costs: a read of the steady clock against a node, and the longest gap
//     between two polls of the stop predicate in a timed search (figures printed, for scale).
// 14. The end kind from an outcome (end_kind_of), on synthetic outcomes: no verdict without a
//     proof, and none from a search cut short.
// 15. The engine hands the time manager the MOVER's clock and the ACTIVE timelines: Black to
//     move with Black's clock alone, and with White's much larger; a position with an inactive
//     timeline and a delay a timeline; on the node clock, so that the bounds are counts.
// 16. A `position` and a `go` sent from another thread as soon as the end record arrives, while
//     the end sink still runs: neither is refused, 200 times, one end record a go.
// 17. Calls from inside a sink (on the search's own thread) are refused with an error text and
//     never wait for themselves; stop() and thinking() may be called there.
// 18. Failures after the search: the end record's clock read and the main thread's end seam,
//     each throwing, end the go Failed with its one end record; the engine searches again.
// 19. NoTurn: with the search-options seam giving the generator and the detector one node each,
//     a go stopped before its search ends NoTurn with the reason, at one node; the next go,
//     not stopped, finds its turn from the detector's witness.
// 20. The root's detector retries (Engine::set_root_detector_retries): refused out of range and
//     while a search runs (that search, stopped where thread timing chooses, is followed by a
//     new game, so that it leaves nothing in the table), reached by no name of set_option's;
//     with the same seam, the root answers at its c-th call by default; with c - 2 retries a go
//     nobody stops (a depth, a node limit) ends NoTurn, unproven and not stopped, its root having
//     asked c - 1 times; with c - 1 a legal turn at call c; the end record's root-detector record
//     and counters agree.
// 21. The root-detector record over gos with more than one root search, through the same seam:
//     a root that asks once (none asked again); depth 2, whose second root search replays the
//     witness and asks nothing while the nodes below it ask on their own states (the record
//     counts the root's state only, and the last root search is the one that did not ask); with
//     no hint and no table, two root searches that each ask c times (the count starts again at
//     each); note_root_search's arithmetic (two calls are asking again, one is not); the setter
//     refused from a sink.
// 22. The search's greatest depth (Search::max_depth(), kMaxPly less the quiescence turns): a go
//     whose depth is above it, kMaxPly among them, searches to it, under the default quiescence
//     and with the search-options seam setting 0 and 4 turns; the outcome is the Search's own at
//     that depth and node limit.
// 23. The depth a go searches to (go_depth, pure), at its edges: no depth asked, the protocol's
//     low end (0) and below, 1, the greatest depth less one, the greatest, one above, kMaxPly and
//     1,000, for the greatest depths of quiescence 0, 2 and 8.
// 24. The turn finder's use and the q-nodes' generator budget (Engine::set_turn_finder and
//     set_quiescence_generator_nodes): each changes its own field of search_options() and no other;
//     refused for a use there is none of, while a search runs and from a sink; reached by no name
//     of set_option's; in force at the next go, and at their defaults again the first go's record;
//     and with four threads over one table, stopped or not, a legal turn where there is one and the
//     verdict where there is none.
// 25. The root's mate check (search.hpp) as the engine runs it: a mate in one answered from it with
//     no node and one info record; the wall clock's hard limit and a stop() seen between two of its
//     moves, with a legal turn from the search all the same. (Who runs it, and the shared node cap:
//     tests/test_threads.cpp.)
//
// Every wait is bounded and every case holds a watchdog (tests/engine_helpers.hpp).

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "engine_helpers.hpp"
#include "eval_positions.hpp"
#include "fractal/engine.hpp"
#include "fractal/evaluator.hpp"
#include "fractal/net.hpp"
#include "fractal/net_file.hpp"
#include "fractal/search.hpp"
#include "fractal/timeman.hpp"
#include "fractal/tt.hpp"
#include "own_dir.hpp"
#include "t5d/movegen.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"

using namespace fractal_engine_test;

namespace {

// An engine at the least Hash, one thread.
void small(Engine& e) {
  const auto err = e.set_option("Hash", "64");
  if (err) throw std::runtime_error(*err);
}

// A clock seam that throws when read, counting the reads.
fractal::EngineSeams throwing_clock(std::atomic<int>& reads) {
  fractal::EngineSeams s;
  s.clock_us = [&reads]() -> std::int64_t {
    reads.fetch_add(1);
    throw std::runtime_error("the clock was read");
  };
  return s;
}

}  // namespace

TEST(engine_options) {
  const Watchdog dog("engine_options");
  Engine e;
  int refused = 0;
  CHECK(!e.set_option("threads", "3"));
  CHECK_EQ(e.threads(), 3);
  CHECK(!e.set_option("THREADS", "1"));
  CHECK_EQ(e.threads(), 1);
  CHECK(!e.set_option("hAsH", "128"));
  CHECK_EQ(e.hash_mib(), 128);
  CHECK(!e.set_option("moveoverhead", "0"));
  CHECK_EQ(e.move_overhead(), 0);
  CHECK(!e.set_option("NodesTime", "1000"));
  CHECK_EQ(e.nodestime(), 1000);
  // Out of range, not integers: refused, nothing changed.
  const std::pair<const char*, const char*> bad[] = {
      {"Threads", "0"},     {"Threads", "257"},      {"Threads", "two"},     {"Threads", ""},
      {"Hash", "63"},       {"Hash", "65537"},       {"Hash", "99999999999999999999"},
      {"MoveOverhead", "-1"}, {"MoveOverhead", "5001"}, {"Nodestime", "1000001"}, {"Nodestime", "1e3"},
      {"Nodestime", "-"},   {"Threads", "1 "},
  };
  for (const auto& [name, value] : bad) {
    const auto err = e.set_option(name, value);
    CHECK(err.has_value());
    if (err) ++refused;
  }
  CHECK_EQ(e.threads(), 1);
  CHECK_EQ(e.hash_mib(), 128);
  CHECK_EQ(e.move_overhead(), 0);
  CHECK_EQ(e.nodestime(), 1000);
  CHECK(e.set_option("Ponder", "true").has_value());
  ++refused;
  // Refused while a search runs.
  small(e);
  CHECK(!e.set_option("Nodestime", "0"));
  Collector c;
  REQUIRE(!e.go(infinite(), c.sink()));
  CHECK(e.set_option("Threads", "2").has_value());
  CHECK(e.set_position(position_of("Very Small")).has_value());
  CHECK(e.new_game().has_value());
  CHECK(e.prepare().has_value());
  refused += 4;
  e.stop();
  e.wait();
  CHECK_EQ(c.end_count(), std::size_t{1});
  CHECK_EQ(e.threads(), 1);
  CHECK_EQ(refused, 18);
  std::printf("  5 options set in mixed case; %d settings refused (13 values, 1 unknown name, 4 while thinking), nothing changed\n",
              refused);
}

TEST(engine_one_end_record_a_go) {
  const Watchdog dog("engine_one_end_record_a_go");
  Engine e;
  small(e);
  Collector c;
  int gos = 0;
  std::vector<std::string> kinds;
  const auto one = [&](const GoLimits& l, bool stop_now, EndKind want) {
    const std::size_t n = run_go(e, c, l, stop_now);
    CHECK_EQ(n, std::size_t{1});
    ++gos;
    std::lock_guard<std::mutex> lock(c.m);
    REQUIRE(!c.ends.empty());
    CHECK_EQ(c.ends.back().kind, want);
    kinds.push_back(fractal::end_kind_name(c.ends.back().kind));
  };
  REQUIRE(!e.set_position(position_of("Very Small")));
  one(depth_limit(2), false, EndKind::Turn);
  one(nodes_limit(200), false, EndKind::Turn);
  one(infinite(), true, EndKind::Turn);  // stop at once: the root is always entered
  // Stop later: after the first complete iteration.
  {
    const std::size_t infos = c.info_count();
    REQUIRE(!e.go(infinite(), c.sink()));
    CHECK(c.wait_infos(infos + 1));
    e.stop();
    e.wait();
    ++gos;
    CHECK_EQ(c.end_count(), std::size_t{4});
    std::lock_guard<std::mutex> lock(c.m);
    CHECK_EQ(c.ends.back().kind, EndKind::Turn);
    CHECK(c.ends.back().stopped);
    kinds.push_back("turn (stopped later)");
  }
  // A mid-turn position: bounded, it ends at once; infinite, it waits for stop.
  REQUIRE(!e.set_position(mid_turn_of(position_of("Very Small"))));
  one(depth_limit(2), false, EndKind::MidTurn);
  {
    REQUIRE(!e.go(infinite(), c.sink()));
    CHECK(reaches(e, Engine::State::WaitingForStop));
    CHECK_EQ(c.end_count(), std::size_t{5});
    e.stop();
    e.wait();
    ++gos;
    CHECK_EQ(c.end_count(), std::size_t{6});
    kinds.push_back("mid-turn (infinite)");
  }
  // A mated root and a stalemated one.
  REQUIRE(!e.set_position(position_of_state(fractal_test::hand_built_checkmate())));
  one(depth_limit(3), false, EndKind::Mated);
  REQUIRE(!e.set_position(position_of_state(fractal_test::hand_built_stalemate())));
  one(depth_limit(3), false, EndKind::Stalemated);
  {
    std::lock_guard<std::mutex> lock(c.m);
    CHECK(!c.ends.back().turn.has_value());
    CHECK_EQ(c.ends.back().result, (fractal::SearchResult{0, fractal::Bound::Exact, true}));
    CHECK(fractal::proves_loss(c.ends[c.ends.size() - 2].result));
  }
  // An EvalFile that does not exist: refused at setoption; the engine still searches.
  const auto err = e.set_option("EvalFile", "/no/such/directory/fractal-test.fnet");
  CHECK(err.has_value());
  CHECK(e.eval_file().empty());
  REQUIRE(!e.set_position(position_of("Very Small - Open")));
  one(depth_limit(1), false, EndKind::Turn);
  // A go while one runs is refused, and has no end record of its own.
  {
    REQUIRE(!e.go(infinite(), c.sink()));
    CHECK(e.go(depth_limit(1), c.sink()).has_value());
    e.stop();
    e.wait();
    ++gos;
    CHECK_EQ(c.end_count(), std::size_t{10});
    kinds.push_back("turn (a second go refused)");
  }
  CHECK_EQ(gos, 10);
  CHECK_EQ(c.end_count(), std::size_t{10});
  CHECK_EQ(e.live_threads(), 0);
  CHECK_EQ(e.threads_started(), e.threads_joined());
  std::string all;
  for (const auto& k : kinds) all += (all.empty() ? "" : ", ") + k;
  std::printf("  %d gos, one end record each: %s\n", gos, all.c_str());
}

TEST(engine_turns_are_legal) {
  const Watchdog dog("engine_turns_are_legal");
  int turns = 0;
  for (const char* v : {"Very Small", "Very Small - Open", "Small"}) {
    Engine e;
    small(e);
    REQUIRE(!e.set_position(position_of(v)));
    Collector c;
    for (const GoLimits& l : {depth_limit(1), depth_limit(2), nodes_limit(1), nodes_limit(37), nodes_limit(400)}) {
      REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
      std::lock_guard<std::mutex> lock(c.m);
      const EndRecord& r = c.ends.back();
      REQUIRE_EQ(r.kind, EndKind::Turn);
      REQUIRE(r.turn.has_value());
      CHECK(legal_turn(e.position().turn_start, *r.turn));
      ++turns;
    }
  }
  CHECK_EQ(turns, 15);
  std::printf("  %d turns from 3 set-ups at depths 1, 2 and nodes 1, 37, 400: each replayed and submitted\n", turns);
}

TEST(engine_nodes_is_the_searchs_node_limit) {
  const Watchdog dog("engine_nodes_is_the_searchs_node_limit");
  int compared = 0;
  for (const char* v : {"Very Small", "Small"}) {
    for (const std::uint64_t n : {std::uint64_t{1}, std::uint64_t{50}, std::uint64_t{333}}) {
      Engine e;
      small(e);
      const GamePosition p = position_of(v);
      REQUIRE(!e.set_position(p));
      Collector c;
      REQUIRE_EQ(run_go(e, c, nodes_limit(n)), std::size_t{1});
      fractal::Search s(e.net(), e.search_options());
      s.set_node_limit(n);
      // A go with no depth limit deepens to the search's greatest depth (engine.hpp, "The time").
      const fractal::SearchOutcome out = s.run(p.turn_start, s.max_depth());
      std::lock_guard<std::mutex> lock(c.m);
      const EndRecord& r = c.ends.back();
      CHECK(r.turn == out.turn);
      CHECK_EQ(r.result, out.result);
      CHECK_EQ(r.depth, out.depth);
      CHECK_EQ(r.nodes, out.counters.nodes);
      CHECK(r.line == out.line);
      CHECK(r.nodes <= n);
      CHECK(!r.time.has_value());  // one thread under a node limit: no clock read
      // One info record per complete iteration, its nodes the iteration's.
      std::size_t complete = 0;
      for (const auto& it : out.iterations) {
        if (it.complete) ++complete;
      }
      CHECK_EQ(c.infos.size(), complete);
      ++compared;
    }
  }
  CHECK_EQ(compared, 6);
  std::printf("  %d gos under `nodes` (1, 50, 333 on two set-ups): turn, result, depth, nodes and line the Search's own\n", compared);
}

TEST(engine_proven_mate_waits_for_stop_when_infinite) {
  const Watchdog dog("engine_proven_mate_waits_for_stop_when_infinite");
  Engine e;
  small(e);
  REQUIRE(!e.set_position(position_of_state(mate_in_one())));
  Collector c;
  REQUIRE(!e.go(infinite(), c.sink()));
  CHECK(reaches(e, Engine::State::WaitingForStop));
  CHECK(e.thinking());
  CHECK_EQ(c.end_count(), std::size_t{0});
  e.stop();
  e.wait();
  CHECK_EQ(c.end_count(), std::size_t{1});
  std::lock_guard<std::mutex> lock(c.m);
  const EndRecord& r = c.ends.back();
  CHECK_EQ(r.kind, EndKind::Turn);
  CHECK(fractal::proves_win(r.result));
  CHECK(!r.stopped);  // the search ended by itself; only the record waited
  REQUIRE(r.turn.has_value());
  CHECK(legal_turn(e.position().turn_start, *r.turn));
  // The same with depth 5: bounded, the record comes without stop.
  Collector d;
  REQUIRE_EQ(run_go(e, d, depth_limit(5)), std::size_t{1});
  CHECK(fractal::proves_win(d.ends.back().result));
  // Infinite with a depth as well: the depth bounds the search, the record still waits.
  Collector f;
  GoLimits l = depth_limit(5);
  l.infinite = true;
  REQUIRE(!e.go(l, f.sink()));
  CHECK(reaches(e, Engine::State::WaitingForStop));
  CHECK_EQ(f.end_count(), std::size_t{0});
  e.stop();
  e.wait();
  CHECK_EQ(f.end_count(), std::size_t{1});
  std::printf("  mate in one, infinite: the search proved the win (%s) and the end record waited for stop, with a depth too; "
              "with depth 5 alone it did not\n",
              text_of(r.result).c_str());
}

TEST(engine_failures_end_once) {
  const Watchdog dog("engine_failures_end_once");
  int failures = 0;
  // An exception on the main search thread.
  {
    fractal::EngineSeams s;
    s.on_thread = [](int i) {
      if (i == 0) throw std::runtime_error("planted");
    };
    Engine e(s);
    small(e);
    Collector c;
    REQUIRE_EQ(run_go(e, c, depth_limit(1)), std::size_t{1});
    CHECK_EQ(c.ends.back().kind, EndKind::Failed);
    CHECK(c.ends.back().reason.find("planted") != std::string::npos);
    ++failures;
  }
  // In the info sink, and the engine searches again after it.
  {
    Engine e;
    small(e);
    REQUIRE(!e.set_position(position_of("Very Small")));
    Collector c;
    c.throw_at_info = 1;
    REQUIRE_EQ(run_go(e, c, depth_limit(2)), std::size_t{1});
    CHECK_EQ(c.ends.back().kind, EndKind::Failed);
    CHECK(c.ends.back().reason.find("info sink") != std::string::npos);
    ++failures;
    Collector again;
    REQUIRE_EQ(run_go(e, again, depth_limit(2)), std::size_t{1});
    CHECK_EQ(again.ends.back().kind, EndKind::Turn);
  }
  // In the end sink: delivered once all the same, and the engine idle after it.
  {
    Engine e;
    small(e);
    Collector c;
    c.throw_at_end = true;
    REQUIRE_EQ(run_go(e, c, nodes_limit(10)), std::size_t{1});
    CHECK(!e.thinking());
    ++failures;
    Collector again;
    REQUIRE_EQ(run_go(e, again, nodes_limit(10)), std::size_t{1});
  }
  CHECK_EQ(failures, 3);
  std::printf("  %d failures planted (main thread, info sink, end sink): one end record each, the engine usable after\n", failures);
}

TEST(engine_destroyed_while_thinking) {
  const Watchdog dog("engine_destroyed_while_thinking");
  Collector c;
  int destroyed = 0;
  for (int k = 0; k < 3; ++k) {
    Engine e;
    small(e);
    REQUIRE(!e.go(infinite(), c.sink()));
    if (k == 1) CHECK(c.wait_infos(c.info_count() + 1));
    ++destroyed;
  }
  CHECK_EQ(c.end_count(), std::size_t{3});
  CHECK_EQ(destroyed, 3);
  std::printf("  %d engines destroyed while thinking (infinite): %zu end records\n", destroyed, c.end_count());
}

namespace {

// A script: positions and gos, as a protocol session would send them.
std::string run_script(Engine& e, bool nodestime) {
  Collector c;
  const auto go = [&](const GoLimits& l) {
    if (run_go(e, c, l) != 1) throw std::runtime_error("no end record");
  };
  e.set_position(position_of("Very Small"));
  if (nodestime) {
    GoLimits l;
    l.clocks[0].time = 400;
    l.clocks[0].increment = 10;
    l.clocks[1].time = 400;
    l.clocks[1].delay = 5;
    l.clocks[1].timeline_delay = 2;
    go(l);
    GoLimits m;
    m.movetime = 45;
    go(m);
    e.set_position(position_of("Small"));
    go(l);
    e.new_game();
    l.depth = 2;
    go(l);
  } else {
    go(nodes_limit(150));
    go(nodes_limit(151));
    e.set_position(position_of("Small"));
    go(nodes_limit(400));
    e.new_game();
    GoLimits l = nodes_limit(300);
    l.depth = 2;
    go(l);
  }
  return transcript(c);
}

}  // namespace

TEST(engine_determinism) {
  const Watchdog dog("engine_determinism");
  int scripts = 0;
  std::size_t bytes = 0;
  for (const bool nodestime : {false, true}) {
    std::atomic<int> reads_a{0};
    std::atomic<int> reads_b{0};
    Engine a(throwing_clock(reads_a));
    Engine b(throwing_clock(reads_b));
    Engine real;  // the steady clock: never read on these paths either
    for (Engine* e : {&a, &b, &real}) {
      small(*e);
      if (nodestime) REQUIRE(!e->set_option("Nodestime", "20"));
    }
    const std::string ta = run_script(a, nodestime);
    const std::string tb = run_script(b, nodestime);
    const std::string tr = run_script(real, nodestime);
    CHECK_EQ(reads_a.load(), 0);
    CHECK_EQ(reads_b.load(), 0);
    CHECK(ta == tb);
    CHECK(ta == tr);
    CHECK(ta.find("end failed") == std::string::npos);
    CHECK(ta.find("end turn") != std::string::npos);
    if (nodestime) {
      CHECK(ta.find(" time ") != std::string::npos);  // nodes / Nodestime
    } else {
      CHECK(ta.find(" time ") == std::string::npos);  // no clock, no time
    }
    bytes += ta.size();
    scripts += 3;
  }
  CHECK_EQ(scripts, 6);
  std::printf("  %d runs of two scripts (nodes; Nodestime 20 with clocks, movetime and delays): %zu bytes the same each time, "
              "the clock never read\n",
              scripts, bytes);
}

TEST(engine_wall_clock_limits) {
  const Watchdog dog("engine_wall_clock_limits");
  // A fake clock: it reads `now` (microseconds), which the info sink or the reads move.
  std::atomic<std::int64_t> now{0};
  std::atomic<int> reads{0};
  std::atomic<int> jump_after{-1};  // after this many reads the clock jumps a day ahead
  std::atomic<std::int64_t> step{0};  // microseconds each read moves the clock on
  fractal::EngineSeams seams;
  seams.clock_us = [&]() -> std::int64_t {
    const int n = reads.fetch_add(1) + 1;
    if (jump_after.load() >= 0 && n > jump_after.load()) return now.load() + std::int64_t{86400} * 1000000;
    return now.fetch_add(step.load());
  };
  Engine e(seams);
  small(e);
  REQUIRE(!e.set_option("MoveOverhead", "0"));
  REQUIRE(!e.set_position(position_of("Small")));
  int compared = 0;
  // The hard limit: wtime 40,000: soft 1,000 ms, hard 8,000 ms. The clock jumps past both after
  // 60 reads: the search stops at the poll that reads it, in the middle of an iteration.
  {
    Collector c;
    GoLimits l;
    l.clocks[0].time = 40000;
    reads = 0;
    jump_after = 60;
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    CHECK_EQ(r.kind, EndKind::Turn);
    CHECK(r.stopped);
    CHECK(r.nodes <= 62);  // the start's read, the polls, and the iterations' reads
    CHECK(legal_turn(e.position().turn_start, *r.turn));
    compared += 4;
  }
  // The soft limit: the clock stands still until the first info record, whose sink moves it
  // past the soft limit (1,000 ms) but not the hard (8,000 ms): deepening stops after that
  // complete iteration, whose turn is the answer.
  {
    Collector c;
    jump_after = -1;
    now = 0;
    EngineSink sink = c.sink();
    auto info = sink.info;
    sink.info = [&now, &step, info](const InfoRecord& r) {
      info(r);
      // Past the soft limit; from here each read moves the clock 1 ms on, so that a search the
      // soft limit failed to stop meets the hard limit (8,000 ms) and the test fails, not hangs.
      now.store(std::int64_t{1500} * 1000);
      step.store(1000);
    };
    GoLimits l;
    l.clocks[0].time = 40000;
    REQUIRE(!e.go(l, sink));
    e.wait();
    REQUIRE_EQ(c.end_count(), std::size_t{1});
    REQUIRE_EQ(c.infos.size(), std::size_t{1});
    const EndRecord& r = c.ends.back();
    CHECK_EQ(r.depth, 1);
    CHECK_EQ(r.depth, c.infos.front().depth);
    CHECK(r.turn.has_value() && !c.infos.front().line.empty() && *r.turn == c.infos.front().line.front());
    CHECK(r.time.has_value() && *r.time >= 1500 && *r.time < 1510);
    step.store(0);
    compared += 4;
  }
  // A clock of zero: hard 0, every poll refuses; the first root is still entered and its turn
  // is legal.
  {
    Collector c;
    now = 0;
    GoLimits l;
    l.clocks[0].time = 0;
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(legal_turn(e.position().turn_start, *r.turn));
    CHECK_EQ(r.nodes, std::uint64_t{1});
    compared += 3;
  }
  CHECK_EQ(compared, 11);
  std::printf("  %d comparisons on a fake clock: the hard limit stops mid-iteration, the soft after a complete one, "
              "a clock of zero still answers\n",
              compared);
}

TEST(engine_node_clock_limits) {
  const Watchdog dog("engine_node_clock_limits");
  // Nodestime 20, MoveOverhead 30. wtime 400: main 370, soft 370 / 40 = 9 ms (180 nodes), hard
  // 370 / 5 = 74 ms (1,480 nodes). movetime 45: soft = hard = 15 ms (300 nodes).
  std::atomic<int> reads{0};
  Engine e(throwing_clock(reads));
  small(e);
  REQUIRE(!e.set_option("Nodestime", "20"));
  REQUIRE(!e.set_position(position_of("Small")));
  int compared = 0;
  {
    Collector c;
    GoLimits l;
    l.clocks[0].time = 400;
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    REQUIRE(!c.infos.empty());
    const EndRecord& r = c.ends.back();
    CHECK(r.nodes <= 1480);
    // Deepening stopped after the first complete iteration whose count reached the soft limit,
    // unless the hard limit cut the next one short first.
    for (std::size_t k = 0; k + 1 < c.infos.size(); ++k) CHECK(c.infos[k].nodes < 180);
    // One thread: the deepening ended after the first complete iteration that reached the soft
    // limit, well before the hard one, so the end is that iteration's, node for node.
    CHECK(c.infos.back().nodes >= 180);
    CHECK(c.infos.back().nodes < 1480);
    CHECK(!r.interrupted);
    CHECK_EQ(r.nodes, c.infos.back().nodes);
    CHECK_EQ(r.depth, c.infos.back().depth);
    CHECK_EQ(*r.time, static_cast<std::int64_t>(r.nodes / 20));
    CHECK(r.stopped);
    compared += 7;
  }
  {
    Collector c;
    GoLimits l;
    l.movetime = 45;
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    CHECK(r.nodes <= 300);
    CHECK(r.stopped);
    compared += 2;
  }
  CHECK_EQ(reads.load(), 0);
  CHECK_EQ(compared, 9);
  std::printf("  %d comparisons under Nodestime 20: the soft limit of 180 nodes ends the deepening after an iteration, the hard "
              "limits of 1,480 and 300 nodes bound the search, no clock read\n",
              compared);
}

TEST(engine_new_game_is_a_fresh_engine) {
  const Watchdog dog("engine_new_game_is_a_fresh_engine");
  const GamePosition p = position_of("Small");
  Engine used;
  small(used);
  Collector first;
  REQUIRE(!used.set_position(position_of("Very Small")));
  REQUIRE_EQ(run_go(used, first, nodes_limit(300)), std::size_t{1});
  REQUIRE(!used.set_position(p));
  REQUIRE_EQ(run_go(used, first, nodes_limit(300)), std::size_t{1});
  REQUIRE(!used.new_game());
  Collector after;
  REQUIRE_EQ(run_go(used, after, nodes_limit(300)), std::size_t{1});
  Engine fresh;
  small(fresh);
  REQUIRE(!fresh.set_position(p));
  Collector clean;
  REQUIRE_EQ(run_go(fresh, clean, nodes_limit(300)), std::size_t{1});
  CHECK(transcript(after) == transcript(clean));
  // Without the new game, the table kept from the first searches changes the search (else the
  // comparison above would show nothing).
  Collector kept;
  REQUIRE_EQ(run_go(used, kept, nodes_limit(300)), std::size_t{1});
  CHECK(transcript(kept) != transcript(clean));
  // Every thread's evaluator cache is emptied too (two threads: each searched, each filled).
  // Whether the helper searched is thread timing's choice: one that starts after the main thread
  // has reached the node limit does not search (engine.cpp, Engine::helper), and its cache stays
  // empty. So the go is repeated, at most 20 times, until the helper's cache holds entries.
  Engine two;
  small(two);
  REQUIRE(!two.set_option("Threads", "2"));
  REQUIRE(!two.set_position(p));
  Collector both;
  int tries = 0;
  for (; tries < 20; ++tries) {
    REQUIRE_EQ(run_go(two, both, nodes_limit(600)), std::size_t{1});
    if (two.eval_cache_occupied(1) > 0) break;
  }
  REQUIRE(tries < 20);
  const std::size_t filled0 = two.eval_cache_occupied(0);
  const std::size_t filled1 = two.eval_cache_occupied(1);
  CHECK(filled0 > 0);
  CHECK(filled1 > 0);
  CHECK(used.eval_cache_occupied(0) > 0);
  REQUIRE(!two.new_game());
  REQUIRE(!used.new_game());
  CHECK_EQ(two.eval_cache_occupied(0), std::size_t{0});
  CHECK_EQ(two.eval_cache_occupied(1), std::size_t{0});
  CHECK_EQ(used.eval_cache_occupied(0), std::size_t{0});
  CHECK_EQ(two.table_generation(), 0);
  std::printf("  after a new game the engine's records equal a new engine's (%zu bytes); without it they differ; the "
              "evaluator caches emptied (%zu and %zu entries to 0)\n",
              transcript(clean).size(), filled0, filled1);
}

TEST(engine_memory_division) {
  const Watchdog dog("engine_memory_division");
  int checked = 0;
  // The sum at most H wherever H can hold it, over every H in a sweep and every thread count.
  for (std::int64_t h = 1; h <= fractal::kHashMaxMiB; h = h < 128 ? h + 1 : h * 2) {
    for (int t = 1; t <= fractal::kThreadsMax; t = t < 16 ? t + 1 : t * 2) {
      const fractal::MemoryDivision d = fractal::divide_memory(h, t);
      CHECK_EQ(d.hash_bytes, static_cast<std::uint64_t>(h) * fractal::kMiB);
      CHECK(d.cache_entries >= fractal::kCacheEntriesMin && d.cache_entries <= fractal::kCacheEntriesMax);
      CHECK(d.table_bytes >= fractal::kLeastTableBytes);
      CHECK_EQ(d.table_bytes, d.table_entries * fractal::TranspositionTable::entry_bytes());
      CHECK_EQ(d.fits, d.total() <= d.hash_bytes);
      if (d.reserved() + fractal::kLeastTableBytes + fractal::TranspositionTable::entry_bytes() <= d.hash_bytes) {
        CHECK(d.fits);
        // The table takes the rest, in whole entries: less than one entry is left over.
        CHECK(d.hash_bytes - d.total() < fractal::TranspositionTable::entry_bytes());
      }
      ++checked;
    }
  }
  // The cache's reserve is above an entry: its record and the entry's own 83 bytes (key, use
  // mark, 64 codes, three bytes), with room to spare.
  CHECK(sizeof(fractal::PerBoardRecord) + 128 <= fractal::kEvalEntryReserve);
  // The table of the report.
  std::printf("  H MiB  threads  cache/thread  cache MiB  pools MiB  spare MiB  table entries  table MiB  fits\n");
  for (const std::int64_t h : {64, 256, 1024}) {
    for (const int t : {1, 4, 16}) {
      const fractal::MemoryDivision d = fractal::divide_memory(h, t);
      std::printf("  %5lld  %7d  %12llu  %9.1f  %9.1f  %9.1f  %13llu  %9.1f  %s\n", static_cast<long long>(h), t,
                  static_cast<unsigned long long>(d.cache_entries), static_cast<double>(d.cache_bytes) / 1048576.0,
                  static_cast<double>(d.pool_bytes) / 1048576.0, static_cast<double>(d.spare_bytes) / 1048576.0,
                  static_cast<unsigned long long>(d.table_entries), static_cast<double>(d.table_bytes) / 1048576.0,
                  d.fits ? "yes" : "no");
    }
  }
  // Three divisions by hand. 64 MiB, one thread: the cache 64 MiB / 8 / 2,048 = 4,096 entries,
  // 8 MiB; the reserves 8,388,608 + 2,097,152 + 14,628,928 = 25,114,688; the table the rest,
  // (67,108,864 - 25,114,688) / 40 = 1,049,854 entries. 256 MiB, four threads: 4,096 entries a
  // thread, the reserves 4 x 25,114,688 = 100,458,752, the table (268,435,456 - 100,458,752) /
  // 40 = 4,199,417. 64 MiB, four threads: 64 MiB / 8 / 4 / 2,048 = 1,024 entries a thread; the
  // reserves 4 x (2,097,152 + 2,097,152 + 14,628,928) = 75,292,928 > 64 MiB, so the table takes
  // its least, 1 MiB / 40 rounded up = 26,215 entries, and it does not fit.
  {
    const fractal::MemoryDivision a = fractal::divide_memory(64, 1);
    CHECK_EQ(a.cache_entries, std::uint64_t{4096});
    CHECK_EQ(a.reserved(), std::uint64_t{25114688});
    CHECK_EQ(a.table_entries, std::uint64_t{1049854});
    CHECK(a.fits);
    const fractal::MemoryDivision b = fractal::divide_memory(256, 4);
    CHECK_EQ(b.cache_entries, std::uint64_t{4096});
    CHECK_EQ(b.reserved(), std::uint64_t{100458752});
    CHECK_EQ(b.table_entries, std::uint64_t{4199417});
    CHECK(b.fits);
    const fractal::MemoryDivision c = fractal::divide_memory(64, 4);
    CHECK_EQ(c.cache_entries, std::uint64_t{1024});
    CHECK_EQ(c.reserved(), std::uint64_t{75292928});
    CHECK_EQ(c.table_entries, std::uint64_t{26215});
    CHECK(!c.fits);
  }
  // The engine builds what the division gives, and builds again when Threads or Hash is set.
  Engine e;
  small(e);
  CHECK_EQ(e.table_entries(), std::size_t{0});
  // Every thread's evaluator was built with the division's cache: its capacity, thread by thread.
  int caches = 0;
  const auto caches_are = [&](std::int64_t h, int t) {
    const auto want = static_cast<std::size_t>(fractal::divide_memory(h, t).cache_entries);
    for (int i = 0; i < t; ++i) {
      CHECK_EQ(e.eval_cache_capacity(i), want);
      ++caches;
    }
    CHECK_EQ(e.eval_cache_capacity(t), std::size_t{0});  // no thread past the last
  };
  REQUIRE(!e.prepare());
  CHECK_EQ(e.table_entries(), static_cast<std::size_t>(fractal::divide_memory(64, 1).table_entries));
  CHECK(!e.memory_note().has_value());
  caches_are(64, 1);
  REQUIRE(!e.set_option("Threads", "4"));
  REQUIRE(!e.prepare());
  CHECK_EQ(e.table_entries(), static_cast<std::size_t>(fractal::divide_memory(64, 4).table_entries));
  CHECK(e.memory_note().has_value());  // 64 MiB cannot hold four threads' reserves
  caches_are(64, 4);
  REQUIRE(!e.set_option("Hash", "128"));
  REQUIRE(!e.prepare());
  caches_are(128, 4);
  REQUIRE(!e.set_option("Hash", "256"));
  REQUIRE(!e.prepare());
  CHECK_EQ(e.table_entries(), static_cast<std::size_t>(fractal::divide_memory(256, 4).table_entries));
  CHECK(!e.memory_note().has_value());
  CHECK_EQ(e.search_options().eval_cache, static_cast<std::size_t>(fractal::divide_memory(256, 4).cache_entries));
  caches_are(256, 4);
  CHECK_EQ(caches, 13);
  CHECK(checked > 1000);
  std::printf("  %d divisions checked; the engine's table followed Threads and Hash (64/1, 64/4 with its note, 256/4), and %d "
              "evaluators' caches the division's entries (1,024, 2,048 and 4,096)\n",
              checked, caches);
}

TEST(engine_eval_file) {
  const Watchdog dog("engine_eval_file");
  // Its files in a directory of its own (tests/own_dir.hpp): no other test program running at the
  // same time writes or removes them.
  const fractal_test::OwnDir own("fractal-test-engine-eval-file");
  const std::filesystem::path dir = own.path();
  const std::filesystem::path file = dir / "fractal-test-engine-net-1.fnet";
  fractal::save_net_file(file, fractal::test_net(1), fractal::kAllKindsMask, fractal::test_net_provenance(1));
  Engine e;
  small(e);
  const std::uint64_t boot = fractal::net_identity(e.net());
  CHECK(!e.set_option("evalfile", file.string()));
  CHECK_EQ(e.eval_file(), file.string());
  const std::uint64_t loaded = fractal::net_identity(e.net());
  CHECK(loaded != boot);
  CHECK_EQ(loaded, fractal::net_identity(fractal::test_net(1)));
  REQUIRE(!e.set_position(position_of("Very Small")));
  Collector c;
  REQUIRE_EQ(run_go(e, c, depth_limit(2)), std::size_t{1});
  CHECK_EQ(c.ends.back().kind, EndKind::Turn);
  // A file that is not a net: refused, the net in use kept.
  const std::filesystem::path junk = dir / "fractal-test-engine-junk.fnet";
  {
    std::FILE* f = std::fopen(junk.string().c_str(), "wb");
    REQUIRE(f != nullptr);
    std::fputs("not a net", f);
    std::fclose(f);
  }
  CHECK(e.set_option("EvalFile", junk.string()).has_value());
  CHECK_EQ(fractal::net_identity(e.net()), loaded);
  CHECK(!e.set_option("EvalFile", ""));
  CHECK_EQ(fractal::net_identity(e.net()), boot);
  REQUIRE_EQ(run_go(e, c, depth_limit(2)), std::size_t{1});
  CHECK_EQ(c.ends.back().kind, EndKind::Turn);
  std::printf("  test net 1 read from a file and searched with; a file that is no net refused; the empty value brings back the bootstrap net\n");
}

TEST(engine_what_the_clock_costs) {
  const Watchdog dog("engine_what_the_clock_costs");
  // Figures for scale only (this machine), never compared: a read of the steady clock, and the
  // longest stretch between two polls in a timed search.
  constexpr int kReads = 200000;
  const auto t0 = std::chrono::steady_clock::now();
  std::int64_t sink = 0;
  for (int i = 0; i < kReads; ++i) sink += std::chrono::steady_clock::now().time_since_epoch().count() & 1;
  const auto t1 = std::chrono::steady_clock::now();
  const auto per_read = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count() / kReads;
  std::atomic<std::int64_t> last{0};
  std::atomic<std::int64_t> longest{0};
  std::atomic<int> reads{0};
  fractal::EngineSeams seams;
  seams.clock_us = [&]() -> std::int64_t {
    const std::int64_t now =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const std::int64_t before = last.exchange(now);
    if (before != 0 && now - before > longest.load()) longest.store(now - before);
    reads.fetch_add(1);
    return now;
  };
  Engine e(seams);
  small(e);
  REQUIRE(!e.set_position(position_of("Small")));
  Collector c;
  GoLimits l;
  l.movetime = 100000;  // a hard limit, so that every poll reads the clock
  l.nodes = 2000;
  REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
  const std::uint64_t nodes = c.ends.back().nodes;
  CHECK(nodes > 0);
  CHECK(reads.load() >= static_cast<int>(nodes) - 1);  // a read at every poll, and more
  const std::int64_t span_us = c.ends.back().time.value_or(0) * 1000;
  std::printf("  a steady-clock read %lld ns; a timed search of %llu nodes made %d reads in about %lld ms; the longest gap "
              "between two reads %lld us (sink %lld)\n",
              static_cast<long long>(per_read), static_cast<unsigned long long>(nodes), reads.load(),
              static_cast<long long>(span_us / 1000), static_cast<long long>(longest.load()), static_cast<long long>(sink & 0));
}

TEST(engine_end_kind_of_an_outcome) {
  const Watchdog dog("engine_end_kind_of_an_outcome");
  using fractal::Bound;
  using fractal::SearchResult;
  // A turn to stand in an outcome: the first move the generator gives at Very Small's start.
  const GamePosition p = position_of("Very Small");
  t5d::MoveList moves;
  t5d::generate_moves(p.turn_start, moves);
  REQUIRE(!moves.empty());
  const std::vector<t5d::Move> turn{moves.front()};
  const auto kind = [](std::optional<std::vector<t5d::Move>> t, SearchResult r, bool stopped) {
    fractal::SearchOutcome o;
    o.turn = std::move(t);
    o.result = r;
    o.stopped = stopped;
    return fractal::end_kind_of(o);
  };
  const SearchResult loss{fractal::mated_at(0), Bound::Exact, true};
  const SearchResult loss_upper{fractal::mated_at(0), Bound::Upper, true};
  const SearchResult stalemate{0, Bound::Exact, true};
  int compared = 0;
  const auto check = [&](EndKind got, EndKind want) {
    CHECK_EQ(got, want);
    ++compared;
  };
  // No turn, the search not cut short.
  check(kind(std::nullopt, SearchResult{0, Bound::Exact, false}, false), EndKind::NoTurn);   // 0, not proven
  check(kind(std::nullopt, SearchResult{0, Bound::Lower, true}, false), EndKind::NoTurn);    // 0, proven, not EXACT
  check(kind(std::nullopt, SearchResult{0, Bound::Upper, true}, false), EndKind::NoTurn);
  check(kind(std::nullopt, SearchResult{-500, Bound::Exact, false}, false), EndKind::NoTurn);  // unproven negative
  check(kind(std::nullopt, SearchResult{fractal::mated_at(0), Bound::Exact, false}, false), EndKind::NoTurn);  // a mated score, unproven
  check(kind(std::nullopt, SearchResult{fractal::mated_at(0), Bound::Lower, true}, false), EndKind::NoTurn);  // LOWER proves no loss
  check(kind(std::nullopt, loss, false), EndKind::Mated);
  check(kind(std::nullopt, loss_upper, false), EndKind::Mated);
  check(kind(std::nullopt, stalemate, false), EndKind::Stalemated);
  // No turn, the search cut short: never a verdict.
  check(kind(std::nullopt, SearchResult{0, Bound::Exact, false}, true), EndKind::NoTurn);
  check(kind(std::nullopt, loss, true), EndKind::NoTurn);
  check(kind(std::nullopt, stalemate, true), EndKind::NoTurn);
  // A turn: Turn, whatever the result and the stop.
  check(kind(turn, SearchResult{0, Bound::Exact, false}, false), EndKind::Turn);
  check(kind(turn, stalemate, false), EndKind::Turn);
  check(kind(turn, SearchResult{fractal::mating_at(1), Bound::Exact, true}, false), EndKind::Turn);
  check(kind(turn, SearchResult{-30, Bound::Lower, false}, true), EndKind::Turn);
  CHECK_EQ(compared, 16);
  std::printf("  %d synthetic outcomes classified: Mated and Stalemated only from a proof of a search not cut short, Turn "
              "whenever a turn is held, NoTurn otherwise\n",
              compared);
}

TEST(engine_mover_clock_and_active_timelines) {
  const Watchdog dog("engine_mover_clock_and_active_timelines");
  // The node clock (Nodestime 20, MoveOverhead 30): the limits are counts, no clock is read.
  // `nodes 20000` is only a backstop, so that a go given no time limit ends and fails rather
  // than waits for stop.
  std::atomic<int> reads{0};
  Engine e(throwing_clock(reads));
  small(e);
  REQUIRE(!e.set_option("Nodestime", "20"));
  int compared = 0;
  // Black to move, three active timelines. btime 400: main 370, soft 9 ms (180 nodes), hard
  // 74 ms (1,480 nodes).
  const t5d::GameState black = fractal_test::three_timelines(t5d::Colour::Black);
  REQUIRE(black.to_move() == t5d::Colour::Black);
  REQUIRE(!e.set_position(position_of_state(black)));
  std::uint64_t black_nodes[2] = {0, 0};
  for (int k = 0; k < 2; ++k) {
    Collector c;
    GoLimits l = nodes_limit(20000);
    l.clocks[1].time = 400;
    if (k == 1) l.clocks[0].time = 1000000;  // White's clock, far larger, is not the mover's
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.nodes <= fractal::ms_to_nodes(74, 20));
    CHECK(legal_turn(e.position().turn_start, *r.turn));
    black_nodes[k] = r.nodes;
    compared += 2;
  }
  CHECK_EQ(black_nodes[0], black_nodes[1]);  // the same limits, so the same search
  ++compared;
  // White to move with timelines 0, +1 and +2, +2 inactive: two active. T = 0, D = 0, L = 50:
  // soft = hard = 2 x 50 - 30 = 70 ms, 1,400 nodes (three timelines would give 120 ms and 2,400
  // nodes, one 20 ms and 400).
  const t5d::GameState inactive = fractal_test::with_inactive();
  REQUIRE(inactive.inactive_timelines().size() == 1);
  REQUIRE(inactive.multiverse().timeline_count() == 3);
  REQUIRE(!e.set_position(position_of_state(inactive)));
  std::uint64_t inactive_nodes = 0;
  {
    Collector c;
    GoLimits l = nodes_limit(20000);
    l.clocks[0].time = 0;
    l.clocks[0].timeline_delay = 50;
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.nodes <= fractal::ms_to_nodes(2 * 50 - 30, 20));
    CHECK(r.nodes > fractal::ms_to_nodes(1 * 50 - 30, 20));
    CHECK(r.stopped);
    CHECK(legal_turn(e.position().turn_start, *r.turn));
    inactive_nodes = r.nodes;
    compared += 4;
  }
  CHECK_EQ(reads.load(), 0);
  CHECK_EQ(compared, 9);
  std::printf("  %d comparisons: Black's clock read for Black (%llu nodes, at most 1,480, with White's clock or without); "
              "two of three timelines active, the delay giving %llu nodes (at most 1,400, above 400)\n",
              compared, static_cast<unsigned long long>(black_nodes[0]), static_cast<unsigned long long>(inactive_nodes));
}

TEST(engine_position_and_go_right_after_the_end_record) {
  const Watchdog dog("engine_position_and_go_right_after_the_end_record");
  Engine e;
  small(e);
  const GamePosition p = position_of("Very Small");
  REQUIRE(!e.set_position(p));
  constexpr int kReps = 200;
  int gos = 0;
  int refused = 0;
  int waited = 0;
  int answered_in_time = 0;
  Collector first;   // the gos whose end sink lingers
  Collector second;  // the gos the reader sends at once
  std::string first_refusal;
  for (int k = 0; k < kReps; ++k) {
    Latch delivered;                    // the end sink holds the record: the reader may answer
    std::atomic<bool> answered{false};  // the reader's calls have returned
    std::atomic<bool> saw_waiter{false};
    EngineSink sink = first.sink();
    auto end = sink.end;
    sink.end = [&e, &delivered, &answered, &saw_waiter, end](const EndRecord& r) {
      end(r);
      delivered.open();
      // Linger, as a sink that prints and flushes would, until the reader's call is waiting for
      // this thread to end, or has returned (refused: the fault this case guards against).
      const auto until = std::chrono::steady_clock::now() + kBound;
      while (!answered.load() && std::chrono::steady_clock::now() < until) {
        if (e.callers_waiting() > 0) {
          saw_waiter.store(true);
          break;
        }
        std::this_thread::yield();
      }
    };
    REQUIRE(!e.go(nodes_limit(20), sink));
    ++gos;
    std::optional<std::string> position_error;
    std::optional<std::string> go_error;
    bool in_time = false;
    // The reader: `position` and `go` on even trials, `go` alone on odd ones, sent the moment
    // the end record is in the sink's hands.
    std::thread reader([&]() {
      in_time = delivered.wait();
      if (k % 2 == 0) position_error = e.set_position(p);
      go_error = e.go(nodes_limit(20), second.sink());
      answered.store(true);
    });
    reader.join();
    if (in_time) ++answered_in_time;
    if (saw_waiter.load()) ++waited;
    for (const auto* err : {&position_error, &go_error}) {
      if (err->has_value()) {
        ++refused;
        if (first_refusal.empty()) first_refusal = **err;
      }
    }
    if (!go_error) ++gos;
    e.wait();
  }
  CHECK_EQ(refused, 0);
  CHECK_EQ(answered_in_time, kReps);
  CHECK_EQ(waited, kReps);  // every reader's call met the end sink still running, and waited
  CHECK_EQ(gos, 2 * kReps);
  CHECK_EQ(first.end_count(), static_cast<std::size_t>(kReps));
  CHECK_EQ(second.end_count(), static_cast<std::size_t>(kReps));
  CHECK_EQ(e.live_threads(), 0);
  CHECK_EQ(e.threads_started(), e.threads_joined());
  if (!first_refusal.empty()) std::printf("  first refusal: %s\n", first_refusal.c_str());
  std::printf("  %d trials, an end sink lingering until the reader's call waited for it: %d calls refused, %d gos, %zu end "
              "records\n",
              kReps, refused, gos, first.end_count() + second.end_count());
}

TEST(engine_calls_from_inside_a_sink) {
  const Watchdog dog("engine_calls_from_inside_a_sink");
  Engine e;
  small(e);
  const GamePosition p = position_of("Very Small");
  REQUIRE(!e.set_position(p));
  // Written on the search's thread, read on this one after wait().
  std::vector<std::optional<std::string>> from_info;
  std::vector<std::optional<std::string>> from_end;
  bool thinking_in_end = true;
  Engine::State state_in_end = Engine::State::Searching;
  const auto every_call = [&e, &p](std::vector<std::optional<std::string>>& out) {
    out.push_back(e.go(depth_limit(1), EngineSink{}));
    out.push_back(e.set_position(p));
    out.push_back(e.set_option("Hash", "64"));
    out.push_back(e.new_game());
    out.push_back(e.prepare());
    out.push_back(e.wait());
  };
  Collector c;
  EngineSink sink = c.sink();
  auto info = sink.info;
  auto end = sink.end;
  sink.info = [&, info](const InfoRecord& r) {
    info(r);
    if (from_info.empty()) every_call(from_info);
  };
  sink.end = [&, end](const EndRecord& r) {
    end(r);
    thinking_in_end = e.thinking();
    state_in_end = e.state();
    every_call(from_end);
    e.stop();  // allowed anywhere; ignored now
  };
  REQUIRE(!e.go(depth_limit(2), sink));
  REQUIRE(c.wait_ends(1));
  CHECK(!e.wait());
  CHECK_EQ(c.end_count(), std::size_t{1});
  CHECK_EQ(c.ends.back().kind, EndKind::Turn);
  REQUIRE_EQ(from_info.size(), std::size_t{6});
  REQUIRE_EQ(from_end.size(), std::size_t{6});
  int refused = 0;
  for (const auto* calls : {&from_info, &from_end}) {
    for (const auto& r : *calls) {
      CHECK(r.has_value());
      if (r && r->find("own search thread") != std::string::npos) ++refused;
    }
  }
  CHECK_EQ(refused, 12);
  CHECK(!thinking_in_end);
  CHECK_EQ(state_in_end, Engine::State::Idle);
  // The engine is whole after it: the same position, a go, one end record.
  Collector again;
  REQUIRE_EQ(run_go(e, again, depth_limit(1)), std::size_t{1});
  CHECK_EQ(again.ends.back().kind, EndKind::Turn);
  CHECK_EQ(e.live_threads(), 0);
  std::printf("  6 calls from the info sink and 6 from the end sink: %d refused as on the search's own thread (\"%s\"); not "
              "thinking in the end sink; the engine searched again after\n",
              refused, from_end.front() ? from_end.front()->c_str() : "");
}

TEST(engine_failures_at_the_end_of_a_go) {
  const Watchdog dog("engine_failures_at_the_end_of_a_go");
  int failures = 0;
  // The end record's time: one thread under `depth 1` reads the clock when the go starts, for
  // its one iteration's record and for the end record. The clock throws once the iteration's
  // record has been delivered, so the read that throws is the end record's.
  {
    std::atomic<bool> armed{false};
    fractal::EngineSeams s;
    s.clock_us = [&armed]() -> std::int64_t {
      if (armed.load()) throw std::runtime_error("the end record's clock read threw");
      return 0;
    };
    Engine e(s);
    small(e);
    REQUIRE(!e.set_position(position_of("Very Small")));
    Collector c;
    EngineSink sink = c.sink();
    auto info = sink.info;
    sink.info = [info, &armed](const InfoRecord& r) {
      info(r);
      armed.store(true);
    };
    REQUIRE(!e.go(depth_limit(1), sink));
    REQUIRE(c.wait_ends(1));
    CHECK(!e.wait());
    CHECK_EQ(c.end_count(), std::size_t{1});
    CHECK_EQ(c.info_count(), std::size_t{1});
    CHECK_EQ(c.ends.back().kind, EndKind::Failed);
    CHECK(c.ends.back().reason.find("the end record's clock read threw") != std::string::npos);
    CHECK(!e.thinking());
    CHECK_EQ(e.live_threads(), 0);
    ++failures;
    armed.store(false);
    Collector again;
    REQUIRE_EQ(run_go(e, again, depth_limit(1)), std::size_t{1});
    CHECK_EQ(again.ends.back().kind, EndKind::Turn);
  }
  // The seam at the main thread's end throws: the go ends Failed, once.
  {
    std::atomic<bool> armed{true};
    fractal::EngineSeams s;
    s.on_thread_end = [&armed](int i) {
      if (i == 0 && armed.exchange(false)) throw std::runtime_error("planted at the main thread's end");
    };
    Engine e(s);
    small(e);
    REQUIRE(!e.set_position(position_of("Very Small")));
    Collector c;
    REQUIRE_EQ(run_go(e, c, depth_limit(1)), std::size_t{1});
    CHECK_EQ(c.ends.back().kind, EndKind::Failed);
    CHECK(c.ends.back().reason.find("planted at the main thread's end") != std::string::npos);
    CHECK_EQ(e.live_threads(), 0);
    ++failures;
    Collector again;
    REQUIRE_EQ(run_go(e, again, depth_limit(1)), std::size_t{1});
    CHECK_EQ(again.ends.back().kind, EndKind::Turn);
  }
  CHECK_EQ(failures, 2);
  std::printf("  %d failures planted after the search (the end record's clock read, the main thread's end seam): one end "
              "record each, Failed with the reason; the engine searched again after each\n",
              failures);
}

TEST(engine_no_turn_when_stopped_in_the_roots_retries) {
  const Watchdog dog("engine_no_turn_when_stopped_in_the_roots_retries");
  // The search-options seam gives the generator and the detector one node each, so that the
  // root's generator yields no turn and the root asks its detector again and again (search.hpp,
  // "The stop predicate"). stop() is called from the main thread's start seam, before its search:
  // the first root is entered all the same, and the predicate polled before the first retry ends
  // it with no turn found. The end record is NoTurn, with its reason, and nothing is proven.
  std::atomic<Engine*> self{nullptr};
  std::atomic<bool> stop_at_start{true};
  fractal::EngineSeams s;
  s.search_options = [](fractal::SearchOptions& o) {
    o.generator_nodes = 1;
    o.detector_nodes = 1;
    o.turn_finder = fractal::TurnFinderUse::Off;  // or the root would have its turn before a retry
  };
  s.on_thread = [&self, &stop_at_start](int i) {
    if (i == 0 && stop_at_start.load()) self.load()->stop();
  };
  Engine e(s);
  self.store(&e);
  small(e);
  CHECK_EQ(e.search_options().generator_nodes, std::uint64_t{1});
  CHECK_EQ(e.search_options().detector_nodes, std::uint64_t{1});
  CHECK(!e.search_options().new_generation);
  REQUIRE(!e.set_position(position_of("Very Small")));
  Collector c;
  REQUIRE_EQ(run_go(e, c, depth_limit(2)), std::size_t{1});
  const EndRecord& r = c.ends.back();
  CHECK_EQ(r.kind, EndKind::NoTurn);
  CHECK(r.stopped);
  CHECK(!r.turn.has_value());
  CHECK_EQ(r.reason, std::string("the search was cut short before a legal turn was found or proven absent"));
  CHECK(!r.result.proven);
  CHECK_EQ(r.nodes, std::uint64_t{1});
  CHECK_EQ(c.info_count(), std::size_t{0});
  // Not stopped, the same root asks until its detector's witness comes: the next go works.
  stop_at_start.store(false);
  Collector again;
  REQUIRE_EQ(run_go(e, again, depth_limit(1)), std::size_t{1});
  const EndRecord& t = again.ends.back();
  REQUIRE_EQ(t.kind, EndKind::Turn);
  CHECK(t.turn_from == fractal::RootTurn::Witness);
  REQUIRE(t.turn.has_value());
  CHECK(legal_turn(e.position().turn_start, *t.turn));
  CHECK_EQ(e.live_threads(), 0);
  std::printf("  generator and detector at 1 node, stopped before the search: `%s` (%llu node); not stopped: a turn from the "
              "detector's witness, legal\n",
              fractal::end_kind_name(r.kind), static_cast<unsigned long long>(r.nodes));
}

TEST(engine_a_depth_above_the_searchs_greatest_searches_to_it) {
  const Watchdog dog("engine_a_depth_above_the_searchs_greatest_searches_to_it");
  // Search::run refuses a depth above kMaxPly - quiescence_turns; the engine clamps a go's depth
  // to Search::max_depth(). Without the clamp each go below ends Failed.
  int gos = 0;
  std::string deepest_seen;
  for (const int q : {-1, 0, 4}) {  // -1: the search's default quiescence
    fractal::EngineSeams seams;
    if (q >= 0) seams.search_options = [q](fractal::SearchOptions& o) { o.quiescence_turns = q; };
    Engine e(seams);
    small(e);
    const GamePosition p = position_of("Very Small");
    REQUIRE(!e.set_position(p));
    fractal::Search s(e.net(), e.search_options());
    const int want_q = q >= 0 ? q : fractal::SearchOptions{}.quiescence_turns;
    CHECK_EQ(s.max_depth(), fractal::kMaxPly - want_q);
    s.set_node_limit(std::uint64_t{120});
    const fractal::SearchOutcome out = s.run(p.turn_start, s.max_depth());
    for (const int d : {s.max_depth() + 1, fractal::kMaxPly, 1000}) {
      if (d <= s.max_depth()) continue;  // with quiescence off, kMaxPly is the bound itself
      REQUIRE(!e.new_game());  // a fresh engine for each go (case 10): its table empty
      Collector c;
      GoLimits l = depth_limit(d);
      l.nodes = std::uint64_t{120};
      REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
      std::lock_guard<std::mutex> lock(c.m);
      const EndRecord& r = c.ends.back();
      CHECK_EQ(r.kind, EndKind::Turn);
      CHECK(r.turn == out.turn);
      CHECK_EQ(r.result, out.result);
      CHECK_EQ(r.depth, out.depth);
      CHECK_EQ(r.nodes, out.counters.nodes);
      ++gos;
    }
    deepest_seen += (deepest_seen.empty() ? "" : ", ") + std::to_string(s.max_depth());
  }
  CHECK_EQ(gos, 8);  // three each with quiescence 2 and 4; two with it off (kMaxPly is then the bound)
  std::printf("  greatest depths %s (quiescence 2, 0, 4): %d gos with a depth above it searched to it, the Search's own outcome\n",
              deepest_seen.c_str(), gos);
}

TEST(engine_go_depth_at_its_edges) {
  const Watchdog dog("engine_go_depth_at_its_edges");
  int checked = 0;
  for (const int q : {0, 2, 8}) {
    const int deepest = fractal::kMaxPly - q;
    const auto expect = [&](std::optional<int> asked, int want) {
      CHECK_EQ(fractal::go_depth(asked, deepest), want);
      ++checked;
    };
    expect(std::nullopt, deepest);
    expect(-5, 1);
    expect(0, 1);
    expect(1, 1);
    expect(2, 2);
    expect(deepest - 1, deepest - 1);
    expect(deepest, deepest);
    expect(deepest + 1, deepest);
    expect(fractal::kMaxPly, deepest);
    expect(1000, deepest);
  }
  // The engine's own greatest depth is the Search's, under its default options.
  Engine e;
  small(e);
  const fractal::Search s(e.net(), e.search_options());
  CHECK_EQ(fractal::go_depth(std::nullopt, s.max_depth()), fractal::kMaxPly - e.search_options().quiescence_turns);
  // The call: the end record's depth_asked, the depth the go gave its searches (the verifier's M01),
  // under a node limit of 120: the greatest depth for none asked and for any above it, the depth
  // asked below it.
  REQUIRE(!e.set_position(position_of("Very Small")));
  int asked = 0;
  for (const std::optional<int> d : {std::optional<int>(), std::optional<int>(s.max_depth() + 1), std::optional<int>(s.max_depth()),
                                     std::optional<int>(fractal::kMaxPly), std::optional<int>(1000), std::optional<int>(s.max_depth() - 1),
                                     std::optional<int>(3), std::optional<int>(1)}) {
    Collector c;
    GoLimits l = d ? depth_limit(*d) : nodes_limit(120);
    l.nodes = std::uint64_t{120};
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    std::lock_guard<std::mutex> lock(c.m);
    CHECK_EQ(c.ends.back().depth_asked, d && *d < s.max_depth() ? *d : s.max_depth());
    ++asked;
  }
  CHECK_EQ(asked, 8);
  std::printf("  go_depth: %d depths asked (none, -5, 0, 1, 2, greatest - 1, greatest, greatest + 1, kMaxPly, 1000) for the greatest "
              "depths %d, %d and %d: each the depth asked clamped to 1 .. the greatest; 8 gos' end records name the depth given\n",
              checked, fractal::kMaxPly, fractal::kMaxPly - 2, fractal::kMaxPly - 8);
}

TEST(engine_root_detector_retries) {
  const Watchdog dog("engine_root_detector_retries");
  // The setting (engine.hpp, "How many retries"): its range, its refusals, and that set_option
  // knows no such name. Then, with the search-options seam giving the generator and the detector
  // one node each on Very Small, so that the root's generator yields no turn and its detector
  // needs several doublings: with the default the root answers at its c-th call; with r = c - 2
  // retries a go that nobody stops ends NoTurn, unproven and not marked stopped, the detector asked
  // r + 1 times; with r = c - 1 a legal turn, asked c times; the engine goes on either way.
  // A clock that never moves, so that no wall clock reaches a comparison (the records' time and
  // nps are compared below as text).
  fractal::EngineSeams s;
  s.clock_us = []() -> std::int64_t { return 0; };
  s.search_options = [](fractal::SearchOptions& o) {
    o.generator_nodes = 1;
    o.detector_nodes = 1;
    o.turn_finder = fractal::TurnFinderUse::Off;  // or the root would have its turn before a retry
  };
  Engine e(s);
  small(e);
  CHECK_EQ(e.root_detector_retries(), fractal::kMaxRootDetectorRetries);
  CHECK_EQ(e.search_options().root_detector_retries, fractal::kMaxRootDetectorRetries);
  int refused = 0;
  for (const int bad : {-1, fractal::kMaxRootDetectorRetries + 1, -1000, 1000}) {
    const auto err = e.set_root_detector_retries(bad);
    if (err && err->find("out of range 0 .. 40") != std::string::npos) ++refused;
    CHECK_EQ(e.root_detector_retries(), fractal::kMaxRootDetectorRetries);
  }
  CHECK_EQ(refused, 4);
  CHECK(!e.set_root_detector_retries(0));
  CHECK_EQ(e.search_options().root_detector_retries, 0);
  CHECK(!e.set_root_detector_retries(fractal::kMaxRootDetectorRetries));
  // No option of set_option's reaches it, under any spelling.
  int unknown = 0;
  for (const char* name : {"RootDetectorRetries", "root_detector_retries", "Root Detector Retries", "Retries"}) {
    const auto err = e.set_option(name, "4");
    if (err && err->find("no option named") != std::string::npos) ++unknown;
  }
  CHECK_EQ(unknown, 4);
  CHECK_EQ(e.root_detector_retries(), fractal::kMaxRootDetectorRetries);
  // Refused while a search runs.
  REQUIRE(!e.set_position(position_of("Very Small")));
  {
    Collector busy;
    REQUIRE(!e.go(infinite(), busy.sink()));
    const auto err = e.set_root_detector_retries(3);
    CHECK(err.has_value() && err->find("refused while a search runs") != std::string::npos);
    e.stop();
    CHECK(!e.wait());
    CHECK_EQ(e.root_detector_retries(), fractal::kMaxRootDetectorRetries);
  }
  // How far that search got before the stop is thread timing's choice: had it finished a root
  // iteration, the table would hold a whole root turn, and the next go would replay it as its
  // hint without asking its detector. A new game empties the table (and every evaluator's cache),
  // so that what follows starts from the same state however the stop fell.
  REQUIRE(!e.new_game());

  // The default: the root answers at its c-th call.
  Collector first;
  REQUIRE_EQ(run_go(e, first, depth_limit(1)), std::size_t{1});
  const EndRecord& d = first.ends.back();
  REQUIRE_EQ(d.kind, EndKind::Turn);
  CHECK(d.turn_from == fractal::RootTurn::Witness);
  CHECK(d.root_detector.last_asked);
  CHECK(d.root_detector.last_stop == fractal::BudgetStop::None);
  CHECK_EQ(d.root_detector.roots, std::uint64_t{1});
  CHECK_EQ(d.counters.nodes, d.nodes);
  const std::uint64_t c = d.root_detector.last_calls;
  REQUIRE(c >= 3);
  CHECK_EQ(d.root_detector.roots_again, std::uint64_t{1});
  CHECK_EQ(d.root_detector.calls_most, c);
  // The counters sum every node's calls: the root's are among them.
  CHECK(d.counters.detector_calls >= c);

  const auto retries = static_cast<int>(c);
  // r = c - 2: the retries run out. Under a depth and under a node limit, nobody stopping.
  REQUIRE(!e.set_root_detector_retries(retries - 2));
  int no_turn = 0;
  for (const GoLimits& limits : {depth_limit(1), nodes_limit(300)}) {
    Collector out;
    REQUIRE_EQ(run_go(e, out, limits), std::size_t{1});
    const EndRecord& r = out.ends.back();
    CHECK_EQ(r.kind, EndKind::NoTurn);
    CHECK(!r.stopped);
    CHECK(!r.turn.has_value());
    CHECK(!r.result.proven);
    CHECK_EQ(r.reason, std::string("no legal turn was found, and none was proven absent: the turn generator and the detector stopped"));
    CHECK(r.root_detector.last_asked);
    CHECK_EQ(r.root_detector.last_calls, c - 1);
    CHECK_EQ(r.root_detector.calls_most, c - 1);
    CHECK(r.root_detector.last_stop == fractal::BudgetStop::Nodes || r.root_detector.last_stop == fractal::BudgetStop::Positions);
    // Every root search of the go asked, r + 1 times each (one an iteration here).
    CHECK_EQ(r.root_detector.roots, r.counters.iterations);
    CHECK_EQ(r.root_detector.roots_again, r.root_detector.roots);
    if (r.kind == EndKind::NoTurn && r.root_detector.last_calls == c - 1) ++no_turn;
  }
  CHECK_EQ(no_turn, 2);
  // r = c - 1: the last call answers; the engine went on after the NoTurn.
  REQUIRE(!e.set_root_detector_retries(retries - 1));
  Collector enough;
  REQUIRE_EQ(run_go(e, enough, depth_limit(1)), std::size_t{1});
  const EndRecord& t = enough.ends.back();
  REQUIRE_EQ(t.kind, EndKind::Turn);
  CHECK(t.turn_from == fractal::RootTurn::Witness);
  REQUIRE(t.turn.has_value());
  CHECK(legal_turn(e.position().turn_start, *t.turn));
  CHECK_EQ(t.root_detector.last_calls, c);
  CHECK(t.root_detector.last_stop == fractal::BudgetStop::None);
  // And back to too few: NoTurn again, then the default: the turn of the first go, exactly.
  REQUIRE(!e.set_root_detector_retries(retries - 2));
  Collector again;
  REQUIRE_EQ(run_go(e, again, depth_limit(1)), std::size_t{1});
  CHECK_EQ(again.ends.back().kind, EndKind::NoTurn);
  REQUIRE(!e.set_root_detector_retries(fractal::kMaxRootDetectorRetries));
  Collector back;
  REQUIRE_EQ(run_go(e, back, depth_limit(1)), std::size_t{1});
  CHECK_EQ(text_of(back.ends.back()), text_of(d));
  CHECK_EQ(e.live_threads(), 0);
  std::printf("  retries refused out of range (%d of 4) and while searching; set_option knows no such name (%d of 4); the "
              "root answers at call %llu by default; with %d retries NoTurn unproven, unstopped, %llu calls (depth 1 and nodes "
              "300); with %d a legal turn at call %llu\n",
              refused, unknown, static_cast<unsigned long long>(c), retries - 2, static_cast<unsigned long long>(c - 1),
              retries - 1, static_cast<unsigned long long>(t.root_detector.last_calls));
}

TEST(engine_root_detector_record) {
  const Watchdog dog("engine_root_detector_record");
  // The end record's root-detector record (engine.hpp, "The root's detector in the end record")
  // over gos whose main thread has more than one root search. The search-options seam gives the
  // generator one node on Very Small, so that every node's generator stops having yielded no turn
  // and asks its detector; the clock never moves (no wall clock reaches a comparison).
  const auto engine_with = [](const std::function<void(fractal::SearchOptions&)>& options) {
    fractal::EngineSeams s;
    s.clock_us = []() -> std::int64_t { return 0; };
    s.search_options = options;
    auto e = std::make_unique<Engine>(s);
    small(*e);
    if (auto err = e->set_position(position_of("Very Small"))) throw std::runtime_error(*err);
    return e;
  };
  const auto go = [](Engine& e, const GoLimits& limits) {
    Collector c;
    if (run_go(e, c, limits) != 1) throw std::runtime_error("no end record");
    return c.ends.back();
  };
  int held = 0;
  std::uint64_t c = 0;
  // (iii) One root search that asks exactly once: the detector's own budget answers at once.
  {
    auto e = engine_with([](fractal::SearchOptions& o) { o.generator_nodes = 1; });
    const EndRecord r = go(*e, depth_limit(1));
    CHECK_EQ(r.kind, EndKind::Turn);
    CHECK_EQ(r.root_detector.roots, std::uint64_t{1});
    CHECK_EQ(r.root_detector.roots_again, std::uint64_t{0});
    CHECK_EQ(r.root_detector.calls_most, std::uint64_t{1});
    CHECK_EQ(r.root_detector.last_calls, std::uint64_t{1});
    CHECK(r.root_detector.last_asked);
    if (r.root_detector.roots == 1 && r.root_detector.roots_again == 0) ++held;
  }
  // (i) and (iv) Depth 2 at budgets of one node: the first root search asks c times and searches
  // the witness; the second replays it as its hint, so asks nothing, while the nodes below it ask
  // their own detectors on their own states.
  {
    auto e = engine_with([](fractal::SearchOptions& o) {
      o.generator_nodes = 1;
      o.detector_nodes = 1;
      o.turn_finder = fractal::TurnFinderUse::Off;  // or the root would have its turn before a retry
    });
    const EndRecord one = go(*e, depth_limit(1));
    c = one.root_detector.last_calls;
    REQUIRE(c >= 3);
    // A new game: the table holds nothing of the first go, so the root searches again.
    REQUIRE(!e->new_game());
    const EndRecord r = go(*e, depth_limit(2));
    CHECK_EQ(r.kind, EndKind::Turn);
    CHECK_EQ(r.depth, 2);
    CHECK_EQ(r.root_detector.roots, std::uint64_t{1});
    CHECK_EQ(r.root_detector.roots_again, std::uint64_t{1});
    CHECK_EQ(r.root_detector.calls_most, c);
    CHECK(!r.root_detector.last_asked);
    CHECK_EQ(r.root_detector.last_calls, std::uint64_t{0});
    CHECK(r.root_detector.last_stop == fractal::BudgetStop::None);
    // Nodes below the root asked: the counters hold more calls than the root's c.
    CHECK(r.counters.detector_calls > c);
    std::printf("  depth 2: %llu root iterations, the root's calls %llu then 0, the go's detector calls %llu\n",
                static_cast<unsigned long long>(r.counters.iterations), static_cast<unsigned long long>(c),
                static_cast<unsigned long long>(r.counters.detector_calls));
    if (!r.root_detector.last_asked && r.root_detector.calls_most == c && r.counters.detector_calls > c) ++held;
  }
  // (ii) Two root searches that each ask: no hint replayed and no table, so that the second root
  // search finds no turn of its own either and asks its detector c times again.
  {
    auto e = engine_with([](fractal::SearchOptions& o) {
      o.generator_nodes = 1;
      o.detector_nodes = 1;
      o.turn_finder = fractal::TurnFinderUse::Off;  // or the root would have its turn before a retry
      o.hint_replay = false;
      o.table_entries = 0;
    });
    const EndRecord r = go(*e, depth_limit(2));
    CHECK_EQ(r.kind, EndKind::Turn);
    CHECK_EQ(r.root_detector.roots, std::uint64_t{2});
    CHECK_EQ(r.root_detector.roots_again, std::uint64_t{2});
    CHECK_EQ(r.root_detector.calls_most, c);
    CHECK(r.root_detector.last_asked);
    CHECK_EQ(r.root_detector.last_calls, c);
    CHECK(r.root_detector.last_stop == fractal::BudgetStop::None);
    CHECK(r.counters.detector_calls > 2 * c);
    std::printf("  depth 2, no hint, no table: %llu root searches asked, %llu calls each at most, the last %llu\n",
                static_cast<unsigned long long>(r.root_detector.roots), static_cast<unsigned long long>(r.root_detector.calls_most),
                static_cast<unsigned long long>(r.root_detector.last_calls));
    if (r.root_detector.roots == 2 && r.root_detector.last_calls == c) ++held;
  }
  // The record's arithmetic, root search by root search (note_root_search): a later root search
  // with fewer calls leaves the most alone; one that does not ask is the last and counts nowhere.
  {
    fractal::RootDetectorRecord rec;
    fractal::note_root_search(rec, true, 5, fractal::BudgetStop::None);
    fractal::note_root_search(rec, true, 1, fractal::BudgetStop::Nodes);
    CHECK_EQ(rec.roots, std::uint64_t{2});
    CHECK_EQ(rec.roots_again, std::uint64_t{1});
    CHECK_EQ(rec.calls_most, std::uint64_t{5});
    CHECK(rec.last_asked);
    CHECK_EQ(rec.last_calls, std::uint64_t{1});
    CHECK(rec.last_stop == fractal::BudgetStop::Nodes);
    fractal::note_root_search(rec, false, 0, fractal::BudgetStop::Positions);
    CHECK_EQ(rec.roots, std::uint64_t{2});
    CHECK(!rec.last_asked);
    CHECK(rec.last_stop == fractal::BudgetStop::None);
    CHECK_EQ(rec.calls_most, std::uint64_t{5});
    // Two calls are asking again (more than one call), one call is not.
    fractal::RootDetectorRecord two;
    fractal::note_root_search(two, true, 2, fractal::BudgetStop::None);
    fractal::note_root_search(two, true, 1, fractal::BudgetStop::None);
    CHECK_EQ(two.roots, std::uint64_t{2});
    CHECK_EQ(two.roots_again, std::uint64_t{1});
    CHECK_EQ(two.calls_most, std::uint64_t{2});
    if (rec.calls_most == 5 && rec.roots_again == 1 && !rec.last_asked && two.roots_again == 1) ++held;
  }
  // The setter refused from a sink: it would wait for the thread it runs on.
  {
    auto e = engine_with([](fractal::SearchOptions&) {});
    std::optional<std::string> from_end;
    Collector col;
    EngineSink sink = col.sink();
    auto end = sink.end;
    sink.end = [&e, &from_end, end](const EndRecord& r) {
      from_end = e->set_root_detector_retries(3);
      end(r);
    };
    REQUIRE(!e->go(depth_limit(1), sink));
    REQUIRE(col.wait_ends(1));
    CHECK(!e->wait());
    CHECK(from_end.has_value() && from_end->find("own search thread") != std::string::npos);
    CHECK_EQ(e->root_detector_retries(), fractal::kMaxRootDetectorRetries);
    if (from_end && from_end->find("own search thread") != std::string::npos) ++held;
  }
  CHECK_EQ(held, 5);
  std::printf("  a root asking once (roots_again 0); depth 2 whose second root search asks nothing while nodes below ask; two "
              "root searches asking %llu times each; the record's arithmetic; the setter refused from a sink: %d of 5\n",
              static_cast<unsigned long long>(c), held);
}

TEST(engine_turn_finder_and_quiescence_generator_nodes) {
  const Watchdog dog("engine_turn_finder_and_quiescence_generator_nodes");
  using fractal::TurnFinderUse;
  // The two settings (engine.hpp, "Two settings no command reaches"): after the detector and 0 by default, changing what
  // search_options() returns and nothing else of it, refused as the retries are, reached by no name of
  // set_option's. Then what they do to a go. The clock never moves (the records are compared as text).
  const auto engine_with = [](const std::function<void(fractal::SearchOptions&)>& options, const GamePosition& position) {
    fractal::EngineSeams s;
    s.clock_us = []() -> std::int64_t { return 0; };
    s.search_options = options;
    auto e = std::make_unique<Engine>(s);
    small(*e);
    if (auto err = e->set_position(position)) throw std::runtime_error(*err);
    return e;
  };
  const auto go = [](Engine& e, const GoLimits& limits) {
    Collector c;
    if (run_go(e, c, limits) != 1) throw std::runtime_error("no end record");
    return c.ends.back();
  };
  const auto held = [](const Engine& e, TurnFinderUse use, std::uint64_t nodes) {
    const fractal::SearchOptions o = e.search_options();
    const fractal::SearchOptions d;
    CHECK(o.turn_finder == use);
    CHECK_EQ(o.quiescence_generator_nodes, nodes);
    CHECK_EQ(o.turn_finder_nodes, d.turn_finder_nodes);
    CHECK_EQ(o.turn_finder_conflicts, d.turn_finder_conflicts);
    CHECK_EQ(o.generator_nodes, d.generator_nodes);
    CHECK_EQ(o.detector_nodes, d.detector_nodes);
    CHECK_EQ(o.root_detector_retries, d.root_detector_retries);
  };
  {
    auto e = engine_with({}, position_of("Very Small"));
    held(*e, TurnFinderUse::AfterDetector, 0);
    CHECK(fractal::SearchOptions{}.turn_finder == TurnFinderUse::AfterDetector);
    CHECK(!e->set_turn_finder(TurnFinderUse::BeforeDetector));
    held(*e, TurnFinderUse::BeforeDetector, 0);
    CHECK(!e->set_quiescence_generator_nodes(5000));
    held(*e, TurnFinderUse::BeforeDetector, 5000);
    CHECK(!e->set_turn_finder(TurnFinderUse::AfterDetector));
    held(*e, TurnFinderUse::AfterDetector, 5000);
    // A use there is none of.
    for (const int bad : {3, 255}) {
      const auto err = e->set_turn_finder(static_cast<TurnFinderUse>(bad));
      CHECK(err.has_value() && err->find("is none of its uses") != std::string::npos);
    }
    held(*e, TurnFinderUse::AfterDetector, 5000);
    // No option of set_option's reaches either, under any spelling.
    int unknown = 0;
    for (const char* name : {"TurnFinder", "turn_finder", "Turn Finder", "TurnFinderNodes", "QuiescenceGeneratorNodes",
                             "quiescence_generator_nodes", "Quiescence Generator Nodes"}) {
      const auto err = e->set_option(name, "1");
      if (err && err->find("no option named") != std::string::npos) ++unknown;
    }
    CHECK_EQ(unknown, 7);
    held(*e, TurnFinderUse::AfterDetector, 5000);
    // Refused while a search runs, and from a sink (it would wait for the thread it runs on).
    Collector busy;
    REQUIRE(!e->go(infinite(), busy.sink()));
    const auto finder_busy = e->set_turn_finder(TurnFinderUse::Off);
    const auto nodes_busy = e->set_quiescence_generator_nodes(7);
    CHECK(finder_busy.has_value() && finder_busy->find("turn finder") != std::string::npos &&
          finder_busy->find("refused while a search runs") != std::string::npos);
    CHECK(nodes_busy.has_value() && nodes_busy->find("quiescence generator nodes") != std::string::npos &&
          nodes_busy->find("refused while a search runs") != std::string::npos);
    e->stop();
    CHECK(!e->wait());
    held(*e, TurnFinderUse::AfterDetector, 5000);
    std::optional<std::string> finder_sink;
    std::optional<std::string> nodes_sink;
    Collector col;
    EngineSink sink = col.sink();
    auto end = sink.end;
    sink.end = [&e, &finder_sink, &nodes_sink, end](const EndRecord& r) {
      finder_sink = e->set_turn_finder(TurnFinderUse::Off);
      nodes_sink = e->set_quiescence_generator_nodes(7);
      end(r);
    };
    REQUIRE(!e->go(depth_limit(1), sink));
    REQUIRE(col.wait_ends(1));
    CHECK(!e->wait());
    CHECK(finder_sink.has_value() && finder_sink->find("own search thread") != std::string::npos);
    CHECK(nodes_sink.has_value() && nodes_sink->find("own search thread") != std::string::npos);
    held(*e, TurnFinderUse::AfterDetector, 5000);
  }
  // The turn finder at a root whose generator and detector have one node each and no retry: off, no turn;
  // after the detector, one call of it and a legal turn; before it, no call; off again, the first record.
  {
    auto e = engine_with(
        [](fractal::SearchOptions& o) {
          o.generator_nodes = 1;
          o.detector_nodes = 1;
        },
        position_of("Very Small"));
    REQUIRE(!e->set_root_detector_retries(0));
    // As the engine starts, the root has the finder's turn.
    const EndRecord first = go(*e, depth_limit(1));
    CHECK_EQ(first.kind, EndKind::Turn);
    CHECK_EQ(first.counters.finder_root_turns, std::uint64_t{1});
    REQUIRE(!e->set_turn_finder(TurnFinderUse::Off));
    const EndRecord off = go(*e, depth_limit(1));
    CHECK_EQ(off.kind, EndKind::NoTurn);
    CHECK_EQ(off.counters.finder_calls, std::uint64_t{0});
    for (const TurnFinderUse use : {TurnFinderUse::AfterDetector, TurnFinderUse::BeforeDetector}) {
      REQUIRE(!e->set_turn_finder(use));
      const EndRecord on = go(*e, depth_limit(1));
      REQUIRE_EQ(on.kind, EndKind::Turn);
      REQUIRE(on.turn.has_value());
      CHECK(legal_turn(e->position().turn_start, *on.turn));
      CHECK(on.turn_from == fractal::RootTurn::Witness);
      CHECK_EQ(on.counters.finder_root_turns, std::uint64_t{1});
      CHECK_EQ(on.root_detector.roots, std::uint64_t{use == TurnFinderUse::AfterDetector ? 1u : 0u});
      CHECK_EQ(on.root_detector.last_calls, std::uint64_t{use == TurnFinderUse::AfterDetector ? 1u : 0u});
      CHECK_EQ(on.root_detector.roots_again, std::uint64_t{0});
    }
    REQUIRE(!e->set_turn_finder(TurnFinderUse::Off));
    CHECK_EQ(text_of(go(*e, depth_limit(1))), text_of(off));
  }
  // The q-nodes' budget: at the default no generator stops; at one node some do, the root's not among them
  // (its turn is the best it searched); back at 0, the first record.
  {
    auto e = engine_with({}, position_of_state(fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}})));
    const EndRecord whole = go(*e, depth_limit(1));
    CHECK_EQ(whole.counters.generators_stopped, std::uint64_t{0});
    REQUIRE(!e->set_quiescence_generator_nodes(1));
    const EndRecord bounded = go(*e, depth_limit(1));
    CHECK(bounded.counters.generators_stopped > 0);
    CHECK(bounded.turn_from == fractal::RootTurn::Best);
    REQUIRE(!e->set_quiescence_generator_nodes(0));
    const EndRecord back = go(*e, depth_limit(1));
    CHECK_EQ(text_of(back), text_of(whole));
    CHECK(back.counters == whole.counters);
    std::printf("  the turn finder and the q-nodes' budget: set, refused (2 values, 7 option names, while searching, from a sink), and in "
                "force: NoTurn off, a turn after 1 and 0 detector calls; %llu generators stopped at 1 node, none at 0\n",
                static_cast<unsigned long long>(bounded.counters.generators_stopped));
  }
  // Four threads over one table, every generator and detector at one node: each thread's root, and each of
  // its nodes that needs a turn, has the finder's alone. The main thread's first root is always searched, so
  // whatever stops the go, and whenever, the finder's answer at it stands: a legal turn, or the proof of none.
  {
    auto e = engine_with(
        [](fractal::SearchOptions& o) {
          o.generator_nodes = 1;
          o.detector_nodes = 1;
        },
        position_of("Very Small"));
    REQUIRE(!e->set_option("Threads", "4"));
    struct Case {
      GamePosition position;
      EndKind kind;
    };
    const Case cases[] = {{position_of("Very Small"), EndKind::Turn},
                          {position_of_state(fractal_engine_test::mate_in_one()), EndKind::Turn},
                          {position_of_state(fractal_test::hand_built_checkmate()), EndKind::Mated},
                          {position_of_state(fractal_test::hand_built_stalemate()), EndKind::Stalemated}};
    int ends = 0;
    for (const TurnFinderUse use : {TurnFinderUse::AfterDetector, TurnFinderUse::BeforeDetector}) {
      REQUIRE(!e->set_turn_finder(use));
      for (const Case& k : cases) {
        REQUIRE(!e->set_position(k.position));
        const std::pair<GoLimits, bool> gos[] = {
            {depth_limit(4), false}, {nodes_limit(40), false}, {depth_limit(4), true}, {infinite(), true}};
        for (const auto& [limits, stop_now] : gos) {
          Collector c;
          REQUIRE_EQ(run_go(*e, c, limits, stop_now), std::size_t{1});
          const EndRecord& r = c.ends.back();
          CHECK_EQ(r.kind, k.kind);
          CHECK_EQ(r.helper_failures, 0);
          CHECK_EQ(r.counters.witnesses_rejected, std::uint64_t{0});
          CHECK_EQ(r.turn.has_value(), k.kind == EndKind::Turn);
          if (r.turn) CHECK(legal_turn(k.position.turn_start, *r.turn));
          ++ends;
        }
      }
    }
    std::printf("  the turn finder with 4 threads: %d gos ended with a legal turn or the verdict\n", ends);
  }
}

TEST(engine_root_mate_check) {
  const Watchdog dog("engine_root_mate_check");
  // The root's mate check (search.hpp) on by the engine's defaults. A mate in one is answered from it: no node on the one
  // thread, one info record of depth 1, a proven win with a lower bound, and the turn mates.
  CHECK(Engine().search_options().root_mate_check);
  {
    Engine e;
    small(e);
    REQUIRE(!e.set_position(position_of_state(mate_in_one())));
    Collector c;
    REQUIRE_EQ(run_go(e, c, depth_limit(4)), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.turn_from == fractal::RootTurn::MateCheck);
    CHECK(r.mate_check.end == fractal::RootMateEnd::Mate);
    CHECK(r.result == (fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Lower, true}));
    CHECK_EQ(r.depth, 1);
    CHECK_EQ(r.nodes, std::uint64_t{0});
    CHECK(r.counters == fractal::SearchCounters{});
    CHECK_EQ(r.root_detector.roots, std::uint64_t{0});
    CHECK_EQ(c.info_count(), std::size_t{1});
    REQUIRE(r.turn.has_value());
    t5d::GameState after(e.position().turn_start);
    CHECK(legal_turn(e.position().turn_start, *r.turn, &after));
    CHECK(t5d::detect_mate(after, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(100000)).verdict == t5d::Outcome::Checkmate);
  }
  // It looks at the wall clock before every move it plays. Here the clock is a millisecond on at each read, and the limit
  // passes among the twenty moves of the standard start: the check ends there, and the first root still gives a legal turn.
  std::uint64_t looks = 0;
  {
    std::atomic<std::int64_t> reads{0};
    fractal::EngineSeams seams;
    seams.clock_us = [&reads]() -> std::int64_t { return 1000 * reads.fetch_add(1); };
    Engine e(seams);
    small(e);
    REQUIRE(!e.set_option("MoveOverhead", "0"));
    REQUIRE(!e.set_position(position_of("Standard - Turn Zero")));
    GoLimits l;
    l.movetime = 8;
    Collector c;
    REQUIRE_EQ(run_go(e, c, l), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.mate_check.end == fractal::RootMateEnd::Stopped);
    looks = r.mate_check.looks;
    CHECK(looks >= 2 && looks <= 9);
    CHECK_EQ(r.mate_check.moves + 1, looks);
    CHECK(r.stopped);
    REQUIRE(r.turn.has_value());
    CHECK(legal_turn(e.position().turn_start, *r.turn));
  }
  // And at the stop flag: stop() called before the search begins ends the check before its first move.
  {
    std::atomic<Engine*> self{nullptr};
    fractal::EngineSeams seams;
    seams.on_thread = [&self](int i) {
      if (i == 0) self.load()->stop();
    };
    Engine e(seams);
    self.store(&e);
    small(e);
    REQUIRE(!e.set_position(position_of_state(mate_in_one())));
    Collector c;
    REQUIRE_EQ(run_go(e, c, depth_limit(4)), std::size_t{1});
    const EndRecord& r = c.ends.back();
    REQUIRE_EQ(r.kind, EndKind::Turn);
    CHECK(r.mate_check.end == fractal::RootMateEnd::Stopped);
    CHECK_EQ(r.mate_check.moves, std::uint64_t{0});
    CHECK_EQ(r.nodes, std::uint64_t{1});
    REQUIRE(r.turn.has_value());
    CHECK(legal_turn(e.position().turn_start, *r.turn));
  }
  std::printf("  a mate in one answered with no node, LOWER, one info record; a limit of 8 ms on a clock that moves 1 ms a read ends the check at its look %llu, a stop() "
              "before the search at its first, and each go still gives a legal turn\n",
              static_cast<unsigned long long>(looks));
}

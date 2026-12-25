// tests/engine_helpers.hpp - what tests/test_engine.cpp and tests/test_threads.cpp share
// (include/fractal/engine.hpp): the positions, a sink that collects the engine's records under a
// lock, the replay that holds a turn legal, and the text a record is compared by.
//
// New code, written for Fractal from the spec's text and the session's design brief. It reads
// the copied engine through its public headers and the hand-built positions of
// tests/mate_positions.hpp; it implements no rule, and takes no position or test from any other
// implementation or engine.
//
// A TURN IS LEGAL when each of its moves, in order, is one the move generator gives for the
// state as it stands (t5d::is_pseudo_legal) and is applied, and the whole is then submitted under
// the engine's check ruling (GameState::submit, which refuses an unsafe action): the submission
// test of spec 6.1 step 5.
//
// THE COLLECTOR is the sink's other end: the engine calls it on its main search thread, and the
// test reads it on its own thread, after wait(), under the collector's lock. The test runner's
// failure counter is a plain int, so nothing here asserts on the engine's threads.
//
// EVERY WAIT IS BOUNDED (kBound, 300 s: generous for a sanitiser run forty times slower than a
// Release one). A wait for a record or a state that does not come returns false, and the case
// fails by name. Each case that starts an engine also holds a WATCHDOG: if the case has not
// ended within the bound (an engine that never ends its search, a wait() that never returns),
// the watchdog prints the case's name and aborts the run, so that a hang is a named failure,
// never a job's timeout.

#ifndef FRACTAL_TESTS_ENGINE_HELPERS_HPP
#define FRACTAL_TESTS_ENGINE_HELPERS_HPP

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "fractal/engine.hpp"
#include "fractal/notation.hpp"
#include "mate_positions.hpp"
#include "relation_games.hpp"
#include "t5d/movegen.hpp"
#include "t5d/state.hpp"
#include "t5d/variants.hpp"

namespace fractal_engine_test {

using fractal::EndKind;
using fractal::EndRecord;
using fractal::Engine;
using fractal::EngineSink;
using fractal::GamePosition;
using fractal::GoLimits;
using fractal::InfoRecord;

/// The bound of every wait in the engine's tests (header comment).
inline constexpr std::chrono::seconds kBound{300};

// ---- bounds ------------------------------------------------------------------------------------

/// A one-shot latch: open() once; wait() until it is open, at most kBound (whether it opened).
class Latch {
 public:
  void open() {
    std::unique_lock<std::mutex> hold(m_);
    open_ = true;
    hold.unlock();
    cv_.notify_all();
  }
  bool wait() {
    std::unique_lock<std::mutex> hold(m_);
    return cv_.wait_for(hold, kBound, [this]() { return open_; });
  }

 private:
  std::mutex m_;
  std::condition_variable cv_;
  bool open_ = false;
};

/// Aborts the run, naming the case, if it is not destroyed within kBound (header comment): a
/// thread of its own waits on a latch that the destructor opens.
class Watchdog {
 public:
  explicit Watchdog(const char* name) : name_(name), thread_([this]() { watch(); }) {}
  ~Watchdog() {
    ended_.open();
    thread_.join();
  }
  Watchdog(const Watchdog&) = delete;
  Watchdog& operator=(const Watchdog&) = delete;

 private:
  void watch() {
    if (ended_.wait()) return;
    std::fflush(stdout);
    std::fprintf(stderr, "  %s: not ended within %lld s: a hang; the run is stopped here\n", name_,
                 static_cast<long long>(kBound.count()));
    std::fflush(stderr);
    std::abort();
  }

  const char* name_;
  Latch ended_;      // declared before thread_, so that it exists when the thread starts
  std::thread thread_;
};

// ---- positions ---------------------------------------------------------------------------------

/// A named set-up's start, as `position` would give it.
inline GamePosition position_of(const char* variant) {
  const std::string args = fractal::write_position(fractal::start_of(fractal_test::variant_named(variant)), {});
  fractal::ReadResult<GamePosition> r = fractal::parse_position(args);
  if (!r.ok()) throw std::runtime_error("position_of: " + r.error);
  return std::move(*r.value);
}

/// A turn start built by hand, as a position with no move.
inline GamePosition position_of_state(const t5d::GameState& s) {
  return GamePosition{fractal::start_of(s.multiverse()), {}, s, {}, {}, s, s};
}

/// `p` after its first generated move: a position that ends in the middle of a turn.
inline GamePosition mid_turn_of(GamePosition p) {
  t5d::MoveList moves;
  t5d::generate_moves(p.state, moves);
  if (moves.empty()) throw std::runtime_error("mid_turn_of: no move");
  p.state.apply(moves.front());
  p.partial.push_back(moves.front());
  return p;
}

/// One board, White to move at half-turn 2: White's king c6 and queen b1, Black's king a8. Qb7
/// is mate; no piece can leave the board (no earlier board, no other timeline).
inline t5d::GameState mate_in_one() {
  using t5d::Colour;
  using t5d::Piece;
  using t5d::PieceKind;
  return fractal_test::single_line(2, {fractal_test::board_of({{"c6", Piece(PieceKind::King, Colour::White)},
                                                               {"b1", Piece(PieceKind::Queen, Colour::White)},
                                                               {"a8", Piece(PieceKind::King, Colour::Black)}})});
}

// ---- legality ----------------------------------------------------------------------------------

/// Whether `turn` is legal from the turn start `s` (header comment); its state after, in `after`.
inline bool legal_turn(const t5d::GameState& s, const std::vector<t5d::Move>& turn, t5d::GameState* after = nullptr) {
  if (turn.empty()) return false;
  t5d::GameState g(s);
  t5d::MoveList scratch;
  try {
    for (const t5d::Move& m : turn) {
      if (!t5d::is_pseudo_legal(g, m, scratch)) return false;
      g.apply(m);
    }
    g.submit(t5d::standard_check_ruling());
  } catch (const std::exception&) {
    return false;
  }
  if (after != nullptr) *after = std::move(g);
  return true;
}

// ---- the collector -----------------------------------------------------------------------------

struct Collector {
  std::mutex m;
  std::condition_variable cv;
  std::vector<InfoRecord> infos;
  std::vector<EndRecord> ends;
  // Throw from the info sink at this record (1-based; 0: never), or from the end sink.
  std::size_t throw_at_info = 0;
  bool throw_at_end = false;

  EngineSink sink() {
    EngineSink s;
    s.info = [this](const InfoRecord& r) {
      std::size_t n = 0;
      {
        std::lock_guard<std::mutex> l(m);
        infos.push_back(r);
        n = infos.size();
      }
      cv.notify_all();
      if (throw_at_info != 0 && n == throw_at_info) throw std::runtime_error("the info sink threw");
    };
    s.end = [this](const EndRecord& r) {
      {
        std::lock_guard<std::mutex> l(m);
        ends.push_back(r);
      }
      cv.notify_all();
      if (throw_at_end) throw std::runtime_error("the end sink threw");
    };
    return s;
  }

  /// Waits (at most kBound) until `n` info records have come; whether they did.
  bool wait_infos(std::size_t n) {
    std::unique_lock<std::mutex> l(m);
    return cv.wait_for(l, kBound, [&]() { return infos.size() >= n; });
  }
  /// Waits (at most kBound) until `n` end records have come; whether they did.
  bool wait_ends(std::size_t n) {
    std::unique_lock<std::mutex> l(m);
    return cv.wait_for(l, kBound, [&]() { return ends.size() >= n; });
  }
  std::size_t info_count() {
    std::lock_guard<std::mutex> l(m);
    return infos.size();
  }
  std::size_t end_count() {
    std::lock_guard<std::mutex> l(m);
    return ends.size();
  }
};

/// Polls `engine.state()` until it is `want`, yielding between polls (at most kBound).
inline bool reaches(const Engine& engine, Engine::State want) {
  const auto until = std::chrono::steady_clock::now() + kBound;
  while (engine.state() != want) {
    if (std::chrono::steady_clock::now() > until) return false;
    std::this_thread::yield();
  }
  return true;
}

// ---- the text a record is compared by ----------------------------------------------------------

inline std::string text_of(const fractal::SearchResult& r) {
  return std::to_string(r.value) + " " + fractal::bound_name(r.bound) + (r.proven ? " proven" : "");
}

inline std::string text_of(const InfoRecord& r) {
  std::string s = "info depth " + std::to_string(r.depth) + " " + text_of(r.result) + " nodes " + std::to_string(r.nodes);
  if (r.time) s += " time " + std::to_string(*r.time) + " nps " + std::to_string(r.nps);
  s += " researches " + std::to_string(r.researches) + " pv " + fractal::write_line(r.line);
  return s;
}

inline std::string text_of(const EndRecord& r) {
  std::string s = std::string("end ") + fractal::end_kind_name(r.kind);
  if (r.turn) s += " turn " + fractal::write_turn(*r.turn);
  s += " " + text_of(r.result) + " depth " + std::to_string(r.depth) + " nodes " + std::to_string(r.nodes);
  if (r.time) s += " time " + std::to_string(*r.time) + " nps " + std::to_string(r.nps);
  s += std::string(r.stopped ? " stopped" : "") + (r.interrupted ? " interrupted" : "") + " pv " + fractal::write_line(r.line);
  if (!r.reason.empty()) s += " (" + r.reason + ")";
  return s;
}

inline std::string transcript(Collector& c) {
  std::lock_guard<std::mutex> l(c.m);
  std::string s;
  for (const InfoRecord& r : c.infos) s += text_of(r) + "\n";
  for (const EndRecord& r : c.ends) s += text_of(r) + "\n";
  return s;
}

/// Runs one go to its end (stop() first when `stop_now`), and returns how many end records
/// came: the caller checks it is one. An end that has not come within kBound counts none (the
/// search is then stopped, so that the case fails rather than hangs).
inline std::size_t run_go(Engine& e, Collector& c, const GoLimits& limits, bool stop_now = false) {
  const std::size_t before = c.end_count();
  if (e.go(limits, c.sink())) return 0;
  if (stop_now) e.stop();
  if (!c.wait_ends(before + 1)) {
    e.stop();
    e.wait();
    return 0;
  }
  e.wait();
  return c.end_count() - before;
}

inline GoLimits nodes_limit(std::uint64_t n) {
  GoLimits l;
  l.nodes = n;
  return l;
}

inline GoLimits depth_limit(int d) {
  GoLimits l;
  l.depth = d;
  return l;
}

inline GoLimits infinite() {
  GoLimits l;
  l.infinite = true;
  return l;
}

}  // namespace fractal_engine_test

#endif  // FRACTAL_TESTS_ENGINE_HELPERS_HPP

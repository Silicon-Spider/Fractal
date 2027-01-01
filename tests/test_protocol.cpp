// tests/test_protocol.cpp - the tests of 5DUCI's command loop (include/fractal/protocol.hpp;
// docs/SPEC.md 11, NE1, NE2 and NE4).
//
// New code, written for Fractal from the spec's text and the session's design brief. Every case
// talks to the loop through text alone, as a match tool would: lines in through execute() or
// run(), lines out through the loop's line seam. It reads the copied engine through its public
// headers and the positions of tests/engine_helpers.hpp (the tiny set-ups' starts and the
// hand-built boards); it implements no rule, and takes no position or test from any other
// implementation or engine. The loop's engine runs its searches on threads of its own, so this
// suite STARTS THREADS: it runs in the thread-sanitiser job. Every session starts with one thread
// and Hash at its least (64 MiB); four cases change that (protocol_setoption searches with Hash 128,
// protocol_crlf with Hash 96, protocol_isready sets Threads 8 and searches no more, protocol_bench_engine
// sets Threads 2 and Hash 128 on a loop that only benches, its bench's engine one thread and 64
// MiB). Every search is node-limited, depth-limited or stopped, so that the suite stays cheap under
// the sanitiser.
//
// THE READER of info lines is written here from protocol.hpp's grammar, not from the loop's code:
//   info depth <int> [score (cp <int> | mate <int>) [lowerbound|upperbound]] nodes <uint>
//        [nps <uint> time <int>] [pv <move>... submit (<move>... submit)*]
// and nothing else on the line. A pv is REPLAYED from the root (the position's turn start): each
// move read against the state as it stands (notation.hpp's read_move, which takes only a move the
// generator gives) and applied, each `submit` submitted under the engine's check ruling.
//
// The cases, each isolated, each printing one line of what it compared, each ending with a check
// that it exercised what it guards:
//  1. protocol_handshake: `5duci`'s exact lines.
//  2. protocol_isready: `readyok` idle (the table built by it) and while thinking.
//  3. protocol_setoption: names in any case, a value with spaces, `<empty>`, refusals.
//  4. protocol_newgame: the caches emptied; refused while thinking.
//  5. protocol_position: read, refused with the token's index and unchanged, refused while
//     thinking, a missing start.
//  6. protocol_go_tokens: every token of `go` read into the limits; bad values reported.
//  7. protocol_unknown: unknown commands and tokens ignored, empty lines.
//  8. protocol_go_while_thinking, protocol_refused_go_keeps_the_bound and protocol_stop: a second
//     go refused, the running search's bound kept; stop idle ignored.
//  9. protocol_quit: no end mark after quit, `bye`, nothing read after it.
// 10. protocol_end_of_input_bounded, _clock and _unbounded: waited for, or stopped; a search
//     bounded by the mover's clock alone waited for, its nodes those of the same go waited for.
// 11. protocol_crlf: CR LF input.
// 12. protocol_determinism_nodes and _nodestime (NE4): the same script twice, byte for byte, with
//     a clock seam that throws if read.
// 13. protocol_info_lines_and_pv: every info line read by the reader, every pv replayed legally,
//     every bestmove legal.
// 14. protocol_mate_scores: `score mate 1 lowerbound` at no node on a mate in one, which the root's
//     mate check answers, and `score mate 1` from the search with the check off (the engine's
//     search-options seam); `score mate 0` then `nobestmove` on a
//     mated root (its two info lines equal whole, under a clock that never moves); `score cp 0`
//     then `nobestmove` on a stalemate.
// 15. protocol_mid_turn: the reason, then `nobestmove`; under `infinite`, only at stop.
// 16. protocol_scripted_game: twenty turns against itself through the text alone.
// 17. protocol_go_after_bestmove: a `go` (and a `position`) sent while the end mark is still being
//     written, 200 times, never refused.
// 18. protocol_score_text: the score's text on built results, the unproven mate range included.
// 19. protocol_run_main: the program's two forms.
// 20. protocol_whole_lines: a stream written by the search and the reader at once holds only
//     whole lines.
// 21. protocol_bench and protocol_bench_refusals: the same text twice (in a loop whose clock
//     throws if read, then in the command-line form); each line's form and the total; the bench's
//     own engine (the loop's untouched) and its numbers equal to the loop's own go; `--expect` in
//     the command-line form, 0 on the signature and 1 on another number, naming both; strict
//     arguments; refused while thinking. The limits are small (depth 2, 40 nodes a position) to
//     keep the suite cheap under the sanitiser.
// 22. protocol_eval: every part `eval` writes equal to the evaluation from scratch (eval.hpp) on
//     four positions, a royal attacked among them; the mid-turn answer; answered while thinking.
// 23. protocol_every_line_flushed: every line flushed before the next begins, the last at the end.
// 24. protocol_failed_search and protocol_no_turn: the Failed and NoTurn end marks, each an info
//     string with its reason, then `nobestmove` (NoTurn made by the engine's search-options seam).
// 25. protocol_run_main_go: the command-line form with a go writes its bestmove.
// 26. protocol_negative_depth: a negative depth clamped to 0.
// 27. protocol_bench_engine, protocol_bench_follows_evalfile and protocol_bench_depth_max: bench's
//     own engine (one thread, Hash 64, the loop's net, nothing else of the loop's); another net,
//     another signature; depth kMaxPly accepted.
// 28. protocol_eval_moved_stack_map: eval on a net whose stack map moves every count class.
// 29. protocol_end_of_input_waits_for_the_end_mark: run() returns only after the end mark is
//     written, the end sink held on its first line.
// A stop is obeyed within kStopBound and an end mark comes as soon as a search has ended (the
// session's waits), and the unbounded end-of-input runs are held to kStopBound (run_within), so a
// stop ignored, a missing end mark or a search not stopped fails a check, not the watchdog.
//
// Every wait is bounded and every case holds a watchdog (tests/engine_helpers.hpp).

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <future>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "engine_helpers.hpp"
#include "fractal/bench.hpp"
#include "fractal/engine.hpp"
#include "fractal/eval.hpp"
#include "fractal/net.hpp"
#include "fractal/net_file.hpp"
#include "fractal/notation.hpp"
#include "fractal/protocol.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "own_dir.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"

using namespace fractal_engine_test;
using fractal::Protocol;
using fractal::ProtocolSeams;

namespace {

// ---- text ----------------------------------------------------------------------------------

std::vector<std::string> tokens_of(std::string_view s) {
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    const std::size_t start = i;
    while (i < s.size() && s[i] != ' ' && s[i] != '\t') ++i;
    if (i > start) out.emplace_back(s.substr(start, i - start));
  }
  return out;
}

bool starts_with(std::string_view s, std::string_view prefix) { return s.substr(0, prefix.size()) == prefix; }

template <class T>
std::optional<T> number(const std::string& token) {
  T v{};
  const char* last = token.data() + token.size();
  const auto [ptr, ec] = std::from_chars(token.data(), last, v);
  if (token.empty() || ec != std::errc() || ptr != last) return std::nullopt;
  return v;
}

// ---- the reader of info lines (header comment) -------------------------------------------

struct Info {
  int depth = -1;
  std::string score_kind;  // "", "cp" or "mate"
  std::int64_t score = 0;
  std::string bound;       // "", "lowerbound" or "upperbound"
  std::uint64_t nodes = 0;
  std::optional<std::uint64_t> nps;
  std::optional<std::int64_t> time;
  std::vector<std::string> pv;
};

std::optional<Info> read_info(std::string_view line) {
  const std::vector<std::string> t = tokens_of(line);
  std::size_t i = 0;
  const auto next_is = [&](const char* w) { return i < t.size() && t[i] == w; };
  Info r;
  if (!next_is("info")) return std::nullopt;
  ++i;
  if (!next_is("depth") || i + 1 >= t.size()) return std::nullopt;
  const auto d = number<int>(t[i + 1]);
  if (!d || *d < 0) return std::nullopt;
  r.depth = *d;
  i += 2;
  if (next_is("score")) {
    if (i + 2 >= t.size() || (t[i + 1] != "cp" && t[i + 1] != "mate")) return std::nullopt;
    const auto v = number<std::int64_t>(t[i + 2]);
    if (!v) return std::nullopt;
    r.score_kind = t[i + 1];
    r.score = *v;
    i += 3;
    if (next_is("lowerbound") || next_is("upperbound")) r.bound = t[i++];
  }
  if (!next_is("nodes") || i + 1 >= t.size()) return std::nullopt;
  const auto n = number<std::uint64_t>(t[i + 1]);
  if (!n) return std::nullopt;
  r.nodes = *n;
  i += 2;
  if (next_is("nps")) {
    if (i + 3 >= t.size() || t[i + 2] != "time") return std::nullopt;
    r.nps = number<std::uint64_t>(t[i + 1]);
    r.time = number<std::int64_t>(t[i + 3]);
    if (!r.nps || !r.time || *r.time < 0) return std::nullopt;
    i += 4;
  }
  if (next_is("pv")) {
    ++i;
    if (i >= t.size()) return std::nullopt;
    for (; i < t.size(); ++i) r.pv.push_back(t[i]);
    if (r.pv.back() != "submit") return std::nullopt;
  }
  if (i != t.size()) return std::nullopt;
  return r;
}

// The number of turns a pv plays legally from the turn start `root`, or nothing if a move of it
// does not read there, a submission is refused, or it does not end with `submit`.
std::optional<std::size_t> replay_pv(const t5d::GameState& root, const std::vector<std::string>& pv) {
  t5d::GameState s(root);
  std::size_t turns = 0;
  try {
    for (const std::string& token : pv) {
      if (token == fractal::kSubmitWord) {
        s.submit(t5d::standard_check_ruling());
        ++turns;
        continue;
      }
      const fractal::ReadResult<t5d::Move> m = fractal::read_move(s, token);
      if (!m.ok()) return std::nullopt;
      s.apply(*m.value);
    }
  } catch (const std::exception&) {
    return std::nullopt;
  }
  if (pv.empty() || pv.back() != fractal::kSubmitWord) return std::nullopt;
  return turns;
}

// The moves of a `bestmove` line, read against the turn start `root`, or nothing.
std::optional<std::vector<t5d::Move>> read_bestmove(const t5d::GameState& root, std::string_view line) {
  const std::vector<std::string> t = tokens_of(line);
  if (t.size() < 2 || t[0] != "bestmove") return std::nullopt;
  t5d::GameState s(root);
  std::vector<t5d::Move> moves;
  try {
    for (std::size_t i = 1; i < t.size(); ++i) {
      const fractal::ReadResult<t5d::Move> m = fractal::read_move(s, t[i]);
      if (!m.ok()) return std::nullopt;
      s.apply(*m.value);
      moves.push_back(*m.value);
    }
  } catch (const std::exception&) {
    return std::nullopt;
  }
  return moves;
}

// ---- a session: a loop and the lines it wrote --------------------------------------------

/// How long a `stop` may take to end a search (Session::stop_and_wait), and an unbounded go at the
/// end of input (run_within): a stop ends a search at its next poll, within milliseconds even under
/// the thread sanitiser. A bound far above that and far below the watchdog's, so that a stop not
/// obeyed fails a check, not the watchdog.
constexpr std::chrono::seconds kStopBound{20};

std::string args_of(const char* variant) {
  return fractal::write_position(fractal::start_of(fractal_test::variant_named(variant)), {});
}

std::string args_of_state(const t5d::GameState& s) {
  return fractal::write_position(fractal::start_of(s.multiverse()), {});
}

class Session {
 public:
  explicit Session(fractal::EngineSeams engine = {}, std::function<void(const fractal::GoLimits&)> on_go = {},
                   std::function<void(std::string_view)> also = {})
      : also_(std::move(also)), loop_(out_, seams(std::move(engine), std::move(on_go))) {
    send("setoption name Hash value 64");
  }

  bool send(std::string_view line) { return loop_.execute(line); }
  Protocol& loop() { return loop_; }
  fractal::Engine& engine() { return loop_.engine(); }

  std::vector<std::string> lines() {
    std::lock_guard<std::mutex> hold(m_);
    return lines_;
  }
  std::size_t count(std::string_view prefix) {
    std::lock_guard<std::mutex> hold(m_);
    std::size_t n = 0;
    for (const std::string& l : lines_) {
      if (starts_with(l, prefix)) ++n;
    }
    return n;
  }
  std::size_t end_marks() {
    std::lock_guard<std::mutex> hold(m_);
    std::size_t n = 0;
    for (const std::string& l : lines_) {
      if (starts_with(l, "bestmove") || l == "nobestmove") ++n;
    }
    return n;
  }
  /// Waits (at most kBound) until `n` lines starting with `prefix` have come.
  bool wait_count(std::string_view prefix, std::size_t n) {
    std::unique_lock<std::mutex> hold(m_);
    return cv_.wait_for(hold, kBound, [&]() {
      std::size_t k = 0;
      for (const std::string& l : lines_) {
        if (starts_with(l, prefix)) ++k;
      }
      return k >= n;
    });
  }
  /// Waits until `n` end marks have come (true), or until the engine has ended its go without
  /// them (false: not thinking and no search thread alive, so that no mark can come any more), at
  /// most kBound. So a missing end mark fails the case as soon as the search has ended.
  bool wait_ends(std::size_t n) {
    const auto until = std::chrono::steady_clock::now() + kBound;
    const auto marks = [&]() {
      std::size_t k = 0;
      for (const std::string& l : lines_) {
        if (starts_with(l, "bestmove") || l == "nobestmove") ++k;
      }
      return k;
    };
    while (std::chrono::steady_clock::now() < until) {
      {
        std::unique_lock<std::mutex> hold(m_);
        if (cv_.wait_for(hold, std::chrono::milliseconds(10), [&]() { return marks() >= n; })) return true;
      }
      if (!engine().thinking() && engine().live_threads() == 0) {
        std::lock_guard<std::mutex> hold(m_);
        return marks() >= n;
      }
    }
    return false;
  }
  /// Sends `stop`, then waits (at most kStopBound) for the engine to stop thinking, then for its
  /// go to end: whether it stopped in time and `n` end marks have come. A stop that is not obeyed
  /// fails the case within kStopBound: the engine is then stopped directly, so that the case ends.
  bool stop_and_wait(std::size_t n) {
    send("stop");
    const auto until = std::chrono::steady_clock::now() + kStopBound;
    while (engine().thinking() && std::chrono::steady_clock::now() < until) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const bool stopped = !engine().thinking();
    if (!stopped) engine().stop();
    loop_.wait();
    return stopped && end_marks() >= n;
  }
  /// The lines written since line `from`.
  std::vector<std::string> since(std::size_t from) {
    std::lock_guard<std::mutex> hold(m_);
    if (from >= lines_.size()) return {};
    return std::vector<std::string>(lines_.begin() + static_cast<std::ptrdiff_t>(from), lines_.end());
  }
  std::size_t size() {
    std::lock_guard<std::mutex> hold(m_);
    return lines_.size();
  }
  /// The raw stream: read only once no search runs (after wait()).
  std::string raw() const { return out_.str(); }

  /// One go to its end mark: sends it, stops it at once when `stop` (stop_and_wait), waits for
  /// the mark and for the engine; the lines it wrote. Fails the case (an empty result) if no mark
  /// comes.
  std::vector<std::string> go(std::string_view line, bool stop = false) {
    const std::size_t from = size();
    const std::size_t marks = end_marks();
    send(line);
    if (stop) {
      if (!stop_and_wait(marks + 1)) return {};
      return since(from);
    }
    if (!wait_ends(marks + 1)) {
      engine().stop();
      loop_.wait();
      return {};
    }
    loop_.wait();
    return since(from);
  }

 private:
  ProtocolSeams seams(fractal::EngineSeams engine, std::function<void(const fractal::GoLimits&)> on_go) {
    ProtocolSeams s;
    s.engine = std::move(engine);
    s.on_go = std::move(on_go);
    s.on_line = [this](std::string_view l) {
      {
        std::lock_guard<std::mutex> hold(m_);
        lines_.emplace_back(l);
      }
      cv_.notify_all();
      if (also_) also_(l);
    };
    return s;
  }

  std::mutex m_;
  std::condition_variable cv_;
  std::vector<std::string> lines_;
  std::ostringstream out_;
  std::function<void(std::string_view)> also_;
  Protocol loop_;  // last: destroyed first, while what it writes to still exists
};

fractal::EngineSeams throwing_clock(std::atomic<int>& reads) {
  fractal::EngineSeams s;
  s.clock_us = [&reads]() -> std::int64_t {
    reads.fetch_add(1);
    throw std::runtime_error("the clock was read");
  };
  return s;
}

/// A clock seam that never moves: every read gives 0, so that an info line's time and nps are the
/// same on every run, however loaded the machine (a case that compares such lines whole uses it).
fractal::EngineSeams still_clock() {
  fractal::EngineSeams s;
  s.clock_us = []() -> std::int64_t { return 0; };
  return s;
}

/// Runs the loop on `in` to its end (Protocol::run) on a thread of its own, at most `bound`: its
/// exit status, or nothing when it had not returned by then. In that case the engine is stopped
/// directly so that the run ends and the case fails rather than hangs. The test's thread calls only
/// Engine::stop meanwhile (safe from any thread); the loop is the reader's again after the join.
std::optional<int> run_within(Session& s, std::istream& in, std::chrono::seconds bound) {
  std::promise<int> status;
  std::future<int> done = status.get_future();
  std::thread reader([&s, &in, &status]() { status.set_value(s.loop().run(in)); });
  const bool in_time = done.wait_for(bound) == std::future_status::ready;
  if (!in_time) s.engine().stop();
  reader.join();
  const int code = done.get();
  if (!in_time) return std::nullopt;
  return code;
}

std::string joined(const std::vector<std::string>& lines) {
  std::string s;
  for (const std::string& l : lines) s += l + "\n";
  return s;
}

}  // namespace

// ==== 1. The handshake =========================================================================

TEST(protocol_handshake) {
  const Watchdog dog("protocol_handshake");
  Session s;
  const std::size_t from = s.size();
  s.send("5duci");
  const std::vector<std::string> got = s.since(from);
  const std::vector<std::string> want = {
      std::string("id name ") + fractal::engine_version(),
      "id author Silicon Spider",
      "option name Threads type spin default 1 min 1 max 256",
      "option name Hash type spin default 256 min 64 max 65536",
      "option name EvalFile type string default <empty>",
      "option name MoveOverhead type spin default 30 min 0 max 5000",
      "option name Nodestime type spin default 0 min 0 max 1000000",
      "5duciok",
  };
  CHECK_EQ(joined(got), joined(want));
  CHECK(starts_with(fractal::engine_version(), "Fractal "));
  CHECK(std::string_view(fractal::engine_version()).size() > std::string_view("Fractal ").size());
  REQUIRE_EQ(got.size(), std::size_t{8});
  std::printf("  `5duci`: %zu lines as written, `%s` first and `5duciok` last\n", got.size(), got.front().c_str());
}

// ==== 2. isready ===============================================================================

TEST(protocol_isready) {
  const Watchdog dog("protocol_isready");
  Session s;
  CHECK_EQ(s.engine().table_entries(), std::size_t{0});
  s.send("isready");
  CHECK_EQ(s.count("readyok"), std::size_t{1});
  CHECK_EQ(s.count("info string"), std::size_t{0});
  const std::size_t built = s.engine().table_entries();
  CHECK(built > 0);  // isready built the table (Engine::prepare)
  // While thinking: at once, and the search goes on.
  s.send("position " + args_of("Very Small"));
  s.send("go infinite");
  REQUIRE(s.wait_count("info depth", 1));
  s.send("isready");
  REQUIRE_EQ(s.count("readyok"), std::size_t{2});  // written before execute() returned
  CHECK(s.engine().thinking());
  CHECK_EQ(s.end_marks(), std::size_t{0});
  CHECK(s.stop_and_wait(1));
  CHECK_EQ(s.count("readyok"), std::size_t{2});
  CHECK_EQ(s.count("bestmove"), std::size_t{1});
  CHECK_EQ(s.count("info string"), std::size_t{0});
  // The memory note: 8 threads' reserves do not fit in 64 MiB; it comes before readyok.
  s.send("setoption name Threads value 8");
  const std::size_t from = s.size();
  s.send("isready");
  const std::vector<std::string> noted = s.since(from);
  REQUIRE_EQ(noted.size(), std::size_t{2});
  CHECK(s.engine().memory_note().has_value());
  CHECK_EQ(noted[0], "info string " + s.engine().memory_note().value_or(""));
  CHECK_EQ(noted[1], std::string("readyok"));
  std::printf("  readyok idle (the table built: %zu entries) and while thinking (no end mark before stop); 1 bestmove;"
              " the memory note before readyok at 8 threads\n",
              built);
}

// ==== 3. setoption =============================================================================

TEST(protocol_setoption) {
  const Watchdog dog("protocol_setoption");
  Session s;
  s.send("setoption name threads value 2");
  s.send("setoption name HASH value 128");
  s.send("setoption name moveoverhead value 7");
  s.send("setoption name NodesTime value 5");
  CHECK_EQ(s.engine().threads(), 2);
  CHECK_EQ(s.engine().hash_mib(), 128);
  CHECK_EQ(s.engine().move_overhead(), 7);
  CHECK_EQ(s.engine().nodestime(), 5);
  CHECK_EQ(s.count("info string"), std::size_t{0});
  int refused = 0;
  const char* bad[] = {
      "setoption name Threads value 0",          // out of range
      "setoption name Hash value 63",            // out of range
      "setoption name Nodestime value lots",     // not an integer
      "setoption name Ponder value true",        // unknown
      "setoption name Move Overhead value 3",    // two words: unknown
      "setoption name",                          // no name
      "setoption value 3",                       // no `name`
      "setoption name Hash",                     // no value: empty, not an integer
      "setoption name EvalFile value /no such/directory/x.fnet",  // a path with spaces, unreadable
  };
  for (const char* line : bad) {
    const std::size_t before = s.count("info string");
    s.send(line);
    CHECK_EQ(s.count("info string"), before + 1);
    if (s.count("info string") == before + 1) ++refused;
  }
  CHECK_EQ(s.engine().threads(), 2);
  CHECK_EQ(s.engine().hash_mib(), 128);
  CHECK_EQ(s.engine().nodestime(), 5);
  CHECK(s.engine().eval_file().empty());
  // The value keeps its spaces: the reason names the whole path.
  CHECK(s.lines().back().find("/no such/directory/x.fnet") != std::string::npos);
  // `<empty>` and no value at all are the empty value: EvalFile back to the bootstrap net.
  s.send("setoption name EvalFile value <empty>");
  s.send("setoption name EvalFile value");
  CHECK_EQ(s.count("info string"), static_cast<std::size_t>(refused));
  // Refused while thinking.
  s.send("setoption name Threads value 1");
  s.send("setoption name Nodestime value 0");
  s.send("position " + args_of("Very Small"));
  s.send("go infinite");
  s.send("setoption name Threads value 3");
  ++refused;
  CHECK_EQ(s.count("info string"), static_cast<std::size_t>(refused));
  CHECK(s.stop_and_wait(1));
  CHECK_EQ(s.engine().threads(), 1);
  CHECK_EQ(refused, 10);
  std::printf("  4 options set in mixed case; %d settings refused by an info string, nothing changed\n", refused);
}

// ==== 4. 5ducinewgame ==========================================================================

TEST(protocol_newgame) {
  const Watchdog dog("protocol_newgame");
  Session s;
  s.send("position " + args_of("Very Small"));
  REQUIRE(!s.go("go nodes 200").empty());
  const std::size_t filled = s.engine().eval_cache_occupied(0);
  CHECK(filled > 0);
  const std::size_t lines = s.size();
  s.send("5ducinewgame");
  CHECK_EQ(s.size(), lines);  // writes nothing
  CHECK_EQ(s.engine().eval_cache_occupied(0), std::size_t{0});
  s.send("go infinite");
  s.send("5ducinewgame");
  CHECK_EQ(s.count("info string"), std::size_t{1});
  CHECK(s.stop_and_wait(2));
  std::printf("  5ducinewgame emptied a cache of %zu entries and wrote nothing; refused while thinking (1 info string)\n",
              filled);
}

// ==== 5. position ==============================================================================

TEST(protocol_position) {
  const Watchdog dog("protocol_position");
  Session s;
  const std::string start = fractal::write_position(s.engine().position());
  CHECK_EQ(start, std::string("startpos"));
  s.send("position startpos moves (0T1)e2e3 submit (0T1)g8f6 submit");
  const std::string two = fractal::write_position(s.engine().position());
  CHECK_EQ(two, std::string("startpos moves (0T1)e2e3 submit (0T1)g8f6 submit"));
  // Text that does not read: an info string naming the token, the position unchanged.
  s.send("position startpos moves (0T1)e2e3 submit (0T1)e2e4 submit");
  CHECK_EQ(s.count("info string"), std::size_t{1});
  const std::string why = s.lines().back();
  CHECK(why.find("token 4") != std::string::npos);
  CHECK(why.find("unchanged") != std::string::npos);
  CHECK_EQ(fractal::write_position(s.engine().position()), two);
  s.send("position startpos frobnicate");
  CHECK_EQ(s.count("info string"), std::size_t{2});
  CHECK(s.lines().back().find("token 1") != std::string::npos);
  CHECK_EQ(fractal::write_position(s.engine().position()), two);
  // A missing start is startpos; a fen start reads.
  s.send("position");
  CHECK_EQ(fractal::write_position(s.engine().position()), start);
  s.send("position " + args_of("Very Small"));
  CHECK_EQ(fractal::write_position(s.engine().position()), args_of("Very Small"));
  // Refused while thinking, and the position unchanged.
  s.send("go infinite");
  s.send("position startpos");
  CHECK_EQ(s.count("info string"), std::size_t{3});
  CHECK(s.stop_and_wait(1));
  CHECK_EQ(fractal::write_position(s.engine().position()), args_of("Very Small"));
  CHECK_EQ(s.count("info string"), std::size_t{3});
  std::printf("  4 positions read; 3 refused by an info string (tokens 4 and 1 named; 1 while thinking), each unchanged\n");
}

// ==== 6. go's tokens ===========================================================================

TEST(protocol_go_tokens) {
  const Watchdog dog("protocol_go_tokens");
  std::vector<fractal::GoLimits> seen;
  Session s({}, [&seen](const fractal::GoLimits& l) { seen.push_back(l); });
  s.send("position " + args_of("Very Small"));
  const int w = t5d::index_of(t5d::Colour::White);
  const int b = t5d::index_of(t5d::Colour::Black);
  // Every token, with values that a ms, a turn and a node count can tell apart.
  REQUIRE(!s.go("go movetime 100000 depth 3 nodes 50 wtime 1001 btime 1002 winc 11 binc 12 wdelay 21 bdelay 22 "
                "wtldelay 31 btldelay 32 movestogo 40 ponder searchmoves (0T1)a1a2 infinite",
                true)
               .empty());
  REQUIRE_EQ(seen.size(), std::size_t{1});
  const fractal::GoLimits& l = seen.back();
  const auto& cw = l.clocks[static_cast<std::size_t>(w)];
  const auto& cb = l.clocks[static_cast<std::size_t>(b)];
  CHECK_EQ(l.movetime, std::optional<std::int64_t>(100000));
  CHECK_EQ(l.depth, std::optional<int>(3));
  CHECK_EQ(l.nodes, std::optional<std::uint64_t>(50));
  CHECK_EQ(cw.time, std::optional<std::int64_t>(1001));
  CHECK_EQ(cb.time, std::optional<std::int64_t>(1002));
  CHECK_EQ(cw.increment, std::int64_t{11});
  CHECK_EQ(cb.increment, std::int64_t{12});
  CHECK_EQ(cw.delay, std::int64_t{21});
  CHECK_EQ(cb.delay, std::int64_t{22});
  CHECK_EQ(cw.timeline_delay, std::int64_t{31});
  CHECK_EQ(cb.timeline_delay, std::int64_t{32});
  CHECK(l.infinite);
  CHECK_EQ(s.count("info string"), std::size_t{0});
  // A bare go: nothing set.
  REQUIRE(!s.go("go", true).empty());
  REQUIRE_EQ(seen.size(), std::size_t{2});
  CHECK(!seen.back().infinite && !seen.back().depth && !seen.back().nodes && !seen.back().movetime);
  CHECK(!seen.back().clocks[0].time && !seen.back().clocks[1].time);
  // Depth clamped into the search's range; negative clocks handed on (the time manager clamps).
  REQUIRE(!s.go("go depth 999 wtime -5", true).empty());
  CHECK_EQ(seen.back().depth, std::optional<int>(fractal::kMaxPly));
  CHECK_EQ(seen.back().clocks[static_cast<std::size_t>(w)].time, std::optional<std::int64_t>(-5));
  // Bad values: each reported, its token ignored, the go run all the same.
  REQUIRE(!s.go("go depth two nodes -1 movetime 12x wtime", true).empty());
  CHECK_EQ(s.count("info string"), std::size_t{4});
  CHECK(!seen.back().depth && !seen.back().nodes && !seen.back().movetime && !seen.back().clocks[0].time);
  // The token after a bad value is read as a token of its own: `depth nodes 9` gives nodes 9.
  REQUIRE(!s.go("go depth nodes 9", true).empty());
  CHECK_EQ(seen.back().nodes, std::optional<std::uint64_t>(9));
  CHECK_EQ(s.count("info string"), std::size_t{5});
  CHECK_EQ(seen.size(), std::size_t{5});
  CHECK_EQ(s.end_marks(), std::size_t{5});
  std::printf("  5 gos: 13 tokens read into the limits, 2 unknown and 1 move skipped, 5 bad values reported\n");
}

// ==== 7. Unknown commands and tokens ===========================================================

TEST(protocol_unknown) {
  const Watchdog dog("protocol_unknown");
  std::vector<fractal::GoLimits> seen;
  Session s({}, [&seen](const fractal::GoLimits& l) { seen.push_back(l); });
  const std::string before = fractal::write_position(s.engine().position());
  const std::size_t lines = s.size();
  int ignored = 0;
  for (const char* line : {"uci", "joho isready", "debug on", "Isready", "GO depth 1", "", "   \t  ",
                           "ponderhit", "register later"}) {
    CHECK(s.send(line));
    ++ignored;
  }
  CHECK_EQ(s.size(), lines);
  CHECK(seen.empty());
  CHECK(!s.engine().thinking());
  CHECK_EQ(fractal::write_position(s.engine().position()), before);
  // Unknown tokens of known commands are skipped.
  s.send("isready now please");
  CHECK_EQ(s.count("readyok"), std::size_t{1});
  s.send("position " + args_of("Very Small"));
  REQUIRE(!s.go("go fast depth 1 please").empty());
  REQUIRE_EQ(seen.size(), std::size_t{1});
  CHECK_EQ(seen.back().depth, std::optional<int>(1));
  CHECK_EQ(s.count("info string"), std::size_t{0});
  CHECK_EQ(ignored, 9);
  std::printf("  %d unknown or empty lines wrote nothing and changed nothing; 4 unknown tokens of known commands skipped\n",
              ignored);
}

// ==== 8. A go while thinking; stop =============================================================

TEST(protocol_go_while_thinking) {
  const Watchdog dog("protocol_go_while_thinking");
  Session s;
  s.send("position " + args_of("Very Small"));
  s.send("go infinite");
  s.send("go depth 1");
  CHECK_EQ(s.count("info string"), std::size_t{1});
  CHECK(s.lines().back().find("running") != std::string::npos);
  CHECK(s.stop_and_wait(1));
  CHECK_EQ(s.end_marks(), std::size_t{1});
  std::printf("  a go while thinking: 1 info string, and 1 end mark for the 2 gos\n");
}

// A refused go leaves the running search's bound as it was: a bounded search, then `go infinite`
// refused, then the end of input: the search is waited for, not stopped. The search's thread is
// held at its start (the engine's seam) until the refused go has been read, so that the first go is
// still running when the second comes.
TEST(protocol_refused_go_keeps_the_bound) {
  const Watchdog dog("protocol_refused_go_keeps_the_bound");
  std::atomic<bool> release{false};
  fractal::EngineSeams seams;
  seams.on_thread = [&release](int) {
    while (!release.load()) std::this_thread::yield();
  };
  Session s(seams);
  s.send("position " + args_of("Small"));
  s.send("go depth 4");
  s.send("go infinite");
  CHECK_EQ(s.count("info string"), std::size_t{1});
  release.store(true);
  s.loop().end_of_input();
  CHECK(!s.engine().thinking());
  const std::vector<std::string> all = s.lines();
  REQUIRE(all.size() >= 3);
  CHECK(starts_with(all.back(), "bestmove "));
  const auto last = read_info(all[all.size() - 2]);
  REQUIRE(last.has_value());
  CHECK_EQ(last->depth, 4);
  CHECK_EQ(s.end_marks(), std::size_t{1});
  std::printf("  `go depth 4`, then `go infinite` refused, then the end of input: waited for to depth %d, 1 end mark\n",
              last->depth);
}

TEST(protocol_stop) {
  const Watchdog dog("protocol_stop");
  Session s;
  const std::size_t lines = s.size();
  s.send("stop");
  s.send("stop");
  REQUIRE_EQ(s.size(), lines);
  s.send("position " + args_of("Very Small"));
  const std::vector<std::string> got = s.go("go infinite", true);
  REQUIRE(!got.empty());
  CHECK_EQ(s.end_marks(), std::size_t{1});
  CHECK(starts_with(got.back(), "bestmove"));
  std::printf("  stop idle: nothing written (2 sent); stop at once: `%s`\n", got.empty() ? "" : got.back().c_str());
}

// ==== 9. quit ==================================================================================

TEST(protocol_quit) {
  const Watchdog dog("protocol_quit");
  Session s;
  s.send("position " + args_of("Very Small"));
  s.send("go infinite");
  REQUIRE(s.wait_count("info depth", 1));
  CHECK(!s.send("quit"));
  CHECK(s.loop().quit());
  CHECK(!s.engine().thinking());
  const std::vector<std::string> all = s.lines();
  CHECK_EQ(all.back(), std::string("bye"));
  CHECK_EQ(s.end_marks(), std::size_t{0});
  // Nothing is read after quit.
  const std::size_t lines = s.size();
  CHECK(!s.send("isready"));
  CHECK_EQ(s.size(), lines);
  // quit idle.
  Session t;
  CHECK(!t.send("quit"));
  const std::vector<std::string> idle = t.lines();
  REQUIRE(!idle.empty());
  CHECK_EQ(idle.back(), std::string("bye"));
  std::printf("  quit while thinking: `bye` last, 0 end marks; quit idle: `bye`; a line after quit not read\n");
}

// ==== 10. The end of input =====================================================================

TEST(protocol_end_of_input_bounded) {
  const Watchdog dog("protocol_end_of_input_bounded");
  int runs = 0;
  Session s;  // one loop: it reads on after an end of input
  for (const char* go : {"go depth 2", "go nodes 150", "go movetime 50", "go wtime 100 btime 100"}) {
    const std::size_t from = s.size();
    std::istringstream in("position " + args_of("Very Small") + "\n" + go + "\n");
    CHECK_EQ(s.loop().run(in), 0);
    CHECK(!s.engine().thinking());
    const std::vector<std::string> all = s.since(from);
    REQUIRE(all.size() >= 2);
    CHECK(starts_with(all.back(), "bestmove"));
    CHECK_EQ(s.end_marks(), static_cast<std::size_t>(runs + 1));
    CHECK_EQ(s.count("bye"), std::size_t{0});
    if (std::string_view(go) == "go depth 2") {
      // Waited for, not stopped: the last iteration is depth 2's.
      const auto last = read_info(all[all.size() - 2]);
      REQUIRE(last.has_value());
      CHECK_EQ(last->depth, 2);
    }
    if (std::string_view(go) == "go nodes 150") {
      const auto last = read_info(all[all.size() - 2]);
      REQUIRE(last.has_value());
      CHECK_EQ(last->nodes, std::uint64_t{150});
    }
    ++runs;
  }
  CHECK_EQ(runs, 4);
  std::printf("  %d bounded gos at the end of input: each waited for (depth 2 reached, 150 nodes spent), 1 bestmove each\n",
              runs);
}

// The mover's clock bounds a search too (the loop's ruling): at the end of input a clocked go is
// waited for, not stopped. The engine's clock here is a counter that every read advances by one
// millisecond, so a clocked search ends after a fixed number of reads, the same on every run:
// the go through the end of input must spend exactly the nodes the same go spends when the test
// waits for it itself. Stopped at once, it would spend a handful.
TEST(protocol_end_of_input_clock) {
  const Watchdog dog("protocol_end_of_input_clock");
  std::atomic<std::int64_t> ticks{0};
  fractal::EngineSeams seams;
  seams.clock_us = [&ticks]() -> std::int64_t { return ticks.fetch_add(1000); };
  Session s(seams);
  s.send("setoption name MoveOverhead value 0");
  const std::string position = "position " + args_of("Very Small");
  const char* const go = "go wtime 25000 btime 25000";
  s.send("5ducinewgame");
  s.send(position);
  const std::vector<std::string> waited = s.go(go);
  REQUIRE(waited.size() >= 2);
  const auto a = read_info(waited[waited.size() - 2]);
  REQUIRE(a.has_value());
  const std::size_t from = s.size();
  std::istringstream in("5ducinewgame\n" + position + "\n" + go + "\n");
  CHECK_EQ(s.loop().run(in), 0);
  const std::vector<std::string> piped = s.since(from);
  REQUIRE(piped.size() >= 2);
  CHECK(starts_with(piped.back(), "bestmove "));
  const auto b = read_info(piped[piped.size() - 2]);
  REQUIRE(b.has_value());
  CHECK_EQ(b->nodes, a->nodes);
  CHECK_EQ(piped.back(), waited.back());
  CHECK(a->nodes >= 50);
  std::printf("  `%s` at the end of input: %llu nodes, as when waited for (%llu); not stopped\n", go,
              static_cast<unsigned long long>(b->nodes), static_cast<unsigned long long>(a->nodes));
}

TEST(protocol_end_of_input_unbounded) {
  const Watchdog dog("protocol_end_of_input_unbounded");
  int runs = 0;
  // Unbounded: stopped. `btime` alone does not bound White's search; `infinite depth 1` waits for
  // stop after its depth.
  Session s;  // one loop: it reads on after an end of input
  for (const char* go : {"go", "go infinite", "go btime 100", "go infinite depth 1"}) {
    std::istringstream in("position " + args_of("Very Small") + "\r\n" + go);  // no newline at the end
    // Stopped at once, so the run returns at once: one that is not stopped fails here.
    CHECK_EQ(run_within(s, in, kStopBound), std::optional<int>(0));
    CHECK(!s.engine().thinking());
    CHECK_EQ(s.end_marks(), static_cast<std::size_t>(runs + 1));
    CHECK(starts_with(s.lines().back(), "bestmove"));
    ++runs;
  }
  CHECK_EQ(runs, 4);
  std::printf("  %d unbounded gos at the end of input: each stopped, 1 bestmove each\n", runs);
}

// ==== 11. CR LF ================================================================================

TEST(protocol_crlf) {
  const Watchdog dog("protocol_crlf");
  Session s;
  s.send("isready\r\n");
  CHECK_EQ(s.count("readyok"), std::size_t{1});
  s.send("setoption name Hash value 96\r");
  CHECK_EQ(s.engine().hash_mib(), 96);
  s.send("position startpos moves (0T1)e2e3 submit\r");
  CHECK_EQ(fractal::write_position(s.engine().position()), std::string("startpos moves (0T1)e2e3 submit"));
  std::istringstream in("isready\r\nposition " + args_of("Very Small") + "\r\ngo depth 1\r\nquit\r\n");
  CHECK_EQ(s.loop().run(in), 0);
  CHECK_EQ(s.count("readyok"), std::size_t{2});
  CHECK_EQ(s.count("bye"), std::size_t{1});
  CHECK_EQ(s.count("info string"), std::size_t{0});
  std::printf("  CR LF lines: 2 readyok, Hash 96 (not \"96\\r\"), a position and a go read, bye; no info string\n");
}

// ==== 12. Determinism (NE4) ====================================================================

namespace {

std::vector<std::string> scripted(const std::vector<std::string>& script, std::atomic<int>& reads) {
  Session s(throwing_clock(reads));
  for (const std::string& line : script) {
    if (starts_with(line, "go")) {
      if (s.go(line).empty()) return {"no end mark"};
    } else {
      s.send(line);
    }
  }
  return s.lines();
}

}  // namespace

TEST(protocol_determinism_nodes) {
  const Watchdog dog("protocol_determinism_nodes");
  const std::vector<std::string> script = {
      "position " + args_of("Small"), "go nodes 300", "position startpos", "go nodes 200",
      "position startpos moves (0T1)e2e3 submit", "go nodes 250 depth 4",
  };
  std::atomic<int> reads{0};
  const std::vector<std::string> a = scripted(script, reads);
  const std::vector<std::string> b = scripted(script, reads);
  CHECK_EQ(joined(a), joined(b));
  CHECK_EQ(reads.load(), 0);
  std::size_t infos = 0;
  for (const std::string& l : a) {
    if (starts_with(l, "info depth")) ++infos;
    CHECK(l.find(" time ") == std::string::npos && l.find(" nps ") == std::string::npos);
  }
  std::size_t marks = 0;
  for (const std::string& l : a) {
    if (starts_with(l, "bestmove")) ++marks;
  }
  CHECK_EQ(marks, std::size_t{3});
  CHECK(infos >= 6);
  std::printf("  2 runs of 3 node-limited gos: %zu lines each, byte for byte; no time or nps; the clock read %d times\n",
              a.size(), reads.load());
}

TEST(protocol_determinism_nodestime) {
  const Watchdog dog("protocol_determinism_nodestime");
  // Nodestime 2: a millisecond is 2 nodes. With 500 ms on the clock and no overhead, the hard
  // limit is 100 ms (main / 5), 200 nodes; the soft limit 12 ms, 24 nodes.
  const std::vector<std::string> script = {
      "setoption name Nodestime value 2", "setoption name MoveOverhead value 0",
      "position " + args_of("Small"), "go wtime 500 btime 500",
      "position startpos", "go wtime 400 btime 9000 winc 20 binc 20 wdelay 10 wtldelay 5",
  };
  std::atomic<int> reads{0};
  const std::vector<std::string> a = scripted(script, reads);
  const std::vector<std::string> b = scripted(script, reads);
  CHECK_EQ(joined(a), joined(b));
  CHECK_EQ(reads.load(), 0);
  std::size_t timed = 0;
  for (const std::string& l : a) {
    if (!starts_with(l, "info depth")) continue;
    const auto r = read_info(l);
    REQUIRE(r.has_value());
    REQUIRE(r->time.has_value());
    CHECK_EQ(*r->time, static_cast<std::int64_t>(r->nodes / 2));  // nodes / n
    ++timed;
  }
  CHECK(timed >= 2);
  CHECK_EQ(std::count_if(a.begin(), a.end(), [](const std::string& l) { return starts_with(l, "bestmove"); }), 2);
  std::printf("  2 runs of 2 clocked gos under Nodestime 2: %zu lines each, byte for byte; %zu info lines timed nodes / 2;"
              " the clock read %d times\n",
              a.size(), timed, reads.load());
}

// ==== 13. Info lines and their pv ==============================================================

TEST(protocol_info_lines_and_pv) {
  const Watchdog dog("protocol_info_lines_and_pv");
  std::size_t lines = 0;
  std::size_t pvs = 0;
  std::size_t pv_turns = 0;
  std::size_t bests = 0;
  const std::vector<std::pair<std::string, std::string>> cases = {
      {args_of("Very Small"), "go depth 3"},
      {args_of("Very Small - Open"), "go nodes 300"},
      {args_of("Small"), "go nodes 300"},
      {"startpos moves (0T1)e2e3 submit (0T1)g8f6 submit", "go nodes 300"},
      {args_of("Very Small"), "go movetime 30"},
  };
  Session s;
  for (const auto& [position, go] : cases) {
    s.send("position " + position);
    const t5d::GameState root = s.engine().position().turn_start;
    const std::vector<std::string> got = s.go(go);
    REQUIRE(!got.empty());
    for (const std::string& l : got) {
      if (starts_with(l, "bestmove")) {
        const auto turn = read_bestmove(root, l);
        REQUIRE(turn.has_value());
        CHECK(legal_turn(root, *turn));
        ++bests;
        continue;
      }
      const auto r = read_info(l);
      CHECK(r.has_value());
      if (!r) {
        std::printf("  not read: %s\n", l.c_str());
        continue;
      }
      ++lines;
      CHECK(r->score_kind == "cp" || r->score_kind.empty());
      if (r->pv.empty()) continue;
      const auto turns = replay_pv(root, r->pv);
      CHECK(turns.has_value());
      if (turns) pv_turns += *turns;
      ++pvs;
    }
    // The last info line comes just before the end mark.
    CHECK(read_info(got[got.size() - 2]).has_value());
  }
  CHECK_EQ(bests, cases.size());
  CHECK(lines >= 10);
  CHECK(pvs >= 10);
  std::printf("  %zu gos: %zu info lines read by the grammar, %zu pvs replayed legally (%zu turns), %zu bestmoves legal\n",
              cases.size(), lines, pvs, pv_turns, bests);
}

// ==== 14. Mate scores ==========================================================================

TEST(protocol_mate_scores) {
  const Watchdog dog("protocol_mate_scores");
  // Mate in one: `score mate 1`, and the bestmove mates. The engine's answer is the root's mate check's (search.hpp): a lower
  // bound, since no other turn was searched, and no node. (Its two info lines are compared whole: a clock that never moves.)
  Session by_check(still_clock());
  by_check.send("position " + args_of_state(mate_in_one()));
  const std::vector<std::string> checked = by_check.go("go depth 3");
  REQUIRE_EQ(checked.size(), std::size_t{3});
  CHECK_EQ(checked[0], checked[1]);
  const auto first = read_info(checked[1]);
  REQUIRE(first.has_value());
  CHECK_EQ(first->depth, 1);
  CHECK_EQ(first->score_kind, std::string("mate"));
  CHECK_EQ(first->score, std::int64_t{1});
  CHECK_EQ(first->bound, std::string("lowerbound"));
  CHECK_EQ(first->nodes, std::uint64_t{0});
  const auto mating = read_bestmove(by_check.engine().position().turn_start, checked.back());
  REQUIRE(mating.has_value());
  CHECK(legal_turn(by_check.engine().position().turn_start, *mating));
  // With the check off the root's own search finds it, exact.
  fractal::EngineSeams off;
  off.search_options = [](fractal::SearchOptions& o) { o.root_mate_check = false; };
  Session s(off);
  s.send("position " + args_of_state(mate_in_one()));
  REQUIRE_EQ(s.count("info string"), std::size_t{0});
  const t5d::GameState root = s.engine().position().turn_start;
  const std::vector<std::string> got = s.go("go depth 3");
  REQUIRE(got.size() >= 2);
  const auto last = read_info(got[got.size() - 2]);
  REQUIRE(last.has_value());
  CHECK_EQ(last->score_kind, std::string("mate"));
  CHECK_EQ(last->score, std::int64_t{1});
  CHECK(last->bound.empty());
  const auto turn = read_bestmove(root, got.back());
  REQUIRE(turn.has_value());
  t5d::GameState after(root);
  CHECK(legal_turn(root, *turn, &after));
  // Mated root: `score mate 0`, then nobestmove. Its two info lines are compared whole, time and
  // nps among them, so its clock never moves.
  Session m(still_clock());
  m.send("position " + args_of_state(fractal_test::hand_built_checkmate()));
  REQUIRE_EQ(m.count("info string"), std::size_t{0});
  // The iteration's line, the line before the end mark, the end mark.
  const std::vector<std::string> mated = m.go("go depth 2");
  REQUIRE_EQ(mated.size(), std::size_t{3});
  CHECK_EQ(mated[0], mated[1]);
  const auto zero = read_info(mated[1]);
  REQUIRE(zero.has_value());
  CHECK_EQ(zero->score_kind, std::string("mate"));
  CHECK_EQ(zero->score, std::int64_t{0});
  CHECK(mated[1].find("score mate 0 ") != std::string::npos);
  CHECK_EQ(mated[2], std::string("nobestmove"));
  // Stalemated root: `score cp 0`, then nobestmove.
  Session t;
  t.send("position " + args_of_state(fractal_test::hand_built_stalemate()));
  const std::vector<std::string> stale = t.go("go depth 2");
  REQUIRE_EQ(stale.size(), std::size_t{3});
  CHECK(stale[1].find("score cp 0 ") != std::string::npos);
  CHECK(read_info(stale[1]).has_value() && read_info(stale[1])->bound.empty());
  CHECK_EQ(stale[2], std::string("nobestmove"));
  std::printf("  mate in one: `%s` by the check, `%s` by the search, and `%s`; mated: `%s`; stalemated: `%s`, nobestmove after each\n",
              checked[1].substr(0, 45).c_str(), got[got.size() - 2].substr(0, 26).c_str(), got.back().c_str(), mated[1].c_str(), stale[1].c_str());
}

// ==== 15. The mid-turn answer ==================================================================

TEST(protocol_mid_turn) {
  const Watchdog dog("protocol_mid_turn");
  Session s;
  s.send("position startpos moves (0T1)e2e3");
  CHECK_EQ(s.count("info string"), std::size_t{0});
  const std::vector<std::string> got = s.go("go depth 2");
  REQUIRE_EQ(got.size(), std::size_t{2});
  CHECK(starts_with(got[0], "info string "));
  CHECK(got[0].find("middle of a turn") != std::string::npos);
  CHECK_EQ(got[1], std::string("nobestmove"));
  // Under infinite: nothing until stop.
  s.send("go infinite");
  CHECK(reaches(s.engine(), fractal::Engine::State::WaitingForStop));
  CHECK_EQ(s.end_marks(), std::size_t{1});
  CHECK(s.stop_and_wait(2));
  CHECK_EQ(s.count("info string"), std::size_t{2});
  CHECK_EQ(s.count("info depth"), std::size_t{0});
  std::printf("  mid-turn: `%s` then nobestmove; under infinite only after stop (2 marks, no info depth)\n",
              got[0].substr(0, 60).c_str());
}

// ==== 16. A scripted game ======================================================================

TEST(protocol_scripted_game) {
  const Watchdog dog("protocol_scripted_game");
  Session s;
  s.send("5ducinewgame");
  std::string moves;
  int turns = 0;
  for (; turns < 20; ++turns) {
    const std::string position = "position startpos" + (moves.empty() ? std::string() : " moves" + moves);
    s.send(position);
    REQUIRE_EQ(s.count("info string"), std::size_t{0});
    const t5d::GameState root = s.engine().position().turn_start;
    const std::vector<std::string> got = s.go("go nodes 60");
    REQUIRE(!got.empty());
    REQUIRE(starts_with(got.back(), "bestmove "));
    const auto turn = read_bestmove(root, got.back());
    REQUIRE(turn.has_value());
    REQUIRE(legal_turn(root, *turn));
    moves += " " + got.back().substr(std::string_view("bestmove ").size()) + " submit";
  }
  // The game read back whole: twenty turns.
  s.send("position startpos moves" + moves);
  CHECK_EQ(s.count("info string"), std::size_t{0});
  CHECK_EQ(s.engine().position().turns.size(), std::size_t{20});
  CHECK(s.engine().position().partial.empty());
  CHECK_EQ(turns, 20);
  std::printf("  %d turns against itself through the text alone, each bestmove legal and fed back; %zu characters of moves\n",
              turns, moves.size());
}

// ==== 17. A go right after a bestmove ==========================================================

TEST(protocol_go_after_bestmove) {
  const Watchdog dog("protocol_go_after_bestmove");
  // When a bestmove is written, the line seam holds the end sink (and the output lock) until the
  // reader's next call is waiting for the search's thread, so that every next call lands in the
  // window between the end of thinking and the end of the sink.
  std::atomic<int> windows{0};
  std::atomic<fractal::Engine*> engine{nullptr};
  Session s({}, {}, [&](std::string_view l) {
    if (!starts_with(l, "bestmove")) return;
    fractal::Engine* e = engine.load();
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (e != nullptr && e->callers_waiting() == 0 && std::chrono::steady_clock::now() < until) std::this_thread::yield();
    if (e != nullptr && e->callers_waiting() > 0) windows.fetch_add(1);
  });
  engine.store(&s.engine());
  const std::string position = "position " + args_of("Very Small");
  s.send(position);
  int gos = 0;
  for (int i = 0; i < 200; ++i) {
    // Half the time the position comes first (it waits, then the go starts at once); half the
    // time the go alone, which waits itself.
    if (i % 2 == 1) s.send(position);
    s.send("go nodes 20");
    ++gos;
    REQUIRE(s.wait_ends(static_cast<std::size_t>(gos)));
  }
  s.loop().wait();
  CHECK_EQ(s.end_marks(), std::size_t{200});
  CHECK_EQ(s.count("bestmove"), std::size_t{200});
  CHECK_EQ(s.count("info string"), std::size_t{0});
  // Every call after a bestmove landed in the window: a position or a go after the first 199, the
  // reader's wait() after the last.
  CHECK_EQ(windows.load(), 200);
  std::printf("  %d gos, each sent as soon as the last bestmove was written: 0 refused, %d landed while the end sink ran\n",
              gos, windows.load());
}

// ==== 18. The score's text =====================================================================

TEST(protocol_score_text) {
  const Watchdog dog("protocol_score_text");
  using fractal::Bound;
  using fractal::SearchResult;
  const int c = fractal::kScoreClamp;
  struct Case {
    SearchResult r;
    const char* want;
  };
  const Case cases[] = {
      {{37, Bound::Exact, true}, "cp 37"},
      {{37, Bound::Exact, false}, "cp 37"},
      {{-12, Bound::Lower, false}, "cp -12 lowerbound"},
      {{5, Bound::Upper, true}, "cp 5 upperbound"},
      {{5, Bound::None, false}, ""},
      {{0, Bound::Exact, true}, "cp 0"},
      {{fractal::mating_at(1), Bound::Exact, true}, "mate 1"},
      {{fractal::mating_at(3), Bound::Lower, true}, "mate 3 lowerbound"},
      {{fractal::mated_at(0), Bound::Exact, true}, "mate 0"},
      {{fractal::mated_at(4), Bound::Upper, true}, "mate -4 upperbound"},
      {{fractal::mated_at(2), Bound::Exact, true}, "mate -2"},
      // Not proven wins or losses: never a mate, clamped to the evaluation's range.
      {{fractal::mating_at(1), Bound::Exact, false}, "cp 32000"},
      {{fractal::mating_at(5), Bound::Upper, true}, "cp 32000 upperbound"},
      {{fractal::mated_at(3), Bound::Lower, true}, "cp -32000 lowerbound"},
      {{fractal::mated_at(3), Bound::Exact, false}, "cp -32000"},
      {{c, Bound::Exact, true}, "cp 32000"},
      {{fractal::kInfinity, Bound::Lower, false}, "cp 32000 lowerbound"},
  };
  int compared = 0;
  for (const Case& k : cases) {
    CHECK_EQ(fractal::score_text(k.r), std::string(k.want));
    ++compared;
  }
  // The info line's fields in order; the score left out for bound NONE.
  CHECK_EQ(fractal::info_text(2, {9, Bound::Exact, true}, 40, std::nullopt, 0, {}), std::string("info depth 2 score cp 9 nodes 40"));
  CHECK_EQ(fractal::info_text(0, {9, Bound::None, false}, 1, std::optional<std::int64_t>(3), 333, {}),
           std::string("info depth 0 nodes 1 nps 333 time 3"));
  compared += 2;
  CHECK_EQ(compared, 19);
  std::printf("  %d results' texts as written: 5 mates proven, 5 mate-range values not printed as mates, 1 bound NONE\n",
              compared);
}

// ==== 19. The program's two forms ==============================================================

TEST(protocol_run_main) {
  const Watchdog dog("protocol_run_main");
  // Arguments: one command line (the words joined by spaces), then the end of input; the input
  // stream is never read (it would write `bye`).
  std::istringstream unused("quit\n");
  std::ostringstream a;
  const std::vector<std::string_view> args = {"setoption", "name", "Hash", "value", "63"};
  CHECK_EQ(fractal::run_main(args, unused, a), 0);
  const std::string refused = a.str();
  CHECK(starts_with(refused, "info string "));
  CHECK(refused.find("63") != std::string::npos);
  CHECK_EQ(std::count(refused.begin(), refused.end(), '\n'), std::ptrdiff_t{1});
  std::ostringstream h;
  const std::vector<std::string_view> handshake = {"5duci"};
  CHECK_EQ(fractal::run_main(handshake, unused, h), 0);
  CHECK(h.str().find("\n5duciok\n") != std::string::npos);
  CHECK(h.str().find("bye") == std::string::npos);
  // No arguments: the input until quit.
  std::ostringstream b;
  std::istringstream in("setoption name Hash value 64\nposition " + args_of("Very Small") + "\ngo depth 1\nisready\nquit\nisready\n");
  CHECK_EQ(fractal::run_main({}, in, b), 0);
  const std::string out = b.str();
  CHECK(out.size() >= 4 && out.substr(out.size() - 4) == "bye\n");
  // One readyok: the isready after quit is never read.
  std::size_t ready = 0;
  for (std::size_t at = out.find("readyok"); at != std::string::npos; at = out.find("readyok", at + 1)) ++ready;
  CHECK_EQ(ready, std::size_t{1});
  std::printf("  arguments: one command line run (a refusal, the handshake), input unread; standard input: read to quit,"
              " `bye` last, 1 readyok\n");
}

// ==== 20. Whole lines ==========================================================================

TEST(protocol_whole_lines) {
  const Watchdog dog("protocol_whole_lines");
  Session s;
  s.send("position " + args_of("Small"));
  s.send("go nodes 400");
  int sent = 0;
  for (; sent < 60; ++sent) s.send("isready");
  CHECK(s.wait_ends(1));
  s.loop().wait();
  // The raw stream, read once no search runs: every line whole, each one of the known forms.
  const std::string raw = s.raw();
  std::size_t ready = 0;
  std::size_t infos = 0;
  std::size_t other = 0;
  std::size_t at = 0;
  while (at < raw.size()) {
    const std::size_t nl = raw.find('\n', at);
    REQUIRE(nl != std::string::npos);
    const std::string l = raw.substr(at, nl - at);
    at = nl + 1;
    if (l == "readyok") {
      ++ready;
    } else if (read_info(l)) {
      ++infos;
    } else if (!starts_with(l, "bestmove ")) {
      ++other;
      std::printf("  not a whole line of a known form: %s\n", l.c_str());
    }
  }
  CHECK_EQ(ready, static_cast<std::size_t>(sent));
  CHECK_EQ(other, std::size_t{0});
  CHECK(infos >= 2);
  CHECK_EQ(s.lines().size(), static_cast<std::size_t>(std::count(raw.begin(), raw.end(), '\n')));
  std::printf("  %d isready sent during a search: %zu readyok and %zu info lines, all whole, nothing else\n", sent,
              ready, infos);
}

// ==== 21. bench ================================================================================

namespace {

// The lines of a bench run: its `bench ...` lines, in order.
std::vector<std::string> bench_lines(const std::vector<std::string>& lines) {
  std::vector<std::string> out;
  for (const std::string& l : lines) {
    if (starts_with(l, "bench ")) out.push_back(l);
  }
  return out;
}

// The number after `word` in a line's tokens, or nothing.
std::optional<std::uint64_t> after_word(const std::string& line, std::string_view word) {
  const std::vector<std::string> t = tokens_of(line);
  for (std::size_t i = 0; i + 1 < t.size(); ++i) {
    if (t[i] == word) return number<std::uint64_t>(t[i + 1]);
  }
  return std::nullopt;
}

}  // namespace

TEST(protocol_bench) {
  const Watchdog dog("protocol_bench");
  const std::size_t positions = fractal::bench_positions().size();
  REQUIRE_EQ(positions, std::size_t{24});
  // On a loop whose engine clock throws if read: the clock is never read. (Below, the same text
  // again from the command-line form.)
  std::atomic<int> reads{0};
  Session s(throwing_clock(reads));
  s.send("bench depth 2 nodes 40");
  const std::vector<std::string> a = bench_lines(s.lines());
  CHECK_EQ(reads.load(), 0);
  CHECK_EQ(s.count("info string"), std::size_t{0});
  CHECK_EQ(s.loop().exit_status(), 0);
  REQUIRE_EQ(a.size(), positions + 2);
  // Each position's line: its index, nodes within the limit, depth within the limit; the total.
  std::uint64_t total = 0;
  for (std::size_t i = 0; i < positions; ++i) {
    CHECK(starts_with(a[i], "bench position " + std::to_string(i + 1) + " nodes "));
    const auto n = after_word(a[i], "nodes");
    const auto d = after_word(a[i], "depth");
    REQUIRE(n.has_value() && d.has_value());
    CHECK(*n >= 1 && *n <= 40);
    CHECK(*d <= 2);
    CHECK(a[i].find(" name " + std::string(fractal::bench_positions()[i].name)) != std::string::npos);
    total += *n;
  }
  CHECK_EQ(a[positions], "bench nodes " + std::to_string(total));
  REQUIRE(starts_with(a[positions + 1], "bench signature "));
  const auto signature = after_word(a[positions + 1], "signature");
  REQUIRE(signature.has_value());
  // The bench ran on an engine of its own: the loop's engine built nothing and kept its position.
  CHECK_EQ(s.engine().table_entries(), std::size_t{0});
  CHECK(s.engine().position().start.startpos() && s.engine().position().turns.empty());
  // Its numbers are the engine's own: the loop's engine, one thread and the same Hash, a fresh
  // game, the same limits on position 2 (startpos) give the same nodes and the same turn.
  s.send("5ducinewgame");
  s.send("position " + std::string(fractal::bench_positions()[1].arguments));
  const std::vector<std::string> go = s.go("go depth 2 nodes 40");
  REQUIRE(go.size() >= 2);
  const auto last = read_info(go[go.size() - 2]);
  REQUIRE(last.has_value());
  const std::uint64_t bench_nodes = after_word(a[1], "nodes").value_or(0);
  CHECK_EQ(last->nodes, bench_nodes);
  CHECK(a[1].find(" " + go.back() + " name ") != std::string::npos);
  // The command-line form with --expect: the signature exits 0; another number exits 1 and names
  // both.
  std::istringstream unused;
  const std::string sig = std::to_string(*signature);
  const std::string other = std::to_string(*signature + 1);
  std::ostringstream right;
  const std::vector<std::string_view> args_right = {"bench", "depth", "2", "nodes", "40", "--expect", sig};
  CHECK_EQ(fractal::run_main(args_right, unused, right), 0);
  // The same text as the first run, then the expect line.
  CHECK_EQ(right.str(), joined(a) + "bench expect " + sig + " ok\n");
  std::ostringstream wrong;
  const std::vector<std::string_view> args_wrong = {"bench", "depth", "2", "nodes", "40", "--expect", other};
  CHECK_EQ(fractal::run_main(args_wrong, unused, wrong), 1);
  CHECK(wrong.str().find("\nbench expect " + other + " differs from the signature " + sig + "\n") != std::string::npos);
  std::printf("  bench depth 2 nodes 40 in a loop and on the command line: %zu lines each, byte for byte, the clock"
              " read %d times; total %llu,"
              " signature %s; position 2 as the loop's own go; --expect: 0 on it, 1 on %s\n",
              a.size(), reads.load(), static_cast<unsigned long long>(total), sig.c_str(), other.c_str());
}

TEST(protocol_bench_refusals) {
  const Watchdog dog("protocol_bench_refusals");
  // Strict arguments: each refused with an info string, nothing searched, the exit status 1.
  const char* const bad[] = {"bench nodes 0", "bench nodes x", "bench depth 0", "bench depth 1000",
                             "bench --expect", "bench --expect -3", "bench fast 1"};
  int refused = 0;
  for (const char* line : bad) {
    std::ostringstream out;
    Protocol p(out);
    p.execute(line);
    const std::string text = out.str();
    CHECK(starts_with(text, "info string bench: "));
    CHECK_EQ(std::count(text.begin(), text.end(), '\n'), std::ptrdiff_t{1});
    CHECK(text.find("bench position") == std::string::npos);
    CHECK_EQ(p.exit_status(), 1);
    if (p.exit_status() == 1) ++refused;
  }
  // While a search runs: refused, and the running search unharmed.
  Session s;
  s.send("go infinite");
  s.send("bench nodes 10");
  CHECK_EQ(s.count("info string bench: refused while a search runs"), std::size_t{1});
  CHECK_EQ(s.loop().exit_status(), 0);  // no check was asked for
  // With `--expect`, a refusal fails the check asked for: the exit status 1.
  s.send("bench nodes 10 --expect 5");
  CHECK_EQ(s.count("info string bench: refused while a search runs"), std::size_t{2});
  CHECK_EQ(s.loop().exit_status(), 1);
  CHECK_EQ(s.count("bench position"), std::size_t{0});
  CHECK(s.stop_and_wait(1));
  CHECK_EQ(refused, 7);
  std::printf("  %d bad argument lists refused (info string, exit 1, nothing searched); refused while thinking (exit 1"
              " with --expect, 0 without)\n",
              refused);
}

// ==== 22. eval =================================================================================

namespace {

// The value after `eval <part>` among `lines`, as text.
std::optional<std::string> eval_part(const std::vector<std::string>& lines, std::string_view part) {
  const std::string prefix = "eval " + std::string(part) + " ";
  for (const std::string& l : lines) {
    if (starts_with(l, prefix)) return l.substr(prefix.size());
  }
  return std::nullopt;
}

}  // namespace

TEST(protocol_eval) {
  const Watchdog dog("protocol_eval");
  Session s;
  struct Case {
    std::string arguments;
    const char* mover;
  };
  const Case cases[] = {
      {"startpos", "white"},
      {"startpos moves (0T1)e2e3 submit", "black"},
      {args_of_state(fractal_test::hand_built_checkmate()), nullptr},
      {args_of("Misc - Timeline Tactician"), nullptr},
  };
  int compared = 0;
  bool attacked_seen = false;
  for (const Case& k : cases) {
    s.send("position " + k.arguments);
    REQUIRE_EQ(s.count("info string"), std::size_t{0});
    const t5d::GameState state = s.engine().position().state;
    const std::size_t from = s.size();
    s.send("eval");
    const std::vector<std::string> got = s.since(from);
    REQUIRE_EQ(got.size(), std::size_t{8});
    // The reference: the evaluation from scratch (eval.hpp) under the engine's searches' scope.
    const fractal::RelationScope scope = s.engine().search_options().evaluator.scope;
    const fractal::Evaluation e = fractal::evaluate(s.engine().net(), state, scope);
    const auto yes = [](bool v) { return std::string(v ? "yes" : "no"); };
    const std::string mover = state.to_move() == t5d::Colour::White ? "white" : "black";
    if (k.mover != nullptr) CHECK_EQ(mover, std::string(k.mover));
    CHECK_EQ(eval_part(got, "mover").value_or("?"), mover);
    CHECK_EQ(eval_part(got, "score").value_or("?"), std::to_string(e.score));
    CHECK_EQ(eval_part(got, "output").value_or("?"), std::to_string(e.output));
    CHECK_EQ(eval_part(got, "material").value_or("?"), std::to_string(e.material));
    CHECK_EQ(eval_part(got, "countclass").value_or("?"), std::to_string(e.count_class));
    CHECK_EQ(eval_part(got, "stack").value_or("?"), std::to_string(e.stack));
    CHECK_EQ(eval_part(got, "royal").value_or("?"),
             "white " + yes(e.royal_attacked[0]) + " black " + yes(e.royal_attacked[1]));
    CHECK_EQ(eval_part(got, "scope").value_or("?"), std::string("attacks and defences"));
    if (e.royal_attacked[0] || e.royal_attacked[1]) attacked_seen = true;
    ++compared;
  }
  CHECK(attacked_seen);
  // Mid-turn: one info string, no evaluation.
  s.send("position startpos moves (0T1)e2e3");
  const std::size_t from = s.size();
  s.send("eval");
  const std::vector<std::string> mid = s.since(from);
  REQUIRE_EQ(mid.size(), std::size_t{1});
  CHECK(starts_with(mid[0], "info string eval: "));
  CHECK(mid[0].find("middle of a turn") != std::string::npos);
  // While a search runs: answered, from the same net and position the search reads.
  s.send("position startpos");
  s.send("go infinite");
  const std::size_t during = s.size();
  s.send("eval");
  std::size_t evals = 0;
  for (const std::string& l : s.since(during)) {
    if (starts_with(l, "eval ")) ++evals;
  }
  CHECK_EQ(evals, std::size_t{8});
  CHECK(s.stop_and_wait(1));
  CHECK_EQ(compared, 4);
  std::printf("  eval on %d positions: 8 lines each, equal to the evaluation from scratch part for part (a royal"
              " attacked among them); mid-turn: `%s`; answered while thinking\n",
              compared, mid[0].substr(0, 50).c_str());
}

// ==== 23. Every line flushed ===================================================================

namespace {

// A stream buffer that records how far a sync() (a flush) has covered what was written, and counts
// the writes that began while a finished line was still not synced.
class SyncWatch : public std::stringbuf {
 public:
  std::size_t synced = 0;
  std::size_t late = 0;  // writes that found a whole line written and not yet flushed

 protected:
  int sync() override {
    synced = str().size();
    return std::stringbuf::sync();
  }
  std::streamsize xsputn(const char* s, std::streamsize n) override {
    note();
    return std::stringbuf::xsputn(s, n);
  }
  int_type overflow(int_type c) override {
    note();
    return std::stringbuf::overflow(c);
  }

 private:
  void note() {
    const std::string now = str();
    const std::size_t nl = now.rfind('\n');
    if (nl != std::string::npos && synced < nl + 1) ++late;
  }
};

}  // namespace

TEST(protocol_every_line_flushed) {
  const Watchdog dog("protocol_every_line_flushed");
  // Every line the loop writes is flushed before the next one begins, and the last one at the end:
  // a pipe to a GUI is fully buffered, and an unflushed `5duciok` or `bestmove` would never come.
  // The lines come from write_line (readyok, an info line, eval's lines through write_lines) and
  // write_lines (5duci, the end mark).
  SyncWatch buf;
  std::ostream out(&buf);
  std::size_t lines = 0;
  {
    Protocol p(out);
    p.execute("setoption name Hash value 64");
    p.execute("5duci");
    p.execute("isready");
    p.execute("position " + args_of("Very Small"));
    p.execute("go depth 2");
    p.wait();
    p.execute("eval");
  }
  const std::string text = buf.str();
  lines = static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n'));
  REQUIRE(!text.empty());
  CHECK_EQ(text.back(), '\n');
  CHECK_EQ(buf.synced, text.size());
  CHECK_EQ(buf.late, std::size_t{0});
  CHECK(text.find("5duciok\n") != std::string::npos && text.find("\nbestmove ") != std::string::npos);
  CHECK(lines >= 20);
  std::printf("  %zu lines (%zu bytes) written, all flushed at the end; %zu writes found a line written and not flushed\n",
              lines, text.size(), buf.late);
}

// ==== 24. The Failed and NoTurn end marks ======================================================

TEST(protocol_failed_search) {
  const Watchdog dog("protocol_failed_search");
  // A search that throws (the engine's start seam on the main thread): the reason, then
  // `nobestmove`, and no info line (no search ran to report on).
  std::atomic<int> thrown{0};
  fractal::EngineSeams seams;
  seams.on_thread = [&thrown](int) {
    thrown.fetch_add(1);
    throw std::runtime_error("planted failure");
  };
  Session s(seams);
  s.send("position " + args_of("Very Small"));
  const std::vector<std::string> got = s.go("go depth 2");
  REQUIRE_EQ(got.size(), std::size_t{2});
  CHECK_EQ(got[0], std::string("info string the search failed: planted failure"));
  CHECK_EQ(got[1], std::string("nobestmove"));
  CHECK_EQ(thrown.load(), 1);
  std::printf("  a search that threw: `%s`, then `%s`\n", got[0].c_str(), got[1].c_str());
}

TEST(protocol_no_turn) {
  const Watchdog dog("protocol_no_turn");
  // The engine's search-options seam gives the generator and the detector one node each, so that
  // the root's generator yields no turn and the root asks its detector again; stop() from the main
  // thread's start seam ends it before the first retry (engine.hpp, "The root's detector
  // retries"). The end record is NoTurn: the info line, the reason, then `nobestmove`.
  std::atomic<fractal::Engine*> self{nullptr};
  fractal::EngineSeams seams;
  seams.search_options = [](fractal::SearchOptions& o) {
    o.generator_nodes = 1;
    o.detector_nodes = 1;
    o.turn_finder = fractal::TurnFinderUse::Off;  // or the root would have its turn before a retry
  };
  seams.on_thread = [&self](int i) {
    fractal::Engine* e = self.load();
    if (i == 0 && e != nullptr) e->stop();
  };
  Session s(seams);
  self.store(&s.engine());
  s.send("position " + args_of("Very Small"));
  const std::vector<std::string> got = s.go("go depth 2");
  REQUIRE_EQ(got.size(), std::size_t{3});
  const auto info = read_info(got[0]);
  REQUIRE(info.has_value());
  CHECK(info->score_kind.empty());
  CHECK(info->pv.empty());
  CHECK_EQ(info->nodes, std::uint64_t{1});
  CHECK_EQ(got[1], std::string("info string the search was cut short before a legal turn was found or proven absent"));
  CHECK_EQ(got[2], std::string("nobestmove"));
  std::printf("  a root stopped before it found a turn: `%s`, `%s`, `%s`\n", got[0].c_str(), got[1].c_str(), got[2].c_str());
}

// ==== 25. The command-line form with a go ======================================================

TEST(protocol_run_main_go) {
  const Watchdog dog("protocol_run_main_go");
  // `fractal go depth 1`: the end of input after the command line waits for the bounded search, so
  // its bestmove is written before run_main returns.
  std::istringstream unused;
  std::ostringstream out;
  const std::vector<std::string_view> args = {"go", "depth", "1"};
  CHECK_EQ(fractal::run_main(args, unused, out), 0);
  const std::string text = out.str();
  const std::size_t at = text.find("\nbestmove ");
  REQUIRE(at != std::string::npos);
  CHECK_EQ(text.find('\n', at + 1), text.size() - 1);  // the last line
  CHECK(text.find("bye") == std::string::npos);
  std::printf("  `fractal go depth 1` wrote %zu lines, its bestmove last\n",
              static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n')));
}

// ==== 26. A negative depth =====================================================================

TEST(protocol_negative_depth) {
  const Watchdog dog("protocol_negative_depth");
  // The loop clamps `depth` into 0 .. kMaxPly (ruling 7): below, to 0 (the engine then searches 1).
  std::vector<fractal::GoLimits> seen;
  Session s({}, [&seen](const fractal::GoLimits& l) { seen.push_back(l); });
  s.send("position " + args_of("Very Small"));
  REQUIRE(!s.go("go depth -3").empty());
  REQUIRE_EQ(seen.size(), std::size_t{1});
  CHECK_EQ(seen.back().depth, std::optional<int>(0));
  CHECK_EQ(s.count("info string"), std::size_t{0});
  std::printf("  `go depth -3`: the limits' depth %d, no info string, an end mark\n", seen.back().depth.value_or(-1));
}

// ==== 27. bench's engine, its net and its depth range ==========================================

namespace {

// The `bench signature` line of a stream's text, or empty.
std::string signature_line(const std::string& text) {
  const std::size_t at = text.rfind("bench signature ");
  if (at == std::string::npos) return {};
  return text.substr(at, text.find('\n', at) - at);
}

// `net` saved as a file named `name` in `dir`, a directory of the case's own (tests/own_dir.hpp),
// so that no other test program running at the same time writes or removes it.
std::filesystem::path saved_net(const fractal_test::OwnDir& dir, const fractal::Net& net, const char* name) {
  const std::filesystem::path file = dir.path() / name;
  fractal::save_net_file(file, net, fractal::kAllKindsMask, fractal::test_net_provenance(1));
  return file;
}

}  // namespace

TEST(protocol_bench_engine) {
  const Watchdog dog("protocol_bench_engine");
  // Ruling 19: bench's own engine has one thread and Hash 64 MiB (the least), the loop's EvalFile,
  // and none of the loop's other options. Held by the seam that sees the bench's engine, on a
  // default loop and on a loop whose options all differ.
  const fractal_test::OwnDir own("fractal-test-protocol-bench-engine");
  const std::filesystem::path file = saved_net(own, fractal::test_net(1), "fractal-test-protocol-bench-net-1.fnet");
  struct Seen {
    int threads = 0;
    std::int64_t hash = 0;
    std::int64_t nodestime = -1;
    std::int64_t overhead = -1;
    std::string eval_file;
  };
  int loops = 0;
  for (const bool changed : {false, true}) {
    std::vector<Seen> seen;
    ProtocolSeams ps;
    ps.on_bench_engine = [&seen](const fractal::Engine& b) {
      seen.push_back({b.threads(), b.hash_mib(), b.nodestime(), b.move_overhead(), b.eval_file()});
    };
    std::ostringstream out;
    Protocol p(out, ps);
    if (changed) {
      p.execute("setoption name Threads value 2");
      p.execute("setoption name Hash value 128");
      p.execute("setoption name Nodestime value 5");
      p.execute("setoption name MoveOverhead value 7");
      p.execute("setoption name EvalFile value " + file.string());
    }
    p.execute("bench depth 1 nodes 20");
    CHECK(out.str().find("info string") == std::string::npos);
    REQUIRE_EQ(seen.size(), std::size_t{1});
    CHECK_EQ(seen[0].threads, 1);
    CHECK_EQ(seen[0].hash, std::int64_t{64});
    CHECK_EQ(seen[0].nodestime, std::int64_t{0});
    CHECK_EQ(seen[0].overhead, fractal::kMoveOverheadDefault);
    CHECK_EQ(seen[0].eval_file, changed ? file.string() : std::string());
    CHECK_EQ(p.engine().threads(), changed ? 2 : 1);  // the loop's own untouched
    ++loops;
  }
  std::filesystem::remove(file);
  CHECK_EQ(loops, 2);
  std::printf("  bench's engine on a default loop and on one with Threads 2, Hash 128, Nodestime 5, MoveOverhead 7 and an"
              " EvalFile: 1 thread, Hash 64, Nodestime 0, MoveOverhead 30 each time, and the loop's EvalFile\n");
}

TEST(protocol_bench_follows_evalfile) {
  const Watchdog dog("protocol_bench_follows_evalfile");
  // Another net, another signature: bench searches with the loop's net.
  const fractal_test::OwnDir own("fractal-test-protocol-bench-evalfile");
  const std::filesystem::path file = saved_net(own, fractal::test_net(1), "fractal-test-protocol-bench-net-2.fnet");
  std::ostringstream a;
  {
    Protocol p(a);
    p.execute("bench depth 1 nodes 20");
  }
  std::ostringstream b;
  {
    Protocol p(b);
    p.execute("setoption name EvalFile value " + file.string());
    p.execute("bench depth 1 nodes 20");
  }
  std::filesystem::remove(file);
  const std::string sa = signature_line(a.str());
  const std::string sb = signature_line(b.str());
  REQUIRE(!sa.empty() && !sb.empty());
  CHECK(b.str().find("info string") == std::string::npos);
  CHECK(sa != sb);
  std::printf("  bench depth 1 nodes 20: `%s` with the bootstrap net, `%s` with test net 1\n", sa.c_str(), sb.c_str());
}

TEST(protocol_bench_depth_max) {
  const Watchdog dog("protocol_bench_depth_max");
  // bench's depth range reaches kMaxPly (header comment: depth 1 .. kMaxPly).
  std::ostringstream out;
  Protocol p(out);
  p.execute("bench depth " + std::to_string(fractal::kMaxPly) + " nodes 1");
  CHECK_EQ(p.exit_status(), 0);
  CHECK(out.str().find("info string") == std::string::npos);
  CHECK(!signature_line(out.str()).empty());
  std::printf("  bench depth %d nodes 1: accepted, `%s`\n", fractal::kMaxPly, signature_line(out.str()).c_str());
}

// ==== 28. eval on a net whose stack map moves every class ======================================

TEST(protocol_eval_moved_stack_map) {
  const Watchdog dog("protocol_eval_moved_stack_map");
  // Test net 1 with count classes 0..4 served by stacks 2, 0, 4, 1, 3: `eval countclass` and
  // `eval stack` differ on every position, so that one printed for the other is seen (the
  // bootstrap net's map is the identity, where they are equal).
  fractal::Net net = fractal::test_net(1);
  net.edit().stack_map = {2, 0, 4, 1, 3};
  REQUIRE(net.validate().empty());
  const fractal_test::OwnDir own("fractal-test-protocol-moved-stacks");
  const std::filesystem::path file = saved_net(own, net, "fractal-test-protocol-moved-stacks.fnet");
  Session s;
  s.send("setoption name EvalFile value " + file.string());
  std::filesystem::remove(file);
  REQUIRE_EQ(s.count("info string"), std::size_t{0});
  REQUIRE_EQ(fractal::net_identity(s.engine().net()), fractal::net_identity(net));
  int compared = 0;
  int differ = 0;
  for (const std::string& arguments : {std::string("startpos"), args_of("Very Small"),
                                       args_of_state(fractal_test::hand_built_checkmate()),
                                       args_of("Misc - Timeline Tactician")}) {
    s.send("position " + arguments);
    REQUIRE_EQ(s.count("info string"), std::size_t{0});
    const t5d::GameState state = s.engine().position().state;
    const std::size_t from = s.size();
    s.send("eval");
    const std::vector<std::string> got = s.since(from);
    REQUIRE_EQ(got.size(), std::size_t{8});
    const fractal::Evaluation e = fractal::evaluate(s.engine().net(), state, s.engine().search_options().evaluator.scope);
    CHECK_EQ(eval_part(got, "countclass").value_or("?"), std::to_string(e.count_class));
    CHECK_EQ(eval_part(got, "stack").value_or("?"), std::to_string(e.stack));
    CHECK_EQ(eval_part(got, "score").value_or("?"), std::to_string(e.score));
    if (e.count_class != e.stack) ++differ;
    ++compared;
  }
  CHECK_EQ(compared, 4);
  CHECK_EQ(differ, compared);  // the guard: the case can tell the two apart on every position
  std::printf("  eval with the stack map 2 0 4 1 3 on %d positions: countclass and stack each as the evaluation gives,"
              " different on %d\n",
              compared, differ);
}

// ==== 29. The end of input waits for the end mark ==============================================

TEST(protocol_end_of_input_waits_for_the_end_mark) {
  const Watchdog dog("protocol_end_of_input_waits_for_the_end_mark");
  // The end sink lingers on the first line of the end mark (the info line written once thinking
  // has ended) until the test has read what the loop wrote, or 2 s at most. The end of input must
  // wait for the sink, so when run() returns the bestmove is there. A loop that returned without
  // waiting is read while the sink still lingers, before its bestmove: the case fails every time.
  std::atomic<bool> read{false};
  std::atomic<int> lingered{0};
  std::atomic<fractal::Engine*> engine{nullptr};
  Session s({}, {}, [&](std::string_view l) {
    fractal::Engine* e = engine.load();
    if (e == nullptr || !starts_with(l, "info depth") || e->thinking()) return;
    lingered.fetch_add(1);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!read.load() && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  });
  engine.store(&s.engine());
  std::istringstream in("position " + args_of("Very Small") + "\ngo depth 2\n");
  CHECK_EQ(s.loop().run(in), 0);
  const std::vector<std::string> after = s.lines();  // before the linger is let go
  read.store(true);
  s.loop().wait();
  REQUIRE(!after.empty());
  CHECK(starts_with(after.back(), "bestmove "));
  CHECK_EQ(lingered.load(), 1);
  std::printf("  the end sink held on its info line: when run() returned, the last line was `%s`\n",
              after.back().substr(0, 40).c_str());
}

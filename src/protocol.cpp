// Fractal - src/protocol.cpp
//
// 5DUCI's command loop (include/fractal/protocol.hpp, whose header comment holds the
// definitions; docs/SPEC.md 11, NE1 and NE2). New code written for Fractal, from the spec's text,
// the 5DUCI draft's text and the UCI specification's text as the header names them. It drives the
// search only through the engine object (include/fractal/engine.hpp).

#include "fractal/protocol.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "fractal/bench.hpp"
#include "fractal/eval.hpp"
#include "fractal/evaluator.hpp"
#include "fractal/net.hpp"
#include "fractal/notation.hpp"
#include "fractal/relations.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"

#ifndef FRACTAL_VERSION
#define FRACTAL_VERSION "unknown"
#endif

namespace fractal {

namespace {

bool is_space(char c) noexcept { return c == ' ' || c == '\t'; }

// One message on one line: CR and LF written as spaces.
std::string one_line(std::string_view text) {
  std::string s(text);
  for (char& c : s) {
    if (c == '\r' || c == '\n') c = ' ';
  }
  return s;
}

// The text without the spaces and tabs at either end.
std::string_view trim(std::string_view s) noexcept {
  while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
  while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
  return s;
}

// The whole token as an integer of type T, or nothing.
template <class T>
std::optional<T> integer_of(std::string_view token) noexcept {
  T v{};
  const char* first = token.data();
  const char* last = token.data() + token.size();
  const auto [ptr, ec] = std::from_chars(first, last, v);
  if (token.empty() || ec != std::errc() || ptr != last) return std::nullopt;
  return v;
}

// FNV-1a, 64 bits, over the bytes of `text`, from `h` (the bench's signature).
constexpr std::uint64_t kFnvOffset = 0xCBF29CE484222325ull;
std::uint64_t fnv1a(std::uint64_t h, std::string_view text) noexcept {
  for (const char c : text) h = (h ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
  return h;
}

std::string spin_option(std::string_view name, std::int64_t def, std::int64_t min, std::int64_t max) {
  return "option name " + std::string(name) + " type spin default " + std::to_string(def) + " min " +
         std::to_string(min) + " max " + std::to_string(max);
}

}  // namespace

const char* engine_version() noexcept { return "Fractal " FRACTAL_VERSION; }

// ==== The info line ================================================================

std::string score_text(const SearchResult& result) {
  if (result.bound == Bound::None) return {};
  if (proves_win(result)) {
    std::string s = "mate " + std::to_string(mate_distance(result.value));
    if (result.bound == Bound::Lower) s += " lowerbound";
    return s;
  }
  if (proves_loss(result)) {
    const int p = mate_distance(result.value);
    std::string s = p == 0 ? std::string("mate 0") : "mate -" + std::to_string(p);
    if (result.bound == Bound::Upper) s += " upperbound";
    return s;
  }
  const Value v = std::clamp(result.value, -kScoreClamp, kScoreClamp);
  std::string s = "cp " + std::to_string(v);
  if (result.bound == Bound::Lower) s += " lowerbound";
  if (result.bound == Bound::Upper) s += " upperbound";
  return s;
}

std::string info_text(int depth, const SearchResult& result, std::uint64_t nodes, std::optional<std::int64_t> time,
                      std::uint64_t nps, std::span<const std::vector<t5d::Move>> line) {
  std::string s = "info depth " + std::to_string(depth);
  const std::string score = score_text(result);
  if (!score.empty()) s += " score " + score;
  s += " nodes " + std::to_string(nodes);
  if (time) s += " nps " + std::to_string(nps) + " time " + std::to_string(*time);
  if (!line.empty()) s += " pv " + write_line(line);
  return s;
}

std::string info_text(const InfoRecord& record) {
  return info_text(record.depth, record.result, record.nodes, record.time, record.nps, record.line);
}

std::string info_text(const EndRecord& record) {
  return info_text(record.depth, record.result, record.nodes, record.time, record.nps, record.line);
}

// ==== The loop =====================================================================

std::string_view Protocol::CommandLine::rest(std::size_t i) const noexcept {
  if (i >= tokens.size()) return {};
  const auto at = static_cast<std::size_t>(tokens[i].data() - text.data());
  return trim(std::string_view(text).substr(at));
}

// The commands (header comment, "Adding a command": one row each).
const Protocol::Command Protocol::kCommands[] = {
    {"5duci", &Protocol::cmd_5duci},
    {"isready", &Protocol::cmd_isready},
    {"setoption", &Protocol::cmd_setoption},
    {"5ducinewgame", &Protocol::cmd_newgame},
    {"position", &Protocol::cmd_position},
    {"go", &Protocol::cmd_go},
    {"stop", &Protocol::cmd_stop},
    {"quit", &Protocol::cmd_quit},
    {"bench", &Protocol::cmd_bench},
    {"eval", &Protocol::cmd_eval},
};

Protocol::Protocol(std::ostream& out, ProtocolSeams seams)
    : out_(out), seams_(std::move(seams)), engine_(seams_.engine) {}

Protocol::~Protocol() {
  silent_.store(true);
  engine_.stop();
  engine_.wait();
}

bool Protocol::execute(std::string_view line) {
  if (quit_) return false;
  CommandLine c;
  c.text = one_line(line);
  const std::string_view t(c.text);
  std::size_t i = 0;
  while (i < t.size()) {
    while (i < t.size() && is_space(t[i])) ++i;
    const std::size_t start = i;
    while (i < t.size() && !is_space(t[i])) ++i;
    if (i > start) c.tokens.push_back(t.substr(start, i - start));
  }
  if (c.tokens.empty()) return true;
  for (const Command& command : kCommands) {
    if (command.name == c.tokens.front()) {
      (this->*command.handler)(c);
      break;
    }
  }
  return !quit_;
}

void Protocol::end_of_input() {
  if (quit_) return;
  if (engine_.thinking()) {
    if (!bounded_) engine_.stop();
    // A search that ends by itself is waited for; then stop() releases one that waits for it.
    while (engine_.state() == Engine::State::Searching) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    engine_.stop();
  }
  engine_.wait();
}

int Protocol::run(std::istream& in) {
  std::string line;
  while (std::getline(in, line)) {
    if (!execute(line)) return exit_status_;
  }
  end_of_input();
  return exit_status_;
}

void Protocol::wait() { engine_.wait(); }

// ==== Writing ======================================================================

void Protocol::write_line(std::string_view line) {
  std::lock_guard<std::mutex> hold(out_m_);
  out_ << line << '\n';
  out_.flush();
  if (seams_.on_line) seams_.on_line(line);
}

void Protocol::write_lines(std::span<const std::string> lines) {
  std::lock_guard<std::mutex> hold(out_m_);
  for (const std::string& line : lines) {
    out_ << line << '\n';
    out_.flush();
    if (seams_.on_line) seams_.on_line(line);
  }
}

void Protocol::info_string(std::string_view text) { write_line("info string " + one_line(text)); }

EngineSink Protocol::sink() {
  EngineSink s;
  s.info = [this](const InfoRecord& r) {
    if (!silent_.load()) write_line(info_text(r));
  };
  s.end = [this](const EndRecord& r) { on_end(r); };
  return s;
}

void Protocol::on_end(const EndRecord& r) {
  if (silent_.load()) return;
  std::vector<std::string> lines;
  if (r.kind != EndKind::MidTurn && r.kind != EndKind::Failed) lines.push_back(info_text(r));
  if (r.kind == EndKind::Turn && r.turn && !r.turn->empty()) {
    lines.push_back("bestmove " + write_turn(*r.turn));
  } else if (r.kind == EndKind::Mated || r.kind == EndKind::Stalemated) {
    lines.push_back("nobestmove");
  } else {
    const std::string why = r.reason.empty() ? std::string("no turn: ") + end_kind_name(r.kind) : r.reason;
    lines.push_back("info string " + one_line(why));
    lines.push_back("nobestmove");
  }
  write_lines(lines);
}

// ==== The commands =================================================================

void Protocol::cmd_5duci(const CommandLine&) {
  const std::string lines[] = {
      std::string("id name ") + engine_version(),
      "id author " + std::string(kAuthor),
      spin_option("Threads", kThreadsDefault, kThreadsMin, kThreadsMax),
      spin_option("Hash", kHashDefaultMiB, kHashMinMiB, kHashMaxMiB),
      "option name EvalFile type string default <empty>",
      spin_option("MoveOverhead", kMoveOverheadDefault, kMoveOverheadMin, kMoveOverheadMax),
      spin_option("Nodestime", kNodestimeDefault, kNodestimeMin, kNodestimeMax),
      "5duciok",
  };
  write_lines(lines);
}

void Protocol::cmd_isready(const CommandLine&) {
  if (!engine_.thinking()) {
    if (const auto err = engine_.prepare()) info_string(*err);
    if (const auto note = engine_.memory_note()) info_string(*note);
  }
  write_line("readyok");
}

void Protocol::cmd_setoption(const CommandLine& c) {
  const auto& tok = c.tokens;
  std::size_t name_at = 1;
  while (name_at < tok.size() && tok[name_at] != "name") ++name_at;
  if (name_at >= tok.size()) {
    info_string("setoption: no `name`");
    return;
  }
  std::string name;
  std::size_t i = name_at + 1;
  for (; i < tok.size() && tok[i] != "value"; ++i) name += (name.empty() ? "" : " ") + std::string(tok[i]);
  std::string_view value = i < tok.size() ? c.rest(i + 1) : std::string_view();
  if (value == "<empty>") value = {};
  if (name.empty()) {
    info_string("setoption: no option named");
    return;
  }
  if (const auto err = engine_.set_option(name, value)) info_string(*err);
}

void Protocol::cmd_newgame(const CommandLine&) {
  if (const auto err = engine_.new_game()) info_string(*err);
}

void Protocol::cmd_position(const CommandLine& c) {
  ReadResult<GamePosition> r = parse_position(c.rest(1));
  if (!r.ok()) {
    info_string("position: " + r.error + "; the position is unchanged");
    return;
  }
  if (const auto err = engine_.set_position(std::move(*r.value))) info_string(*err);
}

void Protocol::cmd_go(const CommandLine& c) {
  GoLimits limits;
  SideClock& white = limits.clocks[static_cast<std::size_t>(t5d::index_of(t5d::Colour::White))];
  SideClock& black = limits.clocks[static_cast<std::size_t>(t5d::index_of(t5d::Colour::Black))];
  const auto& tok = c.tokens;
  for (std::size_t i = 1; i < tok.size(); ++i) {
    const std::string_view w = tok[i];
    if (w == "infinite") {
      limits.infinite = true;
      continue;
    }
    if (w == "nodes") {
      const auto v = i + 1 < tok.size() ? integer_of<std::uint64_t>(tok[i + 1]) : std::nullopt;
      if (!v) {
        info_string("go: `nodes` wants a count of nodes, 0 or more; the token is ignored");
        continue;
      }
      limits.nodes = *v;
      ++i;
      continue;
    }
    std::int64_t* field = nullptr;
    std::optional<std::int64_t>* optional_field = nullptr;
    std::int64_t unused = 0;
    std::optional<std::int64_t> depth;
    if (w == "movetime") optional_field = &limits.movetime;
    else if (w == "wtime") optional_field = &white.time;
    else if (w == "btime") optional_field = &black.time;
    else if (w == "depth") optional_field = &depth;
    else if (w == "winc") field = &white.increment;
    else if (w == "binc") field = &black.increment;
    else if (w == "wdelay") field = &white.delay;
    else if (w == "bdelay") field = &black.delay;
    else if (w == "wtldelay") field = &white.timeline_delay;
    else if (w == "btldelay") field = &black.timeline_delay;
    else if (w == "movestogo") field = &unused;
    else continue;  // a token the loop does not know (UCI's rule)
    const auto v = i + 1 < tok.size() ? integer_of<std::int64_t>(tok[i + 1]) : std::nullopt;
    if (!v) {
      info_string("go: `" + std::string(w) + "` wants an integer; the token is ignored");
      continue;
    }
    if (field != nullptr) *field = *v;
    if (optional_field != nullptr) *optional_field = *v;
    if (depth) {
      limits.depth = static_cast<int>(std::clamp<std::int64_t>(*depth, 0, kMaxPly));
    }
    ++i;
  }
  const t5d::Colour mover = engine_.position().turn_start.to_move();
  const bool mover_clock = limits.clocks[static_cast<std::size_t>(t5d::index_of(mover))].time.has_value();
  const bool bounded = !limits.infinite && (limits.depth || limits.nodes || limits.movetime || mover_clock);
  if (seams_.on_go) seams_.on_go(limits);
  if (const auto err = engine_.go(limits, sink())) {
    info_string(*err);
    return;
  }
  bounded_ = bounded;
}

void Protocol::cmd_stop(const CommandLine&) { engine_.stop(); }

void Protocol::cmd_quit(const CommandLine&) {
  silent_.store(true);
  engine_.stop();
  engine_.wait();
  write_line("bye");
  quit_ = true;
}

// ==== bench and eval ===============================================================

void Protocol::cmd_bench(const CommandLine& c) {
  std::uint64_t nodes = kBenchNodes;
  std::optional<int> depth;
  std::optional<std::uint64_t> expect;
  const auto& tok = c.tokens;
  // Every argument is a word and its value.
  for (std::size_t i = 1; i < tok.size(); i += 2) {
    const std::string_view w = tok[i];
    const std::string_view v = i + 1 < tok.size() ? tok[i + 1] : std::string_view();
    if (w == "nodes") {
      const auto n = integer_of<std::uint64_t>(v);
      if (!n || *n == 0) {
        info_string("bench: `nodes` wants a count of nodes, 1 or more; nothing is searched");
        exit_status_ = 1;
        return;
      }
      nodes = *n;
    } else if (w == "depth") {
      const auto d = integer_of<int>(v);
      if (!d || *d < 1 || *d > kMaxPly) {
        info_string("bench: `depth` wants a number of turns, 1 to " + std::to_string(kMaxPly) +
                    "; nothing is searched");
        exit_status_ = 1;
        return;
      }
      depth = *d;
    } else if (w == "--expect") {
      const auto e = integer_of<std::uint64_t>(v);
      if (!e) {
        info_string("bench: `--expect` wants the signature, a whole number 0 or more; nothing is searched");
        exit_status_ = 1;
        return;
      }
      expect = *e;
    } else {
      info_string("bench: `" + std::string(w) + "` is not an argument of bench; nothing is searched");
      exit_status_ = 1;
      return;
    }
  }
  if (engine_.thinking()) {
    info_string("bench: refused while a search runs");
    // A check that was asked for and not made has not passed.
    if (expect) exit_status_ = 1;
    return;
  }

  // The bench's own engine (header comment, "Bench"): the loop's clock seam, nothing else of it.
  EngineSeams seams;
  seams.clock_us = seams_.engine.clock_us;
  Engine bench(std::move(seams));
  auto set = [&](std::string_view name, const std::string& value) {
    if (const auto err = bench.set_option(name, value)) {
      info_string("bench: " + *err);
      exit_status_ = 1;
      return false;
    }
    return true;
  };
  if (!set("Threads", std::to_string(kBenchThreads)) || !set("Hash", std::to_string(kBenchHashMiB))) return;
  if (!engine_.eval_file().empty() && !set("EvalFile", engine_.eval_file())) return;
  if (seams_.on_bench_engine) seams_.on_bench_engine(bench);

  std::uint64_t total = 0;
  std::uint64_t signature = kFnvOffset;
  std::size_t k = 0;
  for (const BenchPosition& p : bench_positions()) {
    ++k;
    ReadResult<GamePosition> r = parse_position(p.arguments);
    if (!r.ok()) {
      info_string("bench: position " + std::to_string(k) + " (" + std::string(p.name) + ") does not read: " +
                  r.error);
      exit_status_ = 1;
      return;
    }
    std::optional<std::string> err = bench.set_position(std::move(*r.value));
    if (!err) err = bench.new_game();
    GoLimits limits;
    limits.nodes = nodes;
    limits.depth = depth;
    // The records arrive on the bench engine's thread; wait() returns after the end sink has.
    std::optional<EndRecord> end;
    std::string trace = "position " + std::to_string(k) + "\n";
    std::mutex end_m;
    EngineSink records;
    records.info = [&trace, &end_m](const InfoRecord& rec) {
      std::lock_guard<std::mutex> hold(end_m);
      trace += "iteration " + std::to_string(rec.depth) + " nodes " + std::to_string(rec.nodes) + " score " +
               score_text(rec.result) + " pv " + fractal::write_line(rec.line) + "\n";
    };
    records.end = [&end, &end_m](const EndRecord& rec) {
      std::lock_guard<std::mutex> hold(end_m);
      end = rec;
    };
    if (!err) err = bench.go(limits, std::move(records));
    if (!err) err = bench.wait();
    std::lock_guard<std::mutex> hold(end_m);
    if (!err && !end) err = "no end record";
    if (!err && (end->kind == EndKind::MidTurn || end->kind == EndKind::Failed)) {
      err = std::string(end_kind_name(end->kind)) + ": " + end->reason;
    }
    if (err) {
      info_string("bench: position " + std::to_string(k) + " (" + std::string(p.name) + "): " + *err);
      exit_status_ = 1;
      return;
    }
    std::string line = "bench position " + std::to_string(k) + " nodes " + std::to_string(end->nodes) +
                       " depth " + std::to_string(end->depth);
    const std::string score = score_text(end->result);
    if (!score.empty()) line += " score " + score;
    if (end->turn && !end->turn->empty()) line += " bestmove " + write_turn(*end->turn);
    line += " name " + std::string(p.name);
    write_line(line);
    trace += "end " + std::string(end_kind_name(end->kind)) + " " + line + "\n";
    signature = fnv1a(signature, trace);
    total += end->nodes;
  }
  const std::string sum[] = {"bench nodes " + std::to_string(total), "bench signature " + std::to_string(signature)};
  write_lines(sum);
  if (expect) {
    if (*expect == signature) {
      write_line("bench expect " + std::to_string(*expect) + " ok");
    } else {
      write_line("bench expect " + std::to_string(*expect) + " differs from the signature " +
                 std::to_string(signature));
      exit_status_ = 1;
    }
  }
}

void Protocol::cmd_eval(const CommandLine&) {
  const GamePosition& p = engine_.position();
  if (!p.partial.empty()) {
    info_string("eval: the position ends in the middle of a turn (" + std::to_string(p.partial.size()) +
                " move(s) since the last submit); the net evaluates turn starts only");
    return;
  }
  try {
    Evaluator evaluator(engine_.net(), kEvalCommandCache, engine_.search_options().evaluator);
    const Evaluation e = evaluator.evaluate(p.state);
    const auto yes = [](bool b) { return b ? "yes" : "no"; };
    const std::size_t white = static_cast<std::size_t>(t5d::index_of(t5d::Colour::White));
    const std::size_t black = static_cast<std::size_t>(t5d::index_of(t5d::Colour::Black));
    const std::string lines[] = {
        std::string("eval mover ") + (p.state.to_move() == t5d::Colour::White ? "white" : "black"),
        "eval score " + std::to_string(e.score),
        "eval output " + std::to_string(e.output),
        "eval material " + std::to_string(e.material),
        "eval countclass " + std::to_string(e.count_class),
        "eval stack " + std::to_string(e.stack),
        std::string("eval royal white ") + yes(e.royal_attacked[white]) + " black " + yes(e.royal_attacked[black]),
        std::string("eval scope ") + scope_name(evaluator.scope()),
    };
    write_lines(lines);
  } catch (const std::exception& ex) {
    info_string(std::string("eval: ") + ex.what());
  }
}

// ==== The program ==================================================================

int run_main(std::span<const std::string_view> args, std::istream& in, std::ostream& out) {
  Protocol loop(out);
  if (args.empty()) return loop.run(in);
  std::string line;
  for (const std::string_view a : args) line += (line.empty() ? "" : " ") + std::string(a);
  if (loop.execute(line)) loop.end_of_input();
  return loop.exit_status();
}

}  // namespace fractal

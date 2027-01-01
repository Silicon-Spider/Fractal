// tools/bench/evalshare.cpp - the evaluation's share of search time (docs/SPEC.md 8.5, NN12). The
// definitions are in tools/bench/evalshare.hpp.
//
// New code written for Fractal, from the spec's text and the session's brief. It reads the copied
// rules engine through its public headers (the records' replay), holds no rule of the game and no
// evaluation of its own, and calls neither per-move exact legality nor an unbudgeted verdict
// function (tools/check_search_calls.py holds this file to that).

#include "evalshare.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include "fractal/evaluator.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/pgn.hpp"
#include "t5d/types.hpp"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__)
#include <sched.h>
#endif

#ifndef FRACTAL_COMPILER
#define FRACTAL_COMPILER "unknown"
#endif
#ifndef FRACTAL_BUILD_TYPE
#define FRACTAL_BUILD_TYPE "unknown"
#endif
#ifndef FRACTAL_CXX_FLAGS
#define FRACTAL_CXX_FLAGS "unknown"
#endif

namespace fractal_evalshare {

using Clock = std::chrono::steady_clock;
using t5d::GameState;

namespace {

constexpr std::uint64_t kOffset = 0xCBF29CE484222325ull;
constexpr std::uint64_t kPrime = 0x100000001B3ull;

void feed(std::uint64_t& h, std::uint64_t v) noexcept {
  for (int i = 0; i < 8; ++i) {
    h ^= (v >> (8 * i)) & 0xFFu;
    h *= kPrime;
  }
}

std::uint64_t ns_between(Clock::time_point a, Clock::time_point b) noexcept {
  const auto n = std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count();
  return n > 0 ? static_cast<std::uint64_t>(n) : 0;
}

template <class T>
T whole_number(std::string_view flag, std::string_view text, T least, T most) {
  T v{};
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (ec != std::errc{} || end != text.data() + text.size() || v < least || v > most) {
    throw std::invalid_argument(std::string(flag) + " wants a whole number from " + std::to_string(least) + " to " + std::to_string(most) +
                                ", not '" + std::string(text) + "'");
  }
  return v;
}

std::vector<std::string> switch_list(std::string_view value) {
  std::vector<std::string> names;
  fractal::SearchOptions probe;
  std::size_t from = 0;
  while (true) {
    const std::size_t comma = value.find(',', from);
    const std::string_view name = value.substr(from, comma == std::string_view::npos ? std::string_view::npos : comma - from);
    if (name.empty()) throw std::invalid_argument("--switches: an empty name (comma-separated switch names)");
    if (switch_named(probe, name) == nullptr) throw std::invalid_argument("--switches: no switch of the heuristics is called " + std::string(name));
    if (std::find(names.begin(), names.end(), name) != names.end()) throw std::invalid_argument("--switches: " + std::string(name) + " named twice");
    names.emplace_back(name);
    if (comma == std::string_view::npos) break;
    from = comma + 1;
  }
  return names;
}

std::string whole_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path.string());
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

// The difference between run `b` and run `a` of one position, or "" (header comment, "The same
// search every pass").
std::string run_difference(const Run& a, const Run& b) {
  if (!(a.result == b.result)) return "the result";
  if (a.depth != b.depth) return "the outcome's depth";
  if (a.stopped != b.stopped) return "whether the node limit stopped it";
  if (a.evaluator_evaluations != b.evaluator_evaluations) return "the evaluator's evaluations";
  const auto x = fractal::named_counters(a.counters);
  const auto y = fractal::named_counters(b.counters);
  for (std::size_t i = 0; i < x.size() && i < y.size(); ++i) {
    if (x[i].second != y[i].second) {
      return std::string("the counter ") + x[i].first + " (" + std::to_string(x[i].second) + " then " + std::to_string(y[i].second) + ")";
    }
  }
  return "";
}

// A run's own faults (header comment): "" when it has none.
std::string run_fault(const Run& r) {
  if (r.timed && r.counters.evaluations > 0 && r.eval_ns == 0) return "timed, " + std::to_string(r.counters.evaluations) + " evaluations, no evaluation time";
  if (!r.timed && r.eval_ns != 0) return "untimed, and evaluation time read";
  if (r.eval_ns > r.search_ns) return "evaluation time " + std::to_string(r.eval_ns) + " ns above its search time " + std::to_string(r.search_ns) + " ns";
  if (r.evaluator_evaluations != r.counters.evaluations) {
    return "the evaluator counted " + std::to_string(r.evaluator_evaluations) + " evaluations, the search " + std::to_string(r.counters.evaluations);
  }
  return "";
}

double ratio(double part, double whole) { return whole > 0 ? part / whole : std::nan(""); }

// Five clock reads an evaluation over the bucket's evaluations, in seconds (header comment, "The
// clock's cost"); none (NaN) for a bucket with no position searched whole.
double five_reads_s(double clock_ns, const BucketFigures& f) {
  return f.positions == 0 ? std::nan("") : 5.0 * clock_ns * static_cast<double>(f.evaluations) * 1e-9;
}

// ---- the thread ----------------------------------------------------------------------------------

struct Pinning {
  bool pinned = false;
  int cpu = -1;
  bool priority_raised = false;
};

// Logical processor 2 where there are more than two (0 otherwise), as fractal-evalcost pins; on
// Windows the thread's priority raised to above normal. Elsewhere than Windows and Linux, nothing.
Pinning pin_this_thread() {
  Pinning p;
  const unsigned n = std::thread::hardware_concurrency();
  p.cpu = (n > 2 || n == 0) ? 2 : 0;
#if defined(_WIN32)
  p.pinned = SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << p.cpu) != 0;
  p.priority_raised = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL) != 0;
#elif defined(__linux__) && defined(CPU_SET)
  cpu_set_t set;
  CPU_ZERO(&set);
  (void)CPU_SET(static_cast<std::size_t>(p.cpu), &set);
  p.pinned = sched_setaffinity(0, sizeof set, &set) == 0;
#endif
  return p;
}

std::string thread_text(bool asked, const Pinning& p) {
  if (!asked) return "not pinned (--no-pin), priority as given";
  std::string s = p.pinned ? "pinned to logical processor " + std::to_string(p.cpu) : "not pinned (not done on this platform, or the request failed)";
  s += p.priority_raised ? ", priority raised to above normal" : ", priority as given";
  return s;
}

// ---- printing --------------------------------------------------------------------------------------

std::string fixed(double x, int places) {
  if (std::isnan(x)) return "-";
  std::ostringstream text;
  text << std::fixed << std::setprecision(places) << x;
  return text.str();
}

std::string pct(double x) { return std::isnan(x) ? "-" : fixed(100.0 * x, 1) + "%"; }

std::string num(double x) {
  if (!std::isfinite(x)) return "null";
  std::ostringstream s;
  s.precision(10);
  s << x;
  return s.str();
}

std::string quoted(const std::string& s) {
  std::string q = "\"";
  for (const char ch : s) {
    if (ch == '"' || ch == '\\') q += '\\';
    q += ch;
  }
  return q + "\"";
}

std::string spread_json(const Spread& s) {
  return "{\"median\": " + num(s.median) + ", \"lowest\": " + num(s.lowest) + ", \"highest\": " + num(s.highest) + "}";
}

const char* const kUsage =
    "fractal-evalshare: the evaluation's share of search time (NN12): each position searched to a fixed depth from a\n"
    "cleared table on one thread, with the evaluator's timers on and off, in passes.\n"
    "  --records DIR     the *.5dpgn records whose turn starts are searched (required)\n"
    "  --depth D         the depth of every search, in turns (required; at most the search's greatest depth)\n"
    "  --stride N        keep every N-th position of each bucket, in record order (default 1)\n"
    "  --passes P        passes over the positions (default 3; the median kept, the lowest and highest beside it)\n"
    "  --net NAME        test:SEED, a seeded test net (default test:1), or bootstrap\n"
    "  --path NAME       the evaluator's kernel path (default: the search's own)\n"
    "  --heuristics on|off  off: every switch of the heuristics off; on: the search's own (default on)\n"
    "  --switches NAMES  set these switches of the heuristics on (comma-separated: history, killers,\n"
    "                    reverse_futility, null_move, iir, late_move_caps, lmr, rank_pruning,\n"
    "                    branches_last_root, branches_last_below, neutral_landing, neutral_optional,\n"
    "                    root_mate_check)\n"
    "  --nodes N         a node limit for every search (default none); a position it stops is counted apart\n"
    "  --json FILE       write every figure as JSON\n"
    "  --no-pin          do not pin the thread or raise its priority\n";

struct Header {
  const Settings* settings = nullptr;
  const PositionSet* set = nullptr;
  std::string net;
  fractal::Path path = fractal::Path::Scalar;
  std::string options;
  std::string thread;
  double clock_ns = 0;
};

void print(std::FILE* out, const Header& h, const Summary& sum, const Closing& c, double seconds) {
  const Settings& st = *h.settings;
  const PositionSet& set = *h.set;
  std::fprintf(out, "fractal-evalshare: %s %s, %s\n", FRACTAL_COMPILER, FRACTAL_BUILD_TYPE, FRACTAL_CXX_FLAGS);
  std::fprintf(out, "records: %s: %zu files, %zu replay to the end in parse mode, %zu distinct turn starts, %zu taken; stride %zu\n",
               st.records.c_str(), set.files, set.replayed, set.distinct, set.positions.size(), st.stride);
  std::string switched;
  for (const std::string& name : st.switches) switched += (switched.empty() ? "" : ",") + name;
  std::fprintf(out, "net %s; kernel path %s (%s); depth %d; node limit %s; heuristics %s%s%s\n", h.net.c_str(), fractal::path_name(h.path),
               st.path ? "--path" : "the search's own", st.depth, st.nodes ? std::to_string(*st.nodes).c_str() : "none",
               st.heuristics ? "the search's own" : "off", switched.empty() ? "" : ", on by --switches ", switched.c_str());
  std::fprintf(out, "the search holds: %s\n", h.options.c_str());
  std::fprintf(out, "%d passes, each position searched timed and untimed in each, a new search each time; one thread, %s\n", st.passes,
               h.thread.c_str());
  std::fprintf(out, "the steady clock's read here: %.1f ns; the evaluator reads it five times an evaluation when timed\n", h.clock_ns);
  std::fprintf(out, "\n| Boards | Positions | Cut short | Nodes | Evaluations | Evaluations a node | Search s, timed | Search s, untimed | "
                    "Evaluation s | Share | Lowest | Highest | Clock's cost | Lowest | Highest | Share less the clock | Five reads an "
                    "evaluation, s |\n| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: "
                    "| ---: | ---: |\n");
  for (std::size_t b = 0; b <= kBuckets; ++b) {
    const BucketFigures& f = sum.buckets[b];
    if (b < kBuckets && f.positions == 0 && f.cut_short == 0) continue;
    std::fprintf(out, "| %s | %zu | %zu | %llu | %llu | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |\n", kBucketNames[b], f.positions,
                 f.cut_short, static_cast<unsigned long long>(f.nodes), static_cast<unsigned long long>(f.evaluations),
                 fixed(f.evaluations_a_node, 3).c_str(), fixed(f.search_s.median, 3).c_str(), fixed(f.untimed_s.median, 3).c_str(),
                 fixed(f.eval_s.median, 3).c_str(), pct(f.share.median).c_str(), pct(f.share.lowest).c_str(), pct(f.share.highest).c_str(),
                 pct(f.clock_cost.median).c_str(), pct(f.clock_cost.lowest).c_str(), pct(f.clock_cost.highest).c_str(),
                 pct(f.share_less_clock.median).c_str(), fixed(five_reads_s(h.clock_ns, f), 3).c_str());
  }
  std::fprintf(out, "\ncut short by the node limit: %zu\n", sum.cut_short.size());
  for (const std::string& line : sum.cut_short) std::fprintf(out, "  %s\n", line.c_str());
  std::fprintf(out, "checksum over (value, bound, proven, nodes, evaluations, stopped) of every position in order: %llu\n",
               static_cast<unsigned long long>(sum.checksum));
  std::fprintf(out, "%s\n", c.line.c_str());
  for (std::size_t i = 0; i < sum.refusals.size() && i < 30; ++i) std::fprintf(out, "  %s\n", sum.refusals[i].c_str());
  std::fprintf(out, "run: %.1f s\n", seconds);
}

void write_json(const std::string& file, const Header& h, const Summary& sum, double seconds) {
  const Settings& st = *h.settings;
  std::ofstream f(file, std::ios::binary);
  if (!f) throw std::runtime_error("cannot write " + file);
  f << "{\n  \"tool\": \"fractal-evalshare\",\n  \"compiler\": " << quoted(FRACTAL_COMPILER) << ",\n  \"build\": " << quoted(FRACTAL_BUILD_TYPE)
    << ",\n  \"flags\": " << quoted(FRACTAL_CXX_FLAGS) << ",\n  \"records\": " << quoted(st.records) << ",\n  \"files\": " << h.set->files
    << ",\n  \"replayed\": " << h.set->replayed << ",\n  \"distinct_turn_starts\": " << h.set->distinct << ",\n  \"positions\": " << h.set->positions.size()
    << ",\n  \"stride\": " << st.stride << ",\n  \"passes\": " << st.passes << ",\n  \"net\": " << quoted(h.net) << ",\n  \"path\": "
    << quoted(fractal::path_name(h.path)) << ",\n  \"depth\": " << st.depth << ",\n  \"node_limit\": " << (st.nodes ? std::to_string(*st.nodes) : "null")
    << ",\n  \"options\": " << quoted(h.options) << ",\n  \"thread\": " << quoted(h.thread) << ",\n  \"clock_read_ns\": " << num(h.clock_ns)
    << ",\n  \"seconds\": " << num(seconds) << ",\n  \"checksum\": \"" << sum.checksum << "\",\n  \"refusals\": " << sum.refusals.size()
    << ",\n  \"cut_short\": [";
  for (std::size_t i = 0; i < sum.cut_short.size(); ++i) f << (i ? ", " : "") << quoted(sum.cut_short[i]);
  f << "],\n  \"buckets\": [";
  for (std::size_t b = 0; b <= kBuckets; ++b) {
    const BucketFigures& x = sum.buckets[b];
    f << (b ? ",\n" : "\n") << "    {\"name\": " << quoted(kBucketNames[b]) << ", \"positions\": " << x.positions << ", \"cut_short\": " << x.cut_short
      << ", \"nodes\": " << x.nodes << ", \"evaluations\": " << x.evaluations << ", \"evaluations_a_node\": " << num(x.evaluations_a_node)
      << ",\n     \"search_s\": " << spread_json(x.search_s) << ", \"untimed_s\": " << spread_json(x.untimed_s) << ", \"eval_s\": " << spread_json(x.eval_s)
      << ",\n     \"share\": " << spread_json(x.share) << ", \"clock_cost\": " << spread_json(x.clock_cost)
      << ", \"share_less_clock\": " << spread_json(x.share_less_clock) << ", \"five_reads_s\": " << num(five_reads_s(h.clock_ns, x)) << "}";
  }
  f << "\n  ]\n}\n";
}

int run(const std::vector<std::string>& args, std::FILE* out, const Seams& seams) {
  const Clock::time_point t0 = Clock::now();
  for (const std::string& a : args) {
    if (a == "--help" || a == "-h") {
      std::fputs(kUsage, out);
      return 0;
    }
  }
  const Settings st = read_settings(args);
  if (!std::filesystem::is_directory(st.records)) throw std::invalid_argument("--records: not a directory: " + st.records);
  const fractal::Net* given = seams.net ? seams.net(st) : nullptr;
  std::optional<fractal::Net> made;
  if (given == nullptr) made.emplace(st.bootstrap ? fractal::bootstrap_net() : fractal::test_net(st.seed));
  const fractal::Net& net = given != nullptr ? *given : *made;
  const fractal::SearchOptions options = search_options(st);
  Header h;
  h.settings = &st;
  h.net = st.bootstrap ? std::string("bootstrap") : "test:" + std::to_string(st.seed);
  {
    fractal::Search probe(net, options);
    if (st.depth > probe.max_depth()) {
      throw std::invalid_argument("--depth: the search's greatest depth is " + std::to_string(probe.max_depth()) + " turns, not " +
                                  std::to_string(st.depth));
    }
    h.options = options_text(probe.options());
    h.path = probe.evaluator().path();
    if (seams.on_search) seams.on_search(probe);
  }
  Pinning pinning;
  if (st.pin) pinning = pin_this_thread();
  h.thread = thread_text(st.pin, pinning);
  const PositionSet set = read_positions(st.records, st.stride);
  h.set = &set;
  h.clock_ns = std::round(clock_read_ns(100000) * 10.0) / 10.0;  // as the header prints it
  std::fprintf(stderr, "fractal-evalshare: %zu positions taken of %zu distinct turn starts; %d passes\n", set.positions.size(), set.distinct, st.passes);

  // One search before the passes, its run discarded: the first search of a process meets memory
  // the later ones find ready, and no pass's first position should pay for that alone.
  if (!set.positions.empty()) {
    Run discarded = search_once(net, options, set.positions.front().state, st.depth, false);
    if (seams.on_run) seams.on_run(discarded, 0, -1, false);
  }
  Measurement m;
  const std::size_t n = set.positions.size();
  for (int pass = 0; pass < st.passes; ++pass) {
    m.on.emplace_back();
    m.off.emplace_back();
    m.on.back().reserve(n);
    m.off.back().reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
      const GameState& s = set.positions[i].state;
      // The two ways in an order that alternates from position to position and pass to pass.
      const bool timed_first = (i + static_cast<std::size_t>(pass)) % 2 == 0;
      for (int k = 0; k < 2; ++k) {
        const bool timed = (k == 0) == timed_first;
        Run r = search_once(net, options, s, st.depth, timed);
        if (seams.on_run) seams.on_run(r, i, pass, timed);
        (timed ? m.on : m.off).back().push_back(std::move(r));
      }
    }
    std::fprintf(stderr, "fractal-evalshare: pass %d of %d done\n", pass + 1, st.passes);
  }
  const Summary sum = summarise(set.positions, m);
  const Closing c = closing(sum.refusals.size());
  const double seconds = std::chrono::duration<double>(Clock::now() - t0).count();
  print(out, h, sum, c, seconds);
  if (!st.json.empty()) write_json(st.json, h, sum, seconds);
  return c.status;
}

}  // namespace

// ---- the definitions ------------------------------------------------------------------------------

std::size_t bucket_of(std::size_t boards) noexcept { return boards < 50 ? 0 : boards < 100 ? 1 : boards < 200 ? 2 : 3; }

Settings read_settings(const std::vector<std::string>& args) {
  Settings st;
  bool depth_given = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view flag = args[i];
    if (flag == "--no-pin") {
      st.pin = false;
      continue;
    }
    if (i + 1 >= args.size()) throw std::invalid_argument(std::string(flag) + ": a value must follow (--help lists the options)");
    const std::string_view value = args[++i];
    if (flag == "--records") {
      st.records = value;
    } else if (flag == "--json") {
      st.json = value;
    } else if (flag == "--depth") {
      st.depth = whole_number<int>(flag, value, 1, fractal::kMaxPly);
      depth_given = true;
    } else if (flag == "--stride") {
      st.stride = whole_number<std::size_t>(flag, value, 1, std::size_t{1} << 30);
    } else if (flag == "--passes") {
      st.passes = whole_number<int>(flag, value, 1, 1000);
    } else if (flag == "--nodes") {
      st.nodes = whole_number<std::uint64_t>(flag, value, 1, std::uint64_t{1} << 40);
    } else if (flag == "--heuristics") {
      if (value != "on" && value != "off") throw std::invalid_argument("--heuristics: on or off");
      st.heuristics = value == "on";
    } else if (flag == "--switches") {
      st.switches = switch_list(value);
    } else if (flag == "--net") {
      if (value == "bootstrap") {
        st.bootstrap = true;
      } else if (value.starts_with("test:")) {
        st.bootstrap = false;
        st.seed = whole_number<std::uint64_t>(flag, value.substr(5), 0, ~std::uint64_t{0});
      } else {
        throw std::invalid_argument("--net: bootstrap or test:SEED");
      }
    } else if (flag == "--path") {
      fractal::Path p = fractal::Path::Scalar;
      if (!fractal::path_named(std::string(value).c_str(), p)) throw std::invalid_argument("--path: no kernel path is called that");
      if (!fractal::supported(p)) throw std::invalid_argument("--path: this machine does not run that path");
      st.path = p;
    } else {
      throw std::invalid_argument(std::string(flag) + ": not an option (--help lists them)");
    }
  }
  if (st.records.empty()) throw std::invalid_argument("--records DIR is required");
  if (!depth_given) throw std::invalid_argument("--depth D is required");
  return st;
}

bool* switch_named(fractal::SearchOptions& o, std::string_view name) noexcept {
  if (name == "history") return &o.history;
  if (name == "killers") return &o.killers;
  if (name == "reverse_futility") return &o.reverse_futility;
  if (name == "null_move") return &o.null_move;
  if (name == "iir") return &o.iir;
  if (name == "late_move_caps") return &o.late_move_caps;
  if (name == "lmr") return &o.lmr;
  if (name == "rank_pruning") return &o.rank_pruning;
  if (name == "branches_last_root") return &o.branches_last_root;
  if (name == "branches_last_below") return &o.branches_last_below;
  if (name == "neutral_landing") return &o.neutral_landing;
  if (name == "neutral_optional") return &o.neutral_optional;
  if (name == "root_mate_check") return &o.root_mate_check;
  return nullptr;
}

fractal::SearchOptions search_options(const Settings& st) {
  fractal::SearchOptions o;
  if (!st.heuristics) o.set_heuristics(false);
  for (const std::string& name : st.switches) {
    bool* sw = switch_named(o, name);
    if (sw == nullptr) throw std::invalid_argument("no switch of the heuristics is called " + name);
    *sw = true;
  }
  if (st.path) o.evaluator.path = st.path;
  if (st.nodes) o.node_limit = st.nodes;
  return o;
}

std::string options_text(const fractal::SearchOptions& o) {
  std::ostringstream s;
  const auto on = [](bool b) { return b ? "on" : "off"; };
  s << "generator_nodes " << o.generator_nodes << ", generator_stored " << o.generator_stored << ", detector_nodes " << o.detector_nodes
    << ", detector_stored " << o.detector_stored << ", root_detector_retries " << o.root_detector_retries << ", turn_finder "
    << fractal::turn_finder_use_name(o.turn_finder) << ", turn_finder_nodes " << o.turn_finder_nodes << ", turn_finder_conflicts "
    << o.turn_finder_conflicts << ", quiescence_generator_nodes " << o.quiescence_generator_nodes << ", candidate_limit "
    << on(o.candidate_limit) << ", node_limit " << (o.node_limit ? std::to_string(*o.node_limit) : std::string("none")) << ", eval_cache "
    << o.eval_cache << ", evaluator.path " << (o.evaluator.path ? fractal::path_name(*o.evaluator.path) : "default") << ", evaluator.counting "
    << on(o.evaluator.counting) << ", evaluator.scope " << fractal::scope_name(o.evaluator.scope) << ", table_entries " << o.table_entries
    << ", hint_replay " << on(o.hint_replay) << ", aspiration_delta " << o.aspiration_delta << ", aspiration_depth " << o.aspiration_depth
    << ", aspiration_widenings " << o.aspiration_widenings << ", new_generation " << on(o.new_generation) << ", deepen " << on(o.deepen)
    << ", pvs " << on(o.pvs) << ", quiescence_turns " << o.quiescence_turns << ", quiescence_captures " << o.quiescence_captures
    << ", quiescence_evasions " << o.quiescence_evasions << ", exchange_test " << on(o.exchange_test) << ", history " << on(o.history)
    << ", killers " << on(o.killers) << ", reverse_futility " << on(o.reverse_futility) << ", null_move " << on(o.null_move) << ", iir "
    << on(o.iir) << ", late_move_caps " << on(o.late_move_caps) << ", lmr " << on(o.lmr) << ", rank_pruning " << on(o.rank_pruning)
    << ", branches_last_root " << on(o.branches_last_root) << ", branches_last_below " << on(o.branches_last_below)
    << ", neutral_landing " << on(o.neutral_landing) << ", neutral_optional " << on(o.neutral_optional)
    << ", root_mate_check " << on(o.root_mate_check) << ", root_mate_nodes " << o.root_mate_nodes << ", root_mate_stored " << o.root_mate_stored
    << ", root_mate_total " << o.root_mate_total
    << ", history_max " << o.history_max << ", killer_moves " << o.killer_moves << ", rfp_depth " << o.rfp_depth << ", rfp_margin "
    << o.rfp_margin << ", null_min_depth " << o.null_min_depth << ", null_base " << o.null_base << ", null_divisor " << o.null_divisor
    << ", null_min_pieces " << o.null_min_pieces << ", iir_min_depth " << o.iir_min_depth << ", late_move_cap " << o.late_move_cap[0] << "/"
    << o.late_move_cap[1] << "/" << o.late_move_cap[2] << "/" << o.late_move_cap[3] << ", late_move_cap_pv_factor " << o.late_move_cap_pv_factor
    << ", rank_after " << o.rank_after << ", rank_base " << o.rank_base << ", rank_min_moves " << o.rank_min_moves << ", lmr_min_depth "
    << o.lmr_min_depth << ", lmr_after " << o.lmr_after << ", lmr_deep_depth " << o.lmr_deep_depth << ", lmr_deep_after " << o.lmr_deep_after
    << ", lmr_r " << o.lmr_r << ", lmr_deep_r " << o.lmr_deep_r << ", lmr_pv_less " << o.lmr_pv_less;
  return s.str();
}

PositionSet read_positions(const std::string& dir, std::size_t stride) {
  if (stride == 0) throw std::invalid_argument("read_positions: a stride of 0");
  PositionSet out;
  std::vector<std::filesystem::path> files;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    if (entry.is_regular_file() && entry.path().extension() == ".5dpgn") files.push_back(entry.path());
  }
  std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.filename().string() < b.filename().string(); });
  out.files = files.size();
  struct KeyHash {
    std::size_t operator()(const std::pair<std::uint64_t, int>& k) const noexcept {
      std::uint64_t h = kOffset;
      feed(h, k.first);
      feed(h, static_cast<std::uint64_t>(k.second));
      return static_cast<std::size_t>(h);
    }
  };
  std::unordered_set<std::pair<std::uint64_t, int>, KeyHash> seen;
  std::vector<Position> taken;
  for (const std::filesystem::path& path : files) {
    t5d::PgnRecord record = t5d::read_pgn(whole_file(path));
    if (record.unreadable) continue;
    std::vector<GameState> starts;
    try {
      t5d::PgnReplay replay(std::move(record));
      replay.set_check_ruling(t5d::CheckRuling::none());  // parse mode
      for (;;) {
        starts.push_back(replay.state());
        if (replay.finished()) break;
        replay.play_next();
      }
    } catch (const std::exception&) {
      continue;  // a record that does not replay to its end is left out, as the other tools do
    }
    ++out.replayed;
    for (std::size_t k = 0; k < starts.size(); ++k) {
      GameState& s = starts[k];
      const std::pair<std::uint64_t, int> key{s.zobrist(), t5d::index_of(s.to_move())};
      if (!seen.insert(key).second) continue;
      ++out.distinct;
      const std::size_t boards = s.multiverse().board_count();
      taken.push_back(Position{std::move(s), path.filename().string() + " turn start " + std::to_string(k), boards});
    }
  }
  out.positions = stride_by_bucket(std::move(taken), stride);
  return out;
}

std::vector<Position> stride_by_bucket(std::vector<Position> in_record_order, std::size_t stride) {
  if (stride == 0) throw std::invalid_argument("stride_by_bucket: a stride of 0");
  std::array<std::vector<Position>, kBuckets> buckets;
  for (Position& p : in_record_order) buckets[bucket_of(p.boards)].push_back(std::move(p));
  std::vector<Position> out;
  for (std::vector<Position>& b : buckets) {
    for (std::size_t i = 0; i < b.size(); i += stride) out.push_back(std::move(b[i]));
  }
  return out;
}

std::uint64_t evaluation_ns(const fractal::EvaluatorTimes& t) noexcept { return t.facts + t.records + t.leaving + t.head; }

Run search_once(const fractal::Net& net, const fractal::SearchOptions& options, const GameState& s, int depth, bool timed) {
  fractal::Search search(net, options);
  search.evaluator().set_timing(timed);
  const Clock::time_point a = Clock::now();
  const fractal::SearchOutcome out = search.run(s, depth);
  const Clock::time_point b = Clock::now();
  Run r;
  r.result = out.result;
  r.depth = out.depth;
  r.stopped = out.stopped;
  r.counters = out.counters;
  r.evaluator_evaluations = search.evaluator().stats().evaluations;
  r.timed = timed;
  r.search_ns = ns_between(a, b);
  r.phases = search.evaluator().times();
  r.eval_ns = evaluation_ns(r.phases);
  return r;
}

Spread spread_of(std::vector<double> values) {
  Spread s;
  if (values.empty()) {
    s.median = s.lowest = s.highest = std::nan("");
    return s;
  }
  std::sort(values.begin(), values.end());
  const std::size_t n = values.size();
  s.median = n % 2 == 1 ? values[n / 2] : 0.5 * (values[n / 2 - 1] + values[n / 2]);
  s.lowest = values.front();
  s.highest = values.back();
  return s;
}

Summary summarise(const std::vector<Position>& positions, const Measurement& m) {
  const std::size_t passes = m.on.size();
  if (passes == 0 || m.off.size() != passes) throw std::invalid_argument("summarise: no pass, or the timed and untimed passes differ in number");
  for (std::size_t p = 0; p < passes; ++p) {
    if (m.on[p].size() != positions.size() || m.off[p].size() != positions.size()) {
      throw std::invalid_argument("summarise: a pass whose runs do not number the positions");
    }
  }
  Summary sum;
  sum.checksum = kOffset;
  // Per bucket and pass: the timed and untimed search times and the evaluation time, in ns.
  struct Sums {
    double on = 0;
    double off = 0;
    double eval = 0;
  };
  std::vector<std::array<Sums, kBuckets + 1>> sums(passes);
  for (std::size_t i = 0; i < positions.size(); ++i) {
    const Position& pos = positions[i];
    const Run& first = m.on[0][i];
    // The same search every pass, both ways; each run's own faults.
    for (std::size_t p = 0; p < passes; ++p) {
      for (const bool timed : {true, false}) {
        const Run& r = timed ? m.on[p][i] : m.off[p][i];
        const std::string way = std::string(timed ? "timed" : "untimed");
        if (r.timed != timed) sum.refusals.push_back("position " + std::to_string(i) + " (" + pos.where + "): pass " + std::to_string(p + 1) + ", the " + way + " run was not made " + way);
        const std::string fault = run_fault(r);
        if (!fault.empty()) sum.refusals.push_back("position " + std::to_string(i) + " (" + pos.where + "): pass " + std::to_string(p + 1) + ", " + fault);
        if (p == 0 && timed) continue;
        const std::string d = run_difference(first, r);
        if (!d.empty()) {
          sum.refusals.push_back("position " + std::to_string(i) + " (" + pos.where + "): pass " + std::to_string(p + 1) + ", " + way +
                                 ", differs from pass 1, timed, in " + d);
        }
      }
    }
    feed(sum.checksum, static_cast<std::uint64_t>(static_cast<std::int64_t>(first.result.value)));
    feed(sum.checksum, static_cast<std::uint64_t>(first.result.bound));
    feed(sum.checksum, first.result.proven ? 1 : 0);
    feed(sum.checksum, first.counters.nodes);
    feed(sum.checksum, first.counters.evaluations);
    feed(sum.checksum, first.stopped ? 1 : 0);
    const std::size_t b = bucket_of(pos.boards);
    if (first.stopped) {
      ++sum.buckets[b].cut_short;
      ++sum.buckets[kAll].cut_short;
      sum.cut_short.push_back("position " + std::to_string(i) + " (" + pos.where + "): " + std::to_string(pos.boards) + " boards, " +
                              std::to_string(first.counters.nodes) + " nodes, stopped at depth " + std::to_string(first.depth));
      continue;
    }
    for (const std::size_t into : {b, kAll}) {
      BucketFigures& f = sum.buckets[into];
      ++f.positions;
      f.nodes += first.counters.nodes;
      f.evaluations += first.counters.evaluations;
      for (std::size_t p = 0; p < passes; ++p) {
        sums[p][into].on += static_cast<double>(m.on[p][i].search_ns);
        sums[p][into].off += static_cast<double>(m.off[p][i].search_ns);
        sums[p][into].eval += static_cast<double>(m.on[p][i].eval_ns);
      }
    }
  }
  for (std::size_t b = 0; b <= kBuckets; ++b) {
    BucketFigures& f = sum.buckets[b];
    f.evaluations_a_node = ratio(static_cast<double>(f.evaluations), static_cast<double>(f.nodes));
    std::vector<double> on, off, eval, share, cost, less;
    for (std::size_t p = 0; p < passes; ++p) {
      const Sums& x = sums[p][b];
      if (f.positions == 0) continue;
      on.push_back(x.on * 1e-9);
      off.push_back(x.off * 1e-9);
      eval.push_back(x.eval * 1e-9);
      share.push_back(ratio(x.eval, x.on));
      cost.push_back(ratio(x.on - x.off, x.off));
      less.push_back(ratio(x.eval - (x.on - x.off), x.off));
    }
    f.search_s = spread_of(on);
    f.untimed_s = spread_of(off);
    f.eval_s = spread_of(eval);
    f.share = spread_of(share);
    f.clock_cost = spread_of(cost);
    f.share_less_clock = spread_of(less);
  }
  return sum;
}

Closing closing(std::size_t refusals) {
  Closing c;
  c.line = "refusals: " + std::to_string(refusals);
  c.status = refusals > 0 ? 1 : 0;
  return c;
}

double clock_read_ns(std::size_t reads) {
  return clock_read_ns_of([] { return Clock::now(); }, reads);
}

int run_program(const std::vector<std::string>& args, std::FILE* out, const Seams& seams) {
  try {
    return run(args, out, seams);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fractal-evalshare: %s\n", e.what());
    return 2;
  }
}

}  // namespace fractal_evalshare

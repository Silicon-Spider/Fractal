// tools/bench/fractal_evalcost.cpp - fractal-evalcost: what an evaluation costs, by bucket,
// and the attack channel's share of it (docs/SPEC.md 8.5 and 12.1, NM6; arm NX4). New code,
// written for Fractal. It measures as tools/bench/fractal_legality.cpp does - the same
// positions and buckets, P passes and the median, one pinned thread, the build's flags
// printed - over Fractal's own evaluation (include/fractal: relations.hpp, eval.hpp,
// evaluator.hpp, kernels.hpp, net.hpp) and the copied engine's public headers. It holds no
// rule and no evaluation of its own: every fact is movegen's, through relations.hpp, and
// every score a net's.
//
//   fractal-evalcost --records DIR [--passes P] [--path scalar|avx2|avx512|neon]
//                    [--net test:SEED|bootstrap] [--stride N] [--cache N] [--json FILE]
//                    [--no-pin]
//
// POSITIONS: every distinct turn start of the *.5dpgn records in DIR that replay to the end
// in parse mode, bucketed by board count (under 50, 50-99, 100-199, 200+), as fractal-legality
// takes them: the files in name order, each game's turn starts in the order played, a
// position kept where it first appears. That is RECORD ORDER. --stride N keeps every N-th
// position of a bucket.
//
// WHAT IS TIMED, per bucket, on one thread. Each figure is P passes over the bucket's
// positions; a pass's figure is its time over its positions, and the median pass is given in
// nanoseconds a position, with the lowest and highest pass beside it. Inside the clock is the
// loop over the positions and the calls named, nothing else: what is made beforehand - the
// positions, the net, an evaluator and its cache - is not. Within a pass the measures run in
// turn, the three scopes in an order rotated from pass to pass (and the scan's two likewise).
//
//  1. SCAN: fractal::relation_facts(position, facts, scratch, scope), with attacks alone and
//     with attacks and defences: the passed multiverses built, movegen on every head for both
//     colours, the facts appended. One facts list and scratch, reused, as an evaluator's.
//  2. EVALUATOR: Evaluator::evaluate on each position, under each scope (none, attacks alone,
//     attacks and defences), on one kernel path, counting off, timers off. AS MET: a fresh
//     evaluator, its cache empty, carried through the bucket's positions in record order, as
//     a search moving along lines meets them. WARM: the same evaluator, its cache as that pass
//     left it, over the same positions again. The cache holds --cache entries; its hit rate in
//     each is printed (the last pass's: every pass does the same work).
//  3. STAGES: the evaluations of 2, as met and warm, again, with the evaluator's own timers on
//     (Evaluator::set_timing: the steady clock read five times an evaluation, which costs a
//     little, so 2's totals are taken with them off): reading the facts; the records (each
//     board's record from the cache or built, a head's on-board relation part where it is
//     computed); the rows leaving each board; pooling and the head. Each stage's median over
//     the passes, and the total with the timers on.
//  4. FROM SCRATCH: fractal::evaluate(net, position), attacks and defences: the facts read,
//     the inputs built in fresh memory, every board's record computed, scalar arithmetic.
//  5. DERIVED, from the medians: the attack channel's cost, as met and warm, as the evaluator
//     with attacks alone less the evaluator with none, and with attacks and defences less none.
//
// COUNTED, not timed, in one reading of each position before the passes: the facts a position
// under each scope, the full reading's split into attacks, defences onto heads and defences onto
// history boards, and what each reading asked of movegen (relations.hpp, MovegenCounts).

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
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

#include "fractal/eval.hpp"
#include "fractal/evaluator.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/pgn.hpp"
#include "t5d/state.hpp"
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

namespace {

using Clock = std::chrono::steady_clock;
using fractal::RelationScope;

std::atomic<std::uint64_t> g_sink{0};

double seconds_since(Clock::time_point t0) { return std::chrono::duration<double>(Clock::now() - t0).count(); }

// ---- options ------------------------------------------------------------------------------

struct Options {
  std::string records;
  std::string json;
  int passes = 5;
  int stride = 1;
  std::size_t cache = 16384;  // fractal-relhist's and the tests' large cache
  std::optional<fractal::Path> path;
  bool bootstrap = false;
  std::uint64_t seed = 1;
  bool pin = true;
};

void usage(std::FILE* f) {
  std::fputs(
      "fractal-evalcost: what an evaluation costs by bucket, and the attack channel's share (NM6; one thread).\n"
      "  --records DIR     the *.5dpgn records whose turn starts are measured (required)\n"
      "  --passes P        passes over each bucket per figure (default 5; the median kept, the lowest and\n"
      "                    highest beside it)\n"
      "  --path NAME       the evaluator's kernel path: scalar, avx2, avx512 or neon (default: the widest\n"
      "                    this machine runs; FRACTAL_SIMD is not read)\n"
      "  --net NAME        test:SEED, a seeded test net (default test:1), or bootstrap\n"
      "  --stride N        keep every N-th position of a bucket (default 1)\n"
      "  --cache N         entries in each evaluator's content cache (default 16384)\n"
      "  --json FILE       write every figure as JSON\n"
      "  --no-pin          do not pin the thread to a logical processor or raise its priority\n",
      f);
}

// The whole number `text` spells, all of it, within [lowest, highest]; `option` names it in
// the complaint.
template <class Int>
Int parse_whole(std::string_view option, std::string_view text, Int lowest, Int highest) {
  Int v{};
  const std::from_chars_result got = std::from_chars(text.data(), text.data() + text.size(), v);
  const bool whole = got.ec == std::errc{} && got.ptr == text.data() + text.size();
  if (!whole || v < lowest || v > highest) {
    std::ostringstream why;
    why << option << ": wants a whole number in " << lowest << ".." << highest << ", not '" << text << "'";
    throw std::invalid_argument(why.str());
  }
  return v;
}

Options parse_options(int argc, char** argv) {
  Options o;
  const std::vector<std::string_view> words(argv + 1, argv + argc);
  std::size_t k = 0;
  // The word after option `words[k]`, which it takes as its value.
  const auto operand = [&words, &k]() {
    if (k + 1 == words.size()) throw std::invalid_argument(std::string(words[k]) + " needs a value after it");
    k += 1;
    return words[k];
  };
  for (; k < words.size(); ++k) {
    const std::string_view word = words[k];
    if (word == "--help" || word == "-h") {
      usage(stdout);
      std::exit(0);
    }
    if (word == "--no-pin") {
      o.pin = false;
      continue;
    }
    if (word == "--records") {
      o.records = std::string(operand());
    } else if (word == "--json") {
      o.json = std::string(operand());
    } else if (word == "--passes") {
      o.passes = parse_whole<int>(word, operand(), 1, 1000);
    } else if (word == "--stride") {
      o.stride = parse_whole<int>(word, operand(), 1, 1'000'000'000);
    } else if (word == "--cache") {
      o.cache = parse_whole<std::size_t>(word, operand(), 1, std::size_t{1} << 28);
    } else if (word == "--path") {
      const std::string name(operand());
      fractal::Path p = fractal::Path::Scalar;
      if (!fractal::path_named(name.c_str(), p)) throw std::invalid_argument("--path: no path is named '" + name + "'");
      o.path = p;
    } else if (word == "--net") {
      const std::string_view n = operand();
      constexpr std::string_view kTest = "test:";
      if (n == "bootstrap") {
        o.bootstrap = true;
      } else if (n.starts_with(kTest)) {
        o.seed = parse_whole<std::uint64_t>(word, n.substr(kTest.size()), 0, ~std::uint64_t{0});
        o.bootstrap = false;
      } else {
        throw std::invalid_argument("--net: test:SEED or bootstrap, not '" + std::string(n) + "'");
      }
    } else {
      throw std::invalid_argument("unknown option '" + std::string(word) + "' (--help lists them)");
    }
  }
  if (o.records.empty()) throw std::invalid_argument("--records DIR is required");
  return o;
}

// ---- the thread -------------------------------------------------------------------------------

struct Pinning {
  bool pinned = false;
  int cpu = -1;
  bool priority_raised = false;
};

// Logical processor 2 where there are more than two (0 otherwise), as fractal-legality pins;
// on Windows the thread's priority raised to above normal. Linux leaves the priority alone.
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

// ---- positions --------------------------------------------------------------------------------

struct Bucket {
  const char* name;
  std::size_t lo;
  std::size_t hi;  // 0: open
  std::vector<t5d::GameState> positions;
};

struct Positions {
  std::vector<Bucket> buckets;
  std::size_t files = 0;
  std::size_t replayed = 0;  // records that replay to the end in parse mode
  std::size_t distinct = 0;  // distinct turn starts, before the stride
  std::uint64_t checksum = 0xCBF29CE484222325ull;  // FNV-1a over each kept key, in record order
  double seconds = 0;
};

void feed(std::uint64_t& h, std::uint64_t v) {
  for (int i = 0; i < 8; ++i) {
    h ^= (v >> (8 * i)) & 0xFFu;
    h *= 0x100000001B3ull;
  }
}

std::string whole_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path.string());
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

Positions load(const std::string& dir, int stride) {
  const Clock::time_point t0 = Clock::now();
  Positions out;
  out.buckets = {{"<50", 0, 49, {}}, {"50-99", 50, 99, {}}, {"100-199", 100, 199, {}}, {"200+", 200, 0, {}}};
  std::vector<std::filesystem::path> files;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    if (entry.is_regular_file() && entry.path().extension() == ".5dpgn") files.push_back(entry.path());
  }
  std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.filename().string() < b.filename().string(); });
  out.files = files.size();
  struct KeyHash {
    std::size_t operator()(const std::pair<std::uint64_t, int>& k) const noexcept {
      std::uint64_t h = 0xCBF29CE484222325ull;
      feed(h, k.first);
      feed(h, static_cast<std::uint64_t>(k.second));
      return static_cast<std::size_t>(h);
    }
  };
  std::unordered_set<std::pair<std::uint64_t, int>, KeyHash> seen;
  for (const std::filesystem::path& path : files) {
    t5d::PgnRecord record = t5d::read_pgn(whole_file(path));
    if (record.unreadable) continue;
    std::vector<t5d::GameState> starts;
    try {
      t5d::PgnReplay replay(std::move(record));
      replay.set_check_ruling(t5d::CheckRuling::none());  // parse mode
      for (;;) {
        starts.push_back(replay.state());
        if (replay.finished()) break;
        replay.play_next();
      }
    } catch (const std::exception&) {
      continue;
    }
    ++out.replayed;
    for (t5d::GameState& s : starts) {
      const std::pair<std::uint64_t, int> key{s.zobrist(), t5d::index_of(s.to_move())};
      if (!seen.insert(key).second) continue;
      ++out.distinct;
      feed(out.checksum, key.first);
      feed(out.checksum, static_cast<std::uint64_t>(key.second));
      const std::size_t boards = s.multiverse().board_count();
      for (Bucket& b : out.buckets) {
        if (b.hi == 0 || boards <= b.hi) {
          b.positions.push_back(std::move(s));
          break;
        }
      }
    }
  }
  if (stride > 1) {
    for (Bucket& b : out.buckets) {
      std::vector<t5d::GameState> kept;
      for (std::size_t i = 0; i < b.positions.size(); i += static_cast<std::size_t>(stride)) kept.push_back(std::move(b.positions[i]));
      b.positions = std::move(kept);
    }
  }
  out.seconds = seconds_since(t0);
  return out;
}

// ---- figures ----------------------------------------------------------------------------------

// A figure's passes, in nanoseconds a position, and their median, lowest and highest.
struct Spread {
  std::vector<double> passes;
  double median = std::nan("");
  double lowest = std::nan("");
  double highest = std::nan("");
};

void settle(Spread& s) {
  if (s.passes.empty()) return;
  std::vector<double> v = s.passes;
  std::sort(v.begin(), v.end());
  const std::size_t n = v.size();
  s.median = n % 2 == 1 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
  s.lowest = v.front();
  s.highest = v.back();
}

// Times body(i) over [0, n) once: nanoseconds a position.
template <class Body>
double one_pass(std::size_t n, Body&& body) {
  std::uint64_t sink = 0;
  const Clock::time_point t0 = Clock::now();
  for (std::size_t i = 0; i < n; ++i) sink += body(i);
  const Clock::time_point t1 = Clock::now();
  g_sink.fetch_add(sink, std::memory_order_relaxed);
  return std::chrono::duration<double, std::nano>(t1 - t0).count() / static_cast<double>(n);
}

constexpr std::array<RelationScope, 3> kScopes = {RelationScope::None, RelationScope::AttacksAlone,
                                                  RelationScope::AttacksAndDefences};
constexpr std::size_t kStages = 5;  // the total with timers on, then the four phases
constexpr std::array<const char*, kStages> kStageNames = {"total, timers on", "facts", "records", "leaving rows",
                                                          "pooling and head"};

struct ScopeResult {
  RelationScope scope = RelationScope::AttacksAndDefences;
  Spread as_met;
  Spread warm;
  fractal::EvaluatorStats met_stats;   // the last pass's
  fractal::EvaluatorStats warm_stats;  // the last pass's
  std::array<Spread, kStages> stages_met;
  std::array<Spread, kStages> stages_warm;
};

struct BucketResult {
  std::string name;
  std::size_t positions = 0;
  double mean_boards = 0;
  double mean_timelines = 0;
  double mean_active = 0;
  // Counted, a position.
  double facts_alone = 0;
  double facts_full = 0;
  double attacks = 0;
  double defences_heads = 0;
  double defences_history = 0;
  fractal::MovegenCounts counts_alone;  // summed over the positions
  fractal::MovegenCounts counts_full;
  // Timed.
  Spread scan_alone;
  Spread scan_full;
  std::array<ScopeResult, 3> scopes;  // kScopes' order
  Spread scratch;
  double seconds = 0;
};

struct Setup {
  const fractal::Net* net = nullptr;
  fractal::Path path = fractal::Path::Scalar;
  std::size_t cache = 0;
  int passes = 1;
};

std::array<double, kStages> stage_ns(double total, const fractal::EvaluatorTimes& t, std::size_t n) {
  const double d = static_cast<double>(n);
  return {total, static_cast<double>(t.facts) / d, static_cast<double>(t.records) / d, static_cast<double>(t.leaving) / d,
          static_cast<double>(t.head) / d};
}

BucketResult measure(const Bucket& bucket, const Setup& setup) {
  const Clock::time_point t0 = Clock::now();
  BucketResult out;
  out.name = bucket.name;
  const std::vector<t5d::GameState>& ps = bucket.positions;
  const std::size_t n = ps.size();
  out.positions = n;
  if (n == 0) return out;

  // Counted: one untimed reading of each position under each scope.
  std::vector<fractal::RelationFact> facts;
  fractal::RelationScratch alone;
  fractal::RelationScratch full;
  for (const t5d::GameState& s : ps) {
    const t5d::Multiverse& mv = s.multiverse();
    out.mean_boards += static_cast<double>(mv.board_count());
    out.mean_timelines += static_cast<double>(mv.timeline_count());
    out.mean_active += static_cast<double>(mv.timeline_count() - static_cast<int>(s.inactive_timelines().size()));
    fractal::relation_facts(s, facts, alone, RelationScope::AttacksAlone);
    out.facts_alone += static_cast<double>(facts.size());
    fractal::relation_facts(s, facts, full, RelationScope::AttacksAndDefences);
    out.facts_full += static_cast<double>(facts.size());
    for (const fractal::RelationFact& f : facts) {
      if (!f.defence()) {
        out.attacks += 1.0;
      } else if (f.victim_on_head) {
        out.defences_heads += 1.0;
      } else {
        out.defences_history += 1.0;
      }
    }
  }
  out.counts_alone = alone.counts;
  out.counts_full = full.counts;
  const double dn = static_cast<double>(n);
  for (double* x : {&out.mean_boards, &out.mean_timelines, &out.mean_active, &out.facts_alone, &out.facts_full, &out.attacks,
                    &out.defences_heads, &out.defences_history}) {
    *x /= dn;
  }

  for (std::size_t k = 0; k < kScopes.size(); ++k) out.scopes[k].scope = kScopes[k];
  fractal::RelationScratch scratch;
  for (int pass = 0; pass < setup.passes; ++pass) {
    const auto p = static_cast<std::size_t>(pass);
    // 1. The scan, with attacks alone and with defences, in turn.
    for (std::size_t j = 0; j < 2; ++j) {
      const bool with_defences = (j + p) % 2 == 1;
      const RelationScope scope = with_defences ? RelationScope::AttacksAndDefences : RelationScope::AttacksAlone;
      const double ns = one_pass(n, [&](std::size_t i) {
        fractal::relation_facts(ps[i], facts, scratch, scope);
        return static_cast<std::uint64_t>(facts.size());
      });
      (with_defences ? out.scan_full : out.scan_alone).passes.push_back(ns);
    }
    // 2. The evaluator under each scope, as met then warm, timers off.
    for (std::size_t j = 0; j < kScopes.size(); ++j) {
      ScopeResult& r = out.scopes[(j + p) % kScopes.size()];
      fractal::EvaluatorOptions options;
      options.path = setup.path;
      options.scope = r.scope;
      fractal::Evaluator ev(*setup.net, setup.cache, options);
      const auto evaluate_at = [&](std::size_t i) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(ev.evaluate(ps[i]).score)); };
      r.as_met.passes.push_back(one_pass(n, evaluate_at));
      r.met_stats = ev.stats();
      ev.reset_stats();
      r.warm.passes.push_back(one_pass(n, evaluate_at));
      r.warm_stats = ev.stats();
    }
    // 3. The same with the evaluator's timers on.
    for (std::size_t j = 0; j < kScopes.size(); ++j) {
      ScopeResult& r = out.scopes[(j + p) % kScopes.size()];
      fractal::EvaluatorOptions options;
      options.path = setup.path;
      options.scope = r.scope;
      fractal::Evaluator ev(*setup.net, setup.cache, options);
      ev.set_timing(true);
      const auto evaluate_at = [&](std::size_t i) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(ev.evaluate(ps[i]).score)); };
      const double met = one_pass(n, evaluate_at);
      const std::array<double, kStages> met_split = stage_ns(met, ev.times(), n);
      ev.reset_stats();
      const double warm = one_pass(n, evaluate_at);
      const std::array<double, kStages> warm_split = stage_ns(warm, ev.times(), n);
      for (std::size_t s = 0; s < kStages; ++s) {
        r.stages_met[s].passes.push_back(met_split[s]);
        r.stages_warm[s].passes.push_back(warm_split[s]);
      }
    }
    // 4. From scratch.
    out.scratch.passes.push_back(one_pass(n, [&](std::size_t i) {
      return static_cast<std::uint64_t>(static_cast<std::uint32_t>(fractal::evaluate(*setup.net, ps[i]).score));
    }));
  }
  settle(out.scan_alone);
  settle(out.scan_full);
  settle(out.scratch);
  for (ScopeResult& r : out.scopes) {
    settle(r.as_met);
    settle(r.warm);
    for (Spread& s : r.stages_met) settle(s);
    for (Spread& s : r.stages_warm) settle(s);
  }
  out.seconds = seconds_since(t0);
  return out;
}

// ---- printing ---------------------------------------------------------------------------------

// x rounded to a whole number, its thousands grouped: "12,345"; "-" for no figure.
std::string grouped(double x) {
  if (std::isnan(x)) return "-";
  const long long v = std::llround(x);
  const std::string digits = std::to_string(v < 0 ? -v : v);
  std::string out;
  for (std::size_t i = 0; i < digits.size(); ++i) {
    if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
    out += digits[i];
  }
  return v < 0 ? "-" + out : out;
}

// x with `places` digits after the point.
std::string fixed(double x, int places) {
  std::ostringstream text;
  text << std::fixed << std::setprecision(places) << x;
  return text.str();
}

// part as a share of whole, in per cent to a tenth; "-" when whole is nothing.
std::string percent(std::uint64_t part, std::uint64_t whole) {
  if (whole == 0) return "-";
  const double share = static_cast<double>(part) / static_cast<double>(whole);
  return fixed(share * 100.0, 1) + "%";
}

double per(std::uint64_t total, std::size_t n) { return n == 0 ? 0.0 : static_cast<double>(total) / static_cast<double>(n); }

const ScopeResult& scope_result(const BucketResult& r, RelationScope s) {
  for (const ScopeResult& x : r.scopes) {
    if (x.scope == s) return x;
  }
  throw std::logic_error("no such scope");
}

// The attack channel: an evaluator's median less the evaluator's with no relations.
double channel(const BucketResult& r, RelationScope s, bool warm) {
  const ScopeResult& with = scope_result(r, s);
  const ScopeResult& none = scope_result(r, RelationScope::None);
  return warm ? with.warm.median - none.warm.median : with.as_met.median - none.as_met.median;
}

std::string stats_note(const fractal::EvaluatorStats& st, std::size_t n) {
  return percent(st.hits, st.lookups) + " of " + fixed(per(st.lookups, n), 1) + " records a position hit; " +
         fixed(per(st.movegen.calls, n), 2) + " movegen calls, " + fixed(per(st.movegen.defence_records, n), 1) +
         " defence records a position";
}

struct Header {
  std::string records;
  const Positions* positions = nullptr;
  std::string net;
  fractal::Path path = fractal::Path::Scalar;
  bool path_given = false;
  std::size_t cache = 0;
  int passes = 1;
  int stride = 1;
  Pinning pinning;
  bool pin_asked = true;
};

std::string supported_paths() {
  std::string s;
  for (const fractal::Path p : {fractal::Path::Scalar, fractal::Path::Avx2, fractal::Path::Avx512, fractal::Path::Neon}) {
    if (fractal::supported(p)) s += std::string(s.empty() ? "" : " ") + fractal::path_name(p);
  }
  return s;
}

std::string thread_text(const Header& h) {
  if (!h.pin_asked) return "not pinned (--no-pin), priority as given";
  std::string s = h.pinning.pinned ? "pinned to logical processor " + std::to_string(h.pinning.cpu) : "not pinned (the request failed)";
  s += h.pinning.priority_raised ? ", priority raised to above normal" : ", priority as given";
  return s;
}

void print(const std::vector<BucketResult>& results, const Header& h, double total_seconds) {
  const Positions& pos = *h.positions;
  std::printf("fractal-evalcost: %s %s, %s\n", FRACTAL_COMPILER, FRACTAL_BUILD_TYPE, FRACTAL_CXX_FLAGS);
  std::printf("records: %s: %zu files, %zu replay to the end in parse mode, %zu distinct turn starts (checksum %llu); "
              "stride %d\n",
              h.records.c_str(), pos.files, pos.replayed, pos.distinct, static_cast<unsigned long long>(pos.checksum), h.stride);
  std::printf("net %s; kernel path %s (%s; supported here: %s); counting off; a content cache of %s entries an evaluator "
              "(a record is %zu bytes)\n",
              h.net.c_str(), fractal::path_name(h.path), h.path_given ? "--path" : "the widest this machine runs",
              supported_paths().c_str(), grouped(static_cast<double>(h.cache)).c_str(), sizeof(fractal::PerBoardRecord));
  std::printf("%d passes a figure: the median pass, in nanoseconds a position, with the lowest and highest beside it; "
              "one thread, %s\n",
              h.passes, thread_text(h).c_str());
  std::printf("Evaluator totals with its timers off; the stages in passes of their own with the timers on. As met: a fresh "
              "evaluator through the bucket in record order; warm: the same evaluator over it again.\n");

  for (const BucketResult& r : results) {
    if (r.positions == 0) continue;
    const std::size_t n = r.positions;
    std::printf("\n== %s boards: %s turn starts; means: %s boards, %s timelines, %s active ==\n\n", r.name.c_str(),
                grouped(static_cast<double>(n)).c_str(), fixed(r.mean_boards, 1).c_str(), fixed(r.mean_timelines, 2).c_str(),
                fixed(r.mean_active, 2).c_str());
    std::printf("| Measure | Median ns | Lowest | Highest | Counted |\n| --- | ---: | ---: | ---: | --- |\n");
    const auto row = [](const std::string& name, const Spread& s, const std::string& note) {
      std::printf("| %s | %s | %s | %s | %s |\n", name.c_str(), grouped(s.median).c_str(), grouped(s.lowest).c_str(),
                  grouped(s.highest).c_str(), note.c_str());
    };
    row("Scan, attacks alone", r.scan_alone,
        fixed(r.facts_alone, 1) + " facts; " + fixed(per(r.counts_alone.calls, n), 2) + " movegen calls, " +
            fixed(per(r.counts_alone.defence_records, n), 1) + " defence records, " +
            fixed(per(r.counts_alone.passed_multiverses, n), 2) + " passed multiverses");
    row("Scan, attacks and defences", r.scan_full,
        fixed(r.facts_full, 1) + " facts: " + fixed(r.attacks, 1) + " attacks, " + fixed(r.defences_heads, 1) +
            " defences onto heads, " + fixed(r.defences_history, 1) + " onto history; " +
            fixed(per(r.counts_full.calls, n), 2) + " movegen calls, " + fixed(per(r.counts_full.defence_records, n), 1) +
            " defence records");
    for (const ScopeResult& s : r.scopes) {
      const std::string name = std::string("Evaluator, ") + (s.scope == RelationScope::None ? "no relations" : fractal::scope_name(s.scope));
      row(name + ", as met", s.as_met, stats_note(s.met_stats, n));
      row(name + ", warm", s.warm, stats_note(s.warm_stats, n));
    }
    row("From scratch (fractal::evaluate), attacks and defences", r.scratch, "");
    std::printf("\n| The attack channel | As met, ns | Warm, ns |\n| --- | ---: | ---: |\n");
    std::printf("| Attacks alone less none | %s | %s |\n", grouped(channel(r, RelationScope::AttacksAlone, false)).c_str(),
                grouped(channel(r, RelationScope::AttacksAlone, true)).c_str());
    std::printf("| Attacks and defences less none | %s | %s |\n", grouped(channel(r, RelationScope::AttacksAndDefences, false)).c_str(),
                grouped(channel(r, RelationScope::AttacksAndDefences, true)).c_str());
    std::printf("\n| Stages, timers on, median ns | Total | Facts | Records | Leaving rows | Pooling and head |\n"
                "| --- | ---: | ---: | ---: | ---: | ---: |\n");
    for (const ScopeResult& s : r.scopes) {
      for (const bool warm : {false, true}) {
        const std::array<Spread, kStages>& st = warm ? s.stages_warm : s.stages_met;
        std::printf("| %s, %s | %s | %s | %s | %s | %s |\n", s.scope == RelationScope::None ? "no relations" : fractal::scope_name(s.scope),
                    warm ? "warm" : "as met", grouped(st[0].median).c_str(), grouped(st[1].median).c_str(),
                    grouped(st[2].median).c_str(), grouped(st[3].median).c_str(), grouped(st[4].median).c_str());
      }
    }
  }

  for (const bool warm : {false, true}) {
    std::printf("\nBy bucket, %s, median ns a position:\n\n", warm ? "warm" : "as met");
    std::printf("| Boards | Positions | No relations | Attacks alone | Attacks and defences | Channel, attacks alone | "
                "Channel, with defences | From scratch |\n| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n");
    for (const BucketResult& r : results) {
      if (r.positions == 0) continue;
      const auto median = [&](RelationScope s) {
        const ScopeResult& x = scope_result(r, s);
        return warm ? x.warm.median : x.as_met.median;
      };
      std::printf("| %s | %s | %s | %s | %s | %s | %s | %s |\n", r.name.c_str(), grouped(static_cast<double>(r.positions)).c_str(),
                  grouped(median(RelationScope::None)).c_str(), grouped(median(RelationScope::AttacksAlone)).c_str(),
                  grouped(median(RelationScope::AttacksAndDefences)).c_str(),
                  grouped(channel(r, RelationScope::AttacksAlone, warm)).c_str(),
                  grouped(channel(r, RelationScope::AttacksAndDefences, warm)).c_str(), grouped(r.scratch.median).c_str());
    }
  }
  std::printf("\nrun: %.1f s, of which %.1f s reading the records (sink %llu)\n", total_seconds, pos.seconds,
              static_cast<unsigned long long>(g_sink.load()));
}

// ---- JSON -------------------------------------------------------------------------------------

std::string num(double x) {
  if (!std::isfinite(x)) return "null";
  std::ostringstream s;
  s.precision(10);
  s << x;
  return s.str();
}

std::string spread_json(const Spread& s) {
  std::string out = "{\"median\": " + num(s.median) + ", \"lowest\": " + num(s.lowest) + ", \"highest\": " + num(s.highest) +
                    ", \"passes\": [";
  for (std::size_t i = 0; i < s.passes.size(); ++i) out += (i == 0 ? "" : ", ") + num(s.passes[i]);
  return out + "]}";
}

std::string counts_json(const fractal::MovegenCounts& c) {
  return "{\"readings\": " + std::to_string(c.readings) + ", \"calls\": " + std::to_string(c.calls) +
         ", \"defence_requests\": " + std::to_string(c.defence_requests) + ", \"defence_records\": " +
         std::to_string(c.defence_records) + ", \"passed_multiverses\": " + std::to_string(c.passed_multiverses) + "}";
}

std::string stats_json(const fractal::EvaluatorStats& s) {
  return "{\"evaluations\": " + std::to_string(s.evaluations) + ", \"lookups\": " + std::to_string(s.lookups) +
         ", \"hits\": " + std::to_string(s.hits) + ", \"misses\": " + std::to_string(s.misses) +
         ", \"built_from_parent\": " + std::to_string(s.built_from_parent) + ", \"built_from_scratch\": " +
         std::to_string(s.built_from_scratch) + ", \"evictions\": " + std::to_string(s.evictions) +
         ", \"relations_computed\": " + std::to_string(s.relations_computed) + ", \"relations_reused\": " +
         std::to_string(s.relations_reused) + ", \"movegen\": " + counts_json(s.movegen) + "}";
}

std::string quoted(const std::string& s) {
  std::string out = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char buf[8];
      std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
      out += buf;
    } else {
      out += c;
    }
  }
  return out + "\"";
}

void write_json(const std::string& file, const std::vector<BucketResult>& results, const Header& h, double total_seconds) {
  const Positions& pos = *h.positions;
  std::ofstream out(file, std::ios::binary);
  if (!out) throw std::runtime_error("cannot write " + file);
  out << "{\n  \"tool\": \"fractal-evalcost\",\n  \"compiler\": " << quoted(FRACTAL_COMPILER) << ",\n  \"build\": "
      << quoted(FRACTAL_BUILD_TYPE) << ",\n  \"flags\": " << quoted(FRACTAL_CXX_FLAGS) << ",\n  \"records\": " << quoted(h.records)
      << ",\n  \"files\": " << pos.files << ",\n  \"replayed\": " << pos.replayed << ",\n  \"distinct_turn_starts\": " << pos.distinct
      << ",\n  \"positions_checksum\": \"" << pos.checksum << "\",\n  \"stride\": " << h.stride << ",\n  \"net\": " << quoted(h.net)
      << ",\n  \"path\": " << quoted(fractal::path_name(h.path)) << ",\n  \"path_given\": " << (h.path_given ? "true" : "false")
      << ",\n  \"supported_paths\": " << quoted(supported_paths()) << ",\n  \"cache_entries\": " << h.cache
      << ",\n  \"record_bytes\": " << sizeof(fractal::PerBoardRecord) << ",\n  \"passes\": " << h.passes
      << ",\n  \"pinned\": " << (h.pinning.pinned ? "true" : "false") << ",\n  \"cpu\": " << h.pinning.cpu
      << ",\n  \"priority_raised\": " << (h.pinning.priority_raised ? "true" : "false") << ",\n  \"seconds\": " << num(total_seconds)
      << ",\n  \"seconds_reading_records\": " << num(pos.seconds) << ",\n  \"buckets\": [";
  bool first = true;
  for (const BucketResult& r : results) {
    if (r.positions == 0) continue;
    out << (first ? "\n" : ",\n") << "    {\"name\": " << quoted(r.name) << ", \"positions\": " << r.positions
        << ", \"seconds\": " << num(r.seconds) << ",\n     \"mean_boards\": " << num(r.mean_boards)
        << ", \"mean_timelines\": " << num(r.mean_timelines) << ", \"mean_active_timelines\": " << num(r.mean_active)
        << ",\n     \"facts\": {\"attacks_alone\": " << num(r.facts_alone) << ", \"attacks_and_defences\": " << num(r.facts_full)
        << ", \"attacks\": " << num(r.attacks) << ", \"defences_onto_heads\": " << num(r.defences_heads)
        << ", \"defences_onto_history\": " << num(r.defences_history) << "},\n     \"movegen_summed\": {\"attacks_alone\": "
        << counts_json(r.counts_alone) << ", \"attacks_and_defences\": " << counts_json(r.counts_full)
        << "},\n     \"scan\": {\"attacks_alone\": " << spread_json(r.scan_alone)
        << ",\n              \"attacks_and_defences\": " << spread_json(r.scan_full) << "},\n     \"evaluator\": {";
    for (std::size_t k = 0; k < r.scopes.size(); ++k) {
      const ScopeResult& s = r.scopes[k];
      out << (k == 0 ? "\n" : ",\n") << "       " << quoted(fractal::scope_name(s.scope)) << ": {\"as_met\": " << spread_json(s.as_met)
          << ",\n         \"warm\": " << spread_json(s.warm) << ",\n         \"as_met_stats\": " << stats_json(s.met_stats)
          << ",\n         \"warm_stats\": " << stats_json(s.warm_stats) << ",\n         \"stages\": {";
      for (std::size_t st = 0; st < kStages; ++st) {
        out << (st == 0 ? "" : ", ") << quoted(kStageNames[st]) << ": {\"as_met\": " << spread_json(s.stages_met[st])
            << ", \"warm\": " << spread_json(s.stages_warm[st]) << "}";
      }
      out << "}}";
    }
    out << "},\n     \"from_scratch\": " << spread_json(r.scratch) << ",\n     \"channel\": {\"attacks_alone_less_none_as_met\": "
        << num(channel(r, RelationScope::AttacksAlone, false)) << ", \"attacks_alone_less_none_warm\": "
        << num(channel(r, RelationScope::AttacksAlone, true)) << ", \"attacks_and_defences_less_none_as_met\": "
        << num(channel(r, RelationScope::AttacksAndDefences, false)) << ", \"attacks_and_defences_less_none_warm\": "
        << num(channel(r, RelationScope::AttacksAndDefences, true)) << "}}";
    first = false;
  }
  out << "\n  ]\n}\n";
}

// ---- main -------------------------------------------------------------------------------------

int run(int argc, char** argv) {
  const Clock::time_point t0 = Clock::now();
  const Options opt = parse_options(argc, argv);
  if (!std::filesystem::is_directory(opt.records)) throw std::invalid_argument("--records: not a directory: " + opt.records);
  Header h;
  h.records = opt.records;
  h.path = opt.path ? *opt.path : fractal::best_path();
  h.path_given = opt.path.has_value();
  if (!fractal::supported(h.path)) {
    throw std::invalid_argument(std::string("--path: ") + fractal::path_name(h.path) + " is not supported on this machine (supported: " +
                                supported_paths() + ")");
  }
  h.net = opt.bootstrap ? "bootstrap" : "test:" + std::to_string(opt.seed);
  h.cache = opt.cache;
  h.passes = opt.passes;
  h.stride = opt.stride;
  h.pin_asked = opt.pin;
  if (opt.pin) h.pinning = pin_this_thread();
  std::fprintf(stderr, "fractal-evalcost: thread %s\n", thread_text(h).c_str());
  const fractal::Net net = opt.bootstrap ? fractal::bootstrap_net() : fractal::test_net(opt.seed);
  const Positions pos = load(opt.records, opt.stride);
  h.positions = &pos;
  std::fprintf(stderr, "fractal-evalcost: %zu distinct turn starts read in %.1f s\n", pos.distinct, pos.seconds);
  Setup setup;
  setup.net = &net;
  setup.path = h.path;
  setup.cache = opt.cache;
  setup.passes = opt.passes;
  std::vector<BucketResult> results;
  for (const Bucket& b : pos.buckets) {
    std::fprintf(stderr, "fractal-evalcost: %s: %zu positions\n", b.name, b.positions.size());
    results.push_back(measure(b, setup));
  }
  const double total = seconds_since(t0);
  print(results, h, total);
  if (!opt.json.empty()) write_json(opt.json, results, h, total);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fractal-evalcost: %s\n", e.what());
    return 2;
  }
}

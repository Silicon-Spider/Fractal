// tools/bench/evalshare.hpp - the evaluation's share of search time (docs/SPEC.md 8.5, NN12 and
// NQ4; 12.1, NM6 and NM14, the test nets; P7). The library of the program fractal-evalshare
// (tools/bench/fractal_evalshare.cpp hands it the command line) and of its tests
// (tests/test_evalshare.cpp). The workload of record and the rulings it needs are in
// docs/gates/G1c-evalshare.md.
//
// New code written for Fractal, from the spec's text and the session's brief. It runs Fractal's
// own search (include/fractal/search.hpp) and reads the evaluator's own timers
// (include/fractal/evaluator.hpp, Evaluator::set_timing and times()) through Search::evaluator().
// It holds no rule of the game and no evaluation of its own, calls neither per-move exact
// legality nor an unbudgeted verdict function (tools/check_search_calls.py holds this file and its
// source to that), and sets nothing of the search for its own convenience.
//
// THE DEFINITIONS, in this file's words.
//
// POSITIONS: every distinct turn start of the *.5dpgn records of a directory that replay to their
// end in parse mode (the check ruling off), as fractal-evalcost and fractal-legality take them: the
// files in name order, each game's turn starts in the order played, a position kept where it is
// first met, keyed by its Zobrist key and the colour to move. That is RECORD ORDER. Each is put in
// its BUCKET by its board count: under 50, 50 to 99, 100 to 199, 200 and over (bucket_of). The
// STRIDE S keeps the 1st, (S+1)-th, (2S+1)-th, ... position of each bucket, in record order, as
// fractal-evalcost's does. A position is NAMED by its record's file name and its place among
// that record's turn starts (0 for the game's first), as "t0db-0001.5dpgn turn start 3".
//
// THE SEARCH (search_options): SearchOptions' defaults as the tree they are built in has them,
// then --heuristics off (SearchOptions::set_heuristics(false)), then each switch --switches names
// set on, then the kernel path --path names, if one is named, then the node limit --nodes gives,
// if one is given. Nothing else is set. The depth (--depth) is the depth Search::run is asked.
//
// ONE SEARCH (search_once): a new Search of the net with those options - so its table is empty,
// its evaluator's cache empty and its history and killers clear - with the evaluator's timers on
// (TIMED) or off (UNTIMED), and one Search::run of the position to the depth, on the calling
// thread. Its SEARCH TIME is the steady clock's reading after run() returns less its reading just
// before run() is called, in integer nanoseconds: the making of the Search (its table's memory) is
// outside it. Its EVALUATION TIME is the sum of the evaluator's four timers (EvaluatorTimes:
// facts, records, leaving rows, pooling and the head) after the run (evaluation_ns); the four are
// kept in the run beside it.
//
// WHAT EVALUATION TIME IS. The evaluator's timers mark the steady clock at the start of
// Evaluator::evaluate, after its check that the net is validated, and at the end of each of its
// four phases, the last just before it returns. So it holds, at every static evaluation the search
// asks for: reading the position's relation facts through movegen (relations.hpp; the passed
// multiverses built, movegen on each head for both colours); each board's record from the
// evaluator's content cache, or built from the lineage parent's record or from scratch on a miss,
// and the cache's lookups, confirmations and evictions; each head's on-board relation part where it
// is computed; the rows leaving each board; placement, pooling, the head, the material term and the
// score. That is spec 8.5's list of the work per evaluation. It does not hold: the call into
// Evaluator::evaluate and the copy of its result out, the net's validation check, Search::evaluate's
// own counting, or anything the search does with the evaluation afterwards (the defended squares a
// q-node builds from the facts, the check status read from the royal flags); nor the turn
// generator, its scorer, the depth-first detector, in_check, the transposition table, the hint's
// replay or the node's bookkeeping.
//
// THE CLOCK'S COST. Timing costs five steady-clock reads an evaluation, inside the search it
// measures. Each position is searched both ways in every pass, timed and untimed (in an order that
// alternates from position to position and pass to pass), and the two must be the same search
// (below). One untimed search of the first position comes before the first pass and is discarded:
// the first search a process makes meets memory that the later ones find ready. Per bucket and pass: the CLOCK'S COST is (timed search time - untimed search time) /
// untimed search time; the SHARE is evaluation time / timed search time; the SHARE LESS THE CLOCK is
// (evaluation time - (timed - untimed search time)) / untimed search time, the share were the whole
// of the clock's measured cost inside the evaluation's intervals. The instrument leans high: the
// share is at most the reading as measured and at least the reading less the clock, up to the
// noise of the two passes' times. The steady clock's own read is also timed once (clock_read_ns),
// rounded to the tenth of a nanosecond the header prints it to, and FIVE READS AN EVALUATION, 5 x
// that read x the bucket's evaluations, in seconds, are printed beside the measured cost (none for a
// bucket with no position searched whole).
//
// THE SAME SEARCH EVERY PASS. A run is the same search as another when its result (value, bound,
// proven), its outcome's depth and stopped flag, its evaluator's count of evaluations and every
// SearchCounters counter are equal. Every run of a position, in every pass, timed or untimed, is
// held to the first pass's timed run, and each difference is a REFUSAL. So are: a timed run whose
// search evaluated but read no evaluation time (the timers were not on); an untimed run that read
// some; a run whose evaluation time exceeds its search time; and a run whose evaluator counted
// other evaluations than the search did. THE CHECKSUM: FNV-1a 64 (offset 0xCBF29CE484222325, prime
// 0x100000001B3) over, for each position in order, eight bytes each (little-endian) of the first
// pass's timed run's value (as a 64-bit two's-complement word), bound, proven bit, nodes,
// evaluations and stopped flag. It is printed to compare two runs or two targets by, and is not a
// pin.
//
// CUT SHORT: a position whose first-pass timed search the node limit stopped (SearchOutcome::
// stopped). It is counted apart and named, and none of its runs enters a bucket's figures: the spec's
// workload is a fixed-depth search, and a search the limit stopped is not one.
//
// THE FIGURES (summarise), per bucket and over all, from the positions searched whole: positions;
// nodes and evaluations (the search's counters, the first pass's); evaluations a node; the search
// time, timed and untimed, and the evaluation time, each the median pass's sum in seconds with the
// lowest and highest pass beside it; the share, the clock's cost and the share less the clock, each
// the median of its per-pass values with the lowest and highest. The median of an even number of
// passes is the mean of the middle two. The share printed is therefore the median of each pass's
// ratio, not the median pass's evaluation seconds over the median pass's search seconds.
//
// THE EXIT STATUS (closing): 1 when there is any refusal, 0 otherwise; 2 for an error (a bad option,
// an unreadable directory, a depth past Search::max_depth(), a search that throws).

#ifndef FRACTAL_TOOLS_BENCH_EVALSHARE_HPP
#define FRACTAL_TOOLS_BENCH_EVALSHARE_HPP

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fractal/evaluator.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "t5d/state.hpp"

namespace fractal_evalshare {

/// The four buckets by board count, then the row over all.
inline constexpr std::size_t kBuckets = 4;
inline constexpr std::size_t kAll = kBuckets;
inline constexpr std::array<const char*, kBuckets + 1> kBucketNames = {"<50", "50-99", "100-199", "200+", "all"};

/// The bucket of a position of `boards` boards: 0 under 50, 1 for 50 to 99, 2 for 100 to 199, 3 from 200.
std::size_t bucket_of(std::size_t boards) noexcept;

/// The program's settings (its usage, kUsage in the source).
struct Settings {
  std::string records;
  std::string json;
  int depth = 0;  // required: 1 .. Search::max_depth()
  std::size_t stride = 1;
  int passes = 3;
  bool bootstrap = false;
  std::uint64_t seed = 1;
  std::optional<fractal::Path> path;
  bool heuristics = true;             // --heuristics on: the search's own switches
  std::vector<std::string> switches;  // --switches: set on, in the order named
  std::optional<std::uint64_t> nodes; // --nodes: a node limit a search; none, no limit
  bool pin = true;
};

/// The settings `args` give (without the program's name; not --help). Throws std::invalid_argument
/// for an option unknown, a value missing or out of range, a switch unknown or named twice, or no
/// --records or --depth.
Settings read_settings(const std::vector<std::string>& args);

/// The switch of the heuristics called `name` in `o` (SearchOptions' field names), or null.
bool* switch_named(fractal::SearchOptions& o, std::string_view name) noexcept;

/// The search the settings ask for (header comment, "The search").
fractal::SearchOptions search_options(const Settings& st);

/// Every field of `o`, one "name value" pair after another: the options the search holds, as the
/// program's header prints them.
std::string options_text(const fractal::SearchOptions& o);

struct Position {
  t5d::GameState state;
  std::string where;       // "FILE turn start K"
  std::size_t boards = 0;  // the bucket is read from this
};

struct PositionSet {
  std::vector<Position> positions;  // after the stride, bucket by bucket, each in record order
  std::size_t files = 0;
  std::size_t replayed = 0;  // records that replay to their end in parse mode
  std::size_t distinct = 0;  // distinct turn starts, before the stride
};

/// The positions of `dir` (header comment, "Positions"), every `stride`-th of each bucket.
PositionSet read_positions(const std::string& dir, std::size_t stride);

/// The stride of `in_record_order` (header comment, "Positions"): each position put in the bucket
/// of its `boards`, and the 1st, (S+1)-th, (2S+1)-th, ... of each bucket kept, bucket by bucket,
/// each in the order given. Throws std::invalid_argument for a stride of 0.
std::vector<Position> stride_by_bucket(std::vector<Position> in_record_order, std::size_t stride);

/// Evaluation time from the evaluator's timers (header comment, "One search"): the sum of its four
/// phases, in nanoseconds.
std::uint64_t evaluation_ns(const fractal::EvaluatorTimes& t) noexcept;

/// One search of one position, one way (header comment, "One search").
struct Run {
  fractal::SearchResult result;
  int depth = 0;
  bool stopped = false;
  fractal::SearchCounters counters;
  std::uint64_t evaluator_evaluations = 0;  // the evaluator's own count
  bool timed = false;
  std::uint64_t search_ns = 0;
  fractal::EvaluatorTimes phases;  // the evaluator's four timers after the run
  std::uint64_t eval_ns = 0;       // evaluation_ns(phases)
};

Run search_once(const fractal::Net& net, const fractal::SearchOptions& options, const t5d::GameState& s, int depth, bool timed);

/// Every pass's runs: on[pass][position] timed, off[pass][position] untimed.
struct Measurement {
  std::vector<std::vector<Run>> on;
  std::vector<std::vector<Run>> off;
};

/// A figure's median over the passes, with the lowest and highest; NaN for none.
struct Spread {
  double median = 0;
  double lowest = 0;
  double highest = 0;
};
Spread spread_of(std::vector<double> values);

struct BucketFigures {
  std::size_t positions = 0;  // searched whole
  std::size_t cut_short = 0;
  std::uint64_t nodes = 0;
  std::uint64_t evaluations = 0;
  double evaluations_a_node = 0;
  Spread search_s;        // timed
  Spread untimed_s;
  Spread eval_s;
  Spread share;
  Spread clock_cost;
  Spread share_less_clock;
};

struct Summary {
  std::array<BucketFigures, kBuckets + 1> buckets{};
  std::vector<std::string> cut_short;  // one line each: the position's name, boards, nodes
  std::vector<std::string> refusals;
  std::uint64_t checksum = 0;
};

/// The figures, the refusals and the checksum of `m` over `positions` (header comment). Throws
/// std::invalid_argument when `m` has no pass, or a pass whose runs do not number the positions.
Summary summarise(const std::vector<Position>& positions, const Measurement& m);

/// The run's closing: the refusals line the program prints and the exit status, from one count.
struct Closing {
  std::string line;
  int status = 0;
};
Closing closing(std::size_t refusals);

/// What one read of the clock `now` costs, in nanoseconds: `reads` reads timed together, the time
/// from the read before them to the read after them over `reads`; 0 for no read. `now` returns a
/// std::chrono time point; a test hands it a clock that moves by a planted step.
template <class Now>
double clock_read_ns_of(Now now, std::size_t reads) {
  if (reads == 0) return 0;
  std::uint64_t sink = 0;
  const auto a = now();
  for (std::size_t i = 0; i < reads; ++i) sink += static_cast<std::uint64_t>(now().time_since_epoch().count());
  const auto b = now();
  volatile std::uint64_t keep = sink;
  (void)keep;
  const auto n = std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count();
  return n > 0 ? static_cast<double>(n) / static_cast<double>(reads) : 0;
}

/// What one steady-clock read costs here, in nanoseconds: clock_read_ns_of the steady clock.
double clock_read_ns(std::size_t reads);

/// Test seams; the defaults are no hook.
struct Seams {
  /// Called with the search the program builds for its header (the options it holds and its depth
  /// bound), once, before any position is searched. It reads; it sets nothing.
  std::function<void(const fractal::Search&)> on_search;
  /// Called with each run as it is made, its position's index, the pass (0, 1, ...) and whether it
  /// was timed; it may change the run (a planted result). The search made before the passes and
  /// discarded comes first, as position 0, pass -1, untimed.
  std::function<void(Run&, std::size_t, int, bool)> on_run;
  /// The net the settings name, if the hook gives one (a test's net made once for many runs); null,
  /// or no hook: the program makes it (fractal::test_net(SEED) or fractal::bootstrap_net()).
  std::function<const fractal::Net*(const Settings&)> net;
};

/// The program: `fractal-evalshare ...`. `args` without the program's name; the text goes to `out`.
/// Returns the exit status (header comment); an error is written to stderr.
int run_program(const std::vector<std::string>& args, std::FILE* out = stdout, const Seams& seams = {});

}  // namespace fractal_evalshare

#endif  // FRACTAL_TOOLS_BENCH_EVALSHARE_HPP

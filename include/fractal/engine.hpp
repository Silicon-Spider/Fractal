// Fractal - include/fractal/engine.hpp
//
// The engine object (docs/SPEC.md 6, rows NA7 and NA8; 11, NE2 and NE4; 3.3 items 1 and 6;
// step 8 of spec 14.2, its time and threads pieces): what owns the net, the options, the shared
// transposition table, the search threads and the game's position, and runs one search at a
// time for a `go`; with the memory setting (`Hash`) and its division. The 5DUCI command loop,
// `bench` and `eval` are built on this interface and are not here.
//
// New code written for Fractal, from the spec's text and the session's design brief. It drives
// the search (include/fractal/search.hpp) only through its public interface: Search::run, the
// node limit, the stop predicate and the iteration report. It implements no rule and calls
// neither per-move exact legality nor the unbudgeted verdict functions (CLAUDE.md; spec 6.3,
// NF13); tools/check_search_calls.py holds these files to that. No floating point in any
// decision. Threads are std::thread, std::atomic, std::mutex and std::condition_variable only,
// and no thread is detached.
//
// THE DEFINITIONS, in this file's words.
//
// THE OPTIONS (11, NE2), matched by name without regard to case; set only while no search runs:
//   Threads      1 .. 256, default 1        the search threads
//   Hash         64 .. 65536, default 256   MiB of long-lived search memory (THE MEMORY)
//   EvalFile     a path, default empty      the net: empty, the bootstrap net (8.1); else the
//                                           file, read with load_net_file and validated when
//                                           the option is set, so that a file that cannot be
//                                           read is refused then and the net in use is kept
//   MoveOverhead 0 .. 5000, default 30      ms taken off every limit (THE TIME)
//   Nodestime    0 .. 1000000, default 0    > 0: the node clock, n nodes a millisecond
// A value that is not an integer, or out of range, is refused with a reason, and nothing
// changes. Setting Threads or Hash makes the engine REBUILD its table and its searches before
// the next search: the table's entries are lost (a new table, every slot empty) and each
// thread's evaluator cache with them. Setting EvalFile replaces the net and rebuilds the same
// way (a table must not serve another net: tt.hpp, "Who may share a table"). MoveOverhead and
// Nodestime rebuild nothing. The building is lazy: prepare() does it, and go() calls prepare().
//
// THE MEMORY (G1b.md ruling 11, a ruling of part c's). Hash H is the engine's whole LONG-LIVED
// search memory, not the table alone: what persists through a search, a thread at a time.
// Counted against it, for each of the t threads: the evaluator's content cache (its entries x
// kEvalEntryReserve), the handle pools (2 x their bound: what a pool keeps plus what waits for
// it, t5d/pool.hpp) and the turn generator's spare tables (no interface reports their bytes, so
// the measured worst case of MEASUREMENTS entry 7 is reserved: 64 sets of 228,577 bytes). The
// table takes the rest, in whole entries. The cache is H / 8 shared over the threads, between
// 1,024 and 65,536 entries a thread; the table at least kLeastTableBytes. If H cannot hold all
// that, the table takes its least and memory_note() says so. Not counted: what a search holds
// only while a node is open (a generator's working memory, its successor states, the detector's
// positions), which the budgets of spec 5.4 bound in nodes and positions held, behind the
// rules engine's ceiling of 2 GiB in bytes by estimate. divide_memory is the division, a pure
// function. Every search thread ends with its `go`, so what the pools and the spare tables
// keep a thread is freed when its search ends (t5d/pool.hpp: a thread's end frees what its
// pool keeps; the spare tables are the thread's own), and each thread trims its handle pool
// before it ends (G1a ruling 3). Nothing here reads TurnGenerator::memory_bytes.
//
// THE TIME (6, NA7; include/fractal/timeman.hpp). From the mover's clock in the `go`, or
// `movetime`, a soft and a hard limit. On the WALL CLOCK (Nodestime 0) the engine reads the
// clock seam (steady_clock by default) when the search starts; while a hard limit is set, EVERY
// search thread's stop predicate reads it at every poll, helpers included, and the first poll
// to find the hard limit passed answers true and halts every thread: with more runnable threads
// than cores the main thread can sit off a core for tens of milliseconds, and whichever thread
// is on a core sees the deadline. After each complete iteration the main thread's deepening
// stops once the soft limit has passed. On the NODE
// CLOCK (Nodestime n > 0) no clock is ever read: every millisecond of a limit is n nodes, the
// hard limit is a NODE CAP (below), the soft limit a count compared after each complete
// iteration, and an info record's time is its nodes / n. `depth` limits as its name says, up
// to the search's GREATEST DEPTH (Search::max_depth(): kMaxPly less the quiescence turns, 253
// with the default 2): a `depth` above it searches to it, and a go with no depth limit deepens
// to it.
// Every limit given binds.
//
// THE NODE CAP N (`nodes`, the node clock's hard limit, the lesser when both are given). With
// one thread it is the search's own exact node limit (Search::set_node_limit), and no shared
// count is touched. With t > 1 threads every thread's poll takes one from a SHARED COUNT (one
// atomic fetch_add a poll) and is refused once the count has reached N, which also halts every
// thread. A thread's first root is always entered without a poll, so the threads' nodes sum to
// at most N + t: the sum passes the cap by at most the thread count.
//
// THE ROOT'S MATE CHECK (search.hpp) comes before the main thread's first root. It enters no node, so
// no node cap bounds it and its own limit does (SearchOptions::root_mate_total) - not even where the
// helpers use up a cap that the threads share, and so halt the run, while the main thread is checking.
// Before each move it asks SearchSeams::told_to_stop, which the engine answers from the stop flag and
// the wall clock's hard limit alone (told_to_stop()) and not through a poll: a poll takes one node from
// the shared count, and the check would spend a small cap before the search began. Told to stop, the
// check ends and the first root is entered: the engine then has a turn where that root's generator
// yields one or its detector finds one at the first call. The retries after that call are the stop's and
// the clock's to end, as they are without the check (above), and the check may have used some of that
// time. The search of a mate it proves is over at once: 0 nodes on the main thread, one info record of
// depth 1, and the helpers are halted.
//
// THE ROOT'S DETECTOR RETRIES (search.hpp, "The stop predicate"; base ruling 2). A root whose
// generator yielded no turn asks its detector again, its budgets doubled, up to forty times.
// Those retries are polled by the stop predicate alone, never by the search's node limit. So:
//  - stop() and the wall clock's hard limit end them, as a search cut short with no turn: the
//    end record is NoTurn;
//  - with t > 1 threads a node cap (`nodes`, or the node clock's hard limit) is enforced through
//    that predicate too (the shared count), so there it can also end them, with NoTurn, where one
//    thread under the same cap would have found the turn;
//  - with one thread a node cap, and the node clock's hard limit, are the search's own node
//    limit, which never ends them: there nothing but the forty doublings and stop() bounds them.
// No clock is read for the retries on the node clock; the node clock's soft limit is compared
// after an iteration only, so it does not end them either.
// HOW MANY RETRIES (SearchOptions::root_detector_retries, 0 to kMaxRootDetectorRetries) is the
// engine's setting set_root_detector_retries, kMaxRootDetectorRetries (40) by default, the
// search's own default. No 5DUCI command reaches it: set_option knows no such name, so the
// program `fractal` always searches with 40. NM16's self-play tool (tools/bench/selfplay.hpp)
// sets it lower. It is refused out of range and while a search runs, as set_option is, and a
// change rebuilds the table and the searches at the next prepare(), as Threads and Hash do (the
// value is in the table's tag). With r retries a root that one thread searches under a node limit
// and nothing stops asks its detector at most r + 1 times; if the last call is stopped by its
// budget, the go ends NoTurn, not marked stopped, with the reason "no legal turn was found, and
// none was proven absent".
//
// TWO SETTINGS NO COMMAND REACHES. set_turn_finder (SearchOptions::turn_finder, AfterDetector by default)
// and set_quiescence_generator_nodes (SearchOptions::quiescence_generator_nodes, 0 by default) are
// set as the retries are, for NM16's self-play tool, and rebuild the table and the searches as
// they do (both are in the table's tag). The turn finder is asked once a detector has stopped, by the
// owner's ruling of 1 January 2027 (docs/gates/G1c-selfplay-review.md, ruling 1); a budget of the
// q-nodes' own is a proposal that was not taken up. 5DUCI has no option for either.
//
// THE ROOT'S DETECTOR IN THE END RECORD (EndRecord::root_detector). The end record carries the
// main thread's search counters (EndRecord::counters, SearchOutcome::counters) and, because the
// counters sum the detector's calls over every node, what the main thread's ROOTS did with their
// detector: a root search is one entry of the root (each iteration of the deepening, each
// aspiration re-search). The engine sees each root search through two of the search's seams on
// the main thread alone: the node report of the root (SearchSeams::on_node at ply 0), and every
// detector call, through SearchSeams::detect_mate, which the engine points at a function that
// counts the calls made on the root's own state (the object the main thread hands Search::run,
// the only state at ply 0) and then calls t5d::detect_mate with the same three arguments, the
// budget given. Between two root reports the calls on the root's state are that root search's
// calls. Recorded: the root searches that asked their detector, those that asked it more than
// once, the most calls one made, and of the LAST root search (the one whose report came last):
// whether it asked, how many calls it made and what stopped the last call (BudgetStop::None:
// the detector answered). Nothing is changed in what the search does or counts.
//
// With `infinite`, or with no limit at all, the clock limits are not computed and the end
// record waits for stop(), even when the search ended by itself (a proven result, the depth
// bound, a position not searched).
//
// THE CLOCK IS NOT READ (NE4) when the node clock is on, nor when one thread searches under a
// node limit with no limit in milliseconds: on those paths the engine's output is a function of
// its input, and its info and end records carry no time.
//
// THE THREADS (6, NA8): Lazy SMP. Threads t: t searches over ONE shared table, each a Search of
// its own (its own evaluator and cache), each on its own std::thread with its own copy of the
// root, every one running the same deepening to the same depth. Thread 0, the MAIN thread, is
// started by go() and starts the t - 1 HELPERS (none more once a timed go's hard limit has
// passed, stop() has been called or the run has been halted: those not started count 0 nodes;
// a helper that finds stop() called or the run halted when it starts does not search either,
// counts 0 nodes, and is not a failure), and all of them enter Search::run at once. The
// table's GENERATION belongs to the engine, its owner: every Search is built with
// SearchOptions::new_generation off, and go() advances the generation once
// (TranspositionTable::new_search), on its caller's thread, before any search thread starts; no
// search thread writes it (tt.hpp: no thread may write it while another uses the table). So
// each go advances it by exactly one, whatever t is; a go refused because its main thread could
// not be started has advanced it too. The answer is the main thread's outcome;
// when it ends, the helpers are told to stop and are joined before the end record is built.
// The root's mate check is the main thread's alone: the helpers' searches are built with
// SearchOptions::root_mate_check off, which the table's tag does not hold (tt.hpp).
// Only the main thread's iterations make info records; a record's nodes are the main thread's
// count (main_nodes) plus the helpers' polls so far (approximate with t > 1); the end record's
// are the exact sum of every thread's count after the join, and it carries each thread's count
// (thread_nodes, the main thread's first). With t > 1 nothing is deterministic and nothing is
// claimed to be. Each thread trims its handle pool as it ends (G1a ruling 3); the seam
// on_thread_end is called after the trim.
//
// THE END RECORD. Every accepted go() delivers exactly one end record, through its sink, from
// the main thread, after every helper is joined: on a stop, on an exception in any thread, on a
// position with no legal turn, on a position that ends mid-turn, and when the engine is
// destroyed while thinking (the destructor stops the search and waits). Its kinds
// (end_kind_of, a pure function of the main thread's outcome, for the four of a search):
//   Turn          a turn, its moves in an order in which they can be played;
//   Mated         no legal turn, proven, the mover in check (the root's result proves the loss);
//   Stalemated    no legal turn, proven, not in check (the root's result is exactly 0, proven);
//   NoTurn        no turn found and none proven absent (the generator and the detector stopped,
//                 or the search was cut short with no turn: never a verdict then);
//   MidTurn       the position ends in the middle of a turn: not searched (delegate B4);
//   Failed        the search could not run or threw (the reason says why).
// THINKING ENDS BEFORE THE END RECORD. The engine stops thinking (state Idle) just BEFORE it
// hands the end record to the sink, so that a caller who answers the record at once (a GUI's
// `position` and `go` after `bestmove`) is not refused. Until the sink returns, the go's main
// thread still runs: go(), set_position(), set_option(), new_game(), prepare(), wait() and the
// destructor, called from another thread in that window, first wait for that thread to end
// (they join it), so none runs beside the tail of the previous go or touches its state. wait()
// returns only after the end sink has returned.
// THE SINKS. The sink's functions are called on the main search thread, one call at a time,
// never after the end record. From inside a sink (on the search's own thread) go(),
// set_position(), set_option(), new_game(), prepare() and wait() are REFUSED with an error text
// (they would wait for the thread they run on); stop(), thinking(), state(), position() and the
// option accessors (threads(), hash_mib(), move_overhead(), nodestime(), eval_file(), net(),
// division(), search_options()) may be called; the eval_cache_* accessors only while no search
// runs (a helper writes its cache while the main thread's sink runs). The engine must not be
// destroyed from a sink: neither joining nor detaching
// its own thread is allowed, so the destructor ends the program there (std::terminate). An
// exception a sink throws ends the search as Failed (from `info`) or is swallowed (from `end`,
// delivered once whatever happens).
//
// FOR A CALLER WITH A READER THREAD (5DUCI's command loop, stage B).
//  - One thread, the reader, makes every call but stop(): set_option, new_game, set_position,
//    prepare, go, wait and the destructor. These are not to be made from two threads at once.
//  - stop() may be called from any thread at any time; it is ignored when idle. A stop() takes
//    effect only once go() has returned: one that lands earlier (go() clears the request as it
//    starts the search) is ignored, as a stop while idle is. So a stop from another thread must
//    come after the go() it is meant for has returned.
//  - `isready` calls prepare(): it builds what the options need (the table, the searches), so
//    that the next go starts without allocating; while a search runs it is refused, and
//    `readyok` may be sent at once all the same.
//  - go() returns at once. The records arrive on the search's own thread through the sink: the
//    sink prints (under the loop's output lock) and returns; it calls none of the refused calls
//    above and never blocks waiting for the reader.
//  - The reader may send the next `position` and `go` as soon as it reads them, even while the
//    end sink still prints `bestmove`: the calls wait for the previous go's thread, they are not
//    refused. A `go` while a search really runs is refused (no end record comes for it).
//  - At the end of input or `quit`: stop() (or not, for a bounded search to be waited for),
//    then wait(). The destructor stops a search that runs and waits for its end record.

#ifndef FRACTAL_ENGINE_HPP
#define FRACTAL_ENGINE_HPP

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "fractal/net.hpp"
#include "fractal/notation.hpp"
#include "fractal/search.hpp"
#include "fractal/timeman.hpp"
#include "fractal/tt.hpp"
#include "t5d/move.hpp"
#include "t5d/state.hpp"

namespace fractal {

// ==== A. The options (NE2) ==========================================================

inline constexpr int kThreadsMin = 1;
inline constexpr int kThreadsMax = 256;
inline constexpr int kThreadsDefault = 1;
inline constexpr std::int64_t kHashMinMiB = 64;
inline constexpr std::int64_t kHashMaxMiB = 65536;
inline constexpr std::int64_t kHashDefaultMiB = 256;
inline constexpr std::int64_t kMoveOverheadMin = 0;
inline constexpr std::int64_t kMoveOverheadMax = 5000;
inline constexpr std::int64_t kMoveOverheadDefault = 30;
inline constexpr std::int64_t kNodestimeMin = 0;
inline constexpr std::int64_t kNodestimeMax = kMaxNodestime;
inline constexpr std::int64_t kNodestimeDefault = 0;

// ==== B. The memory (header comment, "The memory") =================================

/// One MiB.
inline constexpr std::uint64_t kMiB = std::uint64_t{1} << 20;
/// Bytes reserved for one entry of the evaluator's content cache: above its size (about 1.78
/// KB, G1b-evaluator.md; the private entry is its PerBoardRecord and 83 bytes more, which a test
/// holds below this), rounded up to a power of two.
inline constexpr std::uint64_t kEvalEntryReserve = 2048;
/// The handle pools a thread: its own lists and what waits for it, each at most the pool's
/// default bound (t5d/pool.hpp, kDefaultBound, 1 MiB), which the engine does not change.
inline constexpr std::uint64_t kHandlePoolReserve = 2 * kMiB;
/// The turn generator's spare tables a thread: the measured worst case of MEASUREMENTS entry
/// 7, 64 sets (kMostSpareTables) of 228,577 bytes (one set after every t0database turn start).
inline constexpr std::uint64_t kSpareTablesReserve = 64 * std::uint64_t{228577};
/// The cache's share of H (1 / 8), and its range a thread, in entries.
inline constexpr std::uint64_t kCacheShareDivisor = 8;
inline constexpr std::uint64_t kCacheEntriesMin = 1024;
inline constexpr std::uint64_t kCacheEntriesMax = 65536;
/// The least table.
inline constexpr std::uint64_t kLeastTableBytes = kMiB;

/// The division of Hash H MiB over t threads (header comment, "The memory"): numbers only.
struct MemoryDivision {
  std::uint64_t hash_bytes = 0;      // H, in bytes
  int threads = 1;                   // t
  std::uint64_t cache_entries = 0;   // a thread
  std::uint64_t cache_bytes = 0;     // every thread: t x entries x kEvalEntryReserve
  std::uint64_t pool_bytes = 0;      // every thread: t x kHandlePoolReserve
  std::uint64_t spare_bytes = 0;     // every thread: t x kSpareTablesReserve
  std::uint64_t table_entries = 0;
  std::uint64_t table_bytes = 0;     // table_entries x TranspositionTable::entry_bytes()
  /// The sum of the four is at most H (false: the table took its least).
  bool fits = true;

  std::uint64_t reserved() const noexcept { return cache_bytes + pool_bytes + spare_bytes; }
  std::uint64_t total() const noexcept { return reserved() + table_bytes; }

  friend bool operator==(const MemoryDivision&, const MemoryDivision&) noexcept = default;
};

/// The division for `hash_mib` (clamped to 1 .. kHashMaxMiB) and `threads` (clamped to
/// kThreadsMin .. kThreadsMax). Pure; never throws.
MemoryDivision divide_memory(std::int64_t hash_mib, int threads) noexcept;

// ==== C. A go's limits and what the engine says ======================================

/// One player's clock, as `go` gives it (milliseconds).
struct SideClock {
  std::optional<std::int64_t> time;   // wtime / btime
  std::int64_t increment = 0;         // winc / binc
  std::int64_t delay = 0;             // wdelay / bdelay: a turn
  std::int64_t timeline_delay = 0;    // wtldelay / btldelay: an active timeline
};

/// The limits of one `go` (header comment, "The time").
struct GoLimits {
  /// By t5d::index_of(colour): White's, then Black's. Only the mover's is read.
  std::array<SideClock, 2> clocks{};
  std::optional<std::int64_t> movetime;
  /// Turns, clamped to 1 .. the search's greatest depth (Search::max_depth()); none: that depth.
  std::optional<int> depth;
  std::optional<std::uint64_t> nodes;
  bool infinite = false;
};

/// One complete iteration of the main thread.
struct InfoRecord {
  int depth = 0;
  SearchResult result;
  /// The main thread's nodes plus the helpers' polls so far (exact with one thread).
  std::uint64_t nodes = 0;
  /// The main thread's own nodes (the iteration's count): `nodes` with one thread.
  std::uint64_t main_nodes = 0;
  /// Milliseconds since the go (the wall clock), or nodes / Nodestime (the node clock); none
  /// where the clock is not read. nps: nodes_per_second(nodes, time), 0 without a time.
  std::optional<std::int64_t> time;
  std::uint64_t nps = 0;
  /// The principal variation: each turn's moves, the root's first.
  std::vector<std::vector<t5d::Move>> line;
  int researches = 0;
};

enum class EndKind : std::uint8_t { Turn = 0, Mated, Stalemated, NoTurn, MidTurn, Failed };

const char* end_kind_name(EndKind k) noexcept;

/// What the main thread's root searches did with their detector (header comment, "The root's
/// detector in the end record"). All zero when no search ran.
struct RootDetectorRecord {
  /// Root searches that asked their detector, and those of them that asked it more than once.
  std::uint64_t roots = 0;
  std::uint64_t roots_again = 0;
  /// The most calls one root search made.
  std::uint64_t calls_most = 0;
  /// The last root search: whether it asked, its calls, and what stopped its last call
  /// (BudgetStop::None: the detector answered, or it was not asked).
  bool last_asked = false;
  std::uint64_t last_calls = 0;
  BudgetStop last_stop = BudgetStop::None;

  friend bool operator==(const RootDetectorRecord&, const RootDetectorRecord&) noexcept = default;
};

/// One root search ended (header comment, "The root's detector in the end record"): whether it
/// asked its detector, the calls made on the root's state since the last root search ended, and
/// what stopped its last call. It becomes the LAST root search; when it asked, it counts among
/// the roots that asked, among those that asked again when it made more than one call, and in
/// the most calls one made. Pure; the engine calls it from the main thread's root report.
void note_root_search(RootDetectorRecord& record, bool asked, std::uint64_t calls, BudgetStop stop) noexcept;

/// The end of one go (header comment, "The end record").
struct EndRecord {
  EndKind kind = EndKind::Failed;
  /// The turn (kind Turn): moves in an order in which they can be played.
  std::optional<std::vector<t5d::Move>> turn;
  /// Why there is no turn (empty for Turn, Mated and Stalemated).
  std::string reason;
  /// The main thread's outcome (empty for MidTurn and Failed).
  SearchResult result;
  int depth = 0;
  bool interrupted = false;
  bool stopped = false;
  RootTurn turn_from = RootTurn::None;
  std::vector<std::vector<t5d::Move>> line;
  /// Every thread's nodes, summed after the join (exact).
  std::uint64_t nodes = 0;
  /// Each thread's nodes, the main thread's first, then the helpers' by index (a helper that
  /// threw or never started: 0); their sum is `nodes`. Empty when no search ran (MidTurn,
  /// Failed).
  std::vector<std::uint64_t> thread_nodes;
  /// Each thread's q-nodes (SearchCounters::q_nodes), in thread_nodes' order and on its terms.
  std::vector<std::uint64_t> thread_q_nodes;
  /// The depth every thread's search was given (go_depth: the go's depth clamped to the search's
  /// greatest, or that greatest when none was asked); 0 when no search ran.
  int depth_asked = 0;
  std::optional<std::int64_t> time;
  std::uint64_t nps = 0;
  int threads = 1;
  /// Helpers whose search threw (the main thread's answer stands).
  int helper_failures = 0;
  /// The main thread's search counters (SearchOutcome::counters; zero for MidTurn and Failed).
  SearchCounters counters;
  /// The main thread's root searches and their detector (header comment).
  RootDetectorRecord root_detector;
  /// What the root's mate check did (search.hpp, "The root's mate check"): none of it is in `counters`.
  RootMateReport mate_check;
};

/// Where the engine's records go (header comment, "The end record").
struct EngineSink {
  std::function<void(const InfoRecord&)> info;
  std::function<void(const EndRecord&)> end;
};

/// Test seams. The defaults are the engine's own.
struct EngineSeams {
  /// The clock, in microseconds, read on the wall clock only (header comment); empty:
  /// std::chrono::steady_clock. It is called from every search thread (each poll tests the hard
  /// limit, helpers included) and from go()'s caller, so a test clock must be safe to call from
  /// more than one thread at once.
  std::function<std::int64_t()> clock_us;
  /// Called on each search thread as it starts, with its index (0: the main thread), before it
  /// searches; it may throw, to stand for a failing search.
  std::function<void(int)> on_thread;
  /// Called on each search thread as it ends, with its index, after it has trimmed its handle
  /// pool (G1a ruling 3) and before its end record (thread 0) or its join (a helper). A throw
  /// from it ends the go Failed (thread 0) or counts as the helper's failure.
  std::function<void(int)> on_thread_end;
  /// A TEST SEAM, unset in play: called with the options the engine has made for its searches
  /// (search_options()), which it may change, before every build and every time they are read
  /// (`eval` reads them). new_generation is set off after it whatever it does (the engine owns
  /// the table's generation). It lets a test make the generator's and the detector's budgets
  /// small enough for a root to find no turn (an end record NoTurn).
  std::function<void(SearchOptions&)> search_options;
};

/// The kind of the end of a search that ran (header comment, "The end record"): Turn when the
/// outcome holds a turn; with none, Mated for a proven loss and Stalemated for exactly
/// {0, EXACT, proven}, unless the search was cut short (stopped); NoTurn otherwise. Pure.
EndKind end_kind_of(const SearchOutcome& out) noexcept;

/// The depth a go searches to (header comment, "The time"): `asked` clamped to 1 .. `deepest`,
/// the search's greatest depth (Search::max_depth()); with no depth asked, `deepest`. Pure.
int go_depth(std::optional<int> asked, int deepest) noexcept;

// ==== D. The engine ==================================================================

class Engine {
 public:
  enum class State : std::uint8_t { Idle = 0, Searching, WaitingForStop };

  /// An engine with the default options, the bootstrap net and `startpos`. Builds nothing
  /// large until prepare().
  explicit Engine(EngineSeams seams = {});
  /// Stops a search that runs and waits for its end record. Never from a sink (header
  /// comment, "The sinks": the program is ended there).
  ~Engine();
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  // set_option, prepare, new_game, set_position, go and wait: refused while a search runs
  // (wait excepted), and from inside a sink; called while the end sink still runs, they first
  // wait for the previous go's thread to end (header comment, "Thinking ends before the end
  // record").

  /// Sets an option (header comment, "The options"): nothing, or why it was refused.
  std::optional<std::string> set_option(std::string_view name, std::string_view value);
  /// When Hash cannot hold the division for the threads, what the engine does about it (the
  /// table takes its least); else nothing.
  std::optional<std::string> memory_note() const;
  /// How often a root asks its detector again (header comment, "How many retries"): 0 to
  /// kMaxRootDetectorRetries; nothing, or why it was refused (out of range, a search running,
  /// a sink). No 5DUCI command reaches it.
  std::optional<std::string> set_root_detector_retries(int retries);
  int root_detector_retries() const noexcept { return retries_; }
  /// The turn finder's use, and a q-node's generator budget (SearchOptions::turn_finder and
  /// quiescence_generator_nodes; the header comment, "Two settings no command reaches"): nothing,
  /// or why it was refused (a use there is none of, a search running, a sink).
  std::optional<std::string> set_turn_finder(TurnFinderUse use);
  std::optional<std::string> set_quiescence_generator_nodes(std::uint64_t nodes);

  /// Builds the net's searches, the table and the threads' evaluators if an option changed
  /// since the last build: nothing, or why it could not (the next go then ends Failed).
  std::optional<std::string> prepare();
  /// Empties the table and every thread's evaluator cache: the next search is a fresh
  /// engine's. Refused while thinking.
  std::optional<std::string> new_game();
  /// The game's position. Refused while thinking.
  std::optional<std::string> set_position(GamePosition position);
  const GamePosition& position() const noexcept { return position_; }

  /// Starts a search and returns at once: nothing, or why it was refused (a search is
  /// running, or its main thread could not be started; the latter has advanced the table's
  /// generation), in which case no end record comes. Otherwise `sink` receives the info records
  /// and, once, the end record.
  std::optional<std::string> go(const GoLimits& limits, EngineSink sink);
  /// Asks the search to stop (and ends the wait of a search that ended by itself). Safe from
  /// any thread, at any time, a sink included; ignored when idle.
  void stop();
  /// Blocks until the end record of the last go has been delivered and the end sink has
  /// returned, then joins its main thread: nothing. From inside a sink it is refused at once
  /// with an error text (the thread would wait for itself).
  std::optional<std::string> wait();
  /// From go until just before the end record is handed to the sink.
  bool thinking() const;
  State state() const;

  // ---- what the engine holds --------------------------------------------------------
  int threads() const noexcept { return threads_; }
  std::int64_t hash_mib() const noexcept { return hash_mib_; }
  std::int64_t move_overhead() const noexcept { return move_overhead_; }
  std::int64_t nodestime() const noexcept { return nodestime_; }
  const std::string& eval_file() const noexcept { return eval_file_; }
  const Net& net() const noexcept { return *net_; }
  /// The division the options give (whether or not it is built yet).
  MemoryDivision division() const noexcept { return divide_memory(hash_mib_, threads_); }
  /// The built table's entries (0 before prepare()).
  std::size_t table_entries() const noexcept;
  /// The options every thread's Search is built with.
  SearchOptions search_options() const;

  // ---- for the tests: threads started, joined and alive -----------------------------
  std::uint64_t threads_started() const noexcept { return started_.load(); }
  std::uint64_t threads_joined() const noexcept { return joined_.load(); }
  int live_threads() const noexcept { return live_.load(); }
  /// Calls waiting, now, for the previous go's main thread to end (while its end sink runs).
  int callers_waiting() const noexcept { return waiting_.load(); }
  /// The table's generation (-1 before prepare()). Read it while no search runs.
  int table_generation() const noexcept;
  /// Thread `thread`'s evaluator: its cache's capacity and its occupied entries (0 before
  /// prepare(), or for a thread the engine has not built). Read them while no search runs.
  std::size_t eval_cache_capacity(int thread) const noexcept;
  std::size_t eval_cache_occupied(int thread) const noexcept;

 private:
  struct Run;

  // stop() called, or the wall clock's hard limit passed (which halts the run): nothing is counted.
  bool told_to_stop();
  // A thread's stop predicate: the run halted, told_to_stop(), or the node cap that several threads share, of which
  // it takes one node.
  bool poll(int thread);
  void on_iteration(const IterationReport& it);
  void main_thread(Run* run);
  EndRecord search(Run& run);
  void helper(Run& run, int index);
  std::int64_t now_us();
  std::optional<std::int64_t> record_time(const Run& run, std::uint64_t nodes);
  // Whether the calling thread is one of this engine's search threads (a sink runs there).
  bool on_search_thread() const noexcept;
  // With join_m_ held: refused while thinking; else the previous go's main thread joined.
  std::optional<std::string> settle(const char* what);
  void join_main();
  std::optional<std::string> build();

  EngineSeams seams_;
  // The options.
  int threads_ = kThreadsDefault;
  std::int64_t hash_mib_ = kHashDefaultMiB;
  std::int64_t move_overhead_ = kMoveOverheadDefault;
  std::int64_t nodestime_ = kNodestimeDefault;
  std::string eval_file_;
  int retries_ = kMaxRootDetectorRetries;
  TurnFinderUse turn_finder_ = SearchOptions{}.turn_finder;
  std::uint64_t quiescence_generator_nodes_ = 0;
  // What they build.
  std::unique_ptr<Net> net_;
  bool dirty_ = true;
  std::shared_ptr<TranspositionTable> table_;
  std::vector<std::unique_ptr<Search>> searches_;
  GamePosition position_;
  // The search running, if any.
  std::unique_ptr<Run> run_;
  mutable std::mutex m_;          // guards thinking_, state_ and the wait for stop
  std::condition_variable cv_;
  bool thinking_ = false;
  State state_ = State::Idle;
  std::atomic<bool> stop_{false};  // stop() since the go began
  std::mutex join_m_;             // held by every call that may join main_, throughout
  std::thread main_;
  std::atomic<std::uint64_t> started_{0};
  std::atomic<std::uint64_t> joined_{0};
  std::atomic<int> live_{0};
  std::atomic<int> waiting_{0};
};

}  // namespace fractal

#endif  // FRACTAL_ENGINE_HPP

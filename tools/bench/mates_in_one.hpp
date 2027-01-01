// tools/bench/mates_in_one.hpp - NM16's first clause: every mate in one in the start games is
// found at depth one (docs/SPEC.md 12.1, NM16; 6.1 step 9, 6.2, 6.3; 9.4 and ND8, the start set;
// 11, a mate's distance in turns). The library of `fractal-searchcheck --mates`
// (tools/bench/fractal_searchcheck.cpp hands it the command line) and of its tests
// (tests/test_mates_in_one.cpp). The settings of record are in docs/gates/G1c-mates.md.
//
// New code written for Fractal, from the spec's text, the rulebook and the session's brief. It
// runs Fractal's own search (include/fractal/search.hpp) and asks the copied rules engine,
// through its public headers, whether what the search says is so: the turn generator
// (t5d/turngen.hpp) for the legal turns, t5d::in_check for check status, the depth-first
// detector (t5d::detect_mate) under a budget for checkmate, and the state machine for a turn
// replayed whole. It holds no rule of the game, calls neither per-move exact legality nor an
// unbudgeted verdict function (tools/check_search_calls.py holds this file and its source to
// that), and sets nothing of the search for its own convenience: the search it asks is the
// default search.
//
// THE DEFINITIONS, in this file's words.
//
// A MATE IN ONE at a turn start s: a legal turn of the mover whose successor is CHECKMATE - the
// opponent, to move, is in check (t5d::in_check) and has no legal turn (the detector's
// terminated verdict, Checkmate). A turn is legal because the generator yielded it.
//
// THE ROUTE THAT IS NOT THE SEARCH (enumerate): a turn generator of s with the NEUTRAL scorer
// (every option scores 0, so the order is the generator's own tie-break and owes nothing to the
// search's ordering), unit Successors, under the ENUMERATION BUDGET (Budgets: nodes and positions
// held, spent over the generator's life; never the wall clock). Each turn it yields: its
// successor's check status by t5d::in_check; a successor not in check is no checkmate and needs
// no detector; one in check is put to t5d::detect_mate (hypercuboid) under the DETECTOR BUDGET.
// Checkmate makes s HAS A MATE IN ONE, that turn its WITNESS, once the witness's moves replay
// whole on s (each pseudo-legal, applied, the turn submitted under the engine's check ruling) to
// the generator's successor; the enumeration stops at the first witness. Ongoing or Stalemate:
// that successor is no checkmate. Unknown (the budget stopped it): that successor is UNDECIDED.
// The enumeration's EXISTENCE verdict:
//   Mate               a witness;
//   None               the generator exhausted and every successor decided, no witness
//                      (a position with no legal turn at all is one: it has no mate in one);
//   UndecidedGenerator no witness and the generator stopped by its budget, or the generator or
//                      a detector call threw (the enumeration ends there): turns may be left
//                      unseen;
//   UndecidedDetector  the generator exhausted, no witness, and at least one successor in check
//                      undecided.
// A witness that does not replay to the generator's successor is a finding of the rules engine
// (counted, never a mate), and the enumeration goes on.
//
// WHAT THE SEARCH SAYS (examine): one Search::run of s to DEPTH 1 (kDepth) from a cleared table,
// the search's options as constructed (the tool constructs SearchOptions' defaults: quiescence 2,
// the candidate limit, every budget its own; no node limit). It CLAIMS A MATE IN ONE when its
// outcome is a proven win at distance 1 - proves_win(result) and mate_distance(value) == 1, the
// mated node at ply 1, one turn (search.hpp, "Values" and "Results"). Its TURN CHECK, made only
// for a claim: the outcome's turn replayed whole on s (as above) - none, or one that fails the
// replay, is DoesNotReplay; else its successor put to the detector under the detector budget:
// Checkmate is Mates; Ongoing or Stalemate NotMate; Unknown Undecided. FOUND AT DEPTH ONE is a
// claim whose turn check is Mates: any mating turn counts, not only the witness.
//
// THE SECOND JUDGE (judge_mate; docs/gates/G1c-mate-check.md). The root's mate check proves a mate by
// the same detector that the turn check asks, so the detector's word alone no longer stands apart
// from the search. A claim whose turn check is Mates is therefore judged once more, without it: a
// turn generator of the turn's successor with the neutral scorer, under the enumeration budget. Run
// to its end with no turn, and the opponent in check by t5d::in_check: NoTurn, the mate confirmed. A
// turn, or no check: Refuted, and the turn check becomes NotMate, so the claim is a false mate.
// Stopped by its budget, or it threw: Unfinished, the turn check left as the detector's. That generator
// is the detector's own search in another order (t5d/turngen.hpp), and would share a fault in how it
// judges. So the NAIVE DETECTOR (t5d::Detector::Naive), which plays the moves one after another and
// shares only the state machine and the royal-safety test with either, is asked as well, under the
// detector budget (naive_word): where it finishes it must agree, or the claim is Refuted; on many
// boards it does not finish. The program prints how many claims were confirmed, how many of them by the
// naive detector too, and how many were left unfinished. The checksum's definition is unchanged, and
// moves only where a mate is refuted.
//
// THE CLASS of a position, from the two (classify):
//   Found          Mate, a claim, its turn mates;
//   Missed         Mate, no claim (a MISS: a finding);
//   FalseMate      a claim whose turn does not replay or does not mate, whatever the existence;
//                  or a claim where the existence is None (a FALSE MATE: a finding, the
//                  search's soundness);
//   NoMate         None, no claim;
//   Undecided      UndecidedGenerator or UndecidedDetector, and no false mate; with a claim
//                  whose turn mates it is still undecided by the route that is not the search
//                  (counted apart: "the search's mate confirmed"); and Mate with a claim whose
//                  turn the detector left undecided (cause: the search's turn).
// Undecided is neither a pass nor a fail; it is counted by cause and printed by size.
//
// THE SEARCH'S CLAIM at a position (claim_of): no claim, or a claim and its turn check (its turn
// mates; does not replay; does not mate; undecided by the detector). Each undecided position's
// printed line and every position's row of the program's --times file say it, so that the
// positions where the search's own mate was confirmed are named (the tenth delegate's decision of
// 8 December 2026); it changes no class, no existence and no finding.
//
// THE CHECKSUM: FNV-1a 64 (offset 0xCBF29CE484222325, prime 0x100000001B3) over, for each
// position in order, eight bytes each (little-endian) of: the class, the existence, the turns the
// enumeration's generator yielded, the detector calls it made, and the search's claim (the
// TurnCheck's value: 0 no claim, 1 its turn mates, 2 does not replay, 3 does not mate, 4
// undecided by the detector). Nothing of the search's value or nodes: the checksum is the check's
// verdicts, and moves only when a verdict moves, a claim gained or lost among them.
// FINDINGS are the misses, the false mates and the witnesses that did not replay; the exit
// status comes from their count and --expect through fractal_searchcheck::closing, the tool's
// one closing function.

#ifndef FRACTAL_TOOLS_BENCH_MATES_IN_ONE_HPP
#define FRACTAL_TOOLS_BENCH_MATES_IN_ONE_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fractal/search.hpp"
#include "searchcheck_rules.hpp"
#include "selfplay.hpp"
#include "t5d/move.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"

namespace fractal_mates {

/// The depth the search is asked at: NM16's "at depth one".
inline constexpr int kDepth = 1;

/// The budgets of the route that is not the search (header comment). Defaults: the settings of
/// record (docs/gates/G1c-mates.md, "The budgets"). Nodes at fifty times the search's own
/// generator (100,000, SearchOptions) and ten times its detector's, so that a mate the search's
/// budgets cannot reach is a miss here and not an undecided position. Positions held at 200,000,
/// twice the search's own, so that the positions budget, which every target counts alike, binds
/// before the engine's 2 GiB ceiling in bytes, which is an estimate from the sizes of the target's
/// types (the generator met it at 305,380 positions held at 129 boards, about 7.0 KB a position,
/// and at 386,398 to 397,245 at 58 to 82 boards). A stop by that ceiling is counted apart, since
/// where it falls may differ between targets.
struct Budgets {
  /// The enumeration's generator: nodes over its life, and the most positions held at once.
  std::uint64_t generator_nodes = 5000000;
  std::size_t generator_stored = 200000;
  /// Each detector call, on a successor in check or on the search's turn.
  std::uint64_t detector_nodes = 1000000;
  std::size_t detector_stored = 200000;
};

/// Test seams; the defaults are the rules engine's own functions and no hook.
struct Seams {
  bool (*in_check)(const t5d::GameState&) = &t5d::in_check;
  t5d::MateResult (*detect_mate)(const t5d::GameState&, t5d::Detector, const t5d::SearchBudget&) = &t5d::detect_mate;
  /// Called with the search's outcome before it is read; it may change it (a planted result).
  std::function<void(fractal::SearchOutcome&)> on_outcome;
  /// Called with a checkmating turn's moves before they are replayed; it may change them (a
  /// planted witness that does not replay, or replays to another successor).
  std::function<void(std::vector<t5d::Move>&)> on_witness;
  /// Called by run_program with the search it built, once, before the first position is examined:
  /// a test reads the options the search holds. It reads; it sets nothing.
  std::function<void(const fractal::Search&)> on_search;
};

enum class Existence : std::uint8_t { Mate = 0, None, UndecidedGenerator, UndecidedDetector };
const char* existence_name(Existence e) noexcept;

/// What the enumeration found (header comment, "The route that is not the search").
struct Enumeration {
  Existence existence = Existence::None;
  std::vector<t5d::Move> witness;           // the mating turn (existence Mate)
  std::optional<t5d::GameState> successor;  // the witness's successor
  std::uint64_t turns = 0;                  // turns the generator yielded
  std::uint64_t in_check = 0;               // successors in check
  std::uint64_t detector_calls = 0;
  std::uint64_t detector_nodes = 0;         // summed over the calls
  std::uint64_t detector_undecided = 0;     // successors in check the detector left undecided
  std::uint64_t detector_memory_stops = 0;  // of them, stopped by the memory ceiling
  std::uint64_t generator_nodes = 0;        // what the generator spent
  std::uint64_t generator_stored = 0;       // the most positions it held
  fractal::BudgetStop generator_stop = fractal::BudgetStop::None;
  bool generator_failed = false;            // it threw
  std::uint64_t witness_rejected = 0;       // checkmating turns that did not replay (findings)
};

/// The enumeration of `s`, a turn start, under `b` (header comment).
Enumeration enumerate(const t5d::GameState& s, const Budgets& b, const Seams& seams = {});

enum class TurnCheck : std::uint8_t { NoClaim = 0, Mates, DoesNotReplay, NotMate, Undecided };
const char* turn_check_name(TurnCheck t) noexcept;

/// The second judge's word on a position that the detector calls checkmate (header comment).
enum class Judge : std::uint8_t { NotAsked = 0, NoTurn, Refuted, Unfinished };
const char* judge_name(Judge j) noexcept;
Judge judge_mate(const t5d::GameState& mated, const Budgets& b, const Seams& seams = {});
/// The naive detector's word on the same position, under the detector budget (the rules engine's own, whatever a test
/// plants for the other detector): whether it is checkmate, or nothing where it did not finish.
std::optional<bool> naive_word(const t5d::GameState& mated, const Budgets& b);
/// The two together: the generator's word, unless the naive detector finished and found no checkmate.
Judge weigh(Judge generator, std::optional<bool> naive) noexcept;

/// What the search said (header comment, "What the search says"), and what explains it.
struct SearchLook {
  fractal::SearchResult result;
  std::optional<std::vector<t5d::Move>> turn;
  int depth = 0;           // the outcome's depth
  std::size_t iterations = 0;
  bool claims = false;
  TurnCheck turn_check = TurnCheck::NoClaim;
  bool turn_check_memory_stop = false;  // the turn check's detector stopped by the memory ceiling
  Judge judge = Judge::NotAsked;        // the second judge's word on a claim whose turn check was Mates
  bool naive_confirmed = false;         // ... and the naive detector finished and agreed
  fractal::SearchCounters counters;
  /// The root's node report as it returned: its end, whether it skipped, turns yielded and searched,
  /// and what stopped its generator.
  fractal::NodeEnd root_end = fractal::NodeEnd::Leaf;
  bool root_skipped = false;
  std::uint64_t root_yielded = 0;
  std::uint64_t root_searched = 0;
  fractal::BudgetStop root_generator_stop = fractal::BudgetStop::None;
  /// The witness's child (a node at ply 1 at the witness's successor), when the search met it:
  /// its place among the root's children (1 = first), its result, end, check status, detector
  /// stop and whether it took the unproven evaluation.
  bool witness_child_met = false;
  std::uint64_t witness_child_index = 0;
  fractal::SearchResult witness_child_result;
  fractal::NodeEnd witness_child_end = fractal::NodeEnd::Leaf;
  int witness_child_in_check = -1;
  fractal::BudgetStop witness_child_detector_stop = fractal::BudgetStop::None;
  bool witness_child_unproven = false;
};

enum class Class : std::uint8_t { Found = 0, Missed, FalseMate, NoMate, Undecided };
inline constexpr std::size_t kClasses = 5;
const char* class_name(Class c) noexcept;

/// The class of a position from its enumeration and the search's look (header comment).
Class classify(const Enumeration& e, const SearchLook& look) noexcept;

/// The search's claim (header comment): its turn check when it claims, else NoClaim.
TurnCheck claim_of(const SearchLook& look) noexcept;
/// The claim as the undecided lines and the --times rows say it: "no claim", or "a mate in one, "
/// and the turn check's name.
std::string claim_mark(const SearchLook& look);

/// One position examined.
struct Verdict {
  Enumeration enumeration;
  SearchLook look;
  Class cls = Class::NoMate;
};

/// The seconds examine spent on a position's enumeration and on its search: for scale and for
/// choosing a stride (the program's --times), never a check.
struct ExamineSeconds {
  double enumeration = 0;
  double search = 0;
};

/// The evaluator's cache the program gives its search, in entries: the tool's other checks'
/// setting (SearchOptions' own default is 4,096). It shapes no value; the program prints it.
inline constexpr std::size_t kEvalCache = 16384;

/// The search's side of the check: owns a Search whose node hook reads the root's report and the
/// witness's child. `options` are the search's (the tool passes SearchOptions' defaults with its
/// evaluator's path and cache); `options.node_limit` must be empty.
class Examiner {
 public:
  Examiner(const fractal::Net& net, fractal::SearchOptions options, Budgets budgets, Seams seams = {});
  ~Examiner();
  Examiner(const Examiner&) = delete;
  Examiner& operator=(const Examiner&) = delete;

  /// The enumeration (under budgets() and the seams), then one search of `s` at kDepth from a
  /// cleared table, then the class: the one path of the unit cases and of the program. A search
  /// that throws is not caught here (the program's error, exit status 2). `seconds`, if given,
  /// receives the two parts' seconds.
  Verdict examine(const t5d::GameState& s, ExamineSeconds* seconds = nullptr);
  /// The search's look alone at `s`, with `witness_successor` (if any) for the witness's child.
  /// Throws what the search throws (a root that is no turn start, a depth out of range).
  SearchLook look(const t5d::GameState& s, const std::optional<t5d::GameState>& witness_successor);

  fractal::Search& search() noexcept;
  const Budgets& budgets() const noexcept { return budgets_; }

 private:
  struct Context;
  Budgets budgets_;
  Seams seams_;
  std::unique_ptr<Context> ctx_;
  std::unique_ptr<fractal::Search> search_;
};

/// One position of a set, with where it was met and its boards.
struct Position {
  t5d::GameState state;
  std::string where;
  std::size_t boards = 0;
};

/// SET (a), the count of record: the turn starts of the record games `sources` holds (as
/// fractal::selfplay::load_records loads them: the usable START games of the split less those on
/// another set-up), each game's start and the state after each of its turns, its final position
/// included, in the order of the games' numbers and of their turns; a position met again (compared
/// in full) is kept once, where first met. Throws std::runtime_error when a record game is a
/// held-out game of `sources` or not one of its start games (never a held-out game: spec 9.4), or
/// when one of its turns does not replay.
std::vector<Position> start_positions(const fractal::selfplay::Sources& sources);

/// Every `stride`-th of `all`, in order.
std::vector<Position> every(std::vector<Position> all, std::size_t stride);

/// The counts of a run, its checksum and its findings (header comment).
struct Tally {
  std::size_t positions = 0;
  std::array<std::size_t, kClasses> by_class{};
  std::array<std::size_t, 4> by_existence{};
  std::size_t with_mate = 0;               // existence Mate
  std::size_t undecided_generator = 0;     // class Undecided, by cause
  std::size_t undecided_detector = 0;
  std::size_t undecided_search_turn = 0;
  std::size_t undecided_search_confirmed = 0;  // of the undecided, the search's mate confirmed
  std::size_t false_mate_no_mate = 0;      // false mates where the existence is None
  std::size_t false_mate_turn = 0;         // false mates whose turn does not replay or mate
  std::uint64_t turns = 0;
  std::uint64_t in_check = 0;
  std::uint64_t detector_calls = 0;
  std::uint64_t detector_nodes = 0;
  std::uint64_t generator_nodes = 0;
  std::uint64_t witness_rejected = 0;
  std::uint64_t search_nodes = 0;
  /// The claims whose turn the detector called checkmate, by the second judge's word: confirmed, refuted, unfinished.
  std::size_t judged_no_turn = 0;
  std::size_t judged_naive = 0;  // of them, by the naive detector too
  std::size_t judged_refuted = 0;
  std::size_t judged_unfinished = 0;
  /// Stops by the engine's memory ceiling, an estimate in bytes whose reach may differ between
  /// targets: the enumerations' generators, and the detector calls (the enumerations' and the
  /// search's turns').
  std::size_t generator_memory_stops = 0;
  std::uint64_t detector_memory_stops = 0;
  std::uint64_t checksum = fractal::selfplay::kFnvOffset;
  std::vector<std::string> findings;
  std::vector<std::string> undecided;      // one line each: where, boards, cause
};

/// `v`, the verdict at `p`, taken into `t`: its counts, the checksum and, for a miss or a false
/// mate, its finding line.
void add(Tally& t, const Position& p, const Verdict& v);

/// The findings' count: misses, false mates and witnesses rejected.
std::size_t finding_count(const Tally& t) noexcept;

/// The run's closing (fractal_searchcheck::closing): from finding_count and --expect.
fractal_searchcheck::Closing close(const Tally& t, std::optional<std::uint64_t> expected);

/// A miss's or a false mate's line (header comment): where, the witness, what the search returned.
std::string finding_line(const Position& p, const Verdict& v);

/// The program: `fractal-searchcheck --mates start|all ...` (its own usage, kUsage in the source).
/// `args` without the program's name; `all_positions` reads set (b) from a records directory (the
/// tool's own reading of its other checks' positions, stride 1); the text goes to `out`. Each
/// position goes through Examiner::examine, with `seams` (the rules engine's own functions and no
/// hook, unless a test plants a result). Its header prints the search's options as the search
/// holds them and names the net by its content. With `--jobs N` above 1 the positions are examined on N
/// threads, each with an Examiner of its own (a position's verdict depends on nothing examined before
/// it), and taken into the tally in order: the text is the one of a single job, the seconds apart, and
/// the seams must then bear calls from several threads. Returns the exit status: 0, 1 (a finding, or a
/// checksum other than --expect's), or 2 for an error, a search that throws among them (written
/// to stderr).
int run_program(const std::vector<std::string>& args,
                const std::function<std::vector<t5d::GameState>(const std::string&)>& all_positions, std::FILE* out = stdout,
                const Seams& seams = {});

}  // namespace fractal_mates

#endif  // FRACTAL_TOOLS_BENCH_MATES_IN_ONE_HPP

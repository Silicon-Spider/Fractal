// Fractal - include/fractal/search.hpp
//
// The base of the search (docs/SPEC.md 5.3, 5.4, 5.5, 6.1 steps 3, 7 and 9, 6.3; NT3-NT6,
// NA6, NA9; step 8 of spec 14.2, its first piece): the values a search returns, the option
// scores the turn generator orders turns by, the candidate set, the budget rule, and plain
// alpha-beta over whole turns to a fixed depth with the proof rules. Later pieces add the
// transposition table and its hint, iterative deepening, quiescence, pruning, the null move,
// time and threads to these files; none of them is here.
//
// New code written for Fractal, from the spec's text. It reads the rules engine copied from
// Temporal-5D only through its public headers and implements no rule: which turns are legal
// is the turn generator's answer (t5d/turngen.hpp), check status is t5d::in_check's, and the
// depth-first detector is t5d::detect_mate. It never calls per-move exact legality nor the
// unbudgeted verdict functions (CLAUDE.md; spec 6.3, NF13); tools/check_search_calls.py holds
// these files to that. No hand-crafted evaluation: the only evaluator is the net, through
// fractal::Evaluator. No floating point in any decision: the generator's interface takes
// doubles, and every double given to it or read from it is an integer, converted exactly.
//
// THE DEFINITIONS, in this file's words, with the spec's sections.
//
// VALUES (6.1 step 9, 6.3). A Value is an int. The evaluation lies in -kScoreClamp ..
// kScoreClamp (net.hpp: 32,000). PLY counts whole turns from the root (the root is ply 0);
// no node is deeper than kMaxPly. The side to move at a node at ply p that has no legal turn
// and is in check is MATED there, and its score is -(kMate - p), kMate = kScoreClamp +
// kMaxPly + 1: every MATE SCORE has magnitude kMate - p >= kScoreClamp + 1, so it lies
// outside the evaluation's clamp, and a mate sooner scores further out. A STALEMATE (no legal
// turn, not in check) scores exactly 0, a draw. A mate score's DISTANCE is p, the ply of the
// mated node, counted from the root of the search that found it. A score with one side to
// move is never assumed to be the negative of the score of the same position with the other
// side to move (G1b-eval.md ruling 13): negamax's negation of a child's value is the only
// negation.
//
// RESULTS (6.3). A search result is a value, a BOUND and a PROVEN bit. The bound is what the
// value says of the node within the window it was searched with, alpha-beta's usual reading
// with the honest-bounds rule applied: EXACT, LOWER (the node is worth at least the value),
// UPPER (at most), or NONE (nothing). PROVEN means the claim holds of the node's FULL-WIDTH
// VALUE - the value plain minimax gives over every legal turn the generator yields, to the
// same depth, with the same verdicts and the same evaluation at depth 0 - and not merely of
// the turns this search looked at. A result with bound NONE is never proven.
//  - A child's result (v, bound, proven), seen from its parent, is a move worth -v: an exact
//    child gives the move's worth both ways; a child's UPPER bound is a LOWER bound on the
//    move, and a child's LOWER bound an UPPER bound on it. Only a proven child gives either.
//  - A node's LOWER claim is proven when a searched turn whose worth equals the node's value
//    is proven to be worth at least that. Its UPPER claim is proven when no turn was
//    skipped and every searched turn is proven to be worth at most its value. EXACT needs
//    both.
//  - A node SKIPPED A TURN when it stopped pulling turns while legal turns may have been left
//    unsearched, for any reason: the candidate set, a stopped or failed generator, the
//    detector's single witness, the node limit. An alpha-beta cut-off is not a skip; it
//    returns a lower bound as alpha-beta does. A node that skipped a turn never returns an
//    EXACT or an UPPER bound: exact becomes LOWER and upper becomes NONE. So it can prove a
//    win for its mover and never a loss.
//  - The bound follows the node's OWN skips; the proven bit follows everything below it. A
//    node that skipped nothing itself keeps alpha-beta's bound when a child skipped, and its
//    proven bit then says whether the claim still reaches the full-width value: below a
//    candidate-limited child it usually does not (that child's lower bound proves nothing of
//    the turn from below), so such a result is, for example, EXACT and not proven.
//  - A mate score is carried only by a proven result. A node that skipped a turn carries a
//    mate score only as a win for its mover (positive, LOWER): a losing mate score there is
//    replaced by -kScoreClamp, bound NONE, not proven. Any other result that is not proven
//    and whose value is a mate score is replaced by the clamp of its sign, +-kScoreClamp,
//    bound NONE. Hence an unproven score is never a mate, and a reported mate holds of the
//    full-width value, so of the game: a proven LOWER or EXACT mate score for the mover is a
//    win (proves_win), a proven UPPER or EXACT mated score a loss (proves_loss).
//
// ORDERING VALUES (5.3, NT4). One integer per piece kind, read from the loaded net: the mean
// of that kind's material weights in the net's material table over its OWN-side kind rows -
// the 64 view squares - and the five output stacks, 320 weights, rounded toward minus
// infinity (the rounding of 8.4's rescales). The unmoved rows are not read. They are search
// constants, never an evaluation term. Captures are ordered by their RANKS: a kind's rank is
// the number of distinct ordering values below its own (0..11), so kinds of equal value
// share a rank and the order of the ranks is the order of the values.
//
// OPTION SCORES (5.3, NT3). The scorer gives each option of a turn start's playable boards
// (the generator's axes; n of them) an integer, in bands. A board is MANDATORY when the
// engine says the mover must still play it (GameState::mandatory), OPTIONAL when it is
// another playable board of the mover's. A move is QUIET unless it captures or promotes.
//  - Leaving any board, and the arrival half of a non-branching jump onto another playable
//    board: 0. A jump is scored once, on the board it leaves.
//  - A quiet move on a mandatory board: 1 + its quiet rank (0 in this piece: every quiet
//    move scores 1; killers and history will rank them, 0 .. kQuietLevels - 1). So leaving
//    a mandatory board scores below every quiet move on it.
//  - A capture or promotion, on any playable board: C + key, key = victim slot x 12 +
//    attacker slot, the victim slot 1 + the victim's rank for a capture and 0 for a promotion
//    that captures nothing, the attacker slot 11 - the moving piece's rank: by the victim's
//    value, then the attacker's, the lowest attacker first. key <= kMaxCaptureKey (155).
//  - A quiet move on an optional board: -O + its quiet rank. So leaving an optional board
//    (0) scores above every quiet move on it.
//  - A sub-move of the hint (6.1: the transposition table's turn, when it could not be
//    replayed whole), on the board it leaves: H plus the score above. Up to kMaxHintMoves
//    moves; nothing sets a hint in this piece, but the band exists and is tested.
// The constants are set PER POSITION from n and the number of quiet levels L:
//    C = n x L + 1,   O = n x (C + kMaxCaptureKey) + 1,   H = (n + 1) x O,
// and a layout is used only while (min(n, kMaxHintMoves) + 1) x H <= 2^53, so that every sum
// of n option scores is an integer a double holds exactly (with L = 1, up to about 130,000
// playable boards; a position beyond that builds no generator - see THE BUDGET RULE).
//
// WHAT A SUM TELLS (5.3, NT3; proof). Write a turn's sum S as h x H - k x O + P: h the hinted
// sub-moves it holds (0 <= h <= min(n, kMaxHintMoves): a turn plays each board once), k its
// quiet moves on optional boards (0 <= k <= n), and P the sum over its n boards of the rest of
// each option's score - 0 for leaving or an arrival, 1 + rank (at most L) for a quiet move on
// a mandatory board, the rank (at most L - 1) for one on an optional board, C + key (at most
// C + kMaxCaptureKey) for a capture or promotion. So 0 <= P <= n x (C + kMaxCaptureKey) = O -
// 1, and, with R = -k x O + P, -n x O <= R <= O - 1, that is 0 <= R + n x O <= H - 1. Hence,
// exactly, from S alone and for any n:
//    h = floor((S + n x O) / H);   k = -floor((S - h x H) / O);   P = S - h x H + k x O;
// and the turn holds a capture or promotion exactly when P >= C, because without one P <= n x
// L < C and with one P >= C. The same bounds give the order: more hinted sub-moves sum
// higher, whatever else (H exceeds R's whole range); then fewer quiet moves on optional
// boards (O exceeds P's range); then, among turns with no quiet move on an optional board,
// a capture or promotion sums higher than none. A turn with no hinted sub-move sums below
// zero exactly when it plays a quiet move on an optional board; one with a hinted sub-move
// sums at least H - n x O = O > 0.
//
// THE CANDIDATE SET (5.5, NT6). At the root, every legal turn. Below it, MANDATORY BOARDS
// ONLY: a turn is a candidate when it plays no quiet move on an optional board. The node
// stops pulling when the generator's bound() is below zero - by the proof above, every turn
// left then plays a quiet move on an optional board and holds no hinted sub-move - and it
// passes over a turn it pulls that is not a candidate (one whose sum shows k > 0; with no
// hinted sub-move, every turn after it is no candidate either, and it stops). WIDENING and
// the MATE GUARD (6.3): while the node has searched no turn, or its best value is a mated
// score, the limit does not apply - it pulls from the full set - so a node with no legal turn
// in the candidate set is not taken as mated, and a node all of whose candidates are mated
// goes on to the turns that may escape. The limit is a switch (SearchOptions::
// candidate_limit; off: the full set everywhere), as NM15 needs.
//
// THE BUDGET RULE (5.4, NT5). Every generator spends one budget over its life, in generator
// nodes and positions held: SearchOptions::generator_nodes (at least 1) plus the position's
// pseudo-legal move count (t5d::count_moves), so always more than the move count, and at most
// SearchOptions::generator_stored positions held at once (SearchBudget::max_stored); never the
// wall clock. Behind both stays the engine's memory ceiling (2 GiB, SearchBudget::max_bytes), a
// ceiling in BYTES BY ESTIMATE, which may differ between targets and so must decide nothing in
// a deterministic search: the budgets are meant to bind first, and the search COUNTS what
// stopped each generator and each detector call so that a run shows whether the ceiling ever
// bound. The engine's statistics name no limit; the search reads the stop (BudgetStop) from
// what they record: the memory flag (SearchStats::stopped_by_memory); else more positions held
// than the budget allowed (SearchStats::stored > max_stored, which only that limit's stop
// leaves); else the node budget, the one limit left (no time limit is ever set). A stop by
// positions held is a stop like any other: it proves nothing, and the node goes on as below. A generator stopped
// by its budget proves nothing: the turns it yielded are searched and the node returns at
// most a lower bound. A generator that throws is destroyed at once, proves nothing and is
// never asked again; it is treated as a stopped one. A node whose generator yielded no turn
// and was stopped, threw, or could not be built (the scorer's layout does not fit) asks the
// depth-first detector (t5d::detect_mate, Detector::Hypercuboid) under a second budget,
// SearchOptions::detector_nodes and detector_stored. If the detector finds a legal turn, its
// witness is replayed whole - each move checked as pseudo-legal and applied, then the turn
// submitted under the engine's check ruling, the submission test - and searched as the node's
// one turn; a witness that fails the replay proves nothing. If the detector proves there is no
// legal turn (a terminated search, never a budget stop), that stands for the generator's
// exhaustion: check status is then asked of t5d::in_check, as at an exhausted node (6.3, "the
// generator's exhaustion, then in_check"), mated if in check and stalemate otherwise; the
// detector's own split between checkmate and stalemate is not read, so that every verdict takes
// its check status from one function. If the detector stops, the node takes its static
// evaluation with bound NONE and proven clear. At the root alone a detector its node or
// positions budget stopped is asked again, both budgets doubled each time (at most 40 times),
// until it answers or its memory ceiling stops it, so that the root always has a legal turn when
// one exists: the best searched turn, or the first turn its generator yielded (when the node
// limit cut every turn short), or the detector's witness.
//
// THE SEARCH (6.1, 6.3; NA6, NA9). Depth-first alpha-beta in negamax form, fail-soft, over
// whole turns, to a fixed depth in turns, on one thread. At depth 0, the static evaluation
// through the one Evaluator the search owns. Above it, in order: the scorer, the generator,
// turns pulled best first within the candidate set, each child searched with the window
// (-beta, -max(alpha, best)); a cut-off when a value reaches beta. VERDICTS from the rules
// engine alone: a generator EXHAUSTED having yielded no turn, then t5d::in_check - mated, or
// stalemate; or, where the generator yielded no turn and stopped, threw or was not built, the
// detector's terminated proof that there is none, then t5d::in_check likewise. in_check is
// asked at those two kinds of node and nowhere else in this piece. A NODE LIMIT, when set,
// stops the search deterministically: a node (other than the root) is not entered once the
// count of nodes entered has reached it; every node then unwinding has skipped a turn, and
// the result of a child cut short is never used.

#ifndef FRACTAL_SEARCH_HPP
#define FRACTAL_SEARCH_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "fractal/evaluator.hpp"
#include "fractal/net.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"

namespace fractal {

// ==== A. Values (6.1 step 9, 6.3) ===================================================

using Value = int;

/// The deepest ply a node can be at: the most a search's depth in turns may be.
inline constexpr int kMaxPly = 255;
/// The mate constant: a side mated at ply p scores -(kMate - p).
inline constexpr Value kMate = kScoreClamp + kMaxPly + 1;  // 32,256
/// The least magnitude of a mate score: kScoreClamp + 1.
inline constexpr Value kMateLeast = kMate - kMaxPly;  // 32,001
/// Above every value a search returns: the open window's edges.
inline constexpr Value kInfinity = kMate + 1;

/// The score of the side to move at a node at `ply` that is mated there.
constexpr Value mated_at(int ply) noexcept { return -(kMate - ply); }
/// The score, for the other side, of a mate delivered on the node at `ply`.
constexpr Value mating_at(int ply) noexcept { return kMate - ply; }
/// Whether `v` is a mate score: outside the evaluation's clamp.
constexpr bool is_mate_score(Value v) noexcept { return v >= kMateLeast || v <= -kMateLeast; }
/// Whether `v` is a mated score: a mate score against the side whose value it is.
constexpr bool is_mated_score(Value v) noexcept { return v <= -kMateLeast; }
/// A mate score's distance: the ply of the mated node, counted from the root.
constexpr int mate_distance(Value v) noexcept { return kMate - (v < 0 ? -v : v); }

/// What a result's value says of its node (header comment, "Results").
enum class Bound : std::uint8_t { None = 0, Lower, Upper, Exact };

const char* bound_name(Bound b) noexcept;

/// A search result: the value, its bound, and whether the claim is proven.
struct SearchResult {
  Value value = 0;
  Bound bound = Bound::None;
  bool proven = false;

  friend bool operator==(const SearchResult&, const SearchResult&) noexcept = default;
};

/// A proven win for the side to move: a mate score, positive, LOWER or EXACT, proven.
constexpr bool proves_win(const SearchResult& r) noexcept {
  return r.proven && r.value >= kMateLeast && (r.bound == Bound::Lower || r.bound == Bound::Exact);
}
/// A proven loss for the side to move: a mated score, UPPER or EXACT, proven.
constexpr bool proves_loss(const SearchResult& r) noexcept {
  return r.proven && r.value <= -kMateLeast && (r.bound == Bound::Upper || r.bound == Bound::Exact);
}

// ==== B. Ordering values and option scores (5.3) ====================================

/// The ordering values and their ranks, by t5d::index_of(kind) (header comment).
struct OrderingValues {
  std::array<int, t5d::kPieceKindCount> value{};
  std::array<int, t5d::kPieceKindCount> rank{};

  friend bool operator==(const OrderingValues&, const OrderingValues&) noexcept = default;
};

/// The ordering values of `net` (NT4). Throws std::logic_error for a net not validated.
OrderingValues ordering_values(const Net& net);

/// Quiet ranks per band (killers and history come later; all quiet moves rank 0 here).
inline constexpr int kQuietLevels = 1;
/// The most sub-moves a hint holds (6, the table's "up to three sub-moves").
inline constexpr int kMaxHintMoves = 3;
/// The largest capture key: victim slot 12, attacker slot 11.
inline constexpr int kMaxCaptureKey = 12 * 12 + 11;  // 155
/// The largest magnitude a sum may reach: every integer up to it is a double, exactly.
inline constexpr std::int64_t kExactLimit = std::int64_t{1} << 53;

/// What a turn's sum tells (header comment, "What a sum tells").
struct SumReading {
  int hinted = 0;          // hinted sub-moves it holds
  int optional_quiet = 0;  // quiet moves on optional boards it plays
  bool capture = false;    // it holds a capture or a promotion

  friend bool operator==(const SumReading&, const SumReading&) noexcept = default;
};

/// The bands for a position of `boards` playable boards (header comment, "Option scores").
struct BandLayout {
  int boards = 0;
  int quiet_levels = kQuietLevels;
  int hint_moves = 0;          // min(boards, kMaxHintMoves)
  std::int64_t capture = 0;    // C
  std::int64_t optional = 0;   // O
  std::int64_t hint = 0;       // H

  /// The layout, or nullopt if `boards` < 1, `quiet_levels` < 1, or the sums would not stay
  /// within kExactLimit.
  static std::optional<BandLayout> make(int boards, int quiet_levels = kQuietLevels) noexcept;

  /// The reading of the sum of one option score per board (exact; header comment).
  SumReading read(std::int64_t sum) const noexcept;

  friend bool operator==(const BandLayout&, const BandLayout&) noexcept = default;
};

/// The integer a double holds, if it is a finite integer within kExactLimit; else nullopt.
std::optional<std::int64_t> exact_integer(double x) noexcept;

/// Where a scorer serves (header comment): the root, or a node below it. Both score alike in
/// this piece; quiescence will add its own.
enum class ScoreRole : std::uint8_t { Root = 0, Below };

/// The search's scorer (header comment, "Option scores"), for one turn start. It keeps a
/// reference to the state and to the ordering values, which must outlive it.
class OptionScorer final : public t5d::TurnScorer {
 public:
  /// Throws std::invalid_argument for a hint of more than kMaxHintMoves moves.
  OptionScorer(const t5d::GameState& turn_start, const OrderingValues& ordering, ScoreRole role,
               std::span<const t5d::Move> hint = {});

  /// Whether the position's sums fit (BandLayout::make); a scorer that does not fit scores
  /// nothing, and its score functions throw std::logic_error.
  bool fits() const noexcept { return layout_.has_value(); }
  const BandLayout& layout() const;
  ScoreRole role() const noexcept { return role_; }

  /// The integer scores (header comment).
  std::int64_t leave_score(int timeline) const;
  std::int64_t move_score(const t5d::Move& m, int timeline) const;

  /// The same, as the generator takes them: integers a double holds exactly.
  double leave(int timeline) const override;
  double move(const t5d::Move& m, int timeline) const override;

  /// Whether the board of `timeline` is one of the mover's optional boards.
  bool optional_board(int timeline) const noexcept;
  /// The capture key of a capturing or promoting move (0..kMaxCaptureKey).
  int capture_key(const t5d::Move& m) const noexcept;

 private:
  // A quiet move's rank within its band: 0 .. quiet_levels - 1. Killers and history (5.3)
  // come in through here; every quiet move ranks 0 in this piece.
  int quiet_rank(const t5d::Move& m) const noexcept;
  bool hinted(const t5d::Move& m) const noexcept;

  const t5d::GameState& state_;
  const OrderingValues& ordering_;
  ScoreRole role_;
  std::vector<t5d::Move> hint_;
  std::optional<BandLayout> layout_;
};

// ==== C. The search's options, counters and hooks ===================================

/// What a search may spend and how it searches (header comment).
struct SearchOptions {
  /// Generator nodes each generator may spend, on top of the position's move count (5.4); at
  /// least 1.
  std::uint64_t generator_nodes = 100000;
  /// The most positions a generator may hold at once (5.4; SearchBudget::max_stored).
  std::size_t generator_stored = 100000;
  /// Nodes the depth-first detector may spend, when a generator yielded no turn (5.4).
  std::uint64_t detector_nodes = 100000;
  /// The most positions the detector may hold at once (SearchBudget::max_stored).
  std::size_t detector_stored = 100000;
  /// "Mandatory boards only" below the root (5.5). Off: the full set everywhere.
  bool candidate_limit = true;
  /// The most nodes the search enters; none, no limit.
  std::optional<std::uint64_t> node_limit;
  /// The evaluator's content cache, in entries, and its options (path, scope, counting).
  std::size_t eval_cache = 4096;
  EvaluatorOptions evaluator;
};

/// What a search did, from its start.
struct SearchCounters {
  std::uint64_t nodes = 0;                // nodes entered
  std::uint64_t leaves = 0;               // nodes at depth 0
  std::uint64_t evaluations = 0;          // static evaluations asked of the evaluator
  std::uint64_t generators_built = 0;
  std::uint64_t generators_exhausted = 0;
  std::uint64_t generators_stopped = 0;   // by their budget: the three below, summed
  std::uint64_t generators_stopped_by_nodes = 0;
  std::uint64_t generators_stopped_by_positions = 0;
  std::uint64_t generators_stopped_by_memory = 0;  // the ceiling in bytes: never meant to bind
  std::uint64_t generators_failed = 0;    // threw, in construction or in next()
  /// What the generators spent (those that did not throw, read before each is destroyed):
  /// nodes summed and the most one spent; the most positions one held. (Their bytes are an
  /// estimate that is not deterministic: SearchEstimates.)
  std::uint64_t generator_nodes_spent = 0;
  std::uint64_t generator_nodes_most = 0;
  std::uint64_t generator_stored_most = 0;
  std::uint64_t layouts_unfit = 0;        // positions whose sums could not be held exactly
  std::uint64_t turns_pulled = 0;         // turns the generators yielded
  std::uint64_t turns_searched = 0;       // children searched (the witnesses included)
  std::uint64_t candidate_stops = 0;      // nodes where the candidate limit ended the pulling
  std::uint64_t widenings = 0;            // nodes that searched a turn outside the candidate set
  std::uint64_t cutoffs = 0;
  std::uint64_t checks_asked = 0;         // calls of in_check
  std::uint64_t mates = 0;                // verdicts: mated
  std::uint64_t stalemates = 0;
  std::uint64_t detector_calls = 0;
  std::uint64_t detector_stopped_by_nodes = 0;  // calls its budget stopped, by what
  std::uint64_t detector_stopped_by_positions = 0;
  std::uint64_t detector_stopped_by_memory = 0;
  std::uint64_t detector_nodes_spent = 0;  // summed over the calls
  std::uint64_t detector_stored_most = 0;
  std::uint64_t detector_proofs = 0;      // no legal turn, proven by the detector
  std::uint64_t witnesses_searched = 0;
  std::uint64_t witnesses_rejected = 0;   // failed the replay
  std::uint64_t unproven_evaluations = 0; // the detector stopped too
  std::uint64_t nodes_refused = 0;        // not entered: the node limit

  friend bool operator==(const SearchCounters&, const SearchCounters&) noexcept = default;
};

/// Every counter by name, in the order declared. A name ending in "_most" is a maximum, the
/// rest are counts (so that a tool sums the one kind and takes the largest of the other).
std::vector<std::pair<const char*, std::uint64_t>> named_counters(const SearchCounters& c);

/// What a search measured that is NOT deterministic, kept apart from the counters (which a
/// node-limited single-thread search reproduces exactly).
struct SearchEstimates {
  /// The most bytes one generator held by its own estimate (t5d::TurnGenerator::memory_bytes).
  /// That estimate counts the capacity of the tables the engine lends a generator from a
  /// per-thread pool of tables left by earlier searches, so it depends on what ran before on
  /// the thread, besides differing between targets. The generator's memory ceiling does not
  /// count the lent tables, so a stop by the ceiling does not depend on them.
  std::uint64_t generator_bytes_most = 0;
};

/// How a node's pulling ended.
enum class NodeEnd : std::uint8_t {
  Leaf = 0,        // depth 0: no generator
  Exhausted,       // every legal turn was yielded
  Cutoff,          // a value reached beta
  CandidateLimit,  // the candidate set's end
  Stopped,         // the generator's budget
  Failed,          // the generator (or its scorer) threw
  Unfit,           // no generator: the layout does not fit
  Refused,         // the node limit: not entered
  Aborted,         // the node limit: cut short inside
};

const char* node_end_name(NodeEnd e) noexcept;

/// What stopped a generator or a detector call (header comment, "The budget rule").
enum class BudgetStop : std::uint8_t {
  None = 0,   // not stopped by its budget
  Nodes,      // SearchBudget::max_nodes
  Positions,  // SearchBudget::max_stored: positions held
  Memory,     // SearchBudget::max_bytes: the ceiling in bytes, by estimate
};

const char* budget_stop_name(BudgetStop s) noexcept;

/// The stop a search's statistics show under the budget it was given: the memory flag, else
/// more positions held than max_stored, else the node budget (no time limit is assumed).
BudgetStop budget_stop(const t5d::SearchStats& stats, const t5d::SearchBudget& budget) noexcept;

/// One node, as the search leaves it (for the tests' hook).
struct NodeReport {
  const t5d::GameState* state = nullptr;
  int ply = 0;
  int depth = 0;
  Value alpha = 0;  // the window it was given
  Value beta = 0;
  SearchResult result;
  /// The best value before the mate-score rules of the header comment (Value of no turn:
  /// -kInfinity).
  Value best = 0;
  NodeEnd end = NodeEnd::Leaf;
  bool skipped = false;      // a turn was, or may have been, left unsearched
  bool widened = false;      // a turn outside the candidate set was searched
  bool candidate_limited = false;  // the candidate limit applied at this node (below the root, switched on)
  std::uint64_t yielded = 0;   // turns its generator yielded
  std::uint64_t searched = 0;  // children searched
  bool verdict = false;        // mated or stalemate, from the rules engine
  bool detector = false;       // the detector was asked
  bool witness = false;        // the detector's witness was searched
  bool unproven_evaluation = false;
  /// The node's generator, read before it was destroyed (zero when none was built, or it
  /// threw): what stopped it, the nodes it spent, the most positions it held, its bytes by its
  /// own estimate (not deterministic: SearchEstimates).
  BudgetStop generator_stop = BudgetStop::None;
  std::uint64_t generator_nodes = 0;
  std::uint64_t generator_stored = 0;
  std::uint64_t generator_bytes = 0;
  /// The node's last detector call (the root may ask more than once), the same.
  BudgetStop detector_stop = BudgetStop::None;
  std::uint64_t detector_nodes = 0;
  std::uint64_t detector_stored = 0;
};

/// The points at which a test may make a generator fail (SearchSeams::on_generator).
enum class GeneratorPoint : std::uint8_t {
  Scoring = 0,  // inside the scorer, while the generator is built
  Next,         // just before next() is called
  Threw,        // the generator (or the scorer) threw; it is destroyed next
};

/// Test seams. The defaults are the engine's own functions and no hook.
struct SearchSeams {
  /// Check status (R1), asked only at a verdict: at a node whose generator was exhausted
  /// having yielded no turn, or whose detector's terminated search proved there is none.
  bool (*in_check)(const t5d::GameState&) = &t5d::in_check;
  /// The depth-first detector, always given a budget.
  t5d::MateResult (*detect_mate)(const t5d::GameState&, t5d::Detector, const t5d::SearchBudget&) = &t5d::detect_mate;
  /// Called with every node's report as it returns.
  std::function<void(const NodeReport&)> on_node;
  /// Called at each GeneratorPoint with the generator's number (1, 2, ... in the order the
  /// search builds them) and the node's state; it may throw, to stand for the generator.
  std::function<void(GeneratorPoint, std::uint64_t, const t5d::GameState&)> on_generator;
  /// The memory ceiling in bytes given to every generator and detector call (SearchBudget::
  /// max_bytes): 0, the engine's own (t5d::kDefaultSearchBytes). Only a test sets it, to make
  /// the ceiling bind.
  std::size_t memory_ceiling = 0;
};

/// Where the root's turn came from.
enum class RootTurn : std::uint8_t {
  None = 0,     // no legal turn was found
  Best,         // the best of the turns searched
  FirstPulled,  // no turn was searched to the end (the node limit): the generator's first
  Witness,      // the detector's witness, searched
};

/// A search's answer.
struct SearchOutcome {
  SearchResult result;
  /// The root's turn: moves in an order in which they can be played.
  std::optional<std::vector<t5d::Move>> turn;
  RootTurn turn_from = RootTurn::None;
  /// The principal variation: each turn's moves, the root's first.
  std::vector<std::vector<t5d::Move>> line;
  /// The node limit stopped the search.
  bool stopped = false;
  SearchCounters counters;
  /// Not deterministic (SearchEstimates): never compared, only reported.
  SearchEstimates estimates;
};

// ==== D. The search ==================================================================

class Search {
 public:
  /// A search with `net`, which must outlive it and stay validated. Throws std::logic_error
  /// for a net not validated, std::invalid_argument for an evaluator option refused.
  explicit Search(const Net& net, SearchOptions options = {}, SearchSeams seams = {});
  ~Search();
  Search(const Search&) = delete;
  Search& operator=(const Search&) = delete;

  /// Searches the turn start `root` to `depth` turns (1 .. kMaxPly). Throws
  /// std::invalid_argument for a depth out of range or a state that is not a turn start.
  SearchOutcome run(const t5d::GameState& root, int depth);

  const SearchOptions& options() const noexcept { return options_; }
  const OrderingValues& ordering() const noexcept { return ordering_; }
  Evaluator& evaluator() noexcept { return *evaluator_; }

 private:
  using Turn = std::vector<t5d::Move>;
  using Line = std::vector<Turn>;

  SearchResult node(const t5d::GameState& s, int depth, Value alpha, Value beta, int ply, Line& line);
  Value evaluate(const t5d::GameState& s);
  t5d::SearchBudget budget(std::uint64_t nodes, std::size_t stored) const noexcept;
  t5d::MateResult ask_detector(const t5d::GameState& s, const t5d::SearchBudget& b, NodeReport& rep);
  bool replay(const t5d::GameState& s, const std::vector<t5d::Move>& moves, t5d::GameState& out);

  const Net& net_;
  SearchOptions options_;
  SearchSeams seams_;
  OrderingValues ordering_;
  std::unique_ptr<Evaluator> evaluator_;
  t5d::MoveList scratch_;
  SearchCounters counters_;
  SearchEstimates estimates_;
  std::uint64_t generators_ = 0;  // generators numbered so far, for the seam
  bool aborted_ = false;
  std::optional<Turn> root_first_;
  std::optional<Turn> root_witness_;
};

}  // namespace fractal

#endif  // FRACTAL_SEARCH_HPP

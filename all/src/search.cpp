// Fractal - src/search.cpp
//
// The search of include/fractal/search.hpp (docs/SPEC.md 5.3, 5.4, 5.5, 6, 6.1, 6.2, 6.3; NA1,
// NA2, NA5): the ordering values, the option scores and what their sums tell, the quiescence
// scorer and the exchange test, the candidate set, the budget rule, alpha-beta over whole turns
// with the proof rules, the table's probe and store, the hint, PVS, the driver (iterative
// deepening, aspiration), quiescence, and the heuristics' ground (the depth a claim is of: the
// shallower result's typing and the take rule; the static evaluation at a node of depth 1 or
// more; their options, tag, counters and reports), as defined there.
//
// New code written for Fractal, from the spec's text. It calls the rules engine copied from
// Temporal-5D through its public headers only, and implements no rule. The turns it searches
// come from the turn generator, or are the depth-first detector's witness replayed whole and
// submitted under the engine's check ruling, or the hint replayed whole the same way (its
// sub-moves unpacked from the generator's own moves of one piece, tt.hpp); check status is
// asked only of a node proven to have no turn. No floating point decides anything:
// exact_integer is the one place a double from the generator is read, and it only converts an
// integer.

#include "fractal/search.hpp"
#include "t5d/reuse.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "fractal/features.hpp"
#include "t5d/movegen.hpp"

namespace fractal {

namespace {

using t5d::GameState;
using t5d::Move;

// floor(a / b) for b > 0, rounding toward minus infinity.
constexpr std::int64_t floor_div(std::int64_t a, std::int64_t b) noexcept {
  const std::int64_t q = a / b;
  return (a % b != 0 && a < 0) ? q - 1 : q;
}

// a x b into `out` if it stays within `limit` (a, b, limit non-negative).
constexpr bool product_within(std::int64_t a, std::int64_t b, std::int64_t limit, std::int64_t& out) noexcept {
  if (a != 0 && b > limit / a) return false;
  out = a * b;
  return out <= limit;
}

constexpr std::uint64_t saturating_add(std::uint64_t a, std::uint64_t b) noexcept {
  return a > std::numeric_limits<std::uint64_t>::max() - b ? std::numeric_limits<std::uint64_t>::max() : a + b;
}

// What a child's result, seen from its parent, proves of the move that reached it.
bool proves_at_least(const SearchResult& child) noexcept {
  return child.proven && (child.bound == Bound::Exact || child.bound == Bound::Upper);
}
bool proves_at_most(const SearchResult& child) noexcept {
  return child.proven && (child.bound == Bound::Exact || child.bound == Bound::Lower);
}

// The scorer the generator is given when a test watches the generators: every score asked
// first passes the seam, which may throw as a failing generator would.
class SeamScorer final : public t5d::TurnScorer {
 public:
  SeamScorer(const OptionScorer& inner, const SearchSeams& seams, std::uint64_t id, const GameState& s)
      : inner_(inner), seams_(seams), id_(id), s_(s) {}
  double leave(int timeline) const override {
    seams_.on_generator(GeneratorPoint::Scoring, id_, s_);
    return inner_.leave(timeline);
  }
  double move(const Move& m, int timeline) const override {
    seams_.on_generator(GeneratorPoint::Scoring, id_, s_);
    return inner_.move(m, timeline);
  }

 private:
  const OptionScorer& inner_;
  const SearchSeams& seams_;
  std::uint64_t id_;
  const GameState& s_;
};

}  // namespace

// ==== A. Values ======================================================================

const char* bound_name(Bound b) noexcept {
  switch (b) {
    case Bound::None: return "none";
    case Bound::Lower: return "lower";
    case Bound::Upper: return "upper";
    case Bound::Exact: return "exact";
  }
  return "?";
}

SearchResult node_result(Value best, Value alpha, Value beta, bool skipped, bool lower_support, bool upper_ok) noexcept {
  Bound bound = best >= beta ? Bound::Lower : best <= alpha ? Bound::Upper : Bound::Exact;
  if (skipped) {
    if (bound == Bound::Exact) bound = Bound::Lower;
    if (bound == Bound::Upper) bound = Bound::None;
  }
  bool proven = false;
  switch (bound) {
    case Bound::Exact: proven = lower_support && upper_ok; break;
    case Bound::Lower: proven = lower_support; break;
    case Bound::Upper: proven = upper_ok && !skipped; break;
    case Bound::None: proven = false; break;
  }
  Value value = best;
  if (skipped && is_mated_score(value)) {
    // A node that skipped a turn never proves a loss.
    value = -kScoreClamp;
    bound = Bound::None;
    proven = false;
  }
  if (bound == Bound::Exact && !proven) {
    // An exact mate claim that is not proven keeps the half that is: a mating score whose turn
    // is proven worth at least it, as LOWER; a mated score every turn of which is proven worth
    // at most it, nothing skipped, as UPPER (header comment, "Results").
    if (value >= kMateLeast && lower_support) {
      bound = Bound::Lower;
      proven = true;
    } else if (is_mated_score(value) && upper_ok && !skipped) {
      bound = Bound::Upper;
      proven = true;
    }
  }
  if (!proven && is_mate_score(value)) {
    // An unproven score is never a mate.
    value = value > 0 ? kScoreClamp : -kScoreClamp;
    bound = Bound::None;
  }
  return SearchResult{value, bound, proven};
}

SearchResult as_shallower(const SearchResult& r) noexcept {
  // The halves that hold at every deeper depth (header comment, "The depth a claim is of").
  if (proves_win(r)) return SearchResult{r.value, Bound::Lower, true};
  if (proves_loss(r)) return SearchResult{r.value, Bound::Upper, true};
  // Everything else is not proven; an unproven score is never a mate.
  if (is_mate_score(r.value)) return SearchResult{r.value > 0 ? kScoreClamp : -kScoreClamp, Bound::None, false};
  return SearchResult{r.value, r.bound, false};
}

SearchResult taken_result(const SearchResult& r, int result_depth, int needed) noexcept {
  return result_depth >= needed ? r : as_shallower(r);
}

const char* node_end_name(NodeEnd e) noexcept {
  switch (e) {
    case NodeEnd::Leaf: return "leaf";
    case NodeEnd::Exhausted: return "exhausted";
    case NodeEnd::Cutoff: return "cut-off";
    case NodeEnd::CandidateLimit: return "candidate limit";
    case NodeEnd::Stopped: return "stopped";
    case NodeEnd::Failed: return "failed";
    case NodeEnd::Unfit: return "unfit";
    case NodeEnd::Refused: return "refused";
    case NodeEnd::Aborted: return "aborted";
    case NodeEnd::TableCut: return "table cut";
    case NodeEnd::HintCut: return "hint cut";
    case NodeEnd::QLeaf: return "q leaf";
    case NodeEnd::StandPatCut: return "stand-pat cut";
    case NodeEnd::NoCapture: return "no capture";
    case NodeEnd::CaptureBandEnd: return "capture band end";
    case NodeEnd::CaptureCap: return "capture cap";
    case NodeEnd::EvasionCap: return "evasion cap";
    case NodeEnd::ReverseFutility: return "reverse futility";
    case NodeEnd::NullCut: return "null cut";
    case NodeEnd::LateMoveCap: return "late-move cap";
  }
  return "?";
}

const char* hint_use_name(HintUse h) noexcept {
  switch (h) {
    case HintUse::None: return "none";
    case HintUse::Replayed: return "replayed";
    case HintUse::Band: return "band";
    case HintUse::Failed: return "failed";
  }
  return "?";
}

std::vector<std::pair<const char*, std::uint64_t>> named_counters(const SearchCounters& c) {
  return {
      {"nodes", c.nodes},
      {"leaves", c.leaves},
      {"evaluations", c.evaluations},
      {"generators_built", c.generators_built},
      {"generators_exhausted", c.generators_exhausted},
      {"generators_stopped", c.generators_stopped},
      {"generators_stopped_by_nodes", c.generators_stopped_by_nodes},
      {"generators_stopped_by_positions", c.generators_stopped_by_positions},
      {"generators_stopped_by_memory", c.generators_stopped_by_memory},
      {"generators_failed", c.generators_failed},
      {"generator_nodes_spent", c.generator_nodes_spent},
      {"generator_nodes_most", c.generator_nodes_most},
      {"generator_stored_most", c.generator_stored_most},
      {"layouts_unfit", c.layouts_unfit},
      {"turns_pulled", c.turns_pulled},
      {"turns_searched", c.turns_searched},
      {"candidate_stops", c.candidate_stops},
      {"widenings", c.widenings},
      {"cutoffs", c.cutoffs},
      {"checks_asked", c.checks_asked},
      {"mates", c.mates},
      {"stalemates", c.stalemates},
      {"detector_calls", c.detector_calls},
      {"detector_stopped_by_nodes", c.detector_stopped_by_nodes},
      {"detector_stopped_by_positions", c.detector_stopped_by_positions},
      {"detector_stopped_by_memory", c.detector_stopped_by_memory},
      {"detector_nodes_spent", c.detector_nodes_spent},
      {"detector_stored_most", c.detector_stored_most},
      {"detector_proofs", c.detector_proofs},
      {"witnesses_searched", c.witnesses_searched},
      {"witnesses_rejected", c.witnesses_rejected},
      {"unproven_evaluations", c.unproven_evaluations},
      {"nodes_refused", c.nodes_refused},
      {"table_probes", c.table_probes},
      {"table_hits", c.table_hits},
      {"table_cuts", c.table_cuts},
      {"table_cuts_deeper", c.table_cuts_deeper},
      {"table_stores", c.table_stores},
      {"table_mates_unusable", c.table_mates_unusable},
      {"hints_replayed", c.hints_replayed},
      {"hints_failed", c.hints_failed},
      {"hint_cuts", c.hint_cuts},
      {"hints_matched", c.hints_matched},
      {"hints_unmatched", c.hints_unmatched},
      {"hints_outside_candidates", c.hints_outside_candidates},
      {"hint_band_nodes", c.hint_band_nodes},
      {"pvs_researches", c.pvs_researches},
      {"iterations", c.iterations},
      {"aspiration_fail_lows", c.aspiration_fail_lows},
      {"aspiration_fail_highs", c.aspiration_fail_highs},
      {"q_nodes", c.q_nodes},
      {"q_roots", c.q_roots},
      {"q_in_check", c.q_in_check},
      {"stand_pats", c.stand_pats},
      {"stand_pat_cutoffs", c.stand_pat_cutoffs},
      {"q_no_capture", c.q_no_capture},
      {"q_capture_turns", c.q_capture_turns},
      {"q_evasions", c.q_evasions},
      {"q_capture_caps", c.q_capture_caps},
      {"q_evasion_caps", c.q_evasion_caps},
      {"q_evasion_extra_pulls", c.q_evasion_extra_pulls},
      {"q_exchange_refusals", c.q_exchange_refusals},
      {"checks_spared", c.checks_spared},
      {"q_checks_asked", c.q_checks_asked},
      {"q_stores_withheld", c.q_stores_withheld},
      {"rfp_cuts", c.rfp_cuts},
      {"null_tries", c.null_tries},
      {"null_cuts", c.null_cuts},
      {"null_refused", c.null_refused},
      {"mate_threats", c.mate_threats},
      {"iir_nodes", c.iir_nodes},
      {"lmr_reductions", c.lmr_reductions},
      {"lmr_reductions_deep", c.lmr_reductions_deep},
      {"lmr_researches", c.lmr_researches},
      {"lmr_restored", c.lmr_restored},
      {"caps_reached", c.caps_reached},
      {"cap_skips", c.cap_skips},
      {"caps_withheld_by_guard", c.caps_withheld_by_guard},
      {"rank_skips", c.rank_skips},
      {"rank_withheld", c.rank_withheld},
      {"quiet_cutoffs", c.quiet_cutoffs},
      {"quiet_cutoffs_over_killer_size", c.quiet_cutoffs_over_killer_size},
      {"killer_hits", c.killer_hits},
      {"first_turn_cutoffs", c.first_turn_cutoffs},
      {"inner_evaluations", c.inner_evaluations},
      {"inner_checks_asked", c.inner_checks_asked},
      {"inner_checks_spared", c.inner_checks_spared},
  };
}

const char* budget_stop_name(BudgetStop s) noexcept {
  switch (s) {
    case BudgetStop::None: return "none";
    case BudgetStop::Nodes: return "nodes";
    case BudgetStop::Positions: return "positions held";
    case BudgetStop::Memory: return "memory ceiling";
  }
  return "?";
}

BudgetStop budget_stop(const t5d::SearchStats& stats, const t5d::SearchBudget& budget) noexcept {
  if (!stats.stopped_by_budget) return BudgetStop::None;
  if (stats.stopped_by_memory) return BudgetStop::Memory;
  if (stats.stored > budget.max_stored) return BudgetStop::Positions;
  return BudgetStop::Nodes;
}

// ==== B. Ordering values and option scores ==========================================

OrderingValues ordering_values(const Net& net) {
  if (!net.validated()) throw std::logic_error("ordering values: the net has not passed validation");
  const NetParams& p = net.params();
  OrderingValues out;
  constexpr std::int64_t kWeights = 64 * kStacks;  // 320 per kind
  for (int k = 0; k < t5d::kPieceKindCount; ++k) {
    const auto kind = static_cast<t5d::PieceKind>(k);
    std::int64_t sum = 0;
    for (int sq = 0; sq < 64; ++sq) {
      const int row = piece_row(kind, Side::Own, sq);
      for (int stack = 0; stack < kStacks; ++stack) {
        sum += p.material[static_cast<std::size_t>(row * kStacks + stack)];
      }
    }
    out.value[static_cast<std::size_t>(k)] = static_cast<int>(floor_div(sum, kWeights));
  }
  for (std::size_t k = 0; k < out.value.size(); ++k) {
    // The number of distinct values below this kind's.
    int below = 0;
    for (std::size_t j = 0; j < out.value.size(); ++j) {
      if (out.value[j] >= out.value[k]) continue;
      bool first = true;  // the first kind to hold this value
      for (std::size_t i = 0; i < j; ++i) first = first && out.value[i] != out.value[j];
      if (first) ++below;
    }
    out.rank[k] = below;
  }
  return out;
}

std::optional<BandLayout> BandLayout::make(int boards, int quiet_levels) noexcept {
  if (boards < 1 || quiet_levels < 1) return std::nullopt;
  const std::int64_t n = boards;
  BandLayout l;
  l.boards = boards;
  l.quiet_levels = quiet_levels;
  l.hint_moves = std::min(boards, kMaxHintMoves);
  std::int64_t c = 0;
  if (!product_within(n, quiet_levels, kExactLimit, c)) return std::nullopt;
  l.capture = c + 1;
  std::int64_t o = 0;
  if (!product_within(n, l.capture + kMaxCaptureKey, kExactLimit, o)) return std::nullopt;
  l.optional = o + 1;
  if (!product_within(n + 1, l.optional, kExactLimit, l.hint)) return std::nullopt;
  std::int64_t most = 0;
  if (!product_within(l.hint_moves + 1, l.hint, kExactLimit, most)) return std::nullopt;
  return l;
}

SumReading BandLayout::read(std::int64_t sum) const noexcept {
  // The proof is in the header comment: R + n x O lies in 0 .. H - 1, P in 0 .. O - 1.
  const std::int64_t n = boards;
  const std::int64_t h = floor_div(sum + n * optional, hint);
  const std::int64_t r = sum - h * hint;
  const std::int64_t k = -floor_div(r, optional);
  const std::int64_t rest = r + k * optional;
  const auto narrow = [](std::int64_t x) {
    return static_cast<int>(std::clamp<std::int64_t>(x, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
  };
  return SumReading{narrow(h), narrow(k), rest >= capture};
}

std::optional<std::int64_t> exact_integer(double x) noexcept {
  // The conversion boundary: the generator's doubles hold sums of integers. This decides
  // only whether `x` is one, exactly, within the range doubles hold every integer of.
  if (!std::isfinite(x)) return std::nullopt;
  constexpr auto kLimit = static_cast<double>(kExactLimit);
  if (x > kLimit || x < -kLimit) return std::nullopt;
  const auto i = static_cast<std::int64_t>(x);
  if (static_cast<double>(i) != x) return std::nullopt;
  return i;
}

// ---- the exchange test (6.2) --------------------------------------------------------------

SquareAt capture_victim(const Move& m) noexcept {
  // En passant takes the pawn beside the square moved to, on the same board (S7).
  return SquareAt{m.to_timeline, m.to_half_turn, m.en_passant() ? m.aux_square : m.to_square};
}

bool DefendedSquares::defended(const SquareAt& at) const noexcept {
  if (all) return true;
  if (!heads.empty()) {
    const std::int64_t i = std::int64_t{at.timeline} - heads.front().timeline;
    if (i < 0 || i >= static_cast<std::int64_t>(heads.size()) || at.square < 0 || at.square >= t5d::kSquareCount) return false;
    const HeadSquares& h = heads[static_cast<std::size_t>(i)];
    return h.half_turn == at.half_turn && ((h.squares >> at.square) & 1) != 0;
  }
  return std::binary_search(squares.begin(), squares.end(), at);
}

DefendedSquares defended_squares(std::span<const RelationFact> facts, t5d::Colour colour, RelationScope scope) {
  DefendedSquares out;
  if (scope == RelationScope::AttacksAlone || scope == RelationScope::None) {
    // No defence was read: every victim is taken as defended.
    out.all = true;
    return out;
  }
  if (scope != RelationScope::AttacksAndDefences) {
    throw std::invalid_argument("defended squares: a relation scope that is none of the three");
  }
  for (const RelationFact& f : facts) {
    // A defence of `colour`'s, onto a piece on a head board (a copy counting as its head):
    // spec 7.3's input defences. One onto a history board protects nothing.
    if (!f.defence() || f.attacker.colour() != colour || !is_input(f)) continue;
    out.squares.push_back(SquareAt{f.victim_timeline, f.victim_half_turn, f.victim_square});
  }
  std::sort(out.squares.begin(), out.squares.end());
  out.squares.erase(std::unique(out.squares.begin(), out.squares.end()), out.squares.end());
  return out;
}

bool capture_qualifies(const Move& m, const OrderingValues& ordering, const DefendedSquares& defended,
                       bool exchange_test) noexcept {
  if (!m.capture() || m.captured.empty()) return false;
  if (!exchange_test) return true;
  // The moving piece as it stood: Move::piece is the pawn of a promoting capture.
  const int victim = ordering.value[static_cast<std::size_t>(t5d::index_of(m.captured.kind()))];
  const int attacker = ordering.value[static_cast<std::size_t>(t5d::index_of(m.piece.kind()))];
  return victim >= attacker || !defended.defended(capture_victim(m));
}

// ---- killers and history (5.3) ---------------------------------------------------------------

std::size_t HistoryTable::index(t5d::Colour mover, const Move& m) noexcept {
  // By the mover's colour, the moving piece's kind as it stood (a promoting move's piece is its
  // pawn), the destination square on its board, and whether the move leaves its board.
  if (m.to_square < 0 || m.to_square >= 64 || m.piece.empty()) return kCells;
  const auto colour = static_cast<std::size_t>(t5d::index_of(mover));
  const auto kind = static_cast<std::size_t>(t5d::index_of(m.piece.kind()));
  const auto square = static_cast<std::size_t>(m.to_square);
  const std::size_t jump = m.jump() ? 1 : 0;
  return ((colour * static_cast<std::size_t>(t5d::kPieceKindCount) + kind) * 64 + square) * 2 + jump;
}

int HistoryTable::updated(int h, int delta, int history_max) noexcept {
  // h + delta - h x |delta| / history_max: the cutting turn's b pulls h toward +history_max, the
  // malus -b toward -history_max, each by the share of the way h has left. int32_t throughout
  // (|h x delta| <= 2^28), and C++'s division truncates toward zero.
  const std::int32_t magnitude = delta < 0 ? -delta : delta;
  const std::int32_t pulled = static_cast<std::int32_t>(h) * magnitude / static_cast<std::int32_t>(history_max);
  return static_cast<int>(static_cast<std::int32_t>(h) + static_cast<std::int32_t>(delta) - pulled);
}

int HistoryTable::value(t5d::Colour mover, const Move& m) const noexcept {
  const std::size_t i = index(mover, m);
  return i < kCells ? cells_[i] : 0;
}

void HistoryTable::update(t5d::Colour mover, const Move& m, int delta, int history_max) noexcept {
  const std::size_t i = index(mover, m);
  if (i >= kCells) return;
  cells_[i] = static_cast<std::int16_t>(updated(cells_[i], delta, history_max));
}

bool KillerSlots::Killer::holds(const Move& m) const noexcept {
  for (int i = 0; i < held; ++i) {
    if (moves[static_cast<std::size_t>(i)] == m) return true;
  }
  return false;
}

bool operator==(const KillerSlots::Killer& a, const KillerSlots::Killer& b) noexcept {
  if (a.held != b.held) return false;
  for (int i = 0; i < a.held; ++i) {
    if (!(a.moves[static_cast<std::size_t>(i)] == b.moves[static_cast<std::size_t>(i)])) return false;
  }
  return true;
}

void KillerSlots::record(std::span<const Move> turn, int keep) noexcept {
  // The turn's first `keep` sub-moves, in its order; the same as the first killer: nothing changes.
  Killer k;
  const std::size_t most = std::min<std::size_t>(turn.size(), static_cast<std::size_t>(std::clamp(keep, 1, kMaxKillerMoves)));
  for (std::size_t i = 0; i < most; ++i) k.moves[i] = turn[i];
  k.held = static_cast<int>(most);
  if (k.held == 0 || k == first) return;
  second = first;
  first = k;
}

int KillerSlots::rank_of(const Move& m) const noexcept {
  if (first.holds(m)) return 2;
  if (second.holds(m)) return 1;
  return 0;
}

// ---- the scorers ----------------------------------------------------------------------------

namespace {

// A move with its J6 branching flag cleared: the jump a branching twin was made from.
Move without_branching(Move m) noexcept {
  m.flags = static_cast<std::uint8_t>(m.flags & ~static_cast<unsigned>(Move::kBranching));
  return m;
}

// Two promoting moves are promotions of one move when they differ in the promotion kind alone.
bool same_but_promotion(Move a, Move b) noexcept {
  a.promotion = t5d::PieceKind::Queen;
  b.promotion = t5d::PieceKind::Queen;
  return a == b;
}

// The key board-rank pruning's record of each move's own score is sorted by (OptionScorer::rank): every member that
// Move's defaulted == compares, in the order Move declares them, each as an integer it determines and that determines it
// (a Piece by its code, a PieceKind by its index). Two moves have equal keys exactly when they are equal moves, so the
// first record of a key is the first record of that move.
using MoveKey = std::tuple<std::int32_t, std::int32_t, std::int32_t, std::int32_t, std::int8_t, std::int8_t, std::int8_t, int, int, int, std::uint8_t>;

MoveKey move_key(const Move& m) noexcept {
  return MoveKey(m.from_timeline, m.from_half_turn, m.to_timeline, m.to_half_turn, m.from_square, m.to_square, m.aux_square, m.piece.code(),
                 m.captured.code(), t5d::index_of(m.promotion), m.flags);
}

bool key_before(const std::pair<Move, std::int64_t>& a, const std::pair<Move, std::int64_t>& b) noexcept { return move_key(a.first) < move_key(b.first); }

}  // namespace

OptionScorer::OptionScorer(const GameState& turn_start, const OrderingValues& ordering, ScoreRole role,
                           std::span<const PackedMove> hint, std::optional<QuietOrder> order)
    : state_(turn_start), ordering_(ordering), role_(role), hint_(hint.begin(), hint.end()), order_(order) {
  if (role_ == ScoreRole::Quiescence) {
    throw std::invalid_argument("option scorer: the quiescence scorer is made from the node's moves");
  }
  if (hint_.size() > static_cast<std::size_t>(kMaxHintMoves)) {
    throw std::invalid_argument("option scorer: a hint holds at most " + std::to_string(kMaxHintMoves) + " moves");
  }
  // An order's levels are 1 or 2 x history_max + 3, and 2 x history_max + 3 whenever it reads history or
  // killers: a rank past L - 1 would leave its band, and a sum would no longer read back.
  if (order_ && order_->levels != kQuietLevels && (order_->history_max < 1 || order_->levels != quiet_levels(true, order_->history_max))) {
    throw std::invalid_argument("option scorer: the quiet levels are neither 1 nor 2 x history_max + 3");
  }
  if (order_ && (order_->history != nullptr || order_->killers != nullptr) && order_->levels == kQuietLevels) {
    throw std::invalid_argument("option scorer: history or killers ranked within one quiet level");
  }
  layout_ = BandLayout::make(static_cast<int>(turn_start.playable_timelines().size()), order_ ? order_->levels : kQuietLevels);
}

OptionScorer::OptionScorer(const GameState& turn_start, const OrderingValues& ordering, std::span<const Move> moves,
                           DefendedSquares defended, bool exchange_test)
    : state_(turn_start),
      ordering_(ordering),
      role_(ScoreRole::Quiescence),
      defended_(std::move(defended)),
      exchange_test_(exchange_test) {
  layout_ = BandLayout::make(static_cast<int>(turn_start.playable_timelines().size()), kQuietLevels);
  for (const Move& m : moves) {
    if (m.promotes()) {
      // The best kind of each promoting move: the highest ordering value, the first in the
      // engine's order among equals (a later kind replaces it only when strictly higher).
      const Move plain = without_branching(m);
      const int value = ordering_.value[static_cast<std::size_t>(t5d::index_of(m.promotion))];
      auto it = std::find_if(best_promotions_.begin(), best_promotions_.end(),
                             [&](const Move& b) { return same_but_promotion(b, plain); });
      if (it == best_promotions_.end()) {
        best_promotions_.push_back(plain);
      } else if (value > ordering_.value[static_cast<std::size_t>(t5d::index_of(it->promotion))]) {
        *it = plain;
      }
      continue;
    }
    if (m.capture() || optional_board(m.from_timeline)) continue;
    // The designated quiet move of a mandatory board: its first quiet move, from the position
    // alone (never from a quiet rank).
    const bool held = std::any_of(designated_.begin(), designated_.end(),
                                  [&](const std::pair<int, Move>& d) { return d.first == m.from_timeline; });
    if (!held) designated_.emplace_back(m.from_timeline, m);
  }
  std::sort(designated_.begin(), designated_.end(),
            [](const std::pair<int, Move>& a, const std::pair<int, Move>& b) { return a.first < b.first; });
}

std::optional<Move> OptionScorer::designated(int timeline) const {
  for (const auto& [t, m] : designated_) {
    if (t == timeline) return m;
  }
  return std::nullopt;
}

bool OptionScorer::best_promotion(const Move& m) const noexcept {
  if (role_ != ScoreRole::Quiescence || !m.promotes()) return false;
  const Move plain = without_branching(m);
  return std::find(best_promotions_.begin(), best_promotions_.end(), plain) != best_promotions_.end();
}

bool OptionScorer::qualifies(const Move& m) const noexcept {
  return role_ == ScoreRole::Quiescence && capture_qualifies(m, ordering_, defended_, exchange_test_);
}

const BandLayout& OptionScorer::layout() const {
  if (!layout_) throw std::logic_error("option scorer: the position's sums do not fit (no layout)");
  return *layout_;
}

bool OptionScorer::optional_board(int timeline) const noexcept {
  // Asked once a move, and the moves come board by board: the last answer serves until another board is asked about.
  if (timeline != optional_asked_) {
    optional_answer_ = state_.playable_by_mover(timeline) && !state_.mandatory(timeline);
    optional_asked_ = timeline;
  }
  return optional_answer_;
}

int OptionScorer::capture_key(const Move& m) const noexcept {
  const int victim = (m.capture() && !m.captured.empty())
                         ? 1 + ordering_.rank[static_cast<std::size_t>(t5d::index_of(m.captured.kind()))]
                         : 0;
  const int attacker = 11 - ordering_.rank[static_cast<std::size_t>(t5d::index_of(m.piece.kind()))];
  return victim * 12 + attacker;
}

int OptionScorer::quiet_rank(const Move& m) const noexcept { return quiet_rank_counted(m, true); }

int OptionScorer::quiet_rank_counted(const Move& m, bool count) const noexcept {
  // The quiescence scorer never ranks a quiet move (header comment, "Killers and history"): Q
  // depends on no history.
  if (role_ == ScoreRole::Quiescence || !order_ || order_->levels == kQuietLevels) return 0;
  const int most = order_->history_max;
  if (order_->killers != nullptr) {
    const int k = order_->killers->rank_of(m);
    if (k > 0) {
      if (count && order_->killer_hits != nullptr) ++*order_->killer_hits;
      return 2 * most + k;  // the first killer 2 x history_max + 2, the second + 1
    }
  }
  const int h = order_->history != nullptr ? order_->history->value(state_.to_move(), m) : 0;
  return most + h;
}

bool OptionScorer::hinted(const Move& m) const noexcept {
  if (hint_.empty()) return false;
  const std::optional<PackedMove> p = pack(m);
  return p.has_value() && std::find(hint_.begin(), hint_.end(), *p) != hint_.end();
}

std::int64_t OptionScorer::leave_score(int timeline) const {
  const BandLayout& l = layout();
  // Leaving a mandatory board is in quiescence's optional band; leaving any other board, and
  // any board in the main search, scores 0.
  if (role_ == ScoreRole::Quiescence && !optional_board(timeline)) return -l.optional;
  return 0;
}

std::int64_t OptionScorer::quiescence_move_score(const Move& m, int timeline) const {
  const BandLayout& l = layout();
  // The arrival half of a jump: scored on the board it leaves.
  if (timeline != m.from_timeline) return 0;
  const std::int64_t optional_band = -l.optional + quiet_rank(m);
  if (m.promotes()) return best_promotion(m) ? l.capture + capture_key(m) : optional_band;
  if (m.capture()) return qualifies(m) ? l.capture + capture_key(m) : optional_band;
  if (optional_board(timeline)) return optional_band;
  // A quiet move on a mandatory board: 0 for its designated move, compared whole (a J6 twin,
  // which differs by its branching flag, is not designated).
  const std::optional<Move> d = designated(timeline);
  return (d && *d == m) ? 0 : optional_band;
}

std::int64_t OptionScorer::move_score(const Move& m, int timeline) const { return move_score_counted(m, timeline, true); }

std::int64_t OptionScorer::move_score_counted(const Move& m, int timeline, bool count) const {
  if (role_ == ScoreRole::Quiescence) return quiescence_move_score(m, timeline);
  const BandLayout& l = layout();
  // The arrival half of a jump onto another playable board: scored on the board it leaves.
  if (timeline != m.from_timeline) return 0;
  std::int64_t score = 0;
  if (m.capture() || m.promotes()) {
    score = l.capture + capture_key(m);
  } else if (optional_board(timeline)) {
    score = -l.optional + quiet_rank_counted(m, count);
  } else {
    score = 1 + quiet_rank_counted(m, count);
  }
  if (hinted(m)) score += l.hint;
  return score;
}

double OptionScorer::leave(int timeline) const {
  const std::int64_t s = leave_score(timeline);
  if (record_) record(timeline, s);
  return static_cast<double>(s);
}

double OptionScorer::move(const Move& m, int timeline) const {
  const std::int64_t s = move_score(m, timeline);
  if (record_) record(timeline, s);
  if (record_ && timeline == m.from_timeline) move_scores_.emplace_back(m, s);
  return static_cast<double>(s);
}

void OptionScorer::record(int timeline, std::int64_t score) const {
  sorted_ = false;
  for (auto& [t, v] : scores_) {
    if (t == timeline) {
      v.push_back(score);
      return;
    }
  }
  scores_.push_back({timeline, std::vector<std::int64_t>{score}});
}

int OptionScorer::rank(const Move& m) const {
  if (!sorted_) {
    for (auto& entry : scores_) std::sort(entry.second.begin(), entry.second.end());
    // Each move's own score by the move's key; a stable sort keeps a move recorded twice in the order of its records,
    // so the first of its key is its first record.
    std::stable_sort(move_scores_.begin(), move_scores_.end(), key_before);
    sorted_ = true;
  }
  // The sub-move's own score as it was recorded (a live score may have moved with history since the generator was
  // built), found by one binary search; one the record does not hold is scored now.
  const std::pair<Move, std::int64_t> probe{m, 0};
  const auto own = std::lower_bound(move_scores_.begin(), move_scores_.end(), probe, key_before);
  const std::int64_t s = (own != move_scores_.end() && own->first == m) ? own->second : move_score_counted(m, m.from_timeline, false);
  for (const auto& [t, v] : scores_) {
    if (t != m.from_timeline) continue;
    // The options that scored strictly higher: those after the last one at most s.
    return static_cast<int>(v.end() - std::upper_bound(v.begin(), v.end(), s));
  }
  return 0;
}

// ==== D. The search ==================================================================

namespace {

// Whether a sub-move of the turn start `s` is a quiet move on one of its optional boards: the
// candidate set's test (5.5), read from the moves.
bool optional_quiet(const GameState& s, const Move& m) noexcept {
  return !(m.capture() || m.promotes()) && s.playable_by_mover(m.from_timeline) && !s.mandatory(m.from_timeline);
}

bool candidate_turn(const GameState& s, const std::vector<Move>& moves) noexcept {
  return std::none_of(moves.begin(), moves.end(), [&](const Move& m) { return optional_quiet(s, m); });
}

// A QUIET turn (header comment, "Killers and history"): none of its sub-moves captures or promotes,
// read from its moves (en passant is a capture; castling and a jump are quiet unless they capture).
bool quiet_turn(const std::vector<Move>& moves) noexcept {
  return std::none_of(moves.begin(), moves.end(), [](const Move& m) { return m.capture() || m.promotes(); });
}

// Whether two successors of one state are the same: what the generator's unit counts once (t5d::TurnUnit::Successors).
bool same_successor(const GameState& a, const GameState& b) noexcept {
  return a.zobrist() == b.zobrist() && t5d::same_position(a, b);
}

// A window's edge, clamped to the open line.
Value window_edge(std::int64_t v) noexcept {
  return static_cast<Value>(std::clamp<std::int64_t>(v, -kInfinity, kInfinity));
}

// The first kTableMoves sub-moves of `moves` that pack.
std::vector<PackedMove> packed_band(const std::vector<Move>& moves) {
  std::vector<PackedMove> out;
  for (const Move& m : moves) {
    if (out.size() == static_cast<std::size_t>(kTableMoves)) break;
    if (const std::optional<PackedMove> p = pack(m)) out.push_back(*p);
  }
  return out;
}

}  // namespace

Search::Search(const Net& net, SearchOptions options, SearchSeams seams)
    : net_(net), options_(std::move(options)), seams_(std::move(seams)), ordering_(ordering_values(net)) {
  check_options();
  evaluator_ = std::make_unique<Evaluator>(net_, options_.eval_cache, options_.evaluator);
  if (options_.table_entries > 0) table_ = std::make_shared<TranspositionTable>(options_.table_entries);
}

Search::Search(const Net& net, SearchOptions options, SearchSeams seams, std::shared_ptr<TranspositionTable> table)
    : net_(net), options_(std::move(options)), seams_(std::move(seams)), ordering_(ordering_values(net)) {
  check_options();
  if (!table) throw std::invalid_argument("search: a shared table must be given");
  evaluator_ = std::make_unique<Evaluator>(net_, options_.eval_cache, options_.evaluator);
  net_identity_ = net_identity(net_);
  shared_ = true;
  table->bind(tag());
  table_ = std::move(table);
}

Search::~Search() = default;

void Search::check_options() const {
  if (seams_.in_check == nullptr || seams_.detect_mate == nullptr) {
    throw std::invalid_argument("search: the in_check and detect_mate seams must be set");
  }
  // 5.4: a generator's budget is always larger than the position's move count.
  if (options_.generator_nodes == 0) throw std::invalid_argument("search: generator_nodes must be at least 1");
  if (options_.aspiration_delta < 0 || options_.aspiration_delta > kInfinity) {
    throw std::invalid_argument("search: aspiration_delta must be 0 to " + std::to_string(kInfinity));
  }
  if (options_.aspiration_depth < 1) throw std::invalid_argument("search: aspiration_depth must be at least 1");
  if (options_.aspiration_widenings < 0) throw std::invalid_argument("search: aspiration_widenings must not be negative");
  if (options_.root_detector_retries < 0 || options_.root_detector_retries > kMaxRootDetectorRetries) {
    throw std::invalid_argument("search: root_detector_retries must be 0 to " + std::to_string(kMaxRootDetectorRetries));
  }
  if (options_.quiescence_turns < 0 || options_.quiescence_turns > kMaxQuiescence) {
    throw std::invalid_argument("search: quiescence_turns must be 0 to " + std::to_string(kMaxQuiescence));
  }
  if (options_.quiescence_captures < 0) throw std::invalid_argument("search: quiescence_captures must not be negative");
  if (options_.quiescence_evasions < 0) throw std::invalid_argument("search: quiescence_evasions must not be negative");
  // The heuristics' numbers, each to its row of kHeuristicRanges (switches on or off).
  const auto range = [](const char* name, int v) {
    for (const HeuristicRange& r : kHeuristicRanges) {
      if (std::string_view(r.name) != name) continue;
      if (v < r.least || v > r.most) {
        throw std::invalid_argument(std::string("search: ") + name + " must be " + std::to_string(r.least) + " to " + std::to_string(r.most));
      }
      return;
    }
    throw std::logic_error(std::string("search: no range for ") + name);
  };
  const SearchOptions& o = options_;
  range("history_max", o.history_max);
  range("killer_moves", o.killer_moves);
  range("rfp_depth", o.rfp_depth);
  range("rfp_margin", o.rfp_margin);
  range("null_min_depth", o.null_min_depth);
  range("null_base", o.null_base);
  range("null_divisor", o.null_divisor);
  range("null_min_pieces", o.null_min_pieces);
  range("iir_min_depth", o.iir_min_depth);
  for (const int cap : o.late_move_cap) range("late_move_cap", cap);
  range("late_move_cap_pv_factor", o.late_move_cap_pv_factor);
  range("rank_after", o.rank_after);
  range("rank_base", o.rank_base);
  range("rank_min_moves", o.rank_min_moves);
  range("lmr_min_depth", o.lmr_min_depth);
  range("lmr_after", o.lmr_after);
  range("lmr_deep_depth", o.lmr_deep_depth);
  range("lmr_deep_after", o.lmr_deep_after);
  range("lmr_r", o.lmr_r);
  range("lmr_deep_r", o.lmr_deep_r);
  range("lmr_pv_less", o.lmr_pv_less);
}

TableTag Search::tag() const {
  TableTag t;
  t.net = shared_ ? net_identity_ : net_identity(net_);
  t.candidate_limit = options_.candidate_limit;
  t.generator_nodes = options_.generator_nodes;
  t.generator_stored = options_.generator_stored;
  t.detector_nodes = options_.detector_nodes;
  t.detector_stored = options_.detector_stored;
  t.root_detector_retries = static_cast<std::uint8_t>(options_.root_detector_retries);
  t.relation_scope = static_cast<std::uint8_t>(options_.evaluator.scope);
  t.quiescence_turns = options_.quiescence_turns;
  t.quiescence_captures = options_.quiescence_captures;
  t.quiescence_evasions = options_.quiescence_evasions;
  t.exchange_test = options_.exchange_test;
  // The heuristics: every switch and every number, by name.
  const SearchOptions& o = options_;
  TableTag::HeuristicsTag& h = t.heuristics;
  h.history = o.history;
  h.killers = o.killers;
  h.reverse_futility = o.reverse_futility;
  h.null_move = o.null_move;
  h.iir = o.iir;
  h.late_move_caps = o.late_move_caps;
  h.lmr = o.lmr;
  h.rank_pruning = o.rank_pruning;
  h.history_max = o.history_max;
  h.killer_moves = o.killer_moves;
  h.rfp_depth = o.rfp_depth;
  h.rfp_margin = o.rfp_margin;
  h.null_min_depth = o.null_min_depth;
  h.null_base = o.null_base;
  h.null_divisor = o.null_divisor;
  h.null_min_pieces = o.null_min_pieces;
  h.iir_min_depth = o.iir_min_depth;
  for (std::size_t i = 0; i < h.late_move_cap.size(); ++i) h.late_move_cap[i] = o.late_move_cap[i];
  h.late_move_cap_pv_factor = o.late_move_cap_pv_factor;
  h.rank_after = o.rank_after;
  h.rank_base = o.rank_base;
  h.rank_min_moves = o.rank_min_moves;
  h.lmr_min_depth = o.lmr_min_depth;
  h.lmr_after = o.lmr_after;
  h.lmr_deep_depth = o.lmr_deep_depth;
  h.lmr_deep_after = o.lmr_deep_after;
  h.lmr_r = o.lmr_r;
  h.lmr_deep_r = o.lmr_deep_r;
  h.lmr_pv_less = o.lmr_pv_less;
  return t;
}

bool Search::must_stop() const {
  if (options_.node_limit && counters_.nodes >= *options_.node_limit) return true;
  return seams_.should_stop && seams_.should_stop();
}

void Search::clear() {
  // History and the killers first, so that a search with no table is cleared too.
  clear_heuristics();
  if (!table_) return;
  table_->clear();
  if (shared_) table_->bind(tag());
}

void Search::clear_heuristics() noexcept {
  history_.clear();
  for (KillerSlots& k : killers_) k.clear();
  for (t5d::detail::FailureStore& f : failures_) f.clear();
}

int Search::carried_boards() noexcept {
  const t5d::reuse::Switches& on = t5d::reuse::on;
  return on.carry ? t5d::detail::FailureStore::kAnyBoards : on.carry3 ? 3 : on.carry2 ? 2 : on.carry1 ? 1 : 0;
}

const KillerSlots& Search::killers(int ply) const {
  if (ply < 0 || ply > kMaxPly) throw std::out_of_range("search: no killers of ply " + std::to_string(ply));
  return killers_[static_cast<std::size_t>(ply)];
}

std::optional<QuietOrder> Search::quiet_order(int ply, std::uint64_t* hits) const noexcept {
  if (!options_.history && !options_.killers) return std::nullopt;
  QuietOrder q;
  q.levels = quiet_levels(true, options_.history_max);
  q.history_max = options_.history_max;
  if (options_.history) q.history = &history_;
  if (options_.killers && ply >= 0 && ply <= kMaxPly) q.killers = &killers_[static_cast<std::size_t>(ply)];
  q.killer_hits = hits;
  return q;
}

void Search::quiet_cutoff(int ply, int depth, const Turn& cut, const std::vector<Turn>& before, const GameState& s, NodeReport& rep) {
  if (!options_.history && !options_.killers) return;
  ++counters_.quiet_cutoffs;
  if (cut.size() > static_cast<std::size_t>(options_.killer_moves)) ++counters_.quiet_cutoffs_over_killer_size;
  // The report's copies of the turns are made only for a hook that reads them (the review of commits 2 and 3, H3).
  const bool reported = static_cast<bool>(seams_.on_node);
  if (reported) rep.quiet_cut = cut;
  if (options_.history) {
    // b = min(d x d, history_max): the cutting turn's sub-moves up, then every quiet turn's before it down.
    const int most = options_.history_max;
    const int b = static_cast<int>(std::min<std::int64_t>(std::int64_t{depth} * depth, most));
    const t5d::Colour mover = s.to_move();
    for (const Move& m : cut) history_.update(mover, m, b, most);
    for (const Turn& t : before) {
      for (const Move& m : t) history_.update(mover, m, -b, most);
    }
    if (reported) rep.quiet_before = before;
  }
  // The killers of the node's ply (the same cut-offs as history's, and only those).
  if (options_.killers && ply >= 0 && ply <= kMaxPly) killers_[static_cast<std::size_t>(ply)].record(cut, options_.killer_moves);
}

bool flag_covers_check(const GameState& s, RelationScope scope) noexcept {
  // Spec 7.3: under the default rules the relation scan covers every R1 check; with no
  // relations read (scope NONE) the flags are false and say nothing.
  return scope != RelationScope::None && s.rules() == t5d::RuleOptions{};
}

StaticEvaluation Search::evaluate(const GameState& s) {
  ++counters_.evaluations;
  // Under the switch `evals` the evaluator keeps what is read here, by position; facts are then asked for apart, as under `ask`.
  if (t5d::reuse::on.evals && t5d::reuse::on.ask) {
    const EvaluationReading r = evaluator_->read(s);
    return StaticEvaluation{r.score, r.royal_attacked, {}};
  }
  // Under the switch `ask` (t5d/reuse.hpp) no facts are listed here: the one node that reads them asks for them.
  const Evaluation e = evaluator_->evaluate(s, t5d::reuse::on.ask ? FactList::Later : FactList::Now);
  return StaticEvaluation{e.score, e.royal_attacked, evaluator_->last_facts()};
}

bool Search::inner_evaluation_wanted(int depth, Value alpha, Value beta, int ply, bool pv, const NodeAsk& ask) const noexcept {
  // Asked to restore its depth if in check: the check status is read (6.1 step 8).
  if (ask.restore_depth > depth) return true;
  // Reverse futility or the null move could apply (6.1 step 4): not the root, not a PV node, a
  // window with no mate score (the mate guard), and the depth within the device's.
  if (ply == 0 || pv || is_mate_score(alpha) || is_mate_score(beta)) return false;
  if (options_.reverse_futility && depth <= options_.rfp_depth) return true;
  if (options_.null_move && depth >= options_.null_min_depth && !ask.null_child) return true;
  return false;
}

bool reverse_futility_applies(const SearchOptions& o, int ply, bool pv, int depth, Value alpha, Value beta) noexcept {
  // 6.1 step 4, and the mate guard's extension to the cuts (header comment, "Reverse futility").
  if (!o.reverse_futility || ply == 0 || pv) return false;
  if (depth < 1 || depth > o.rfp_depth) return false;
  return !is_mate_score(alpha) && !is_mate_score(beta);
}

bool internal_iterative_reduction_applies(const SearchOptions& o, int ply, int depth, bool hint) noexcept {
  // 6.1 step 6: not the root (moot while deepening gives the root a record), and no hint of any kind.
  return o.iir && ply > 0 && !hint && depth >= o.iir_min_depth;
}

std::uint64_t late_move_cap_of(const SearchOptions& o, int ply, bool pv, int depth) noexcept {
  // 6.1 step 8: d = 1 .. 4, not the root (5.5), times the PV factor at a PV node.
  if (!o.late_move_caps || ply == 0 || depth < 1 || depth > 4) return 0;
  const auto cap = static_cast<std::uint64_t>(o.late_move_cap[static_cast<std::size_t>(depth - 1)]);
  return pv ? cap * static_cast<std::uint64_t>(o.late_move_cap_pv_factor) : cap;
}

LateMoveReduction late_move_reduction(const SearchOptions& o, bool pv, int depth, std::uint64_t searched, bool quiet, bool guard,
                                      bool threat) noexcept {
  // 6.1 step 8: a quiet turn, not the first, after lmr_after turns, at a depth from lmr_min_depth, PVS on, not
  // under the mate guard or the mate threat.
  if (!o.lmr || !o.pvs || !quiet || searched == 0 || guard || threat || depth < o.lmr_min_depth) return {};
  if (searched < static_cast<std::uint64_t>(o.lmr_after)) return {};
  const bool deep = depth >= o.lmr_deep_depth && searched >= static_cast<std::uint64_t>(o.lmr_deep_after);
  int r = deep ? o.lmr_deep_r : o.lmr_r;
  if (pv) r = std::max(r - o.lmr_pv_less, 0);
  const int reduced = std::max(depth - 1 - r, 1);
  if (r == 0 || reduced >= depth - 1) return {};
  return LateMoveReduction{reduced, deep};
}

bool null_move_applies(const SearchOptions& o, int ply, bool pv, int depth, Value alpha, Value beta, bool null_child) noexcept {
  // 6.1 step 4: never twice in a row, from null_min_depth, and the mate guard's extension to the cuts.
  if (!o.null_move || ply == 0 || pv || null_child) return false;
  if (depth < o.null_min_depth) return false;
  return !is_mate_score(alpha) && !is_mate_score(beta);
}

int null_move_depth(const SearchOptions& o, int depth) noexcept {
  const int reduction = o.null_base + depth / o.null_divisor;
  return std::max(depth - 1 - reduction, 0);
}

bool null_move_pieces(const GameState& s, int least) noexcept {
  if (least <= 0) return true;
  const t5d::Colour mover = s.to_move();
  for (const t5d::TimelineRef& t : s.multiverse().timelines()) {
    // An active board: the playable board (the latest) of an active timeline, in the present or not (R2).
    if (!s.active(t->position())) continue;
    const t5d::Board& board = *t->head();
    const std::uint64_t pawns = board.pieces(t5d::PieceKind::Pawn) | board.pieces(t5d::PieceKind::Brawn);
    if (std::popcount(board.pieces(mover) & ~pawns) >= least) return true;
  }
  return false;
}

bool null_move_position_allowed(const SearchOptions& o, const GameState& s) noexcept {
  // Only under the default rules is the passed position's state exact (header comment, "The null move").
  return s.rules() == t5d::RuleOptions{} && null_move_pieces(s, o.null_min_pieces);
}

std::optional<GameState> null_move_position(const GameState& s) {
  try {
    t5d::Multiverse passed = t5d::passed_multiverse(s);
    passed.set_to_move(t5d::opposite(s.to_move()));
    return GameState(std::move(passed), s.rules());
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

bool Search::inner_check_status(const GameState& s, const StaticEvaluation& ev, NodeReport& rep) {
  const t5d::Colour mover = s.to_move();
  bool checked = false;
  if (flag_covers_check(s, evaluator_->scope()) && !ev.royal_attacked[mover == t5d::Colour::White ? 0 : 1]) {
    ++counters_.inner_checks_spared;
    rep.check_spared = true;
  } else {
    ++counters_.checks_asked;
    ++counters_.inner_checks_asked;
    checked = seams_.in_check(s);
  }
  rep.in_check = checked ? 1 : 0;
  return checked;
}

t5d::SearchBudget Search::budget(std::uint64_t nodes, std::size_t stored) const noexcept {
  t5d::SearchBudget b = t5d::SearchBudget::nodes(nodes);
  b.max_stored = stored;
  if (seams_.memory_ceiling != 0) b.max_bytes = seams_.memory_ceiling;
  return b;
}

t5d::MateResult Search::ask_detector(const GameState& s, const t5d::SearchBudget& b, NodeReport& rep) {
  ++counters_.detector_calls;
  t5d::MateResult mr = seams_.detect_mate(s, t5d::Detector::Hypercuboid, b);
  rep.detector_stop = budget_stop(mr.stats, b);
  rep.detector_nodes = mr.stats.nodes;
  rep.detector_stored = mr.stats.stored;
  counters_.detector_nodes_spent += mr.stats.nodes;
  counters_.detector_stored_most = std::max<std::uint64_t>(counters_.detector_stored_most, mr.stats.stored);
  switch (rep.detector_stop) {
    case BudgetStop::Nodes: ++counters_.detector_stopped_by_nodes; break;
    case BudgetStop::Positions: ++counters_.detector_stopped_by_positions; break;
    case BudgetStop::Memory: ++counters_.detector_stopped_by_memory; break;
    case BudgetStop::None: break;
  }
  return mr;
}

bool Search::replay(const GameState& s, const std::vector<Move>& moves, GameState& out) {
  if (moves.empty()) return false;
  GameState g = s;
  try {
    for (const Move& m : moves) {
      if (!t5d::is_pseudo_legal(g, m, scratch_)) return false;
      g.apply(m);
    }
    // The submission test (T5, C4): the engine's check ruling, by default.
    g.submit();
  } catch (const std::exception&) {
    return false;
  }
  out = std::move(g);
  return true;
}

bool Search::replay_packed(const GameState& s, std::span<const PackedMove> moves, Turn& turn, GameState& out) {
  turn.clear();
  if (moves.empty()) return false;
  GameState g = s;
  try {
    for (const PackedMove p : moves) {
      // Unpacked against the state as it stands after the sub-moves before it: one of the
      // generator's own moves of that state, so pseudo-legal.
      const std::optional<Move> m = unpack(p, g, scratch_);
      if (!m) return false;
      g.apply(*m);
      turn.push_back(*m);
    }
    // The submission test (T5, C4).
    g.submit();
  } catch (const std::exception&) {
    return false;
  }
  out = std::move(g);
  return true;
}

// ---- kept replies (search.hpp, Search::Replies; reuse switches `mainrep` and `checkrep`) ---------

void Search::keep_reply(int ply, const Turn& moves, NodeReport& rep) {
  if (seams_.on_node) rep.reply_kept = moves;
  Replies& kept = replies_[static_cast<std::size_t>(ply)];
  std::size_t at = 0;
  while (at < kept.held && kept.turns[at] != moves) ++at;
  if (at == kept.held) {
    // A new one: in a place not in use, or the oldest's.
    if (kept.held < kReplies) {
      ++kept.held;
    } else {
      --at;
    }
    kept.turns[at] = moves;
  }
  // To the front; the turns only change places, so `moves` may be one of them.
  std::rotate(kept.turns.begin(), kept.turns.begin() + static_cast<std::ptrdiff_t>(at), kept.turns.begin() + static_cast<std::ptrdiff_t>(at) + 1);
}

bool Search::fit_reply(const GameState& s, const Turn& reply, Turn& turn, std::optional<GameState>& out) {
  // Its sub-moves in order, those left out that are no moves of this position. Fewer than half left: another turn.
  turn.clear();
  GameState g = s;
  try {
    for (const Move& m : reply) {
      if (!t5d::is_pseudo_legal(g, m, scratch_)) continue;
      g.apply(m);
      turn.push_back(m);
    }
    if (turn.empty() || 2 * turn.size() < reply.size()) return false;
    int submissions = kRepairSubmissions;
    return finish_turn(g, kRepairBoards, submissions, turn, out);
  } catch (const std::exception&) {
    return false;
  }
}

bool Search::finish_turn(const GameState& g, std::size_t boards, int& submissions, Turn& turn, std::optional<GameState>& out) {
  if (g.obligations_met()) {
    // The submission test (T5, C4) decides, as for every turn.
    if (submissions == 0) return false;
    --submissions;
    if (g.submission_status() != t5d::SubmitStatus::Safe) return false;
    out.emplace(g).submit();
    return true;
  }
  // The first mandatory board left is given one of its first moves: those that stay on it and take nothing before the rest.
  const std::vector<int> open = g.mandatory_timelines();
  if (open.size() > boards) return false;
  t5d::MoveList moves;
  t5d::append_board_moves(g, open.front(), moves);
  std::stable_partition(moves.begin(), moves.end(), [](const Move& m) { return !m.capture() && !m.promotes() && !m.jump(); });
  if (moves.size() > kRepairMoves) moves.resize(kRepairMoves);
  for (const Move& m : moves) {
    GameState next = g;
    next.apply(m);
    turn.push_back(m);
    if (finish_turn(next, boards - 1, submissions, turn, out)) return true;
    turn.pop_back();
    if (submissions == 0) return false;
  }
  return false;
}

void Search::store(const GameState& s, int ply, int depth, const SearchResult& r, const Turn* best, NodeReport& rep,
                   std::optional<Value> static_eval) {
  if (!table_) return;
  TableEntry e;
  e.value = value_to_table(r.value, ply);
  e.bound = r.bound;
  e.proven = r.proven;
  e.depth = depth;
  e.static_eval = static_eval;
  if (best != nullptr) {
    bool all = best->size() <= static_cast<std::size_t>(kTableMoves);
    for (const Move& m : *best) {
      const std::optional<PackedMove> p = pack(m);
      if (!p) {
        all = false;
        continue;
      }
      if (e.moves_held < kTableMoves) e.moves[static_cast<std::size_t>(e.moves_held++)] = *p;
    }
    e.whole = all && e.moves_held > 0;
  }
  ++counters_.table_stores;
  rep.store_result = table_->store(s.zobrist(), e);
  rep.stored = e;
}

SearchOutcome Search::run(const GameState& root, int depth) {
  // The depth bound (header comment, "The horizon"): no q-node lies past kMaxPly.
  const int deepest = max_depth();
  if (depth < 1 || depth > deepest) {
    throw std::invalid_argument("search: the depth must be 1 to " + std::to_string(deepest) + " turns");
  }
  if (root.obligations_met()) throw std::invalid_argument("search: the root is not a turn start");
  // What the evaluator keeps from one evaluation to the next (evaluator.hpp) lasts as long as the run, however that ends.
  struct Release {
    Evaluator& evaluator;
    ~Release() { evaluator.release(); }
  } release{*evaluator_};
  counters_ = SearchCounters{};
  estimates_ = SearchEstimates{};
  generators_ = 0;
  barren_ = {};
  if (t5d::reuse::on.carries()) {
    for (t5d::detail::FailureStore& f : failures_) {
      f.clear();
      f.set_most_boards(carried_boards());
    }
  }
  for (Replies& r : replies_) r.held = 0;
  aborted_ = false;
  root_first_.reset();
  root_witness_.reset();
  root_hint_.reset();
  root_record_.reset();
  // The killers are of one search's tree (header comment, "Killers and history"); history is kept.
  for (KillerSlots& k : killers_) k.clear();
  // A new generation of the table, unless the search was told that its table's owner starts
  // it (SearchOptions::new_generation): the generation is one plain byte, and no thread may
  // write it while another uses the table (tt.hpp).
  if (table_ && options_.new_generation) table_->new_search();

  // The last complete iteration.
  struct Complete {
    SearchResult result;
    Line line;
    int depth = 0;
    RootTurn from = RootTurn::None;
  };
  std::optional<Complete> last;
  SearchOutcome out;
  SearchResult r;
  Line line;
  Value lo = -kInfinity;
  // The node limit reached, or the stop predicate true, before a later root search (an
  // iteration or an aspiration re-search) refuses that root, as it refuses any node below it:
  // the first root is always entered, and the search then ends with what it has.
  const auto root_refused = [&]() {
    if (counters_.nodes == 0 || !must_stop()) return false;
    aborted_ = true;
    ++counters_.nodes_refused;
    line.clear();
    r = SearchResult{};
    return true;
  };
  int d = options_.deepen ? 1 : depth;
  for (; d <= depth; ++d) {
    if (root_refused()) break;
    if (options_.deepen) ++counters_.iterations;
    // The window (NA1): the whole line, or aspiration around the last complete value.
    const bool aspire = options_.deepen && options_.aspiration_delta > 0 && d >= options_.aspiration_depth && last.has_value() &&
                        !is_mate_score(last->result.value) && last->result.bound == Bound::Exact;
    const std::int64_t centre = aspire ? last->result.value : 0;
    std::int64_t below = options_.aspiration_delta;
    std::int64_t above = options_.aspiration_delta;
    int fails_low = 0;
    int fails_high = 0;
    lo = aspire ? window_edge(centre - below) : -kInfinity;
    Value hi = aspire ? window_edge(centre + above) : kInfinity;
    IterationReport it;
    it.depth = d;
    while (true) {
      if (it.researches > 0 && root_refused()) break;
      root_first_.reset();
      root_witness_.reset();
      root_hint_.reset();
      r = node(root, d, lo, hi, 0, line);
      if (aborted_) break;
      if (r.value <= lo && lo > -kInfinity) {
        // Failed low: widen the lower side.
        ++counters_.aspiration_fail_lows;
        ++it.researches;
        below = std::min<std::int64_t>(below * 2, kInfinity);
        lo = ++fails_low >= options_.aspiration_widenings ? -kInfinity : window_edge(centre - below);
        continue;
      }
      if (r.value >= hi && hi < kInfinity) {
        // Failed high: widen the upper side.
        ++counters_.aspiration_fail_highs;
        ++it.researches;
        above = std::min<std::int64_t>(above * 2, kInfinity);
        hi = ++fails_high >= options_.aspiration_widenings ? kInfinity : window_edge(centre + above);
        continue;
      }
      break;
    }
    it.result = r;
    it.nodes = counters_.nodes;
    it.complete = !aborted_;
    if (it.complete) it.line = line;
    out.iterations.push_back(it);
    if (seams_.on_iteration) seams_.on_iteration(it);
    if (aborted_) break;
    Complete c;
    c.result = r;
    c.line = line;
    c.depth = d;
    if (!line.empty()) c.from = (root_witness_ && *root_witness_ == line.front()) ? RootTurn::Witness : RootTurn::Best;
    last = std::move(c);
    root_record_.reset();
    if (!line.empty()) root_record_ = line.front();
    // Deepening ends at a proven win or loss, or at a root with no legal turn.
    if (line.empty() || proves_win(r) || proves_loss(r)) break;
  }

  out.stopped = aborted_;
  if (aborted_ && !line.empty() && root_best_ > lo) {
    // Interrupted, its root holding a best above its alpha: that search's turn, line and result.
    out.result = r;
    out.turn = line.front();
    out.turn_from = (root_witness_ && *root_witness_ == line.front()) ? RootTurn::Witness : RootTurn::Best;
    out.line = std::move(line);
    out.depth = d;
    out.interrupted = true;
  } else if (last) {
    out.result = last->result;
    if (!last->line.empty()) out.turn = last->line.front();
    out.turn_from = last->from;
    out.line = std::move(last->line);
    out.depth = last->depth;
  } else {
    // Nothing complete and nothing usable: the root's hint, else the first piece's fallbacks.
    // out.depth stays 0: the result is no iteration's (fractal-searchcheck reads it so).
    out.result = r;
    if (root_hint_) {
      out.turn = *root_hint_;
      out.turn_from = RootTurn::Hint;
    } else if (root_witness_) {
      out.turn = *root_witness_;
      out.turn_from = RootTurn::Witness;
    } else if (root_first_) {
      out.turn = *root_first_;
      out.turn_from = RootTurn::FirstPulled;
    }
  }
  out.counters = counters_;
  out.estimates = estimates_;
  return out;
}

SearchResult Search::node(const GameState& s, int depth, Value alpha, Value beta, int ply, Line& line, NodeAsk ask) {
  // The horizon (6.2): with quiescence on, a node of depth 0 is the q-root (header comment).
  if (depth == 0 && options_.quiescence_turns > 0) return qnode(s, options_.quiescence_turns, alpha, beta, ply, line, true, ask.null_child);
  line.clear();
  NodeReport rep;
  rep.state = &s;
  rep.ply = ply;
  rep.depth = depth;
  rep.claim_depth = depth;
  rep.searched_depth = depth;
  rep.result_depth = depth;
  rep.asked_reduced = ask.restore_depth > depth;
  rep.restore_depth = ask.restore_depth;
  rep.null_child = ask.null_child;
  rep.alpha = alpha;
  rep.beta = beta;
  rep.best = -kInfinity;
  rep.pv = beta - alpha > 1;
  // Every return: the report to the hook, then, as the last act, the depth the result holds at
  // (header comment, "The depth a claim is of"), which the caller reads at once. `typed`: the node's
  // tally once it has one, for the count of results the take rule typed.
  const Tally* typed = nullptr;
  // The turns the node takes into its tally, in order, kept for a hook alone (NodeReport::turns).
  const auto took = [&](const Turn& moves) {
    if (seams_.on_node) rep.turns.push_back(moves);
  };
  const auto done = [&](const SearchResult& found) {
    // A node that reduced itself (internal iterative reduction) returns as_shallower of what it found,
    // which it stored at the depth it searched.
    const SearchResult r = rep.iir ? as_shallower(found) : found;
    if (ply == 0) root_best_ = rep.best;
    if (typed != nullptr) rep.shallower_taken = typed->shallower;
    counters_.killer_hits += rep.killer_hits;
    if (seams_.on_node) {
      rep.result = r;
      seams_.on_node(rep);
    }
    result_depth_ = rep.result_depth;
    return r;
  };

  // The node limit, then the stop predicate: no node below the root is entered once the limit
  // is reached or the predicate says stop (header comment).
  if (ply > 0 && must_stop()) {
    aborted_ = true;
    ++counters_.nodes_refused;
    rep.end = NodeEnd::Refused;
    rep.skipped = true;
    return done(SearchResult{0, Bound::None, false});
  }
  ++counters_.nodes;

  // Depth 0 with quiescence off: the static evaluation; no probe, no store.
  if (depth == 0) {
    ++counters_.leaves;
    rep.end = NodeEnd::Leaf;
    const Value v = evaluate(s).score;
    rep.best = v;
    return done(SearchResult{v, Bound::Exact, true});
  }

  // ---- the probe (6.1 step 1; ruling 3) ---------------------------------------------------
  std::optional<TableEntry> entry;
  if (table_) {
    ++counters_.table_probes;
    entry = table_->probe(s.zobrist());
  }
  // ---- the static evaluation and the check status (6.1 step 3; header comment, "The
  // heuristics") ----------------------------------------------------------------------------
  // Only where a decision of the heuristics reads them. A reduced child asked to restore its depth
  // learns its check status before any table cut, and in check is a node of the unreduced depth
  // from here on (6.1 step 8).
  std::optional<StaticEvaluation> inner;  // its score and royal flags (its facts are not kept)
  const auto evaluate_inner = [&]() {
    if (inner) return;
    ++counters_.inner_evaluations;
    rep.evaluated = true;
    const StaticEvaluation e = evaluate(s);
    inner = StaticEvaluation{e.score, e.royal_attacked, {}};
  };
  // The check status, asked once and only when read: -1 not yet known.
  const auto check_status = [&]() {
    if (rep.in_check < 0) {
      evaluate_inner();
      (void)inner_check_status(s, *inner, rep);
    }
    return rep.in_check == 1;
  };
  if (rep.asked_reduced && check_status()) {
    ++counters_.lmr_restored;
    rep.restored = true;
    depth = ask.restore_depth;
    rep.claim_depth = depth;
    rep.searched_depth = depth;
    rep.result_depth = depth;
  }

  if (entry) {
    ++counters_.table_hits;
    rep.table_hit = true;
    std::optional<Value> v;
    if (entry->bound != Bound::None) {
      v = value_from_table(entry->value, ply);
      if (!v) ++counters_.table_mates_unusable;  // no bound; the hint is still used
    }
    if (v && ply > 0 && !rep.pv && entry->depth >= depth) {
      Bound cut = Bound::None;
      if (entry->bound == Bound::Exact) {
        cut = Bound::Exact;
      } else if (entry->bound == Bound::Lower && *v >= beta) {
        cut = Bound::Lower;
      } else if (entry->bound == Bound::Upper && *v <= alpha) {
        cut = Bound::Upper;
      }
      if (cut != Bound::None) {
        ++counters_.table_cuts;
        // A verdict's entry (EXACT at kMaxPly, no turn) holds at every depth: not a deeper cut.
        const bool verdict_entry = entry->depth == kMaxPly && entry->moves_held == 0;
        if (entry->depth > depth && !verdict_entry) ++counters_.table_cuts_deeper;
        rep.table_cut = true;
        rep.entry_depth = entry->depth;
        rep.claim_depth = entry->depth;
        rep.searched_depth = entry->depth;
        rep.result_depth = entry->depth;
        rep.end = NodeEnd::TableCut;
        rep.best = *v;
        return done(SearchResult{*v, cut, entry->proven});
      }
    }
    rep.entry_depth = entry->depth;
  }
  if (inner_evaluation_wanted(depth, alpha, beta, ply, rep.pv, ask)) evaluate_inner();

  // ---- reverse futility (6.1 step 4; header comment, "Reverse futility") --------------------------
  // Not the root, not a PV node, no mate score in the window, at a depth up to rfp_depth: the
  // evaluation less the margin a turn of depth, when it reaches beta and the mover is not in check, is
  // an unproven lower bound. Nothing is stored.
  if (reverse_futility_applies(options_, ply, rep.pv, depth, alpha, beta)) {
    evaluate_inner();
    const Value cut = reverse_futility_value(options_, depth, inner->score);
    if (cut >= beta && !check_status()) {
      ++counters_.rfp_cuts;
      rep.end = NodeEnd::ReverseFutility;
      rep.skipped = true;
      rep.best = cut;
      return done(SearchResult{cut, Bound::Lower, false});
    }
  }
  // ---- the null move (6.1 step 4; header comment, "The null move") -------------------------------------
  // Not the root, not a PV node, no mate score in the window, not reached by a null move, at a depth from
  // null_min_depth: when the evaluation reaches beta under the default rules, the piece condition holds and the
  // mover is not in check (its check status asked only then), the passed position is searched to depth
  // max(d - 1 - R, 0) with the window (-beta, -beta + 1). It is no turn: its result is read for its worth alone.
  if (null_move_applies(options_, ply, rep.pv, depth, alpha, beta, ask.null_child)) {
    evaluate_inner();
    if (inner->score >= beta && null_move_position_allowed(options_, s) && !check_status()) {
      const std::optional<GameState> passed = null_move_position(s);
      if (!passed) {
        ++counters_.null_refused;
        rep.null_refused = true;
      } else {
        ++counters_.null_tries;
        rep.null_tried = true;
        Line null_line;  // discarded: no line holds the null move
        replies_[static_cast<std::size_t>(ply) + 1].held = 0;  // the null move's child has no siblings
        const SearchResult nr = node(*passed, null_move_depth(options_, depth), -beta, -beta + 1, ply + 1, null_line, NodeAsk{-1, true});
        if (aborted_) {
          // Cut short in the null search: the node is cut short as by any child, nothing searched or stored.
          rep.end = NodeEnd::Aborted;
          rep.skipped = true;
          return done(SearchResult{0, Bound::None, false});
        }
        const Value w = -nr.value;
        if (w >= beta) {
          // An unproven cut: (beta if w is a mate score, else w; LOWER; not proven), no store.
          ++counters_.null_cuts;
          const Value cut = is_mate_score(w) ? beta : w;
          rep.end = NodeEnd::NullCut;
          rep.skipped = true;
          rep.best = cut;
          return done(SearchResult{cut, Bound::Lower, false});
        }
        // Passing gets the mover mated: the mate threat (no reduction and no rank skip here).
        if (proves_win(nr)) {
          ++counters_.mate_threats;
          rep.mate_threat = true;
        }
      }
    }
  }
  // The mate threat (6.1 step 4; header comment, "The mate threat"): the null move's search sets it (above); a test
  // may set it through the seam.
  if (ply > 0 && seams_.mate_threat && seams_.mate_threat(s, ply, depth)) rep.mate_threat = true;
  // The static evaluation an entry of this node carries: the one step 3 made, when it made one.
  const std::optional<Value> stored_eval = inner ? std::optional<Value>(inner->score) : std::nullopt;

  const bool limited = options_.candidate_limit && ply > 0;
  rep.candidate_limited = limited;
  Tally tally;  // the best, its proof bits and the turns searched (Search::take)
  typed = &tally;
  Value& best = tally.best;
  const std::uint64_t& searched = tally.searched;
  bool skipped = false;
  bool widened = false;
  std::uint64_t yielded = 0;
  NodeEnd end = NodeEnd::Exhausted;

  // ---- the hint (6.1 step 5; 5.3's first row) ----------------------------------------------
  std::vector<PackedMove> band;
  std::optional<GameState> hint_child;
  Turn hint_turn;
  if (ply == 0 && root_record_) {
    // The driver's own record: the best turn of the last complete iteration.
    if (options_.hint_replay) {
      GameState child = s;
      if (replay(s, *root_record_, child)) {
        hint_turn = *root_record_;
        hint_child = std::move(child);
      } else {
        ++counters_.hints_failed;
        rep.hint = HintUse::Failed;
        band = packed_band(*root_record_);
      }
    } else {
      rep.hint = HintUse::Band;
      band = packed_band(*root_record_);
    }
  } else if (entry && entry->moves_held > 0) {
    const std::span<const PackedMove> held = entry->turn();
    if (options_.hint_replay && entry->whole) {
      GameState child = s;
      if (replay_packed(s, held, hint_turn, child)) {
        hint_child = std::move(child);
      } else {
        ++counters_.hints_failed;
        rep.hint = HintUse::Failed;
        band.assign(held.begin(), held.end());
      }
    } else {
      rep.hint = HintUse::Band;
      band.assign(held.begin(), held.end());
    }
  }
  // ---- internal iterative reduction (6.1 step 6; header comment, "Internal iterative reduction") --
  // From here on a node of one turn less: its children, its store, history's b and every later rule read
  // that depth; it returns as_shallower of its result (done), whose depth is the one it was asked for.
  if (internal_iterative_reduction_applies(options_, ply, depth, hint_child.has_value() || !band.empty())) {
    ++counters_.iir_nodes;
    rep.iir = true;
    depth -= 1;
    rep.claim_depth = depth;
    rep.searched_depth = depth;
  }
  bool hint_matched = false;
  // The quiet turns searched here so far, which a later quiet cut-off lowers in history (header
  // comment, "Killers and history"); kept only with history on.
  std::vector<Turn> quiet_searched;
  // The node's own turns begin: its children keep their replies afresh (Search::Replies).
  replies_[static_cast<std::size_t>(ply) + 1].held = 0;
  if (hint_child) {
    ++counters_.hints_replayed;
    rep.hint = HintUse::Replayed;
    rep.hint_moves = hint_turn;
    rep.hint_child_key = hint_child->zobrist();
    // At the root a legal turn in hand: the fallback, recorded before its search (5.4, NT5).
    if (ply == 0) root_hint_ = hint_turn;
    if (limited && !candidate_turn(s, hint_turn)) {
      ++counters_.hints_outside_candidates;
      rep.hint_outside_candidates = true;
    }
    // The node's first turn: the full window.
    Line child_line;
    const SearchResult r = node(*hint_child, depth - 1, -beta, -alpha, ply + 1, child_line);
    const int r_depth = result_depth_;
    if (aborted_) {
      skipped = true;
      end = NodeEnd::Aborted;
    } else {
      const bool quiet = quiet_turn(hint_turn);
      if (quiet) ++rep.quiet_searched;  // late turns count the replayed hint when it is quiet (6.1 step 8)
      took(hint_turn);
      if (take(tally, r, r_depth, depth - 1, hint_turn, child_line, line, beta)) {
        end = NodeEnd::HintCut;
        ++counters_.hint_cuts;
        ++counters_.first_turn_cutoffs;
        if (t5d::reuse::on.mainrep) keep_reply(ply, hint_turn, rep);
      } else if (options_.history && quiet) {
        quiet_searched.push_back(hint_turn);  // a quiet turn searched before any cut-off: history's malus
      }
    }
  }
  // The late-move cap (6.1 step 8; header comment, "Late-move caps"), of the depth the node searches at.
  rep.cap = late_move_cap_of(options_, ply, rep.pv, depth);

  // ---- the kept replies (reuse switch `mainrep`; Search::Replies) -----------------------------
  // The turns that refuted the parent's other turns, played here before anything is asked of a generator: below the root
  // at a node that is no PV node, the latest first, until kReplyTries have been searched. One that does not replay whole
  // is passed over, and so is one outside the candidate set, a quiet one at the late-move cap, and one that is the hint
  // or a reply already searched. A reply searched is a turn like any other, to full depth. This stage comes before
  // count_moves: replay() and the children's searches write scratch_.
  std::array<std::optional<GameState>, kReplyTries> tried;
  std::size_t tries = 0;
  const auto tried_already = [&](const GameState& child) {
    return std::any_of(tried.begin(), tried.begin() + static_cast<std::ptrdiff_t>(tries), [&](const auto& t) { return same_successor(*t, child); });
  };
  if (t5d::reuse::on.mainrep && ply > 0 && !rep.pv && end == NodeEnd::Exhausted && replies_[static_cast<std::size_t>(ply)].held > 0) {
    const Replies& kept = replies_[static_cast<std::size_t>(ply)];  // only a node of this ply writes it: none runs below
    GameState child = s;
    for (std::size_t i = 0; i < kept.held && tries < kReplyTries; ++i) {
      const Turn& reply = kept.turns[i];
      const bool quiet = quiet_turn(reply);
      const bool at_cap = quiet && rep.cap > 0 && rep.quiet_searched >= rep.cap;
      if (limited && !candidate_turn(s, reply)) continue;
      if (at_cap && searched > 0 && !is_mated_score(best)) continue;
      if (!replay(s, reply, child)) continue;
      if ((hint_child && same_successor(*hint_child, child)) || tried_already(child)) continue;
      if (at_cap) {  // the mate guard keeps the cap from it, and counts it, as it does a turn of the generator
        ++counters_.caps_withheld_by_guard;
        ++rep.caps_withheld;
      }
      const GameState& next = tried[tries++].emplace(std::move(child));
      Line child_line;
      const SearchResult r = node(next, depth - 1, -beta, -std::max(alpha, best), ply + 1, child_line);
      const int r_depth = result_depth_;
      if (aborted_) {
        skipped = true;
        end = NodeEnd::Aborted;
        break;
      }
      if (quiet) ++rep.quiet_searched;
      took(reply);
      if (seams_.on_node) rep.replies.push_back({reply, false});
      if (take(tally, r, r_depth, depth - 1, reply, child_line, line, beta)) {
        end = NodeEnd::Cutoff;
        ++counters_.cutoffs;
        if (searched == 1) ++counters_.first_turn_cutoffs;
        if (quiet) quiet_cutoff(ply, depth, reply, quiet_searched, s, rep);
        keep_reply(ply, reply, rep);  // last: it moves the turn `reply` names
        break;
      }
      if (options_.history && quiet) quiet_searched.push_back(reply);
    }
  }

  // ---- the generator, under the budget rule (5.4) -------------------------------------
  OptionScorer scorer(s, ordering_, ply == 0 ? ScoreRole::Root : ScoreRole::Below, band, quiet_order(ply, &rep.killer_hits));
  // Board-rank pruning (6.1 step 8; header comment, "Board-rank pruning"): at a node that is no PV node and not the
  // root, the scores the generator asks are recorded, for the sub-moves' ranks.
  const bool rank_node = options_.rank_pruning && ply > 0 && !rep.pv;
  if (rank_node) scorer.record_scores();
  std::unique_ptr<t5d::TurnGenerator> gen;
  std::uint64_t id = 0;
  const auto failed = [&]() {
    gen.reset();  // destroyed at once, never asked again
    ++counters_.generators_failed;
    end = NodeEnd::Failed;
    barren_[static_cast<std::size_t>(t5d::index_of(s.to_move()))] = 0;  // not a budget that ran out
    if (seams_.on_generator) seams_.on_generator(GeneratorPoint::Threw, id, s);
  };
  t5d::SearchBudget gen_budget;
  if (end != NodeEnd::Exhausted) {
    // No generator: the hint or a kept reply decided the node, or the node limit stopped it.
  } else if (!scorer.fits()) {
    ++counters_.layouts_unfit;
    end = NodeEnd::Unfit;
  } else {
    gen_budget = budget(saturating_add(options_.generator_nodes, t5d::count_moves(s, scratch_)), options_.generator_stored);
    id = ++generators_;
    if (!band.empty()) ++counters_.hint_band_nodes;
    try {
      const t5d::GeneratorExtras extras = generator_extras(s, ply, false);
      if (seams_.on_generator) {
        const SeamScorer seam(scorer, seams_, id, s);
        gen = std::make_unique<t5d::TurnGenerator>(s, seam, t5d::TurnUnit::Successors, gen_budget, extras);
      } else {
        gen = std::make_unique<t5d::TurnGenerator>(s, scorer, t5d::TurnUnit::Successors, gen_budget, extras);
      }
      ++counters_.generators_built;
    } catch (const std::exception&) {
      failed();
    }
  }

  // ---- turns, best first, within the candidate set (5.5, 6.3) --------------------------
  while (gen) {
    // The candidate limit applies once a turn has been searched and while the best is not
    // a mated score (widening; the mate guard).
    const bool limit_now = limited && searched > 0 && !is_mated_score(best);
    if (limit_now) {
      const std::optional<std::int64_t> b = exact_integer(gen->bound());
      if (b && *b < 0) {
        skipped = true;
        ++counters_.candidate_stops;
        end = NodeEnd::CandidateLimit;
        break;
      }
    }
    // The late-move cap reached, the mate guard not holding: before each pull, the generator's bound read.
    // Turns are pulled while a hinted sub-move, or a capture with no quiet move on an optional board, may be
    // left; otherwise the node stops, a skip (header comment, "Late-move caps").
    if (rep.cap > 0 && rep.quiet_searched >= rep.cap && searched > 0 && !is_mated_score(best)) {
      if (!rep.cap_reached) {
        rep.cap_reached = true;
        ++counters_.caps_reached;
      }
      const std::optional<std::int64_t> b = exact_integer(gen->bound());
      if (b) {
        const SumReading r = scorer.layout().read(*b);
        if (r.hinted == 0 && (r.optional_quiet > 0 || !r.capture)) {
          skipped = true;
          ++counters_.cap_skips;
          ++rep.cap_skips;
          end = NodeEnd::LateMoveCap;
          if (seams_.on_node) rep.cap_stop_reading = r;  // what the bound read, for a hook
          break;
        }
      }
    }
    std::optional<t5d::GeneratedTurn> t;
    try {
      if (seams_.on_generator) seams_.on_generator(GeneratorPoint::Next, id, s);
      t = gen->next();
    } catch (const std::exception&) {
      failed();
      if (yielded > 0) skipped = true;
      break;
    }
    if (!t) {
      if (gen->exhausted()) {
        end = NodeEnd::Exhausted;
        ++counters_.generators_exhausted;
      } else {
        end = NodeEnd::Stopped;
        ++counters_.generators_stopped;
        switch (budget_stop(gen->stats(), gen_budget)) {
          case BudgetStop::Positions: ++counters_.generators_stopped_by_positions; break;
          case BudgetStop::Memory: ++counters_.generators_stopped_by_memory; break;
          case BudgetStop::Nodes:
          case BudgetStop::None: ++counters_.generators_stopped_by_nodes; break;
        }
        if (yielded > 0) skipped = true;
      }
      break;
    }
    ++yielded;
    ++counters_.turns_pulled;
    if (ply == 0 && !root_first_) root_first_ = t->moves;
    // The replayed hint's own copy: the same key and the same position, passed over before
    // any candidate test; it is not a skip.
    if (hint_child && !hint_matched && t->result.zobrist() == rep.hint_child_key && t5d::same_position(t->result, *hint_child)) {
      hint_matched = true;
      ++counters_.hints_matched;
      continue;
    }
    // A searched reply's own copy, in the same way.
    if (tries > 0 && tried_already(t->result)) {
      ++rep.replies_met;
      continue;
    }
    if (limited) {
      const std::optional<std::int64_t> sum = exact_integer(t->score);
      if (!sum) throw std::logic_error("search: a turn's score is not an exact integer");
      const SumReading reading = scorer.layout().read(*sum);
      if (reading.optional_quiet > 0) {
        if (searched > 0 && !is_mated_score(best)) {
          // Not a candidate; with no hinted sub-move, no turn after it is one either.
          skipped = true;
          if (reading.hinted == 0) {
            ++counters_.candidate_stops;
            end = NodeEnd::CandidateLimit;
            rep.candidate_pulled = true;  // for a hook alone: the stop came at a turn pulled
            break;
          }
          ++rep.candidate_passed;  // for a hook alone: passed over for a hinted sub-move
          continue;
        }
        widened = true;
      }
    }
    const bool quiet = quiet_turn(t->moves);
    // At the late-move cap a quiet turn is passed over, a skip, unless the mate guard holds.
    if (quiet && rep.cap > 0 && rep.quiet_searched >= rep.cap) {
      if (searched > 0 && !is_mated_score(best)) {
        skipped = true;
        ++counters_.cap_skips;
        ++rep.cap_skips;
        continue;
      }
      ++counters_.caps_withheld_by_guard;
      ++rep.caps_withheld;
    }
    // Board-rank pruning: after rank_after turns, a quiet turn of rank_min_moves sub-moves or more whose ranks sum to
    // (rank_base + d) x its sub-moves or more is skipped, unless the mate guard or the mate threat holds.
    if (rank_node && quiet && searched >= static_cast<std::uint64_t>(options_.rank_after) &&
        t->moves.size() >= static_cast<std::size_t>(options_.rank_min_moves) && scorer.recorded()) {
      std::int64_t sum = 0;
      for (const Move& m : t->moves) sum += scorer.rank(m);
      const std::int64_t bar = (std::int64_t{options_.rank_base} + depth) * static_cast<std::int64_t>(t->moves.size());
      if (sum >= bar) {
        if (searched > 0 && !is_mated_score(best) && !rep.mate_threat) {
          skipped = true;
          ++counters_.rank_skips;
          ++rep.rank_skips;
          if (seams_.on_node) {
            rep.rank_skipped.push_back(t->moves);
            rep.rank_sums.push_back(sum);
            rep.rank_weighed.push_back(RankWeighed{sum, static_cast<std::uint64_t>(t->moves.size()), searched, best, true});
          }
          continue;
        }
        ++counters_.rank_withheld;
        ++rep.rank_withheld;
      }
      // Weighed and kept (below its bar, or kept by the mate guard or the mate threat): reported for a hook.
      if (seams_.on_node) rep.rank_weighed.push_back(RankWeighed{sum, static_cast<std::uint64_t>(t->moves.size()), searched, best, false});
    }
    // The windows (6.1 step 7): PVS. The first turn searched gets (-beta, -a); every later
    // one the null window, searched again with (-beta, -a) when it lands strictly inside.
    const Value a = std::max(alpha, best);
    const bool null_window = options_.pvs && searched > 0 && beta - a > 1;
    // Late-move reductions (6.1 step 8; header comment, "Late-move reductions").
    const LateMoveReduction reduction =
        late_move_reduction(options_, rep.pv, depth, searched, quiet, searched == 0 || is_mated_score(best), rep.mate_threat);
    Line child_line;
    SearchResult r;
    int r_depth = 0;
    bool full_null = null_window;  // the result in hand is a full-depth null-window one
    if (reduction.depth >= 0) {
      ++counters_.lmr_reductions;
      if (reduction.deep) ++counters_.lmr_reductions_deep;
      ++rep.reduced;
      if (seams_.on_node) rep.reduced_turns.push_back(t->moves);
      r = node(t->result, reduction.depth, -a - 1, -a, ply + 1, child_line, NodeAsk{depth - 1, false});
      r_depth = result_depth_;
      if (aborted_) {  // cut short with a shallower result in hand: nothing of the turn is taken
        skipped = true;
        end = NodeEnd::Aborted;
        break;
      }
      if (r_depth < depth - 1 && -r.value > a) {
        // A shallower result above alpha: the turn again at full depth with the null window.
        ++counters_.lmr_researches;
        ++rep.lmr_researched;
        Line again;
        r = node(t->result, depth - 1, -a - 1, -a, ply + 1, again);
        r_depth = result_depth_;
        if (aborted_) {  // cut short with a shallower result in hand: nothing of the turn is taken
          skipped = true;
          end = NodeEnd::Aborted;
          break;
        }
        child_line = std::move(again);
      }
      full_null = r_depth >= depth - 1;
    } else {
      r = node(t->result, depth - 1, null_window ? -a - 1 : -beta, -a, ply + 1, child_line);
      r_depth = result_depth_;
      if (aborted_) {  // the child was cut short: its result is not used
        skipped = true;
        end = NodeEnd::Aborted;
        break;
      }
    }
    if (full_null && beta - a > 1 && -r.value > a && -r.value < beta) {
      ++rep.researched;
      ++counters_.pvs_researches;
      Line again;
      const SearchResult second = node(t->result, depth - 1, -beta, -a, ply + 1, again);
      const int second_depth = result_depth_;
      if (aborted_) {
        // The second search cut short: the first result, a lower bound on the turn, is taken,
        // and the node, cut short, returns at most a lower bound.
        // (The quiet turns counted include this one: the late-move caps' count missed it until this commit.)
        if (quiet) ++rep.quiet_searched;
        took(t->moves);
        (void)take(tally, r, r_depth, depth - 1, t->moves, child_line, line, beta);
        rep.research_cut = true;
        skipped = true;
        end = NodeEnd::Aborted;
        break;
      }
      r = second;
      r_depth = second_depth;
      child_line = std::move(again);
    }
    if (quiet) ++rep.quiet_searched;
    took(t->moves);
    if (take(tally, r, r_depth, depth - 1, t->moves, child_line, line, beta)) {
      end = NodeEnd::Cutoff;
      ++counters_.cutoffs;
      if (searched == 1) ++counters_.first_turn_cutoffs;
      // A quiet turn the generator yielded reached beta: history and the killers (5.3).
      if (quiet) quiet_cutoff(ply, depth, t->moves, quiet_searched, s, rep);
      if (t5d::reuse::on.mainrep) keep_reply(ply, t->moves, rep);
      break;
    }
    if (options_.history && quiet) quiet_searched.push_back(t->moves);
  }
  // What it spent, read before it is destroyed (a generator that threw is not read: it may only
  // be destroyed).
  if (gen) read_generator(*gen, gen_budget, rep);
  gen.reset();
  if (widened) ++counters_.widenings;
  rep.widened = widened;
  rep.yielded = yielded;
  // A turn was searched (the hint) and the pulling ended early with legal turns maybe left.
  if (searched > 0 && (end == NodeEnd::Stopped || end == NodeEnd::Failed || end == NodeEnd::Unfit)) skipped = true;
  // The exhausted generator must have yielded the replayed hint's copy exactly once.
  if (hint_child && end == NodeEnd::Exhausted && !hint_matched) ++counters_.hints_unmatched;

  // ---- no turn searched -----------------------------------------------------------------
  if (searched == 0 && !aborted_) {
    // A verdict's check status: in_check's, asked here unless step 3 asked it already (a status
    // the royal flag spared is asked again, so that every verdict takes its check status from the
    // one function).
    const auto verdict_in_check = [&]() {
      if (rep.in_check >= 0 && !rep.check_spared) return rep.in_check == 1;
      ++counters_.checks_asked;
      return seams_.in_check(s);
    };
    if (end == NodeEnd::Exhausted) {
      // The verdict (6.1 step 9, 6.3): the generator, exhausted, yielded no turn.
      rep.verdict = true;
      rep.end = end;
      if (verdict_in_check()) {
        ++counters_.mates;
        rep.best = mated_at(ply);
        const SearchResult r{mated_at(ply), Bound::Exact, true};
        store(s, ply, kMaxPly, r, nullptr, rep);
        return done(r);
      }
      ++counters_.stalemates;
      rep.best = 0;
      const SearchResult r{0, Bound::Exact, true};
      store(s, ply, kMaxPly, r, nullptr, rep);
      return done(r);
    }
    // Stopped, failed or unfit with no turn: the depth-first detector, under its budget.
    rep.detector = true;
    std::uint64_t detector_nodes = options_.detector_nodes;
    std::size_t detector_stored = options_.detector_stored;
    t5d::MateResult mr = ask_detector(s, budget(detector_nodes, detector_stored), rep);
    // The root must return a legal turn (5.4): there, a detector its node or positions budget
    // stopped is asked again with both doubled, until it answers, its memory ceiling stops it,
    // or it has been asked again SearchOptions::root_detector_retries times.
    for (int again = 0; ply == 0 && again < options_.root_detector_retries && mr.verdict == t5d::Outcome::Unknown &&
                        (rep.detector_stop == BudgetStop::Nodes || rep.detector_stop == BudgetStop::Positions);
         ++again) {
      // The stop predicate bounds the retries (in timed play the hard limit must: G1c's ruling
      // 2). A search told to stop asks no more and ends as one cut short, with no turn found.
      if (seams_.should_stop && seams_.should_stop()) {
        aborted_ = true;
        break;
      }
      detector_nodes = saturating_add(detector_nodes, std::max<std::uint64_t>(detector_nodes, 1));
      detector_stored = detector_stored > std::numeric_limits<std::size_t>::max() / 2 ? std::numeric_limits<std::size_t>::max()
                                                                                       : detector_stored + std::max<std::size_t>(detector_stored, 1);
      mr = ask_detector(s, budget(detector_nodes, detector_stored), rep);
    }
    const bool terminated = mr.stats.exhaustive && !mr.stats.stopped_by_budget;
    if (terminated && (mr.verdict == t5d::Outcome::Checkmate || mr.verdict == t5d::Outcome::Stalemate)) {
      // The detector's terminated search found no legal turn: that stands for the generator's
      // exhaustion, and check status is asked of in_check, as at an exhausted node (6.3). The
      // detector's own split between checkmate and stalemate is not read.
      ++counters_.detector_proofs;
      rep.verdict = true;
      rep.end = end;
      const bool checked = verdict_in_check();
      if (checked) {
        ++counters_.mates;
        rep.best = mated_at(ply);
        const SearchResult r{mated_at(ply), Bound::Exact, true};
        store(s, ply, kMaxPly, r, nullptr, rep);
        return done(r);
      }
      ++counters_.stalemates;
      rep.best = 0;
      const SearchResult r{0, Bound::Exact, true};
      store(s, ply, kMaxPly, r, nullptr, rep);
      return done(r);
    }
    skipped = true;  // at most one turn is searched here
    if (mr.verdict == t5d::Outcome::Ongoing) {
      GameState child = s;
      if (replay(s, mr.witness, child)) {
        ++counters_.witnesses_searched;
        rep.witness = true;
        if (ply == 0) root_witness_ = mr.witness;
        Line child_line;
        const SearchResult r = node(child, depth - 1, -beta, -alpha, ply + 1, child_line);
        const int r_depth = result_depth_;
        if (!aborted_) {
          took(mr.witness);
          const bool cut = take(tally, r, r_depth, depth - 1, mr.witness, child_line, line, beta);
          if (cut && t5d::reuse::on.mainrep) keep_reply(ply, mr.witness, rep);
        }
      } else {
        ++counters_.witnesses_rejected;
      }
    }
    if (searched == 0 && !aborted_) {
      // The detector stopped too (or its witness failed): the static evaluation, unproven,
      // stored with the proven bit clear and never as a mate (6.3).
      ++counters_.unproven_evaluations;
      rep.unproven_evaluation = true;
      rep.end = end;
      rep.skipped = true;
      // Step 3's evaluation, when the node made one, is not made twice.
      const Value v = inner ? inner->score : evaluate(s).score;
      rep.best = v;
      const SearchResult r{v, Bound::None, false};
      store(s, ply, depth, r, nullptr, rep, stored_eval);
      return done(r);
    }
  }
  rep.end = end;
  rep.searched = searched;
  if (aborted_) {
    skipped = true;
    if (rep.end != NodeEnd::Aborted && rep.end != NodeEnd::Cutoff) rep.end = NodeEnd::Aborted;
  }
  rep.skipped = skipped;
  if (searched == 0) {
    // Cut short before any turn was searched to the end: nothing is known. The root takes
    // its static evaluation for a value (its turn is the first one pulled, or its hint).
    rep.end = NodeEnd::Aborted;
    return done(SearchResult{ply == 0 ? (inner ? inner->score : evaluate(s).score) : 0, Bound::None, false});
  }
  rep.best = best;

  // ---- the result, under the proof rules (6.3) ----------------------------------------
  const SearchResult result = node_result(best, alpha, beta, skipped, tally.lower_support, tally.upper_ok);
  // The store (6.1 step 10): never from a node the node limit cut short.
  if (!aborted_) store(s, ply, depth, result, line.empty() ? nullptr : &line.front(), rep, stored_eval);
  return done(result);
}

bool Search::take(Tally& t, const SearchResult& child, int result_depth, int needed, const Turn& moves, Line& child_line, Line& line,
                  Value beta) {
  ++t.searched;
  ++counters_.turns_searched;
  // The take rule (header comment, "The depth a claim is of"): a result of less depth than needed
  // is typed as a shallower one.
  const SearchResult r = taken_result(child, result_depth, needed);
  if (result_depth < needed) ++t.shallower;
  const Value worth = -r.value;
  if (!proves_at_most(r)) t.upper_ok = false;
  if (worth > t.best) {
    t.best = worth;
    t.lower_support = proves_at_least(r);
    line.clear();
    line.reserve(child_line.size() + 1);
    line.push_back(moves);
    for (Turn& turn : child_line) line.push_back(std::move(turn));
  } else if (worth == t.best && proves_at_least(r)) {
    t.lower_support = true;
  }
  return t.best >= beta;
}

t5d::GeneratorExtras Search::generator_extras(const GameState& s, int ply, bool captures_only) {
  t5d::GeneratorExtras x;
  // The node's own list: every caller has just counted the moves of `s` into scratch_, and nothing is replayed before the
  // generator is built (replay() lists into scratch_ too).
  if (t5d::reuse::on.list) x.moves = &scratch_;
  // A q-node not in check takes capture turns alone. No other node may leave an option out: the main search's rules read
  // whole lists of scores, and a node in check needs every evasion.
  x.capture_floor = captures_only && t5d::reuse::on.floor;
  if (t5d::reuse::on.barren && ply > 0) {
    x.whole = scratch_.size();  // the moves are never divided: the budget stays above their number (spec 5.4)
    const int empty = barren_[static_cast<std::size_t>(t5d::index_of(s.to_move()))];
    if (!t5d::reuse::on.steps) {
      if (empty >= kBarren) x.divide = 8;
    } else if (empty > 0) {
      x.divide = std::uint64_t{4} << std::min(empty - 1, kBarrenSteps);
    }
  }
  if (t5d::reuse::on.carries()) x.failures = &failures(s.to_move());
  return x;
}

void Search::read_generator(const t5d::TurnGenerator& gen, const t5d::SearchBudget& b, NodeReport& rep) {
  int& barren = barren_[static_cast<std::size_t>(t5d::index_of(rep.state->to_move()))];
  barren = gen.stopped() && gen.generated() == 0 ? barren + 1 : 0;
  const t5d::SearchStats& st = gen.stats();
  rep.generator_stop = budget_stop(st, b);
  rep.generator_nodes = st.nodes;
  rep.generator_stored = st.stored;
  rep.generator_bytes = gen.memory_bytes();
  counters_.generator_nodes_spent += st.nodes;
  counters_.generator_nodes_most = std::max<std::uint64_t>(counters_.generator_nodes_most, st.nodes);
  counters_.generator_stored_most = std::max<std::uint64_t>(counters_.generator_stored_most, st.stored);
  estimates_.generator_bytes_most = std::max<std::uint64_t>(estimates_.generator_bytes_most, rep.generator_bytes);
}

// ---- the q-node (6.2; header comment, "The horizon") -----------------------------------------

SearchResult Search::qnode(const GameState& s, int q, Value alpha, Value beta, int ply, Line& line, bool q_root, bool null_child) {
  line.clear();
  NodeReport rep;
  rep.state = &s;
  rep.ply = ply;
  rep.depth = 0;
  rep.claim_depth = 0;
  rep.searched_depth = 0;
  rep.result_depth = 0;
  rep.q = q;
  rep.null_child = null_child;  // a q-root a null move reached: reported so, searched as any q-root
  rep.alpha = alpha;
  rep.beta = beta;
  rep.best = -kInfinity;
  rep.pv = beta - alpha > 1;
  // As at a node: the report to the hook, then the depth the result holds at, the last act.
  const Tally* typed = nullptr;  // the node's tally once it has one (NodeReport::shallower_taken)
  const auto done = [&](const SearchResult& r) {
    if (typed != nullptr) rep.shallower_taken = typed->shallower;
    counters_.killer_hits += rep.killer_hits;
    if (seams_.on_node) {
      rep.result = r;
      seams_.on_node(rep);
    }
    result_depth_ = rep.result_depth;
    return r;
  };

  // 1. The node limit and the stop predicate, then the count, as at any node (a q-node is never
  // the root: the root has depth 1 or more).
  if (must_stop()) {
    aborted_ = true;
    ++counters_.nodes_refused;
    rep.end = NodeEnd::Refused;
    rep.skipped = true;
    return done(SearchResult{0, Bound::None, false});
  }
  ++counters_.nodes;
  ++counters_.q_nodes;
  if (q_root) ++counters_.q_roots;

  // 2. No turn left: the static evaluation, EXACT and proven; no check status, no probe, no store.
  if (q == 0) {
    ++counters_.leaves;
    rep.end = NodeEnd::QLeaf;
    const Value v = evaluate(s).score;
    rep.best = v;
    return done(SearchResult{v, Bound::Exact, true});
  }

  // 3. The table, at the q-root only (header comment, "The table at the horizon").
  std::optional<TableEntry> entry;
  if (q_root && table_) {
    ++counters_.table_probes;
    entry = table_->probe(s.zobrist());
  }
  bool deeper_entry = false;  // an entry of this key of depth 1 or more: no depth-0 store over it
  if (entry) {
    ++counters_.table_hits;
    rep.table_hit = true;
    rep.entry_depth = entry->depth;
    deeper_entry = entry->depth >= 1;
    std::optional<Value> v;
    if (entry->bound != Bound::None) {
      v = value_from_table(entry->value, ply);
      if (!v) ++counters_.table_mates_unusable;
    }
    if (v && !rep.pv) {
      Bound cut = Bound::None;
      if (entry->bound == Bound::Exact) {
        cut = Bound::Exact;
      } else if (entry->bound == Bound::Lower && *v >= beta) {
        cut = Bound::Lower;
      } else if (entry->bound == Bound::Upper && *v <= alpha) {
        cut = Bound::Upper;
      }
      if (cut != Bound::None) {
        ++counters_.table_cuts;
        // A verdict's entry: EXACT at kMaxPly with no turn. A mated one holds of Q (in check with
        // turns left, Q is over every legal turn) and cuts as a verdict; a stalemate's holds of
        // every depth of 1 or more, not of Q, and cuts as a deeper cut of depth 1.
        const bool verdict_entry = entry->depth == kMaxPly && entry->moves_held == 0;
        const bool mated_verdict = verdict_entry && is_mated_score(*v);
        // Every entry of depth 1 or more but a mated verdict's is a deeper cut; one of depth 0 is
        // a q-root's own, a claim of Q itself.
        if (!mated_verdict && entry->depth >= 1) ++counters_.table_cuts_deeper;
        rep.table_cut = true;
        rep.claim_depth = mated_verdict ? kMaxPly : verdict_entry ? 1 : entry->depth;
        rep.searched_depth = rep.claim_depth;
        rep.result_depth = rep.claim_depth;
        rep.end = NodeEnd::TableCut;
        rep.best = *v;
        return done(SearchResult{*v, cut, entry->proven});
      }
    }
  }

  // 4. The evaluation: the score, the royal flags and the facts (valid until the next
  // evaluation, so read before any child is searched).
  const StaticEvaluation ev = evaluate(s);
  const Value e = ev.score;
  const RelationScope scope = evaluator_->scope();
  const t5d::Colour mover = s.to_move();
  const t5d::Colour opponent = mover == t5d::Colour::White ? t5d::Colour::Black : t5d::Colour::White;

  // 5. Check status: the mover's flag spares the call where it covers check and reads false.
  bool checked = false;
  if (flag_covers_check(s, scope) && !ev.royal_attacked[mover == t5d::Colour::White ? 0 : 1]) {
    ++counters_.checks_spared;
    rep.check_spared = true;
  } else {
    ++counters_.checks_asked;
    ++counters_.q_checks_asked;
    checked = seams_.in_check(s);
  }
  rep.in_check = checked ? 1 : 0;

  // The q-root's store: a mated verdict as any verdict; every other result at depth 0 with the
  // static evaluation, unless a deeper entry of the key was found (the store withheld).
  const auto q_store = [&](const SearchResult& r, const Turn* best_turn, bool verdict) {
    if (!q_root || !table_) return;
    if (verdict) {
      store(s, ply, kMaxPly, r, nullptr, rep);
    } else if (deeper_entry) {
      ++counters_.q_stores_withheld;
      rep.store_withheld = true;
    } else {
      store(s, ply, 0, r, best_turn, rep, e);
    }
  };

  Tally tally;
  typed = &tally;
  bool skipped = false;
  std::uint64_t yielded = 0;
  NodeEnd end = NodeEnd::Exhausted;
  std::unique_ptr<t5d::TurnGenerator> gen;
  t5d::SearchBudget gen_budget;
  std::uint64_t id = 0;
  const auto failed = [&]() {
    gen.reset();  // destroyed at once, never asked again
    ++counters_.generators_failed;
    end = NodeEnd::Failed;
    barren_[static_cast<std::size_t>(t5d::index_of(s.to_move()))] = 0;  // not a budget that ran out
    if (seams_.on_generator) seams_.on_generator(GeneratorPoint::Threw, id, s);
  };
  // The generator under `scorer` with the budget of any generator; the move count is in
  // scratch_ already (t5d::count_moves), `moves` of them.
  const auto build = [&](const OptionScorer& scorer, std::uint64_t moves) {
    gen_budget = budget(saturating_add(options_.generator_nodes, moves), options_.generator_stored);
    id = ++generators_;
    try {
      const t5d::GeneratorExtras extras = generator_extras(s, ply, !checked);
      if (seams_.on_generator) {
        const SeamScorer seam(scorer, seams_, id, s);
        gen = std::make_unique<t5d::TurnGenerator>(s, seam, t5d::TurnUnit::Successors, gen_budget, extras);
      } else {
        gen = std::make_unique<t5d::TurnGenerator>(s, scorer, t5d::TurnUnit::Successors, gen_budget, extras);
      }
      ++counters_.generators_built;
    } catch (const std::exception&) {
      failed();
    }
  };
  // The next turn, or nullopt: the generator exhausted (end Exhausted), stopped by its budget
  // (end Stopped, a skip), at its end with options left out (end CaptureBandEnd: every capture turn
  // has been given, the reuse switch `floor`) or failed (end Failed, a skip).
  const auto pull = [&]() -> std::optional<t5d::GeneratedTurn> {
    std::optional<t5d::GeneratedTurn> t;
    try {
      if (seams_.on_generator) seams_.on_generator(GeneratorPoint::Next, id, s);
      t = gen->next();
    } catch (const std::exception&) {
      failed();
      skipped = true;
      return std::nullopt;
    }
    if (!t) {
      if (gen->exhausted()) {
        end = NodeEnd::Exhausted;
        ++counters_.generators_exhausted;
      } else if (!gen->stopped()) {
        end = NodeEnd::CaptureBandEnd;
      } else {
        end = NodeEnd::Stopped;
        ++counters_.generators_stopped;
        switch (budget_stop(gen->stats(), gen_budget)) {
          case BudgetStop::Positions: ++counters_.generators_stopped_by_positions; break;
          case BudgetStop::Memory: ++counters_.generators_stopped_by_memory; break;
          case BudgetStop::Nodes:
          case BudgetStop::None: ++counters_.generators_stopped_by_nodes; break;
        }
        skipped = true;
      }
      return std::nullopt;
    }
    ++yielded;
    ++counters_.turns_pulled;
    return t;
  };
  // A child searched with q - 1 and the window (-beta, -max(alpha, best)): no null window in
  // quiescence. False when the node limit cut it short (its result is not used).
  const auto search_child = [&](const GameState& child, const Turn& moves, bool& cut) {
    Line child_line;
    const Value a = std::max(alpha, tally.best);
    const SearchResult r = qnode(child, q - 1, -beta, -a, ply + 1, child_line, false);
    const int r_depth = result_depth_;
    if (aborted_) {
      skipped = true;
      end = NodeEnd::Aborted;
      return false;
    }
    cut = take(tally, r, r_depth, 0, moves, child_line, line, beta);
    if (cut && t5d::reuse::on.checkrep) keep_reply(ply, moves, rep);
    return true;
  };
  replies_[static_cast<std::size_t>(ply) + 1].held = 0;  // the node's own turns begin (Search::Replies)

  if (!checked) {
    // 6. Not in check: stand pat, the node's first value, worth e exactly.
    ++counters_.stand_pats;
    rep.stand_pat = e;
    tally.best = e;
    tally.lower_support = true;
    tally.upper_ok = true;
    if (e >= beta) {
      ++counters_.stand_pat_cutoffs;
      end = NodeEnd::StandPatCut;
    } else {
      // No capture, no generator: the mover's captures are its facts that are attacks read on
      // the real multiverse; under the scope NONE, the move list's captures.
      std::uint64_t moves = 0;
      bool counted = false;
      bool capture = false;
      // Under the switch `masks` the facts are not listed: whether there is a capture is asked alone, and the defended squares
      // below, as bitboards.
      const bool masks = t5d::reuse::on.masks && t5d::reuse::on.ask && evaluator_->reads_squares(s);
      const std::span<const RelationFact> facts = masks ? std::span<const RelationFact>{} : t5d::reuse::on.ask ? evaluator_->facts_of(s) : ev.facts;
      if (scope == RelationScope::None) {
        moves = t5d::count_moves(s, scratch_);
        counted = true;
        capture = std::any_of(scratch_.begin(), scratch_.end(), [](const Move& m) { return m.capture(); });
      } else if (masks) {
        capture = evaluator_->has_capture(s);
      } else {
        capture = std::any_of(facts.begin(), facts.end(), [&](const RelationFact& f) {
          return f.attacker.colour() == mover && !f.defence() && !f.passed;
        });
      }
      if (!capture) {
        ++counters_.q_no_capture;
        end = NodeEnd::NoCapture;
      } else {
        // The defended squares from this node's facts, before any child is evaluated; then the
        // move count, whose list the quiescence scorer copies what it needs from.
        DefendedSquares defended;
        if (!masks) defended = defended_squares(facts, opponent, scope);
        if (!counted) moves = t5d::count_moves(s, scratch_);
        if (masks) {
          if (scope == RelationScope::AttacksAndDefences) {
            evaluator_->defended_on_heads(s, opponent, defended.heads);
          } else {
            defended = defended_squares({}, opponent, scope);
          }
        }
        const OptionScorer scorer(s, ordering_, std::span<const Move>(scratch_), std::move(defended), options_.exchange_test);
        for (const Move& m : scratch_) {
          if (m.capture() && !m.promotes() && !scorer.qualifies(m)) ++counters_.q_exchange_refusals;
        }
        if (!scorer.fits()) {
          ++counters_.layouts_unfit;
          end = NodeEnd::Unfit;
          skipped = true;
        } else {
          build(scorer, moves);
          const std::int64_t c = scorer.layout().capture;
          const auto cap = static_cast<std::uint64_t>(options_.quiescence_captures);
          while (gen) {
            // The cap: part of Q, not a skip.
            if (cap > 0 && tally.searched >= cap) {
              ++counters_.q_capture_caps;
              rep.capped = true;
              end = NodeEnd::CaptureCap;
              break;
            }
            // No capture turn left: every turn left sums below C.
            const std::optional<std::int64_t> b = exact_integer(gen->bound());
            if (b && *b < c) {
              end = NodeEnd::CaptureBandEnd;
              break;
            }
            std::optional<t5d::GeneratedTurn> t = pull();
            if (!t) break;
            const std::optional<std::int64_t> sum = exact_integer(t->score);
            if (!sum) throw std::logic_error("search: a turn's score is not an exact integer");
            if (*sum < c) {
              // Not a capture turn: none comes after it.
              end = NodeEnd::CaptureBandEnd;
              break;
            }
            bool cut = false;
            if (!search_child(t->result, t->moves, cut)) break;
            ++counters_.q_capture_turns;
            if (cut) {
              end = NodeEnd::Cutoff;
              ++counters_.cutoffs;
              break;
            }
          }
        }
      }
    }
  } else {
    // 7. In check: no stand pat; the evasions, over the full set, under the main scorer.
    ++counters_.q_in_check;
    // First the latest turn that brought a sibling to beta (reuse switch `checkrep`; Search::Replies), whole or repaired:
    // when it answers this check too and reaches beta, no generator is built. It is an evasion like any other, and it
    // comes before count_moves, as fit_reply() and the child's search write scratch_.
    std::optional<GameState> reply_child;
    const auto reply_copy = [&](const t5d::GeneratedTurn& t) {
      if (!reply_child || !same_successor(*reply_child, t.result)) return false;
      ++rep.replies_met;
      return true;
    };
    if (const Replies& kept = replies_[static_cast<std::size_t>(ply)]; t5d::reuse::on.checkrep && kept.held > 0) {
      Turn turn;
      if (fit_reply(s, kept.turns.front(), turn, reply_child)) {
        const bool repaired = seams_.on_node && turn != kept.turns.front();
        bool cut = false;
        if (search_child(*reply_child, turn, cut)) {
          ++counters_.q_evasions;
          if (seams_.on_node) rep.replies.push_back({turn, repaired});
        }
        if (cut) {
          end = NodeEnd::Cutoff;
          ++counters_.cutoffs;
        }
      }
    }
    if (end == NodeEnd::Exhausted) {
      // The main scorer, so its evasions follow killers and history (header comment, "Killers and
      // history"); nothing at a q-node updates them.
      const OptionScorer scorer(s, ordering_, ScoreRole::Below, {}, quiet_order(ply, &rep.killer_hits));
      if (!scorer.fits()) {
        ++counters_.layouts_unfit;
        end = NodeEnd::Unfit;
      } else {
        build(scorer, t5d::count_moves(s, scratch_));
      }
    }
    const auto cap = static_cast<std::uint64_t>(options_.quiescence_evasions);
    while (gen) {
      // The cap, a skip: it does not apply while the best is a mated score (6.3's mate guard).
      // At it the node pulls once more: a turn then is left unsearched; none, and every evasion
      // was searched.
      if (cap > 0 && tally.searched >= cap && !is_mated_score(tally.best)) {
        ++counters_.q_evasion_extra_pulls;
        std::optional<t5d::GeneratedTurn> left = pull();
        if (left && reply_copy(*left)) left = pull();  // the searched reply's own copy is no turn left unsearched
        if (left) {
          ++counters_.q_evasion_caps;
          rep.capped = true;
          skipped = true;
          end = NodeEnd::EvasionCap;
        }
        break;
      }
      std::optional<t5d::GeneratedTurn> t = pull();
      if (!t) break;
      if (reply_copy(*t)) continue;
      bool cut = false;
      if (!search_child(t->result, t->moves, cut)) break;
      ++counters_.q_evasions;
      if (cut) {
        end = NodeEnd::Cutoff;
        ++counters_.cutoffs;
        break;
      }
    }
  }
  if (gen) read_generator(*gen, gen_budget, rep);
  gen.reset();
  rep.yielded = yielded;
  // Unfit is a skip wherever it happens (in check, no turn was searched: the budget rule below).
  if (end == NodeEnd::Unfit || end == NodeEnd::Failed || end == NodeEnd::Stopped) skipped = true;

  // ---- in check, no turn searched: the verdict, else the budget rule -------------------------
  if (checked && tally.searched == 0 && !aborted_) {
    if (end == NodeEnd::Exhausted) {
      // Exhausted having yielded no turn: mated. Check status is known (in_check said so).
      ++counters_.mates;
      rep.verdict = true;
      rep.end = end;
      rep.best = mated_at(ply);
      const SearchResult r{mated_at(ply), Bound::Exact, true};
      q_store(r, nullptr, true);
      return done(r);
    }
    rep.detector = true;
    const t5d::MateResult mr = ask_detector(s, budget(options_.detector_nodes, options_.detector_stored), rep);
    const bool terminated = mr.stats.exhaustive && !mr.stats.stopped_by_budget;
    if (terminated && (mr.verdict == t5d::Outcome::Checkmate || mr.verdict == t5d::Outcome::Stalemate)) {
      // The detector's terminated proof of no legal turn, with the check status already held.
      ++counters_.detector_proofs;
      ++counters_.mates;
      rep.verdict = true;
      rep.end = end;
      rep.best = mated_at(ply);
      const SearchResult r{mated_at(ply), Bound::Exact, true};
      q_store(r, nullptr, true);
      return done(r);
    }
    skipped = true;  // at most one turn is searched here
    if (mr.verdict == t5d::Outcome::Ongoing) {
      GameState child = s;
      if (replay(s, mr.witness, child)) {
        ++counters_.witnesses_searched;
        rep.witness = true;
        bool cut = false;
        if (search_child(child, mr.witness, cut)) ++counters_.q_evasions;
      } else {
        ++counters_.witnesses_rejected;
      }
    }
    if (tally.searched == 0 && !aborted_) {
      // The detector stopped too (or its witness failed): the static evaluation, unproven.
      ++counters_.unproven_evaluations;
      rep.unproven_evaluation = true;
      rep.end = end;
      rep.skipped = true;
      rep.best = e;
      const SearchResult r{e, Bound::None, false};
      q_store(r, nullptr, false);
      return done(r);
    }
  }
  rep.end = end;
  rep.searched = tally.searched;
  if (aborted_) {
    skipped = true;
    if (rep.end != NodeEnd::Aborted && rep.end != NodeEnd::Cutoff) rep.end = NodeEnd::Aborted;
  }
  rep.skipped = skipped;
  if (checked && tally.searched == 0) {
    // Cut short before any evasion was searched to the end: nothing is known.
    rep.end = NodeEnd::Aborted;
    return done(SearchResult{0, Bound::None, false});
  }
  rep.best = tally.best;

  // 8. The result under the proof rules; the store, never from a node the node limit cut short.
  const SearchResult result = node_result(tally.best, alpha, beta, skipped, tally.lower_support, tally.upper_ok);
  if (!aborted_) q_store(result, line.empty() ? nullptr : &line.front(), false);
  return done(result);
}

}  // namespace fractal

// Fractal - include/fractal/eval.hpp
//
// The evaluation from scratch (docs/SPEC.md 7, 8 and 8.4; NN1-NN7, NN11, NN13): what a
// turn start's net reads, built from the relation facts, the feature index and the
// engine's state, and the scalar integer evaluation of a net (fractal/net.hpp) over it.
// Step 5 of spec 14.2, its second part. It is the reference that every later path - the
// board records and content cache of 8.2 and 8.3, the SIMD paths - is held equal to.
//
// New code written for Fractal, from the spec's text and ordinary integer arithmetic. It
// calls the rules engine copied from Temporal-5D only through relations.hpp and
// features.hpp and the engine's public headers, and implements no rule. It is no
// hand-crafted evaluation: every number it produces comes from a net's weights. Scalar
// code only; no floating point; no signed overflow, every sum proven within its type by
// the net's validation; every narrowing explicit.
//
// THE DEFINITIONS, in this file's words, with the spec's sections.
//
// A position's inputs (7, 8; eval_inputs), at a turn start:
//  - the active-timeline count (every timeline less the engine's inactive ones), and its
//    output stack class (net.hpp, count_class);
//  - every HEAD BOARD, in ascending timeline order: its role (features.hpp) and, in each
//    view, its piece rows, its relation rows and its five placement features. A head
//    board's RELATION ROWS in a view are the live rows of the input facts whose attacker
//    stands on it, one entry per fact (two facts on one row are two entries), split into
//    the rows ON THE BOARD ITSELF (the same-board displacement class) and the rows LEAVING
//    it (every other class);
//  - every PAST BOARD with a role (near, far): the board, its role and its piece rows in
//    each view;
//  - the mover.
//
// The bound on relations (8.4, "Bounds are proven"; bound_relations): a head board and
// view reads at most 250 relation rows. The rows on the board itself are taken in
// ascending live-row order, up to 250; then the rows leaving it, in ascending live-row
// order, up to what is left of 250. The rest are the OVERFLOW: counted, and not read.
// Ascending row order makes the cut the same for a position and its colour swap, and the
// on-board part depends on the board alone.
//
// Whether a royal is attacked (6.1 step 3, 8.2; EvalInputs::royal_attacked): for each
// colour, whether some input fact that is an ATTACK (its victim the attacker's enemy)
// reaches a royal piece of that colour (t5d::is_royal: a king or a royal queen), on any
// board, a passed copy included. Defences never set it. It is read from the same facts as
// the relation rows, at every evaluation, and it is not a net input: the search reads it
// to decide whether to ask the rules engine for check status. Spec 8.2 puts it in the
// per-board record; here it comes from the facts read at every call instead, so no record
// holds it (a ruling).
//
// The relation scope (relations.hpp, RelationScope; spec 8.5, NM6, arm NX4). The inputs
// that read their facts themselves read them under a scope, the full reading by default.
// Under ATTACKS ALONE a head's relation rows are those of its attack facts alone, and the
// royal flags are the full reading's: they are read from attacks, which are the same.
// Under NONE there are no facts: every head's relation rows are empty, so its relation
// part is clip(relation bias >> relation shift), and BOTH ROYAL FLAGS ARE FALSE. Nothing is
// scanned, so they say nothing: a search that evaluates with no relations must ask the
// rules engine for check status itself. The arithmetic is the same under every scope.
//
// The evaluation (8, 8.4; evaluate). Every number is an integer. A right shift rounds
// toward minus infinity; CLIP is a clamp to 0..127; WRAPPING arithmetic keeps the low 16
// bits as a two's-complement value.
//  1. A board's RECORD in a view: its piece ACCUMULATOR, the piece bias plus its piece
//     rows, added with 16-bit wrapping arithmetic (8.4, "Accumulators wrap"); its
//     MATERIAL, the sum of its material rows, per stack, in 32 bits; its EMBEDDING (32),
//     clip((bias + weights x clip(accumulator >> piece shift)) >> embedding shift), the
//     sums in 32 bits.
//  2. A head board's VECTOR in a view (176): its embedding; its relation part (128),
//     clip((relation bias + its bounded rows on the board + its bounded rows leaving it,
//     16-bit wrapping) >> relation shift), the bias added once; its placement part (16),
//     clip((placement bias + its five active rows) >> placement shift).
//  3. POOLING in a view (1,472, laid out as net.hpp says): per head role, the sum of its
//     boards' vectors with each component capped at 8,191, and their component-wise max,
//     zero where the role has no board; the sums of the near and of the far past boards'
//     embeddings, capped at 8,191.
//  4. The HEAD: the stack is the stack map's entry for the count class; its input is the
//     mover's view's 1,472 then the other view's; hidden1 = clip((bias + weights x input)
//     >> hidden1 shift), hidden2 likewise from hidden1, output = (bias + weights x hidden2)
//     >> output shift, the sums in 32 bits.
//  5. The MATERIAL TERM (8, "Material path"): per head role, D = the sum over its boards
//     of the mover's view's material less the other view's, in the stack's column; the
//     term is (the sum over roles of the stack's role weight x D) >> (role shift + 1), in
//     64 bits. The "+ 1" is the spec's "half the difference".
//  6. The SCORE: output + material term, clamped to -32,000..32,000, from the mover's side.
//
// The counters (EvalCounters) say, for each clip, how often its value was below 0 and how
// often above 127 before it was clipped; how many pooled sums were above 8,191 before they
// were capped; and how many relation rows the bound cut.

#ifndef FRACTAL_EVAL_HPP
#define FRACTAL_EVAL_HPP

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "fractal/features.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "t5d/board.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"

namespace fractal {

// ==== A. A position's inputs ======================================================

/// A head board in one view.
struct HeadView {
  std::vector<std::int32_t> pieces;    // piece rows, ascending
  std::vector<std::int32_t> on_board;  // live relation rows on the board itself, ascending, within the bound
  std::vector<std::int32_t> leaving;   // live relation rows leaving it, ascending, within what the bound leaves
  std::int32_t overflow = 0;           // live relation rows the bound cut
  std::array<int, 5> placement{};      // the five active placement features (Placement::features)
};

struct HeadBoard {
  int timeline = 0;
  int half_turn = 0;
  HeadRole role = HeadRole::Opponent;
  /// The board, as the position holds it: valid while that position lives.
  const t5d::Board* board = nullptr;
  /// By colour: White's view, then Black's.
  std::array<HeadView, 2> views;
};

struct PastBoard {
  int timeline = 0;
  int half_turn = 0;
  PastRole role = PastRole::Near;
  const t5d::Board* board = nullptr;
  /// Piece rows by colour, ascending: White's view, then Black's.
  std::array<std::vector<std::int32_t>, 2> pieces;
};

struct EvalInputs {
  t5d::Colour mover = t5d::Colour::White;
  int active_timelines = 0;
  int count_class = 0;
  std::vector<HeadBoard> heads;  // ascending timeline
  std::vector<PastBoard> pasts;  // ascending timeline, then half-turn
  /// Relation rows the bound cut, over every head board and both views.
  std::int64_t relation_overflow = 0;
  /// By colour, White then Black: some input attack fact reaches a royal of that colour
  /// (header comment).
  std::array<bool, 2> royal_attacked{};
};

/// Whether a royal of each colour is attacked, from a turn start's facts (header
/// comment): White, then Black.
std::array<bool, 2> royals_attacked(std::span<const RelationFact> facts) noexcept;

/// The bound on relations (header comment): sorts both lists ascending, keeps the first
/// up to 250 rows on the board, then rows leaving it up to what is left, and returns how
/// many it cut.
int bound_relations(std::vector<std::int32_t>& on_board, std::vector<std::int32_t>& leaving);

/// The inputs of the turn start `s`, given its relation facts (relation_facts' output for
/// it; each input fact on a live row is read, the rest are not inputs or dropped halves).
/// Throws as relation_row does on a fact no live row can hold, and std::invalid_argument
/// for a fact whose attacker's timeline the position lacks.
void eval_inputs(const t5d::GameState& s, std::span<const RelationFact> facts, EvalInputs& out);

/// Working memory reused across calls.
struct InputScratch {
  std::vector<RelationFact> facts;
  RelationScratch relations;
};

/// The same, reading the facts itself under `scope` (header comment, "The relation scope").
void eval_inputs(const t5d::GameState& s, EvalInputs& out, InputScratch& scratch,
                 RelationScope scope = RelationScope::AttacksAndDefences);

// ==== B. The evaluation ===========================================================

/// The clips, in the order of the evaluation.
enum class Clip : std::uint8_t { PieceActivation = 0, Embedding, Relation, Placement, Hidden1, Hidden2 };
inline constexpr int kClips = 6;

struct EvalCounters {
  std::array<std::uint64_t, kClips> below{};  // values under 0 before the clip
  std::array<std::uint64_t, kClips> above{};  // values over 127 before the clip
  std::uint64_t pooled_capped = 0;            // pooled sums over 8,191 before the cap
  std::uint64_t relation_overflow = 0;        // relation rows cut by the bound

  void add(const EvalCounters& other) noexcept;
};

/// A board's record in one view (step 1).
struct BoardRecord {
  std::array<std::int16_t, kAccumulatorWidth> accumulator{};
  std::array<std::int32_t, kStacks> material{};
  std::array<std::uint8_t, kEmbeddingWidth> embedding{};

  friend bool operator==(const BoardRecord&, const BoardRecord&) noexcept = default;
};

struct Evaluation {
  int score = 0;                  // clamped, from the mover's side
  std::int32_t output = 0;        // the head's output
  std::int64_t material = 0;      // the material term
  int count_class = 0;
  int stack = 0;                  // the stack whose weights served
  /// The head's input: the mover's view's pooled 1,472, then the other view's.
  std::array<std::uint16_t, kHeadInputs> head_input{};
  std::array<std::uint8_t, kHidden1> hidden1{};
  std::array<std::uint8_t, kHidden2> hidden2{};
  EvalCounters counters;
  /// The inputs' royal_attacked, by colour: White, then Black. Not read by the net. Both
  /// false when the relations were not read (header comment, "The relation scope").
  std::array<bool, 2> royal_attacked{};
};

/// The piece accumulator of `rows`: the piece bias, then each row in the order given,
/// with 16-bit wrapping arithmetic. Throws std::logic_error for a net not validated and
/// std::invalid_argument for a row out of range.
std::array<std::int16_t, kAccumulatorWidth> piece_accumulator(const Net& net, std::span<const std::int32_t> rows);

/// A board's record in a view from its piece rows (step 1). Counts its clips into
/// `counters` when given.
BoardRecord board_record(const Net& net, std::span<const std::int32_t> piece_rows, EvalCounters* counters = nullptr);

/// The relation accumulator of a head board in a view: the relation bias, then `on_board`,
/// then `leaving`, each in the order given, with 16-bit wrapping arithmetic.
std::array<std::int16_t, kRelationWidth> relation_accumulator(const Net& net, std::span<const std::int32_t> on_board,
                                                              std::span<const std::int32_t> leaving);

/// The evaluation of a position's inputs (steps 1-6). Throws std::logic_error for a net
/// that has not passed validation, and std::invalid_argument for inputs out of range: a
/// row outside its table, more relation rows than the bound, placement features that are
/// not one of each group, a count class out of range, more head boards than kMaxHeadBoards.
Evaluation evaluate(const Net& net, const EvalInputs& inputs);

/// The evaluation of a turn start: its inputs read under `scope`, then evaluate.
Evaluation evaluate(const Net& net, const t5d::GameState& s, RelationScope scope = RelationScope::AttacksAndDefences);

}  // namespace fractal

#endif  // FRACTAL_EVAL_HPP

// Fractal - include/fractal/net.hpp
//
// The net in memory (docs/SPEC.md 8, 8.1 and 8.4; NN1-NN8, NN11, NN13, NM14): every weight
// of the v1 network with its shape fixed, the right shifts that rescale between layers, the
// stack map and the score scale; the proof that no sum the evaluation forms can leave its
// type (refusals, Net::validate); the bootstrap net; the seeded test nets. Step 5 of spec
// 14.2, its second part, and step 6. The evaluation that runs a net is fractal/eval.hpp.
//
// New code written for Fractal, from the spec's text and ordinary integer arithmetic. No
// floating point anywhere. No net file: nothing here reads, writes or hashes one; the net
// file is fractal/net_file.hpp.
//
// THE NET, in this file's words, with the spec's sections. Every table is the same in
// both views; the feature indices are features.hpp's.
//
// Shapes (8, the stage table):
//  - PIECE TABLE (NN1): 2,048 piece rows x 256 columns, 16-bit, and a 16-bit bias of 256.
//  - MATERIAL (NN13): 2,048 piece rows x 5 columns, one per output stack, 16-bit.
//  - EMBEDDING (NN2): a dense layer 256 -> 32, 8-bit weights (by output, then input) and
//    32-bit biases.
//  - RELATION TABLE (NN3): one row of 128 per LIVE relation row, by the live-row map's
//    compact number (68,304 rows), 8-bit, and a 16-bit bias of 128.
//  - PLACEMENT (NN4): 18 rows, features.hpp's placement offsets, x 16, 8-bit, and a 16-bit
//    bias of 16.
//  - HEADS (NN6, NN7), one per output stack: 2,944 -> 32 -> 32 -> 1, 8-bit weights (by
//    output, then input) and 32-bit biases.
//  - ROLE WEIGHTS (NN13): per stack, one per head role in the pooled order below, 32-bit
//    fixed point: the weight is role_weight / 2^shifts.role.
//  - SHIFTS (8.4, "Rescales"): one right shift per rescale - after the piece accumulator,
//    after the embedding layer, after the relation accumulator, after the placement layer,
//    after each of the two hidden head layers and after the head's output - and the role
//    weights' fixed-point shift. A right shift rounds toward minus infinity.
//  - STACK MAP (NN7): for each of the five active-timeline count classes, the stack whose
//    weights serve it. The identity unless a stack is served by a neighbour.
//  - SCORE SCALE K (8, "Score scale"): 400 in every net.
//
// The head's input (8, the stage table and "Roles"). Each view gives 1,472 values: for each
// head role in the order MANDATORY, OPTIONAL, OPPONENT, INACTIVE a block of 352 - the sum
// of its boards' 176-value vectors, each component capped at 8,191, then their
// component-wise max (0..127; zero for a role with no board) - and then the sum of the
// NEAR past boards' embeddings (32 values, capped at 8,191), then the FAR ones'. The head
// reads the mover's view's 1,472, then the other view's: 2,944.
//
// Validation (8.4, "Bounds are proven, not hoped for"): refusals() lists every reason a
// net must be refused, from the weights alone, for every board and position the engine can
// hold. A net is refused for:
//  - a table of the wrong size, or a score scale other than 400;
//  - an 8-bit weight of -128 (8.4, "Byte products stay in range": -127..127);
//  - a shift out of its range: 0..15 after a 16-bit accumulator or the placement sum,
//    0..31 after a 32-bit sum and for the role weights;
//  - a stack map entry that names no stack;
//  - a PIECE ACCUMULATOR column whose value on some board could leave 16 bits. A board
//    holds at most one piece a square; a piece adds its kind row and, for the four kinds
//    with unmoved rows, perhaps its unmoved row; any piece may stand on any of the 64 view
//    squares. Per column, the most and least a square can add is the max and min of 0, each
//    kind row and each kind row plus its unmoved row; the bias plus the 64 squares' most,
//    and plus their least, must lie in -32,768..32,767. (Rows are added with wrapping
//    arithmetic, so the order of adding them is free; only the board's value is proven.)
//  - a RELATION ACCUMULATOR column that could leave 16 bits with 250 rows, any rows,
//    repeats allowed: bias + 250 x max(0, the column's largest entry), and bias + 250 x
//    min(0, its smallest), in 16 bits. Every partial sum lies between them.
//  - a PLACEMENT column whose sum could leave 16 bits: a head has one active feature in each
//    of the five groups; bias + the sum over groups of max(0, the group's largest entry),
//    and of min(0, its smallest), in 16 bits. Every partial sum lies between them.
//  - a dense 32-bit sum that could overflow: per output, bias + sum of max(0, w) x the
//    input's largest value, and bias + sum of min(0, w) x it, in 32 bits; inputs are 0..127
//    but for the first head layer's pooled sums, 0..8,191 (head_input_max). Every partial
//    sum lies between them.
//  - a MATERIAL TERM that could leave 64 bits on the largest multiverse the engine allows
//    (kMaxHeadBoards head boards): per stack, the largest |role weight| x kMaxHeadBoards x
//    (the most - the least a board's material can be in that stack's column, worked as for
//    the piece accumulator without a bias) must not pass 2^63 - 1. A board's material is
//    at most 128 rows of 16 bits and always fits its 32 bits.

#ifndef FRACTAL_NET_HPP
#define FRACTAL_NET_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "fractal/features.hpp"
#include "t5d/timeline.hpp"

namespace fractal {

// ==== A. Shapes ====================================================================

inline constexpr int kStacks = 5;
inline constexpr int kAccumulatorWidth = 256;
inline constexpr int kEmbeddingWidth = 32;
inline constexpr int kRelationWidth = 128;
inline constexpr int kLiveRelationRows = 68304;
inline constexpr int kPlacementWidth = 16;
inline constexpr int kBoardVectorWidth = kEmbeddingWidth + kRelationWidth + kPlacementWidth;  // 176
inline constexpr int kHeadRoles = 4;
inline constexpr int kRoleBlockWidth = 2 * kBoardVectorWidth;                                  // 352
inline constexpr int kPastOffsetNear = kHeadRoles * kRoleBlockWidth;                            // 1,408
inline constexpr int kPastOffsetFar = kPastOffsetNear + kEmbeddingWidth;                        // 1,440
inline constexpr int kPooledWidth = kPastOffsetFar + kEmbeddingWidth;                           // 1,472
inline constexpr int kHeadInputs = 2 * kPooledWidth;                                            // 2,944
inline constexpr int kHidden1 = 32;
inline constexpr int kHidden2 = 32;

/// The placement groups' sizes and offsets (features.hpp): playable, owner, distance,
/// state, delta t.
inline constexpr std::array<int, 5> kPlacementGroupOffsets = {kPlayableOffset, kOwnerOffset, kDistanceOffset,
                                                              kStateOffset, kDeltaOffset};
inline constexpr std::array<int, 5> kPlacementGroupSizes = {3, 3, 4, 2, 6};

// ==== B. Bounds and scales (8.4) ===================================================

inline constexpr int kActivationMax = 127;
inline constexpr int kWeight8Max = 127;
inline constexpr int kRelationBound = 250;
inline constexpr int kPooledSumCap = 8191;
inline constexpr int kScoreScale = 400;
inline constexpr int kScoreClamp = 32000;
inline constexpr int kMaxShift16 = 15;
inline constexpr int kMaxShift32 = 31;
/// The most timelines, so head boards, a multiverse can hold: positions -2^20 - 1 .. 2^20
/// (t5d/timeline.hpp), in an odd or an even game.
inline constexpr std::int64_t kMaxHeadBoards = 2 * static_cast<std::int64_t>(t5d::kMaxTimelineMagnitude) + 2;

// ==== C. Roles in the pooled order ================================================

/// A head role's block in the pooled vector: mandatory 0, optional 1, opponent 2,
/// inactive 3. Role weights are indexed the same way.
constexpr int pool_index(HeadRole r) noexcept {
  switch (r) {
    case HeadRole::Mandatory: return 0;
    case HeadRole::Optional: return 1;
    case HeadRole::Opponent: return 2;
    case HeadRole::Inactive: return 3;
  }
  return 0;
}

/// Where a role's sum and max start in a view's 1,472.
constexpr int pooled_sum_offset(int pool) noexcept { return pool * kRoleBlockWidth; }
constexpr int pooled_max_offset(int pool) noexcept { return pool * kRoleBlockWidth + kBoardVectorWidth; }

/// The largest value input i (0..2,943) of the first head layer takes: 8,191 for a pooled
/// sum, 127 for a max.
constexpr int head_input_max(int i) noexcept {
  const int j = i % kPooledWidth;
  if (j >= kPastOffsetNear) return kPooledSumCap;
  return (j % kRoleBlockWidth) < kBoardVectorWidth ? kPooledSumCap : kActivationMax;
}

/// The output stack class of an active-timeline count: 1 -> 0, 2 -> 1, 3-4 -> 2,
/// 5-8 -> 3, 9 and more -> 4 (8, "Output stacks"). Throws std::invalid_argument below 1.
int count_class(int active_timelines);

// ==== D. The weights ==============================================================

/// The right shifts, one per rescale (8.4, "Rescales").
struct Shifts {
  int piece = 0;      // after the piece accumulator, 0..15
  int embedding = 0;  // after the embedding layer, 0..31
  int relation = 0;   // after the relation accumulator, 0..15
  int placement = 0;  // after the placement layer, 0..15
  int hidden1 = 0;    // after the first hidden head layer, 0..31
  int hidden2 = 0;    // after the second, 0..31
  int output = 0;     // after the head's output, 0..31
  int role = 0;       // the role weights' fixed point, 0..31

  friend bool operator==(const Shifts&, const Shifts&) noexcept = default;
};

/// One output stack's head.
struct HeadWeights {
  std::vector<std::int8_t> w1;                           // kHidden1 x kHeadInputs
  std::array<std::int32_t, kHidden1> b1{};
  std::array<std::int8_t, kHidden2 * kHidden1> w2{};     // kHidden2 x kHidden1
  std::array<std::int32_t, kHidden2> b2{};
  std::array<std::int8_t, kHidden2> w3{};
  std::int32_t b3 = 0;

  friend bool operator==(const HeadWeights&, const HeadWeights&) = default;
};

/// Every weight of a net, the tables sized and zero on construction. Index arithmetic:
/// piece[row x 256 + column]; material[row x 5 + stack]; embedding[output x 256 + input];
/// relation[live row x 128 + column]; placement[feature x 16 + column]; w1[output x 2,944 +
/// input]; w2[output x 32 + input]; role_weights[stack][pooled role index].
struct NetParams {
  std::vector<std::int16_t> piece;
  std::array<std::int16_t, kAccumulatorWidth> piece_bias{};
  std::vector<std::int16_t> material;
  std::array<std::int8_t, kEmbeddingWidth * kAccumulatorWidth> embedding{};
  std::array<std::int32_t, kEmbeddingWidth> embedding_bias{};
  std::vector<std::int8_t> relation;
  std::array<std::int16_t, kRelationWidth> relation_bias{};
  std::array<std::int8_t, kPlacementFeatures * kPlacementWidth> placement{};
  std::array<std::int16_t, kPlacementWidth> placement_bias{};
  std::array<HeadWeights, kStacks> heads;
  std::array<std::array<std::int32_t, kHeadRoles>, kStacks> role_weights{};
  Shifts shifts;
  std::array<std::uint8_t, kStacks> stack_map = {0, 1, 2, 3, 4};
  std::int32_t score_scale = kScoreScale;

  NetParams();

  /// The bytes the weights take: every table, bias, shift and scale.
  std::size_t bytes() const noexcept;

  friend bool operator==(const NetParams&, const NetParams&) = default;
};

/// Every reason `p` must be refused (see the header comment), one line each, or none.
std::vector<std::string> refusals(const NetParams& p);

/// A net: its weights and whether they have passed validation since they last could change.
/// The evaluation refuses a net that has not.
class Net {
 public:
  /// Every weight zero, the shifts zero, the stack map the identity, K = 400; not validated.
  Net() = default;
  explicit Net(NetParams params) : p_(std::move(params)) {}

  const NetParams& params() const noexcept { return p_; }
  /// The weights to change. The net is no longer validated; a reference kept past the
  /// next validate() must not be written through.
  NetParams& edit() noexcept {
    validated_ = false;
    return p_;
  }
  /// The reasons to refuse it (refusals); with none, the net is validated.
  std::vector<std::string> validate();
  bool validated() const noexcept { return validated_; }

 private:
  NetParams p_;
  bool validated_ = false;
};

// ==== E. The bootstrap net and the test nets ======================================

/// The bootstrap net (8.1), validated: the material path alone. Material columns pawn 100,
/// knight 400, bishop 450, rook 350, queen 1,200, king 0 and the other six kinds 0, own
/// pieces positive and enemy pieces negative, the same on every square and in every stack;
/// no material on the unmoved rows. Role weights, shift 16 (so 65,536 is one): one over 1,
/// 2, 3.5, 6.5 and 12 in stacks 0 to 4 for mandatory, optional and opponent boards -
/// 65,536, 32,768, 18,725, 10,082, 5,461 - and a quarter of that for inactive ones -
/// 16,384, 8,192, 4,681, 2,521, 1,365 - each rounded to the nearest integer. Every other
/// weight, bias and shift zero; the stack map the identity.
Net bootstrap_net();

/// The bootstrap net's role-weight shift.
inline constexpr int kBootstrapRoleShift = 16;

/// The test nets' shifts, the same for every seed.
inline constexpr Shifts kTestNetShifts = {2, 10, 2, 1, 11, 8, 5, 16};

/// A seeded random net of the full shape (NM14), validated, with every weight and bias
/// non-zero. In each layer a few columns saturate on every input (positive weights and a
/// bias past 127 << shift) and a few die on every input (the negatives), and the rest draw
/// weights of either sign; the shifts are kTestNetShifts. The generator is a 64-bit linear
/// congruential sequence (multiplier 6,364,136,223,846,793,005, increment
/// 1,442,695,040,888,963,407) read from its top 32 bits, seeded with `seed` and drawn in a
/// fixed order: the same seed gives the same net on every platform.
Net test_net(std::uint64_t seed);

}  // namespace fractal

#endif  // FRACTAL_NET_HPP

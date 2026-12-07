// Fractal - src/net.cpp
//
// The net in memory of include/fractal/net.hpp (docs/SPEC.md 8, 8.1, 8.4; NM14): the
// tables, the validation that proves every sum stays within its type, the bootstrap net
// and the seeded test nets, as defined there.
//
// New code written for Fractal, from the spec's text and ordinary integer arithmetic. No
// floating point; the bounds are worked in 64-bit integers, which hold every one of them
// (the largest, a first-head-layer sum, is under 2^31 x 2,944).

#include "fractal/net.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
#include <string>

namespace fractal {

namespace {

using Reasons = std::vector<std::string>;

constexpr std::int64_t kInt16Min = std::numeric_limits<std::int16_t>::min();
constexpr std::int64_t kInt16Max = std::numeric_limits<std::int16_t>::max();
constexpr std::int64_t kInt32Min = std::numeric_limits<std::int32_t>::min();
constexpr std::int64_t kInt32Max = std::numeric_limits<std::int32_t>::max();
constexpr std::int64_t kInt64Max = std::numeric_limits<std::int64_t>::max();

constexpr std::size_t kRows = static_cast<std::size_t>(kPieceRows);
constexpr std::size_t kAcc = static_cast<std::size_t>(kAccumulatorWidth);
constexpr std::size_t kStacksZ = static_cast<std::size_t>(kStacks);
constexpr std::size_t kRelZ = static_cast<std::size_t>(kRelationWidth);
constexpr std::size_t kPlaceZ = static_cast<std::size_t>(kPlacementWidth);
constexpr std::size_t kInputsZ = static_cast<std::size_t>(kHeadInputs);

std::string num(std::int64_t v) { return std::to_string(v); }
std::string num(std::size_t v) { return std::to_string(v); }

void check_size(Reasons& out, const std::string& name, std::size_t got, std::size_t want) {
  if (got != want) out.push_back("a table of the wrong size: " + name + " holds " + num(got) + ", not " + num(want));
}

template <class Table>
void check_no_minus_128(Reasons& out, const std::string& name, const Table& w) {
  std::size_t count = 0;
  std::size_t first = 0;
  for (std::size_t i = 0; i < w.size(); ++i) {
    if (w[i] == std::int8_t{-128}) {
      if (count == 0) first = i;
      ++count;
    }
  }
  if (count != 0) {
    out.push_back("an 8-bit weight of -128: " + name + " holds " + num(count) + ", the first at index " + num(first));
  }
}

void check_shift(Reasons& out, const char* name, int shift, int most) {
  if (shift < 0 || shift > most) {
    out.push_back(std::string("a shift out of range: ") + name + " is " + num(std::int64_t{shift}) + ", not 0.." +
                  num(std::int64_t{most}));
  }
}

void check_range(Reasons& out, const std::string& what, std::int64_t lo, std::int64_t hi, std::int64_t type_min,
                 std::int64_t type_max, const char* type) {
  if (hi > type_max) out.push_back(what + " could leave " + type + ": it reaches " + num(hi));
  if (lo < type_min) out.push_back(what + " could leave " + type + ": it reaches " + num(lo));
}

// The most and least a board can add to each column of a 2,048-row table of `width`
// columns (8.4: one piece a square, its kind row and perhaps its unmoved row), per column.
template <class Table>
void board_extremes(const Table& table, std::size_t width, std::vector<std::int64_t>& hi, std::vector<std::int64_t>& lo) {
  hi.assign(width, 0);
  lo.assign(width, 0);
  std::vector<std::int64_t> sq_hi(width);
  std::vector<std::int64_t> sq_lo(width);
  for (int sq = 0; sq < 64; ++sq) {
    std::fill(sq_hi.begin(), sq_hi.end(), 0);  // the square left empty
    std::fill(sq_lo.begin(), sq_lo.end(), 0);
    for (int k = 0; k < t5d::kPieceKindCount; ++k) {
      const auto kind = static_cast<t5d::PieceKind>(k);
      for (const Side side : {Side::Own, Side::Enemy}) {
        const auto kind_row = static_cast<std::size_t>(piece_row(kind, side, sq)) * width;
        const int u = unmoved_row(kind, side, sq);
        for (std::size_t c = 0; c < width; ++c) {
          const std::int64_t alone = table[kind_row + c];
          sq_hi[c] = std::max(sq_hi[c], alone);
          sq_lo[c] = std::min(sq_lo[c], alone);
          if (u >= 0) {
            const std::int64_t flagged = alone + table[static_cast<std::size_t>(u) * width + c];
            sq_hi[c] = std::max(sq_hi[c], flagged);
            sq_lo[c] = std::min(sq_lo[c], flagged);
          }
        }
      }
    }
    for (std::size_t c = 0; c < width; ++c) {
      hi[c] += sq_hi[c];
      lo[c] += sq_lo[c];
    }
  }
}

// A dense layer's outputs: bias + sum of max(0, w) x the input's largest value, and the
// same with min(0, w), in 32 bits. `input_max(i)` gives input i's largest value.
template <class Weights, class Biases, class InputMax>
void check_dense(Reasons& out, const std::string& name, const Weights& w, const Biases& b, std::size_t inputs,
                 InputMax input_max) {
  for (std::size_t j = 0; j < b.size(); ++j) {
    std::int64_t hi = b[j];
    std::int64_t lo = b[j];
    for (std::size_t i = 0; i < inputs; ++i) {
      const std::int64_t x = w[j * inputs + i];
      const std::int64_t m = input_max(i);
      if (x > 0) hi += x * m;
      if (x < 0) lo += x * m;
    }
    check_range(out, "a dense 32-bit sum, " + name + " output " + num(j), lo, hi, kInt32Min, kInt32Max, "32 bits");
  }
}

}  // namespace

// ==== C. Roles and stacks ============================================================

int count_class(int active_timelines) {
  if (active_timelines < 1) {
    throw std::invalid_argument("net: a position with " + std::to_string(active_timelines) + " active timelines");
  }
  if (active_timelines == 1) return 0;
  if (active_timelines == 2) return 1;
  if (active_timelines <= 4) return 2;
  if (active_timelines <= 8) return 3;
  return 4;
}

// ==== D. The weights =================================================================

NetParams::NetParams()
    : piece(kRows * kAcc, 0),
      material(kRows * kStacksZ, 0),
      relation(static_cast<std::size_t>(kLiveRelationRows) * kRelZ, 0) {
  for (HeadWeights& h : heads) h.w1.assign(static_cast<std::size_t>(kHidden1) * kInputsZ, 0);
}

std::size_t NetParams::bytes() const noexcept {
  std::size_t n = piece.size() * sizeof(std::int16_t) + sizeof(piece_bias) + material.size() * sizeof(std::int16_t) +
                  sizeof(embedding) + sizeof(embedding_bias) + relation.size() * sizeof(std::int8_t) +
                  sizeof(relation_bias) + sizeof(placement) + sizeof(placement_bias) + sizeof(role_weights) +
                  sizeof(shifts) + sizeof(stack_map) + sizeof(score_scale);
  for (const HeadWeights& h : heads) {
    n += h.w1.size() * sizeof(std::int8_t) + sizeof(h.b1) + sizeof(h.w2) + sizeof(h.b2) + sizeof(h.w3) + sizeof(h.b3);
  }
  return n;
}

std::vector<std::string> refusals(const NetParams& p) {
  Reasons out;
  // Sizes first: the bounds below index the tables.
  check_size(out, "the piece table", p.piece.size(), kRows * kAcc);
  check_size(out, "the material table", p.material.size(), kRows * kStacksZ);
  check_size(out, "the relation table", p.relation.size(), static_cast<std::size_t>(kLiveRelationRows) * kRelZ);
  for (std::size_t s = 0; s < kStacksZ; ++s) {
    check_size(out, "head " + num(s) + "'s first layer", p.heads[s].w1.size(), static_cast<std::size_t>(kHidden1) * kInputsZ);
  }
  if (!out.empty()) return out;

  if (p.score_scale != kScoreScale) {
    out.push_back("a score scale of " + num(std::int64_t{p.score_scale}) + ", not " + num(std::int64_t{kScoreScale}));
  }

  // The relation table's -128s are looked for with its bounds, below, in one pass.
  check_no_minus_128(out, "the embedding layer", p.embedding);
  check_no_minus_128(out, "the placement layer", p.placement);
  for (std::size_t s = 0; s < kStacksZ; ++s) {
    check_no_minus_128(out, "head " + num(s) + "'s first layer", p.heads[s].w1);
    check_no_minus_128(out, "head " + num(s) + "'s second layer", p.heads[s].w2);
    check_no_minus_128(out, "head " + num(s) + "'s output layer", p.heads[s].w3);
  }

  check_shift(out, "the piece accumulator's", p.shifts.piece, kMaxShift16);
  check_shift(out, "the embedding layer's", p.shifts.embedding, kMaxShift32);
  check_shift(out, "the relation accumulator's", p.shifts.relation, kMaxShift16);
  check_shift(out, "the placement layer's", p.shifts.placement, kMaxShift16);
  check_shift(out, "the first hidden layer's", p.shifts.hidden1, kMaxShift32);
  check_shift(out, "the second hidden layer's", p.shifts.hidden2, kMaxShift32);
  check_shift(out, "the output's", p.shifts.output, kMaxShift32);
  check_shift(out, "the role weights'", p.shifts.role, kMaxShift32);

  for (std::size_t c = 0; c < kStacksZ; ++c) {
    if (p.stack_map[c] >= kStacks) {
      out.push_back("a stack map entry out of range: count class " + num(c) + " names stack " +
                    num(std::int64_t{p.stack_map[c]}));
    }
  }

  // The piece accumulator, on every board.
  std::vector<std::int64_t> hi;
  std::vector<std::int64_t> lo;
  board_extremes(p.piece, kAcc, hi, lo);
  for (std::size_t c = 0; c < kAcc; ++c) {
    check_range(out, "a piece accumulator column, " + num(c) + ",", lo[c] + p.piece_bias[c], hi[c] + p.piece_bias[c],
                kInt16Min, kInt16Max, "16 bits");
  }

  // The material term, on the largest multiverse.
  board_extremes(p.material, kStacksZ, hi, lo);
  for (std::size_t s = 0; s < kStacksZ; ++s) {
    std::int64_t most_weight = 0;
    for (const std::int32_t w : p.role_weights[s]) most_weight = std::max(most_weight, w < 0 ? -std::int64_t{w} : std::int64_t{w});
    const std::int64_t spread = hi[s] - lo[s];
    if (most_weight == 0 || spread == 0) continue;
    if (most_weight > kInt64Max / kMaxHeadBoards / spread) {
      out.push_back("a material term that could leave 64 bits: stack " + num(s) + ", role weight " + num(most_weight) +
                    " x " + num(kMaxHeadBoards) + " boards x a spread of " + num(spread));
    }
  }

  // The relation accumulator, with 250 rows: max(0, the largest entry) and min(0, the
  // smallest), per column.
  std::array<std::int8_t, kRelationWidth> most_entry{};
  std::array<std::int8_t, kRelationWidth> least_entry{};
  for (std::size_t r = 0; r < static_cast<std::size_t>(kLiveRelationRows); ++r) {
    const std::int8_t* row = p.relation.data() + r * kRelZ;
    for (std::size_t c = 0; c < kRelZ; ++c) {
      most_entry[c] = std::max(most_entry[c], row[c]);
      least_entry[c] = std::min(least_entry[c], row[c]);
    }
  }
  if (std::any_of(least_entry.begin(), least_entry.end(), [](std::int8_t w) { return w == std::int8_t{-128}; })) {
    check_no_minus_128(out, "the relation table", p.relation);
  }
  for (std::size_t c = 0; c < kRelZ; ++c) {
    const std::int64_t bias = p.relation_bias[c];
    check_range(out, "a relation accumulator column, " + num(c) + ", with " + num(std::int64_t{kRelationBound}) + " rows,",
                bias + kRelationBound * least_entry[c], bias + kRelationBound * most_entry[c], kInt16Min, kInt16Max,
                "16 bits");
  }

  // The placement sum: one feature of each group.
  for (std::size_t c = 0; c < kPlaceZ; ++c) {
    std::int64_t most = p.placement_bias[c];
    std::int64_t least = p.placement_bias[c];
    for (std::size_t g = 0; g < kPlacementGroupOffsets.size(); ++g) {
      std::int64_t group_most = 0;
      std::int64_t group_least = 0;
      for (int f = 0; f < kPlacementGroupSizes[g]; ++f) {
        const auto row = static_cast<std::size_t>(kPlacementGroupOffsets[g] + f);
        const std::int64_t w = p.placement[row * kPlaceZ + c];
        group_most = std::max(group_most, w);
        group_least = std::min(group_least, w);
      }
      most += group_most;
      least += group_least;
    }
    check_range(out, "a placement column, " + num(c) + ",", least, most, kInt16Min, kInt16Max, "16 bits");
  }

  // The dense layers.
  const auto byte_input = [](std::size_t) { return std::int64_t{kActivationMax}; };
  check_dense(out, "the embedding layer", p.embedding, p.embedding_bias, kAcc, byte_input);
  std::array<std::int64_t, kHeadInputs> head_max{};
  for (std::size_t i = 0; i < kInputsZ; ++i) head_max[i] = head_input_max(static_cast<int>(i));
  for (std::size_t s = 0; s < kStacksZ; ++s) {
    const HeadWeights& h = p.heads[s];
    check_dense(out, "head " + num(s) + "'s first layer", h.w1, h.b1, kInputsZ,
                [&head_max](std::size_t i) { return head_max[i]; });
    check_dense(out, "head " + num(s) + "'s second layer", h.w2, h.b2, static_cast<std::size_t>(kHidden1), byte_input);
    const std::array<std::int32_t, 1> b3 = {h.b3};
    check_dense(out, "head " + num(s) + "'s output layer", h.w3, b3, static_cast<std::size_t>(kHidden2), byte_input);
  }
  return out;
}

std::vector<std::string> Net::validate() {
  std::vector<std::string> out = refusals(p_);
  validated_ = out.empty();
  return out;
}

// ==== E. The bootstrap net and the test nets ========================================

Net bootstrap_net() {
  // 8.1: pawn 100, knight 400, bishop 450, rook 350, queen 1,200, king 0; the other six
  // kinds 0. The engine's kind order: P N B R Q K U D S W C Y.
  constexpr std::array<int, t5d::kPieceKindCount> kValues = {100, 400, 450, 350, 1200, 0, 0, 0, 0, 0, 0, 0};
  // One over 1, 2, 3.5, 6.5, 12 at shift 16, rounded to nearest: 65,536 / 1, / 2,
  // 131,072 / 7 = 18,724.57, 131,072 / 13 = 10,082.46, 65,536 / 12 = 5,461.33. A quarter of
  // each for inactive boards: 16,384, 8,192, 4,681.14, 2,520.62, 1,365.33.
  constexpr std::array<std::int32_t, kStacks> kPlayed = {65536, 32768, 18725, 10082, 5461};
  constexpr std::array<std::int32_t, kStacks> kInactive = {16384, 8192, 4681, 2521, 1365};
  Net net;
  NetParams& p = net.edit();
  for (int k = 0; k < t5d::kPieceKindCount; ++k) {
    const int value = kValues[static_cast<std::size_t>(k)];
    for (const Side side : {Side::Own, Side::Enemy}) {
      const int signed_value = side == Side::Own ? value : -value;
      for (int sq = 0; sq < 64; ++sq) {
        const auto row = static_cast<std::size_t>(piece_row(static_cast<t5d::PieceKind>(k), side, sq));
        for (std::size_t s = 0; s < kStacksZ; ++s) p.material[row * kStacksZ + s] = static_cast<std::int16_t>(signed_value);
      }
    }
  }
  for (std::size_t s = 0; s < kStacksZ; ++s) {
    p.role_weights[s] = {kPlayed[s], kPlayed[s], kPlayed[s], kInactive[s]};
  }
  p.shifts.role = kBootstrapRoleShift;
  const std::vector<std::string> refused = net.validate();
  if (!refused.empty()) throw std::logic_error("net: the bootstrap net is refused: " + refused.front());
  return net;
}

namespace {

// The test nets' generator: a 64-bit linear congruential sequence, read from its top 32
// bits.
class Draws {
 public:
  explicit Draws(std::uint64_t seed) noexcept : state_(seed) {
    (void)next();
    (void)next();
  }
  std::uint32_t next() noexcept {
    state_ = state_ * 6364136223846793005ull + 1442695040888963407ull;
    return static_cast<std::uint32_t>(state_ >> 32);
  }
  // 1..most
  int magnitude(int most) noexcept { return 1 + static_cast<int>(next() % static_cast<std::uint32_t>(most)); }
  // -most..-1 or 1..most
  int either(int most) noexcept {
    const int m = magnitude(most);
    return (next() & 1U) != 0 ? m : -m;
  }

 private:
  std::uint64_t state_;
};

// A column or output of a test net: one that saturates on every input, one that dies on
// every input, or one free to do either.
enum class Fate : std::uint8_t { Saturates, Dies, Free };

Fate fate_of(std::size_t index, std::size_t saturating, std::size_t dying) {
  if (index < saturating) return Fate::Saturates;
  if (index < saturating + dying) return Fate::Dies;
  return Fate::Free;
}

int weight(Draws& d, Fate f, int most) {
  switch (f) {
    case Fate::Saturates: return d.magnitude(most);
    case Fate::Dies: return -d.magnitude(most);
    case Fate::Free: break;
  }
  return d.either(most);
}

std::int64_t bias(Draws& d, Fate f, std::int64_t forced, int free_most) {
  switch (f) {
    case Fate::Saturates: return forced;
    case Fate::Dies: return -forced;
    case Fate::Free: break;
  }
  return d.either(free_most);
}

}  // namespace

Net test_net(std::uint64_t seed) {
  Draws d(seed);
  Net net;
  NetParams& p = net.edit();
  p.shifts = kTestNetShifts;

  // Piece table: columns 0-7 saturate, 8-15 die; entries up to 120, so a board adds at
  // most 64 x 240 to a column. Forced biases 2,000: 2,000 >> 2 = 500 > 127.
  for (std::size_t r = 0; r < kRows; ++r) {
    for (std::size_t c = 0; c < kAcc; ++c) p.piece[r * kAcc + c] = static_cast<std::int16_t>(weight(d, fate_of(c, 8, 8), 120));
  }
  for (std::size_t c = 0; c < kAcc; ++c) p.piece_bias[c] = static_cast<std::int16_t>(bias(d, fate_of(c, 8, 8), 2000, 300));
  for (std::int16_t& m : p.material) m = static_cast<std::int16_t>(d.either(300));

  // Embedding: outputs 0-1 saturate, 2-3 die; forced biases 140,000 > 127 << 10.
  for (std::size_t j = 0; j < static_cast<std::size_t>(kEmbeddingWidth); ++j) {
    for (std::size_t i = 0; i < kAcc; ++i) p.embedding[j * kAcc + i] = static_cast<std::int8_t>(weight(d, fate_of(j, 2, 2), 127));
  }
  for (std::size_t j = 0; j < static_cast<std::size_t>(kEmbeddingWidth); ++j) {
    p.embedding_bias[j] = static_cast<std::int32_t>(bias(d, fate_of(j, 2, 2), 140000, 4000));
  }

  // Relation table: columns 0-3 saturate, 4-7 die; forced biases 600: 600 >> 2 = 150, and
  // 600 + 250 x 127 = 32,350 stays in 16 bits.
  for (std::size_t r = 0; r < static_cast<std::size_t>(kLiveRelationRows); ++r) {
    for (std::size_t c = 0; c < kRelZ; ++c) p.relation[r * kRelZ + c] = static_cast<std::int8_t>(weight(d, fate_of(c, 4, 4), 127));
  }
  for (std::size_t c = 0; c < kRelZ; ++c) p.relation_bias[c] = static_cast<std::int16_t>(bias(d, fate_of(c, 4, 4), 600, 300));

  // Placement: column 0 saturates, 1 dies; forced biases 300: 300 >> 1 = 150.
  for (std::size_t f = 0; f < static_cast<std::size_t>(kPlacementFeatures); ++f) {
    for (std::size_t c = 0; c < kPlaceZ; ++c) p.placement[f * kPlaceZ + c] = static_cast<std::int8_t>(weight(d, fate_of(c, 1, 1), 127));
  }
  for (std::size_t c = 0; c < kPlaceZ; ++c) p.placement_bias[c] = static_cast<std::int16_t>(bias(d, fate_of(c, 1, 1), 300, 200));

  // Heads: in each layer output 0 saturates and output 1 dies; forced biases 300,000 >
  // 127 << 11 and 40,000 > 127 << 8.
  for (HeadWeights& h : p.heads) {
    for (std::size_t j = 0; j < static_cast<std::size_t>(kHidden1); ++j) {
      for (std::size_t i = 0; i < kInputsZ; ++i) h.w1[j * kInputsZ + i] = static_cast<std::int8_t>(weight(d, fate_of(j, 1, 1), 127));
    }
    for (std::size_t j = 0; j < static_cast<std::size_t>(kHidden1); ++j) {
      h.b1[j] = static_cast<std::int32_t>(bias(d, fate_of(j, 1, 1), 300000, 20000));
    }
    for (std::size_t j = 0; j < static_cast<std::size_t>(kHidden2); ++j) {
      for (std::size_t i = 0; i < static_cast<std::size_t>(kHidden1); ++i) {
        h.w2[j * static_cast<std::size_t>(kHidden1) + i] = static_cast<std::int8_t>(weight(d, fate_of(j, 1, 1), 127));
      }
    }
    for (std::size_t j = 0; j < static_cast<std::size_t>(kHidden2); ++j) {
      h.b2[j] = static_cast<std::int32_t>(bias(d, fate_of(j, 1, 1), 40000, 4000));
    }
    for (std::int8_t& w : h.w3) w = static_cast<std::int8_t>(d.either(127));
    h.b3 = d.either(5000);
  }
  for (auto& stack : p.role_weights) {
    for (std::int32_t& w : stack) w = d.either(32768);
  }

  const std::vector<std::string> refused = net.validate();
  if (!refused.empty()) throw std::logic_error("net: test net " + std::to_string(seed) + " is refused: " + refused.front());
  return net;
}

}  // namespace fractal

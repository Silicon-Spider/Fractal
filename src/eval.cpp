// Fractal - src/eval.cpp
//
// The evaluation from scratch of include/fractal/eval.hpp (docs/SPEC.md 7, 8, 8.4): a
// turn start's inputs, from the relation facts, the feature index and the engine's state;
// the bound on relations; whether a royal of each colour is attacked; the scalar integer
// evaluation, as defined there.
//
// New code written for Fractal, from the spec's text and ordinary integer arithmetic. No
// rule: roles, placement and rows are features.hpp's, the facts relations.hpp's. No
// floating point. Every 32-bit sum here is proven in range by the net's validation
// (net.hpp), which the evaluation requires; the 16-bit accumulators wrap by an explicit
// step (wrap16), never by an implicit narrowing; a right shift of a negative value is
// C++20's, which rounds toward minus infinity.

#include "fractal/eval.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

#include "t5d/multiverse.hpp"

namespace fractal {

namespace {

using t5d::Colour;

constexpr std::size_t kAccZ = static_cast<std::size_t>(kAccumulatorWidth);
constexpr std::size_t kEmbedZ = static_cast<std::size_t>(kEmbeddingWidth);
constexpr std::size_t kRelZ = static_cast<std::size_t>(kRelationWidth);
constexpr std::size_t kPlaceZ = static_cast<std::size_t>(kPlacementWidth);
constexpr std::size_t kStacksZ = static_cast<std::size_t>(kStacks);
constexpr std::size_t kPooledZ = static_cast<std::size_t>(kPooledWidth);
constexpr std::size_t kInputsZ = static_cast<std::size_t>(kHeadInputs);

constexpr Colour colour_of(std::size_t view) noexcept { return view == 0 ? Colour::White : Colour::Black; }

// The low 16 bits of x, read as a two's-complement value (8.4, "Accumulators wrap").
constexpr std::int16_t wrap16(std::int32_t x) noexcept {
  const std::uint32_t low = static_cast<std::uint32_t>(x) & 0xFFFFU;
  const std::int32_t value = low >= 0x8000U ? static_cast<std::int32_t>(low) - 0x10000 : static_cast<std::int32_t>(low);
  return static_cast<std::int16_t>(value);
}

// A rescale (8.4, "Rescales"): a right shift, which C++20 defines as floor(x / 2^s) for a
// negative x too, so it rounds toward minus infinity. 0 <= s < the width (validated).
constexpr std::int32_t rescale(std::int32_t x, int s) noexcept { return x >> s; }
constexpr std::int64_t rescale64(std::int64_t x, int s) noexcept { return x >> s; }

std::uint8_t clip(std::int32_t x, Clip site, EvalCounters* counters) noexcept {
  const auto i = static_cast<std::size_t>(site);
  if (x < 0) {
    if (counters != nullptr) ++counters->below[i];
    return 0;
  }
  if (x > kActivationMax) {
    if (counters != nullptr) ++counters->above[i];
    return static_cast<std::uint8_t>(kActivationMax);
  }
  return static_cast<std::uint8_t>(x);
}

void require_validated(const Net& net) {
  if (!net.validated()) throw std::logic_error("evaluation: the net has not passed validation");
}

void check_rows(std::span<const std::int32_t> rows, std::int32_t limit, const char* what) {
  for (const std::int32_t r : rows) {
    if (r < 0 || r >= limit) {
      throw std::invalid_argument(std::string("evaluation: ") + what + " row " + std::to_string(r) + " out of range");
    }
  }
}

std::array<std::int16_t, kAccumulatorWidth> accumulate_pieces(const NetParams& p, std::span<const std::int32_t> rows) {
  std::array<std::int16_t, kAccumulatorWidth> acc = p.piece_bias;
  for (const std::int32_t r : rows) {
    const std::size_t base = static_cast<std::size_t>(r) * kAccZ;
    for (std::size_t c = 0; c < kAccZ; ++c) {
      acc[c] = wrap16(std::int32_t{acc[c]} + std::int32_t{p.piece[base + c]});
    }
  }
  return acc;
}

std::array<std::int16_t, kRelationWidth> accumulate_relations(const NetParams& p, std::span<const std::int32_t> on_board,
                                                              std::span<const std::int32_t> leaving) {
  std::array<std::int16_t, kRelationWidth> acc = p.relation_bias;
  for (const std::span<const std::int32_t> rows : {on_board, leaving}) {
    for (const std::int32_t r : rows) {
      const std::size_t base = static_cast<std::size_t>(r) * kRelZ;
      for (std::size_t c = 0; c < kRelZ; ++c) {
        acc[c] = wrap16(std::int32_t{acc[c]} + std::int32_t{p.relation[base + c]});
      }
    }
  }
  return acc;
}

BoardRecord record_of(const NetParams& p, std::span<const std::int32_t> rows, EvalCounters* counters) {
  BoardRecord rec;
  rec.accumulator = accumulate_pieces(p, rows);
  for (const std::int32_t r : rows) {
    const std::size_t base = static_cast<std::size_t>(r) * kStacksZ;
    for (std::size_t s = 0; s < kStacksZ; ++s) rec.material[s] += std::int32_t{p.material[base + s]};
  }
  std::array<std::uint8_t, kAccumulatorWidth> activation{};
  for (std::size_t c = 0; c < kAccZ; ++c) {
    activation[c] = clip(rescale(rec.accumulator[c], p.shifts.piece), Clip::PieceActivation, counters);
  }
  for (std::size_t j = 0; j < kEmbedZ; ++j) {
    std::int32_t sum = p.embedding_bias[j];
    const std::size_t base = j * kAccZ;
    for (std::size_t i = 0; i < kAccZ; ++i) sum += std::int32_t{p.embedding[base + i]} * std::int32_t{activation[i]};
    rec.embedding[j] = clip(rescale(sum, p.shifts.embedding), Clip::Embedding, counters);
  }
  return rec;
}

// A head board's 176 values in a view: embedding, relation part, placement part.
void head_vector(const NetParams& p, const BoardRecord& rec, const HeadView& v,
                 std::array<std::uint8_t, kBoardVectorWidth>& out, EvalCounters* counters) {
  for (std::size_t i = 0; i < kEmbedZ; ++i) out[i] = rec.embedding[i];
  const std::array<std::int16_t, kRelationWidth> rel = accumulate_relations(p, v.on_board, v.leaving);
  for (std::size_t c = 0; c < kRelZ; ++c) {
    out[kEmbedZ + c] = clip(rescale(rel[c], p.shifts.relation), Clip::Relation, counters);
  }
  for (std::size_t c = 0; c < kPlaceZ; ++c) {
    std::int32_t sum = p.placement_bias[c];
    for (const int f : v.placement) sum += std::int32_t{p.placement[static_cast<std::size_t>(f) * kPlaceZ + c]};
    out[kEmbedZ + kRelZ + c] = clip(rescale(sum, p.shifts.placement), Clip::Placement, counters);
  }
}

void check_inputs(const EvalInputs& in) {
  if (in.count_class < 0 || in.count_class >= kStacks) {
    throw std::invalid_argument("evaluation: count class " + std::to_string(in.count_class) + " out of range");
  }
  if (in.mover != Colour::White && in.mover != Colour::Black) throw std::invalid_argument("evaluation: no mover");
  if (static_cast<std::int64_t>(in.heads.size()) > kMaxHeadBoards ||
      static_cast<std::int64_t>(in.pasts.size()) > 4 * kMaxHeadBoards) {
    throw std::invalid_argument("evaluation: more boards than a multiverse can hold");
  }
  for (const HeadBoard& h : in.heads) {
    for (const HeadView& v : h.views) {
      check_rows(v.pieces, kPieceRows, "piece");
      check_rows(v.on_board, kLiveRelationRows, "relation");
      check_rows(v.leaving, kLiveRelationRows, "relation");
      if (v.on_board.size() + v.leaving.size() > static_cast<std::size_t>(kRelationBound)) {
        throw std::invalid_argument("evaluation: more relation rows than the bound of " + std::to_string(kRelationBound));
      }
      for (std::size_t g = 0; g < v.placement.size(); ++g) {
        const int f = v.placement[g];
        if (f < kPlacementGroupOffsets[g] || f >= kPlacementGroupOffsets[g] + kPlacementGroupSizes[g]) {
          throw std::invalid_argument("evaluation: placement feature " + std::to_string(f) + " is not of group " +
                                      std::to_string(g));
        }
      }
    }
  }
  for (const PastBoard& b : in.pasts) {
    if (b.role != PastRole::Near && b.role != PastRole::Far) throw std::invalid_argument("evaluation: a past board with no role");
    for (const std::vector<std::int32_t>& rows : b.pieces) check_rows(rows, kPieceRows, "piece");
  }
}

}  // namespace

// ==== A. A position's inputs ========================================================

int bound_relations(std::vector<std::int32_t>& on_board, std::vector<std::int32_t>& leaving) {
  std::sort(on_board.begin(), on_board.end());
  std::sort(leaving.begin(), leaving.end());
  const std::size_t before = on_board.size() + leaving.size();
  const auto bound = static_cast<std::size_t>(kRelationBound);
  if (on_board.size() > bound) on_board.resize(bound);
  const std::size_t room = bound - on_board.size();
  if (leaving.size() > room) leaving.resize(room);
  return static_cast<int>(before - on_board.size() - leaving.size());
}

void eval_inputs(const t5d::GameState& s, std::span<const RelationFact> facts, EvalInputs& out) {
  const t5d::Multiverse& mv = s.multiverse();
  const int height = mv.board_size().height;
  const int lowest = mv.min_timeline();
  const int count = mv.timeline_count();
  out.mover = s.to_move();
  out.active_timelines = count - static_cast<int>(s.inactive_timelines().size());
  out.count_class = count_class(out.active_timelines);
  out.heads.resize(static_cast<std::size_t>(count));
  out.pasts.clear();
  out.relation_overflow = 0;
  for (int i = 0; i < count; ++i) {
    const int p = lowest + i;
    const t5d::Timeline& t = *mv.timeline(p);
    HeadBoard& h = out.heads[static_cast<std::size_t>(i)];
    h.timeline = p;
    h.half_turn = t.last_half_turn();
    h.role = head_role(s, p);
    h.board = t.head().get();
    for (std::size_t v = 0; v < 2; ++v) {
      HeadView& hv = h.views[v];
      piece_rows(*h.board, colour_of(v), hv.pieces);
      hv.on_board.clear();
      hv.leaving.clear();
      hv.overflow = 0;
      hv.placement = placement(s, p, colour_of(v)).features();
    }
    for (int ht = t.last_half_turn() - 4; ht < t.last_half_turn(); ++ht) {
      const PastRole role = past_role(s, p, ht);
      if (role == PastRole::None) continue;
      PastBoard b;
      b.timeline = p;
      b.half_turn = ht;
      b.role = role;
      b.board = t.board_at(ht);
      for (std::size_t v = 0; v < 2; ++v) piece_rows(*b.board, colour_of(v), b.pieces[v]);
      out.pasts.push_back(std::move(b));
    }
  }
  for (const RelationFact& f : facts) {
    const int i = f.attacker_timeline - lowest;
    if (i < 0 || i >= count) {
      throw std::invalid_argument("evaluation inputs: a fact from a timeline the position lacks: " + describe(f));
    }
    const bool same_board = displacement_class(f.dl, f.dt) == Displacement::SameBoard;
    for (std::size_t v = 0; v < 2; ++v) {
      const RelationRow r = relation_row(f, colour_of(v), height);
      if (r.outcome != FactOutcome::Live) continue;
      HeadView& hv = out.heads[static_cast<std::size_t>(i)].views[v];
      (same_board ? hv.on_board : hv.leaving).push_back(r.live);
    }
  }
  for (HeadBoard& h : out.heads) {
    for (HeadView& hv : h.views) {
      hv.overflow = bound_relations(hv.on_board, hv.leaving);
      out.relation_overflow += hv.overflow;
    }
  }
  out.royal_attacked = royals_attacked(facts);
}

std::array<bool, 2> royals_attacked(std::span<const RelationFact> facts) noexcept {
  std::array<bool, 2> attacked{};
  for (const RelationFact& f : facts) {
    if (f.defence() || !f.victim.royal()) continue;
    attacked[static_cast<std::size_t>(t5d::index_of(f.victim.colour()))] = true;
  }
  return attacked;
}

void eval_inputs(const t5d::GameState& s, EvalInputs& out, InputScratch& scratch, RelationScope scope) {
  relation_facts(s, scratch.facts, scratch.relations, scope);
  eval_inputs(s, scratch.facts, out);
}

// ==== B. The evaluation =============================================================

void EvalCounters::add(const EvalCounters& other) noexcept {
  for (std::size_t i = 0; i < below.size(); ++i) {
    below[i] += other.below[i];
    above[i] += other.above[i];
  }
  pooled_capped += other.pooled_capped;
  relation_overflow += other.relation_overflow;
}

std::array<std::int16_t, kAccumulatorWidth> piece_accumulator(const Net& net, std::span<const std::int32_t> rows) {
  require_validated(net);
  check_rows(rows, kPieceRows, "piece");
  return accumulate_pieces(net.params(), rows);
}

BoardRecord board_record(const Net& net, std::span<const std::int32_t> piece_rows, EvalCounters* counters) {
  require_validated(net);
  check_rows(piece_rows, kPieceRows, "piece");
  return record_of(net.params(), piece_rows, counters);
}

std::array<std::int16_t, kRelationWidth> relation_accumulator(const Net& net, std::span<const std::int32_t> on_board,
                                                              std::span<const std::int32_t> leaving) {
  require_validated(net);
  check_rows(on_board, kLiveRelationRows, "relation");
  check_rows(leaving, kLiveRelationRows, "relation");
  return accumulate_relations(net.params(), on_board, leaving);
}

Evaluation evaluate(const Net& net, const EvalInputs& in) {
  require_validated(net);
  check_inputs(in);
  const NetParams& p = net.params();
  Evaluation e;
  e.royal_attacked = in.royal_attacked;
  e.count_class = in.count_class;
  e.stack = p.stack_map[static_cast<std::size_t>(in.count_class)];
  const auto stack = static_cast<std::size_t>(e.stack);
  const auto mover = static_cast<std::size_t>(t5d::index_of(in.mover));
  const std::size_t other = 1 - mover;

  // Pooled values per view, the sums not yet capped. Each component of a board's vector is
  // at most 127 and a multiverse holds at most kMaxHeadBoards heads and four past boards
  // for each, so no sum passes 127 x 4 x (2^21 + 2) < 2^31.
  std::array<std::array<std::int32_t, kPooledWidth>, 2> pooled{};
  std::array<std::int64_t, kHeadRoles> difference{};
  std::array<std::uint8_t, kBoardVectorWidth> vec{};
  for (const HeadBoard& h : in.heads) {
    const auto pool = static_cast<std::size_t>(pool_index(h.role));
    std::array<std::int32_t, 2> material{};
    for (std::size_t v = 0; v < 2; ++v) {
      const HeadView& hv = h.views[v];
      const BoardRecord rec = record_of(p, hv.pieces, &e.counters);
      head_vector(p, rec, hv, vec, &e.counters);
      std::array<std::int32_t, kPooledWidth>& out = pooled[v];
      const auto sum_at = static_cast<std::size_t>(pooled_sum_offset(static_cast<int>(pool)));
      const auto max_at = static_cast<std::size_t>(pooled_max_offset(static_cast<int>(pool)));
      for (std::size_t i = 0; i < vec.size(); ++i) {
        out[sum_at + i] += std::int32_t{vec[i]};
        out[max_at + i] = std::max(out[max_at + i], std::int32_t{vec[i]});
      }
      material[v] = rec.material[stack];
      e.counters.relation_overflow += static_cast<std::uint64_t>(hv.overflow);
    }
    difference[pool] += std::int64_t{material[mover]} - std::int64_t{material[other]};
  }
  for (const PastBoard& b : in.pasts) {
    const auto at = static_cast<std::size_t>(b.role == PastRole::Near ? kPastOffsetNear : kPastOffsetFar);
    for (std::size_t v = 0; v < 2; ++v) {
      const BoardRecord rec = record_of(p, b.pieces[v], &e.counters);
      for (std::size_t i = 0; i < kEmbedZ; ++i) pooled[v][at + i] += std::int32_t{rec.embedding[i]};
    }
  }
  for (std::array<std::int32_t, kPooledWidth>& view : pooled) {
    for (std::size_t i = 0; i < kPooledZ; ++i) {
      if (view[i] > kPooledSumCap) {
        ++e.counters.pooled_capped;
        view[i] = kPooledSumCap;
      }
    }
  }
  for (std::size_t i = 0; i < kPooledZ; ++i) {
    e.head_input[i] = static_cast<std::uint16_t>(pooled[mover][i]);
    e.head_input[kPooledZ + i] = static_cast<std::uint16_t>(pooled[other][i]);
  }

  // The head.
  const HeadWeights& hw = p.heads[stack];
  for (std::size_t j = 0; j < e.hidden1.size(); ++j) {
    std::int32_t sum = hw.b1[j];
    const std::size_t base = j * kInputsZ;
    for (std::size_t i = 0; i < kInputsZ; ++i) sum += std::int32_t{hw.w1[base + i]} * std::int32_t{e.head_input[i]};
    e.hidden1[j] = clip(rescale(sum, p.shifts.hidden1), Clip::Hidden1, &e.counters);
  }
  for (std::size_t j = 0; j < e.hidden2.size(); ++j) {
    std::int32_t sum = hw.b2[j];
    const std::size_t base = j * e.hidden1.size();
    for (std::size_t i = 0; i < e.hidden1.size(); ++i) sum += std::int32_t{hw.w2[base + i]} * std::int32_t{e.hidden1[i]};
    e.hidden2[j] = clip(rescale(sum, p.shifts.hidden2), Clip::Hidden2, &e.counters);
  }
  std::int32_t out = hw.b3;
  for (std::size_t i = 0; i < e.hidden2.size(); ++i) out += std::int32_t{hw.w3[i]} * std::int32_t{e.hidden2[i]};
  e.output = rescale(out, p.shifts.output);

  // The material term: half the difference, by the role weights.
  std::int64_t weighted = 0;
  for (std::size_t r = 0; r < difference.size(); ++r) weighted += std::int64_t{p.role_weights[stack][r]} * difference[r];
  e.material = rescale64(weighted, p.shifts.role + 1);

  const std::int64_t score = std::clamp<std::int64_t>(std::int64_t{e.output} + e.material, -kScoreClamp, kScoreClamp);
  e.score = static_cast<int>(score);
  return e;
}

Evaluation evaluate(const Net& net, const t5d::GameState& s, RelationScope scope) {
  require_validated(net);
  EvalInputs in;
  InputScratch scratch;
  eval_inputs(s, in, scratch, scope);
  return evaluate(net, in);
}

}  // namespace fractal

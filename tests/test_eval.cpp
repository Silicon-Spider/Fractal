// tests/test_eval.cpp - the tests of the net in memory and the evaluation from scratch
// (include/fractal/net.hpp, include/fractal/eval.hpp; spec 8, 8.1, 8.4; NM4, NM14).
//
// New code, written for Fractal. It reads the copied engine through its public headers,
// the copied test helpers (the framework, the test Rng, random pieces), the random games
// and colour swap of tests/relation_games.hpp and the hand-built positions of
// tests/eval_positions.hpp (moved there unchanged from this file); it implements no rule,
// and takes no test position or test from any other implementation.
//
//  - Bootstrap scores worked by hand from spec 8.1, the fixed-point rounding written out.
//  - A SECOND EVALUATOR, written here from spec 8's table and 8.4 and sharing no code with
//    the library: 64-bit arithmetic throughout, a 16-bit wrap only where 8.4 says the
//    accumulators wrap (once, on the whole sum), its own floor division for every shift,
//    its own pooled layout, stack classes and cut at 250, and its inputs read straight
//    from the feature index (relation_row, piece_rows, head_role, past_role, placement)
//    and the engine's state. It must equal the library's score, pooled vectors and hidden
//    layers on every position of the set, with the bootstrap net, two test nets and a test
//    net whose stacks are served by their neighbours; and the library's royal flags (spec
//    6.1 step 3), which it reads from the facts itself.
//  - A position and its colour swap score the same (NM4's second half).
//  - Every clip meets both of its bounds with the test nets; the pooled sum meets 8,191
//    with 65 head boards in one role and not with 64; every stack and role is exercised.
//  - The cut at 250, on row lists and on a real position.
//  - Validation refuses a net for each reason, each planted alone, at the exact edge.
//  - Accumulators wrap; shifts round toward minus infinity.
//  - The relation scopes (spec 8.5, NM6; arm NX4): the inputs read with attacks alone and
//    with no relations are those of the facts the test keeps of the full reading for each;
//    the second evaluator on those facts equals the library under each scope; the royal
//    flags are the full reading's with attacks alone and false with none.
//  - The pins at the end are recorded from this implementation: the full reading's with
//    three nets, and each other scope's with test net 1.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fractal/eval.hpp"
#include "fractal/features.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "eval_positions.hpp"
#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using namespace t5d;
using fractal::EvalCounters;
using fractal::EvalInputs;
using fractal::Evaluation;
using fractal::FactOutcome;
using fractal::HeadRole;
using fractal::Net;
using fractal::NetParams;
using fractal::PastRole;
using fractal::RelationFact;
using fractal::RelationRow;
using fractal_test::colour_swapped;
using fractal_test::facts_of;
using fractal_test::Fnv;
using fractal_test::games;
using fractal_test::Played;
using fractal_test::variant_named;

namespace {

constexpr std::size_t kZ1 = static_cast<std::size_t>(fractal::kHidden1);
constexpr std::size_t kInputsZ = static_cast<std::size_t>(fractal::kHeadInputs);

Colour colour_of(std::size_t v) { return v == 0 ? Colour::White : Colour::Black; }

// ---- the nets, built once ------------------------------------------------------------------

const Net& boot() {
  static const Net n = fractal::bootstrap_net();
  return n;
}
const Net& net1() {
  static const Net n = fractal::test_net(1);
  return n;
}
const Net& net2() {
  static const Net n = fractal::test_net(2);
  return n;
}
// Test net 1 with each stack served by its lower neighbour (spec 8, "Output stacks"):
// count classes 0..4 take stacks 0, 0, 1, 2, 3.
const Net& net1_mapped() {
  static const Net n = [] {
    Net x = net1();
    x.edit().stack_map = {0, 0, 1, 2, 3};
    if (!x.validate().empty()) throw std::runtime_error("the mapped test net is refused");
    return x;
  }();
  return n;
}

// ---- hand-built positions: tests/eval_positions.hpp --------------------------------------

using fractal_test::hand_built;
using fractal_test::one_timeline;
using fractal_test::queens_everywhere;
using fractal_test::start_board;
using fractal_test::start_without;
using fractal_test::three_timelines;
using fractal_test::two_timelines;
using fractal_test::with_inactive;

// ---- the second evaluator ------------------------------------------------------------------

namespace ref {

using I = std::int64_t;

// floor(x / 2^s), by division.
I floor_shift(I x, int s) {
  const I d = I{1} << s;
  I q = x / d;
  if (x % d != 0 && x < 0) --q;
  return q;
}

// x reduced to 16 bits, two's complement: the accumulators' wrap.
I wrap16(I x) {
  I m = x % 65536;
  if (m < 0) m += 65536;
  return m >= 32768 ? m - 65536 : m;
}

I byte(I x) { return x < 0 ? 0 : x > 127 ? 127 : x; }

// Spec 8's role order: mandatory, optional, opponent, inactive.
std::size_t block(HeadRole r) {
  switch (r) {
    case HeadRole::Mandatory: return 0;
    case HeadRole::Optional: return 1;
    case HeadRole::Opponent: return 2;
    case HeadRole::Inactive: return 3;
  }
  throw std::logic_error("no role");
}

struct Head {
  int timeline = 0;
  HeadRole role = HeadRole::Opponent;
  std::array<std::vector<std::int32_t>, 2> pieces;
  std::array<std::vector<std::int32_t>, 2> on;       // every live row on the board itself, uncut
  std::array<std::vector<std::int32_t>, 2> leaving;  // every live row leaving it, uncut
  std::array<std::array<int, 5>, 2> placement{};
};

struct Past {
  PastRole role = PastRole::None;
  std::array<std::vector<std::int32_t>, 2> pieces;
};

struct Inputs {
  Colour mover = Colour::White;
  int active = 0;
  std::vector<Head> heads;
  std::vector<Past> pasts;
  // By colour, White then Black: a fact whose victim is an enemy royal of that colour.
  std::array<bool, 2> royal{};
};

// Straight from the feature index and the engine's state.
Inputs read(const GameState& s, const std::vector<RelationFact>& facts) {
  Inputs in;
  const Multiverse& mv = s.multiverse();
  const int height = mv.board_size().height;
  in.mover = s.to_move();
  std::map<int, std::size_t> at;
  for (const TimelineRef& t : mv.timelines()) {
    const int p = t->position();
    if (s.active(p)) ++in.active;
    Head h;
    h.timeline = p;
    h.role = fractal::head_role(s, p);
    for (std::size_t v = 0; v < 2; ++v) {
      fractal::piece_rows(*t->head(), colour_of(v), h.pieces[v]);
      h.placement[v] = fractal::placement(s, p, colour_of(v)).features();
    }
    at[p] = in.heads.size();
    in.heads.push_back(std::move(h));
    for (int ht = t->first_half_turn(); ht <= t->last_half_turn(); ++ht) {
      const PastRole r = fractal::past_role(s, p, ht);
      if (r == PastRole::None) continue;
      Past b;
      b.role = r;
      for (std::size_t v = 0; v < 2; ++v) fractal::piece_rows(*t->board_at(ht), colour_of(v), b.pieces[v]);
      in.pasts.push_back(std::move(b));
    }
  }
  for (const RelationFact& f : facts) {
    for (std::size_t v = 0; v < 2; ++v) {
      const RelationRow r = fractal::relation_row(f, colour_of(v), height);
      if (r.outcome != FactOutcome::Live) continue;
      Head& h = in.heads[at.at(f.attacker_timeline)];
      (f.dl == 0 && f.dt == 0 ? h.on : h.leaving)[v].push_back(r.live);
    }
    // Spec 6.1 step 3: an attack (the victim the attacker's enemy) on a king or royal queen.
    if (f.victim.colour() != f.attacker.colour() && is_royal(f.victim.kind())) {
      in.royal[f.victim.colour() == Colour::White ? 0 : 1] = true;
    }
  }
  return in;
}

struct Result {
  I score = 0;
  I output = 0;
  I material = 0;
  I overflow = 0;
  I capped = 0;
  int count_class = 0;
  int stack = 0;
  std::vector<I> input;
  std::vector<I> hidden1;
  std::vector<I> hidden2;
  std::array<bool, 2> royal{};
};

std::size_t at(std::int32_t row, int width, std::size_t column) {
  return static_cast<std::size_t>(row) * static_cast<std::size_t>(width) + column;
}

// A board's embedding in a view, from its piece rows: the accumulator summed whole and
// wrapped once.
std::vector<I> embedding(const NetParams& p, const std::vector<std::int32_t>& rows) {
  std::vector<I> act(256);
  for (std::size_t c = 0; c < 256; ++c) {
    I sum = p.piece_bias[c];
    for (const std::int32_t r : rows) sum += p.piece[at(r, 256, c)];
    act[c] = byte(floor_shift(wrap16(sum), p.shifts.piece));
  }
  std::vector<I> out(32);
  for (std::size_t j = 0; j < 32; ++j) {
    I sum = p.embedding_bias[j];
    for (std::size_t i = 0; i < 256; ++i) sum += I{p.embedding[j * 256 + i]} * act[i];
    out[j] = byte(floor_shift(sum, p.shifts.embedding));
  }
  return out;
}

Result run(const NetParams& p, const Inputs& in) {
  Result res;
  res.royal = in.royal;
  const int n = in.active;
  if (n < 1) throw std::logic_error("no active timeline");
  res.count_class = n == 1 ? 0 : n == 2 ? 1 : n <= 4 ? 2 : n <= 8 ? 3 : 4;
  res.stack = p.stack_map[static_cast<std::size_t>(res.count_class)];
  const auto st = static_cast<std::size_t>(res.stack);
  const std::size_t mover = in.mover == Colour::White ? 0 : 1;
  std::array<std::vector<I>, 2> pooled = {std::vector<I>(1472, 0), std::vector<I>(1472, 0)};
  std::array<I, 4> diff{};
  for (const Head& h : in.heads) {
    const std::size_t b = block(h.role);
    std::array<I, 2> mat{};
    for (std::size_t v = 0; v < 2; ++v) {
      std::vector<I> vec = embedding(p, h.pieces[v]);
      for (const std::int32_t r : h.pieces[v]) mat[v] += p.material[at(r, 5, st)];
      std::vector<std::int32_t> on = h.on[v];
      std::vector<std::int32_t> leaving = h.leaving[v];
      std::sort(on.begin(), on.end());
      std::sort(leaving.begin(), leaving.end());
      const std::size_t take_on = std::min<std::size_t>(250, on.size());
      const std::size_t take_leaving = std::min<std::size_t>(250 - take_on, leaving.size());
      res.overflow += static_cast<I>(on.size() + leaving.size() - take_on - take_leaving);
      for (std::size_t c = 0; c < 128; ++c) {
        I sum = p.relation_bias[c];
        for (std::size_t i = 0; i < take_on; ++i) sum += p.relation[at(on[i], 128, c)];
        for (std::size_t i = 0; i < take_leaving; ++i) sum += p.relation[at(leaving[i], 128, c)];
        vec.push_back(byte(floor_shift(wrap16(sum), p.shifts.relation)));
      }
      for (std::size_t c = 0; c < 16; ++c) {
        I sum = p.placement_bias[c];
        for (const int f : h.placement[v]) sum += p.placement[static_cast<std::size_t>(f) * 16 + c];
        vec.push_back(byte(floor_shift(sum, p.shifts.placement)));
      }
      for (std::size_t i = 0; i < 176; ++i) {
        pooled[v][b * 352 + i] += vec[i];
        pooled[v][b * 352 + 176 + i] = std::max(pooled[v][b * 352 + 176 + i], vec[i]);
      }
    }
    diff[b] += mat[mover] - mat[1 - mover];
  }
  for (const Past& b : in.pasts) {
    const std::size_t off = b.role == PastRole::Near ? 1408 : 1440;
    for (std::size_t v = 0; v < 2; ++v) {
      const std::vector<I> e = embedding(p, b.pieces[v]);
      for (std::size_t i = 0; i < 32; ++i) pooled[v][off + i] += e[i];
    }
  }
  for (std::vector<I>& view : pooled) {
    for (std::size_t i = 0; i < 1472; ++i) {
      const bool is_sum = i >= 1408 || i % 352 < 176;
      if (is_sum && view[i] > 8191) {
        view[i] = 8191;
        ++res.capped;
      }
    }
  }
  res.input = pooled[mover];
  res.input.insert(res.input.end(), pooled[1 - mover].begin(), pooled[1 - mover].end());
  const fractal::HeadWeights& hw = p.heads[st];
  for (std::size_t j = 0; j < 32; ++j) {
    I sum = hw.b1[j];
    for (std::size_t i = 0; i < 2944; ++i) sum += I{hw.w1[j * 2944 + i]} * res.input[i];
    res.hidden1.push_back(byte(floor_shift(sum, p.shifts.hidden1)));
  }
  for (std::size_t j = 0; j < 32; ++j) {
    I sum = hw.b2[j];
    for (std::size_t i = 0; i < 32; ++i) sum += I{hw.w2[j * 32 + i]} * res.hidden1[i];
    res.hidden2.push_back(byte(floor_shift(sum, p.shifts.hidden2)));
  }
  I out = hw.b3;
  for (std::size_t i = 0; i < 32; ++i) out += I{hw.w3[i]} * res.hidden2[i];
  res.output = floor_shift(out, p.shifts.output);
  I weighted = 0;
  for (std::size_t r = 0; r < 4; ++r) weighted += I{p.role_weights[st][r]} * diff[r];
  res.material = floor_shift(weighted, p.shifts.role + 1);
  res.score = std::clamp<I>(res.output + res.material, -32000, 32000);
  return res;
}

}  // namespace ref

// What differs between the library's evaluation and the second evaluator's, or "".
std::string difference(const Evaluation& e, const ref::Result& r) {
  const auto pair = [](const char* what, long long a, long long b) {
    return std::string(what) + " " + std::to_string(a) + " vs " + std::to_string(b);
  };
  if (e.score != r.score) return pair("score", e.score, r.score);
  if (e.output != r.output) return pair("output", e.output, r.output);
  if (e.material != r.material) return pair("material term", e.material, r.material);
  if (e.count_class != r.count_class) return pair("count class", e.count_class, r.count_class);
  if (e.stack != r.stack) return pair("stack", e.stack, r.stack);
  for (std::size_t c = 0; c < 2; ++c) {
    if (e.royal_attacked[c] != r.royal[c]) {
      return pair(c == 0 ? "White's royal flag" : "Black's royal flag", e.royal_attacked[c], r.royal[c]);
    }
  }
  if (static_cast<ref::I>(e.counters.relation_overflow) != r.overflow) {
    return pair("relation overflow", static_cast<long long>(e.counters.relation_overflow), r.overflow);
  }
  if (static_cast<ref::I>(e.counters.pooled_capped) != r.capped) {
    return pair("pooled sums capped", static_cast<long long>(e.counters.pooled_capped), r.capped);
  }
  for (std::size_t i = 0; i < kInputsZ; ++i) {
    if (e.head_input[i] != r.input[i]) return pair(("head input " + std::to_string(i) + ":").c_str(), e.head_input[i], r.input[i]);
  }
  for (std::size_t j = 0; j < kZ1; ++j) {
    if (e.hidden1[j] != r.hidden1[j]) return pair("hidden1", e.hidden1[j], r.hidden1[j]);
    if (e.hidden2[j] != r.hidden2[j]) return pair("hidden2", e.hidden2[j], r.hidden2[j]);
  }
  return "";
}

// ---- the position set ----------------------------------------------------------------------

struct Prepared {
  std::string name;
  GameState state;
  bool random_game = false;
  bool swappable = false;  // the colour swap is exact: not under Q8's alternative
  EvalInputs inputs;
  ref::Inputs reference;
};

// Every turn start of the random games, then the hand-built positions; each with the
// library's inputs and the second evaluator's, from one reading of its facts.
const std::vector<Prepared>& position_set() {
  static const std::vector<Prepared> all = [] {
    std::vector<Prepared> out;
    const auto add = [&](std::string name, const GameState& s, bool random_game) {
      Prepared x{std::move(name), s, random_game, s.rules().turn_zero_reachable, {}, {}};
      const std::vector<RelationFact> facts = facts_of(s);
      fractal::eval_inputs(s, facts, x.inputs);
      x.reference = ref::read(s, facts);
      out.push_back(std::move(x));
    };
    for (const Played& game : games()) {
      for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
        add(game.name + ", turn start " + std::to_string(turn), game.turn_starts[turn], true);
      }
    }
    for (const auto& [name, s] : hand_built()) add(name, s, false);
    return out;
  }();
  return all;
}

const Prepared& named(std::string_view name) {
  for (const Prepared& x : position_set()) {
    if (x.name == name) return x;
  }
  throw std::runtime_error("no position " + std::string(name));
}

Evaluation eval_of(const Net& net, const GameState& s) { return fractal::evaluate(net, s); }

}  // namespace

// ==== 1. the net's shape and the stack classes ==================================================

TEST(eval_net_shapes_and_the_pooled_layout) {
  // Spec 8's table: 32 + 128 + 16 = 176 a head board; 4 roles x (sum, max) x 176 + 2 x 32 =
  // 1,472 a view; 2,944 into the head. The relation table has a row for every live row.
  CHECK_EQ(fractal::kBoardVectorWidth, 176);
  CHECK_EQ(fractal::kPooledWidth, 1472);
  CHECK_EQ(fractal::kHeadInputs, 2944);
  CHECK_EQ(fractal::kLiveRelationRows, fractal::live_row_map().live_count());
  // Roles in spec 8's order; the past sums after them.
  CHECK_EQ(fractal::pool_index(HeadRole::Mandatory), 0);
  CHECK_EQ(fractal::pool_index(HeadRole::Optional), 1);
  CHECK_EQ(fractal::pool_index(HeadRole::Opponent), 2);
  CHECK_EQ(fractal::pool_index(HeadRole::Inactive), 3);
  CHECK_EQ(fractal::pooled_sum_offset(2), 704);
  CHECK_EQ(fractal::pooled_max_offset(2), 880);
  CHECK_EQ(fractal::kPastOffsetNear, 1408);
  CHECK_EQ(fractal::kPastOffsetFar, 1440);
  // Input ranges: sums 0..8,191, maxes 0..127, in both views.
  for (const int base : {0, 1472}) {
    CHECK_EQ(fractal::head_input_max(base + 0), 8191);
    CHECK_EQ(fractal::head_input_max(base + 175), 8191);
    CHECK_EQ(fractal::head_input_max(base + 176), 127);
    CHECK_EQ(fractal::head_input_max(base + 351), 127);
    CHECK_EQ(fractal::head_input_max(base + 352), 8191);
    CHECK_EQ(fractal::head_input_max(base + 1407), 127);
    CHECK_EQ(fractal::head_input_max(base + 1408), 8191);
    CHECK_EQ(fractal::head_input_max(base + 1471), 8191);
  }
  // The size of a net in memory: piece table 2,048 x 256 x 2 and bias 512; material
  // 2,048 x 5 x 2; embedding 8,192 + 128; relation 68,304 x 128 and bias 256; placement
  // 288 + 32; five heads of 94,208 + 128 + 1,024 + 128 + 32 + 4; role weights 80; eight
  // shifts 32, the stack map 5 and the score scale 4.
  const std::size_t expected = 1048576 + 512 + 20480 + 8192 + 128 + 8742912 + 256 + 288 + 32 +
                               5 * (94208 + 128 + 1024 + 128 + 32 + 4) + 80 + 32 + 5 + 4;
  CHECK_EQ(boot().params().bytes(), expected);
  CHECK_EQ(expected, std::size_t{10299117});
}

TEST(eval_stack_classes_at_every_edge) {
  // Spec 8, "Output stacks": 1, 2, 3-4, 5-8, 9+.
  const std::array<int, 13> expected = {0, 1, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 4};
  for (int n = 1; n <= 13; ++n) {
    CHECK_EQ(std::to_string(n) + " -> " + std::to_string(fractal::count_class(n)),
             std::to_string(n) + " -> " + std::to_string(expected[static_cast<std::size_t>(n - 1)]));
  }
  CHECK_EQ(fractal::count_class(1 << 21), 4);
  CHECK_THROWS_AS(fractal::count_class(0), std::invalid_argument);
}

// ==== 2. the bootstrap net and the test nets =====================================================

TEST(eval_the_bootstrap_net_is_the_specs) {
  // 8.1: material in every stack, own positive and enemy negative, on every square; no
  // material on the unmoved rows; role weights one over 1, 2, 3.5, 6.5, 12 at shift 16 and
  // a quarter for inactive boards; everything else zero.
  const NetParams& p = boot().params();
  CHECK(boot().validated());
  const std::array<int, 12> values = {100, 400, 450, 350, 1200, 0, 0, 0, 0, 0, 0, 0};
  int material_rows = 0;
  for (int row = 0; row < fractal::kPieceRows; ++row) {
    for (std::size_t s = 0; s < 5; ++s) {
      int want = 0;
      if (row < fractal::kPieceKindRows) {
        const int v = values[static_cast<std::size_t>(row / 128)];
        want = (row / 64) % 2 == 0 ? v : -v;
      }
      if (p.material[static_cast<std::size_t>(row) * 5 + s] != want) {
        CHECK_EQ("row " + std::to_string(row) + " stack " + std::to_string(s) + " " +
                     std::to_string(p.material[static_cast<std::size_t>(row) * 5 + s]),
                 "row " + std::to_string(row) + " stack " + std::to_string(s) + " " + std::to_string(want));
      }
      if (want != 0) ++material_rows;
    }
  }
  CHECK_EQ(material_rows, 5 * 5 * 2 * 64);  // five kinds of value, two sides, 64 squares, five stacks
  // Rounded to nearest: 2^16 / n.
  const std::array<std::array<std::int32_t, 4>, 5> roles = {{{65536, 65536, 65536, 16384},
                                                             {32768, 32768, 32768, 8192},
                                                             {18725, 18725, 18725, 4681},
                                                             {10082, 10082, 10082, 2521},
                                                             {5461, 5461, 5461, 1365}}};
  CHECK(p.role_weights == roles);
  // Worked: 2 x 65,536 / 7 = 18,724.57; 2 x 65,536 / 13 = 10,082.46; 65,536 / 12 =
  // 5,461.33; their quarters 4,681.14, 2,520.62, 1,365.33.
  for (std::size_t s = 0; s < 5; ++s) {
    const std::array<std::int64_t, 5> twice_n = {2, 4, 7, 13, 24};
    const std::int64_t played = (2 * 2 * 65536 + twice_n[s]) / (2 * twice_n[s]);
    const std::int64_t inactive = (2 * 2 * 65536 + 4 * twice_n[s]) / (8 * twice_n[s]);
    CHECK_EQ(std::int64_t{roles[s][0]}, played);
    CHECK_EQ(std::int64_t{roles[s][3]}, inactive);
  }
  CHECK_EQ(p.shifts.role, 16);
  NetParams zero;
  zero.material = p.material;
  zero.role_weights = p.role_weights;
  zero.shifts.role = 16;
  CHECK(zero == p);  // nothing else is set
}

TEST(eval_test_nets_are_seeded_full_and_valid) {
  // NM14: every weight and bias non-zero; the test nets pass validation; two seeds give
  // different nets and one seed the same net (the weights' hash, recorded below, holds it
  // across platforms).
  for (const Net* n : {&net1(), &net2()}) {
    const NetParams& p = n->params();
    CHECK(n->validated());
    CHECK(fractal::refusals(p).empty());
    std::size_t zeros = 0;
    const auto count = [&](const auto& table) {
      for (const auto w : table) zeros += w == 0 ? std::size_t{1} : std::size_t{0};
    };
    count(p.piece);
    count(p.piece_bias);
    count(p.material);
    count(p.embedding);
    count(p.embedding_bias);
    count(p.relation);
    count(p.relation_bias);
    count(p.placement);
    count(p.placement_bias);
    for (const fractal::HeadWeights& h : p.heads) {
      count(h.w1);
      count(h.b1);
      count(h.w2);
      count(h.b2);
      count(h.w3);
      zeros += h.b3 == 0 ? std::size_t{1} : std::size_t{0};
    }
    for (const auto& s : p.role_weights) count(s);
    CHECK_EQ(zeros, std::size_t{0});
    CHECK(p.shifts == fractal::kTestNetShifts);
    CHECK(p.stack_map == (std::array<std::uint8_t, 5>{0, 1, 2, 3, 4}));
  }
  CHECK(!(net1().params() == net2().params()));
  std::size_t differing = 0;
  for (std::size_t i = 0; i < net1().params().relation.size(); ++i) {
    differing += net1().params().relation[i] != net2().params().relation[i] ? std::size_t{1} : std::size_t{0};
  }
  CHECK(differing > net1().params().relation.size() / 2);
  CHECK(fractal::test_net(1).params() == net1().params());
  // The weights' hash: FNV-1a over every table's values in the order of NetParams.
  // RECORDED FROM THIS IMPLEMENTATION (3 December 2026).
  const auto hash = [](const NetParams& p) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    const auto feed = [&](std::int64_t v) {
      h ^= static_cast<std::uint64_t>(v);
      h *= 0x100000001B3ull;
    };
    const auto table = [&](const auto& t) {
      for (const auto w : t) feed(w);
    };
    table(p.piece);
    table(p.piece_bias);
    table(p.material);
    table(p.embedding);
    table(p.embedding_bias);
    table(p.relation);
    table(p.relation_bias);
    table(p.placement);
    table(p.placement_bias);
    for (const fractal::HeadWeights& hw : p.heads) {
      table(hw.w1);
      table(hw.b1);
      table(hw.w2);
      table(hw.b2);
      table(hw.w3);
      feed(hw.b3);
    }
    for (const auto& s : p.role_weights) table(s);
    return h;
  };
  CHECK_EQ(hash(net1().params()), std::uint64_t{7882328414071769724ull});
  CHECK_EQ(hash(net2().params()), std::uint64_t{512682712344256648ull});
}

// ==== 3. bootstrap scores worked by hand ========================================================

TEST(eval_bootstrap_scores_worked_by_hand) {
  // Spec 8.1 with 8's material term: term = (sum over roles of role weight x D) >> (16 + 1),
  // D = the sum over the role's boards of (mover's view's material - the other's), which is
  // twice the mover's material lead on each board. The head's output is 0: every other
  // weight and bias is zero.
  //
  // (a) Standard's start: equal material, 0; and after 1. e4, Black to move, 0.
  CHECK_EQ(eval_of(boot(), variant_start(variant_named("Standard"))).score, 0);
  CHECK_EQ(eval_of(boot(), fractal_test::standard_after({{"e2", "e4"}})).score, 0);
  CHECK_EQ(eval_of(boot(), variant_start(variant_named("Standard - Two Timelines"))).score, 0);

  // (b) One timeline, Black's queen gone: White leads by 1,200. White to move: D = 2,400,
  // 65,536 x 2,400 = 157,286,400, >> 17 = 1,200 exactly. The same board with Black to move:
  // D = -2,400, -157,286,400 >> 17 = -1,200.
  const BoardRef queen_up = start_without({"d8"});
  const Evaluation white = eval_of(boot(), one_timeline(queen_up, Colour::White));
  CHECK_EQ(white.score, 1200);
  CHECK_EQ(white.output, 0);
  CHECK_EQ(white.material, 1200);
  CHECK_EQ(white.stack, 0);
  CHECK_EQ(eval_of(boot(), one_timeline(queen_up, Colour::Black)).score, -1200);

  // (c) Two timelines (two_timelines above): 2 active, stack 1, role weights 32,768 for
  // mandatory and opponent boards. Timeline 0 (mandatory): White is a rook down, D = -700.
  // +1 (opponent's): White is a queen and a pawn up, D = 2,600. 32,768 x (-700 + 2,600) =
  // 62,259,200, >> 17 = 475 exactly: the mean lead per board, (-350 + 1,300) / 2. A half is
  // exact in fixed point, so nothing rounds.
  const Evaluation two = eval_of(boot(), two_timelines());
  CHECK_EQ(two.count_class, 1);
  CHECK_EQ(two.score, 475);

  // (d) Three timelines (stack 2, role weight 18,725, one over 3.5): Black's h7 pawn gone
  // from timeline 0. White to move: D = 200, 18,725 x 200 = 3,745,000, >> 17 =
  // floor(28.57) = 28 (100 / 3.5 = 28.57). Black to move: D = -200, -3,745,000 >> 17 =
  // floor(-28.57) = -29: the shift rounds toward minus infinity, so the two sides' scores
  // are not each other's negatives here.
  const Evaluation three_white = eval_of(boot(), three_timelines(Colour::White));
  CHECK_EQ(three_white.count_class, 2);
  CHECK_EQ(three_white.score, 28);
  CHECK_EQ(eval_of(boot(), three_timelines(Colour::Black)).score, -29);

  // (e) An inactive board counts a quarter: timelines 0, +1 and +2, all White's to move,
  // +2 inactive (with_inactive above); 2 active, stack 1. Only +2 differs: White is a knight
  // up there, D = 800. Inactive weight 8,192: 8,192 x 800 = 6,553,600, >> 17 = 50, a
  // quarter of the 200 that a played board would give (32,768 x 800 >> 17).
  const GameState inactive = with_inactive();
  REQUIRE(inactive.inactive_timelines() == std::vector<int>({2}));
  REQUIRE(fractal::head_role(inactive, 2) == HeadRole::Inactive);
  const Evaluation quarter = eval_of(boot(), inactive);
  CHECK_EQ(quarter.count_class, 1);
  CHECK_EQ(quarter.score, 50);
}

// ==== 4. the second evaluator ===================================================================

TEST(eval_equals_a_second_evaluator_on_every_position) {
  // Every position of the set, with the bootstrap net, test nets 1 and 2, and test net 1
  // with its stacks mapped to their neighbours: the same score, output, material term,
  // stack, overflow, capped sums, 2,944 head inputs and hidden layers.
  std::size_t compared = 0;
  std::set<int> stacks_mapped;
  std::array<std::size_t, 2> royal_flags{};
  for (const Net* n : {&boot(), &net1(), &net2(), &net1_mapped()}) {
    for (const Prepared& x : position_set()) {
      const Evaluation e = fractal::evaluate(*n, x.inputs);
      const ref::Result r = ref::run(n->params(), x.reference);
      const std::string what = difference(e, r);
      if (!what.empty()) t5d_test::record_failure(__FILE__, __LINE__, x.name + ": " + what);
      if (n == &net1_mapped()) stacks_mapped.insert(e.count_class * 10 + e.stack);
      for (std::size_t c = 0; c < 2; ++c) royal_flags[c] += e.royal_attacked[c] ? std::size_t{1} : std::size_t{0};
      ++compared;
    }
  }
  CHECK(compared > 3000);
  // Both royal flags are met set (and, every position having been compared, met clear).
  CHECK(royal_flags[0] > 100);
  CHECK(royal_flags[1] > 100);
  CHECK(royal_flags[0] < compared);
  CHECK(royal_flags[1] < compared);
  // The mapping served every class: (class, stack) = (0,0) (1,0) (2,1) (3,2) (4,3).
  CHECK(stacks_mapped == (std::set<int>{0, 10, 21, 32, 43}));
}

TEST(eval_inputs_list_every_board_and_split_the_relations) {
  // The library's inputs, against the feature index: every head in ascending timeline
  // order with the engine's role and placement and the piece rows of each view; every past
  // board with a role; each view's live relation rows, every one, on the board itself or
  // leaving it by its displacement class, ascending, none cut on the random games.
  std::size_t relations = 0;
  for (const Prepared& x : position_set()) {
    const EvalInputs& in = x.inputs;
    const ref::Inputs& r = x.reference;
    if (in.heads.size() != r.heads.size() || in.pasts.size() != r.pasts.size() || in.mover != r.mover ||
        in.active_timelines != r.active) {
      t5d_test::record_failure(__FILE__, __LINE__, x.name + ": boards, mover or active count differ");
      continue;
    }
    for (std::size_t i = 0; i < in.heads.size(); ++i) {
      const fractal::HeadBoard& h = in.heads[i];
      const ref::Head& g = r.heads[i];
      bool same = h.timeline == g.timeline && h.role == g.role;
      if (i > 0) same = same && h.timeline == in.heads[i - 1].timeline + 1;
      for (std::size_t v = 0; v < 2; ++v) {
        std::vector<std::int32_t> on = g.on[v];
        std::vector<std::int32_t> leaving = g.leaving[v];
        std::sort(on.begin(), on.end());
        std::sort(leaving.begin(), leaving.end());
        const std::size_t all = on.size() + leaving.size();
        const std::size_t kept = h.views[v].on_board.size() + h.views[v].leaving.size();
        same = same && h.views[v].pieces == g.pieces[v] && h.views[v].placement == g.placement[v];
        same = same && kept + static_cast<std::size_t>(h.views[v].overflow) == all;
        if (all <= 250) same = same && h.views[v].on_board == on && h.views[v].leaving == leaving;
        for (const std::int32_t row : h.views[v].on_board) {
          same = same && fractal::live_row_map().full_row(row) % fractal::kRelationSlots < 64;
        }
        for (const std::int32_t row : h.views[v].leaving) {
          same = same && fractal::live_row_map().full_row(row) % fractal::kRelationSlots >= 64;
        }
        if (x.random_game) same = same && h.views[v].overflow == 0;
        relations += kept;
      }
      if (!same) t5d_test::record_failure(__FILE__, __LINE__, x.name + ": head " + std::to_string(h.timeline) + " differs");
    }
    for (std::size_t i = 0; i < in.pasts.size(); ++i) {
      if (in.pasts[i].role != r.pasts[i].role || in.pasts[i].pieces != r.pasts[i].pieces) {
        t5d_test::record_failure(__FILE__, __LINE__, x.name + ": past board " + std::to_string(i) + " differs");
      }
    }
  }
  CHECK(relations > 250000);
  // The overload that reads the facts itself gives the same inputs, reusing its scratch
  // and output from position to position.
  fractal::InputScratch scratch;
  EvalInputs again;
  for (std::size_t k = 0; k < position_set().size(); k += 37) {
    const Prepared& x = position_set()[k];
    fractal::eval_inputs(x.state, again, scratch);
    bool same = again.heads.size() == x.inputs.heads.size() && again.pasts.size() == x.inputs.pasts.size() &&
                again.relation_overflow == x.inputs.relation_overflow && again.count_class == x.inputs.count_class;
    for (std::size_t i = 0; same && i < again.heads.size(); ++i) {
      for (std::size_t v = 0; v < 2; ++v) {
        const fractal::HeadView& a = again.heads[i].views[v];
        const fractal::HeadView& b = x.inputs.heads[i].views[v];
        same = same && a.pieces == b.pieces && a.on_board == b.on_board && a.leaving == b.leaving &&
               a.placement == b.placement && a.overflow == b.overflow;
      }
    }
    if (!same) t5d_test::record_failure(__FILE__, __LINE__, x.name + ": the two readings differ");
  }
}

// ==== 5. the colour swap ========================================================================

TEST(eval_a_position_and_its_colour_swap_score_the_same) {
  // NM4's second half: the swap exchanges the colours, mirrors the ranks, negates the
  // timelines and moves every board one half-turn on; the score is from the mover's side,
  // so the two score the same. Every hand-built position and every random turn start
  // (but those under Q8's alternative, which reads absolute turns), with every net; the
  // head's input is the same too.
  std::size_t compared = 0;
  std::size_t nonzero = 0;
  for (const Prepared& x : position_set()) {
    if (!x.swappable) continue;
    const GameState swapped = colour_swapped(x.state);
    EvalInputs in;
    fractal::eval_inputs(swapped, facts_of(swapped), in);
    for (const Net* n : {&boot(), &net1(), &net2()}) {
      const Evaluation a = fractal::evaluate(*n, x.inputs);
      const Evaluation b = fractal::evaluate(*n, in);
      if (a.score != b.score || a.head_input != b.head_input || a.material != b.material ||
          a.counters.relation_overflow != b.counters.relation_overflow) {
        t5d_test::record_failure(__FILE__, __LINE__,
                                 x.name + ": the swap scores " + std::to_string(b.score) + ", not " +
                                     std::to_string(a.score));
      }
      nonzero += a.score != 0 ? std::size_t{1} : std::size_t{0};
      ++compared;
    }
  }
  CHECK(compared > 2000);
  CHECK(nonzero > 1000);
}

TEST(eval_the_hand_built_pairs_swap_exactly) {
  // The hand-built positions one by one, with their scores: the swap of the bootstrap's
  // worked positions keeps each worked score; the swap of the 64 queens overflows as they
  // do.
  const GameState three = three_timelines(Colour::White);
  CHECK_EQ(eval_of(boot(), colour_swapped(three)).score, 28);
  CHECK_EQ(eval_of(boot(), colour_swapped(two_timelines())).score, 475);
  CHECK_EQ(eval_of(boot(), colour_swapped(with_inactive())).score, 50);
  const GameState queens = queens_everywhere();
  const Evaluation a = eval_of(net1(), queens);
  const Evaluation b = eval_of(net1(), colour_swapped(queens));
  CHECK_EQ(a.counters.relation_overflow, std::uint64_t{340});
  CHECK_EQ(b.counters.relation_overflow, std::uint64_t{340});
  CHECK_EQ(a.score, b.score);
  for (const auto& [name, s] : hand_built()) {
    for (const Net* n : {&net1(), &net2()}) {
      CHECK_EQ(name + " " + std::to_string(eval_of(*n, s).score), name + " " + std::to_string(eval_of(*n, colour_swapped(s)).score));
    }
  }
}

// ==== 6. clips, pooled sums, stacks and roles ====================================================

TEST(eval_test_nets_meet_every_clip_bound_on_ordinary_positions) {
  // NM14: over the random games' turn starts alone, each clip - piece activation,
  // embedding, relation part, placement part, both hidden layers - is met below 0 and
  // above 127 by both test nets; their outputs vary.
  for (const Net* n : {&net1(), &net2()}) {
    EvalCounters total;
    std::set<std::int32_t> outputs;
    for (const Prepared& x : position_set()) {
      if (!x.random_game) continue;
      const Evaluation e = fractal::evaluate(*n, x.inputs);
      total.add(e.counters);
      outputs.insert(e.output);
    }
    const char* names[] = {"piece activation", "embedding", "relation", "placement", "hidden1", "hidden2"};
    for (std::size_t i = 0; i < static_cast<std::size_t>(fractal::kClips); ++i) {
      CHECK_EQ(std::string(names[i]) + (total.below[i] > 0 ? " met below" : " never below"),
               std::string(names[i]) + " met below");
      CHECK_EQ(std::string(names[i]) + (total.above[i] > 0 ? " met above" : " never above"),
               std::string(names[i]) + " met above");
    }
    CHECK(outputs.size() > 200);
  }
}

TEST(eval_every_stack_and_role_is_exercised) {
  // The position set covers every count class, both sides of every edge (1 | 2 | 3, 4 | 5,
  // 8 | 9), every head role and both past roles.
  std::set<int> counts;
  std::set<int> classes;
  std::set<int> roles;
  std::set<int> past;
  for (const Prepared& x : position_set()) {
    counts.insert(x.inputs.active_timelines);
    classes.insert(x.inputs.count_class);
    for (const fractal::HeadBoard& h : x.inputs.heads) roles.insert(static_cast<int>(h.role));
    for (const fractal::PastBoard& b : x.inputs.pasts) past.insert(static_cast<int>(b.role));
  }
  for (const int n : {1, 2, 3, 4, 5, 8, 9, 64, 65}) CHECK_EQ(std::to_string(n) + (counts.count(n) ? " present" : " absent"), std::to_string(n) + " present");
  CHECK_EQ(classes.size(), std::size_t{5});
  CHECK_EQ(roles.size(), std::size_t{4});
  CHECK_EQ(past.size(), std::size_t{2});
  // Within the random games themselves: every head role, and every active-timeline count
  // from 1 to 15 (as recorded), so both sides of every edge.
  std::set<int> game_roles;
  std::set<int> game_counts;
  for (const Prepared& x : position_set()) {
    if (!x.random_game) continue;
    game_counts.insert(x.inputs.active_timelines);
    for (const fractal::HeadBoard& h : x.inputs.heads) game_roles.insert(static_cast<int>(h.role));
  }
  std::string seen;
  for (const int n : game_counts) seen += " " + std::to_string(n);
  CHECK_EQ(seen, std::string(" 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15"));
  CHECK_EQ(game_roles.size(), std::size_t{4});
}

TEST(eval_a_pooled_sum_meets_8191_with_65_boards_in_one_role) {
  // 8.4, "Pooled values": a role's sum is capped at 8,191, 64 boards at full activation
  // (64 x 127 = 8,128). On 64 single-board timelines, all mandatory, no sum can reach the
  // cap; on 65 (65 x 127 = 8,255) a component that is 127 on every board is capped. Every
  // board holds the same two kings, so the embeddings are equal and a role's embedding max
  // is each board's; relations and placement differ from timeline to timeline. Test net
  // 1's saturating columns (embedding 0-1, relation 0-3, placement 0) are 127 on every
  // board: seven components a view at least.
  const std::size_t sum = static_cast<std::size_t>(fractal::pooled_sum_offset(0));
  const std::size_t max = static_cast<std::size_t>(fractal::pooled_max_offset(0));
  const std::array<std::size_t, 7> saturating = {0, 1, 32, 33, 34, 35, 160};
  for (const int count : {64, 65}) {
    const Prepared& x = named(std::to_string(count) + " mandatory boards");
    REQUIRE_EQ(x.inputs.heads.size(), static_cast<std::size_t>(count));
    REQUIRE(x.inputs.pasts.empty());
    for (const fractal::HeadBoard& h : x.inputs.heads) REQUIRE(h.role == HeadRole::Mandatory);
    const Evaluation e = fractal::evaluate(net1(), x.inputs);
    for (std::size_t view = 0; view < 2; ++view) {
      const std::size_t base = view * static_cast<std::size_t>(fractal::kPooledWidth);
      for (std::size_t i = 0; i < 32; ++i) {
        const int each = e.head_input[base + max + i];
        const int capped = each * count > 8191 ? 8191 : each * count;
        CHECK_EQ(static_cast<int>(e.head_input[base + sum + i]), capped);
      }
      for (const std::size_t i : saturating) {
        CHECK_EQ(static_cast<int>(e.head_input[base + max + i]), 127);
        CHECK_EQ(static_cast<int>(e.head_input[base + sum + i]), count == 64 ? 8128 : 8191);
      }
      for (std::size_t i = 0; i < 176; ++i) CHECK(e.head_input[base + sum + i] <= 8191);
    }
    if (count == 64) {
      CHECK_EQ(e.counters.pooled_capped, std::uint64_t{0});
    } else {
      CHECK(e.counters.pooled_capped >= 14);
    }
    CHECK_EQ(difference(e, ref::run(net1().params(), x.reference)), std::string());
  }
}

// ==== 7. the bound on relations ==================================================================

TEST(eval_the_cut_at_250_on_row_lists) {
  // Rows on the board itself first, ascending, up to 250; then rows leaving it, ascending,
  // up to what is left; repeats kept.
  const auto descending = [](int n, int top) {
    std::vector<std::int32_t> v;
    for (int i = 0; i < n; ++i) v.push_back(top - i);
    return v;
  };
  // On the board alone over 250: 300 rows (5,000 down to 4,701), 10 leaving rows numbered
  // below all of them: the 250 lowest on-board rows, no leaving row, 60 cut.
  {
    std::vector<std::int32_t> on = descending(300, 5000);
    std::vector<std::int32_t> leaving = descending(10, 9);
    CHECK_EQ(fractal::bound_relations(on, leaving), 60);
    CHECK_EQ(on.size(), std::size_t{250});
    CHECK_EQ(on.front(), 4701);
    CHECK_EQ(on.back(), 4950);
    CHECK(leaving.empty());
  }
  // Together over 250: 200 on the board (rows 1,000 down to 801) and 80 leaving (rows 79
  // down to 0, below every on-board row): every on-board row, the 50 lowest leaving rows
  // 0..49, 30 cut.
  {
    std::vector<std::int32_t> on = descending(200, 1000);
    std::vector<std::int32_t> leaving = descending(80, 79);
    CHECK_EQ(fractal::bound_relations(on, leaving), 30);
    CHECK_EQ(on.size(), std::size_t{200});
    CHECK_EQ(on.front(), 801);
    CHECK_EQ(leaving.size(), std::size_t{50});
    CHECK_EQ(leaving.front(), 0);
    CHECK_EQ(leaving.back(), 49);
  }
  // Exactly 250, 120 and 130: nothing cut.
  {
    std::vector<std::int32_t> on = descending(120, 500);
    std::vector<std::int32_t> leaving = descending(130, 900);
    CHECK_EQ(fractal::bound_relations(on, leaving), 0);
    CHECK_EQ(on.size() + leaving.size(), std::size_t{250});
    CHECK(std::is_sorted(on.begin(), on.end()));
    CHECK(std::is_sorted(leaving.begin(), leaving.end()));
  }
  // Repeats count: 251 copies of one row on the board, one cut.
  {
    std::vector<std::int32_t> on(251, 7);
    std::vector<std::int32_t> leaving = {3};
    CHECK_EQ(fractal::bound_relations(on, leaving), 2);
    CHECK_EQ(on.size(), std::size_t{250});
    CHECK(leaving.empty());
  }
  // Leaving rows alone: 260, the 250 lowest kept.
  {
    std::vector<std::int32_t> on;
    std::vector<std::int32_t> leaving = descending(260, 300);
    CHECK_EQ(fractal::bound_relations(on, leaving), 10);
    CHECK_EQ(leaving.front(), 41);
    CHECK_EQ(leaving.back(), 290);
  }
}

TEST(eval_the_cut_at_250_on_a_real_position) {
  // Sixty-four white queens, White to move, one timeline: every queen defends each queen
  // next to it, a rank, file or diagonal away. Neighbouring pairs on 8x8: 2 x 56 along
  // ranks and files and 2 x 49 along diagonals, 210, so 420 defences, all on the board, all
  // live in both views (own onto own in White's, enemy onto enemy in Black's). Each view
  // keeps 250 and cuts 170. Its colour swap cuts the same rows (above, and in the swap case).
  const Prepared& x = named("64 queens");
  REQUIRE_EQ(x.inputs.heads.size(), std::size_t{1});
  for (std::size_t v = 0; v < 2; ++v) {
    const fractal::HeadView& hv = x.inputs.heads[0].views[v];
    CHECK_EQ(hv.on_board.size(), std::size_t{250});
    CHECK(hv.leaving.empty());
    CHECK_EQ(hv.overflow, 170);
    CHECK_EQ(x.reference.heads[0].on[v].size(), std::size_t{420});
    // The kept rows are the 250 lowest of the 420.
    std::vector<std::int32_t> all = x.reference.heads[0].on[v];
    std::sort(all.begin(), all.end());
    all.resize(250);
    CHECK(hv.on_board == all);
  }
  CHECK_EQ(x.inputs.relation_overflow, std::int64_t{340});
  const GameState swapped = colour_swapped(x.state);
  EvalInputs in;
  fractal::eval_inputs(swapped, facts_of(swapped), in);
  for (std::size_t v = 0; v < 2; ++v) {
    CHECK(in.heads[0].views[1 - v].on_board == x.inputs.heads[0].views[v].on_board);
    CHECK_EQ(in.heads[0].views[1 - v].overflow, 170);
  }

  // Two timelines of 32 queens (ranks 1 to 4), neighbouring pairs on each board: along
  // ranks 7 x 4 = 28, along files 8 x 3 = 24, along diagonals 2 x 7 x 3 = 42,
  // 94 pairs, 188 defences on the board itself, all kept; the rows leaving it fill what is
  // left of 250, the 62 lowest, and the rest are cut. The swap (timeline +1 becomes -1, the
  // views exchange) keeps and cuts the same rows.
  const Prepared& y = named("32 queens on each of two timelines");
  REQUIRE_EQ(y.inputs.heads.size(), std::size_t{2});
  const GameState swapped_y = colour_swapped(y.state);
  EvalInputs in_y;
  fractal::eval_inputs(swapped_y, facts_of(swapped_y), in_y);
  for (std::size_t h = 0; h < 2; ++h) {
    for (std::size_t v = 0; v < 2; ++v) {
      const fractal::HeadView& hv = y.inputs.heads[h].views[v];
      CHECK_EQ(hv.on_board.size(), std::size_t{188});
      CHECK_EQ(hv.leaving.size(), std::size_t{62});
      CHECK(hv.overflow > 0);
      std::vector<std::int32_t> leaving = y.reference.heads[h].leaving[v];
      CHECK_EQ(leaving.size(), std::size_t{62} + static_cast<std::size_t>(hv.overflow));
      std::sort(leaving.begin(), leaving.end());
      leaving.resize(62);
      CHECK(hv.leaving == leaving);
      const fractal::HeadView& sw = in_y.heads[1 - h].views[1 - v];
      CHECK(sw.on_board == hv.on_board);
      CHECK(sw.leaving == hv.leaving);
      CHECK_EQ(sw.overflow, hv.overflow);
    }
  }
}

// ==== 8. validation ==============================================================================

TEST(eval_validation_refuses_each_reason_planted_alone) {
  // A zero net passes. Each plant below, alone on it, gives exactly one reason, naming
  // what failed; each bound is planted at its exact edge, where the net still passes, and
  // one past it, on each side.
  NetParams p;
  CHECK(fractal::refusals(p).empty());
  const auto refused_for = [&](const std::string& what, const std::string& tag) {
    const std::vector<std::string> r = fractal::refusals(p);
    const bool one = r.size() == 1 && r.front().find(tag) != std::string::npos;
    CHECK_EQ(what + (one ? " refused for " + tag : " gives " + std::to_string(r.size()) + " reasons" +
                                                       (r.empty() ? std::string() : ": " + r.front())),
             what + " refused for " + tag);
  };
  const auto passes = [&](const std::string& what) {
    const std::vector<std::string> r = fractal::refusals(p);
    CHECK_EQ(what + (r.empty() ? " passes" : ": " + r.front()), what + " passes");
  };

  // -128 in each 8-bit table.
  const auto plant_byte = [&](const std::string& what, std::int8_t& w) {
    w = std::int8_t{-127};
    passes(what + " at -127");
    w = std::int8_t{-128};
    refused_for(what + " at -128", "an 8-bit weight of -128");
    w = 0;
  };
  plant_byte("embedding", p.embedding[100]);
  plant_byte("relation", p.relation[68303 * 128 + 127]);
  plant_byte("placement", p.placement[17 * 16 + 15]);
  plant_byte("head 4 first layer", p.heads[4].w1[31 * 2944 + 2943]);
  plant_byte("head 0 second layer", p.heads[0].w2[5]);
  plant_byte("head 2 output", p.heads[2].w3[31]);

  // Each shift at its largest, one past it, and -1.
  const auto plant_shift = [&](const std::string& what, int& s, int most) {
    s = most;
    passes(what + " at " + std::to_string(most));
    s = most + 1;
    refused_for(what + " past its range", "a shift out of range");
    s = -1;
    refused_for(what + " at -1", "a shift out of range");
    s = 0;
  };
  plant_shift("piece shift", p.shifts.piece, 15);
  plant_shift("embedding shift", p.shifts.embedding, 31);
  plant_shift("relation shift", p.shifts.relation, 15);
  plant_shift("placement shift", p.shifts.placement, 15);
  plant_shift("hidden1 shift", p.shifts.hidden1, 31);
  plant_shift("hidden2 shift", p.shifts.hidden2, 31);
  plant_shift("output shift", p.shifts.output, 31);
  plant_shift("role shift", p.shifts.role, 31);

  // The stack map.
  p.stack_map[3] = 4;
  passes("stack map naming stack 4");
  p.stack_map[3] = 5;
  refused_for("stack map naming stack 5", "a stack map entry out of range");
  p.stack_map[3] = 3;

  // The score scale, and a table of the wrong size.
  p.score_scale = 401;
  refused_for("a score scale of 401", "a score scale");
  p.score_scale = 400;
  p.relation.resize(p.relation.size() - 128);
  refused_for("a relation table a row short", "a table of the wrong size");
  p.relation.resize(p.relation.size() + 128);

  // The piece accumulator, both signs. Column 5: own pawns +100 on every square and their
  // unmoved rows +50, so a square adds at most 150 and the board 64 x 150 = 9,600; own
  // knights +100 everywhere too, which a square holding one piece does not add twice.
  // 32,767 - 9,600 = 23,167.
  const auto row = [](PieceKind k, fractal::Side side, int sq) { return static_cast<std::size_t>(fractal::piece_row(k, side, sq)); };
  const auto unmoved = [](PieceKind k, fractal::Side side, int sq) { return static_cast<std::size_t>(fractal::unmoved_row(k, side, sq)); };
  for (int sq = 0; sq < 64; ++sq) {
    p.piece[row(PieceKind::Pawn, fractal::Side::Own, sq) * 256 + 5] = 100;
    p.piece[unmoved(PieceKind::Pawn, fractal::Side::Own, sq) * 256 + 5] = 50;
    p.piece[row(PieceKind::Knight, fractal::Side::Own, sq) * 256 + 5] = 100;
  }
  p.piece_bias[5] = 23167;
  passes("piece column 5 reaching 32,767");
  p.piece_bias[5] = 23168;
  refused_for("piece column 5 reaching 32,768", "a piece accumulator column");
  p.piece_bias[5] = 0;
  // Column 6: enemy rooks -200 and their unmoved rows -56, so -256 a square, -16,384 a
  // board; an unmoved flag that adds +56 on enemy kings does not offset it.
  for (int sq = 0; sq < 64; ++sq) {
    p.piece[row(PieceKind::Rook, fractal::Side::Enemy, sq) * 256 + 6] = -200;
    p.piece[unmoved(PieceKind::Rook, fractal::Side::Enemy, sq) * 256 + 6] = -56;
    p.piece[unmoved(PieceKind::King, fractal::Side::Enemy, sq) * 256 + 6] = 56;
  }
  p.piece_bias[6] = -16384;
  passes("piece column 6 reaching -32,768");
  p.piece_bias[6] = -16385;
  refused_for("piece column 6 reaching -32,769", "a piece accumulator column");
  p.piece_bias[6] = 0;

  // The relation accumulator with 250 rows, any rows, repeats allowed. Column 9: one entry
  // of 127, bias 1,017: 1,017 + 250 x 127 = 32,767. Column 10: one of -127, bias -1,018.
  p.relation[40000 * 128 + 9] = 127;
  p.relation_bias[9] = 1017;
  passes("relation column 9 reaching 32,767");
  p.relation_bias[9] = 1018;
  refused_for("relation column 9 reaching 32,768", "a relation accumulator column");
  p.relation_bias[9] = 0;
  p.relation[123 * 128 + 10] = -127;
  p.relation_bias[10] = -1018;
  passes("relation column 10 reaching -32,768");
  p.relation_bias[10] = -1019;
  refused_for("relation column 10 reaching -32,769", "a relation accumulator column");
  p.relation_bias[10] = 0;

  // Placement: one active feature a group. Column 3: 127 on two features of every group,
  // counted once a group: 5 x 127 = 635, bias 32,132. Column 4: -127, bias -32,133.
  for (std::size_t g = 0; g < 5; ++g) {
    const auto first = static_cast<std::size_t>(fractal::kPlacementGroupOffsets[g]);
    p.placement[first * 16 + 3] = 127;
    p.placement[(first + 1) * 16 + 3] = 127;
    p.placement[first * 16 + 4] = -127;
  }
  p.placement_bias[3] = 32132;
  passes("placement column 3 reaching 32,767");
  p.placement_bias[3] = 32133;
  refused_for("placement column 3 reaching 32,768", "a placement column");
  p.placement_bias[3] = 0;
  p.placement_bias[4] = -32133;
  passes("placement column 4 reaching -32,768");
  p.placement_bias[4] = -32134;
  refused_for("placement column 4 reaching -32,769", "a placement column");
  p.placement_bias[4] = 0;

  // Dense sums in 32 bits. Embedding output 4: 256 weights of 127 on inputs up to 127,
  // 256 x 127 x 127 = 4,129,024; output 5 the negatives.
  constexpr std::int64_t top = std::numeric_limits<std::int32_t>::max();
  constexpr std::int64_t bottom = std::numeric_limits<std::int32_t>::min();
  for (std::size_t i = 0; i < 256; ++i) {
    p.embedding[4 * 256 + i] = 127;
    p.embedding[5 * 256 + i] = -127;
  }
  p.embedding_bias[4] = static_cast<std::int32_t>(top - 4129024);
  passes("embedding output 4 reaching 2^31 - 1");
  p.embedding_bias[4] = static_cast<std::int32_t>(top - 4129023);
  refused_for("embedding output 4 reaching 2^31", "a dense 32-bit sum");
  p.embedding_bias[4] = 0;
  p.embedding_bias[5] = static_cast<std::int32_t>(bottom + 4129024);
  passes("embedding output 5 reaching -2^31");
  p.embedding_bias[5] = static_cast<std::int32_t>(bottom + 4129023);
  refused_for("embedding output 5 reaching -2^31 - 1", "a dense 32-bit sum");
  p.embedding_bias[5] = 0;
  // The first head layer: a pooled sum reaches 8,191, a max 127. Head 2, output 7: 127 on
  // input i alone.
  for (const int i : {0, 175, 1408, 1471, 1472, 2943, 176, 351, 1407, 1472 + 176}) {
    const std::int64_t reach = 127 * std::int64_t{fractal::head_input_max(i)};
    CHECK_EQ(reach, (i % 1472 >= 1408 || (i % 1472) % 352 < 176) ? 127 * 8191 : 127 * 127);
    std::int8_t& w = p.heads[2].w1[7 * 2944 + static_cast<std::size_t>(i)];
    w = 127;
    p.heads[2].b1[7] = static_cast<std::int32_t>(top - reach);
    passes("head 2 input " + std::to_string(i) + " at the edge");
    p.heads[2].b1[7] = static_cast<std::int32_t>(top - reach + 1);
    refused_for("head 2 input " + std::to_string(i) + " past it", "a dense 32-bit sum");
    w = -127;
    p.heads[2].b1[7] = static_cast<std::int32_t>(bottom + reach);
    passes("head 2 input " + std::to_string(i) + " at the lower edge");
    p.heads[2].b1[7] = static_cast<std::int32_t>(bottom + reach - 1);
    refused_for("head 2 input " + std::to_string(i) + " past the lower edge", "a dense 32-bit sum");
    w = 0;
    p.heads[2].b1[7] = 0;
  }
  // The second layer and the output: 32 inputs up to 127, 32 x 127 x 127 = 516,128.
  for (std::size_t i = 0; i < 32; ++i) {
    p.heads[1].w2[3 * 32 + i] = 127;
    p.heads[3].w3[i] = -127;
  }
  p.heads[1].b2[3] = static_cast<std::int32_t>(top - 516128);
  passes("head 1 second layer at the edge");
  p.heads[1].b2[3] = static_cast<std::int32_t>(top - 516127);
  refused_for("head 1 second layer past it", "a dense 32-bit sum");
  p.heads[1].b2[3] = 0;
  p.heads[3].b3 = static_cast<std::int32_t>(bottom + 516128);
  passes("head 3 output at the edge");
  p.heads[3].b3 = static_cast<std::int32_t>(bottom + 516127);
  refused_for("head 3 output past it", "a dense 32-bit sum");
  p.heads[3].b3 = 0;

  // The material term on the largest multiverse: stack 0's column, own queens 1,000 on
  // every square, so a board's material spans 0..64,000; its largest role weight times
  // kMaxHeadBoards x 64,000 must not pass 2^63 - 1.
  for (int sq = 0; sq < 64; ++sq) p.material[row(PieceKind::Queen, fractal::Side::Own, sq) * 5 + 0] = 1000;
  const std::int64_t limit = std::numeric_limits<std::int64_t>::max() / (fractal::kMaxHeadBoards * 64000);
  CHECK_EQ(limit, std::int64_t{68719411});  // worked: (2^63 - 1) / (2,097,154 x 64,000), rounded down
  p.role_weights[0][2] = static_cast<std::int32_t>(-limit);
  passes("role weight at the edge");
  p.role_weights[0][2] = static_cast<std::int32_t>(-limit - 1);
  refused_for("role weight past it", "a material term");
  p.role_weights[0][2] = 0;

  CHECK(fractal::refusals(p).empty());
}

TEST(eval_the_shipped_nets_pass_and_an_unvalidated_net_is_refused) {
  CHECK(fractal::refusals(boot().params()).empty());
  CHECK(fractal::refusals(net1().params()).empty());
  CHECK(fractal::refusals(net2().params()).empty());
  const GameState start = variant_start(variant_named("Standard"));
  Net zero;
  CHECK(!zero.validated());
  CHECK_THROWS_WITH(fractal::evaluate(zero, start), std::logic_error, "has not passed validation");
  CHECK(zero.validate().empty());
  CHECK_EQ(fractal::evaluate(zero, start).score, 0);
  // A change to the weights takes the validation away.
  zero.edit().shifts.output = 1;
  CHECK_THROWS_WITH(fractal::evaluate(zero, start), std::logic_error, "has not passed validation");
  const std::vector<std::int32_t> rows = {1, 2};
  CHECK_THROWS_AS(fractal::piece_accumulator(zero, rows), std::logic_error);
  CHECK_THROWS_AS(fractal::board_record(zero, rows), std::logic_error);
  CHECK_THROWS_AS(fractal::relation_accumulator(zero, rows, rows), std::logic_error);
  // A refused net stays refused.
  zero.edit().heads[0].w3[0] = std::int8_t{-128};
  CHECK_EQ(zero.validate().size(), std::size_t{1});
  CHECK(!zero.validated());
  CHECK_THROWS_AS(fractal::evaluate(zero, start), std::logic_error);
  // Inputs out of range are refused too.
  EvalInputs bad = named("five timelines").inputs;
  bad.heads[1].views[0].placement[2] = 2;  // a playable feature in the distance group
  CHECK_THROWS_WITH(fractal::evaluate(net1(), bad), std::invalid_argument, "placement feature");
  bad = named("five timelines").inputs;
  bad.heads[0].views[1].leaving.push_back(fractal::kLiveRelationRows);
  CHECK_THROWS_WITH(fractal::evaluate(net1(), bad), std::invalid_argument, "relation row");
  bad = named("five timelines").inputs;
  bad.heads[0].views[1].on_board.assign(251, 0);
  CHECK_THROWS_WITH(fractal::evaluate(net1(), bad), std::invalid_argument, "the bound");
}

// ==== 9. wrapping and rounding ===================================================================

TEST(eval_piece_accumulators_wrap) {
  // 8.4, "Accumulators wrap": column 0 of a net otherwise zero has bias 10,000, -20,000 on
  // White's view's own pawn on e2 (row 12) and +25,000 on that pawn's unmoved row (1,536 +
  // (2 x 2 + 0) x 64 + 12 = 1,804). Validation: e2 adds at most 5,000 and at least -20,000,
  // so the column lies in -10,000..15,000 on every board. Standard's start has both rows:
  // the column is 15,000 whatever the order. In descending row order the sum passes 32,767
  // (10,000 + 25,000 = 35,000) and comes back.
  Net net;
  NetParams& p = net.edit();
  p.piece_bias[0] = 10000;
  p.piece[12 * 256] = -20000;
  p.piece[1804 * 256] = 25000;
  REQUIRE(net.validate().empty());
  std::vector<std::int32_t> rows;
  fractal::piece_rows(*start_board(), Colour::White, rows);
  REQUIRE(std::find(rows.begin(), rows.end(), 12) != rows.end());
  REQUIRE(std::find(rows.begin(), rows.end(), 1804) != rows.end());
  const auto column0 = [&](const std::vector<std::int32_t>& order) { return int{fractal::piece_accumulator(net, order)[0]}; };
  CHECK_EQ(column0(rows), 15000);
  std::vector<std::int32_t> down(rows.rbegin(), rows.rend());
  std::int64_t running = 10000;
  std::int64_t highest = running;
  for (const std::int32_t r : down) {
    running += p.piece[static_cast<std::size_t>(r) * 256];
    highest = std::max(highest, running);
  }
  CHECK_EQ(highest, std::int64_t{35000});
  CHECK_EQ(column0(down), 15000);
  t5d_test::Rng rng(31);
  std::vector<std::int32_t> shuffled = rows;
  for (int k = 0; k < 20; ++k) {
    for (std::size_t i = shuffled.size() - 1; i > 0; --i) std::swap(shuffled[i], shuffled[static_cast<std::size_t>(rng.below(static_cast<int>(i) + 1))]);
    CHECK_EQ(column0(shuffled), 15000);
  }
  // And the board's record, and the second evaluator's single wrap, agree.
  CHECK_EQ(int{fractal::board_record(net, down).accumulator[0]}, 15000);
  CHECK_EQ(ref::wrap16(35000 - 20000), std::int64_t{15000});
  // Both relation lists add to one wrapped accumulator, in either order.
  NetParams& q = net.edit();
  q.relation_bias[0] = 100;
  q.relation[5 * 128] = 127;
  q.relation[6 * 128] = -127;
  REQUIRE(net.validate().empty());
  const std::vector<std::int32_t> on = {5, 5, 6};
  const std::vector<std::int32_t> leaving = {6, 5};
  CHECK_EQ(int{fractal::relation_accumulator(net, on, leaving)[0]}, 100 + 127);
  CHECK_EQ(int{fractal::relation_accumulator(net, leaving, on)[0]}, 100 + 127);
}

TEST(eval_shifts_round_toward_minus_infinity) {
  // 8.4, "Rescales": the output layer's bias alone, -5, shifted by 2: floor(-1.25) = -2
  // (rounding toward zero would give -1); -4 gives -1 exactly; +5 gives floor(1.25) = 1.
  // The material term's shift rounds the same way: 3.(d) of the hand-worked scores, -29.
  const GameState start = variant_start(variant_named("Standard"));
  for (const auto& [bias, expected] : std::vector<std::pair<int, int>>{{-5, -2}, {-4, -1}, {5, 1}, {-1, -1}, {-8, -2}}) {
    Net net;
    NetParams& p = net.edit();
    p.shifts.output = 2;
    for (fractal::HeadWeights& h : p.heads) h.b3 = bias;
    REQUIRE(net.validate().empty());
    const Evaluation e = fractal::evaluate(net, start);
    CHECK_EQ(std::to_string(bias) + " -> " + std::to_string(e.output), std::to_string(bias) + " -> " + std::to_string(expected));
    CHECK_EQ(e.score, expected);
  }
  CHECK_EQ(ref::floor_shift(-5, 2), std::int64_t{-2});
  CHECK_EQ(eval_of(boot(), three_timelines(Colour::Black)).material, std::int64_t{-29});
}

TEST(eval_the_score_is_clamped_to_32000) {
  // The score is output + material term, clamped to -32,000..32,000: an output bias of
  // +-40,000 at shift 0 scores +-32,000, and +-32,000 itself is kept.
  const GameState start = variant_start(variant_named("Standard"));
  for (const auto& [bias, expected] : std::vector<std::pair<int, int>>{{40000, 32000}, {-40000, -32000}, {32000, 32000}, {-31999, -31999}}) {
    Net net;
    for (fractal::HeadWeights& h : net.edit().heads) h.b3 = bias;
    REQUIRE(net.validate().empty());
    const Evaluation e = fractal::evaluate(net, start);
    CHECK_EQ(e.output, bias);
    CHECK_EQ(e.score, expected);
  }
}

// ==== 9b. the relation scopes (spec 8.5, NM6; arm NX4) ===========================================
//
// The full reading is every case above. Here: the inputs a scope reads, the second
// evaluator on the facts the test keeps for each scope, the royal flags, each in a case of
// its own; then a pin for each of the two other scopes, with the others.

namespace {

using fractal::RelationScope;

// What the test keeps of the full reading for a scope: every fact, the attacks, or none.
std::vector<RelationFact> kept_for(RelationScope scope, const std::vector<RelationFact>& full) {
  std::vector<RelationFact> out;
  if (scope == RelationScope::None) return out;
  for (const RelationFact& f : full) {
    if (scope == RelationScope::AttacksAndDefences || !f.defence()) out.push_back(f);
  }
  return out;
}

// The first field in which two inputs differ, or "".
std::string inputs_difference(const EvalInputs& a, const EvalInputs& b) {
  if (a.mover != b.mover || a.active_timelines != b.active_timelines || a.count_class != b.count_class) return "mover or count";
  if (a.heads.size() != b.heads.size() || a.pasts.size() != b.pasts.size()) return "boards";
  if (a.relation_overflow != b.relation_overflow) return "relation overflow";
  if (a.royal_attacked != b.royal_attacked) return "royal flags";
  for (std::size_t i = 0; i < a.heads.size(); ++i) {
    const fractal::HeadBoard& x = a.heads[i];
    const fractal::HeadBoard& y = b.heads[i];
    if (x.timeline != y.timeline || x.half_turn != y.half_turn || x.role != y.role || x.board != y.board) {
      return "head " + std::to_string(i);
    }
    for (std::size_t v = 0; v < 2; ++v) {
      const fractal::HeadView& p = x.views[v];
      const fractal::HeadView& q = y.views[v];
      if (p.pieces != q.pieces || p.placement != q.placement) return "head " + std::to_string(i) + "'s pieces or placement";
      if (p.on_board != q.on_board || p.leaving != q.leaving || p.overflow != q.overflow) {
        return "head " + std::to_string(i) + "'s relation rows";
      }
    }
  }
  for (std::size_t i = 0; i < a.pasts.size(); ++i) {
    const fractal::PastBoard& x = a.pasts[i];
    const fractal::PastBoard& y = b.pasts[i];
    if (x.timeline != y.timeline || x.half_turn != y.half_turn || x.role != y.role || x.board != y.board ||
        x.pieces != y.pieces) {
      return "past board " + std::to_string(i);
    }
  }
  return "";
}

constexpr std::array<RelationScope, 2> kOtherScopes = {RelationScope::AttacksAlone, RelationScope::None};

}  // namespace

TEST(eval_inputs_under_a_scope_are_those_of_its_facts) {
  // On every position of the set: the inputs read under a scope by the library equal the
  // inputs it builds from the facts the test keeps of the full reading for that scope (its
  // attacks; none). With no relations every head's relation rows are empty, and with
  // attacks alone some head somewhere has rows the full reading's defences added to.
  fractal::InputScratch scratch;
  EvalInputs read;
  EvalInputs built;
  std::size_t rows_alone = 0;
  std::size_t rows_full = 0;
  for (const RelationScope scope : kOtherScopes) {
    for (const Prepared& x : position_set()) {
      const std::vector<RelationFact> full = facts_of(x.state);
      fractal::eval_inputs(x.state, read, scratch, scope);
      fractal::eval_inputs(x.state, kept_for(scope, full), built);
      const std::string what = inputs_difference(read, built);
      if (!what.empty()) {
        t5d_test::record_failure(__FILE__, __LINE__, std::string(fractal::scope_name(scope)) + ", " + x.name + ": " + what);
      }
      for (const fractal::HeadBoard& h : read.heads) {
        for (const fractal::HeadView& v : h.views) {
          const std::size_t rows = v.on_board.size() + v.leaving.size();
          if (scope == RelationScope::None && rows != 0) {
            t5d_test::record_failure(__FILE__, __LINE__, x.name + ": relation rows with no relations");
          }
          if (scope == RelationScope::AttacksAlone) rows_alone += rows;
        }
      }
      if (scope == RelationScope::AttacksAlone) {
        for (const fractal::HeadBoard& h : x.inputs.heads) {
          for (const fractal::HeadView& v : h.views) rows_full += v.on_board.size() + v.leaving.size();
        }
      }
    }
  }
  // As recorded, 33,370 rows with attacks alone and 300,904 with the full reading.
  CHECK(rows_alone > 10000);
  CHECK(rows_full > 5 * rows_alone);
}

TEST(eval_scopes_equal_the_second_evaluator) {
  // The library's evaluation under each of the two other scopes, fractal::evaluate(net, s,
  // scope), equals the second evaluator's on the facts the test keeps for that scope, on
  // every position of the set, with the bootstrap net and test nets 1 and 2: score,
  // output, material term, stack, royal flags, overflow, capped sums, head inputs, hidden
  // layers.
  std::size_t compared = 0;
  std::size_t scores_moved = 0;
  for (const RelationScope scope : kOtherScopes) {
    for (const Net* n : {&boot(), &net1(), &net2()}) {
      for (const Prepared& x : position_set()) {
        const Evaluation e = fractal::evaluate(*n, x.state, scope);
        const ref::Result r = ref::run(n->params(), ref::read(x.state, kept_for(scope, facts_of(x.state))));
        const std::string what = difference(e, r);
        if (!what.empty()) {
          t5d_test::record_failure(__FILE__, __LINE__, std::string(fractal::scope_name(scope)) + ", " + x.name + ": " + what);
        }
        if (n == &net1() && e.score != fractal::evaluate(*n, x.inputs).score) ++scores_moved;
        ++compared;
      }
    }
  }
  CHECK_EQ(compared, std::size_t{6} * position_set().size());  // two scopes, three nets
  // The scopes change test net 1's scores (the relation table is live in a test net).
  CHECK(scores_moved > position_set().size() / 2);
}

TEST(eval_royal_flags_under_each_scope) {
  // With attacks alone the royal flags are the full reading's, on every position of the
  // set: they are read from attacks, which are the same. With no relations both flags are
  // false on every position, the ones the full reading flags included: nothing is scanned
  // (eval.hpp, "The relation scope").
  std::size_t flagged = 0;
  for (const Prepared& x : position_set()) {
    const std::array<bool, 2> full = x.inputs.royal_attacked;
    flagged += full[0] || full[1] ? std::size_t{1} : std::size_t{0};
    const Evaluation alone = fractal::evaluate(net1(), x.state, RelationScope::AttacksAlone);
    const Evaluation none = fractal::evaluate(net1(), x.state, RelationScope::None);
    if (alone.royal_attacked != full) t5d_test::record_failure(__FILE__, __LINE__, x.name + ": attacks alone flag otherwise");
    if (none.royal_attacked[0] || none.royal_attacked[1]) {
      t5d_test::record_failure(__FILE__, __LINE__, x.name + ": a royal flag with no relations");
    }
  }
  CHECK(flagged > 100);
}

// ==== 10. pins ===================================================================================

TEST(eval_pin_the_scores_under_attacks_alone_and_none) {
  // One checksum per scope over the position set with test net 1, as the pin below:
  // FNV-1a over each position's score, output, material term and stack, read under attacks
  // alone and with no relations. RECORDED FROM THIS IMPLEMENTATION (3 December 2026), not
  // worked out: what an evaluator for either scope, on any path, is held to (arm NX4; NM6's
  // measurements). Record again only on purpose, with the reason in the gate report.
  std::array<std::uint64_t, 2> pins{};
  for (std::size_t k = 0; k < kOtherScopes.size(); ++k) {
    Fnv f;
    for (const Prepared& x : position_set()) {
      const Evaluation e = fractal::evaluate(net1(), x.state, kOtherScopes[k]);
      f.feed(e.score);
      f.feed(e.output);
      f.feed(e.material);
      f.feed(e.stack);
    }
    pins[k] = f.h;
  }
  CHECK_EQ(position_set().size(), std::size_t{823});
  CHECK_EQ(pins[0], std::uint64_t{12387624108887707937ull});  // attacks alone, test net 1
  CHECK_EQ(pins[1], std::uint64_t{4570644792422761473ull});   // no relations, test net 1
}

TEST(eval_pin_the_scores_of_the_position_set) {
  // One checksum per net over the position set (every random turn start, then the
  // hand-built positions, in order): FNV-1a over each position's score, output, material
  // term and stack. RECORDED FROM THIS IMPLEMENTATION (3 December 2026), not worked out:
  // the reference that the SIMD and incremental paths to come are held equal to (NM2,
  // NM4). Record again only on purpose, with the reason in the gate report.
  std::array<std::uint64_t, 3> pins{};
  std::size_t k = 0;
  for (const Net* n : {&boot(), &net1(), &net2()}) {
    Fnv f;
    for (const Prepared& x : position_set()) {
      const Evaluation e = fractal::evaluate(*n, x.inputs);
      f.feed(e.score);
      f.feed(e.output);
      f.feed(e.material);
      f.feed(e.stack);
    }
    pins[k++] = f.h;
  }
  CHECK_EQ(position_set().size(), std::size_t{823});
  CHECK_EQ(pins[0], std::uint64_t{8271279728929755492ull});  // the bootstrap net
  CHECK_EQ(pins[1], std::uint64_t{7171407181150327557ull});   // test net 1
  CHECK_EQ(pins[2], std::uint64_t{2767655654371349052ull});   // test net 2
}

// tests/test_evaluator_parts.cpp - the quicker parts of the evaluator against the plain ones they took over from: a head's role
// and placements from one reading, the placements' table, and sums that no cap can act on. tests/test_evaluator.cpp holds
// whole evaluations equal to the reference's (eval.hpp); here are the cases its positions don't reach.

#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "eval_positions.hpp"
#include "fractal/eval.hpp"
#include "fractal/evaluator.hpp"
#include "fractal/features.hpp"
#include "fractal/net.hpp"
#include "relation_games.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/state.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

namespace {

using t5d::Colour;
using t5d::GameState;

bool same(const fractal::Evaluation& a, const fractal::Evaluation& b) {
  return a.score == b.score && a.output == b.output && a.material == b.material && a.head_input == b.head_input &&
         a.hidden1 == b.hidden1 && a.hidden2 == b.hidden2 && a.royal_attacked == b.royal_attacked &&
         a.counters.relation_overflow == b.counters.relation_overflow;
}

// `count` timelines of `length` boards, as evenly made by both sides as can be, so that they are active; White to move.
GameState wide(t5d_test::Rng& rng, int count, int length) {
  t5d::Multiverse mv(t5d::BoardSize{8, 8}, false);
  for (int n = 0; n < count; ++n) {
    t5d::NewTimeline nt;
    nt.position = n % 2 == 1 ? (n + 1) / 2 : -(n / 2);
    nt.first_half_turn = 2;
    if (n != 0) {
      nt.creator = nt.position > 0 ? Colour::White : Colour::Black;
      nt.creation_order = nt.position > 0 ? nt.position : -nt.position;
    }
    for (int b = 0; b < length; ++b) nt.boards.push_back(fractal_test::clean_board(rng, 30));
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(length % 2 == 1 ? Colour::White : Colour::Black);
  return GameState(std::move(mv));
}

}  // namespace

TEST(evaluator_parts_a_heads_role_and_placements_from_one_reading) {
  std::size_t heads = 0;
  std::set<int> seen;
  for (const fractal_test::Played& game : fractal_test::games()) {
    for (const GameState& s : game.turn_starts) {
      for (const t5d::TimelineRef& t : s.multiverse().timelines()) {
        ++heads;
        const fractal::HeadPlace h = fractal::head_place(s, t->position());
        CHECK(h.role == fractal::head_role(s, t->position()));
        for (const Colour view : {Colour::White, Colour::Black}) {
          const fractal::Placement want = fractal::placement(s, t->position(), view);
          CHECK(h.placement[static_cast<std::size_t>(t5d::index_of(view))].features() == want.features());
          seen.insert(fractal::placement_index(want));
        }
      }
    }
  }
  std::printf("  %zu heads, %zu of %d placements met\n", heads, seen.size(), fractal::kPlacements);
  CHECK(heads > 1000);
  CHECK(seen.size() > 30);
}

TEST(evaluator_parts_every_placement_has_a_number_of_its_own) {
  std::set<int> numbers;
  std::set<std::array<int, 5>> rows;
  for (int n = 0; n < fractal::kPlacements; ++n) {
    fractal::Placement p;
    p.delta = static_cast<fractal::PresentDelta>(n % 6);
    p.state = static_cast<fractal::TimelineState>(n / 6 % 2);
    p.distance = static_cast<fractal::CentreDistance>(n / 12 % 4);
    p.owner = static_cast<fractal::Owner>(n / 48 % 3);
    p.playable = static_cast<fractal::Playable>(n / 144);
    numbers.insert(fractal::placement_index(p));
    rows.insert(p.features());
    CHECK_EQ(fractal::placement_index(p), n);
  }
  CHECK_EQ(numbers.size(), static_cast<std::size_t>(fractal::kPlacements));
  CHECK_EQ(rows.size(), static_cast<std::size_t>(fractal::kPlacements));
}

TEST(evaluator_parts_wide_multiverses_on_both_sides_of_the_cap) {
  // 64 boards of a role, or 64 past boards, are the most whose sums no cap can act on: the counts just under, at and over it.
  t5d_test::Rng rng(64);
  for (const std::uint64_t seed : {std::uint64_t{1}, std::uint64_t{2}}) {
    const fractal::Net net = fractal::test_net(seed);
    fractal::Evaluator plain(net, 4096);
    fractal::Evaluator counted(net, 4096, fractal::EvaluatorOptions{std::nullopt, true});
    std::size_t capped = 0;
    for (const auto& [count, length] : {std::pair{15, 5}, {16, 5}, {17, 5}, {32, 3}, {33, 3}, {63, 1}, {64, 1}, {65, 1}, {65, 2}, {90, 5}, {129, 1}, {130, 1}}) {
      const GameState s = wide(rng, count, length);
      const fractal::Evaluation want = fractal::evaluate(net, s);
      CHECK_EQ(std::to_string(count) + (same(plain.evaluate(s), want) ? "" : " differs"), std::to_string(count));
      const fractal::Evaluation c = counted.evaluate(s);
      CHECK_EQ(std::to_string(count) + (same(c, want) ? "" : " differs, counted"), std::to_string(count));
      CHECK_EQ(c.counters.pooled_capped, want.counters.pooled_capped);
      capped += want.counters.pooled_capped > 0 ? std::size_t{1} : std::size_t{0};
    }
    std::printf("  test net %llu: %zu of 12 positions with a capped sum\n", static_cast<unsigned long long>(seed), capped);
  }
}

TEST(evaluator_parts_a_net_edited_before_the_first_evaluation_or_after_a_clear_is_read_anew) {
  fractal::Net net = fractal::test_net(3);
  fractal::Evaluator e(net, 256);
  const GameState s = fractal_test::two_timelines();
  const auto edit = [&net](int by) {
    fractal::NetParams& p = net.edit();
    for (auto& b : p.placement_bias) b = static_cast<std::remove_reference_t<decltype(b)>>(b + by);
    net.validate();
  };
  edit(900);
  CHECK(same(e.evaluate(s), fractal::evaluate(net, s)));
  e.clear();
  edit(-2500);
  CHECK(same(e.evaluate(s), fractal::evaluate(net, s)));
}

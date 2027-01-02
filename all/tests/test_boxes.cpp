// tests/test_boxes.cpp - Fractal's own.
//
// The best-first step keeps what it reads of a box's boards for the next box, and reads again only the boards on which the
// two differ (Hyper::read_picks, engine/src/hypercuboid.cpp). Until a search has taken proto::options.rank_after boxes it
// reads every board afresh. The two must be the same search: here each position is searched with the boards kept from the
// first box on, as shipped, and read afresh throughout, and the turns, their order, their scores, the bound after each and
// everything counted on the way must be equal.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "t5d/proto.hpp"
#include "t5d/reuse.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"

using namespace t5d;

namespace {

std::uint64_t mix(std::uint64_t z) {
  z = (z ^ (z >> 29)) * 0x9E3779B97F4A7C15ull;
  z = (z ^ (z >> 32)) * 0xD6E8FEB86659FD93ull;
  return z ^ (z >> 31);
}

// Scores drawn from the option itself: whole numbers out of a few (ties everywhere), or fractions. `creations` is added to
// every creation, so that a position can be made to want many or none.
struct Drawn final : TurnScorer {
  std::uint64_t seed = 0;
  bool whole = true;
  int creations = 0;
  double draw(std::uint64_t key) const {
    const std::uint64_t r = mix(key ^ mix(seed));
    return whole ? static_cast<double>(r % 7) - 3 : static_cast<double>(r % 100000) / 7919.0 - 6;
  }
  double leave(int timeline) const override { return draw(static_cast<std::uint64_t>(timeline + 500)); }
  double move(const Move& m, int timeline) const override {
    std::uint64_t key = static_cast<std::uint64_t>(timeline + 500);
    for (const int part : {m.from_timeline, m.to_timeline, static_cast<int>(m.to_half_turn), static_cast<int>(m.from_square), static_cast<int>(m.to_square), static_cast<int>(m.branching())}) {
      key = mix(key * 1000003 + static_cast<std::uint64_t>(part + 1000));
    }
    return draw(key) + (m.branching() ? creations : 0);
  }
};

struct Seen {
  std::vector<std::vector<Move>> turns;
  std::vector<double> scores, bounds;
  std::vector<std::uint64_t> counts;
  bool exhausted = false, stopped = false;
  std::uint64_t boxes = 0;
};

Seen search(const GameState& s, const TurnScorer& scorer, std::uint64_t rank_after, std::size_t turns) {
  struct Restore {
    std::uint64_t was = proto::options.rank_after;
    ~Restore() { proto::options.rank_after = was; }
  } restore;
  proto::options.rank_after = rank_after;
  const proto::Counters before = proto::counters;
  SearchBudget budget;
  budget.max_nodes = 4000;
  TurnGenerator gen(s, scorer, TurnUnit::Successors, budget);
  Seen out;
  while (out.turns.size() < turns) {
    const auto t = gen.next();
    if (!t) break;
    out.turns.push_back(t->moves);
    out.scores.push_back(t->score);
    out.bounds.push_back(gen.bound());
  }
  out.exhausted = gen.exhausted();
  out.stopped = gen.stopped();
  const SearchStats& st = gen.stats();
  const proto::Counters& c = proto::counters;
  out.boxes = c.boxes - before.boxes;
  out.counts = {st.nodes, st.actions_tested, st.stored, st.points, st.regions, st.unrealised, st.single_points, st.resumed,
                c.boxes - before.boxes, c.dead - before.dead, c.direct - before.direct, c.judged - before.judged,
                c.learned - before.learned, c.requeued - before.requeued, c.unit_cuts - before.unit_cuts, c.closed - before.closed,
                c.orders - before.orders, c.nogoods - before.nogoods, c.slot_cuts - before.slot_cuts, c.matched - before.matched};
  return out;
}

bool same(const Seen& a, const Seen& b) {
  return a.turns == b.turns && a.scores == b.scores && a.bounds == b.bounds && a.counts == b.counts && a.exhausted == b.exhausted && a.stopped == b.stopped;
}

void positions_of_random_games(const char* ties) {
  const reuse::Switches was = reuse::on;
  reuse::on = reuse::parse(ties);
  std::size_t searched = 0, past = 0, many = 0;
  for (const char* name : {"Standard", "Very Small", "Small", "Two Timelines"}) {
    const Variant* v = find_variant(name);
    if (v == nullptr) continue;
    for (std::uint64_t game = 0; game < 3; ++game) {
      GameState s = variant_start(*v);
      for (std::uint64_t turn = 0; turn < 16; ++turn) {
        Drawn scorer;
        for (int k = 0; k < 4; ++k) {
          scorer.seed = mix(game * 1000 + turn * 10 + static_cast<std::uint64_t>(k));
          scorer.whole = k != 3;
          scorer.creations = k == 0 ? 0 : k == 1 ? 3 : -3;
          const Seen afresh = search(s, scorer, std::numeric_limits<std::uint64_t>::max(), 60);
          const Seen kept = search(s, scorer, 0, 60);
          const Seen shipped = search(s, scorer, 32, 60);
          CHECK(same(afresh, kept));
          CHECK(same(afresh, shipped));
          ++searched;
          past += afresh.boxes > 32 ? 1 : 0;
          many += afresh.boxes > 500 ? 1 : 0;
        }
        // On with the game: a turn that creates where one can, so that the boards grow many.
        scorer.seed = mix(game * 77 + turn);
        scorer.whole = true;
        scorer.creations = turn % 3 == 2 ? -3 : 4;
        SearchBudget budget;
        budget.max_nodes = 4000;
        TurnGenerator gen(s, scorer, TurnUnit::Successors, budget);
        const auto t = gen.next();
        if (!t) break;
        s = t->result;
      }
    }
  }
  reuse::on = was;
  std::printf("  %zu searches, %zu of more than 32 boxes, %zu of more than 500\n", searched, past, many);
  CHECK(past > 100);
  CHECK(many > 20);
}

}  // namespace

TEST(boxes_kept_from_one_to_the_next_give_the_turns_of_boxes_read_afresh) { positions_of_random_games("base"); }
TEST(boxes_kept_from_one_to_the_next_give_the_same_turns_under_the_fixed_order) { positions_of_random_games("ties"); }

// tests/test_boxes_recorded.cpp - Fractal's own.
//
// test_boxes.cpp holds the boards kept from box to box to the boards read afresh. What both of its arms share it can't see:
// how a box is split, the queue, the chains of creations, the fewest creations that bring an older board into the count, the
// memory the queue is counted at. So here
//  - about a thousand searches come to the sum that the code gave before all of that was rewritten (commit 8d1c069: this file
//    builds there too, with the same sum), and
//  - a stop by the memory budget falls where it falls on a thread that searched nothing before. The queue's list is lent from
//    search to search, so what it has room for must not be what the budget counts.
// The sum is recorded again only when a change means to search otherwise, with the reason in the gate report.
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "t5d/proto.hpp"
#include "t5d/reuse.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"

using namespace t5d;

namespace {

std::uint64_t stir(std::uint64_t z) {
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

struct Sum {
  std::uint64_t h = 1;
  void add(std::uint64_t v) { h = stir(h * 31 + v + 0x9E3779B97F4A7C15ull); }
  void add(double v) { add(static_cast<std::uint64_t>(static_cast<std::int64_t>(v))); }  // (whole, or an infinity: see below)
};

// Whole scores drawn from the option itself, `spread` of them about 0, and `creations` more for each creation.
struct Whole final : TurnScorer {
  std::uint64_t seed = 0;
  std::uint64_t spread = 1;
  int creations = 0;
  double draw(std::uint64_t key) const { return static_cast<double>(stir(key ^ stir(seed)) % spread) - static_cast<double>(spread / 2); }
  double leave(int timeline) const override { return draw(static_cast<std::uint64_t>(timeline + 700)); }
  double move(const Move& m, int timeline) const override {
    std::uint64_t key = static_cast<std::uint64_t>(timeline + 700);
    for (const int part : {m.from_timeline, m.to_timeline, static_cast<int>(m.to_half_turn), static_cast<int>(m.from_square), static_cast<int>(m.to_square)}) {
      key = stir(key * 1000003 + static_cast<std::uint64_t>(part + 2000));
    }
    return draw(key) + (m.branching() ? creations : 0);
  }
};

Whole scorer_of(std::uint64_t r) {
  static constexpr std::uint64_t kSpread[] = {1, 3, 7, 2000};
  static constexpr int kCreations[] = {0, 2, -2, 900, -900};
  Whole s;
  s.seed = r;
  s.spread = kSpread[r % 4];
  s.creations = kCreations[(r >> 8) % 5];
  return s;
}

void add_search(Sum& sum, const GameState& s, const Whole& scorer) {
  const proto::Counters before = proto::counters;
  SearchBudget budget;
  budget.max_nodes = 3000;
  TurnGenerator gen(s, scorer, TurnUnit::Successors, budget);
  for (std::size_t n = 0; n < 50; ++n) {
    const auto t = gen.next();
    const double b = gen.bound();
    sum.add(b < -1e15 ? std::uint64_t{1} : b > 1e15 ? std::uint64_t{2} : std::uint64_t{3});
    if (b >= -1e15 && b <= 1e15) sum.add(b);
    if (!t) break;
    sum.add(t->score);
    for (const Move& m : t->moves) {
      for (const int part : {m.from_timeline, m.to_timeline, static_cast<int>(m.to_half_turn), static_cast<int>(m.from_square), static_cast<int>(m.to_square), static_cast<int>(m.branching())}) {
        sum.add(static_cast<std::uint64_t>(part + 4000));
      }
    }
  }
  const SearchStats& st = gen.stats();
  const proto::Counters& c = proto::counters;
  for (const std::uint64_t v : {st.nodes, st.actions_tested, st.points, st.regions, st.unrealised, st.resumed, c.boxes - before.boxes, c.dead - before.dead,
                                c.direct - before.direct, c.judged - before.judged, c.learned - before.learned, c.requeued - before.requeued, c.closed - before.closed,
                                c.orders - before.orders, c.nogoods - before.nogoods, c.slot_cuts - before.slot_cuts, c.matched - before.matched}) {
    sum.add(v);
  }
  sum.add(static_cast<std::uint64_t>((gen.exhausted() ? 2 : 0) + (gen.stopped() ? 1 : 0)));
}

// A game of turns that create where they can, three in four: the boards grow many.
bool go_on(GameState& s, std::uint64_t at, int turn) {
  Whole scorer;
  scorer.seed = at;
  scorer.spread = 3;
  scorer.creations = turn % 4 == 3 ? -3 : 3;
  SearchBudget budget;
  budget.max_nodes = 20000;
  TurnGenerator gen(s, scorer, TurnUnit::Successors, budget);
  const auto t = gen.next();
  if (!t) return false;
  s = t->result;
  return true;
}

// How far a search gets within `bytes`.
struct Stop {
  std::size_t turns = 0;
  std::uint64_t nodes = 0;
  bool memory = false;
  friend bool operator==(const Stop&, const Stop&) = default;
};
Stop stop_at(const GameState& s, const Whole& scorer, std::size_t bytes) {
  SearchBudget budget;
  budget.max_nodes = 20000;
  budget.max_bytes = bytes;
  TurnGenerator gen(s, scorer, TurnUnit::Successors, budget);
  Stop out;
  while (out.turns < 200 && gen.next()) ++out.turns;
  out.nodes = gen.stats().nodes;
  out.memory = gen.stats().stopped_by_memory;
  return out;
}

}  // namespace

TEST(boxes_searches_come_to_the_sum_recorded_before_the_queue_and_the_splits_were_rewritten) {
  const reuse::Switches was = reuse::on;
  Sum sum;
  std::size_t searches = 0;
  for (const char* name : {"Standard", "Very Small", "Small", "Standard - Two Timelines", "Misc - Timeline Battleground", "Misc - Timeline Strategos"}) {
    const Variant* v = find_variant(name);
    CHECK(v != nullptr);
    if (v == nullptr) continue;
    for (std::uint64_t game = 0; game < 4; ++game) {
      RuleOptions rules;
      rules.moves_after_shift = game != 3;
      GameState s = variant_start(*v, rules);
      for (int turn = 0; turn < 12; ++turn) {
        const std::uint64_t at = stir(game * 1000 + static_cast<std::uint64_t>(turn) + 17 * s.multiverse().timelines().size());
        for (const char* set : {"base", "ties", "pairs", "ties+pairs+lent"}) {
          reuse::on = reuse::parse(set);
          add_search(sum, s, scorer_of(stir(at + ++searches)));
        }
        reuse::on = reuse::Switches{};
        if (!go_on(s, at, turn)) break;
      }
    }
  }
  reuse::on = was;
  std::printf("  %zu searches, sum %llu\n", searches, static_cast<unsigned long long>(sum.h));
  CHECK_EQ(searches, std::size_t{984});
  CHECK_EQ(sum.h, std::uint64_t{2409410333777073078ull});
}

TEST(boxes_a_stop_by_memory_does_not_depend_on_what_the_thread_searched_before) {
  const reuse::Switches was = reuse::on;
  reuse::on = reuse::Switches{};
  const Variant* v = find_variant("Standard");
  CHECK(v != nullptr);
  if (v == nullptr) return;
  GameState s = variant_start(*v);
  std::size_t stopped = 0;
  for (int turn = 0; turn < 12; ++turn) {
    const std::uint64_t at = stir(static_cast<std::uint64_t>(turn) + 99);
    for (std::uint64_t k = 0; k < 6; ++k) {
      const Whole scorer = scorer_of(stir(at + k));
      for (const std::size_t bytes : {std::size_t{1} << 16, std::size_t{1} << 18, std::size_t{1} << 20}) {
        Stop fresh;
        std::thread([&] { fresh = stop_at(s, scorer, bytes); }).join();  // nothing lent: the thread's first search
        stop_at(s, scorer, std::size_t{1} << 30);                          // leaves its tables to the next
        const Stop after = stop_at(s, scorer, bytes);
        CHECK(fresh == after);
        stopped += fresh.memory ? 1 : 0;
      }
    }
    if (!go_on(s, at, turn)) break;
  }
  reuse::on = was;
  std::printf("  %zu stops by memory\n", stopped);
  CHECK(stopped > 20);
}

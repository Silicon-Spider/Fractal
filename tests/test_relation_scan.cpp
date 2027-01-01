// tests/test_relation_scan.cpp - the rules engine's relation scan (t5d/relation_scan.hpp) against the reference, the relations
// that fractal/relations.hpp reads through the unchanged move generator: the same facts, none missing and none twice, and the
// same evaluation to the last counter. Positions: the random games of relation_games.hpp; one attacker and one victim at a
// time, every kind towards every board of a small multiverse, so that one right answer can't hide another's absence; and
// made-up multiverses of every board size, crowded and bare, with en-passant squares where the rules would not put them.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "eval_positions.hpp"
#include "fractal/evaluator.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/relation_scan.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

namespace {

using fractal::RelationFact;
using fractal::RelationScope;
using fractal_test::games;
using fractal_test::Played;
using t5d::BoardBuilder;
using t5d::BoardRef;
using t5d::BoardSize;
using t5d::Colour;
using t5d::GameState;
using t5d::Multiverse;
using t5d::Piece;
using t5d::PieceKind;
using t5d_test::Rng;

using Key = std::array<int, 15>;

Key key_of(const RelationFact& f) {
  return Key{f.attacker.code(),   f.attacker_square,     f.attacker_timeline,     f.attacker_half_turn,    f.attacker_on_copy ? 1 : 0,
             f.victim.code(),     f.victim_square,       f.victim_timeline,       f.victim_half_turn,      f.victim_on_copy ? 1 : 0,
             f.victim_on_head ? 1 : 0, f.en_passant ? 1 : 0, f.dl, f.dt, f.passed ? 1 : 0};
}

// The reference's inputs and the scan's hits as sorted lists.
std::vector<Key> reference(const GameState& s, RelationScope scope, fractal::RelationScratch& scratch) {
  std::vector<RelationFact> facts;
  fractal::relation_facts(s, facts, scratch, scope);
  std::vector<Key> keys;
  for (const RelationFact& f : facts) {
    if (fractal::is_input(f)) keys.push_back(key_of(f));
  }
  std::sort(keys.begin(), keys.end());
  return keys;
}
std::vector<Key> scanned(const GameState& s, RelationScope scope) {
  std::vector<Key> keys;
  t5d::RelationScan scan;
  scan.run(s.multiverse(), s.rules(), s.to_move(), scope == RelationScope::AttacksAndDefences,
           [&](const t5d::RelationHit& h) { keys.push_back(key_of(fractal::fact_of(h))); });
  std::sort(keys.begin(), keys.end());
  return keys;
}

bool same_evaluation(const fractal::Evaluation& a, const fractal::Evaluation& b) {
  return a.score == b.score && a.output == b.output && a.material == b.material && a.count_class == b.count_class &&
         a.stack == b.stack && a.head_input == b.head_input && a.hidden1 == b.hidden1 && a.hidden2 == b.hidden2 &&
         a.counters.below == b.counters.below && a.counters.above == b.counters.above &&
         a.counters.pooled_capped == b.counters.pooled_capped && a.counters.relation_overflow == b.counters.relation_overflow &&
         a.royal_attacked == b.royal_attacked;
}

constexpr std::array<PieceKind, 12> kKinds = {PieceKind::Pawn,    PieceKind::Knight,  PieceKind::Bishop, PieceKind::Rook,
                                              PieceKind::Queen,   PieceKind::King,    PieceKind::Unicorn, PieceKind::Dragon,
                                              PieceKind::Princess, PieceKind::Brawn,  PieceKind::CommonKing, PieceKind::RoyalQueen};

int below(Rng& rng, int n) { return static_cast<int>(rng.next() % static_cast<std::uint64_t>(n)); }

// The turn start of `mv`: the present's colour is to move, and only the rules engine knows which board is the present.
GameState turn_start(const Multiverse& mv) {
  for (const Colour c : {Colour::White, Colour::Black}) {
    Multiverse with = mv;
    with.set_to_move(c);
    try {
      return GameState(std::move(with));
    } catch (const std::invalid_argument&) {  // not its turn
    }
  }
  throw std::logic_error("neither side is to move");
}

// A made-up multiverse: its size, timelines, boards and how crowded they are drawn afresh. `legal`: of full-sized boards that
// the net's inputs can describe (no pawn where it would have promoted).
GameState made_up(Rng& rng, bool legal = false) {
  const BoardSize size = legal ? BoardSize{8, 8} : BoardSize{1 + below(rng, 8), 1 + below(rng, 8)};
  const int count = 1 + below(rng, 7);
  const int low = -below(rng, count);
  const int density = 2 + below(rng, 60);
  Multiverse mv(size, false);
  for (int p = low; p < low + count; ++p) {
    t5d::NewTimeline nt;
    nt.position = p;
    nt.first_half_turn = 2 + below(rng, 6);
    if (p != 0) {
      nt.creator = p > 0 ? Colour::White : Colour::Black;
      nt.creation_order = p > 0 ? p : -p;
    }
    for (int n = 1 + below(rng, 6); n > 0; --n) {
      if (legal) {
        nt.boards.push_back(fractal_test::clean_board(rng, density));
        continue;
      }
      BoardBuilder b(size);
      for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
          if (below(rng, 100) < density) b.put(t5d::make_square(x, y), t5d_test::random_piece(rng));
        }
      }
      if (below(rng, 4) == 0) b.set_en_passant(t5d::make_square(below(rng, size.width), below(rng, size.height)));
      if (size.width > 1 && size.height > 1 && below(rng, 4) == 0) {  // one that may be taken, by a pawn or a brawn beside it
        const Colour taker = below(rng, 2) == 0 ? Colour::White : Colour::Black;
        const int forward = taker == Colour::White ? 1 : -1;
        const int x = below(rng, size.width - 1), y = below(rng, size.height - 1) + (forward > 0 ? 0 : 1);
        const bool left = below(rng, 2) == 0;
        const auto pawn = [&] { return below(rng, 3) == 0 ? PieceKind::Brawn : PieceKind::Pawn; };
        b.put(t5d::make_square(left ? x : x + 1, y), Piece(pawn(), taker));
        b.put(t5d::make_square(left ? x + 1 : x, y), Piece(pawn(), taker == Colour::White ? Colour::Black : Colour::White));
        b.put(t5d::make_square(left ? x + 1 : x, y + forward), Piece{});
        b.set_en_passant(t5d::make_square(left ? x + 1 : x, y + forward));
      }
      nt.boards.push_back(b.publish());
    }
    mv.add_timeline(std::move(nt));
  }
  return turn_start(mv);
}

}  // namespace

TEST(relation_scan_gives_the_references_facts_on_the_random_games) {
  fractal::RelationScratch scratch;
  std::size_t read = 0, facts = 0, refused = 0;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      if (!t5d::relation_scan_covers(s.rules())) {
        ++refused;
        continue;
      }
      ++read;
      for (const RelationScope scope : {RelationScope::AttacksAndDefences, RelationScope::AttacksAlone}) {
        const std::vector<Key> want = reference(s, scope, scratch);
        facts += want.size();
        if (scanned(s, scope) != want) fractal_test::fail_at(__FILE__, __LINE__, game, turn, "the scan's facts differ");
      }
    }
  }
  std::printf("  %zu turn starts read, %zu under rules the scan leaves to the reference, %zu facts\n", read, refused, facts);
  CHECK(read > 500);
  CHECK(refused > 0);  // (the games are played under four other rulesets too)
  CHECK(facts > 90000);
}

TEST(relation_scan_one_attacker_and_one_victim_every_kind_every_board) {
  // Five timelines of five boards, those of even position ending on Black's move: real heads and passed copies for either side.
  fractal::RelationScratch scratch;
  const BoardSize size{8, 8};
  const BoardRef bare = BoardBuilder(size).publish();
  std::array<std::array<std::size_t, 2>, 12> found{};  // by kind: captures, defences
  std::size_t differing = 0, places = 0, own_turn = 0, other_turn = 0;
  int from = 0;
  for (std::size_t k = 0; k < kKinds.size(); ++k) {
    for (const Colour colour : {Colour::White, Colour::Black}) {
      for (int tl = -2; tl <= 2; ++tl) {
        for (int at = 0; at < 5; ++at) {
          for (int square = 0; square < 64; ++square) {
            for (const int way : {0, 1, 2, 3, 4, 5}) {
              const bool own = way % 2 == 1;
              from = (from + 11) % 64;
              if (tl == 0 && at == 4 && square == from) continue;
              const Piece attacker(kKinds[k], colour);
              const Piece victim(PieceKind::Rook, own ? colour : (colour == Colour::White ? Colour::Black : Colour::White));
              Multiverse mv(size, false);
              for (const int p : {0, 1, -1, 2, -2}) {
                t5d::NewTimeline nt;
                nt.position = p;
                nt.first_half_turn = 2 + (p == 0 ? (square / 8 + at) % 2 : (square + p) & 1);
                if (p != 0) {
                  nt.creator = p > 0 ? Colour::White : Colour::Black;
                  nt.creation_order = p > 0 ? p : -p;
                }
                for (int b = 0; b < 5; ++b) {
                  BoardBuilder board(*bare);
                  if (p == 0 && b == 4) board.put(from, attacker);
                  if (p == tl && b == at) board.put(square, victim);
                  nt.boards.push_back(board.publish());
                }
                mv.add_timeline(std::move(nt));
              }
              const GameState s = turn_start(mv);
              ++(s.to_move() == colour ? own_turn : other_turn);
              const std::vector<Key> want = reference(s, RelationScope::AttacksAndDefences, scratch);
              ++places;
              if (scanned(s, RelationScope::AttacksAndDefences) != want) ++differing;
              for (const Key& f : want) {
                if (f[0] == attacker.code()) ++found[k][own ? 1 : 0];
              }
            }
          }
        }
      }
    }
  }
  CHECK_EQ(differing, std::size_t{0});
  CHECK(own_turn > 10000);
  CHECK(other_turn > 10000);
  std::printf("  %zu placings; captures and defences by kind:", places);
  for (const auto& [captures, defences] : found) {
    std::printf(" %zu/%zu", captures, defences);
    CHECK(captures > 0);
    CHECK(defences > 0);
  }
  std::printf("\n");
}

TEST(relation_scan_gives_the_references_facts_on_made_up_multiverses) {
  Rng rng(20270101);
  fractal::RelationScratch scratch;
  std::size_t facts = 0, en_passant = 0;
  for (int n = 0; n < 20000; ++n) {
    const GameState s = made_up(rng);
    for (const RelationScope scope : {RelationScope::AttacksAndDefences, RelationScope::AttacksAlone}) {
      const std::vector<Key> want = reference(s, scope, scratch);
      facts += want.size();
      for (const Key& f : want) en_passant += static_cast<std::size_t>(f[11]);
      CHECK_EQ(std::to_string(n) + (scanned(s, scope) == want ? "" : " differs"), std::to_string(n));
    }
  }
  std::printf("  20000 multiverses, %zu facts, %zu en-passant captures\n", facts, en_passant);
  CHECK(facts > 1000000);
  CHECK(en_passant > 100);
}

TEST(relation_scan_gives_the_references_evaluation_and_counters) {
  const fractal::Net net = fractal::test_net(1);
  std::size_t evaluations = 0, overflowing = 0, kept = 0;
  for (const RelationScope scope : {RelationScope::AttacksAndDefences, RelationScope::AttacksAlone, RelationScope::None}) {
    for (const bool counting : {false, true}) {
      fractal::Evaluator fast(net, 4096, fractal::EvaluatorOptions{std::nullopt, counting, scope, true});
      fractal::Evaluator slow(net, 4096, fractal::EvaluatorOptions{std::nullopt, counting, scope, false});
      const auto compare = [&](const GameState& s) {
        const fractal::Evaluation a = fast.evaluate(s), b = slow.evaluate(s);
        ++evaluations;
        overflowing += b.counters.relation_overflow > 0 ? std::size_t{1} : std::size_t{0};
        CHECK_EQ(std::to_string(evaluations) + (same_evaluation(a, b) ? "" : " differs"), std::to_string(evaluations));
      };
      for (const Played& game : games()) {
        for (const GameState& s : game.turn_starts) compare(s);
      }
      Rng rng(7);
      for (int n = 0; n < 1500; ++n) compare(made_up(rng, true));
      CHECK_EQ(fast.stats().relations_reused, slow.stats().relations_reused);
      kept += static_cast<std::size_t>(fast.stats().relations_reused);
    }
  }
  std::printf("  %zu evaluations, %zu with rows cut to the bound, %zu on-board parts reused\n", evaluations, overflowing, kept);
  CHECK(overflowing > 20);
  CHECK(kept > 1000);
}

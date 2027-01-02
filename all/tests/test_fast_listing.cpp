// tests/test_fast_listing.cpp - a board's moves listed from its surroundings, read once (class BoardList in
// engine/src/movegen.cpp), against the copied functions that ask for each piece and each direction
// (t5d::generate_moves_plainly): the same moves in the same order. And the generator that is handed the list, against
// one that makes its own, under the default rules by other names.
//
// New code, written for Fractal.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/reuse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"

using namespace t5d;

namespace {

// The options the listing reads, each set or left by a bit of `k`; the last five send it back to the copied functions.
constexpr int kListingOptions = 19;
RuleOptions rules_of(std::uint32_t k) {
  const auto set = [&](int i) { return ((k >> i) & 1) != 0; };
  RuleOptions r;
  if (set(0)) r.brawn_rank_timeline_capture = false;
  if (set(1)) r.double_step_right = DoubleStepRight::HomeRank;
  if (set(2)) r.timeline_double_step = false;
  if (set(3)) r.double_step_over_void = true;
  if (set(4)) r.en_passant_brawns = false;
  if (set(5)) r.brawns_promote = false;
  if (set(6)) r.promotions = PromotionSet::of({PieceKind::Queen, PieceKind::Knight, PieceKind::RoyalQueen});
  if (set(7)) r.castling_empty_between = false;
  if (set(8)) r.castling_destination_test = true;
  if (set(9)) r.castling_rook_path_test = true;
  if (set(10)) r.castling_any_rank = false;
  if (set(11)) r.castling_rook_two_away = false;
  if (set(12)) r.castling_on_optional_boards = false;
  if (set(13)) r.brawn_cross_board_promotion = false;
  if (set(14)) r.sliders_cross_void = true;
  if (set(15)) r.past_self_blocks = false;
  if (set(16)) r.inactive_history_is_destination = false;
  if (set(17)) r.turn_zero_reachable = false;
  if (set(18)) r.earlier_playable_jump_branches = true;
  return r;
}

// Every way in, against the copied functions; the number of moves. Empty `what`: no difference.
std::size_t compare(const GameState& s, std::string& what) {
  MoveList plain, quick, boards;
  generate_moves_plainly(s, plain);
  generate_moves(s, quick);
  if (quick != plain) what = "generate_moves lists other moves";
  for (const TimelineRef& t : s.multiverse().timelines()) append_board_moves(s, t->position(), boards);
  if (boards != plain) what = "append_board_moves lists other moves";
  if (s.rules().castling_on_optional_boards && s.may_move()) {  // the one option append_moves_of has no state for
    boards.clear();
    for (const TimelineRef& t : s.multiverse().timelines()) {
      append_moves_of(s.multiverse(), s.rules(), s.to_move(), t->position(), boards, s.inactive_timelines());
    }
    if (boards != plain) what = "append_moves_of lists other moves";
  }
  return plain.size();
}

// A multiverse of `timelines` timelines about 0, from a few boards to many, on boards of any size. `only`: the one kind
// of the mover's pieces (the others' are of every kind), or every kind.
GameState scattered(std::mt19937& rng, const RuleOptions& rules, int only) {
  const auto pick = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
  const BoardSize size = pick(0, 2) != 0 ? BoardSize{8, 8} : BoardSize{pick(1, 8), pick(1, 8)};
  Multiverse mv(size, false, rules.ruleset_id());
  const int filled = pick(1, 12);  // in 30 squares: thin boards let slides run on, full ones stop them
  const int below = pick(0, 2), above = pick(0, 2);
  // The timelines start together, as those of a game's start do, and run to lengths of their own.
  for (int l = 0; l <= below + above; ++l) {
    const int position = l <= above ? l : above - l;  // 0, 1, .. then -1, -2: contiguous at every step
    NewTimeline t;
    t.position = position;
    t.first_half_turn = 2;
    const int length = pick(1, pick(0, 3) == 0 ? 40 : 9);
    for (int b = 0; b < length; ++b) {
      BoardBuilder builder(size);
      for (int square = 0; square < 64; ++square) {
        if (!size.contains_square(square) || pick(1, 30) > filled) continue;
        const auto colour = pick(0, 1) != 0 ? Colour::White : Colour::Black;
        const auto kind = static_cast<PieceKind>(only >= 0 && pick(0, 2) != 0 ? only : pick(0, kPieceKindCount - 1));
        const bool keeps = kind == PieceKind::Pawn || kind == PieceKind::Rook || kind == PieceKind::King || kind == PieceKind::Brawn;
        builder.put(square, Piece(kind, colour, keeps && pick(0, 1) != 0));
      }
      // An en passant square that is empty: behind it, mostly, a piece that could be the one passed.
      const int square = pick(0, 63);
      if (pick(0, 1) != 0 && size.contains_square(square)) builder.set_en_passant(square);
      t.boards.push_back(builder.publish());
    }
    mv.add_timeline(std::move(t));
  }
  // The side to move is the one the present's board says (T4, T5): one of the two fits.
  mv.set_to_move(Colour::White);
  try {
    return GameState(mv, rules);
  } catch (const std::invalid_argument&) {
    mv.set_to_move(Colour::Black);
    return GameState(std::move(mv), rules);
  }
}

// A generator handed `list`, the state's moves, with the switches `list` and `notest` on, against one with every switch off:
// the first twenty turns, their scores and results, and the nodes spent at each.
bool generators_agree(const GameState& s, const fractal::OptionScorer& scorer, const MoveList& list, std::size_t& turns) {
  const reuse::Switches before = reuse::on;
  const reuse::Switches with = reuse::parse("list+notest"), without = reuse::parse("base");
  SearchBudget budget;
  budget.max_nodes = 4000 + list.size();
  GeneratorExtras extras;
  extras.moves = &list;
  reuse::on = without;
  TurnGenerator plain(s, scorer, TurnUnit::Successors, budget);
  reuse::on = with;
  TurnGenerator quick(s, scorer, TurnUnit::Successors, budget, extras);
  bool same = true;
  for (int n = 0; n < 20 && same; ++n) {
    reuse::on = without;
    const auto a = plain.next();
    reuse::on = with;
    const auto b = quick.next();
    same = a.has_value() == b.has_value() && (!a || (a->moves == b->moves && a->score == b->score && a->result == b->result)) &&
           plain.stats().nodes == quick.stats().nodes && plain.stopped() == quick.stopped();
    if (!a || !b) break;
    ++turns;
  }
  reuse::on = before;
  return same;
}

}  // namespace

// Every turn start of the seeded games, and every state within a few of its turns, under the game's own rules.
TEST(fast_listing_lists_the_games_moves_in_order) {
  std::mt19937 rng(20270101);
  std::size_t states = 0, moves = 0, castlings = 0, passants = 0;
  for (const fractal_test::Played& game : fractal_test::games()) {
    for (std::size_t at = 0; at < game.turn_starts.size(); ++at) {
      GameState s = game.turn_starts[at];
      for (int played = 0; played < 4; ++played) {
        std::string what;
        moves += compare(s, what);
        ++states;
        if (!what.empty()) fractal_test::fail_at(__FILE__, __LINE__, game, at, what);
        if (!s.may_move()) break;
        MoveList list;
        generate_moves(s, list);
        if (list.empty()) break;
        for (const Move& m : list) {
          castlings += static_cast<std::size_t>(m.castle());
          passants += static_cast<std::size_t>(m.en_passant());
        }
        s.apply(list[rng() % list.size()]);
      }
    }
  }
  std::printf("  %zu states, %zu moves, %zu castlings, %zu en passant\n", states, moves, castlings, passants);
  CHECK(states > 2000);
  CHECK(castlings > 0);
  CHECK(passants > 0);
}

// The same positions under every option the listing reads, one at a time and in random sets.
TEST(fast_listing_reads_every_rule_option) {
  std::mt19937 rng(20270102);
  std::size_t states = 0;
  std::vector<std::uint32_t> sets;
  for (int i = 0; i < kListingOptions; ++i) sets.push_back(1u << i);
  for (int i = 0; i < 24; ++i) sets.push_back(static_cast<std::uint32_t>(rng()) & ((1u << 14) - 1));
  for (const fractal_test::Played& game : fractal_test::games()) {
    for (std::size_t at = static_cast<std::size_t>(rng() % 7); at < game.turn_starts.size(); at += 7) {
      for (const std::uint32_t k : sets) {
        std::string what;
        compare(GameState(game.turn_starts[at].multiverse(), rules_of(k)), what);
        ++states;
        if (!what.empty()) fractal_test::fail_at(__FILE__, __LINE__, game, at, what + " under options " + std::to_string(k));
      }
    }
  }
  CHECK(states > 2000);
}

// Scattered pieces on boards of every size, one kind of piece at a time and all together, by both colours.
TEST(fast_listing_agrees_on_scattered_boards) {
  std::mt19937 rng(20270103);
  std::array<std::size_t, static_cast<std::size_t>(kPieceKindCount)> by_kind{};
  std::size_t failures = 0;
  for (int only = -1; only < kPieceKindCount; ++only) {
    for (int i = 0; i < 1500; ++i) {
      const std::uint32_t k = i % 3 == 0 ? 0 : static_cast<std::uint32_t>(rng()) & ((1u << 14) - 1);
      const GameState s = scattered(rng, rules_of(k), only);
      std::string what;
      compare(s, what);
      if (!what.empty() && ++failures <= 5) {
        t5d_test::record_failure(__FILE__, __LINE__, what + ": kind " + std::to_string(only) + ", position " + std::to_string(i) + ", options " + std::to_string(k));
      }
      MoveList list;
      generate_moves(s, list);
      for (const Move& m : list) ++by_kind[static_cast<std::size_t>(index_of(m.piece.kind()))];
    }
  }
  CHECK_EQ(failures, std::size_t{0});
  for (const std::size_t n : by_kind) CHECK(n > 1000);
}

// The default rules under another name - Reversed Royalty's family, promotions of a game's own - read the list handed over
// and skip a play's test as the default rules do (the reuse switches `list` and `notest`): the same turns, scores and nodes.
TEST(fast_listing_the_list_serves_every_family_and_promotion) {
  const fractal::OrderingValues ordering = fractal::ordering_values(fractal::bootstrap_net());
  std::size_t generators = 0, turns = 0, royal = 0, wrong = 0;
  for (const fractal_test::Played& game : fractal_test::games()) {
    const RuleOptions& rules = game.turn_starts.front().rules();
    if (rules == RuleOptions{}) continue;
    for (std::size_t at = 0; at < game.turn_starts.size(); at += 2) {
      const GameState& s = game.turn_starts[at];
      if (s.obligations_met()) continue;
      MoveList list;
      generate_moves(s, list);
      const fractal::OptionScorer scorer(s, ordering, fractal::ScoreRole::Below);
      if (!scorer.fits()) continue;
      if (!generators_agree(s, scorer, list, turns)) ++wrong;
      ++generators;
      royal += rules.family == RuleFamily::ReversedRoyalty ? 1 : 0;
    }
  }
  std::printf("  %zu generators, %zu of Reversed Royalty, %zu turns\n", generators, royal, turns);
  CHECK_EQ(wrong, std::size_t{0});
  CHECK(generators > 200);
  CHECK(royal > 20);
}

// Under rules that change more than the name, the switches change nothing either: the list is not read where the generator's own
// differs from it (castlings that wait for their board, an inactive timeline's history), nor a play left untested where the
// rules ask more of it. Each such option by itself, and castling's with the two that can make a board mandatory in the turn.
TEST(fast_listing_the_switches_leave_other_rules_alone) {
  const fractal::OrderingValues ordering = fractal::ordering_values(fractal::bootstrap_net());
  std::vector<RuleOptions> others(13);
  others[0].castling_on_optional_boards = false;
  others[1].castling_on_optional_boards = false;
  others[1].play_activates = true;
  others[2].castling_on_optional_boards = false;
  others[2].mandatory = MandatoryBoards::AllActive;
  others[3].inactive_history_is_destination = false;
  others[4].turn_zero_reachable = false;
  others[5].earlier_playable_jump_branches = true;
  others[6].moves_after_shift = false;
  others[7].mandatory = MandatoryBoards::AllActive;
  others[8].activation = ActivationRule::Consecutive;
  others[9].sliders_cross_void = true;
  others[10].past_self_blocks = false;
  others[11].jumps_keep_unmoved = true;
  others[12].reactivation = Reactivation::Deferred;
  std::size_t generators = 0, turns = 0, shorter = 0;
  for (const fractal_test::Played& game : fractal_test::games()) {
    for (std::size_t k = 0; k < others.size(); ++k) {
      for (std::size_t at = 0; at < game.turn_starts.size(); ++at) {
        if (k > 3 && at % 6 != k % 6) continue;  // the first four: every turn start whose list is the shorter one, too
        const GameState s(game.turn_starts[at].multiverse(), others[k]);
        if (s.obligations_met()) continue;
        MoveList list, open;
        generate_moves(s, list);
        RuleOptions relaxed = others[k];
        relaxed.castling_on_optional_boards = true;
        relaxed.inactive_history_is_destination = true;
        generate_moves(GameState(s.multiverse(), relaxed), open);
        const bool fewer = list.size() != open.size();
        if (at % 6 != k % 6 && !fewer) continue;
        shorter += static_cast<std::size_t>(fewer);
        const fractal::OptionScorer scorer(s, ordering, fractal::ScoreRole::Below);
        if (!scorer.fits()) continue;
        if (!generators_agree(s, scorer, list, turns)) {
          fractal_test::fail_at(__FILE__, __LINE__, game, at, "the switches change a generator under rules " + std::to_string(k));
        }
        ++generators;
      }
    }
  }
  std::printf("  %zu generators, %zu of them with a list shorter than the generator's own, %zu turns\n", generators, shorter, turns);
  CHECK(generators > 1000);
  CHECK(shorter > 10);
}

// tests/test_mates_in_one.cpp - the tests of NM16's first clause, every mate in one in the start
// games found at depth one: the library of `fractal-searchcheck --mates` (tools/bench/
// mates_in_one.hpp, whose header comment defines what is tested here; docs/SPEC.md 12.1, NM16).
//
// New code, written for Fractal from the spec's text, the rulebook and the session's brief. It
// reads the copied engine through its public headers, the hand-built positions of
// tests/search_reference.hpp and tests/mate_positions.hpp, and the self-play tool's library for
// the record games; it implements no rule, and takes no position or test from any other
// implementation or engine. The positions built here are written from the rulebook, and each case
// first proves the property it rests on from the turn generator and the detector, so that a change
// in the engine cannot leave the case testing nothing. No case starts a thread, depends on timing,
// or writes a file under a fixed name (tests/own_dir.hpp).
//
// THE POSITIONS built here (one board unless said; White to move at half-turn 2 of timeline 0):
//  - ONE BOARD: search_reference.hpp's mate in one (White Kc6, Qb1; Black Ka8): Qb1-b7 mates.
//  - A JUMP: two timelines, both White's to play at half-turn 2. Timeline 0: White Ka1, Qc7, Black
//    Kh1; timeline +1: Black Ka8, White Kc6. The queen's move from (0, c7) to (+1, b7) - one step
//    across timelines and one along the file - checks on +1, the king on c6 guarding it, and covers
//    every square the king could step to, on +1 and on timeline 0 (one step on each axis it
//    changes); it plays both boards. The position has four more mates, none travelling: the queen
//    to a7, b7 or b8 of timeline 0, from where it attacks (+1, a8) across timelines, with a king
//    move on +1. The case asks the search about the jump's own successor.
//  - SEVERAL BOARDS: timeline 0 the one-board mate, timeline +1 (White's to play too) White Kh1 and
//    Black Kh8: every turn plays both boards, so the mating turn holds two moves.
//  - A QUIET MOVE ORDERED LATE: the one-board mate with a Black pawn on d3 and a Black knight on e1,
//    which the queen can take: the search's root orders the captures first (spec 5.3's bands), and
//    the quiet Qb1-b7 after them.
//  - A CHECK, NO MATE: White Ka1, Rb1; Black Kh8, pawn g7. Rb1-b8 and Rb1-h1 give check; the king
//    escapes each.
//  - A STALEMATE, NO MATE: White Kf7, Bh5; Black Kh8. Bh5-g6 leaves Black no legal turn and not in
//    check (rulebook C5); no White turn mates.
//  - ALREADY MATED: mate_positions.hpp's checkmate, Black to move with no legal turn.
//  - A ROOT TOO WIDE FOR ITS BUDGET: four timelines, all White's to play at half-turn 2: timeline 0
//    the one-board mate, and timelines +1, -1 and +2 each White Qa1, Rb2, Ke4 and Black Kh8. Every
//    turn plays all four boards, so the turns are the products of the boards' moves, more than the
//    search's root generator reaches within its node budget; the search's root stops after it has
//    met a mating turn, and its proven win at distance 1 is a LOWER bound.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "mates_in_one.hpp"
#include "mate_positions.hpp"
#include "own_dir.hpp"
#include "search_reference.hpp"
#include "selfplay.hpp"
#include "t5d/check.hpp"
#include "t5d/movegen.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "test_framework.hpp"

namespace {

namespace fm = fractal_mates;
namespace sp = fractal::selfplay;
using fractal_search_test::B;
using fractal_search_test::boot;
using fractal_search_test::pc;
using fractal_search_test::W;
using fractal_test::board_of;
using t5d::GameState;
using t5d::Move;
using t5d::PieceKind;

// ---- the positions -------------------------------------------------------------------------------

GameState two_present(t5d::BoardRef zero, t5d::BoardRef plus_one) {
  t5d::Multiverse mv(t5d::BoardSize{}, false);
  mv.add_timeline(t5d::NewTimeline{0, 2, {std::move(zero)}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(t5d::NewTimeline{1, 2, {std::move(plus_one)}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

GameState one_board() { return fractal_search_test::mate_in_one(); }

// The one-board mate's board alone (White Kc6, Qb1; Black Ka8).
t5d::BoardRef one_board_mate_board() {
  return board_of({{"c6", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}});
}

GameState by_a_jump() {
  return two_present(board_of({{"a1", pc(PieceKind::King, W)}, {"c7", pc(PieceKind::Queen, W)}, {"h1", pc(PieceKind::King, B)}}),
                     board_of({{"a8", pc(PieceKind::King, B)}, {"c6", pc(PieceKind::King, W)}}));
}

GameState on_two_boards() {
  return two_present(board_of({{"c6", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}}),
                     board_of({{"h1", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}}));
}

GameState quiet_late() {
  return fractal_test::single_line(2, {board_of({{"c6", pc(PieceKind::King, W)},
                                                 {"b1", pc(PieceKind::Queen, W)},
                                                 {"a8", pc(PieceKind::King, B)},
                                                 {"d3", pc(PieceKind::Pawn, B)},
                                                 {"e1", pc(PieceKind::Knight, B)}})});
}

GameState check_no_mate() {
  return fractal_test::single_line(2, {board_of({{"a1", pc(PieceKind::King, W)},
                                                 {"b1", pc(PieceKind::Rook, W)},
                                                 {"h8", pc(PieceKind::King, B)},
                                                 {"g7", pc(PieceKind::Pawn, B)}})});
}

GameState stalemate_no_mate() {
  return fractal_test::single_line(
      2, {board_of({{"f7", pc(PieceKind::King, W)}, {"h5", pc(PieceKind::Bishop, W)}, {"h8", pc(PieceKind::King, B)}})});
}

GameState too_wide_for_the_root() {
  const auto extra = []() {
    return board_of({{"a1", pc(PieceKind::Queen, W)}, {"b2", pc(PieceKind::Rook, W)}, {"e4", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}});
  };
  t5d::Multiverse mv(t5d::BoardSize{}, false);
  mv.add_timeline(t5d::NewTimeline{0, 2, {one_board_mate_board()}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(t5d::NewTimeline{1, 2, {extra()}, W, 1, std::nullopt});
  mv.add_timeline(t5d::NewTimeline{-1, 2, {extra()}, B, 2, std::nullopt});
  mv.add_timeline(t5d::NewTimeline{2, 2, {extra()}, W, 3, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// ---- what a case rests on, from the generator and the detector alone ---------------------------

struct Facts {
  std::size_t turns = 0;
  std::size_t mating = 0;      // successors the detector calls checkmate
  std::size_t stalemating = 0; // successors it calls stalemate
  std::size_t checking = 0;    // successors in check
  std::size_t first_mate = 0;  // the first mating turn's place in the generator's order (1 = first; 0: none)
  std::size_t checking_to_first_mate = 0;  // successors in check up to it, it included
  std::vector<std::vector<Move>> mates;
  std::vector<std::vector<Move>> stalemates;
  std::vector<std::vector<Move>> others;  // turns that neither mate nor stalemate
};

class Zero final : public t5d::TurnScorer {
 public:
  double leave(int) const override { return 0; }
  double move(const Move&, int) const override { return 0; }
};

// Every legal turn of `s` and its successor's verdict, with budgets far above these positions' needs.
Facts facts_of(const GameState& s) {
  Facts f;
  const Zero zero;
  t5d::TurnGenerator gen(s, zero, t5d::TurnUnit::Successors, t5d::SearchBudget::nodes(1000000));
  while (std::optional<t5d::GeneratedTurn> t = gen.next()) {
    ++f.turns;
    if (t5d::in_check(t->result)) ++f.checking;
    const t5d::MateResult r = t5d::detect_mate(t->result, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(1000000));
    if (r.verdict == t5d::Outcome::Unknown) throw std::runtime_error("facts_of: the detector did not decide");
    if (r.verdict == t5d::Outcome::Checkmate) {
      if (f.mating == 0) {
        f.first_mate = f.turns;
        f.checking_to_first_mate = f.checking;
      }
      ++f.mating;
      f.mates.push_back(t->moves);
    } else if (r.verdict == t5d::Outcome::Stalemate) {
      ++f.stalemating;
      f.stalemates.push_back(t->moves);
    } else {
      f.others.push_back(t->moves);
    }
  }
  if (!gen.exhausted()) throw std::runtime_error("facts_of: the generator did not exhaust");
  return f;
}

// The default search as the tool makes it, but for the root's mate check (search.hpp): these cases read what the root's own
// search does at a mate in one, its children and its node's end, and the check would answer with no root searched. The
// program's cases, and mates_the_default_search_answers_with_the_roots_mate_check, have it on.
fractal::SearchOptions default_search() {
  fractal::SearchOptions o;
  o.eval_cache = 16384;
  o.root_mate_check = false;
  return o;
}

// The default search whole, as the program has it.
fractal::SearchOptions program_search() {
  fractal::SearchOptions o = default_search();
  o.root_mate_check = true;
  return o;
}

std::string turn_text(const std::vector<Move>& t) { return fractal::write_turn(t); }

// The examination of a position the case says has a mate in one: the facts first, then the tool.
fm::Verdict examined(const GameState& s, const fm::Budgets& b = {}, fm::Seams seams = {}) {
  fm::Examiner ex(boot(), default_search(), b, std::move(seams));
  return ex.examine(s);
}

// ---- found at depth one ------------------------------------------------------------------------

void check_found(const char* name, const GameState& s, const Facts& f, const fm::Verdict& v) {
  CHECK(f.mating >= 1);
  CHECK(v.enumeration.existence == fm::Existence::Mate);
  CHECK(v.look.claims);
  CHECK(v.look.turn_check == fm::TurnCheck::Mates);
  CHECK(v.cls == fm::Class::Found);
  CHECK_EQ(v.look.depth, fm::kDepth);
  CHECK_EQ(v.look.iterations, std::size_t{1});
  // The outcome in the search's own terms: mating at distance 1 (the mated node at ply 1).
  CHECK_EQ(v.look.result.value, fractal::mating_at(1));
  CHECK(fractal::proves_win(v.look.result));
  // The witness is one of the facts' mating turns, and the search's turn is one too.
  bool witness_mates = false;
  bool turn_mates = false;
  for (const std::vector<Move>& m : f.mates) {
    if (m == v.enumeration.witness) witness_mates = true;
    if (v.look.turn && m == *v.look.turn) turn_mates = true;
  }
  CHECK(witness_mates);
  CHECK(turn_mates);
  // The witness's child, as the search left it: a q-root in check, its generator exhausted with no
  // turn, mated at ply 1, exact and proven.
  CHECK(v.look.witness_child_met);
  CHECK(v.look.witness_child_result == (fractal::SearchResult{fractal::mated_at(1), fractal::Bound::Exact, true}));
  CHECK_EQ(v.look.witness_child_in_check, 1);
  CHECK(v.look.witness_child_end == fractal::NodeEnd::Exhausted);
  (void)s;
  std::printf("  %s: %zu turns, %zu mate; the witness %s, the search's turn %s, %s (%s, %s), the witness's child root child %llu, "
              "%s, in check, mated at ply 1\n",
              name, f.turns, f.mating, turn_text(v.enumeration.witness).c_str(), v.look.turn ? turn_text(*v.look.turn).c_str() : "none",
              fm::class_name(v.cls), fractal::bound_name(v.look.result.bound), v.look.result.proven ? "proven" : "not proven",
              static_cast<unsigned long long>(v.look.witness_child_index), fractal::node_end_name(v.look.witness_child_end));
  // Not vacuous: the root had turns that do not mate to pass over, and the witness's child was met.
  CHECK(f.turns > f.mating);
  CHECK(v.look.root_searched >= 1);
}

// The enumeration stopped at its first witness: it yielded exactly the turns up to the first mating
// one in the generator's own order, and asked the detector of exactly the successors in check among
// them.
void check_first_witness(const Facts& f, const fm::Enumeration& e) {
  REQUIRE(f.first_mate >= 1);
  CHECK_EQ(e.turns, static_cast<std::uint64_t>(f.first_mate));
  CHECK_EQ(e.in_check, static_cast<std::uint64_t>(f.checking_to_first_mate));
  CHECK_EQ(e.detector_calls, static_cast<std::uint64_t>(f.checking_to_first_mate));
}

TEST(mates_a_mate_on_one_board_is_found_at_depth_one) {
  const GameState s = one_board();
  const Facts f = facts_of(s);
  REQUIRE(f.mating == 1);
  const fm::Verdict v = examined(s);
  check_first_witness(f, v.enumeration);
  check_found("one board", s, f, v);
}

TEST(mates_the_default_search_answers_with_the_roots_mate_check) {
  // The same three mates by one move with the check on, as the program has it: found, a claim with a lower bound, no child of
  // the root met, and the mate confirmed by the second judge. And a mate of two moves, which the check cannot give.
  fm::Examiner ex(boot(), program_search(), {});
  int by_check = 0;
  for (const GameState& s : {one_board(), by_a_jump(), quiet_late()}) {
    const fm::Verdict v = ex.examine(s);
    CHECK(v.cls == fm::Class::Found);
    CHECK(v.look.result == (fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Lower, true}));
    CHECK(!v.look.witness_child_met);
    CHECK_EQ(v.look.counters.nodes, std::uint64_t{0});
    CHECK(v.look.judge == fm::Judge::NoTurn);
    ++by_check;
  }
  const fm::Verdict two = ex.examine(on_two_boards());
  CHECK(two.cls == fm::Class::Found);
  CHECK(two.look.result.bound == fractal::Bound::Exact);
  CHECK(two.look.witness_child_met);
  CHECK(two.look.judge == fm::Judge::NoTurn);
  std::printf("  %d mates by one move found by the check, LOWER, no node; one of two moves by the search; each confirmed by the second judge\n", by_check);
}

TEST(mates_a_mate_by_a_jump_is_found_at_depth_one) {
  const GameState s = by_a_jump();
  const Facts f = facts_of(s);
  // Exactly one mating turn travels: one of its moves leaves its timeline.
  std::vector<std::vector<Move>> travelling;
  for (const std::vector<Move>& m : f.mates) {
    for (const Move& x : m) {
      if (x.from_timeline != x.to_timeline) {
        travelling.push_back(m);
        break;
      }
    }
  }
  REQUIRE(travelling.size() == 1);
  REQUIRE(travelling.front().size() == 1);
  // The search, asked with the jump as the witness: the jump's child is met at ply 1, a q-root in
  // check whose generator is exhausted with no turn - mated at ply 1, exact and proven.
  GameState after = s;
  after.apply(travelling.front().front());
  after.submit();
  fm::Examiner ex(boot(), default_search(), {});
  const fm::SearchLook k = ex.look(s, after);
  CHECK(k.witness_child_met);
  CHECK(k.witness_child_result == (fractal::SearchResult{fractal::mated_at(1), fractal::Bound::Exact, true}));
  CHECK_EQ(k.witness_child_in_check, 1);
  CHECK(k.witness_child_end == fractal::NodeEnd::Exhausted);
  CHECK(k.claims);
  CHECK(k.turn_check == fm::TurnCheck::Mates);
  fm::Verdict jump;
  jump.enumeration.existence = fm::Existence::Mate;
  jump.enumeration.witness = travelling.front();
  jump.enumeration.successor = after;
  jump.look = k;
  jump.cls = fm::classify(jump.enumeration, jump.look);
  check_found("a jump", s, f, jump);
  // And the tool's own examination, stopped at its first witness.
  const fm::Verdict own = examined(s);
  CHECK(own.cls == fm::Class::Found);
  check_first_witness(f, own.enumeration);
}

TEST(mates_a_mate_by_a_turn_of_two_boards_moves_is_found_at_depth_one) {
  const GameState s = on_two_boards();
  const Facts f = facts_of(s);
  REQUIRE(f.mating >= 1);
  for (const std::vector<Move>& m : f.mates) REQUIRE(m.size() == 2);
  const fm::Verdict v = examined(s);
  CHECK_EQ(v.enumeration.witness.size(), std::size_t{2});
  check_first_witness(f, v.enumeration);
  check_found("two boards", s, f, v);
}

TEST(mates_a_quiet_mate_ordered_after_the_captures_is_found_at_depth_one) {
  const GameState s = quiet_late();
  const Facts f = facts_of(s);
  REQUIRE(f.mating == 1);
  REQUIRE(f.mates.front().size() == 1);
  REQUIRE(!f.mates.front().front().capture());
  std::size_t captures = 0;
  for (const std::vector<Move>& m : f.others) {
    if (m.size() == 1 && m.front().capture()) ++captures;
  }
  REQUIRE(captures >= 2);
  const fm::Verdict v = examined(s);
  // The root searched children before the mating one: the captures, ordered first.
  CHECK(v.look.witness_child_index > captures);
  check_first_witness(f, v.enumeration);
  check_found("a quiet mate after the captures", s, f, v);
}

// ---- no mate in one --------------------------------------------------------------------------------

TEST(mates_a_check_that_does_not_mate_is_no_mate_in_one) {
  const GameState s = check_no_mate();
  const Facts f = facts_of(s);
  REQUIRE(f.mating == 0);
  REQUIRE(f.checking >= 2);
  const fm::Verdict v = examined(s);
  CHECK(v.enumeration.existence == fm::Existence::None);
  CHECK_EQ(v.enumeration.turns, static_cast<std::uint64_t>(f.turns));
  CHECK_EQ(v.enumeration.in_check, static_cast<std::uint64_t>(f.checking));
  CHECK_EQ(v.enumeration.detector_calls, static_cast<std::uint64_t>(f.checking));
  CHECK(!v.look.claims);
  CHECK(v.cls == fm::Class::NoMate);
  std::printf("  a check, no mate: %zu turns, %zu in check, each put to the detector; %s, the search %s\n", f.turns, f.checking,
              fm::existence_name(v.enumeration.existence), fm::class_name(v.cls));
  // Not vacuous: the checks were put to the detector, and each was decided.
  CHECK(v.enumeration.detector_calls >= 2);
  CHECK_EQ(v.enumeration.detector_undecided, std::uint64_t{0});
}

TEST(mates_a_stalemating_turn_is_not_a_mate) {
  const GameState s = stalemate_no_mate();
  const Facts f = facts_of(s);
  REQUIRE(f.mating == 0);
  REQUIRE(f.stalemating >= 1);
  const fm::Verdict v = examined(s);
  CHECK(v.enumeration.existence == fm::Existence::None);
  CHECK(v.enumeration.witness.empty());
  CHECK(v.cls == fm::Class::NoMate);
  // The detector, through the seam, calling a successor in check a stalemate: still no mate.
  fm::Seams lying;
  lying.in_check = [](const GameState&) { return true; };
  lying.detect_mate = [](const GameState& g, t5d::Detector d, const t5d::SearchBudget& b) {
    t5d::MateResult r = t5d::detect_mate(g, d, b);
    if (r.verdict == t5d::Outcome::Checkmate) r.verdict = t5d::Outcome::Stalemate;
    return r;
  };
  const fm::Enumeration e = fm::enumerate(one_board(), {}, lying);
  CHECK(e.existence == fm::Existence::None);
  CHECK(e.detector_calls >= 1);
  // A planted claim whose turn stalemates: a false mate, never found.
  const std::vector<Move> stalemating = f.stalemates.front();
  fm::Seams planted;
  planted.on_outcome = [stalemating](fractal::SearchOutcome& out) {
    out.result = fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Exact, true};
    out.turn = stalemating;
  };
  const fm::Verdict p = examined(s, {}, planted);
  CHECK(p.look.claims);
  CHECK(p.look.turn_check == fm::TurnCheck::NotMate);
  CHECK(p.cls == fm::Class::FalseMate);
  std::printf("  a stalemate, no mate: %zu turns, %zu stalemate (%s); a detector's stalemate in check: %s; a claimed mate whose "
              "turn stalemates: %s, %s\n",
              f.turns, f.stalemating, turn_text(stalemating).c_str(), fm::existence_name(e.existence), fm::turn_check_name(p.look.turn_check),
              fm::class_name(p.cls));
  // Not vacuous: a stalemating turn was among the turns enumerated, and the seams were called.
  CHECK(v.enumeration.turns >= f.stalemating + 1);
  CHECK(e.detector_calls >= 1);
}

TEST(mates_a_position_already_mated_has_no_turn_and_no_mate_in_one) {
  const GameState s = fractal_test::hand_built_checkmate();
  const t5d::MateResult r = t5d::detect_mate(s, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(1000000));
  REQUIRE(r.verdict == t5d::Outcome::Checkmate);
  const fm::Verdict v = examined(s);
  CHECK_EQ(v.enumeration.turns, std::uint64_t{0});
  CHECK(v.enumeration.existence == fm::Existence::None);
  CHECK(!v.look.turn);
  CHECK(!v.look.claims);
  CHECK(v.look.result == (fractal::SearchResult{fractal::mated_at(0), fractal::Bound::Exact, true}));
  CHECK(v.cls == fm::Class::NoMate);
  std::printf("  already mated: no turn, %s; the search mated at ply 0, %s\n", fm::existence_name(v.enumeration.existence), fm::class_name(v.cls));
  // Not vacuous: the search returned a proven verdict of its own.
  CHECK(v.look.result.proven);
}

// ---- undecided ---------------------------------------------------------------------------------------

TEST(mates_undecided_by_the_enumerations_budget) {
  fm::Budgets b;
  b.generator_nodes = 1;
  const fm::Verdict v = examined(one_board(), b);
  CHECK(v.enumeration.existence == fm::Existence::UndecidedGenerator);
  CHECK(v.enumeration.generator_stop == fractal::BudgetStop::Nodes);
  CHECK(v.cls == fm::Class::Undecided);
  // The search still claims and its turn mates: undecided, the search's mate confirmed.
  CHECK(v.look.claims);
  CHECK(v.look.turn_check == fm::TurnCheck::Mates);
  fm::Tally t;
  fm::add(t, fm::Position{one_board(), "here", 1}, v);
  CHECK_EQ(t.undecided_generator, std::size_t{1});
  CHECK_EQ(t.undecided_search_confirmed, std::size_t{1});
  CHECK_EQ(t.with_mate, std::size_t{0});
  CHECK_EQ(t.by_class[static_cast<std::size_t>(fm::Class::Found)], std::size_t{0});
  CHECK_EQ(fm::finding_count(t), std::size_t{0});
  // By positions held, alike.
  fm::Budgets held;
  held.generator_stored = 1;
  const fm::Enumeration e = fm::enumerate(fm::Position{check_no_mate(), "", 1}.state, held);
  CHECK(e.existence == fm::Existence::UndecidedGenerator);
  CHECK(e.generator_stop == fractal::BudgetStop::Positions);
  // A generator that throws (its scorer is asked of a state that is no turn start).
  GameState mid = check_no_mate();
  t5d::MoveList moves;
  t5d::generate_moves(mid, moves);
  mid.apply(moves[0]);
  const fm::Enumeration thrown = fm::enumerate(mid, {});
  CHECK(thrown.generator_failed);
  CHECK(thrown.existence == fm::Existence::UndecidedGenerator);
  std::printf("  the enumeration's budget: 1 node, %s, the search's mate confirmed: %zu; 1 position held: stopped by %s; a generator "
              "that threw: %s\n",
              fm::existence_name(v.enumeration.existence), t.undecided_search_confirmed, fractal::budget_stop_name(e.generator_stop),
              fm::existence_name(thrown.existence));
  // Not vacuous: each budget stopped its generator, and the thrown one was caught.
  CHECK(v.enumeration.generator_stop != fractal::BudgetStop::None);
  CHECK(e.generator_stop != fractal::BudgetStop::None);
}

TEST(mates_undecided_by_a_detectors_budget) {
  fm::Budgets b;
  b.detector_nodes = 1;
  const fm::Verdict v = examined(one_board(), b);
  CHECK(v.enumeration.existence == fm::Existence::UndecidedDetector);
  CHECK(v.enumeration.detector_undecided >= 1);
  CHECK(v.enumeration.generator_stop == fractal::BudgetStop::None);
  CHECK(v.cls == fm::Class::Undecided);
  // The search's turn undecided by the detector, the enumeration's witness found: undecided, its
  // own cause.
  fm::Seams stopped;
  stopped.detect_mate = &fractal_search_test::stopped_detector;
  fm::Examiner ex(boot(), default_search(), {}, stopped);
  fm::Verdict w;
  w.enumeration = fm::enumerate(one_board(), {});
  w.look = ex.look(one_board(), w.enumeration.successor);
  w.cls = fm::classify(w.enumeration, w.look);
  CHECK(w.enumeration.existence == fm::Existence::Mate);
  CHECK(w.look.turn_check == fm::TurnCheck::Undecided);
  CHECK(w.cls == fm::Class::Undecided);
  fm::Tally t;
  fm::add(t, fm::Position{one_board(), "a", 1}, v);
  fm::add(t, fm::Position{one_board(), "b", 1}, w);
  CHECK_EQ(t.undecided_detector, std::size_t{1});
  CHECK_EQ(t.undecided_search_turn, std::size_t{1});
  CHECK_EQ(t.with_mate, std::size_t{1});
  CHECK_EQ(t.by_class[static_cast<std::size_t>(fm::Class::Undecided)], std::size_t{2});
  CHECK_EQ(fm::finding_count(t), std::size_t{0});
  // A stop by nodes is no stop by the memory ceiling.
  CHECK_EQ(t.detector_memory_stops, std::uint64_t{0});
  CHECK_EQ(t.generator_memory_stops, std::size_t{0});
  // A detector the memory ceiling stopped (through the seam), in the enumeration and in the turn
  // check: counted apart, once each; and an enumeration's generator stopped by it, once.
  fm::Seams ceiling;
  ceiling.detect_mate = [](const GameState&, t5d::Detector, const t5d::SearchBudget&) {
    t5d::MateResult r;
    r.verdict = t5d::Outcome::Unknown;
    r.stats.stopped_by_budget = true;
    r.stats.stopped_by_memory = true;
    return r;
  };
  fm::Examiner mx(boot(), default_search(), {}, ceiling);
  fm::Verdict m;
  m.enumeration = fm::enumerate(one_board(), {}, ceiling);
  m.look = mx.look(one_board(), m.enumeration.successor);
  m.cls = fm::classify(m.enumeration, m.look);
  CHECK(m.enumeration.existence == fm::Existence::UndecidedDetector);
  CHECK_EQ(m.enumeration.detector_memory_stops, m.enumeration.detector_undecided);
  CHECK(m.look.turn_check_memory_stop);
  fm::Verdict g = v;
  g.enumeration.generator_stop = fractal::BudgetStop::Memory;
  fm::Tally mt;
  fm::add(mt, fm::Position{one_board(), "m", 1}, m);
  fm::add(mt, fm::Position{one_board(), "g", 1}, g);
  CHECK_EQ(mt.detector_memory_stops, m.enumeration.detector_undecided + 1);
  CHECK_EQ(mt.generator_memory_stops, std::size_t{1});
  std::printf("  a detector's budget: 1 node, %s (%llu successors undecided); the search's turn undecided: %s; the memory ceiling: "
              "%llu detector stops, %zu generator stop, counted apart\n",
              fm::existence_name(v.enumeration.existence), static_cast<unsigned long long>(v.enumeration.detector_undecided), fm::class_name(w.cls),
              static_cast<unsigned long long>(mt.detector_memory_stops), mt.generator_memory_stops);
  // Not vacuous: the detector was asked and left a successor undecided.
  CHECK(v.enumeration.detector_calls >= 1);
}

// ---- false mates and misses ---------------------------------------------------------------------------

TEST(mates_a_planted_claim_where_no_turn_mates_is_a_false_mate) {
  const GameState s = check_no_mate();
  REQUIRE(facts_of(s).mating == 0);
  fm::Seams planted;
  planted.on_outcome = [](fractal::SearchOutcome& out) { out.result = fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Lower, true}; };
  const fm::Verdict v = examined(s, {}, planted);
  CHECK(v.enumeration.existence == fm::Existence::None);
  CHECK(v.look.claims);
  CHECK(v.look.turn_check == fm::TurnCheck::NotMate);
  CHECK(v.cls == fm::Class::FalseMate);
  fm::Tally t;
  fm::add(t, fm::Position{s, "the check", 4}, v);
  CHECK_EQ(t.by_class[static_cast<std::size_t>(fm::Class::FalseMate)], std::size_t{1});
  CHECK_EQ(t.false_mate_no_mate, std::size_t{1});
  CHECK_EQ(fm::finding_count(t), std::size_t{1});
  REQUIRE(t.findings.size() == 1);
  CHECK(t.findings.front().find("FALSE MATE at the check") == 0);
  const fractal_searchcheck::Closing c = fm::close(t, std::nullopt);
  CHECK_EQ(c.status, 1);
  CHECK_EQ(c.findings_line, std::string("findings: 1"));
  // A claim at distance 2 is no claim of a mate in one.
  fm::Seams far;
  far.on_outcome = [](fractal::SearchOutcome& out) { out.result = fractal::SearchResult{fractal::mating_at(2), fractal::Bound::Exact, true}; };
  const fm::Verdict d2 = examined(s, {}, far);
  CHECK(!d2.look.claims);
  CHECK(d2.cls == fm::Class::NoMate);
  // An unproven mate score is no claim.
  fm::Seams unproven;
  unproven.on_outcome = [](fractal::SearchOutcome& out) { out.result = fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Exact, false}; };
  CHECK(!examined(s, {}, unproven).look.claims);
  std::printf("  a planted mate in one where none exists: %s, status %d; at distance 2 and unproven: no claim\n", fm::class_name(v.cls), c.status);
  // Not vacuous: the enumeration ran to the end and saw every turn.
  CHECK(v.enumeration.turns >= 2);
}

TEST(mates_a_claimed_turn_that_does_not_replay_or_does_not_mate_is_a_false_mate) {
  const GameState s = one_board();
  // A turn of another position: its first move is not pseudo-legal here (no piece on h5).
  const Facts other = facts_of(stalemate_no_mate());
  REQUIRE(!other.stalemates.empty());
  const std::vector<Move> foreign = other.stalemates.front();
  REQUIRE(!t5d::is_pseudo_legal(s, foreign.front()));
  fm::Seams illegal;
  illegal.on_outcome = [foreign](fractal::SearchOutcome& out) { out.turn = foreign; };
  const fm::Verdict v = examined(s, {}, illegal);
  CHECK(v.enumeration.existence == fm::Existence::Mate);
  CHECK(v.look.turn_check == fm::TurnCheck::DoesNotReplay);
  CHECK(v.cls == fm::Class::FalseMate);
  // The mating move bent out of shape: the queen from b1 to c3, a knight's step, applied without
  // complaint by the state but not pseudo-legal.
  const Facts f0 = facts_of(s);
  REQUIRE(f0.mates.size() == 1);
  Move bent = f0.mates.front().front();
  bent.to_square = static_cast<std::int8_t>(fractal_test::sq("c3"));
  REQUIRE(!t5d::is_pseudo_legal(s, bent));
  fm::Seams crooked;
  crooked.on_outcome = [bent](fractal::SearchOutcome& out) { out.turn = std::vector<Move>{bent}; };
  const fm::Verdict c = examined(s, {}, crooked);
  CHECK(c.look.turn_check == fm::TurnCheck::DoesNotReplay);
  CHECK(c.cls == fm::Class::FalseMate);
  fm::Seams none;
  none.on_outcome = [](fractal::SearchOutcome& out) { out.turn.reset(); };
  const fm::Verdict n = examined(s, {}, none);
  CHECK(n.look.turn_check == fm::TurnCheck::DoesNotReplay);
  CHECK(n.cls == fm::Class::FalseMate);
  // A legal turn that does not mate, claimed as a mate.
  const Facts f = facts_of(s);
  REQUIRE(!f.others.empty());
  const std::vector<Move> quiet = f.others.front();
  fm::Seams wrong;
  wrong.on_outcome = [quiet](fractal::SearchOutcome& out) { out.turn = quiet; };
  const fm::Verdict q = examined(s, {}, wrong);
  CHECK(q.look.turn_check == fm::TurnCheck::NotMate);
  CHECK(q.cls == fm::Class::FalseMate);
  fm::Tally t;
  fm::add(t, fm::Position{s, "x", 1}, v);
  fm::add(t, fm::Position{s, "y", 1}, q);
  CHECK_EQ(t.false_mate_turn, std::size_t{2});
  CHECK_EQ(t.false_mate_no_mate, std::size_t{0});
  CHECK_EQ(t.with_mate, std::size_t{2});
  std::printf("  a claimed turn of another position: %s; the queen's knight step: %s; none: %s; legal and not mating (%s): %s\n",
              fm::turn_check_name(v.look.turn_check), fm::turn_check_name(c.look.turn_check),
              fm::turn_check_name(n.look.turn_check), turn_text(quiet).c_str(), fm::class_name(q.cls));
  // Not vacuous: four claims were planted and four turn checks made.
  CHECK(v.look.claims && c.look.claims && n.look.claims && q.look.claims);
}

TEST(mates_a_witness_is_replayed_whole_before_it_counts) {
  const GameState s = one_board();
  const Facts f = facts_of(s);
  REQUIRE(f.mates.size() == 1);
  REQUIRE(!f.others.empty());
  // The witness bent out of shape (the queen from b1 to c3, not pseudo-legal): it does not replay.
  fm::Seams bent;
  bent.on_witness = [](std::vector<Move>& moves) { moves.front().to_square = static_cast<std::int8_t>(fractal_test::sq("c3")); };
  const fm::Enumeration b = fm::enumerate(s, {}, bent);
  CHECK_EQ(b.witness_rejected, std::uint64_t{1});
  CHECK(b.existence == fm::Existence::None);
  CHECK(b.witness.empty());
  // The witness swapped for a legal turn that does not mate: it replays, to another successor.
  const std::vector<Move> other = f.others.front();
  fm::Seams swapped;
  swapped.on_witness = [other](std::vector<Move>& moves) { moves = other; };
  const fm::Enumeration w = fm::enumerate(s, {}, swapped);
  CHECK_EQ(w.witness_rejected, std::uint64_t{1});
  CHECK(w.existence == fm::Existence::None);
  // Each is a finding of the rules engine, and fails the run.
  fm::Verdict v;
  v.enumeration = b;
  v.cls = fm::Class::NoMate;
  fm::Tally t;
  fm::add(t, fm::Position{s, "the bent witness", 1}, v);
  CHECK_EQ(fm::finding_count(t), std::size_t{1});
  REQUIRE(t.findings.size() == 1);
  CHECK(t.findings.front().find("WITNESS REJECTED at the bent witness") == 0);
  CHECK_EQ(fm::close(t, std::nullopt).status, 1);
  // Unplanted, the same witness replays and counts.
  const fm::Enumeration u = fm::enumerate(s, {});
  CHECK_EQ(u.witness_rejected, std::uint64_t{0});
  CHECK(u.existence == fm::Existence::Mate);
  CHECK(u.witness == f.mates.front());
  std::printf("  a witness not pseudo-legal: %llu rejected, %s; one that replays to another successor (%s): %llu rejected; each a finding, "
              "status 1; unplanted: %s\n",
              static_cast<unsigned long long>(b.witness_rejected), fm::existence_name(b.existence), turn_text(other).c_str(),
              static_cast<unsigned long long>(w.witness_rejected), fm::existence_name(u.existence));
  // Not vacuous: the generator yielded the mate both times and the detector called it so.
  CHECK(b.detector_calls >= 1 && w.detector_calls >= 1);
}

TEST(mates_a_mate_the_search_does_not_claim_is_a_miss_and_fails_the_run) {
  const GameState s = one_board();
  fm::Seams lost;
  lost.on_outcome = [](fractal::SearchOutcome& out) { out.result = fractal::SearchResult{100, fractal::Bound::Exact, true}; };
  const fm::Verdict v = examined(s, {}, lost);
  CHECK(v.enumeration.existence == fm::Existence::Mate);
  CHECK(!v.look.claims);
  CHECK(v.cls == fm::Class::Missed);
  fm::Tally t;
  fm::add(t, fm::Position{s, "t0db-0000 turn 9", 1}, v);
  CHECK_EQ(t.by_class[static_cast<std::size_t>(fm::Class::Missed)], std::size_t{1});
  CHECK_EQ(fm::finding_count(t), std::size_t{1});
  REQUIRE(t.findings.size() == 1);
  const std::string& line = t.findings.front();
  CHECK(line.find("MISSED at t0db-0000 turn 9") == 0);
  CHECK(line.find("witness (0T1)b1b7") != std::string::npos);
  CHECK(line.find("value 100") != std::string::npos);
  CHECK(line.find("root exhausted") != std::string::npos);
  const fractal_searchcheck::Closing c = fm::close(t, std::nullopt);
  CHECK_EQ(c.status, 1);
  // A checksum that matches does not clear the miss.
  CHECK_EQ(fm::close(t, t.checksum).status, 1);
  std::printf("  a planted miss: status %d with the checksum expected; the line: %s\n", c.status, line.substr(0, 120).c_str());
  // Not vacuous: the enumeration found the mate the planted outcome hides.
  CHECK(!v.enumeration.witness.empty());
}

// ---- the depth, the class table, the counts and the checksum ---------------------------------------------

TEST(mates_the_search_is_asked_at_depth_one_from_a_cleared_table) {
  const GameState s = check_no_mate();
  fm::Examiner ex(boot(), default_search(), {});
  const fm::SearchLook a = ex.look(s, std::nullopt);
  CHECK_EQ(a.depth, 1);
  CHECK_EQ(a.iterations, std::size_t{1});
  // From a cleared table: a second look is the first, counter for counter (no table hit carried over).
  const fm::SearchLook b = ex.look(s, std::nullopt);
  CHECK(a.counters == b.counters);
  CHECK(a.result == b.result);
  CHECK_EQ(a.counters.table_hits, std::uint64_t{0});
  // The search is the default search: no node limit is accepted.
  fractal::SearchOptions limited = default_search();
  limited.node_limit = 1000;
  CHECK_THROWS_AS(fm::Examiner(boot(), limited, {}), std::invalid_argument);
  std::printf("  the search: depth %d, %zu iteration, the same twice (%llu nodes); a node limit refused\n", a.depth, a.iterations,
              static_cast<unsigned long long>(a.counters.nodes));
  // Not vacuous: the search searched turns.
  CHECK(a.counters.nodes > 1);
}

TEST(mates_the_class_of_every_combination_by_hand) {
  using E = fm::Existence;
  using T = fm::TurnCheck;
  using C = fm::Class;
  struct Row {
    E e;
    bool claims;
    T t;
    C want;
  };
  const Row rows[] = {
      {E::Mate, true, T::Mates, C::Found},
      {E::Mate, false, T::NoClaim, C::Missed},
      {E::Mate, true, T::NotMate, C::FalseMate},
      {E::Mate, true, T::DoesNotReplay, C::FalseMate},
      {E::Mate, true, T::Undecided, C::Undecided},
      {E::None, false, T::NoClaim, C::NoMate},
      {E::None, true, T::Mates, C::FalseMate},
      {E::None, true, T::NotMate, C::FalseMate},
      {E::None, true, T::DoesNotReplay, C::FalseMate},
      {E::None, true, T::Undecided, C::FalseMate},
      {E::UndecidedGenerator, false, T::NoClaim, C::Undecided},
      {E::UndecidedGenerator, true, T::Mates, C::Undecided},
      {E::UndecidedGenerator, true, T::NotMate, C::FalseMate},
      {E::UndecidedGenerator, true, T::DoesNotReplay, C::FalseMate},
      {E::UndecidedGenerator, true, T::Undecided, C::Undecided},
      {E::UndecidedDetector, false, T::NoClaim, C::Undecided},
      {E::UndecidedDetector, true, T::Mates, C::Undecided},
      {E::UndecidedDetector, true, T::NotMate, C::FalseMate},
      {E::UndecidedDetector, true, T::DoesNotReplay, C::FalseMate},
      {E::UndecidedDetector, true, T::Undecided, C::Undecided},
  };
  std::size_t compared = 0;
  for (const Row& r : rows) {
    fm::Enumeration e;
    e.existence = r.e;
    fm::SearchLook k;
    k.claims = r.claims;
    k.turn_check = r.t;
    const C got = fm::classify(e, k);
    if (got != r.want) {
      std::printf("  WRONG: %s, claims %d, %s: %s, not %s\n", fm::existence_name(r.e), r.claims ? 1 : 0, fm::turn_check_name(r.t),
                  fm::class_name(got), fm::class_name(r.want));
    }
    CHECK(got == r.want);
    ++compared;
  }
  CHECK_EQ(compared, std::size(rows));
  // Every combination: four existences, and no claim or a claim with each of its four turn checks.
  CHECK_EQ(compared, std::size_t{20});
  std::printf("  the class: %zu combinations as written by hand\n", compared);
  // Not vacuous: every row was compared.
  CHECK(compared > 0);
}

// FNV-1a 64 over bytes, written here from its definition, apart from the library.
std::uint64_t fnv_bytes(const std::vector<unsigned char>& bytes) {
  std::uint64_t h = 14695981039346656037ull;
  for (const unsigned char c : bytes) {
    h ^= c;
    h *= 1099511628211ull;
  }
  return h;
}

void put8(std::vector<unsigned char>& bytes, std::uint64_t v) {
  for (int k = 0; k < 8; ++k) bytes.push_back(static_cast<unsigned char>((v >> (8 * k)) & 0xFF));
}

TEST(mates_the_counts_and_the_checksum_by_hand_on_a_small_set) {
  // Five verdicts made by hand, one of each class, with turns, detector calls and the search's claim
  // chosen here (the undecided one where the search's mate was confirmed).
  struct Made {
    fm::Class cls;
    fm::Existence e;
    std::uint64_t turns;
    std::uint64_t calls;
    bool claims;
    fm::TurnCheck t;
  };
  const Made made[] = {
      {fm::Class::Found, fm::Existence::Mate, 7, 2, true, fm::TurnCheck::Mates},
      {fm::Class::Missed, fm::Existence::Mate, 300, 11, false, fm::TurnCheck::NoClaim},
      {fm::Class::NoMate, fm::Existence::None, 41, 0, false, fm::TurnCheck::NoClaim},
      {fm::Class::Undecided, fm::Existence::UndecidedGenerator, 400000, 9, true, fm::TurnCheck::Mates},
      {fm::Class::FalseMate, fm::Existence::None, 5, 1, true, fm::TurnCheck::NotMate},
  };
  fm::Tally t;
  std::vector<unsigned char> bytes;
  for (const Made& m : made) {
    fm::Verdict v;
    v.cls = m.cls;
    v.enumeration.existence = m.e;
    v.enumeration.turns = m.turns;
    v.enumeration.detector_calls = m.calls;
    v.look.claims = m.claims;
    v.look.turn_check = m.t;
    fm::add(t, fm::Position{one_board(), "p", 1}, v);
    put8(bytes, static_cast<std::uint64_t>(m.cls));
    put8(bytes, static_cast<std::uint64_t>(m.e));
    put8(bytes, m.turns);
    put8(bytes, m.calls);
    put8(bytes, static_cast<std::uint64_t>(m.claims ? m.t : fm::TurnCheck::NoClaim));
  }
  CHECK_EQ(t.positions, std::size_t{5});
  for (std::size_t c = 0; c < fm::kClasses; ++c) CHECK_EQ(t.by_class[c], std::size_t{1});
  CHECK_EQ(t.with_mate, std::size_t{2});
  CHECK_EQ(t.undecided_generator, std::size_t{1});
  CHECK_EQ(t.false_mate_no_mate, std::size_t{1});
  CHECK_EQ(t.false_mate_turn, std::size_t{1});
  CHECK_EQ(t.turns, std::uint64_t{400353});
  CHECK_EQ(t.detector_calls, std::uint64_t{23});
  CHECK_EQ(fm::finding_count(t), std::size_t{2});
  CHECK_EQ(t.findings.size(), std::size_t{2});
  CHECK_EQ(t.undecided.size(), std::size_t{1});
  CHECK_EQ(t.undecided_search_confirmed, std::size_t{1});
  const std::uint64_t want = fnv_bytes(bytes);
  CHECK_EQ(t.checksum, want);
  // Each verdict moves the checksum: the same set with any one class, existence, turn count, call
  // count or claim changed gives another.
  std::size_t moved = 0;
  for (std::size_t field = 0; field < bytes.size(); field += 8) {
    std::vector<unsigned char> other = bytes;
    other[field] = static_cast<unsigned char>(other[field] ^ 1u);
    if (fnv_bytes(other) != want) ++moved;
  }
  CHECK_EQ(moved, std::size_t{25});
  // The undecided position's claim removed, through the library: another checksum (a confirmed claim
  // lost moves it, and nothing else of the tally).
  fm::Tally lost;
  for (const Made& m : made) {
    fm::Verdict v;
    v.cls = m.cls;
    v.enumeration.existence = m.e;
    v.enumeration.turns = m.turns;
    v.enumeration.detector_calls = m.calls;
    const bool keep = m.cls != fm::Class::Undecided;
    v.look.claims = keep && m.claims;
    v.look.turn_check = keep ? m.t : fm::TurnCheck::NoClaim;
    fm::add(lost, fm::Position{one_board(), "p", 1}, v);
  }
  CHECK(lost.checksum != t.checksum);
  CHECK(lost.by_class == t.by_class);
  CHECK_EQ(fm::finding_count(lost), fm::finding_count(t));
  // The order counts: the same verdicts reversed give another.
  fm::Tally r;
  for (std::size_t i = std::size(made); i-- > 0;) {
    fm::Verdict v;
    v.cls = made[i].cls;
    v.enumeration.existence = made[i].e;
    v.enumeration.turns = made[i].turns;
    v.enumeration.detector_calls = made[i].calls;
    fm::add(r, fm::Position{one_board(), "p", 1}, v);
  }
  CHECK(r.checksum != t.checksum);
  // The closing: the findings decide; --expect is held as the tool's other lines hold it.
  CHECK_EQ(fm::close(t, std::nullopt).status, 1);
  fm::Tally clean;
  fm::Verdict quiet;
  quiet.cls = fm::Class::NoMate;
  fm::add(clean, fm::Position{one_board(), "q", 1}, quiet);
  fm::Verdict undecided;
  undecided.cls = fm::Class::Undecided;
  undecided.enumeration.existence = fm::Existence::UndecidedDetector;
  fm::add(clean, fm::Position{one_board(), "u", 1}, undecided);
  CHECK_EQ(fm::close(clean, std::nullopt).status, 0);
  CHECK_EQ(fm::close(clean, clean.checksum).status, 0);
  CHECK_EQ(fm::close(clean, clean.checksum + 1).status, 1);
  CHECK(fm::close(clean, clean.checksum + 1).expect_line.find("CHECKSUM DIFFERS") == 0);
  std::printf("  five verdicts by hand: the counts, findings 2, checksum %llu as computed here; each of 25 fields moves it, the "
              "undecided position's confirmed claim among them; an undecided position fails nothing\n",
              static_cast<unsigned long long>(want));
  // Not vacuous: five fields of eight bytes were mixed for each of the five verdicts.
  CHECK_EQ(bytes.size(), std::size_t{200});
}

// ---- the sets ------------------------------------------------------------------------------------------

sp::RecordGame made_record(int number, int turns) {
  const sp::Sources setups = sp::setup_sources();
  sp::RecordGame rg{number, "t0db-" + std::to_string(number), setups.setups[1].turn_start, {}};
  GameState s = rg.start;
  for (int i = 0; i < turns; ++i) {
    const std::vector<std::vector<Move>> first = sp::first_turns(s, boot(), fractal::SearchOptions{}, 1);
    if (first.empty()) throw std::runtime_error("made_record: no turn");
    bool unchecked = false;
    if (auto e = sp::play_checked(s, first.front(), unchecked)) throw std::runtime_error("made_record: " + *e);
    rg.turns.push_back(first.front());
  }
  return rg;
}

TEST(mates_the_start_set_its_turn_starts_once_each_never_a_held_out_game) {
  sp::Sources s;
  s.records.push_back(made_record(1, 3));
  s.start_set.insert(1);
  const std::vector<fm::Position> one = fm::start_positions(s);
  // The start and the state after each turn, the final position included.
  REQUIRE(one.size() == 4);
  CHECK_EQ(one[0].where, std::string("t0db-1 turn 0"));
  CHECK_EQ(one[3].where, std::string("t0db-1 turn 3"));
  CHECK(one[0].state == s.records[0].start);
  // The same game twice: each position kept once, where first met.
  s.records.push_back(made_record(3, 3));
  s.records.back().name = "t0db-3";
  s.start_set.insert(3);
  CHECK_EQ(fm::start_positions(s).size(), std::size_t{4});
  // A held-out game among the records: refused, never read.
  sp::Sources held = s;
  held.records.push_back(made_record(7, 1));
  held.start_set.insert(7);
  held.held_out.insert(7);
  CHECK_THROWS_AS(fm::start_positions(held), std::runtime_error);
  // A record game that is not a start game: refused.
  sp::Sources stray = s;
  stray.records.push_back(made_record(9, 1));
  CHECK_THROWS_AS(fm::start_positions(stray), std::runtime_error);
  // The stride keeps every S-th, in order.
  const std::vector<fm::Position> strided = fm::every(one, 3);
  REQUIRE(strided.size() == 2);
  CHECK_EQ(strided[1].where, std::string("t0db-1 turn 3"));
  CHECK_THROWS_AS(fm::every(one, 0), std::invalid_argument);
  std::printf("  the start set: %zu positions of a 3-turn game, the same game again adds none, a held-out game and a stray one "
              "refused, stride 3 keeps %zu\n",
              one.size(), strided.size());
  // Not vacuous: the game's turns were replayed.
  CHECK(one.size() > 1);
}

// ---- what a claim is, the replay of a claimed turn, the budgets of a detector call ---------------------

TEST(mates_only_a_proven_win_at_distance_one_is_a_claim) {
  const GameState s = check_no_mate();
  REQUIRE(facts_of(s).mating == 0);
  REQUIRE(fractal::mate_distance(fractal::mating_at(3)) == 3);
  REQUIRE(fractal::mate_distance(fractal::mated_at(1)) == 1);
  struct Planted {
    const char* what;
    fractal::SearchResult result;
    bool claims;
  };
  const Planted planted[] = {
      {"mating at 1, exact, proven", {fractal::mating_at(1), fractal::Bound::Exact, true}, true},
      {"mating at 1, lower, proven", {fractal::mating_at(1), fractal::Bound::Lower, true}, true},
      {"mating at 3, exact, proven", {fractal::mating_at(3), fractal::Bound::Exact, true}, false},
      {"mating at 1, upper, proven", {fractal::mating_at(1), fractal::Bound::Upper, true}, false},
      {"mated at 1, exact, proven", {fractal::mated_at(1), fractal::Bound::Exact, true}, false},
      {"mated at 1, lower, proven", {fractal::mated_at(1), fractal::Bound::Lower, true}, false},
  };
  std::size_t compared = 0;
  for (const Planted& p : planted) {
    const fractal::SearchResult r = p.result;
    fm::Seams seam;
    seam.on_outcome = [r](fractal::SearchOutcome& out) { out.result = r; };
    const fm::Verdict v = examined(s, {}, seam);
    CHECK(v.look.result == r);
    if (v.look.claims != p.claims) std::printf("  WRONG: %s: claims %d\n", p.what, v.look.claims ? 1 : 0);
    CHECK_EQ(v.look.claims, p.claims);
    // A claim here, where no turn mates, is a false mate; no claim is no mate.
    CHECK(v.cls == (p.claims ? fm::Class::FalseMate : fm::Class::NoMate));
    ++compared;
  }
  std::printf("  claims: a proven win at distance 1, exact or lower; not at distance 3, not an upper bound, not a proven loss at "
              "distance 1 (%zu outcomes planted)\n",
              compared);
  // Not vacuous: every planted outcome was read.
  CHECK_EQ(compared, std::size(planted));
}

// A pin from the rulebook (C4: no turn may leave the mover's royal capturable): White Kh1, Rooks f3
// and e1; Black Kh8, pawns g7 and h7, and a bishop on a8 that pins the f3 rook along a8-h1. Rf3-f8
// would be the back-rank mate but leaves the White king capturable; Re1-e8 mates.
GameState pinned_beside_a_mate() {
  return fractal_test::single_line(2, {board_of({{"h1", pc(PieceKind::King, W)},
                                                 {"f3", pc(PieceKind::Rook, W)},
                                                 {"e1", pc(PieceKind::Rook, W)},
                                                 {"a8", pc(PieceKind::Bishop, B)},
                                                 {"h8", pc(PieceKind::King, B)},
                                                 {"g7", pc(PieceKind::Pawn, B)},
                                                 {"h7", pc(PieceKind::Pawn, B)}})});
}

TEST(mates_a_claimed_turn_that_leaves_the_movers_royal_capturable_is_a_false_mate) {
  const GameState s = pinned_beside_a_mate();
  const Facts f = facts_of(s);
  REQUIRE(f.mating >= 1);
  // Rf3-f8: a pseudo-legal move whose turn cannot be submitted (the king left capturable).
  t5d::MoveList moves;
  t5d::generate_moves(s, moves);
  std::optional<Move> rf8;
  for (const Move& m : moves) {
    if (m.from_square == fractal_test::sq("f3") && m.to_square == fractal_test::sq("f8")) rf8 = m;
  }
  REQUIRE(rf8.has_value());
  REQUIRE(t5d::is_pseudo_legal(s, *rf8));
  GameState g = s;
  g.apply(*rf8);
  REQUIRE(g.submission_status() == t5d::SubmitStatus::Unsafe);
  for (const std::vector<Move>& m : f.mates) REQUIRE(!(m.size() == 1 && m.front() == *rf8));
  // Claimed as a mate in one: it does not replay, a false mate beside the real mate.
  const std::vector<Move> claimed{*rf8};
  fm::Seams planted;
  planted.on_outcome = [claimed](fractal::SearchOutcome& out) {
    out.result = fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Exact, true};
    out.turn = claimed;
  };
  const fm::Verdict v = examined(s, {}, planted);
  CHECK(v.enumeration.existence == fm::Existence::Mate);
  CHECK(v.look.claims);
  CHECK(v.look.turn_check == fm::TurnCheck::DoesNotReplay);
  CHECK(v.cls == fm::Class::FalseMate);
  // Unplanted, the real mate is found.
  const fm::Verdict u = examined(s);
  check_first_witness(f, u.enumeration);
  check_found("the real mate beside the pinned rook", s, f, u);
  std::printf("  a pinned rook's mate claimed (%s): %s, %s; unplanted: %s by %s\n", turn_text(claimed).c_str(), fm::turn_check_name(v.look.turn_check),
              fm::class_name(v.cls), fm::class_name(u.cls), u.look.turn ? turn_text(*u.look.turn).c_str() : "none");
  // Not vacuous: the pinned move was among the pseudo-legal moves and the claim was made.
  CHECK(v.look.claims && u.look.claims);
}

TEST(mates_a_claimed_turn_that_leaves_a_board_unplayed_does_not_replay) {
  const GameState s = on_two_boards();
  const Facts f = facts_of(s);
  REQUIRE(f.mating >= 1);
  const std::vector<Move> whole = f.mates.front();
  REQUIRE(whole.size() == 2);
  // Only the move of timeline 0: the board of timeline +1, the mover's to play, is left unplayed.
  const std::vector<Move> part{whole.front().from_timeline == 0 ? whole.front() : whole.back()};
  REQUIRE(part.front().from_timeline == 0);
  fm::Seams planted;
  planted.on_outcome = [part](fractal::SearchOutcome& out) {
    out.result = fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Exact, true};
    out.turn = part;
  };
  const fm::Verdict v = examined(s, {}, planted);
  CHECK(v.look.turn_check == fm::TurnCheck::DoesNotReplay);
  CHECK(v.cls == fm::Class::FalseMate);
  std::printf("  a claimed turn of one board's move where two are the mover's (%s): %s, %s\n", turn_text(part).c_str(),
              fm::turn_check_name(v.look.turn_check), fm::class_name(v.cls));
  // Not vacuous: the claim was made.
  CHECK(v.look.claims);
}

// The budgets every detector call was given, recorded through the seam (one thread: no case runs two).
struct DetectorCalls {
  std::size_t calls = 0;
  std::size_t other_budget = 0;  // calls whose nodes or positions differ from the ones asked
  std::uint64_t want_nodes = 0;
  std::size_t want_stored = 0;
};
DetectorCalls g_detector_calls;

t5d::MateResult recording_detector(const GameState& g, t5d::Detector d, const t5d::SearchBudget& b) {
  ++g_detector_calls.calls;
  if (b.max_nodes != g_detector_calls.want_nodes || b.max_stored != g_detector_calls.want_stored) ++g_detector_calls.other_budget;
  return t5d::detect_mate(g, d, b);
}

TEST(mates_each_detector_call_is_given_the_detector_budget) {
  fm::Budgets b;
  b.detector_nodes = 777777;
  b.detector_stored = 54321;
  g_detector_calls = DetectorCalls{};
  g_detector_calls.want_nodes = b.detector_nodes;
  g_detector_calls.want_stored = b.detector_stored;
  fm::Seams seam;
  seam.detect_mate = &recording_detector;
  // The enumeration's calls.
  const fm::Enumeration e = fm::enumerate(one_board(), b, seam);
  CHECK(e.existence == fm::Existence::Mate);
  CHECK_EQ(static_cast<std::uint64_t>(g_detector_calls.calls), e.detector_calls);
  CHECK_EQ(g_detector_calls.other_budget, std::size_t{0});
  const std::size_t enumeration_calls = g_detector_calls.calls;
  // The search's turn check: one call more.
  fm::Examiner ex(boot(), default_search(), b, seam);
  const fm::SearchLook k = ex.look(one_board(), std::nullopt);
  CHECK(k.claims);
  CHECK(k.turn_check == fm::TurnCheck::Mates);
  CHECK_EQ(g_detector_calls.calls, enumeration_calls + 1);
  CHECK_EQ(g_detector_calls.other_budget, std::size_t{0});
  std::printf("  %zu detector calls, each with %llu nodes and %zu positions held\n", g_detector_calls.calls,
              static_cast<unsigned long long>(b.detector_nodes), b.detector_stored);
  // Not vacuous: the detector was called by both.
  CHECK(enumeration_calls >= 1);
}

// ---- a detector or a search that throws -----------------------------------------------------------------

t5d::MateResult throwing_detector(const GameState&, t5d::Detector, const t5d::SearchBudget&) {
  throw std::runtime_error("a detector that throws");
}

TEST(mates_a_detector_that_throws_leaves_the_existence_undecided) {
  fm::Seams seam;
  seam.detect_mate = &throwing_detector;
  // A position with checks and no mate: a thrown detector call is never "no mate in one".
  const fm::Enumeration e = fm::enumerate(check_no_mate(), {}, seam);
  CHECK(e.existence != fm::Existence::None);
  CHECK(e.existence == fm::Existence::UndecidedGenerator);
  CHECK(e.generator_failed);
  // Nor a mate.
  const fm::Enumeration m = fm::enumerate(one_board(), {}, seam);
  CHECK(m.existence == fm::Existence::UndecidedGenerator);
  CHECK(m.witness.empty());
  // The search's turn check with that detector: the examination throws (the program's error).
  fm::Examiner ex(boot(), default_search(), {}, seam);
  CHECK_THROWS_AS(ex.examine(one_board()), std::runtime_error);
  std::printf("  a detector that throws: %s, at a mate %s; the turn check's throw leaves examine\n", fm::existence_name(e.existence),
              fm::existence_name(m.existence));
  // Not vacuous: the enumeration met a successor in check before the throw.
  CHECK_EQ(e.in_check, std::uint64_t{1});
}

// A state that is no turn start: check_no_mate with one move applied and the turn not submitted.
GameState mid_turn() {
  GameState mid = check_no_mate();
  t5d::MoveList moves;
  t5d::generate_moves(mid, moves);
  mid.apply(moves[0]);
  return mid;
}

TEST(mates_a_search_that_throws_is_an_error_of_the_run) {
  const GameState mid = mid_turn();
  fm::Examiner ex(boot(), default_search(), {});
  CHECK_THROWS_AS(ex.look(mid, std::nullopt), std::invalid_argument);
  CHECK_THROWS_AS(ex.examine(mid), std::invalid_argument);
  // The program on a set holding that state: exit status 2, and no closing line.
  const fractal_test::OwnDir dir("fractal-test-mates");
  const std::filesystem::path file = dir.path() / "out.txt";
  std::FILE* out = std::fopen(file.string().c_str(), "w+b");
  REQUIRE(out != nullptr);
  const auto with_mid = [](const std::string&) { return std::vector<GameState>{one_board(), mid_turn()}; };
  const int status = fm::run_program({"--mates", "all", "--records", dir.path().string()}, with_mid, out);
  std::fclose(out);
  CHECK_EQ(status, 2);
  std::ifstream in(file);
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(text.find("findings:") == std::string::npos);
  // The same program without it closes, status 0.
  const auto clean = [](const std::string&) { return std::vector<GameState>{one_board()}; };
  const std::filesystem::path file2 = dir.path() / "out2.txt";
  std::FILE* out2 = std::fopen(file2.string().c_str(), "w+b");
  REQUIRE(out2 != nullptr);
  const int status2 = fm::run_program({"--mates", "all", "--records", dir.path().string()}, clean, out2);
  std::fclose(out2);
  CHECK_EQ(status2, 0);
  std::printf("  a search that throws (a root that is no turn start): examine throws, the program exits %d; without it %d\n", status, status2);
  // Not vacuous: the state is no turn start (its mover's obligations met, the turn not submitted).
  CHECK(mid.obligations_met());
}

TEST(mates_the_enumeration_stops_at_its_first_witness) {
  const GameState s = on_two_boards();
  const Facts f = facts_of(s);
  // Mates after the first, and turns after the last: a run past the first witness would differ.
  REQUIRE(f.mating >= 2);
  REQUIRE(f.first_mate < f.turns);
  const fm::Enumeration e = fm::enumerate(s, {});
  CHECK(e.existence == fm::Existence::Mate);
  check_first_witness(f, e);
  CHECK(e.witness == f.mates.front());
  std::printf("  %zu turns, %zu mates: the enumeration stopped at the first, turn %llu, after %llu detector calls\n", f.turns, f.mating,
              static_cast<unsigned long long>(e.turns), static_cast<unsigned long long>(e.detector_calls));
  // Not vacuous: turns were left unseen.
  CHECK(e.turns < static_cast<std::uint64_t>(f.turns));
}

// ---- the program -----------------------------------------------------------------------------------------

// Records written here, in a directory of the case's own: game 1 a start game, Scholar's mate in four
// turns (rulebook standard moves), game 2 a held-out game; the split and the variants of the case's own.
struct Records {
  fractal_test::OwnDir dir{"fractal-test-mates"};
  std::string records;
  std::string split;
  std::string variants;
  int outputs = 0;
  explicit Records(const std::string& game_one = "1. e4 / e5\n2. Qh5 / Nc6\n3. Bc4 / Nf6\n4. Qxf7\n") {
    const std::string header = "[Board \"Standard - Turn Zero\"]\n[Mode \"5D\"]\n";
    std::ofstream(dir.path() / "t0db-0001.5dpgn") << header << game_one;
    std::ofstream(dir.path() / "t0db-0002.5dpgn") << header << "1. d4 / d5\n2. c4 / e6\n";
    std::ofstream(dir.path() / "split.tsv") << "# a split of this case's own\ngame_num\tset\tcluster\tusable\n1\tstart\t1\tusable\n2\theldout\t2\tusable\n";
    std::ofstream(dir.path() / "variants.tsv") << "# none\n";
    records = dir.path().string();
    split = (dir.path() / "split.tsv").string();
    variants = (dir.path() / "variants.tsv").string();
  }
  std::vector<std::string> base() const { return {"--mates", "start", "--records", records, "--split", split, "--variants", variants}; }
  std::string file(const std::string& name) const { return (dir.path() / name).string(); }
  // The set's positions as the program reads them.
  std::vector<fm::Position> positions() const {
    sp::Sources src;
    sp::load_records(src, records, split, variants);
    return fm::start_positions(src);
  }
};

// Every turn of `s` the generator yields in `unit`, to the end.
std::size_t turns_in(const GameState& s, t5d::TurnUnit unit) {
  const Zero zero;
  t5d::TurnGenerator gen(s, zero, unit, t5d::SearchBudget::nodes(5000000));
  std::size_t n = 0;
  while (gen.next()) ++n;
  if (!gen.exhausted()) throw std::runtime_error("turns_in: the generator did not exhaust");
  return n;
}

TEST(mates_the_enumeration_counts_successors_not_actions) {
  // Four turns of standard moves (the opening of t0database's start game 61): 1. e3 / b5 2. Qf3 /
  // Nb8>>(0T1)b6, Black's knight jumping back to branch timeline -1; then White to play on two
  // boards. Two orders of a turn's moves here reach one successor: the actions outnumber the
  // successors.
  const Records r("1.(0T1)e2e3 / (0T1)b7b5\n2.(0T2)Qd1f3 / (0T2)Nb8>>(0T1)b6\n");
  const std::vector<fm::Position> set = r.positions();
  REQUIRE(set.size() == 5);
  const GameState& s = set.back().state;
  const std::size_t successors = turns_in(s, t5d::TurnUnit::Successors);
  const std::size_t actions = turns_in(s, t5d::TurnUnit::Actions);
  REQUIRE(actions > successors);
  const fm::Enumeration e = fm::enumerate(s, {});
  REQUIRE(e.existence == fm::Existence::None);
  CHECK_EQ(e.turns, static_cast<std::uint64_t>(successors));
  std::printf("  %s (%zu boards): %zu actions, %zu successors; the enumeration yielded %llu, %s\n", set.back().where.c_str(), set.back().boards,
              actions, successors, static_cast<unsigned long long>(e.turns), fm::existence_name(e.existence));
  // Not vacuous: the two units differ here.
  CHECK(actions != successors);
}

struct Ran {
  int status = -1;
  std::string text;
};

using AllPositions = std::function<std::vector<GameState>(const std::string&)>;

std::vector<GameState> never_set_b(const std::string&) { throw std::logic_error("set (b) read for --mates start"); }

// The program run with `args`, its text written to a file under the records' own directory.
Ran program(Records& r, const std::vector<std::string>& args, const fm::Seams& seams = {}, const AllPositions& all = &never_set_b) {
  const std::string path = r.file("out-" + std::to_string(r.outputs++) + ".txt");
  std::FILE* out = std::fopen(path.c_str(), "w+b");
  if (out == nullptr) throw std::runtime_error("cannot write " + path);
  Ran ran;
  ran.status = fm::run_program(args, all, out, seams);
  std::fclose(out);
  std::ifstream in(path, std::ios::binary);
  ran.text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return ran;
}

std::vector<std::string> with(std::vector<std::string> args, std::initializer_list<std::string> more) {
  for (const std::string& m : more) args.push_back(m);
  return args;
}

bool has(const std::string& text, const std::string& part) {
  const bool found = text.find(part) != std::string::npos;
  if (!found) std::printf("  NOT IN THE TEXT: %s\n", part.c_str());
  return found;
}

std::string checksum_of(const std::string& text) {
  const std::string lead = "checksum over (class, existence, turns, detector calls, the search's claim) of every position in order: ";
  const std::size_t at = text.find(lead);
  if (at == std::string::npos) return "";
  const std::size_t from = at + lead.size();
  return text.substr(from, text.find('\n', from) - from);
}

TEST(mates_the_program_on_written_records_counts_the_scholars_mate_and_reads_no_held_out_game) {
  Records r;
  const Ran ran = program(r, r.base());
  CHECK_EQ(ran.status, 0);
  const std::string& text = ran.text;
  // Eight positions: the start, then after each of the seven turns (1. e4, e5, Qh5, Nc6, Bc4, Nf6,
  // Qxf7), the last one mated.
  CHECK(has(text, "positions: 8 distinct, 8 taken"));
  CHECK(has(text, "with a mate in one (the enumeration's witness): 1\n"));
  CHECK(has(text, "found at depth one: 1\n"));
  CHECK(has(text, "missed: 0\n"));
  CHECK(has(text, "false mates: 0 "));
  CHECK(has(text, "undecided: 0 "));
  CHECK(has(text, "1 record games; 1 held-out games, none read"));
  CHECK(has(text, "findings: 0\n"));
  const std::string sum = checksum_of(text);
  REQUIRE(!sum.empty());
  // --expect: the run's own checksum passes, another fails, and nothing else changes.
  const Ran right = program(r, with(r.base(), {"--expect", sum}));
  CHECK_EQ(right.status, 0);
  CHECK(has(right.text, "checksum as expected: " + sum));
  CHECK_EQ(program(r, with(r.base(), {"--expect", "1"})).status, 1);
  // Options of the tool's other checks are refused here; a missing --records too.
  CHECK_EQ(program(r, with(r.base(), {"--depth", "2"})).status, 2);
  CHECK_EQ(program(r, {"--mates", "start"}).status, 2);
  // Set (b) comes from the reading it is given.
  const AllPositions two = [](const std::string&) { return std::vector<GameState>{one_board(), check_no_mate()}; };
  const Ran all = program(r, {"--mates", "all", "--records", r.records}, {}, two);
  CHECK_EQ(all.status, 0);
  CHECK(has(all.text, "positions: 2 distinct, 2 taken"));
  CHECK(has(all.text, "found at depth one: 1\n"));
  std::printf("  the program: Scholar's mate found, 8 positions, the held-out game unread, checksum %s held by --expect; another "
              "checksum exit 1; --depth refused; set (b) as given\n",
              sum.c_str());
  // Not vacuous: the program printed its counts.
  CHECK(!text.empty() && !all.text.empty());
}

// The numbers of the row of a by-boards bucket ("  <50 ..."): positions, with a mate, found, missed,
// false mates, undecided.
std::vector<std::size_t> bucket_row(const std::string& text, const std::string& name) {
  const std::size_t at = text.find("\n  " + name + " ");
  if (at == std::string::npos) return {};
  std::istringstream row(text.substr(at + 3 + name.size(), text.find('\n', at + 1) - at - 3 - name.size()));
  std::vector<std::size_t> v;
  std::size_t x = 0;
  for (int k = 0; k < 6 && (row >> x); ++k) v.push_back(x);
  return v;
}

// A detector budget that binds on the Scholar's-mate records (their calls spend 291 nodes in all).
constexpr std::uint64_t kTightDetectorNodes = 10;

TEST(mates_the_program_prints_counts_equal_to_the_positions_summed_one_by_one) {
  Records r;
  const std::vector<fm::Position> set = r.positions();
  REQUIRE(set.size() == 8);
  // The sums, position by position, through the library's parts.
  std::uint64_t turns = 0, in_check = 0, calls = 0, det_nodes = 0, gen_nodes = 0, search_nodes = 0;
  std::size_t no_mate = 0, with_mate = 0, found = 0;
  fm::Examiner ex(boot(), program_search(), {});
  for (const fm::Position& p : set) {
    const fm::Verdict v = ex.examine(p.state);
    turns += v.enumeration.turns;
    in_check += v.enumeration.in_check;
    calls += v.enumeration.detector_calls;
    det_nodes += v.enumeration.detector_nodes;
    gen_nodes += v.enumeration.generator_nodes;
    search_nodes += v.look.counters.nodes;
    if (v.cls == fm::Class::NoMate) ++no_mate;
    if (v.cls == fm::Class::Found) ++found;
    if (v.enumeration.existence == fm::Existence::Mate) ++with_mate;
    REQUIRE(p.boards < 50);
  }
  REQUIRE(no_mate == 7);
  REQUIRE(with_mate == 1 && found == 1);
  const Ran ran = program(r, r.base());
  CHECK_EQ(ran.status, 0);
  CHECK(has(ran.text, "no mate in one, none claimed: " + std::to_string(no_mate) + "\n"));
  CHECK(has(ran.text, "enumeration: " + std::to_string(turns) + " turns yielded, " + std::to_string(in_check) + " successors in check, " +
                          std::to_string(calls) + " detector calls, " + std::to_string(det_nodes) + " detector nodes, " + std::to_string(gen_nodes) +
                          " generator nodes; witnesses rejected 0\n"));
  CHECK(has(ran.text, "search nodes: " + std::to_string(search_nodes) + ";"));
  const std::vector<std::size_t> small = bucket_row(ran.text, "<50");
  CHECK(small == (std::vector<std::size_t>{8, with_mate, found, 0, 0, 0}));
  CHECK(bucket_row(ran.text, "50-99") == (std::vector<std::size_t>{0, 0, 0, 0, 0, 0}));
  // A detector budget that binds, the program run with its own seams (none planted): its detector
  // nodes and its positions undecided by a detector's budget as examine gives them, position by
  // position, under the same budgets.
  fm::Budgets tight;
  tight.detector_nodes = kTightDetectorNodes;
  std::uint64_t tight_nodes = 0;
  std::size_t tight_undecided = 0;
  fm::Examiner tex(boot(), program_search(), tight);
  for (const fm::Position& p : set) {
    const fm::Verdict v = tex.examine(p.state);
    tight_nodes += v.enumeration.detector_nodes;
    if (v.cls == fm::Class::Undecided && v.enumeration.existence == fm::Existence::UndecidedDetector) ++tight_undecided;
  }
  const Ran tight_ran = program(r, with(r.base(), {"--detect-nodes", std::to_string(kTightDetectorNodes)}));
  CHECK_EQ(tight_ran.status, 0);
  CHECK(has(tight_ran.text, "each detector call " + std::to_string(kTightDetectorNodes) + " nodes and "));
  CHECK(has(tight_ran.text, " detector calls, " + std::to_string(tight_nodes) + " detector nodes, "));
  CHECK(has(tight_ran.text, "a detector's budget: " + std::to_string(tight_undecided) + ";"));
  std::printf("  the program's counts: %zu no mate, %llu turns, %llu in check, %llu detector calls, %llu detector nodes, %llu search "
              "nodes, the row <50 of 8 positions, each the sum of the positions one by one; at %llu nodes a detector call: %llu "
              "detector nodes, %zu undecided by a detector's budget, as examine gives them\n",
              no_mate, static_cast<unsigned long long>(turns), static_cast<unsigned long long>(in_check), static_cast<unsigned long long>(calls),
              static_cast<unsigned long long>(det_nodes), static_cast<unsigned long long>(search_nodes),
              static_cast<unsigned long long>(kTightDetectorNodes), static_cast<unsigned long long>(tight_nodes), tight_undecided);
  // Not vacuous: the sums are not zero, and the tight budget binds (fewer detector nodes than at the
  // default budget, and a position left undecided by it).
  CHECK(turns > 0 && in_check > 0 && det_nodes > 0 && search_nodes > 0);
  CHECK(tight_nodes < det_nodes);
  CHECK(tight_undecided >= 1);
}

// The options the program's header prints, name and value, as search_line prints them.
std::vector<std::pair<std::string, std::string>> printed_options(const fractal::SearchOptions& o) {
  const auto on = [](bool b) { return std::string(b ? "on" : "off"); };
  return {
      {"quiescence_turns", std::to_string(o.quiescence_turns)},
      {"quiescence_captures", std::to_string(o.quiescence_captures)},
      {"quiescence_evasions", std::to_string(o.quiescence_evasions)},
      {"exchange_test", on(o.exchange_test)},
      {"candidate_limit", on(o.candidate_limit)},
      {"history", on(o.history)},
      {"killers", on(o.killers)},
      {"reverse_futility", on(o.reverse_futility)},
      {"null_move", on(o.null_move)},
      {"iir", on(o.iir)},
      {"late_move_caps", on(o.late_move_caps)},
      {"lmr", on(o.lmr)},
      {"rank_pruning", on(o.rank_pruning)},
      {"branches_last_root", on(o.branches_last_root)},
      {"branches_last_below", on(o.branches_last_below)},
      {"neutral_landing", on(o.neutral_landing)},
      {"neutral_optional", on(o.neutral_optional)},
      {"root_mate_check", on(o.root_mate_check)},
      {"root_mate_nodes", std::to_string(o.root_mate_nodes)},
      {"root_mate_stored", std::to_string(o.root_mate_stored)},
      {"root_mate_total", std::to_string(o.root_mate_total)},
      {"generator_nodes", std::to_string(o.generator_nodes)},
      {"generator_stored", std::to_string(o.generator_stored)},
      {"detector_nodes", std::to_string(o.detector_nodes)},
      {"detector_stored", std::to_string(o.detector_stored)},
      {"root_detector_retries", std::to_string(o.root_detector_retries)},
      {"turn_finder", fractal::turn_finder_use_name(o.turn_finder)},
      {"turn_finder_nodes", std::to_string(o.turn_finder_nodes)},
      {"turn_finder_conflicts", std::to_string(o.turn_finder_conflicts)},
      {"quiescence_generator_nodes", std::to_string(o.quiescence_generator_nodes)},
      {"node_limit", o.node_limit ? std::to_string(*o.node_limit) : std::string("none")},
      {"table_entries", std::to_string(o.table_entries)},
      {"hint_replay", on(o.hint_replay)},
      {"aspiration_delta", std::to_string(o.aspiration_delta)},
      {"aspiration_depth", std::to_string(o.aspiration_depth)},
      {"aspiration_widenings", std::to_string(o.aspiration_widenings)},
      {"deepen", on(o.deepen)},
      {"pvs", on(o.pvs)},
      {"new_generation", on(o.new_generation)},
      {"eval_cache", std::to_string(o.eval_cache)},
  };
}

TEST(mates_the_programs_search_is_the_default_search_with_the_engines_net) {
  Records r;
  // The options the program's search holds, read through the seam the program calls once with it.
  std::optional<fractal::SearchOptions> held;
  std::size_t searches = 0;
  fm::Seams reader;
  reader.on_search = [&held, &searches](const fractal::Search& search) {
    held = search.options();
    ++searches;
  };
  const Ran ran = program(r, r.base(), reader);
  CHECK_EQ(ran.status, 0);
  REQUIRE(held.has_value());
  CHECK_EQ(searches, std::size_t{1});
  // What the search holds is a freshly constructed SearchOptions, option by option, but for the
  // evaluator's cache, which the tool sets to 16,384 (the literal, not the library's constant), as
  // its other checks set it; and no kernel path asked.
  fractal::SearchOptions fresh;
  fresh.eval_cache = 16384;
  const std::vector<std::pair<std::string, std::string>> want = printed_options(fresh);
  CHECK(printed_options(*held) == want);
  CHECK(!held->evaluator.path.has_value());
  CHECK_EQ(held->eval_cache, std::size_t{16384});
  // The header prints what the search holds, each option as name=value.
  std::size_t compared = 0;
  for (const auto& [name, value] : printed_options(*held)) {
    CHECK(has(ran.text, " " + name + "=" + value + ","));
    ++compared;
  }
  // SearchOptions' own default for the cache, said beside it.
  const fractal::SearchOptions d;
  CHECK_EQ(d.eval_cache, std::size_t{4096});
  CHECK(has(ran.text, "SearchOptions' own default being " + std::to_string(d.eval_cache) + ")"));
  CHECK(has(ran.text, "depth " + std::to_string(fm::kDepth) + ", the table cleared before each position"));
  // The net, named by its content: the engine's net, unless --net asks for a test net.
  CHECK(has(ran.text, ", net bootstrap, "));
  const Ran test1 = program(r, with(r.base(), {"--net", "test:1"}));
  CHECK_EQ(test1.status, 0);
  CHECK(has(test1.text, ", net test:1, "));
  std::printf("  the program's search: %zu options as it holds them, each a fresh SearchOptions's but the cache, 16384 as the tool "
              "sets it (the default %zu); printed as held; the net bootstrap, or test:1 when asked\n",
              compared, d.eval_cache);
  // Not vacuous: the seam was called and every option compared.
  CHECK_EQ(compared, want.size());
  CHECK_EQ(compared, std::size_t{40});
}

// The program's --times file: the places of the positions it took, in order.
std::vector<std::string> places_in(const std::string& times) {
  std::ifstream in(times);
  std::vector<std::string> places;
  std::string line;
  std::getline(in, line);  // the column names
  while (std::getline(in, line)) {
    const std::size_t a = line.find('\t');
    const std::size_t b = line.find('\t', a + 1);
    places.push_back(line.substr(a + 1, b - a - 1));
  }
  return places;
}

// How many of the set's positions the enumeration under `b` leaves undecided by `cause`.
std::size_t undecided_under(const std::vector<fm::Position>& set, const fm::Budgets& b, fm::Existence cause) {
  std::size_t n = 0;
  for (const fm::Position& p : set) {
    if (fm::enumerate(p.state, b).existence == cause) ++n;
  }
  return n;
}

TEST(mates_the_programs_options_reach_the_work) {
  Records r;
  const std::vector<fm::Position> set = r.positions();
  REQUIRE(set.size() == 8);
  // --stride 3: positions 0, 3 and 6, the last the mate in one; --times names them.
  const std::string times = r.file("times.tsv");
  const Ran strided = program(r, with(r.base(), {"--stride", "3", "--times", times}));
  CHECK_EQ(strided.status, 0);
  CHECK(has(strided.text, "fractal-searchcheck --mates start: " + r.records + ", stride 3,"));
  CHECK(has(strided.text, "positions: 8 distinct, 3 taken"));
  CHECK(has(strided.text, "found at depth one: 1\n"));
  CHECK(places_in(times) == (std::vector<std::string>{set[0].where, set[3].where, set[6].where}));
  // Each budget of the enumeration and of a detector call, set to 1: printed as applied; every
  // detector call given the detector's budget as applied (recorded through the seam); and the
  // positions undecided by its cause, and those found, as many as the library's examination under
  // the same budgets gives position by position.
  struct Budget {
    const char* flag;
    fm::Budgets budgets;
    std::string header;
    fm::Existence cause;
    std::string counted;
  };
  fm::Budgets nodes1;
  nodes1.generator_nodes = 1;
  fm::Budgets stored1;
  stored1.generator_stored = 1;
  fm::Budgets dnodes1;
  dnodes1.detector_nodes = 1;
  fm::Budgets dstored1;
  dstored1.detector_stored = 1;
  const fm::Budgets d;
  const std::string dn = std::to_string(d.detector_nodes), ds = std::to_string(d.detector_stored);
  const std::string gn = std::to_string(d.generator_nodes), gs = std::to_string(d.generator_stored);
  const Budget budgets[] = {
      {"--enum-nodes", nodes1, "generator 1 nodes and " + gs + " positions; each detector call " + dn + " nodes and " + ds + " positions",
       fm::Existence::UndecidedGenerator, "the enumeration's budget: "},
      {"--enum-stored", stored1, "generator " + gn + " nodes and 1 positions; each detector call " + dn + " nodes and " + ds + " positions",
       fm::Existence::UndecidedGenerator, "the enumeration's budget: "},
      {"--detect-nodes", dnodes1, "generator " + gn + " nodes and " + gs + " positions; each detector call 1 nodes and " + ds + " positions",
       fm::Existence::UndecidedDetector, "a detector's budget: "},
      {"--detect-stored", dstored1, "generator " + gn + " nodes and " + gs + " positions; each detector call " + dn + " nodes and 1 positions",
       fm::Existence::UndecidedDetector, "a detector's budget: "},
  };
  std::size_t shown = 0;
  std::size_t enumerations_asked = 0;  // budgets under which the enumeration asked the detector
  for (const Budget& b : budgets) {
    const std::size_t n = undecided_under(set, b.budgets, b.cause);
    std::size_t found = 0;
    std::uint64_t enumeration_calls = 0;  // the enumerations' detector calls
    std::uint64_t turn_checks = 0;        // claims whose turn was replayed and put to the detector
    fm::Examiner ex(boot(), default_search(), b.budgets);
    for (const fm::Position& p : set) {
      const fm::Verdict v = ex.examine(p.state);
      if (v.cls == fm::Class::Found) ++found;
      enumeration_calls += v.enumeration.detector_calls;
      if (v.look.claims && v.look.turn_check != fm::TurnCheck::DoesNotReplay) ++turn_checks;
    }
    if (enumeration_calls > 0) ++enumerations_asked;
    g_detector_calls = DetectorCalls{};
    g_detector_calls.want_nodes = b.budgets.detector_nodes;
    g_detector_calls.want_stored = b.budgets.detector_stored;
    fm::Seams seam;
    seam.detect_mate = &recording_detector;
    const Ran ran = program(r, with(r.base(), {b.flag, "1"}), seam);
    CHECK_EQ(ran.status, 0);
    CHECK(has(ran.text, "the enumeration: the neutral scorer, " + b.header + "\n"));
    CHECK(has(ran.text, b.counted + std::to_string(n) + ";"));
    CHECK(has(ran.text, "found at depth one: " + std::to_string(found) + "\n"));
    CHECK(g_detector_calls.calls >= 1);
    CHECK_EQ(g_detector_calls.other_budget, std::size_t{0});
    // Every call went through the program's seam: the enumerations' calls, as printed and as examine
    // makes them, and one for each claim whose turn was put to the detector.
    CHECK(has(ran.text, " successors in check, " + std::to_string(enumeration_calls) + " detector calls, "));
    CHECK_EQ(static_cast<std::uint64_t>(g_detector_calls.calls), enumeration_calls + turn_checks);
    std::printf("  %s 1: %zu of 8 positions undecided by %s, %zu found; %zu detector calls through the seam (%llu the enumerations', %llu "
                "turn checks), each with the budget as applied\n",
                b.flag, n, fm::existence_name(b.cause), found, g_detector_calls.calls, static_cast<unsigned long long>(enumeration_calls),
                static_cast<unsigned long long>(turn_checks));
    // An enumeration's budget leaves positions undecided; a detector's reaches every call.
    if (b.cause == fm::Existence::UndecidedGenerator ? n >= 1 : g_detector_calls.calls >= 1) ++shown;
  }
  // Not vacuous: each budget of 1 was shown applied, and the enumeration asked the detector under some.
  CHECK_EQ(shown, std::size(budgets));
  CHECK(enumerations_asked >= 1);
}

TEST(mates_the_program_fails_on_a_planted_miss_and_on_a_planted_false_mate) {
  Records r;
  // A miss: the search's proven wins dropped (only the position before Qxf7 has one).
  fm::Seams miss;
  miss.on_outcome = [](fractal::SearchOutcome& out) {
    if (fractal::proves_win(out.result)) out.result = fractal::SearchResult{100, fractal::Bound::Exact, true};
  };
  const Ran m = program(r, r.base(), miss);
  CHECK_EQ(m.status, 1);
  CHECK(has(m.text, "found at depth one: 0\n"));
  CHECK(has(m.text, "missed: 1\n"));
  CHECK(has(m.text, "findings: 1\n"));
  CHECK(has(m.text, "  MISSED at t0db-0001 turn 6 "));
  // The mate is one move, so the root's mate check answers and no child of the root is searched.
  CHECK(has(m.text, "the witness's child: never searched"));
  // Where the mate is a turn of two moves the root is searched: the witness's successor reached the search's look, and its
  // child is reported as the search met it.
  const Ran two = program(r, {"--mates", "all", "--records", r.records}, miss, [](const std::string&) { return std::vector<GameState>{on_two_boards()}; });
  CHECK_EQ(two.status, 1);
  CHECK(has(two.text, "missed: 1\n"));
  CHECK(has(two.text, "the witness's child: searched as root child "));
  const std::string msum = checksum_of(m.text);
  REQUIRE(!msum.empty());
  const Ran m_right = program(r, with(r.base(), {"--expect", msum}), miss);
  CHECK_EQ(m_right.status, 1);
  CHECK(has(m_right.text, "checksum as expected: " + msum));
  CHECK(has(m_right.text, "findings: 1\n"));
  const Ran m_wrong = program(r, with(r.base(), {"--expect", "1"}), miss);
  CHECK_EQ(m_wrong.status, 1);
  CHECK(has(m_wrong.text, "CHECKSUM DIFFERS"));
  // A false mate: a proven win at distance 1 planted at the first position, the start, where no
  // turn mates (each run counts its positions afresh).
  std::size_t seen = 0;
  const auto false_mate = [&seen]() {
    seen = 0;
    fm::Seams planted;
    planted.on_outcome = [&seen](fractal::SearchOutcome& out) {
      if (seen++ == 0) out.result = fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Exact, true};
    };
    return planted;
  };
  const Ran f = program(r, r.base(), false_mate());
  CHECK_EQ(f.status, 1);
  CHECK(has(f.text, "found at depth one: 1\n"));
  CHECK(has(f.text, "false mates: 1 (where no legal turn mates: 1; whose turn does not replay or mate: 1)\n"));
  CHECK(has(f.text, "findings: 1\n"));
  CHECK(has(f.text, "  FALSE MATE at t0db-0001 turn 0 "));
  const std::string fsum = checksum_of(f.text);
  REQUIRE(!fsum.empty());
  const Ran f_right = program(r, with(r.base(), {"--expect", fsum}), false_mate());
  CHECK_EQ(f_right.status, 1);
  CHECK(has(f_right.text, "checksum as expected: " + fsum));
  const Ran f_wrong = program(r, with(r.base(), {"--expect", "1"}), false_mate());
  CHECK_EQ(f_wrong.status, 1);
  // Unplanted, the same program passes.
  const Ran clean = program(r, r.base());
  CHECK_EQ(clean.status, 0);
  std::printf("  the program with a planted miss: status %d, %d with its checksum expected (%s); with a planted false mate: status %d, "
              "%d with its checksum expected (%s); unplanted: %d\n",
              m.status, m_right.status, msum.c_str(), f.status, f_right.status, fsum.c_str(), clean.status);
  // Not vacuous: the plants moved the checksum off the clean run's.
  CHECK(msum != checksum_of(clean.text));
  CHECK(fsum != checksum_of(clean.text));
}

TEST(mates_the_program_counts_a_proven_win_at_a_lower_bound_as_a_claim) {
  // The search's own LOWER-bound claim, no seam planted: the root stopped by its budget after a
  // mating turn.
  const GameState s = too_wide_for_the_root();
  REQUIRE(s.multiverse().board_count() == 4);
  fm::Budgets b;
  b.generator_stored = 1000;  // the enumeration's budget: the case needs the search's side only
  fm::Examiner ex(boot(), default_search(), b);
  const fm::Verdict v = ex.examine(s);
  REQUIRE(v.look.root_generator_stop == fractal::BudgetStop::Nodes);
  REQUIRE(v.look.root_skipped);
  REQUIRE(v.look.result.bound == fractal::Bound::Lower);
  REQUIRE(v.look.result.proven);
  REQUIRE(v.look.result.value == fractal::mating_at(1));
  CHECK(v.look.claims);
  CHECK(v.look.turn_check == fm::TurnCheck::Mates);
  // The program, with its own seams, on that position (given as set (b)): the claim is counted as
  // examine counts it, found or the search's mate confirmed, and fails nothing.
  Records r;
  const AllPositions it = [](const std::string&) { return std::vector<GameState>{too_wide_for_the_root()}; };
  const Ran ran = program(r, {"--mates", "all", "--records", r.records, "--enum-stored", "1000"}, {}, it);
  CHECK_EQ(ran.status, 0);
  const bool found = v.cls == fm::Class::Found;
  CHECK(found || v.cls == fm::Class::Undecided);
  CHECK(has(ran.text, "found at depth one: " + std::string(found ? "1" : "0") + "\n"));
  CHECK(has(ran.text, "the search's mate confirmed by replay and detector: " + std::string(found ? "0" : "1") + ")"));
  CHECK(has(ran.text, "missed: 0\n"));
  CHECK(has(ran.text, "findings: 0\n"));
  // The search that examined the position is the search the program holds: this root is stopped by
  // its node budget, so a program whose examining search had another budget (while its header and
  // on_search showed the default one) would spend other nodes here.
  CHECK(has(ran.text, "search nodes: " + std::to_string(v.look.counters.nodes) + ";"));
  std::printf("  a root too wide for its budget: stopped by %s after %llu turns, value mating at 1, %s, proven, %s; the program: %s, "
              "status %d, %llu search nodes\n",
              fractal::budget_stop_name(v.look.root_generator_stop), static_cast<unsigned long long>(v.look.root_yielded),
              fractal::bound_name(v.look.result.bound), fm::turn_check_name(v.look.turn_check), fm::class_name(v.cls), ran.status,
              static_cast<unsigned long long>(v.look.counters.nodes));
  // Not vacuous: the root skipped turns, and the claim's turn was put to the detector.
  CHECK(v.look.root_yielded >= 1);
  CHECK(v.look.counters.nodes >= 1);
}

// The --times file's rows: each row's place and its last column, the search's claim.
std::vector<std::pair<std::string, std::string>> claims_in(const std::string& times) {
  std::ifstream in(times);
  std::vector<std::pair<std::string, std::string>> rows;
  std::string line;
  std::getline(in, line);  // the column names
  if (line.substr(line.rfind('\t') + 1) != "search_claim") return rows;
  while (std::getline(in, line)) {
    const std::size_t a = line.find('\t');
    const std::size_t b = line.find('\t', a + 1);
    rows.emplace_back(line.substr(a + 1, b - a - 1), line.substr(line.rfind('\t') + 1));
  }
  return rows;
}

TEST(mates_each_undecided_line_and_every_times_row_say_the_searchs_claim) {
  const std::string none = "no claim";
  const std::string mates = "a mate in one, its turn mates";
  const std::string not_replayed = "a mate in one, its turn does not replay";
  const std::string not_mate = "a mate in one, its turn does not mate";
  const std::string undecided = "a mate in one, its turn undecided by the detector";
  // The library: the claim of a look, and its mark.
  fm::SearchLook k;
  CHECK(fm::claim_of(k) == fm::TurnCheck::NoClaim);
  CHECK_EQ(fm::claim_mark(k), none);
  k.claims = true;
  k.turn_check = fm::TurnCheck::Mates;
  CHECK_EQ(fm::claim_mark(k), mates);
  k.turn_check = fm::TurnCheck::Undecided;
  CHECK_EQ(fm::claim_mark(k), undecided);
  // An undecided position's line says the claim: none, or confirmed.
  fm::Tally t;
  fm::Verdict plain;
  plain.cls = fm::Class::Undecided;
  plain.enumeration.existence = fm::Existence::UndecidedGenerator;
  fm::add(t, fm::Position{one_board(), "plain", 1}, plain);
  fm::Verdict confirmed = plain;
  confirmed.look.claims = true;
  confirmed.look.turn_check = fm::TurnCheck::Mates;
  fm::add(t, fm::Position{one_board(), "confirmed", 1}, confirmed);
  REQUIRE(t.undecided.size() == 2);
  CHECK(has(t.undecided[0], "; the search's claim: " + none));
  CHECK(has(t.undecided[1], "; the search's claim: " + mates));
  CHECK_EQ(t.undecided_search_confirmed, std::size_t{1});
  // The program, every position undecided by the enumeration's budget: each undecided line and each
  // times row say the claim, the position before Qxf7 its confirmed mate, the others none.
  Records r;
  const std::vector<fm::Position> set = r.positions();
  REQUIRE(set.size() == 8);
  const std::string times1 = r.file("claims-1.tsv");
  const Ran a = program(r, with(r.base(), {"--enum-nodes", "1", "--times", times1}));
  CHECK_EQ(a.status, 0);
  CHECK(has(a.text, "undecided: 8 "));
  std::vector<std::pair<std::string, std::string>> want;
  for (std::size_t i = 0; i < set.size(); ++i) {
    const std::string& mark = i == 6 ? mates : none;
    want.emplace_back(set[i].where, mark);
    CHECK(has(a.text, "  undecided " + set[i].where + " ("));
    const std::size_t at = a.text.find("  undecided " + set[i].where + " (");
    const std::string line = at == std::string::npos ? std::string() : a.text.substr(at, a.text.find('\n', at) - at);
    CHECK(has(line, "; the search's claim: " + mark));
  }
  CHECK(claims_in(times1) == want);
  // Every row, whatever the class: a claim planted at the start with no turn (it does not replay),
  // one at the position after 1. e4 (a legal turn that does not mate), the found mate, and none.
  std::size_t seen = 0;
  fm::Seams planted;
  planted.on_outcome = [&seen](fractal::SearchOutcome& out) {
    const std::size_t i = seen++;
    if (i == 0) out.turn.reset();
    if (i <= 1) out.result = fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Exact, true};
  };
  const std::string times2 = r.file("claims-2.tsv");
  const Ran b = program(r, with(r.base(), {"--times", times2}), planted);
  CHECK_EQ(b.status, 1);
  const std::vector<std::pair<std::string, std::string>> rows2 = claims_in(times2);
  REQUIRE(rows2.size() == 8);
  CHECK_EQ(rows2[0].second, not_replayed);
  CHECK_EQ(rows2[1].second, not_mate);
  CHECK_EQ(rows2[6].second, mates);
  CHECK_EQ(rows2[3].second, none);
  // A detector that never decides: the enumeration and the turn check both undecided, so the position
  // before Qxf7 is undecided with its claim's turn undecided by the detector, on its line and its row.
  fm::Seams stopped;
  stopped.detect_mate = &fractal_search_test::stopped_detector;
  const std::string times3 = r.file("claims-3.tsv");
  const Ran c = program(r, with(r.base(), {"--times", times3}), stopped);
  CHECK_EQ(c.status, 0);
  const std::vector<std::pair<std::string, std::string>> rows3 = claims_in(times3);
  REQUIRE(rows3.size() == 8);
  CHECK_EQ(rows3[6].second, undecided);
  CHECK(has(c.text, "  undecided " + set[6].where + " ("));
  CHECK(has(c.text, "; the search's claim: " + undecided + "\n"));
  // A claim whose turn the detector left undecided is not a confirmed mate: the count of confirmed
  // claims among the undecided stays 0 here, and is 1 where the claim's turn mates (run a).
  CHECK(has(c.text, "of them, the search's mate confirmed by replay and detector: 0)\n"));
  CHECK(has(a.text, "of them, the search's mate confirmed by replay and detector: 1)\n"));
  std::printf("  the claim: on each undecided line and each times row; at --enum-nodes 1 the 8 positions undecided, %s's claim "
              "confirmed; planted: %s, %s; a detector that never decides: %s\n",
              set[6].where.c_str(), rows2[0].second.c_str(), rows2[1].second.c_str(), rows3[6].second.c_str());
  // Not vacuous: the rows were read, eight a run.
  CHECK_EQ(claims_in(times1).size(), std::size_t{8});
}

// A detector that calls every position checkmate, its search run to its end: what the second judge is there for.
t5d::MateResult always_checkmate(const GameState&, t5d::Detector, const t5d::SearchBudget&) {
  t5d::MateResult r;
  r.verdict = t5d::Outcome::Checkmate;
  r.stats.exhaustive = true;
  return r;
}

TEST(mates_a_second_judge_confirms_or_refutes_the_detectors_mate) {
  const fm::Budgets b;
  CHECK(fm::judge_mate(fractal_test::hand_built_checkmate(), b) == fm::Judge::NoTurn);
  // No legal turn and no check is a stalemate; a check with an answer is no mate.
  CHECK(fm::judge_mate(fractal_test::hand_built_stalemate(), b) == fm::Judge::Refuted);
  const GameState s = check_no_mate();
  const Facts f = facts_of(s);
  REQUIRE(f.mating == 0);
  std::optional<std::vector<Move>> checking;
  for (const std::vector<Move>& t : f.others) {
    GameState g = s;
    for (const Move& m : t) g.apply(m);
    g.submit();
    if (!checking && t5d::in_check(g)) {
      checking = t;
      CHECK(fm::judge_mate(g, b) == fm::Judge::Refuted);
    }
  }
  REQUIRE(checking.has_value());
  // The naive detector's word on the same three, and nothing where it does not finish.
  CHECK(fm::naive_word(fractal_test::hand_built_checkmate(), b) == std::optional<bool>(true));
  CHECK(fm::naive_word(fractal_test::hand_built_stalemate(), b) == std::optional<bool>(false));
  CHECK(fm::naive_word(s, b) == std::optional<bool>(false));
  fm::Budgets starved;
  starved.detector_nodes = 1;
  CHECK(!fm::naive_word(fractal_test::hand_built_checkmate(), starved).has_value());
  // It overrules the generator, which shares its search with the other detector, and its silence changes nothing.
  CHECK(fm::weigh(fm::Judge::NoTurn, false) == fm::Judge::Refuted);
  CHECK(fm::weigh(fm::Judge::NoTurn, true) == fm::Judge::NoTurn);
  CHECK(fm::weigh(fm::Judge::NoTurn, std::nullopt) == fm::Judge::NoTurn);
  CHECK(fm::weigh(fm::Judge::Unfinished, true) == fm::Judge::Unfinished);
  // One node does not bring the generator to its end.
  fm::Budgets one;
  one.generator_nodes = 1;
  CHECK(fm::judge_mate(fractal_test::hand_built_checkmate(), one) == fm::Judge::Unfinished);
  // Left so, the claim stands on the detector's word, and is counted as unfinished and not as confirmed.
  fm::Examiner hurried(boot(), program_search(), one);
  const fm::Verdict left = hurried.examine(one_board());
  CHECK(left.look.judge == fm::Judge::Unfinished);
  CHECK(left.look.turn_check == fm::TurnCheck::Mates);
  fm::Tally unfinished;
  fm::add(unfinished, {one_board(), "here", 1}, left);
  CHECK_EQ(unfinished.judged_unfinished, std::size_t{1});
  CHECK_EQ(unfinished.judged_no_turn, std::size_t{0});
  // Through the examination: a search that claims that checking turn mates, and a detector that says so too. The detector's
  // word alone would count it found; the judge makes it a false mate, and a finding.
  fm::Seams lying;
  lying.detect_mate = &always_checkmate;
  lying.on_outcome = [&checking](fractal::SearchOutcome& out) {
    out.result = fractal::SearchResult{fractal::mating_at(1), fractal::Bound::Lower, true};
    out.turn = *checking;
  };
  const fm::Verdict v = examined(s, {}, lying);
  CHECK(v.look.judge == fm::Judge::Refuted);
  CHECK(v.look.turn_check == fm::TurnCheck::NotMate);
  CHECK(v.cls == fm::Class::FalseMate);
  CHECK(fm::finding_line({s, "here", 1}, v).find("the second judge refutes it") != std::string::npos);
  fm::Tally t;
  fm::add(t, {s, "here", 1}, v);
  CHECK_EQ(t.judged_refuted, std::size_t{1});
  CHECK_EQ(fm::finding_count(t), std::size_t{1});
  // And the program's line, on records with one mate.
  Records r;
  const Ran ran = program(r, r.base());
  CHECK_EQ(ran.status, 0);
  CHECK(has(ran.text, "run to its end: 1 confirmed (1 of them by the naive detector too, which shares no search with it), 0 refuted, 0 not finished"));
  std::printf("  checkmate confirmed, a stalemate and an answered check refuted, one node unfinished; a mate that the search and a lying detector agree on is a false mate\n");
}

}  // namespace

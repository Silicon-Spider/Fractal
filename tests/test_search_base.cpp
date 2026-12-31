// tests/test_search_base.cpp - the tests of the base of the search (include/fractal/search.hpp;
// docs/SPEC.md 5.3, 5.4, 5.5, 6.1, 6.3; NM15 on tiny multiverses).
//
// New code, written for Fractal from the spec's text and the rulebook. It reads the copied
// engine through its public headers, the random-game helpers of tests/relation_games.hpp, the
// position builder of tests/eval_positions.hpp and the hand-built checkmate and stalemate of
// tests/mate_positions.hpp; it implements no rule, and takes no position or test from any
// other implementation or engine. The reference, the positions, the search run with its node
// hook and the node checks were moved to tests/search_reference.hpp, which the search's later
// suites read too; three things changed there with the driver (that header's comment, and
// docs/gates/G1c-driver.md, "What it is"), and no case's meaning or pin here. Every search here runs on SearchOptions::plain() (through
// small_options), the first piece's search node for node: no table, no deepening, no
// aspiration, no PVS - but where cases 12 to 17 say otherwise. The hint of the band cases is packed sub-moves, as the table keeps it.
//
// THE REFERENCE every value is held to is plain minimax, written here and sharing no code with
// the library's search: every legal turn a turn generator yields with a neutral scorer (every
// option 0) and no node budget, the same verdicts (a generator exhausted with no turn, then
// in_check: mated at -(kScoreClamp + kMaxPly + 1 - ply), else 0), the same evaluation at depth
// 0 through an evaluator of its own. Its value of a node is the FULL-WIDTH value the search's
// proven claims are about (search.hpp, "Results").
//
// THE POSITIONS: the starts of the six tiny set-ups the engine has (Very Small, Very Small -
// Open, Small, Focused - Just Kings, Just Pawns and Just Brawns) and the turn starts of two short
// seeded games of each; and positions built by hand - the checkmate and the stalemate, a mate in
// one, two roots whose replies tempt the candidate limit (below), a position with an optional
// board for each side, and positions of one, three and many playable boards for the bands.
//
// THE TEMPTING POSITIONS (NM15's second half). Two timelines, an odd game, White to move: timeline
// 0's only board at half-turn 2, and timeline +1 (White's first branch) whose only board, at
// half-turn 5, has Black to move. After any White turn Black's board on 0 is mandatory and the
// board on +1 optional (ahead of the present). (A) "No candidate": Black has no piece on timeline
// 0; after White's Qf3-e3 Black has nothing to capture either, so every legal Black turn is a
// quiet jump from +1 onto 0 - a quiet move on the optional board - and the candidate set holds
// no legal turn. (B) "Mated candidates": after White's Bd1-c2, every Black candidate (there is
// one, the queen's jump from +1 that takes the bishop) lets White mate at once, and a quiet jump
// from +1 escapes. Both placements were first found by a scratch random search over such
// two-timeline positions; they are written out by hand below, and each case first proves the
// property it rests on from the generator and the detector, so that a change in the engine
// cannot leave the case testing nothing.
//
// The cases, each isolated:
//  1. NM15, first half: with the candidate limit off, the search's value equals the reference's
//     at depths 1 to 3 (a depth only while the reference's tree stays small), with the
//     bootstrap net and test net 1; the root's result exact and proven; its turn legal and
//     worth the value.
//  2. NM15, second half: with the limit on, every proven claim at the root holds of the
//     reference's value (so no reported mate is refuted); at depth 1 the value equals the
//     reference's (the root keeps the full set); the tempting positions widen.
//  3. Verdicts by hand: checkmate, stalemate, a mate in one at depth 2, and the node limit swept
//     over the mate in one.
//  4. The bands: what a sum tells, by the layout alone and on every turn the generator yields on
//     positions of one, three and many playable boards, with a hint; the order of the turns;
//     each option's score; the ordering values.
//  5. The budget rule: a generator budget too small to yield a turn, both budgets too small, a
//     generator stopped after yielding turns, a scorer and a generator made to throw, a witness
//     that fails the submission test; a generator and a detector stopped by positions held
//     acting as ones stopped by nodes; the counters telling the three stops (nodes, positions
//     held, the memory ceiling) apart, and what the generators spent.
//  6. Honest bounds, at every node of every search above, and over node limits swept.
//  7. Determinism: twice, and on every kernel path.
//  8. in_check and the detector asked only where they may be: in_check where a generator was
//     exhausted with no turn and where the detector proved there is none; and there the check
//     status in_check's, never the detector's own split.
//  9. Pins: value, line and node count at depth 3, recorded from this implementation.
// 10. The proof typing (docs/gates/G1c-driver.md, "A correction to the base's proof typing"):
//     node_result case by case and over a grid; a mate in one beside optional boards, whose
//     siblings the candidate limit leaves unproven, proven a win at depths 3 and 4; and a node
//     all of whose turns lose, the best one's win proven only as LOWER (built with the seams),
//     proving its loss as UPPER, and never once it skipped a turn.
// 11. The turn finder alone (turn_finder.hpp): step 1's order of trial against a reading of it by
//     hand, with a scorer and without; step 3's turn, steps 2 and 4 left out (max_conflicts 0), on a
//     position of two mandatory boards where no one move is a whole turn, and on wide ones;
//     checkmates and stalemates proven to have no turn; a budget that stops, and a state that is no
//     turn start; turn starts of seeded games and drawn positions, with steps 2 and 4 and without
//     them, each answer against the submission test, the detector and every legal turn where they can
//     be listed; and every allocation of it made to fail, one at a time. Step 2 has cases of its own,
//     15 and 16, and step 4 has 17.
// 12. The turn finder in the search (SearchOptions::turn_finder): off, the searches that ask the
//     detector pinned to what they were before it; on, at the root, at inner nodes and at q-nodes
//     in check whose generator and detector stop - who is asked, in which order and how often,
//     and what one turn may claim; a finder that answers nothing; its proof of no turn; a step of it
//     that throws; the whole driver with it; and its moves tried in the order of the search's killers
//     and history.
// 13. A generator budget for the q-nodes (SearchOptions::quiescence_generator_nodes): 0 is
//     generator_nodes, node for node; a value of its own bounds the q-nodes' generators and no
//     other.
// 14. The ranges of the four settings of 12 and 13, their largest values, and their fields in the
//     table's tag.
// 15. The clause search alone (turn_clauses.hpp, the finder's step 2): a turn exactly when one is in
//     its reach, against every legal turn listed; four positions by hand, for a new timeline's
//     half-turn, a board with no move, a place with no board and a jump that plays both boards of a
//     capture; larger positions, against the detector and the same with the colours exchanged; the
//     ends of two self-play games; its limit swept, and the same answer twice; every other reading of
//     the rules; and its answers and dead ends pinned.
// 16. The clause search in the search: its turn at the root, at inner nodes and at q-nodes in check;
//     left out (SearchOptions::turn_finder_conflicts 0), the searches of the finder that had no such
//     step; stopped by its limit, the detector as with the finder off; and the two ends of 15 as roots.
// 17. New timelines one after another (the finder's step 4): positions by hand where from two to seven
//     are needed, and their twins where the board the last one wakes leaves no turn; where one of two
//     must come first; where the move that ends the turn is unsafe as any but the last; and where more
//     are needed than it asks for clause searches; the end of a self-play game that needs seven, alone
//     and as a root; drawn positions with many inactive timelines, against every legal turn where they
//     can be listed and the detector where not, step 3 asked first; its limit swept, and the same answer
//     twice; the reason it lets a move go for good, on random turns; every other reading of the rules;
//     its answers and dead ends pinned; and its turn in the search, at roots, at an inner node and at a
//     q-node in check.
// The scorer's interface takes doubles: the tests read them through fractal::exact_integer.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "eval_positions.hpp"
#include "failing_allocation.hpp"
#include "fractal/evaluator.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/notation.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "fractal/turn_clauses.hpp"
#include "fractal/turn_finder.hpp"
#include "mate_positions.hpp"
#include "relation_games.hpp"
#include "search_reference.hpp"
#include "t5d/board.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"
#include "test_rulesets.hpp"
#include "test_support.hpp"

using namespace t5d;
using fractal::Bound;
using fractal::NodeEnd;
using fractal::NodeReport;
using fractal::Search;
using fractal::SearchOptions;
using fractal::SearchOutcome;
using fractal::SearchResult;
using fractal::SearchSeams;
using fractal::SumReading;
using fractal_test::board_of;
using fractal_test::sq;

using namespace fractal_search_test;

// ==== 1. NM15, first half ===========================================================================

TEST(search_nm15_with_the_candidate_limit_off_equals_plain_minimax) {
  std::size_t compared = 0;
  std::uint64_t search_nodes = 0;
  const std::uint64_t ref_before[2] = {reference(0).expanded(), reference(1).expanded()};
  std::size_t by_depth[4] = {0, 0, 0, 0};
  for (const Pos& p : positions()) {
    for (int net = 0; net < 2; ++net) {
      for (const int depth : depths_of(p)) {
        const int want = reference(net).value(p.state, depth, 0);
        const Run run = run_search(net_of(net), p.state, depth, small_options(false));
        const std::string where = p.name + ", " + net_name(net) + ", depth " + std::to_string(depth);
        ++compared;
        ++by_depth[depth];
        search_nodes += run.out.counters.nodes;
        if (run.out.result.value != want) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": search " + std::to_string(run.out.result.value) + ", minimax " + std::to_string(want));
        }
        if (run.out.result.bound != Bound::Exact || !run.out.result.proven) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": the root's result is not exact and proven");
        }
        CHECK_EQ(run.out.counters.candidate_stops, std::uint64_t{0});
        CHECK_EQ(run.out.counters.widenings, std::uint64_t{0});
        if (run.out.turn) {
          // The turn is legal, and worth the value.
          const std::optional<GameState> child = replayed(p.state, *run.out.turn);
          if (!child) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": the root's turn is not legal");
          } else if (-reference(net).value(*child, depth - 1, 1) != want) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": the root's turn is not worth the value");
          }
        } else if (fractal::is_mate_score(want) ? want != ref_mated(0) : want != 0) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": no turn, but the position is not terminal");
        }
      }
    }
  }
  std::printf("  NM15 (limit off): %zu positions, %zu comparisons (depth 1: %zu, 2: %zu, 3: %zu); search nodes %llu; reference positions expanded %llu\n",
              positions().size(), compared, by_depth[1], by_depth[2], by_depth[3], static_cast<unsigned long long>(search_nodes),
              static_cast<unsigned long long>(reference(0).expanded() - ref_before[0] + reference(1).expanded() - ref_before[1]));
}

// ==== 2. NM15, second half ===========================================================================

TEST(search_nm15_with_the_candidate_limit_on_reports_no_refuted_mate) {
  std::size_t compared = 0;
  std::size_t changed = 0;
  std::size_t proven_mates = 0;
  std::size_t optional_best = 0;  // depth-1 roots whose best turn plays a quiet move on an optional board
  std::uint64_t stops = 0;
  for (const Pos& p : positions()) {
    for (int net = 0; net < 2; ++net) {
      for (const int depth : depths_of(p)) {
        const int want = reference(net).value(p.state, depth, 0);
        const Run run = run_search(net_of(net), p.state, depth, small_options(true));
        const std::string where = p.name + ", " + net_name(net) + ", depth " + std::to_string(depth);
        ++compared;
        stops += run.out.counters.candidate_stops;
        const SearchResult& r = run.out.result;
        if (r.value != want) ++changed;
        if (fractal::proves_win(r) || fractal::proves_loss(r)) ++proven_mates;
        if (r.proven) {
          const std::string bad = claim_failure(r, want);
          if (!bad.empty()) t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted claim at the root: " + bad);
        }
        if (fractal::proves_win(r) && want < r.value) t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted win");
        if (fractal::proves_loss(r) && want > r.value) t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted loss");
        if (depth == 1) {
          // At depth 1 only the root's set matters, and the root keeps every legal turn.
          if (r.value != want || r.bound != Bound::Exact || !r.proven) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": at depth 1 the limit changed the root");
          }
          if (run.out.turn) {
            for (const Move& m : *run.out.turn) {
              if (!m.capture() && !m.promotes() && p.state.playable_by_mover(m.from_timeline) && !p.state.mandatory(m.from_timeline)) {
                ++optional_best;
                break;
              }
            }
          }
        }
        if (run.out.turn && !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": an illegal turn");
      }
    }
  }
  std::printf("  NM15 (limit on): %zu comparisons; the limit changed the value in %zu; %zu proven mates, none refuted; %llu candidate stops; "
              "%zu depth-1 bests on an optional board\n",
              compared, changed, proven_mates, static_cast<unsigned long long>(stops), optional_best);
  // The cases above must exercise what they guard: the limit stopped somewhere, and some root's best
  // turn plays a quiet move on an optional board (which a limit at the root would have hidden).
  CHECK(stops > 0);
  CHECK(optional_best > 0);
}

TEST(search_nm15_a_node_with_no_legal_candidate_widens) {
  // (A): after White's Qf3-e3 Black has no piece on 0 that can move and nothing to capture, so every
  // legal Black turn is a quiet jump from +1 onto 0: no legal turn is a candidate.
  const GameState root = tempting_no_candidate();
  const Neutral neutral;
  std::optional<GameState> tempting;
  {
    TurnGenerator white(root, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> t = white.next()) {
      if (text_of(t->moves, false) == "(0T1)Qf3(0T1)e3") tempting = t->result;
    }
  }
  REQUIRE(tempting.has_value());
  std::size_t replies = 0;
  {
    TurnGenerator black(*tempting, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> u = black.next()) {
      ++replies;
      bool optional_quiet = false;
      for (const Move& m : u->moves) {
        optional_quiet = optional_quiet || (!m.capture() && !m.promotes() && !tempting->mandatory(m.from_timeline));
      }
      REQUIRE(optional_quiet);
    }
  }
  REQUIRE(replies > 0);
  for (int net = 0; net < 2; ++net) {
    const Run run = run_search(net_of(net), root, 2, small_options(true));
    bool seen = false;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply != 1 || !(n.state == *tempting)) continue;
      seen = true;
      CHECK(n.rep.widened);
      CHECK(n.rep.searched > 0);
      CHECK(!fractal::is_mated_score(n.rep.result.value));
      CHECK_EQ(claim_failure(n.rep.result, reference(net).value(n.state, 1, 1)), std::string());
    }
    CHECK(seen);
    CHECK(run.out.counters.widenings > 0);
    CHECK(check_nodes(run.nodes, net, std::string("no candidate, ") + net_name(net)) > 0);
  }
}

TEST(search_nm15_a_node_whose_candidates_are_all_mated_widens) {
  // (B): after Bd1-c2, every Black candidate allows a mate in one, and a quiet move on +1 does not.
  const GameState root = tempting_mated_candidates();
  const Neutral neutral;
  std::optional<GameState> tempting;
  {
    TurnGenerator white(root, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> t = white.next()) {
      if (text_of(t->moves, false) == "(0T1)Bd1(0T1)c2") tempting = t->result;
    }
  }
  REQUIRE(tempting.has_value());
  const auto mated_next = [&](const GameState& s) {  // the side to move can mate at once, proven
    TurnGenerator g(s, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> t = g.next()) {
      const MateResult r = detect_mate(t->result, Detector::Hypercuboid, SearchBudget::nodes(1000000));
      REQUIRE(r.verdict != Outcome::Unknown);
      if (r.verdict == Outcome::Checkmate) return true;
    }
    REQUIRE(g.exhausted());
    return false;
  };
  std::size_t candidates = 0;
  std::size_t escapes = 0;
  {
    TurnGenerator black(*tempting, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> u = black.next()) {
      bool optional_quiet = false;
      for (const Move& m : u->moves) {
        optional_quiet = optional_quiet || (!m.capture() && !m.promotes() && !tempting->mandatory(m.from_timeline));
      }
      if (!optional_quiet) {
        ++candidates;
        REQUIRE(mated_next(u->result));
      } else if (escapes == 0 && !mated_next(u->result)) {
        ++escapes;  // one escape is enough
      }
    }
  }
  REQUIRE(candidates > 0);
  REQUIRE(escapes > 0);
  // The search at the tempting node, as a child of the root, to depth 3 below it.
  for (int net = 0; net < 2; ++net) {
    const Run run = run_search(net_of(net), root, 4, small_options(true));
    const std::string where = std::string("mated candidates, ") + net_name(net);
    bool seen = false;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply != 1 || !(n.state == *tempting)) continue;
      seen = true;
      CHECK(n.rep.widened);
      CHECK(!fractal::is_mated_score(n.rep.best));
      CHECK(!fractal::proves_loss(n.rep.result));
      const int v = reference(net).value(n.state, 3, 1);
      CHECK(!fractal::is_mated_score(v));
      CHECK_EQ(claim_failure(n.rep.result, v), std::string());
    }
    CHECK(seen);
    CHECK(run.out.counters.widenings > 0);
    CHECK(!fractal::proves_win(run.out.result) || claim_failure(run.out.result, reference(net).value(root, 4, 0)).empty());
    // Every node two turns down and below (the claims of the root and of its other children, at
    // depths 4 and 3, are held to the reference by the long case below).
    check_nodes(run.nodes, net, where, 2);
  }
}

TEST(long_search_nm15_the_tempting_roots_hold_to_the_reference_at_every_node) {
  // The two tempting roots at depth 4, the limit on and off, every node's claim held to the
  // reference - the root's included, which the default cases leave out for time.
  for (const GameState& root : {tempting_no_candidate(), tempting_mated_candidates()}) {
    for (int net = 0; net < 2; ++net) {
      for (const bool limit : {false, true}) {
        const Run run = run_search(net_of(net), root, 4, small_options(limit));
        const int want = reference(net).value(root, 4, 0);
        if (!limit) CHECK_EQ(run.out.result.value, want);
        if (!limit) CHECK(run.out.result.proven);
        if (run.out.result.proven) CHECK_EQ(claim_failure(run.out.result, want), std::string());
        check_nodes(run.nodes, net, std::string("tempting root at depth 4, ") + net_name(net) + (limit ? ", limit on" : ", limit off"));
      }
    }
  }
}

// ==== 3. Verdicts by hand =============================================================================

TEST(search_verdicts_checkmate_and_stalemate_at_the_root) {
  for (int net = 0; net < 2; ++net) {
    for (const bool limit : {false, true}) {
      const Run mate = run_search(net_of(net), fractal_test::hand_built_checkmate(), 1, small_options(limit));
      CHECK_EQ(mate.out.result.value, -fractal::kMate);
      CHECK_EQ(mate.out.result.value, fractal::mated_at(0));
      CHECK(mate.out.result.bound == Bound::Exact);
      CHECK(mate.out.result.proven);
      CHECK(fractal::proves_loss(mate.out.result));
      CHECK(!mate.out.turn.has_value());
      CHECK_EQ(mate.out.counters.mates, std::uint64_t{1});
      CHECK_EQ(mate.out.counters.checks_asked, std::uint64_t{1});
      CHECK_EQ(mate.out.counters.detector_calls, std::uint64_t{0});
      const Run stale = run_search(net_of(net), fractal_test::hand_built_stalemate(), 3, small_options(limit));
      CHECK_EQ(stale.out.result.value, 0);
      CHECK(stale.out.result.bound == Bound::Exact);
      CHECK(stale.out.result.proven);
      CHECK(!fractal::proves_loss(stale.out.result) && !fractal::proves_win(stale.out.result));
      CHECK(!stale.out.turn.has_value());
      CHECK_EQ(stale.out.counters.stalemates, std::uint64_t{1});
      CHECK_EQ(stale.out.counters.mates, std::uint64_t{0});
    }
  }
  // The helpers.
  CHECK(fractal::is_mate_score(fractal::mated_at(7)) && fractal::is_mated_score(fractal::mated_at(7)));
  CHECK(fractal::is_mate_score(fractal::mating_at(7)) && !fractal::is_mated_score(fractal::mating_at(7)));
  CHECK_EQ(fractal::mate_distance(fractal::mated_at(7)), 7);
  CHECK_EQ(fractal::mate_distance(fractal::mating_at(fractal::kMaxPly)), fractal::kMaxPly);
  CHECK(!fractal::is_mate_score(fractal::kScoreClamp) && !fractal::is_mate_score(-fractal::kScoreClamp));
  CHECK(fractal::mating_at(fractal::kMaxPly) > fractal::kScoreClamp);
  CHECK(fractal::mating_at(2) > fractal::mating_at(3));
}

TEST(search_verdicts_a_mate_in_one_is_found_at_depth_two_and_proven) {
  const GameState s = mate_in_one();
  for (int net = 0; net < 2; ++net) {
    for (const bool limit : {false, true}) {
      const Run run = run_search(net_of(net), s, 2, small_options(limit));
      CHECK_EQ(run.out.result.value, fractal::mating_at(1));
      CHECK_EQ(run.out.result.value, fractal::kMate - 1);
      CHECK(run.out.result.bound == Bound::Exact);
      CHECK(run.out.result.proven);
      CHECK(fractal::proves_win(run.out.result));
      CHECK_EQ(fractal::mate_distance(run.out.result.value), 1);
      REQUIRE(run.out.turn.has_value());
      REQUIRE(!run.out.line.empty());
      CHECK(*run.out.turn == run.out.line.front());
      CHECK_EQ(text_of(run.out.line.front(), false), std::string("(0T1)Qb1(0T1)b7"));
      CHECK_EQ(run.out.line.size(), std::size_t{1});
      const std::optional<GameState> after = replayed(s, run.out.line.front());
      REQUIRE(after.has_value());
      CHECK(detect_mate(*after, Detector::Hypercuboid, SearchBudget::nodes(100000)).verdict == Outcome::Checkmate);
      CHECK_EQ(run.out.result.value, reference(net).value(s, 2, 0));
      // Deeper, the same mate, the same distance.
      const Run deeper = run_search(net_of(net), s, 3, small_options(limit));
      CHECK_EQ(deeper.out.result.value, fractal::kMate - 1);
      CHECK(fractal::proves_win(deeper.out.result));
    }
  }
}

TEST(search_verdicts_a_node_limit_never_makes_a_proven_mate_of_a_partial_search) {
  // The mover can mate at once; the node limit is swept over the counts below the whole search:
  // every one at depth 2, every 7th at depth 3.
  const GameState s = mate_in_one();
  for (int net = 0; net < 2; ++net) {
    for (const int depth : {2, 3}) {
      const std::uint64_t whole = run_search(net_of(net), s, depth, small_options(false)).out.counters.nodes;
      const int want = reference(net).value(s, depth, 0);
      std::size_t unproven = 0;
      for (std::uint64_t limit = 0; limit <= whole; limit += (depth == 2 ? 1 : 7)) {
        SearchOptions o = small_options(false);
        o.node_limit = limit;
        const Run run = run_search(net_of(net), s, depth, o);
        const std::string where = std::string(net_name(net)) + ", depth " + std::to_string(depth) + ", limit " + std::to_string(limit);
        CHECK(!fractal::proves_loss(run.out.result));
        if (fractal::proves_win(run.out.result) && want < run.out.result.value) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted win");
        }
        if (limit < whole) {
          CHECK(run.out.stopped);
          if (!run.out.result.proven) ++unproven;
        }
        if (!run.out.turn || !replayed(s, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
        check_nodes(run.nodes, net, where);
      }
      CHECK(unproven > 0);
    }
  }
}

// ==== 4. The bands ======================================================================================

TEST(search_bands_a_sum_tells_hint_optional_quiet_and_capture_for_any_number_of_boards) {
  t5d_test::Rng rng(4242);
  std::size_t sums = 0;
  for (const int n : {1, 2, 3, 4, 5, 7, 8, 12, 13, 30, 64, 66, 100, 249, 1000, 4096, 65536, 100000, 130000}) {
    const std::optional<fractal::BandLayout> l = fractal::BandLayout::make(n);
    REQUIRE(l.has_value());
    CHECK(l->capture > static_cast<std::int64_t>(n) * l->quiet_levels);
    CHECK(l->optional > static_cast<std::int64_t>(n) * (l->capture + fractal::kMaxCaptureKey));
    CHECK(l->hint > static_cast<std::int64_t>(n) * l->optional + (l->optional - 1));
    CHECK((l->hint_moves + 1) * l->hint <= fractal::kExactLimit);
    for (int trial = 0; trial < 400; ++trial) {
      // A turn: each board's option drawn at random, the extremes favoured.
      const int h_target = rng.below(l->hint_moves + 1);
      SumReading want;
      std::int64_t sum = 0;
      int hinted_left = h_target;
      const int boards_drawn = std::min(n, 40);  // the rest leave their boards (0)
      const int style = rng.below(4);
      for (int b = 0; b < boards_drawn; ++b) {
        const int kind = style == 0 ? rng.below(4) : style == 1 ? 2 : style == 2 ? 3 : 1;  // leave, quiet, capture, optional
        std::int64_t score = 0;
        bool movable = true;
        switch (kind) {
          case 0: score = 0; movable = false; break;
          case 1: score = 1 + rng.below(l->quiet_levels); break;
          case 2:
            score = l->capture + (rng.below(2) == 0 ? fractal::kMaxCaptureKey : rng.below(fractal::kMaxCaptureKey + 1));
            want.capture = true;
            break;
          default:
            score = -l->optional + rng.below(l->quiet_levels);
            ++want.optional_quiet;
            break;
        }
        if (movable && hinted_left > 0) {
          score += l->hint;
          --hinted_left;
          ++want.hinted;
        }
        sum += score;
      }
      if (n > boards_drawn && style == 1) {
        // The other boards at their extremes too: all optional quiet, or all top captures.
        const std::int64_t rest = n - boards_drawn;
        if (rng.below(2) == 0) {
          sum += rest * -l->optional;
          want.optional_quiet += static_cast<int>(rest);
        } else {
          sum += rest * (l->capture + fractal::kMaxCaptureKey);
          want.capture = true;
        }
      }
      ++sums;
      const SumReading got = l->read(sum);
      if (!(got == want)) {
        t5d_test::record_failure(__FILE__, __LINE__,
                                 std::to_string(n) + " boards, sum " + std::to_string(sum) + ": read " + std::to_string(got.hinted) + "/" +
                                     std::to_string(got.optional_quiet) + "/" + std::to_string(got.capture) + ", want " +
                                     std::to_string(want.hinted) + "/" + std::to_string(want.optional_quiet) + "/" + std::to_string(want.capture));
        break;
      }
      // The candidate limit's test: with no hinted sub-move, a sum below zero is a quiet move on an
      // optional board, and conversely.
      if (want.hinted == 0) CHECK_EQ(sum < 0, want.optional_quiet > 0);
      if (want.hinted > 0) CHECK(sum > 0);
    }
    // The extremes of the range, exactly.
    CHECK(l->read(0) == (SumReading{0, 0, false}));
    CHECK(l->read(static_cast<std::int64_t>(n) * -l->optional) == (SumReading{0, n, false}));
    CHECK(l->read(static_cast<std::int64_t>(n) * (l->capture + fractal::kMaxCaptureKey)) == (SumReading{0, 0, true}));
    CHECK(l->read(l->hint + static_cast<std::int64_t>(n - 1) * -l->optional - l->optional) == (SumReading{1, n, false}));
  }
  // Beyond what a double holds exactly, no layout.
  CHECK(!fractal::BandLayout::make(150000).has_value());
  CHECK(!fractal::BandLayout::make(0).has_value());
  CHECK(fractal::BandLayout::make(1, 0) == std::nullopt);
  CHECK(fractal::exact_integer(3.0) == std::optional<std::int64_t>(3));
  CHECK(!fractal::exact_integer(0.5).has_value());
  CHECK(!fractal::exact_integer(1e300).has_value());
  std::printf("  bands: %zu sums read, 1 to 130,000 boards\n", sums);
}

namespace {

// The reading of a turn from its moves: the hint's moves it holds, its quiet moves on optional
// boards, whether it captures or promotes.
SumReading reading_of_moves(const GameState& s, const std::vector<Move>& moves, std::span<const fractal::PackedMove> hint) {
  SumReading r;
  for (const Move& m : moves) {
    if (std::any_of(hint.begin(), hint.end(), [&](const fractal::PackedMove& p) { return fractal::matches(p, m); })) ++r.hinted;
    if (m.capture() || m.promotes()) {
      r.capture = true;
    } else if (s.playable_by_mover(m.from_timeline) && !s.mandatory(m.from_timeline)) {
      ++r.optional_quiet;
    }
  }
  return r;
}

std::tuple<int, int, int> order_key(const SumReading& r) { return {r.hinted, -r.optional_quiet, r.capture ? 1 : 0}; }

struct BandTally {
  std::size_t turns = 0;
  std::size_t captures = 0;
  std::size_t quiet = 0;
  std::size_t optional = 0;
  std::size_t hinted = 0;
};

// Every turn the generator yields under the search's scorer (up to `cap`), read from its sum
// and from its moves; the sum recomputed from the scorer; the order of the readings.
void check_turns(const GameState& s, std::span<const fractal::PackedMove> hint, std::size_t cap, const std::string& where, BandTally& tally) {
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Below, hint);
  REQUIRE(scorer.fits());
  CHECK_EQ(scorer.layout().boards, static_cast<int>(s.playable_timelines().size()));
  TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(5000000));
  std::optional<std::tuple<int, int, int>> last;
  for (std::size_t k = 0; k < cap; ++k) {
    const std::optional<GeneratedTurn> t = gen.next();
    if (!t) break;
    const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
    REQUIRE(sum.has_value());
    const SumReading got = scorer.layout().read(*sum);
    const SumReading want = reading_of_moves(s, t->moves, hint);
    if (!(got == want)) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": turn " + std::to_string(k) + " " + text_of(t->moves, s.multiverse().even()) +
                                                       " reads otherwise from its sum");
      return;
    }
    std::int64_t recomputed = 0;
    for (const Move& m : t->moves) recomputed += scorer.move_score(m, m.from_timeline);
    if (recomputed != *sum) t5d_test::record_failure(__FILE__, __LINE__, where + ": a sum is not its moves' scores");
    const auto key = order_key(got);
    if (last && key > *last) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": turn " + std::to_string(k) + " is out of the bands' order");
      return;
    }
    last = key;
    ++tally.turns;
    tally.hinted += got.hinted > 0 ? 1 : 0;
    if (got.optional_quiet > 0) {
      ++tally.optional;
    } else if (got.capture) {
      ++tally.captures;
    } else {
      ++tally.quiet;
    }
  }
}

// Every option of every playable board scored as the table of spec 5.3 says.
void check_options(const GameState& s, const std::string& where) {
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Below);
  const fractal::BandLayout& l = scorer.layout();
  for (const int p : s.playable_timelines()) {
    const bool optional = !s.mandatory(p);
    CHECK_EQ(scorer.optional_board(p), optional);
    const std::int64_t leave = scorer.leave_score(p);
    CHECK_EQ(leave, std::int64_t{0});
    MoveList moves;
    append_board_moves(s, p, moves);
    for (const Move& m : moves) {
      const std::int64_t score = scorer.move_score(m, p);
      if (m.capture() || m.promotes()) {
        if (score < l.capture || score > l.capture + fractal::kMaxCaptureKey) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": a capture outside its band");
        }
      } else if (optional) {
        // Leaving an optional board scores above every quiet move on it.
        if (!(score < leave && score >= -l.optional)) t5d_test::record_failure(__FILE__, __LINE__, where + ": an optional quiet move outside its band");
      } else {
        // Leaving a mandatory board scores no higher than its lowest quiet move.
        if (!(score > leave && score <= l.quiet_levels)) t5d_test::record_failure(__FILE__, __LINE__, where + ": a quiet move outside its band");
      }
      // The arrival half of a jump onto another playable board scores 0.
      if (m.to_timeline != m.from_timeline && !m.branching() && s.playable_by_mover(m.to_timeline)) {
        CHECK_EQ(scorer.move_score(m, m.to_timeline), std::int64_t{0});
      }
    }
  }
}

}  // namespace

TEST(search_bands_every_turn_reads_from_its_sum_as_from_its_moves_and_arrives_in_band_order) {
  BandTally tally;
  std::size_t positions_read = 0;
  const auto both = [&](const GameState& s, const std::string& name, std::size_t cap) {
    ++positions_read;
    check_options(s, name);
    check_turns(s, {}, cap, name, tally);
    // With a hint: the first three moves of the 7th turn of a scorer with no hint.
    const fractal::OrderingValues ov = fractal::ordering_values(boot());
    const fractal::OptionScorer plain(s, ov, fractal::ScoreRole::Below);
    TurnGenerator gen(s, plain, TurnUnit::Successors, SearchBudget::nodes(5000000));
    std::optional<GeneratedTurn> pick;
    for (int k = 0; k < 7; ++k) {
      std::optional<GeneratedTurn> t = gen.next();
      if (!t) break;
      pick = std::move(t);
    }
    if (pick) {
      // The hint as the table keeps it: packed sub-moves (include/fractal/tt.hpp).
      std::vector<fractal::PackedMove> hint;
      for (std::size_t k = 0; k < pick->moves.size() && k < 3; ++k) {
        const std::optional<fractal::PackedMove> packed = fractal::pack(pick->moves[k]);
        REQUIRE(packed.has_value());
        hint.push_back(*packed);
      }
      check_turns(s, hint, cap, name + ", with a hint", tally);
      // The hinted turn comes first.
      const fractal::OptionScorer hinted(s, ov, fractal::ScoreRole::Below, hint);
      TurnGenerator first(s, hinted, TurnUnit::Successors, SearchBudget::nodes(5000000));
      const std::optional<GeneratedTurn> t = first.next();
      REQUIRE(t.has_value());
      CHECK_EQ(reading_of_moves(s, t->moves, hint).hinted, static_cast<int>(hint.size()));
    }
  };
  // One playable board.
  both(fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}}), "one board, a capture to make", 2000);
  both(start_of("Small"), "Small's start", 2000);
  // Three playable boards, one of them optional; and both sides' optional boards.
  both(wide_position(2, 1, 11), "three boards, one optional", 3000);
  both(optional_for_both(), "an optional board for each side", 3000);
  // Many.
  both(wide_position(1, 11, 12), "twelve boards, eleven optional", 3000);
  both(wide_position(3, 17, 13), "twenty boards, seventeen optional", 3000);
  both(wide_position(6, 0, 14), "six mandatory boards", 3000);
  // And the hand-built positions of the evaluation tests (up to 66 playable boards).
  for (const auto& [name, s] : fractal_test::hand_built()) {
    if (s.playable_timelines().size() > 1) both(s, name, 600);
  }
  std::printf("  bands: %zu positions, %zu turns read: %zu captures, %zu quiet, %zu on an optional board, %zu hinted\n", positions_read,
              tally.turns, tally.captures, tally.quiet, tally.optional, tally.hinted);
  CHECK(tally.captures > 0);
  CHECK(tally.quiet > 0);
  CHECK(tally.optional > 0);
  CHECK(tally.hinted > 0);
}

TEST(search_bands_ordering_values_are_the_means_of_the_own_material_rows) {
  // The bootstrap net (8.1): pawn 100, knight 400, bishop 450, rook 350, queen 1,200, the rest 0.
  const fractal::OrderingValues b = fractal::ordering_values(boot());
  const std::array<int, 12> want = {100, 400, 450, 350, 1200, 0, 0, 0, 0, 0, 0, 0};
  CHECK(b.value == want);
  const std::array<int, 12> ranks = {1, 3, 4, 2, 5, 0, 0, 0, 0, 0, 0, 0};
  CHECK(b.rank == ranks);
  // A test net, from its own-side kind rows over 64 squares and 5 stacks, rounded down.
  const fractal::NetParams& p = net1().params();
  const fractal::OrderingValues t = fractal::ordering_values(net1());
  bool enemy_differs = false;
  for (int k = 0; k < kPieceKindCount; ++k) {
    std::int64_t own = 0;
    std::int64_t enemy = 0;
    for (int s = 0; s < 64; ++s) {
      for (int st = 0; st < 5; ++st) {
        own += p.material[static_cast<std::size_t>(((k * 2 + 0) * 64 + s) * 5 + st)];
        enemy += p.material[static_cast<std::size_t>(((k * 2 + 1) * 64 + s) * 5 + st)];
      }
    }
    const auto floor320 = [](std::int64_t x) { return static_cast<int>(x >= 0 ? x / 320 : -((-x + 319) / 320)); };
    CHECK_EQ(t.value[static_cast<std::size_t>(k)], floor320(own));
    enemy_differs = enemy_differs || floor320(enemy) != floor320(own);
    int below = 0;
    std::vector<int> seen;
    for (const int v : t.value) {
      if (v < t.value[static_cast<std::size_t>(k)] && std::find(seen.begin(), seen.end(), v) == seen.end()) {
        seen.push_back(v);
        ++below;
      }
    }
    CHECK_EQ(t.rank[static_cast<std::size_t>(k)], below);
  }
  CHECK(enemy_differs);
  // Captures by the victim's value, then the attacker's, the lowest attacker first.
  const GameState s = fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}});
  const fractal::OptionScorer scorer(s, b, fractal::ScoreRole::Root);
  Move pawn_takes_queen;
  pawn_takes_queen.piece = pc(PieceKind::Pawn, W);
  pawn_takes_queen.captured = pc(PieceKind::Queen, B);
  pawn_takes_queen.flags = Move::kCapture;
  Move knight_takes_queen = pawn_takes_queen;
  knight_takes_queen.piece = pc(PieceKind::Knight, W);
  Move queen_takes_pawn = pawn_takes_queen;
  queen_takes_pawn.piece = pc(PieceKind::Queen, W);
  queen_takes_pawn.captured = pc(PieceKind::Pawn, B);
  Move promotes = pawn_takes_queen;
  promotes.captured = Piece();
  promotes.flags = Move::kPromotion;
  CHECK(scorer.capture_key(pawn_takes_queen) > scorer.capture_key(knight_takes_queen));
  CHECK(scorer.capture_key(knight_takes_queen) > scorer.capture_key(queen_takes_pawn));
  CHECK(scorer.capture_key(queen_takes_pawn) > scorer.capture_key(promotes));
  CHECK_EQ(scorer.capture_key(pawn_takes_queen), (1 + 5) * 12 + (11 - 1));
  CHECK(scorer.capture_key(pawn_takes_queen) <= fractal::kMaxCaptureKey);
}

// ==== 5. The budget rule ==============================================================================

TEST(search_budget_a_generator_too_small_to_yield_sends_the_node_to_the_detector) {
  std::size_t tested = 0;
  for (const Pos& p : positions()) {
    if (!stops_before_a_turn(p.state)) continue;
    if (detect_mate(p.state, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict != Outcome::Ongoing) continue;
    ++tested;
    SearchOptions o = small_options(true);
    o.generator_nodes = 1;  // the budget: the move count plus one
    for (const int depth : {1, 2}) {
      const Run run = run_search(boot(), p.state, depth, o);
      const std::string where = p.name + ", depth " + std::to_string(depth);
      CHECK(run.out.counters.generators_stopped > 0);
      CHECK(run.out.counters.detector_calls > 0);
      CHECK(run.out.counters.witnesses_searched > 0);
      CHECK(run.out.turn_from == fractal::RootTurn::Witness);
      if (!run.out.turn || !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
      CHECK(!fractal::proves_loss(run.out.result));
      CHECK(run.out.result.bound != Bound::Exact && run.out.result.bound != Bound::Upper);
      for (const NodeLog& n : run.nodes) {
        if (n.rep.end == NodeEnd::Stopped && n.rep.yielded == 0) {
          CHECK(n.rep.detector);
          CHECK(!n.rep.verdict || n.rep.result.proven);
        }
      }
      check_nodes(run.nodes, 0, where);
    }
  }
  std::printf("  budget: %zu positions whose root generator stops before its first turn\n", tested);
  CHECK(tested >= 10);
  // The budget is always more than the move count.
  SearchOptions zero;
  zero.generator_nodes = 0;
  CHECK_THROWS_AS(Search(boot(), zero), std::invalid_argument);
}

TEST(search_budget_both_budgets_too_small_give_the_static_evaluation_unproven) {
  const GameState s = start_of("Very Small");
  SearchOptions o = small_options(true);
  o.generator_nodes = 1;
  o.detector_nodes = 1;
  const Run run = run_search(boot(), s, 2, o);
  // The root's detector is asked again with its budget doubled, until it finds a turn.
  REQUIRE(run.out.turn.has_value());
  CHECK(replayed(s, *run.out.turn).has_value());
  CHECK(run.out.turn_from == fractal::RootTurn::Witness);
  // Below the root, both stop: the static evaluation, unproven, never a mate.
  std::size_t unproven = 0;
  fractal::Evaluator ev(boot(), 64);
  for (const NodeLog& n : run.nodes) {
    if (n.rep.ply == 0) continue;
    CHECK(n.rep.unproven_evaluation);
    CHECK(!n.rep.result.proven);
    CHECK(n.rep.result.bound == Bound::None);
    CHECK_EQ(n.rep.result.value, ev.evaluate(n.state).score);
    CHECK(!fractal::is_mate_score(n.rep.result.value));
    ++unproven;
  }
  CHECK(unproven > 0);
  // The root searched its witness alone: a lower bound at most, and unproven, its child's being so.
  CHECK(!run.out.result.proven);
  CHECK(run.out.result.bound == Bound::None || run.out.result.bound == Bound::Lower);
  check_nodes(run.nodes, 0, "both budgets too small");
}

TEST(search_budget_a_generator_stopped_after_yielding_turns_gives_a_lower_bound) {
  // A budget a few nodes over the move count: the first turn comes, and the generator stops
  // before the last one.
  std::size_t seen = 0;
  for (const Pos& p : positions()) {
    for (std::uint64_t extra = 2; extra <= 12; ++extra) {
      SearchOptions o = small_options(false);
      o.generator_nodes = extra;
      const Run run = run_search(boot(), p.state, 1, o);
      const NodeLog& root = run.nodes.back();
      REQUIRE(root.rep.ply == 0);
      if (root.rep.end != NodeEnd::Stopped || root.rep.yielded == 0) continue;
      ++seen;
      CHECK(root.rep.skipped);
      CHECK(run.out.result.bound == Bound::Lower || run.out.result.bound == Bound::None);
      CHECK(!fractal::proves_loss(run.out.result));
      CHECK_EQ(run.out.counters.detector_calls, std::uint64_t{0});
      if (!run.out.turn || !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": no legal turn");
      CHECK(run.out.turn_from == fractal::RootTurn::Best);
      check_nodes(run.nodes, 0, p.name + ", generator nodes " + std::to_string(extra));
    }
  }
  CHECK(seen > 0);
}

namespace {

struct GeneratorEvent {
  fractal::GeneratorPoint point;
  std::uint64_t id;
};

}  // namespace

TEST(search_budget_a_generator_that_throws_is_destroyed_and_proves_nothing) {
  const GameState s = start_of("Small");
  for (int mode = 0; mode < 3; ++mode) {
    // 0: the root's scorer throws while its generator is built; 1: the root's generator throws on
    // its third next(); 2: every generator below the root throws on its first next().
    std::vector<GeneratorEvent> events;
    std::size_t nexts = 0;
    SearchSeams seams;
    seams.on_generator = [&](fractal::GeneratorPoint point, std::uint64_t id, const GameState&) {
      events.push_back({point, id});
      if (point == fractal::GeneratorPoint::Scoring && mode == 0 && id == 1) throw std::bad_alloc();
      if (point == fractal::GeneratorPoint::Next) {
        if (mode == 1 && id == 1 && ++nexts == 3) throw std::bad_alloc();
        if (mode == 2 && id > 1) throw std::runtime_error("a generator fails");
      }
    };
    const Run run = run_search(boot(), s, 2, small_options(true), seams);
    const std::string where = "throw mode " + std::to_string(mode);
    CHECK(run.out.counters.generators_failed > 0);
    // Never asked again once it threw.
    std::vector<std::uint64_t> dead;
    for (const GeneratorEvent& e : events) {
      if (std::find(dead.begin(), dead.end(), e.id) != dead.end()) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": generator " + std::to_string(e.id) + " asked after it threw");
      }
      if (e.point == fractal::GeneratorPoint::Threw) dead.push_back(e.id);
    }
    CHECK(!dead.empty());
    CHECK(!fractal::proves_loss(run.out.result));
    // The root's own generator failed in modes 0 and 1: it skipped turns. In mode 2 its children did,
    // and nothing they return proves a bound on them from below.
    if (mode < 2) CHECK(run.out.result.bound != Bound::Exact && run.out.result.bound != Bound::Upper);
    if (mode == 2) CHECK(!run.out.result.proven);
    if (!run.out.turn || !replayed(s, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
    if (mode == 0) CHECK(run.out.turn_from == fractal::RootTurn::Witness);
    if (mode == 1) CHECK_EQ(run.out.counters.detector_calls, std::uint64_t{0});
    for (const NodeLog& n : run.nodes) {
      if (n.rep.end == NodeEnd::Failed) CHECK(n.rep.skipped || n.rep.verdict);
    }
    check_nodes(run.nodes, 0, where);
  }
}

namespace {

// A detector that answers with a witness of its choosing: the test's stand-in.
std::vector<Move> g_fake_witness;
MateResult fake_detector(const GameState& s, Detector d, const SearchBudget& b) {
  MateResult r = detect_mate(s, d, b);
  if (r.verdict == Outcome::Ongoing && !g_fake_witness.empty()) r.witness = g_fake_witness;
  return r;
}

}  // namespace

TEST(search_budget_a_witness_that_fails_the_submission_test_is_not_searched) {
  // Black to move on one board: Black's king e8, White's rook e1 and king a1. Black's Ke8-e7 is a
  // pseudo-legal move that leaves the king on the rook's file: no legal turn.
  const GameState s = fractal_test::single_line(
      3, {board_of({{"e8", pc(PieceKind::King, B)}, {"e1", pc(PieceKind::Rook, W)}, {"a1", pc(PieceKind::King, W)}})});
  MoveList moves;
  generate_moves(s, moves);
  std::optional<Move> bad;
  std::optional<Move> foreign;
  for (const Move& m : moves) {
    if (m.to_square == sq("e7")) bad = m;
  }
  REQUIRE(bad.has_value());
  foreign = *bad;
  foreign->from_square = static_cast<std::int8_t>(sq("h8"));  // no piece there: not pseudo-legal
  for (const std::vector<Move>& witness : {std::vector<Move>{*bad}, std::vector<Move>{*foreign}}) {
    REQUIRE(!replayed(s, witness).has_value());
    g_fake_witness = witness;
    SearchOptions o = small_options(true);
    o.generator_nodes = 1;
    SearchSeams seams;
    seams.detect_mate = &fake_detector;
    const Run run = run_search(boot(), s, 2, o, seams);
    CHECK(run.out.counters.witnesses_rejected > 0);
    CHECK_EQ(run.out.counters.witnesses_searched, std::uint64_t{0});
    if (run.out.turn) CHECK(replayed(s, *run.out.turn).has_value());
    CHECK(!run.out.result.proven);
    check_nodes(run.nodes, 0, "a false witness");
  }
  g_fake_witness.clear();
}

TEST(search_budget_a_generator_stopped_by_positions_held_acts_as_one_stopped_by_nodes) {
  // A generator records a position only with a turn it found, so one stopped by positions held
  // has always yielded a turn first (as the engine stands): the node searches what it yielded and
  // returns a lower bound at most, as after a stop by nodes. The detector's own positions budget
  // stops it as its node budget does: below the root the static evaluation, unproven; at the root
  // the budgets doubled until the witness comes.
  std::size_t stops = 0;
  std::size_t stops_with_turns = 0;
  std::size_t taken = 0;
  for (const Pos& p : positions()) {
    if (detect_mate(p.state, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict != Outcome::Ongoing) continue;
    if (taken++ % 2 != 0) continue;
    const int depth = std::min(2, depths_of(p).back());
    for (const std::size_t held : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
      SearchOptions o = small_options(true);
      o.generator_stored = held;
      const Run run = run_search(boot(), p.state, depth, o);
      const std::string where = p.name + ", generator positions " + std::to_string(held);
      const fractal::SearchCounters& c = run.out.counters;
      CHECK_EQ(c.generators_stopped_by_nodes, std::uint64_t{0});
      CHECK_EQ(c.generators_stopped_by_memory, std::uint64_t{0});
      for (const NodeLog& n : run.nodes) {
        if (n.rep.end != NodeEnd::Stopped) continue;
        CHECK(n.rep.generator_stop == fractal::BudgetStop::Positions);
        ++stops;
        if (n.rep.yielded > 0) {
          ++stops_with_turns;
          CHECK(n.rep.skipped);
          CHECK(n.rep.result.bound == Bound::Lower || n.rep.result.bound == Bound::None);
          CHECK(!n.rep.detector);
        } else {
          CHECK(n.rep.detector);  // as after a stop by nodes
        }
        CHECK(!fractal::proves_loss(n.rep.result));
      }
      if (!run.out.turn || !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
      check_nodes(run.nodes, 0, where);
      check_spending(run, where);
    }
  }
  std::printf("  budget: %zu generators stopped by positions held, %zu of them after yielding turns\n", stops, stops_with_turns);
  CHECK(stops > 0);
  // The detector stopped by positions held, under a generator stopped by nodes.
  const GameState s = start_of("Very Small");
  SearchOptions o = small_options(true);
  o.generator_nodes = 1;
  o.detector_stored = 0;
  const Run run = run_search(boot(), s, 2, o);
  CHECK(run.out.counters.detector_stopped_by_positions > 0);
  CHECK_EQ(run.out.counters.detector_stopped_by_nodes, std::uint64_t{0});
  CHECK_EQ(run.out.counters.detector_stopped_by_memory, std::uint64_t{0});
  REQUIRE(run.out.turn.has_value());
  CHECK(replayed(s, *run.out.turn).has_value());
  CHECK(run.out.turn_from == fractal::RootTurn::Witness);
  std::size_t unproven = 0;
  for (const NodeLog& n : run.nodes) {
    if (n.rep.ply == 0 || !n.rep.detector) continue;
    CHECK(n.rep.detector_stop == fractal::BudgetStop::Positions);
    CHECK(n.rep.unproven_evaluation);
    CHECK(!n.rep.result.proven && n.rep.result.bound == Bound::None);
    ++unproven;
  }
  CHECK(unproven > 0);
  check_nodes(run.nodes, 0, "the detector stopped by positions held");
  check_spending(run, "the detector stopped by positions held");
}

TEST(search_budget_the_counters_tell_the_three_stops_apart) {
  // The engine's statistics, read as the search reads them, on generators of their own.
  const GameState s = start_of("Small");
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const auto stop_of = [&](SearchBudget b) {
    const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Root);
    TurnGenerator gen(s, scorer, TurnUnit::Successors, b);
    while (gen.next()) {
    }
    return fractal::budget_stop(gen.stats(), b);
  };
  SearchBudget nodes = SearchBudget::nodes(3);
  SearchBudget held = SearchBudget::nodes(1000000);
  held.max_stored = 2;
  SearchBudget memory = SearchBudget::nodes(1000000);
  memory.max_bytes = 1;
  CHECK(stop_of(nodes) == fractal::BudgetStop::Nodes);
  CHECK(stop_of(held) == fractal::BudgetStop::Positions);
  CHECK(stop_of(memory) == fractal::BudgetStop::Memory);
  CHECK(stop_of(SearchBudget::nodes(1000000)) == fractal::BudgetStop::None);
  // The search's counters, one stop at a time, for the generators and for the detector.
  struct Case {
    const char* name;
    std::uint64_t generator_nodes;
    std::size_t generator_stored;
    std::uint64_t detector_nodes;
    std::size_t detector_stored;
    std::size_t ceiling;
    std::array<bool, 3> generator;  // stopped by nodes, positions, memory
    std::array<bool, 3> detector;
  };
  const Case cases[] = {
      {"generators by nodes", 1, 100000, 100000, 100000, 0, {true, false, false}, {false, false, false}},
      {"generators by positions held", 100000, 0, 100000, 100000, 0, {false, true, false}, {false, false, false}},
      {"generators by the ceiling", 100000, 100000, 100000, 100000, 1, {false, false, true}, {false, false, false}},
      {"detector by nodes", 1, 100000, 1, 100000, 0, {true, false, false}, {true, false, false}},
      {"detector by positions held", 1, 100000, 100000, 0, 0, {true, false, false}, {false, true, false}},
      {"detector by the ceiling", 1, 100000, 100000, 100000, 1, {true, false, false}, {false, false, true}},
  };
  for (const Case& k : cases) {
    SearchOptions o = small_options(true);
    o.generator_nodes = k.generator_nodes;
    o.generator_stored = k.generator_stored;
    o.detector_nodes = k.detector_nodes;
    o.detector_stored = k.detector_stored;
    SearchSeams seams;
    seams.memory_ceiling = k.ceiling;
    const Run run = run_search(boot(), s, 2, o, seams);
    const fractal::SearchCounters& c = run.out.counters;
    const std::array<bool, 3> g = {c.generators_stopped_by_nodes > 0, c.generators_stopped_by_positions > 0, c.generators_stopped_by_memory > 0};
    const std::array<bool, 3> d = {c.detector_stopped_by_nodes > 0, c.detector_stopped_by_positions > 0, c.detector_stopped_by_memory > 0};
    if (g != k.generator || d != k.detector) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               std::string(k.name) + ": generators " + std::to_string(c.generators_stopped_by_nodes) + "/" +
                                   std::to_string(c.generators_stopped_by_positions) + "/" + std::to_string(c.generators_stopped_by_memory) +
                                   ", detector " + std::to_string(c.detector_stopped_by_nodes) + "/" +
                                   std::to_string(c.detector_stopped_by_positions) + "/" + std::to_string(c.detector_stopped_by_memory));
    }
    check_spending(run, k.name);
    check_nodes(run.nodes, 0, k.name);
    CHECK(c.generator_nodes_spent > 0);
    CHECK(run.out.estimates.generator_bytes_most > 0);
    // A generator holds a position only with a turn it found.
    CHECK_EQ(c.generator_stored_most > 0, c.turns_pulled > 0);
  }
  // Every counter is named (the counters are 64-bit words alone, so their number is the size).
  CHECK_EQ(fractal::named_counters(fractal::SearchCounters{}).size(), sizeof(fractal::SearchCounters) / sizeof(std::uint64_t));
  // With the default budgets nothing binds on these positions, and what was spent is counted.
  const Run run = run_search(net1(), s, 3, small_options(true));
  CHECK_EQ(run.out.counters.generators_stopped, std::uint64_t{0});
  CHECK_EQ(run.out.counters.detector_calls, std::uint64_t{0});
  check_spending(run, "default budgets");
}

// ==== 6. Honest bounds at every node ===================================================================

TEST(search_honest_bounds_at_every_node) {
  std::size_t nodes = 0;
  std::size_t claims = 0;
  std::size_t skipped = 0;
  for (const Pos& p : positions()) {
    for (int net = 0; net < 2; ++net) {
      for (const bool limit : {false, true}) {
        for (const int depth : depths_of(p)) {
          const Run run = run_search(net_of(net), p.state, depth, small_options(limit));
          nodes += run.nodes.size();
          for (const NodeLog& n : run.nodes) skipped += n.rep.skipped ? 1 : 0;
          claims += check_nodes(run.nodes, net, p.name + ", " + net_name(net) + (limit ? ", limit on" : ", limit off") + ", depth " + std::to_string(depth));
          if (!limit) {
            // With nothing skipped, every node is proven.
            for (const NodeLog& n : run.nodes) {
              if (!n.rep.result.proven) {
                t5d_test::record_failure(__FILE__, __LINE__, p.name + ": an unproven node with the limit off");
                break;
              }
            }
          }
        }
      }
    }
  }
  std::printf("  honest bounds: %zu nodes, %zu proven claims held to the reference, %zu nodes skipped a turn\n", nodes, claims, skipped);
  CHECK(skipped > 0);
}

TEST(search_honest_bounds_at_depth_four_where_windows_are_finite) {
  // Below the root's children a node's window has finite edges at both ends, so its best can land
  // exactly on alpha or on beta: the cases where a bound's direction rests on an equality. Depth 4
  // reaches them; the case requires that it did.
  std::size_t at_alpha = 0;
  std::size_t at_beta = 0;
  std::size_t claims = 0;
  for (const char* v : {"Very Small", "Focused - Just Pawns", "Focused - Just Kings"}) {
    const GameState s = start_of(v);
    for (int net = 0; net < 2; ++net) {
      for (const bool limit : {false, true}) {
        const Run run = run_search(net_of(net), s, 4, small_options(limit));
        const std::string where = std::string(v) + ", depth 4, " + net_name(net) + (limit ? ", limit on" : ", limit off");
        claims += check_nodes(run.nodes, net, where);
        for (const NodeLog& n : run.nodes) {
          if (n.rep.depth == 0 || n.rep.searched == 0) continue;
          at_alpha += n.rep.best == n.rep.alpha ? 1 : 0;
          at_beta += n.rep.best == n.rep.beta ? 1 : 0;
          if (!limit && !n.rep.result.proven) t5d_test::record_failure(__FILE__, __LINE__, where + ": an unproven node with the limit off");
        }
        if (!limit) CHECK_EQ(run.out.result.value, reference(net).value(s, 4, 0));
      }
    }
  }
  std::printf("  honest bounds at depth 4: %zu proven claims held; %zu nodes ended exactly at alpha, %zu at beta\n", claims, at_alpha, at_beta);
  CHECK(at_alpha > 0);
  CHECK(at_beta > 0);
}

namespace {

// The node limit swept over whole searches with the candidate limit on: every node of every partial
// search holds to the rules, and the root's claim to the reference. At most `runs_each` limits a
// search, evenly spaced (all of them when the search is that small).
void sweep_node_limits(std::size_t runs_each, bool both_nets) {
  std::size_t runs = 0;
  struct Case {
    std::string name;
    GameState state;
    int depth;
  };
  const std::vector<Case> cases = {
      {"tempting: no candidate", tempting_no_candidate(), 2},
      {"tempting: mated candidates", tempting_mated_candidates(), 2},
      {"Very Small, start", start_of("Very Small"), 3},
      {"mate in one", mate_in_one(), 2},
  };
  for (std::size_t c = 0; c < cases.size(); ++c) {
    const auto& [name, s, depth] = cases[c];
    for (int net = 0; net < 2; ++net) {
      if (!both_nets && static_cast<std::size_t>(net) != c % 2) continue;
      const std::uint64_t whole = run_search(net_of(net), s, depth, small_options(true)).out.counters.nodes;
      const int want = reference(net).value(s, depth, 0);
      const std::uint64_t stride = std::max<std::uint64_t>(1, whole / runs_each);
      for (std::uint64_t limit = 1; limit <= whole; limit += stride) {
        SearchOptions o = small_options(true);
        o.node_limit = limit;
        const Run run = run_search(net_of(net), s, depth, o);
        ++runs;
        const std::string where = name + ", " + net_name(net) + ", node limit " + std::to_string(limit);
        check_nodes(run.nodes, net, where);
        if (run.out.result.proven && !claim_failure(run.out.result, want).empty()) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted root claim");
        }
        if (!run.out.turn || !replayed(s, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
        CHECK(run.out.counters.nodes <= std::max<std::uint64_t>(limit, 1));
        CHECK_EQ(run.out.stopped, limit < whole);
      }
    }
  }
  std::printf("  honest bounds under node limits: %zu partial searches\n", runs);
}

}  // namespace

TEST(search_honest_bounds_over_node_limits) { sweep_node_limits(40, false); }

TEST(long_search_honest_bounds_over_every_node_limit) { sweep_node_limits(std::numeric_limits<std::size_t>::max(), true); }

// ==== 7. Determinism ===================================================================================

TEST(search_is_deterministic_twice_and_on_every_kernel_path) {
  std::vector<fractal::Path> paths;
  for (const fractal::Path p : {fractal::Path::Scalar, fractal::Path::Avx2, fractal::Path::Avx512, fractal::Path::Neon}) {
    if (fractal::supported(p)) paths.push_back(p);
  }
  std::size_t compared = 0;
  std::size_t k = 0;
  for (const Pos& p : positions()) {
    if (k++ % 3 != 0) continue;  // every third position, at the deepest depth it is compared at
    const int depth = depths_of(p).back();
    for (const std::optional<std::uint64_t> limit : {std::optional<std::uint64_t>(), std::optional<std::uint64_t>(37)}) {
      SearchOptions o = small_options(true);
      o.node_limit = limit;
      const SearchOutcome first = run_search(net1(), p.state, depth, o).out;
      // Again, on a search object that has run before.
      Search again(net1(), o);
      (void)again.run(p.state, 1);
      const SearchOutcome second = again.run(p.state, depth);
      if (!same(first, second)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": not the same twice");
      for (const fractal::Path path : paths) {
        SearchOptions op = o;
        op.evaluator.path = path;
        const SearchOutcome on_path = run_search(net1(), p.state, depth, op).out;
        if (!same(first, on_path)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": differs on " + fractal::path_name(path));
        ++compared;
      }
    }
  }
  std::printf("  determinism: %zu searches compared across %zu kernel paths\n", compared, paths.size());
}

// ==== 8. in_check and the detector, only where they may be asked ======================================

TEST(search_asks_in_check_and_the_detector_only_where_it_may) {
  std::size_t checks = 0;
  std::size_t detections = 0;
  std::size_t proofs = 0;
  for (const Pos& p : positions()) {
    for (const std::uint64_t generator_nodes : {std::uint64_t{100000}, std::uint64_t{1}, std::uint64_t{6}}) {
      CallLog calls;
      g_calls = &calls;
      SearchSeams seams;
      seams.in_check = &logged_in_check;
      seams.detect_mate = &logged_detect;
      SearchOptions o = small_options(true);
      o.generator_nodes = generator_nodes;
      const Run run = run_search(boot(), p.state, std::min(2, depths_of(p).back()), o, seams);
      g_calls = nullptr;
      const std::string where = p.name + ", generator nodes " + std::to_string(generator_nodes);
      // in_check: exactly once at each node whose generator was exhausted having yielded no
      // turn, and at each node where the detector's terminated search proved there is none;
      // nowhere else.
      std::vector<const GameState*> no_turn;
      std::vector<const GameState*> stopped_empty;
      for (const NodeLog& n : run.nodes) {
        const bool exhausted_empty = n.rep.end == NodeEnd::Exhausted && n.rep.yielded == 0 && n.rep.depth > 0;
        const bool detector_proof = n.rep.detector && n.rep.verdict;
        if (exhausted_empty || detector_proof) no_turn.push_back(&n.state);
        if (detector_proof) ++proofs;
        if (n.rep.detector) {
          stopped_empty.push_back(&n.state);
          CHECK(n.rep.yielded == 0);
          CHECK(n.rep.end == NodeEnd::Stopped || n.rep.end == NodeEnd::Failed || n.rep.end == NodeEnd::Unfit);
        }
      }
      if (calls.checks.size() != no_turn.size()) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": " + std::to_string(calls.checks.size()) + " calls of in_check for " +
                                                         std::to_string(no_turn.size()) + " nodes proven to have no turn");
      }
      for (const GameState& c : calls.checks) {
        CHECK(std::any_of(no_turn.begin(), no_turn.end(), [&](const GameState* x) { return *x == c; }));
      }
      for (const GameState& c : calls.detections) {
        CHECK(std::any_of(stopped_empty.begin(), stopped_empty.end(), [&](const GameState* x) { return *x == c; }));
      }
      CHECK(calls.detections.size() >= stopped_empty.size());
      CHECK_EQ(calls.detections.size(), static_cast<std::size_t>(run.out.counters.detector_calls));
      CHECK_EQ(calls.checks.size(), static_cast<std::size_t>(run.out.counters.checks_asked));
      checks += calls.checks.size();
      detections += calls.detections.size();
    }
  }
  std::printf("  rules calls: in_check %zu times, the detector %zu times (%zu of its terminated proofs of no turn), each where it may be\n",
              checks, detections, proofs);
  CHECK(checks > 0);
  CHECK(detections > 0);
  CHECK(proofs > 0);  // the case reaches the detector's proofs, where in_check is asked too
}

namespace {

// A detector that says its search terminated with no legal turn, with the split given here.
Outcome g_fake_verdict = Outcome::Checkmate;
MateResult terminated_detector(const GameState&, Detector, const SearchBudget&) {
  MateResult r;
  r.verdict = g_fake_verdict;
  r.in_check = g_fake_verdict == Outcome::Checkmate;
  r.stats.exhaustive = true;
  return r;
}
std::size_t g_checks_asked = 0;
bool never_in_check(const GameState&) {
  ++g_checks_asked;
  return false;
}
bool always_in_check(const GameState&) {
  ++g_checks_asked;
  return true;
}

}  // namespace

TEST(search_the_detectors_proof_of_no_turn_takes_its_check_status_from_in_check) {
  // A generator stopped before its first turn sends the root to the detector; the detector (a
  // stand-in) says its search terminated with no legal turn. The verdict's check status is
  // in_check's (spec 6.3: the generator's exhaustion, then in_check), never the detector's own
  // split: a terminated "checkmate" with in_check answering no is a stalemate, 0; a terminated
  // "stalemate" with in_check answering yes is mated.
  const GameState s = start_of("Very Small");
  REQUIRE(stops_before_a_turn(s));
  SearchOptions o = small_options(true);
  o.generator_nodes = 1;
  struct Case {
    Outcome said;
    bool (*check)(const GameState&);
    fractal::Value want;
  };
  for (const Case& k : {Case{Outcome::Checkmate, &never_in_check, 0}, Case{Outcome::Stalemate, &always_in_check, fractal::mated_at(0)},
                        Case{Outcome::Checkmate, &always_in_check, fractal::mated_at(0)}, Case{Outcome::Stalemate, &never_in_check, 0}}) {
    g_fake_verdict = k.said;
    g_checks_asked = 0;
    SearchSeams seams;
    seams.detect_mate = &terminated_detector;
    seams.in_check = k.check;
    const Run run = run_search(boot(), s, 2, o, seams);
    CHECK_EQ(run.out.result.value, k.want);
    CHECK(run.out.result.bound == Bound::Exact);
    CHECK(run.out.result.proven);
    CHECK(!run.out.turn.has_value());
    CHECK_EQ(g_checks_asked, std::size_t{1});
    CHECK_EQ(run.out.counters.checks_asked, std::uint64_t{1});
    CHECK_EQ(run.out.counters.detector_proofs, std::uint64_t{1});
    CHECK_EQ(run.out.counters.mates, std::uint64_t{k.want == 0 ? 0u : 1u});
    CHECK_EQ(run.out.counters.stalemates, std::uint64_t{k.want == 0 ? 1u : 0u});
  }
}

// ==== 9. Pins ===========================================================================================

TEST(search_pins_value_line_and_nodes_at_depth_three) {
  // Recorded from this implementation on 4 December 2026 (not from any other): the search with
  // its default options but a cache of 256 entries, test net 1, depth 3, the limit on.
  struct Pin {
    const char* name;
    int value;
    const char* line;
    std::uint64_t nodes;
  };
  const Pin pins[] = {
      {"Very Small, start", 989, "(0T1)Pb2(0T1)c3 / (0T1)Na4(0T1)c3 / (0T2)Bc1(0T2)b2", 180},
      {"Small, start", 1062, "(0T1)Pb2(0T1)b3 / (0T1)Pc4(0T1)b3 / (0T2)Bc1(0T2)b2", 263},
      {"Focused - Just Pawns, start", 662, "(0T1)Ka1(0T1)a2 / (0T1)Pc5(0T1)c4 / (0T2)Pe1(0T2)e2", 466},
      {"Focused - Just Brawns, seed 511, turn 2", 747, "(0T2)Ka1(0T2)b1 / (0T2)Ke5(0T2)e4 / (0T3)Wb2(0T2)b3", 3041},
      {"mate in one", 32255, "(0T1)Qb1(0T1)b7", 1062},
      {"tempting: no candidate", 748, "(0T1)Qf3(0T1)h5 / (+1T2)Kb4(0T1)c3 / (0T2)Qh5(0T2)f3", 1396},
  };
  for (const Pin& pin : pins) {
    const Pos* p = nullptr;
    for (const Pos& q : positions()) {
      if (q.name == pin.name) p = &q;
    }
    REQUIRE(p != nullptr);
    const SearchOutcome out = run_search(net1(), p->state, 3, small_options(true)).out;
    const std::string line = line_text(out.line, p->state.multiverse().even());
    std::printf("  pin: %s: value %d, nodes %llu, line %s\n", pin.name, out.result.value, static_cast<unsigned long long>(out.counters.nodes),
                line.c_str());
    CHECK_EQ(out.result.value, pin.value);
    CHECK_EQ(line, std::string(pin.line));
    CHECK_EQ(out.counters.nodes, pin.nodes);
  }
}

// ==== 10. The proof typing: a node keeps the proven half of an exact mate claim =========================

namespace {

// The turn of `s` written `text` (moves joined by spaces, as text_of writes them), replayed.
std::optional<std::pair<std::vector<Move>, GameState>> turn_written(const GameState& s, const std::string& text) {
  const Neutral neutral;
  TurnGenerator gen(s, neutral, TurnUnit::Successors);
  while (std::optional<GeneratedTurn> t = gen.next()) {
    if (text_of(t->moves, s.multiverse().even()) == text) return std::make_pair(t->moves, t->result);
  }
  return std::nullopt;
}

bool mates(const GameState& s) { return detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict == Outcome::Checkmate; }

std::string result_text(const SearchResult& r) {
  return std::to_string(r.value) + " " + fractal::bound_name(r.bound) + (r.proven ? " proven" : " unproven");
}

}  // namespace

TEST(search_proof_typing_node_result_case_by_case) {
  // node_result against the rules of search.hpp's "Results", case by case, then over a grid.
  using fractal::kInfinity;
  using fractal::kMateLeast;
  using fractal::kScoreClamp;
  using fractal::Value;
  const Value win = fractal::mating_at(1);
  const Value loss = fractal::mated_at(2);
  struct Case {
    const char* what;
    Value best;
    Value alpha;
    Value beta;
    bool skipped;
    bool lower;
    bool upper;
    SearchResult want;
  };
  const Case cases[] = {
      {"a mating score, both halves proven", win, -kInfinity, kInfinity, false, true, true, {win, Bound::Exact, true}},
      {"a mating score, its lower half proven", win, -kInfinity, kInfinity, false, true, false, {win, Bound::Lower, true}},
      {"a mating score, neither half proven", win, -kInfinity, kInfinity, false, false, false, {kScoreClamp, Bound::None, false}},
      {"a mating score, only its upper half proven", win, -kInfinity, kInfinity, false, false, true, {kScoreClamp, Bound::None, false}},
      {"a mating score inside a finite window, its lower half proven", win, 100, fractal::kMate, false, true, false, {win, Bound::Lower, true}},
      {"the least mating score, its lower half proven", kMateLeast, -kInfinity, kInfinity, false, true, false, {kMateLeast, Bound::Lower, true}},
      {"a mating score after a skip, its lower half proven", win, -kInfinity, kInfinity, true, true, false, {win, Bound::Lower, true}},
      {"a mating score after a skip, not proven", win, -kInfinity, kInfinity, true, false, true, {kScoreClamp, Bound::None, false}},
      {"a mating score at beta, not proven", win, 0, win, false, false, true, {kScoreClamp, Bound::None, false}},
      {"a mated score, both halves proven", loss, -kInfinity, kInfinity, false, true, true, {loss, Bound::Exact, true}},
      {"a mated score, its upper half proven", loss, -kInfinity, kInfinity, false, false, true, {loss, Bound::Upper, true}},
      {"the least mated score, its upper half proven", -kMateLeast, -kInfinity, kInfinity, false, false, true, {-kMateLeast, Bound::Upper, true}},
      {"a mated score, only its lower half proven", loss, -kInfinity, kInfinity, false, true, false, {-kScoreClamp, Bound::None, false}},
      {"a mated score, neither half proven", loss, -kInfinity, kInfinity, false, false, false, {-kScoreClamp, Bound::None, false}},
      {"a mated score after a skip, every half proven", loss, -kInfinity, kInfinity, true, true, true, {-kScoreClamp, Bound::None, false}},
      {"a mated score after a skip, its upper half proven", loss, -kInfinity, kInfinity, true, false, true, {-kScoreClamp, Bound::None, false}},
      {"a mated score at alpha, its upper half proven", loss, loss, 0, false, false, true, {loss, Bound::Upper, true}},
      {"a mated score at alpha, not proven", loss, loss, 0, false, true, false, {-kScoreClamp, Bound::None, false}},
      {"no mate, only the lower half proven", 500, -kInfinity, kInfinity, false, true, false, {500, Bound::Exact, false}},
      {"no mate, only the upper half proven", -500, -kInfinity, kInfinity, false, false, true, {-500, Bound::Exact, false}},
      {"the clamp, only the lower half proven", kScoreClamp, -kInfinity, kInfinity, false, true, false, {kScoreClamp, Bound::Exact, false}},
      {"minus the clamp, only the upper half proven", -kScoreClamp, -kInfinity, kInfinity, false, false, true, {-kScoreClamp, Bound::Exact, false}},
      {"no mate at beta, not proven", 500, 0, 500, false, false, true, {500, Bound::Lower, false}},
      {"no mate at alpha after a skip", 500, 500, 600, true, true, true, {500, Bound::None, false}},
  };
  for (const Case& c : cases) {
    const SearchResult got = fractal::node_result(c.best, c.alpha, c.beta, c.skipped, c.lower, c.upper);
    if (!(got == c.want)) t5d_test::record_failure(__FILE__, __LINE__, std::string(c.what) + ": " + result_text(got) + ", want " + result_text(c.want));
  }
  // Over a grid: what any result may claim (search.hpp, "Results").
  std::size_t checked = 0;
  const Value values[] = {loss, -kMateLeast, -kScoreClamp, -1, 0, 1, kScoreClamp, kMateLeast, win};
  const std::pair<Value, Value> windows[] = {{-kInfinity, kInfinity}, {0, 1}, {-1, 0}, {loss, win}, {100, fractal::kMate}, {-fractal::kMate, -100}};
  for (const Value best : values) {
    for (const auto& [alpha, beta] : windows) {
      for (int bits = 0; bits < 8; ++bits) {
        const bool skipped = (bits & 1) != 0;
        const bool lower = (bits & 2) != 0;
        const bool upper = (bits & 4) != 0;
        const SearchResult r = fractal::node_result(best, alpha, beta, skipped, lower, upper);
        const std::string where = "best " + std::to_string(best) + ", window (" + std::to_string(alpha) + ", " + std::to_string(beta) + "), skipped " +
                                  std::to_string(skipped) + ", lower " + std::to_string(lower) + ", upper " + std::to_string(upper) + ": " + result_text(r);
        const auto bad = [&](const char* what) { t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what); };
        ++checked;
        if (fractal::is_mate_score(r.value) && !r.proven) bad("an unproven mate score");
        if (r.proven && r.bound == Bound::None) bad("proven with no bound");
        if (r.bound == Bound::Exact && skipped) bad("exact after a skip");
        if (r.bound == Bound::Upper && skipped) bad("upper after a skip");
        if (skipped && fractal::proves_loss(r)) bad("a loss proven after a skip");
        if (r.proven && r.value != best) bad("a proven value that is not the best");
        if (r.proven && (r.bound == Bound::Lower || r.bound == Bound::Exact) && !lower) bad("a lower half proven without its support");
        if (r.proven && (r.bound == Bound::Upper || r.bound == Bound::Exact) && !(upper && !skipped)) bad("an upper half proven without its support");
        // A value that is not a mate keeps the window's bound (after the skip rule) and its
        // proof: the correction touches mate scores only.
        if (!fractal::is_mate_score(best)) {
          Bound want = best >= beta ? Bound::Lower : best <= alpha ? Bound::Upper : Bound::Exact;
          if (skipped && want == Bound::Exact) want = Bound::Lower;
          if (skipped && want == Bound::Upper) want = Bound::None;
          const bool proven = want == Bound::Exact ? lower && upper : want == Bound::Lower ? lower : want == Bound::Upper ? upper && !skipped : false;
          if (!(r == SearchResult{best, want, proven})) bad("a value that is not a mate typed otherwise than by its window");
        }
        // The correction: a proven half of a mate inside the window is kept.
        const bool inside = alpha < best && best < beta;
        if (inside && best >= kMateLeast && lower && !fractal::proves_win(r)) bad("a win proven at its lower half dropped");
        if (inside && fractal::is_mated_score(best) && upper && !skipped && !fractal::proves_loss(r)) bad("a loss proven at its upper half dropped");
      }
    }
  }
  std::printf("  node_result: %zu cases by hand, %zu over the grid\n", std::size(cases), checked);
}

TEST(search_proof_typing_a_mate_in_one_beside_optional_boards_is_proven_at_depths_three_and_four) {
  // The mating turn's siblings lead to Black nodes the candidate limit cuts short, whose lower
  // bounds rest on White nodes cut short in turn, so they are not proven: the root's exact claim
  // is not proven, and it keeps its proven lower half, a win at distance 1.
  const GameState s = mate_in_one_beside_optional_boards();
  const auto mate = turn_written(s, "(0T1)Qb1(0T1)b7");
  REQUIRE(mate.has_value());
  REQUIRE(mates(mate->second));
  std::size_t unproven_siblings = 0;
  for (int net = 0; net < 2; ++net) {
    for (const int depth : {3, 4}) {
      const Run run = run_search(net_of(net), s, depth, small_options(true));
      const std::string where = std::string("mate in one beside optional boards, ") + net_name(net) + ", depth " + std::to_string(depth);
      const SearchResult& r = run.out.result;
      if (!fractal::proves_win(r) || r.value != fractal::mating_at(1)) t5d_test::record_failure(__FILE__, __LINE__, where + ": " + result_text(r));
      CHECK(r.bound == Bound::Lower);  // the exact claim was not proven: the half that was
      REQUIRE(!run.out.line.empty());
      CHECK(run.out.turn.has_value() && *run.out.turn == run.out.line.front());
      const std::optional<GameState> after = replayed(s, run.out.line.front());
      REQUIRE(after.has_value());
      CHECK(mates(*after));
      // What the case rests on: a sibling of the mating turn returned a result not proven at most.
      for (const NodeLog& n : run.nodes) {
        if (n.rep.ply != 1) continue;
        const SearchResult& c = n.rep.result;
        if (!(c.proven && (c.bound == Bound::Exact || c.bound == Bound::Lower))) ++unproven_siblings;
      }
      // Every node's checks; its claim held to the reference at depth 3 (at depth 4 the
      // full-width trees are large: the long case below holds those claims).
      check_nodes(run.nodes, net, where, 0, depth == 4 ? fractal::kMaxPly + 1 : 0);
    }
  }
  std::printf("  a mate in one beside optional boards at depths 3 and 4: %zu siblings not proven at most\n", unproven_siblings);
  CHECK(unproven_siblings > 0);
}

TEST(search_proof_typing_a_node_all_of_whose_turns_lose_proves_the_loss_as_upper_and_never_after_a_skip) {
  // Black to move, every Black turn lets White mate at once (Ka7, then Qb7). Below each White
  // node every child that has a turn returns an unproven evaluation (the seams), so White's node
  // proves its win only as LOWER; Black's root then proves its loss only as UPPER.
  const GameState x = fractal_test::single_line(3, {board_of({{"a8", pc(PieceKind::King, B)}, {"c6", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Queen, W)}})});
  auto unproven = std::make_shared<std::vector<GameState>>();
  std::size_t turns = 0;
  {
    const Neutral neutral;
    TurnGenerator gen(x, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> t = gen.next()) {
      ++turns;
      bool mate_next = false;
      TurnGenerator white(t->result, neutral, TurnUnit::Successors);
      while (std::optional<GeneratedTurn> u = white.next()) mate_next = mate_next || mates(u->result);
      REQUIRE(mate_next);
      for (GameState& g : successors_with_a_turn(t->result)) unproven->push_back(std::move(g));
    }
    REQUIRE(gen.exhausted());
  }
  REQUIRE(turns > 0);
  REQUIRE(!unproven->empty());
  for (int net = 0; net < 2; ++net) {
    for (const bool limit : {true, false}) {
      const std::string where = std::string("every turn loses, ") + net_name(net) + (limit ? ", limit on" : ", limit off");
      const Run run = run_search(net_of(net), x, 3, small_options(limit), unproven_at(unproven));
      const SearchResult want{fractal::mated_at(2), Bound::Upper, true};
      if (!(run.out.result == want)) t5d_test::record_failure(__FILE__, __LINE__, where + ": " + result_text(run.out.result));
      CHECK(fractal::proves_loss(run.out.result));
      std::size_t whites = 0;
      for (const NodeLog& n : run.nodes) {
        if (n.rep.ply != 1) continue;
        ++whites;
        CHECK(n.rep.result == (SearchResult{fractal::mating_at(2), Bound::Lower, true}));
      }
      CHECK_EQ(whites, turns);
      check_nodes(run.nodes, net, where);
      // With a skip at the root (its generator throws when asked for a second turn), never.
      SearchSeams seams = unproven_at(unproven);
      auto nexts = std::make_shared<int>(0);
      const std::function<void(fractal::GeneratorPoint, std::uint64_t, const GameState&)> inner = seams.on_generator;
      seams.on_generator = [inner, nexts, x](fractal::GeneratorPoint point, std::uint64_t id, const GameState& s) {
        if (point == fractal::GeneratorPoint::Next && s == x && ++*nexts == 2) throw std::runtime_error("test: the root's generator throws");
        inner(point, id, s);
      };
      const Run skipped = run_search(net_of(net), x, 3, small_options(limit), seams);
      REQUIRE(*nexts >= 2);
      CHECK(skipped.nodes.back().rep.ply == 0 && skipped.nodes.back().rep.skipped);
      CHECK(!fractal::proves_loss(skipped.out.result));
      CHECK(skipped.out.result == (SearchResult{-fractal::kScoreClamp, Bound::None, false}));
      check_nodes(skipped.nodes, net, where + ", the root skipped");
    }
  }
}

TEST(long_search_proof_typing_the_mate_in_one_beside_optional_boards_holds_to_the_reference_at_depth_four) {
  // The default case's depth-4 searches, every claim from two turns down held to the reference
  // (the root's win is the mate itself, checked there; the claims above at depth 3 are the
  // default case's, and the full-width trees of depth 3 below the root are too large to hold).
  const GameState s = mate_in_one_beside_optional_boards();
  std::size_t claims = 0;
  for (int net = 0; net < 2; ++net) {
    const Run run = run_search(net_of(net), s, 4, small_options(true));
    CHECK(fractal::proves_win(run.out.result));
    claims += check_nodes(run.nodes, net, std::string("mate in one beside optional boards, depth 4, ") + net_name(net), 0, 2);
  }
  std::printf("  a mate in one beside optional boards at depth 4: %zu claims held to the reference\n", claims);
}

// ==== 11. The turn finder alone (turn_finder.hpp) =======================================================

namespace {

using fractal::find_turn;
using fractal::FinderStep;
using fractal::FoundTurn;
using fractal::kFinderConflicts;
using fractal::TurnFinderUse;

// find_turn's last argument that leaves out the two steps that ask the clause search, 2 and 4: steps 1 and 3 alone.
constexpr std::uint64_t kNoClauses = 0;

// A scorer given as two functions: what leaving a board scores, and what a move scores.
class GivenScorer final : public TurnScorer {
 public:
  GivenScorer(std::function<double(int)> leave, std::function<double(const Move&)> move)
      : leave_(std::move(leave)), move_(std::move(move)) {}
  double leave(int timeline) const override { return leave_(timeline); }
  double move(const Move& m, int) const override { return move_(m); }

 private:
  std::function<double(int)> leave_;
  std::function<double(const Move&)> move_;
};

// Step 1 as turn_finder.hpp words it, apart from its code: of the moves not yet tried, the one that scores
// most above leaving its board (the first in generate_moves' order among equals; that order alone with no
// scorer) is played, until one leaves no mandatory board and passes the submission test.
struct OneMove {
  std::optional<Move> turn;
  std::uint64_t tried = 0;
  std::uint64_t whole = 0;
};

OneMove one_move_by_hand(const GameState& s, const TurnScorer* order) {
  MoveList moves;
  generate_moves(s, moves);
  std::vector<bool> done(moves.size(), false);
  OneMove out;
  while (out.tried < moves.size()) {
    std::optional<std::size_t> pick;
    double most = 0;
    for (std::size_t i = 0; i < moves.size(); ++i) {
      if (done[i]) continue;
      const double gain = order == nullptr ? 0 : order->move(moves[i], moves[i].from_timeline) - order->leave(moves[i].from_timeline);
      if (!pick || gain > most) {
        pick = i;
        most = gain;
      }
    }
    done[*pick] = true;
    ++out.tried;
    GameState g = s;
    g.apply(moves[*pick]);
    if (!g.mandatory_timelines().empty()) continue;
    ++out.whole;
    if (replayed(s, {moves[*pick]})) {
      out.turn = moves[*pick];
      break;
    }
  }
  return out;
}

// What step 3 makes least: the mandatory boards a turn leaves, and the optional boards it moves on (a
// jump onto a playable board moves on both).
int boards_off(const GameState& s, const std::vector<Move>& turn) {
  int n = 0;
  for (const int p : s.playable_timelines()) {
    const bool moved = std::any_of(turn.begin(), turn.end(),
                                   [p](const Move& m) { return m.from_timeline == p || (m.to_timeline == p && !m.branching()); });
    if (moved != s.mandatory(p)) ++n;
  }
  return n;
}

// Every legal turn's boards_off, counted by value, from a generator that prefers none; nullopt when the
// generator does not end within `nodes`.
std::optional<std::map<int, std::size_t>> every_boards_off(const GameState& s, std::uint64_t nodes) {
  std::map<int, std::size_t> out;
  const Neutral neutral;
  TurnGenerator gen(s, neutral, TurnUnit::Actions, SearchBudget::nodes(nodes));
  while (std::optional<GeneratedTurn> t = gen.next()) ++out[boards_off(s, t->moves)];
  if (!gen.exhausted()) return std::nullopt;
  return out;
}

// What every answer must be: a legal turn, a proof of none, or neither. Step 3's generator alone may stop, and it has
// stopped wherever step 4 was asked: at a turn of step 4's, and where nothing was found. A turn of step 2 comes of more
// than one move (step 1 tried each alone), before any generator. A turn of step 4 does too, its first move making a
// timeline. Each of steps 2 and 4 has `max_conflicts`, the limit the finder was given, to itself: where both may have been
// asked, step 2 asked again by itself tells whose the dead ends are. At 0 both are left out.
void check_answer(const GameState& s, const FoundTurn& f, const std::string& where, std::uint64_t max_conflicts = kFinderConflicts) {
  const auto fail = [&](const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what); };
  if (f.failed) fail("a step of the finder's after its first threw");
  if (f.turn && f.none) fail("a turn, and a proof of none");
  if ((f.step == FinderStep::None) != (!f.turn && !f.none)) fail(std::string("the step says ") + fractal::finder_step_name(f.step));
  if (f.stopped != (f.step == FinderStep::None || f.step == FinderStep::Timelines)) {
    fail(std::string("step 3's generator ") + (f.stopped ? "stopped" : "not stopped") + ", and the step says " + fractal::finder_step_name(f.step));
  }
  if (f.none && f.step != FinderStep::Generator) fail("a proof of none that no generator gave");
  if (f.turn && !replayed(s, *f.turn)) fail("an illegal turn: " + text_of(*f.turn, s.multiverse().even()));
  if (f.step == FinderStep::OneMove && (!f.turn || f.turn->size() != 1 || f.nodes != 0)) fail("a turn of step 1 that is not one move");
  if (f.step == FinderStep::Clauses && (!f.turn || f.turn->size() < 2 || f.nodes != 0 || f.played == 0)) {
    fail("a turn of step 2 that is one move, or was not played, or was found after a generator ran");
  }
  if (f.step == FinderStep::Timelines && (!f.turn || f.turn->size() < 2 || !f.turn->front().branching())) {
    fail("a turn of step 4 that is one move, or does not begin with a new timeline");
  }
  if ((f.step == FinderStep::OneMove || max_conflicts == 0) && f.conflicts + f.played != 0) fail("dead ends of a step not run");
  std::uint64_t of_step_four = 0;
  if (f.stopped && max_conflicts > 0) {
    MoveList scratch;
    const fractal::ClauseAnswer second = fractal::find_turn_by_clauses(s, max_conflicts, scratch);
    if (second.turn) fail("step 3 asked, though step 2 has a turn");
    if (f.conflicts < second.conflicts || f.played < second.played) {
      fail("fewer dead ends than step 2 meets");
    } else {
      of_step_four = f.conflicts - second.conflicts + (f.played - second.played);
    }
  }
  if (of_step_four > max_conflicts) fail("more dead ends of step 4 than the limit");
  if (f.asked > fractal::kFinderSearches) fail("step 4 asked for more clause searches than it may");
  if (f.asked != 0 && (!f.stopped || max_conflicts == 0)) fail("the clause searches of a step 4 not asked");
  if (f.asked == 0 && of_step_four != 0) fail("dead ends of clause searches not asked for");
  if (f.conflicts + f.played - of_step_four > max_conflicts) fail("more dead ends of step 2 than the limit");
}

// Four playable boards for White (an odd game, every timeline active), two of them mandatory: 0 and -2, at
// half-turn 2; -1 and +1, at half-turn 4, are ahead of the present. On 0 White has the king a1 alone. The
// boards -1 and +1 deny it: a king jumping to a1, a2 or b1 of either lands in a Black rook's line (b2 of +1
// holds White's bishop, or lies on the rook b8's file). On -2 White's pawn e2 may step to e3 or e4 and a
// knight stands on -1, neither near 0.
//  - Held: Black's queen b2, guarded by the pawn a3, gives check on 0, and no king move leaves it. White's
//    bishop on b2 of +1 may jump to b2 of 0 (one timeline and one turn away: a bishop's move) and takes the
//    queen. So every legal turn moves on +1, an optional board, and on -2 with it: no one move is a whole
//    turn, and the fewest optional boards is one.
//  - Mated: the same without the bishop. Stalemated: Black's queen on b3 instead, which leaves a1 alone and
//    takes a2, b1 and b2 (C5), the pawn on -2 still free to move.
enum class Held { ByABishop, Mated, Stalemated };

GameState two_mandatory_boards(Held kind) {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(
      NewTimeline{0,
                  2,
                  {kind == Held::Stalemated
                       ? board_of({{"a1", pc(PieceKind::King, W)}, {"b3", pc(PieceKind::Queen, B)}})
                       : board_of({{"a1", pc(PieceKind::King, W)}, {"b2", pc(PieceKind::Queen, B)}, {"a3", pc(PieceKind::Pawn, B)}})},
                  std::nullopt,
                  0,
                  std::nullopt});
  mv.add_timeline(
      NewTimeline{-1,
                  4,
                  {board_of({{"h1", pc(PieceKind::Rook, B)}, {"h2", pc(PieceKind::Rook, B)}, {"e5", pc(PieceKind::Knight, W)}})},
                  B,
                  1,
                  std::nullopt});
  mv.add_timeline(NewTimeline{-2, 2, {board_of({{"e2", pc(PieceKind::Pawn, W)}})}, B, 2, std::nullopt});
  const BoardRef pawn = board_of({{"g3", pc(PieceKind::Pawn, W)}});
  mv.add_timeline(
      NewTimeline{1,
                  3,
                  {pawn, kind == Held::ByABishop
                             ? board_of({{"b2", pc(PieceKind::Bishop, W)}, {"a8", pc(PieceKind::Rook, B)}, {"h1", pc(PieceKind::Rook, B)}})
                             : board_of({{"g3", pc(PieceKind::Pawn, W)}, {"a8", pc(PieceKind::Rook, B)}, {"b8", pc(PieceKind::Rook, B)}})},
                  W,
                  1,
                  std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// Two ways out, one through an optional board and one that leaves mandatory boards (an odd game; White's
// timelines +1 and +2, Black's -1 to -5, so that -4 and -5 are inactive, T10). Mandatory: 0, -1, -2 and -3,
// at half-turn 2. White has a king on 0 and one on -1, each in check from a guarded queen and each without a
// move of its own that is legal: Black's rooks take the squares a king could jump to. The queen b2 of 0 can
// be taken by White's bishop b2 of +1 alone, an optional board; the queen g7 of -1 by the knight g5 of -2
// alone (one timeline away, two ranks).
//  - So a turn that plays all four boards moves on +1 too: one optional board.
//  - Or the knight g5 of -2 and the bishop c5 of -3 each create a timeline (J3), as by a jump to the board of
//    half-turn 4 in -4's history: the first brings -4 into play, the second -5 (T11), whose board at
//    half-turn 1 has Black to move, so the present moves back to it and the turn may end (T12) with 0 and -1
//    left as they are, still White's to move on: no optional board, but two mandatory ones left.
GameState two_ways_out() {
  Multiverse mv(BoardSize{}, false);
  const Piece rook = pc(PieceKind::Rook, B);
  const Piece queen = pc(PieceKind::Queen, B);
  const Piece pawn = pc(PieceKind::Pawn, B);
  const Piece king = pc(PieceKind::King, W);
  mv.add_timeline(NewTimeline{0, 2, {board_of({{"a1", king}, {"b2", queen}, {"a3", pawn}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 2, {board_of({{"h8", king}, {"g7", queen}, {"g1", rook}})}, B, 1, std::nullopt});
  mv.add_timeline(NewTimeline{-2, 2, {board_of({{"g5", pc(PieceKind::Knight, W)}, {"a7", rook}, {"a8", rook}})}, B, 2, std::nullopt});
  mv.add_timeline(NewTimeline{-3, 2, {board_of({{"c5", pc(PieceKind::Bishop, W)}})}, B, 3, std::nullopt});
  mv.add_timeline(NewTimeline{-4, 4, {board_of({{"h7", pawn}}), board_of({{"h7", pawn}})}, B, 4, std::nullopt});
  mv.add_timeline(NewTimeline{-5, 0, {board_of({{"h7", pawn}}), board_of({{"h7", pawn}})}, B, 5, std::nullopt});
  mv.add_timeline(NewTimeline{1, 3,
                              {board_of({{"h7", pawn}}), board_of({{"b2", pc(PieceKind::Bishop, W)}, {"a8", rook}, {"h1", rook}})},
                              W, 1, std::nullopt});
  mv.add_timeline(NewTimeline{2, 5, {board_of({{"h7", pawn}})}, W, 2, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// Nothing but `n` new timelines gives White a turn (n from 2 to 18; an odd game, White to move). White has made timelines
// +1 to +(n-1) and Black -1 to -2n, so -1 to -n are active and -(n+1) to -2n are not (T10: -k is once White has made k-1).
// The present is half-turn 2, and the boards of 0 and of -1 to -n stand in it, each due.
//  - On 0 White has the pawn a7 alone. Black's pawn a8 stops it, and on the same square of -1, a step away for it too,
//    stands White's own rook. Nor can a piece arrive there (C9): the rook of -1 stands behind White's own pawn, and each
//    later rook behind a black pawn on the next board, which it can take and not pass. So 0 is never played, and stays due
//    until the present lies before half-turn 2.
//  - On -k White has one rook, on the k-th square of the ranks from the seventh down: a7 of -1, b7 of -2, a6 of -9. Across the
//    timelines its square is empty on every board of half-turn 2 down to -(2n-1)'s, and from -(n+1) on they are history: a
//    jump there makes a timeline (J3) whose board is of half-turn 3 (T2), not before the present, so it frees no board by
//    itself (T8). A jump that ends on the way plays another rook's board, or makes such a timeline too if that board has moved
//    (J6).
//  - Each new timeline of White's wakes Black's oldest inactive one (T11). The first n-1 wake -(n+1) to -(2n-1), whose
//    boards at half-turn 3 have Black to move, and nothing changes. The n-th wakes -2n, whose board has half-turn 1: the
//    present goes back to it (T12) and is Black's, so the turn may end with 0 left as it is (T5).
// Every rook makes a timeline, then, and the turn has no other move, for there are n of them and a board moves once (T3).
// With n = 2: the rook a7 of -1 to a7 of -3 (+2 is made, -3 wakes), then the rook b7 of -2 to b7 of -3 (+3 is made, -4
// wakes at half-turn 1). Or to b7 of -1 as it was, taking the pawn; or the rook of -2 first, and then the one of -1 to -3
// or to a7 of -2 as it was: four turns. No royal stands on any board.
//
// What stands on -2n makes three of it. Blacks: the board of half-turn 1, above. Stuck, its twin: a board of half-turn 0,
// White to move, with no White piece; once it is awake it is due, and no piece leaves it or can reach it (no rook changes
// half-turn and timeline at once). There is no turn, whatever is made. Free: the same with a White pawn on h2: the n new
// timelines and a move of the pawn, before or after it is due, as at the end of self-play game 584 (section 17).
enum class Woken { Blacks, Stuck, Free };

GameState only_new_timelines(int n, Woken woken) {
  Multiverse mv(BoardSize{}, false);
  const BoardRef empty = board_of({});
  const auto square = [](int k) { return make_square((k - 1) % 8, 6 - (k - 1) / 8); };
  mv.add_timeline(
      NewTimeline{0, 2, {board_of({{"a7", pc(PieceKind::Pawn, W)}, {"a8", pc(PieceKind::Pawn, B)}})}, std::nullopt, 0, std::nullopt});
  for (int k = 1; k <= 2 * n; ++k) {
    NewTimeline nt{-k, 2, {}, B, k, std::nullopt};
    if (k <= n) {
      BoardBuilder b(BoardSize{});
      b.put(square(k), pc(PieceKind::Rook, W));
      if (k < n) b.put(square(k + 1), pc(PieceKind::Pawn, B));
      nt.boards = {b.publish()};
    } else if (k < 2 * n) {
      nt.boards = {empty, empty};
    } else {
      nt.first_half_turn = 0;
      nt.boards = {woken == Woken::Free ? board_of({{"h2", pc(PieceKind::Pawn, W)}}) : empty};
      if (woken == Woken::Blacks) nt.boards.push_back(empty);
    }
    mv.add_timeline(std::move(nt));
  }
  for (int k = 1; k < n; ++k) mv.add_timeline(NewTimeline{k, 3, {empty}, W, k, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// Two new timelines give White a turn, and one of the two must be the first: only_new_timelines(2, Woken::Blacks) with White's
// own pawn on b7 of -1, Black's bishop b8 on the board of -3 that the rooks jump to, and White's king on b6 of +1, at
// half-turn 3. Each new board is a copy with that bishop, and Black's to move. From +2 the bishop's way over the timelines
// goes to b7 of +1, or a8 or c8, and there is no board at half-turn 3 beyond (0 has none). From +3 it goes through b7 of +2
// to the king.
//  - The rook b7 of -2 first: it stands on b7 of +2, in the way. Then the rook a7 of -1, to -3 or to a7 of -2 as it was.
//  - The rook a7 of -1 first: b7 of +2 is empty, and the rook b7, which can only go to -3 (the pawn stands in its way on -1),
//    leaves the king to be taken.
GameState the_rook_of_two_first() {
  Multiverse mv(BoardSize{}, false);
  const BoardRef empty = board_of({});
  const Piece rook = pc(PieceKind::Rook, W);
  const Piece pawn = pc(PieceKind::Pawn, W);
  mv.add_timeline(NewTimeline{0, 2, {board_of({{"a7", pawn}, {"a8", pc(PieceKind::Pawn, B)}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 2, {board_of({{"a7", rook}, {"b7", pawn}})}, B, 1, std::nullopt});
  mv.add_timeline(NewTimeline{-2, 2, {board_of({{"b7", rook}})}, B, 2, std::nullopt});
  mv.add_timeline(NewTimeline{-3, 2, {board_of({{"b8", pc(PieceKind::Bishop, B)}}), empty}, B, 3, std::nullopt});
  mv.add_timeline(NewTimeline{-4, 0, {empty, empty}, B, 4, std::nullopt});
  mv.add_timeline(NewTimeline{1, 3, {board_of({{"b6", pc(PieceKind::King, W)}})}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// Two new timelines give White a turn, and what is due stays so until the second (an odd game, White to move, the present at
// half-turn 4). White has made timeline +1, Black -1, -2 and -3, the last of them inactive (T10). The boards of 0 and -1 are
// due, and 0 is never played, as in only_new_timelines.
//  - The rook a7 of -1 can go back to its own board of half-turn 2. The new board is Black's at half-turn 3 (T2), before the
//    present, on an active timeline: nothing is due (T8). It is a copy, with Black's bishop c5.
//  - White's king stands on d5 of +1, at half-turn 3. From +2 the bishop takes it, a timeline and a file away. From +3 it does
//    not reach it, and +2 has then no board of half-turn 3. So that new timeline must be the second.
//  - The rook b7 of -2 stands at half-turn 6, ahead of the present, where only the board of -3 is beside it, and that is
//    history: there it can make a timeline, Black's to move at half-turn 7. That and the rook's other moves free no board.
// So the one turn is the rook b7's new timeline and then the rook a7's.
GameState the_rook_of_one_second() {
  Multiverse mv(BoardSize{}, false);
  const BoardRef empty = board_of({});
  const Piece rook = pc(PieceKind::Rook, W);
  const Piece pawn = pc(PieceKind::Pawn, B);
  mv.add_timeline(NewTimeline{0, 4, {board_of({{"a7", pc(PieceKind::Pawn, W)}, {"a8", pawn}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(
      NewTimeline{-1, 2, {board_of({{"c5", pc(PieceKind::Bishop, B)}}), empty, board_of({{"a7", rook}})}, B, 1, std::nullopt});
  mv.add_timeline(NewTimeline{-2, 6, {board_of({{"b7", rook}})}, B, 2, std::nullopt});
  mv.add_timeline(NewTimeline{-3, 6, {empty, empty}, B, 3, std::nullopt});
  mv.add_timeline(NewTimeline{1, 3, {board_of({{"d5", pc(PieceKind::King, W)}}), empty, empty}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// The same for n = 2 with a White king, one turn earlier, Black to move. On 0, at half-turn 1, White has the king a1 beside
// the pawn a7, and Black the pawns a8 and a3 and the queen b5. After Qb5-b2 White is in check: if White passed, the queen would
// take the king. The king can't leave it: a2 and b1 are the queen's, a3 guards b2, and the only other board a king could
// step to, -1's of half-turn 2, has Black's rooks h1 and h2 on both ranks it could land on. No rook of White's reaches 0. So, as
// above, White makes two timelines, and -4 wakes at half-turn 1: it is Black's turn with 0 still White's to move, and there
// the queen takes nothing.
GameState one_turn_before_new_timelines() {
  Multiverse mv(BoardSize{}, false);
  const BoardRef empty = board_of({});
  const Piece rook = pc(PieceKind::Rook, W);
  const Piece pawn = pc(PieceKind::Pawn, B);
  mv.add_timeline(NewTimeline{0, 1,
                              {board_of({{"a1", pc(PieceKind::King, W)},
                                         {"a7", pc(PieceKind::Pawn, W)},
                                         {"a8", pawn},
                                         {"a3", pawn},
                                         {"b5", pc(PieceKind::Queen, B)}})},
                              std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{
      -1, 2, {board_of({{"a7", rook}, {"b7", pawn}, {"h1", pc(PieceKind::Rook, B)}, {"h2", pc(PieceKind::Rook, B)}})}, B, 1, std::nullopt});
  mv.add_timeline(NewTimeline{-2, 2, {board_of({{"b7", rook}})}, B, 2, std::nullopt});
  mv.add_timeline(NewTimeline{-3, 2, {empty, empty}, B, 3, std::nullopt});
  mv.add_timeline(NewTimeline{-4, 0, {empty, empty}, B, 4, std::nullopt});
  mv.add_timeline(NewTimeline{1, 3, {empty}, W, 1, std::nullopt});
  mv.set_to_move(B);
  return GameState(std::move(mv));
}

// The moves of a turn, or of a position's list, that make a timeline.
std::size_t new_timelines_in(const std::vector<Move>& moves) {
  return static_cast<std::size_t>(std::count_if(moves.begin(), moves.end(), [](const Move& m) { return m.branching(); }));
}

// A turn start of a seeded draw, on 5x5 boards of an odd game: one to three mandatory boards and none to two
// optional ones, laid out as wide_position's, White's king on 0 and on other boards by the draw, one or two
// more White pieces and one to three Black ones a board; the colours exchanged for every other seed. Few
// squares and Black's riders near the king: checks, mates and stalemates are common among them. Whether
// play could reach one is not asked: the rules read the boards alone.
GameState royal_position(std::uint64_t seed) {
  t5d_test::Rng rng(seed * 7919 + 11);
  const BoardSize size{5, 5};
  const int mandatory = 1 + rng.below(3);
  const int optional = rng.below(3);
  const auto board = [&](bool king) {
    BoardBuilder b(size);
    const auto put = [&](Piece p) {
      for (int tries = 0; tries < 20; ++tries) {
        // The rank first, apart: the order in which a call's arguments are drawn is the compiler's.
        const int rank = p.kind() == PieceKind::Pawn ? 1 + rng.below(3) : rng.below(5);
        const int s = make_square(rng.below(5), rank);
        if (!b.at(s).empty()) continue;
        b.put(s, p);
        return;
      }
    };
    const PieceKind own[] = {PieceKind::Pawn, PieceKind::Pawn, PieceKind::Knight, PieceKind::Bishop, PieceKind::Rook};
    const PieceKind enemy[] = {PieceKind::Queen, PieceKind::Queen, PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight};
    if (king) put(pc(PieceKind::King, W));
    for (int n = king ? rng.below(2) : 1 + rng.below(2); n > 0; --n) put(pc(own[rng.below(5)], W));
    for (int n = 1 + rng.below(3); n > 0; --n) put(pc(enemy[rng.below(5)], B));
    return b.publish();
  };
  Multiverse mv(size, false);
  mv.add_timeline(NewTimeline{0, 2, {board(true)}, std::nullopt, 0, std::nullopt});
  int white = 0;
  int black = 0;
  for (int k = 1; k < mandatory + optional; ++k) {
    const bool whites = (k % 2) == 1;
    const int head = k < mandatory ? 2 : 4;
    NewTimeline nt;
    nt.position = whites ? ++white : -(++black);
    nt.first_half_turn = whites ? head - 1 : head;
    nt.creator = whites ? W : B;
    nt.creation_order = whites ? white : black;
    for (int h = nt.first_half_turn; h <= head; ++h) nt.boards.push_back(board(rng.chance(30)));
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(W);
  const GameState s(std::move(mv));
  return seed % 2 == 0 ? s : fractal_test::colour_swapped(s);
}

}  // namespace

TEST(search_finder_step_one_tries_every_move_as_a_whole_turn_in_the_scorers_order) {
  // One mandatory board in each: a set-up's start, a capture to make, a queen's many moves, Black's king on
  // e8 in check from the rook e1 (most of its moves leave it there), and an optional board beside it.
  const std::vector<Pos> cases = {
      {"Small's start", start_of("Small")},
      {"Standard after e4 d5", fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}})},
      {"mate in one", mate_in_one()},
      {"a king in check", fractal_test::single_line(3, {board_of({{"e8", pc(PieceKind::King, B)},
                                                                  {"h7", pc(PieceKind::Pawn, B)},
                                                                  {"e1", pc(PieceKind::Rook, W)},
                                                                  {"a1", pc(PieceKind::King, W)}})})},
      {"an optional board for each side", optional_for_both()},
  };
  std::size_t compared = 0;
  std::size_t later = 0;  // orders whose first move was no legal turn
  std::size_t asked_first = 0;
  std::size_t leave_told = 0;  // positions where what leaving a board scores changed the order
  MoveList scratch;
  for (const Pos& p : cases) {
    MoveList moves;
    generate_moves(p.state, moves);
    const auto compare = [&](const TurnScorer* order, const std::string& what) {
      const OneMove want = one_move_by_hand(p.state, order);
      const FoundTurn got = find_turn(p.state, order, SearchBudget::nodes(1), scratch);
      const std::string where = p.name + ", " + what;
      check_answer(p.state, got, where);
      REQUIRE(want.turn.has_value());
      ++compared;
      later += want.tried > 1 ? 1 : 0;
      if (got.step != FinderStep::OneMove || !got.turn || !(got.turn->front() == *want.turn)) {
        t5d_test::record_failure(__FILE__, __LINE__,
                                 where + ": found " + (got.turn ? text_of(*got.turn, false) : std::string("nothing")) + ", by hand " +
                                     text_of({*want.turn}, false));
      }
      CHECK_EQ(got.tried, want.tried);
      CHECK_EQ(got.whole, want.whole);
      CHECK_EQ(got.nodes, std::uint64_t{0});
      return got;
    };
    // No scorer: the move list's order; and a scorer that prefers nothing, the same.
    const FoundTurn plain = compare(nullptr, "no scorer");
    const Neutral neutral;
    CHECK(compare(&neutral, "a scorer that prefers nothing").turn == plain.turn);
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
      const SeededScorer scorer(seed);
      (void)compare(&scorer, "seeded scorer " + std::to_string(seed));
    }
    // The search's own scores.
    const fractal::OrderingValues ov = fractal::ordering_values(boot());  // the scorer keeps a reference to them
    const fractal::OptionScorer own(p.state, ov, fractal::ScoreRole::Root);
    (void)compare(&own, "the search's scorer");
    // Each legal turn of one move, scored above the rest: found first.
    for (const Move& m : moves) {
      if (!replayed(p.state, {m})) continue;
      const GivenScorer one([](int) { return 0.0; }, [&m](const Move& x) { return x == m ? 1.0 : 0.0; });
      const FoundTurn got = find_turn(p.state, &one, SearchBudget::nodes(1), scratch);
      ++asked_first;
      CHECK_EQ(got.tried, std::uint64_t{1});
      CHECK(got.turn == std::optional<std::vector<Move>>(std::vector<Move>{m}));
    }
    // A move is worth what it scores ABOVE LEAVING its board: the optional board's moves score more, but no
    // more than leaving it does, so the mandatory board's come first.
    if (p.state.playable_timelines().size() > 1) {
      const auto optional = [&p](int timeline) { return !p.state.mandatory(timeline); };
      const GivenScorer above([&](int t) { return optional(t) ? 5.0 : 0.0; },
                              [&](const Move& m) { return optional(m.from_timeline) ? 5.0 : 3.0; });
      const GivenScorer raw([](int) { return 0.0; }, [&](const Move& m) { return optional(m.from_timeline) ? 5.0 : 3.0; });
      const FoundTurn a = compare(&above, "leaving the optional board as good as moving on it");
      const FoundTurn b = compare(&raw, "leaving it worth nothing");
      CHECK_EQ(a.tried, std::uint64_t{1});
      CHECK(b.tried > a.tried);
      ++leave_told;
    }
  }
  CHECK_EQ(leave_told, std::size_t{1});
  CHECK(later > 0);
  CHECK(asked_first >= 60);
  std::printf("  step 1: %zu orders against the reading by hand (%zu whose first move is no legal turn), %zu one-move turns scored first\n",
              compared, later, asked_first);
}

TEST(search_finder_step_three_moves_on_as_few_optional_boards_as_the_rules_allow) {
  // Steps 2 and 4 left out: steps 1 and 3 alone. The whole finder then answers each of the positions too.

  MoveList scratch;
  // One optional board at the least, and twelve legal turns that move on both.
  const GameState s = two_mandatory_boards(Held::ByABishop);
  REQUIRE_EQ(s.mandatory_count(), 2);
  REQUIRE_EQ(s.playable_timelines().size(), std::size_t{4});
  REQUIRE(in_check(s));
  const std::optional<std::map<int, std::size_t>> all = every_boards_off(s, 1000000);
  REQUIRE(all.has_value());
  REQUIRE((*all == std::map<int, std::size_t>{{1, 1}, {2, 12}}));
  const OneMove by_hand = one_move_by_hand(s, nullptr);
  REQUIRE(!by_hand.turn.has_value());
  REQUIRE_EQ(by_hand.whole, std::uint64_t{0});  // no one move is even a whole turn
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const fractal::OptionScorer own(s, ov, fractal::ScoreRole::Root);
  for (const TurnScorer* order : {static_cast<const TurnScorer*>(nullptr), static_cast<const TurnScorer*>(&own)}) {
    const FoundTurn f = find_turn(s, order, SearchBudget::nodes(10000), scratch, kNoClauses);
    check_answer(s, f, "two mandatory boards", kNoClauses);
    CHECK(f.step == FinderStep::Generator);
    CHECK_EQ(f.tried, by_hand.tried);
    CHECK_EQ(f.whole, std::uint64_t{0});
    CHECK(f.nodes > 0);
    REQUIRE(f.turn.has_value());
    CHECK_EQ(boards_off(s, *f.turn), 1);
    CHECK_EQ(f.turn->size(), std::size_t{2});
    CHECK(std::any_of(f.turn->begin(), f.turn->end(),
                      [](const Move& m) { return m.from_timeline == 1 && m.to_timeline == 0 && m.to_square == sq("b2") && m.capture(); }));
    const FoundTurn whole = find_turn(s, order, SearchBudget::nodes(10000), scratch);
    check_answer(s, whole, "two mandatory boards, the whole finder");
    CHECK(whole.turn.has_value() && whole.step == FinderStep::Clauses);
  }
  // A mandatory board left counts as an optional one moved on: of two ways out, the one through an optional
  // board comes before the one that leaves two mandatory boards.
  {
    const GameState both = two_ways_out();
    REQUIRE((both.mandatory_timelines() == std::vector<int>{-3, -2, -1, 0}));
    REQUIRE((both.playable_timelines() == std::vector<int>{-3, -2, -1, 0, 1}));
    REQUIRE((both.inactive_timelines() == std::vector<int>{-5, -4}));
    REQUIRE(!one_move_by_hand(both, nullptr).turn.has_value());
    const std::optional<std::map<int, std::size_t>> ways = every_boards_off(both, 1000000);
    REQUIRE(ways.has_value());
    REQUIRE((*ways == std::map<int, std::size_t>{{1, 16}, {2, 18}, {3, 81}}));
    const FoundTurn f = find_turn(both, nullptr, SearchBudget::nodes(10000), scratch, kNoClauses);
    check_answer(both, f, "two ways out", kNoClauses);
    CHECK(f.step == FinderStep::Generator);
    REQUIRE(f.turn.has_value());
    CHECK_EQ(boards_off(both, *f.turn), 1);
    CHECK(std::any_of(f.turn->begin(), f.turn->end(), [](const Move& m) { return m.from_timeline == 1; }));
    const FoundTurn whole = find_turn(both, nullptr, SearchBudget::nodes(10000), scratch);
    check_answer(both, whole, "two ways out, the whole finder");
    CHECK(whole.turn.has_value() && whole.step == FinderStep::Clauses);
  }
  // Three mandatory boards or more and no royal: no one move is a whole turn (a jump plays two boards at
  // most), and a turn on the mandatory boards alone is legal, so the first turn is one, however many
  // optional boards there are.
  std::size_t wide = 0;
  for (int optional = 0; optional <= 9; optional += 3) {
    for (std::uint64_t seed = 31; seed < 35; ++seed) {
      const GameState w = wide_position(3 + static_cast<int>(seed % 2), optional, seed);
      const FoundTurn f = find_turn(w, nullptr, SearchBudget::nodes(10000), scratch, kNoClauses);
      const std::string where = std::to_string(optional) + " optional boards, seed " + std::to_string(seed);
      check_answer(w, f, where, kNoClauses);
      CHECK(f.step == FinderStep::Generator);
      REQUIRE(f.turn.has_value());
      if (boards_off(w, *f.turn) != 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": " + text_of(*f.turn, false));
      const FoundTurn whole = find_turn(w, nullptr, SearchBudget::nodes(10000), scratch);
      check_answer(w, whole, where + ", the whole finder");
      CHECK(whole.turn.has_value() && whole.step == FinderStep::Clauses);
      ++wide;
    }
  }
  std::printf(
      "  step 3: the one legal turn of one optional board found among 13, and one of 16 among 115 where the others leave "
      "mandatory boards or move on more; %zu wide positions answered on their mandatory boards alone\n",
      wide);
}

TEST(search_finder_a_mated_and_a_stalemated_position_are_proven_to_have_no_turn) {
  struct Case {
    const char* name;
    GameState state;
    bool checked;
  };
  const Case cases[] = {
      {"checkmate on one board", fractal_test::hand_built_checkmate(), true},
      {"stalemate on one board", fractal_test::hand_built_stalemate(), false},
      {"checkmate, another mandatory board free to move", two_mandatory_boards(Held::Mated), true},
      {"stalemate, another mandatory board free to move", two_mandatory_boards(Held::Stalemated), false},
  };
  MoveList scratch;
  for (const Case& k : cases) {
    REQUIRE_EQ(in_check(k.state), k.checked);
    REQUIRE(detect_mate(k.state, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict ==
            (k.checked ? Outcome::Checkmate : Outcome::Stalemate));
    const std::uint64_t moves = count_moves(k.state);
    REQUIRE(moves > 0);
    std::size_t stopped = 0;
    // Under every budget from one node until it is proven: never a turn, and no claim from a stop. With steps 2 and 4
    // and without them the same: they find nothing, end before their limit, and that proves nothing.
    for (const std::uint64_t limit : {kNoClauses, kFinderConflicts}) {
      stopped = 0;
      for (std::uint64_t nodes = 1;; ++nodes) {
        const FoundTurn f = find_turn(k.state, nullptr, SearchBudget::nodes(nodes), scratch, limit);
        const std::string where = std::string(k.name) + ", " + std::to_string(nodes) + " nodes, " + std::to_string(limit) + " dead ends";
        check_answer(k.state, f, where, limit);
        CHECK(!f.turn.has_value());
        CHECK_EQ(f.tried, moves);
        CHECK(limit == 0 || f.conflicts + f.played < limit);
        if (f.none) break;
        ++stopped;
        REQUIRE(nodes < 5000);
      }
      CHECK(stopped > 0);
      const FoundTurn f = find_turn(k.state, nullptr, SearchBudget::nodes(10000), scratch, limit);
      CHECK(f.none);
      CHECK(f.step == FinderStep::Generator);
      CHECK(!f.stopped);
    }
    std::printf("  %s: %llu moves tried, none proven after %zu budgets that stopped\n", k.name, static_cast<unsigned long long>(moves),
                stopped);
  }
}

TEST(search_finder_a_budget_that_stops_claims_nothing_and_only_a_turn_start_is_asked) {
  MoveList scratch;
  const GameState s = two_mandatory_boards(Held::ByABishop);
  std::size_t stopped = 0;
  // Step 3's budget: steps 2 and 4 left out.
  for (std::uint64_t nodes = 1;; ++nodes) {
    const FoundTurn f = find_turn(s, nullptr, SearchBudget::nodes(nodes), scratch, kNoClauses);
    check_answer(s, f, "budget " + std::to_string(nodes), kNoClauses);
    CHECK(!f.none);
    if (f.turn) break;
    CHECK(f.stopped);
    CHECK(f.step == FinderStep::None);
    CHECK(f.nodes <= nodes);
    ++stopped;
    REQUIRE(nodes < 5000);
  }
  CHECK(stopped > 1);  // one node among them
  // Step 2 does not read it: at one node the whole finder answers.
  const FoundTurn whole = find_turn(s, nullptr, SearchBudget::nodes(1), scratch);
  check_answer(s, whole, "the whole finder at one node");
  CHECK(whole.turn.has_value() && whole.step == FinderStep::Clauses);
  // Step 1 needs no budget: a position with a legal turn of one move answers at one node.
  CHECK(find_turn(start_of("Small"), nullptr, SearchBudget::nodes(1), scratch).step == FinderStep::OneMove);
  // A state whose obligations are met is no turn start.
  GameState played = start_of("Small");
  MoveList moves;
  generate_moves(played, moves);
  played.apply(moves.front());
  REQUIRE(played.obligations_met());
  const Neutral neutral;
  CHECK_THROWS_AS(find_turn(played, nullptr, SearchBudget::nodes(1000), scratch), std::invalid_argument);
  CHECK_THROWS_AS(find_turn(played, &neutral, SearchBudget::nodes(1000), scratch), std::invalid_argument);
  CHECK_EQ(std::string(fractal::finder_step_name(FinderStep::None)), std::string("none"));
  CHECK_EQ(std::string(fractal::finder_step_name(FinderStep::OneMove)), std::string("one move"));
  CHECK_EQ(std::string(fractal::finder_step_name(FinderStep::Clauses)), std::string("clauses"));
  CHECK_EQ(std::string(fractal::finder_step_name(FinderStep::Generator)), std::string("generator"));
  CHECK_EQ(std::string(fractal::finder_step_name(FinderStep::Timelines)), std::string("timelines"));
}

TEST(search_finder_on_random_positions_is_legal_and_never_against_the_detector) {
  // Turn starts of the seeded games (several timelines, five rulesets) and royal_position's draws. Each
  // answer against three things: the state machine's submission test, the reading of step 1 by hand, and the
  // detector where it terminates; and step 3's turn against every legal turn, where those can be listed. Each is
  // asked twice: with steps 2 and 4 left out, and the whole finder. The two differ in two things: a turn of step 2's where
  // step 3 was asked without it, and a turn of step 4's where step 3 stopped.
  struct Tally {
    std::size_t positions = 0;
    std::size_t one_move = 0;
    std::size_t generator = 0;
    std::size_t clauses = 0;       // the whole finder's turns of step 2
    std::size_t past_clauses = 0;  // ... and of step 3, after a step 2 that found none
    std::size_t made = 0;          // ... and of step 4, after a step 3 that stopped
    std::size_t none = 0;
    std::size_t mates = 0;
    std::size_t stalemates = 0;
    std::size_t stopped = 0;
    std::size_t ongoing = 0;
    std::size_t listed = 0;
    std::size_t several = 0;  // ... of them with legal turns that move on more boards than the fewest
    std::size_t timelines = 0;
  } tally;
  MoveList scratch;
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const auto look = [&](const GameState& s, const std::string& name) {
    ++tally.positions;
    if (s.multiverse().timeline_count() > 1) ++tally.timelines;
    const auto fail = [&](const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, name + ": " + what); };
    const fractal::OptionScorer own(s, ov, fractal::ScoreRole::Root);
    REQUIRE(own.fits());
    const TurnScorer* order = tally.positions % 2 == 0 ? nullptr : &own;
    const SearchBudget nodes = SearchBudget::nodes(20000 + count_moves(s));
    const FoundTurn f = find_turn(s, order, nodes, scratch, kNoClauses);
    check_answer(s, f, name, kNoClauses);
    const FoundTurn whole = find_turn(s, order, nodes, scratch);
    check_answer(s, whole, name + ", the whole finder");
    if (whole.tried != f.tried || whole.whole != f.whole) fail("the whole finder's step 1 is another");
    if (whole.step == FinderStep::Clauses) {
      ++tally.clauses;
      if (f.step == FinderStep::OneMove || f.none) fail("a turn of step 2 where step 1 has one or step 3 proves none");
    } else if (whole.step == FinderStep::Timelines) {
      ++tally.made;
      if (!f.stopped || whole.nodes != f.nodes) fail("a turn of step 4 where step 3 did not stop, or another step 3");
    } else {
      if (whole.turn != f.turn || whole.none != f.none || whole.stopped != f.stopped || whole.step != f.step || whole.nodes != f.nodes) {
        fail("the whole finder answers otherwise, and not by step 2 or step 4");
      }
      if (whole.turn && whole.step == FinderStep::Generator) ++tally.past_clauses;
    }
    const OneMove want = one_move_by_hand(s, order);
    if (f.tried != want.tried || f.whole != want.whole) {
      fail("tried " + std::to_string(f.tried) + ", by hand " + std::to_string(want.tried));
    }
    if ((f.step == FinderStep::OneMove) != want.turn.has_value()) fail("step 1 answers otherwise than by hand");
    if (want.turn && f.turn && !(f.turn->front() == *want.turn)) fail("another turn than by hand");
    const MateResult mr = detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(100000));
    const bool mated = mr.verdict == Outcome::Checkmate || mr.verdict == Outcome::Stalemate;
    if ((f.turn || whole.turn) && mated) fail("a turn where the detector proves there is none");
    if (f.none && mr.verdict == Outcome::Ongoing) fail("none proven where the detector has a turn");
    tally.one_move += f.step == FinderStep::OneMove ? 1 : 0;
    tally.stopped += f.stopped ? 1 : 0;
    tally.ongoing += mr.verdict == Outcome::Ongoing ? 1 : 0;
    if (f.none) {
      ++tally.none;
      tally.mates += mr.verdict == Outcome::Checkmate ? 1 : 0;
      tally.stalemates += mr.verdict == Outcome::Stalemate ? 1 : 0;
    }
    if (f.turn && f.step == FinderStep::Generator) {
      ++tally.generator;
      if (const std::optional<std::map<int, std::size_t>> all = every_boards_off(s, 10000)) {
        ++tally.listed;
        if (all->size() > 1) ++tally.several;
        if (all->empty() || boards_off(s, *f.turn) != all->begin()->first) {
          fail("step 3's turn is " + std::to_string(boards_off(s, *f.turn)) + " boards off the mandatory ones, the fewest is " +
               (all->empty() ? std::string("none") : std::to_string(all->begin()->first)));
        }
      }
    }
  };
  std::size_t k = 0;
  for (const fractal_test::Played& g : fractal_test::games()) {
    for (std::size_t t = k++ % 7; t < g.turn_starts.size(); t += 7) {
      if (g.turn_starts[t].obligations_met()) continue;
      look(g.turn_starts[t], g.name + ", turn start " + std::to_string(t));
    }
  }
  const std::size_t of_games = tally.positions;
  for (std::uint64_t seed = 1; seed <= 400; ++seed) look(royal_position(seed), "royal position " + std::to_string(seed));
  std::printf(
      "  finder: %zu turn starts of the seeded games and %zu drawn ones, %zu of several timelines: %zu turns of one move, %zu of step 3 "
      "(%zu "
      "held to every legal turn, %zu of them with a choice), %zu proofs of none (the detector: %zu mated, %zu stalemated), %zu stopped; "
      "with steps 2 and 4, %zu turns of step 2, %zu of step 3 after it and %zu of step 4\n",
      of_games, tally.positions - of_games, tally.timelines, tally.one_move, tally.generator, tally.listed, tally.several, tally.none,
      tally.mates, tally.stalemates, tally.stopped, tally.clauses, tally.past_clauses, tally.made);
  CHECK(tally.one_move > 50);
  CHECK(tally.generator > 50);
  CHECK(tally.clauses > 50);
  CHECK(tally.past_clauses > 0);
  CHECK(tally.several > 20);
  CHECK(tally.mates > 10);
  CHECK(tally.stalemates > 0);
  CHECK(tally.ongoing > 100);
}

TEST(search_finder_a_step_that_throws_claims_nothing_and_step_two_is_passed_over_for_step_three) {
  // Every allocation of find_turn made to fail, one at a time. In step 1 the exception is the caller's. In a later step
  // it is passed over for the next, with nothing claimed by the one that threw: step 2's for step 3, as with step 2 left
  // out, and where that stops for step 4; step 3's for step 4, neither a turn nor that there is none, nor a stop; step 4's
  // for no answer, step 3 having stopped. `failed` in all three, and in that order as the allocation comes later.
  if (!fractal_test::kAllocationsCanFail) {
    std::printf("  a sanitised build: no allocation made to fail\n");
    return;
  }
  struct Case {
    const char* name;
    GameState state;
    std::uint64_t limit;
    std::uint64_t nodes;
    std::array<bool, 5> in_step;  // whether an allocation of each step is among them
  };
  const Case cases[] = {
      {"held by a bishop", two_mandatory_boards(Held::ByABishop), kFinderConflicts, 10000, {false, true, true, false, false}},
      {"held by a bishop, steps 2 and 4 left out", two_mandatory_boards(Held::ByABishop), kNoClauses, 10000, {false, true, false, true, false}},
      {"mated", two_mandatory_boards(Held::Mated), kFinderConflicts, 10000, {false, true, true, true, false}},
      {"stalemated", two_mandatory_boards(Held::Stalemated), kFinderConflicts, 10000, {false, true, true, true, false}},
      {"two new timelines", only_new_timelines(2, Woken::Blacks), kFinderConflicts, 1, {false, true, true, true, true}},
      {"two new timelines, and stuck", only_new_timelines(2, Woken::Stuck), kFinderConflicts, 1, {false, true, true, true, true}},
  };
  for (const Case& k : cases) {
    MoveList scratch;
    const SearchBudget budget = SearchBudget::nodes(k.nodes);
    const FoundTurn whole = find_turn(k.state, nullptr, budget, scratch, k.limit);
    // What each step answers when it is asked: 2; 3, by itself; 4, after a generator of one node, step 2's dead ends off.
    const fractal::ClauseAnswer second =
        k.limit > 0 ? fractal::find_turn_by_clauses(k.state, k.limit, scratch) : fractal::ClauseAnswer{};
    const FoundTurn third = find_turn(k.state, nullptr, budget, scratch, kNoClauses);
    FoundTurn fourth;
    if (k.limit > 0 && !second.turn) {
      fourth = find_turn(k.state, nullptr, SearchBudget::nodes(1), scratch, k.limit);
      REQUIRE(fourth.stopped);
      fourth.conflicts -= second.conflicts;
      fourth.played -= second.played;
    }
    REQUIRE(!whole.failed && !third.failed && !fourth.failed);
    const auto dead_ends = [](const FoundTurn& f, std::uint64_t conflicts, std::uint64_t played) {
      return f.conflicts == conflicts && f.played == played;
    };
    // Whether `f` is what the finder must answer when step `step` threw.
    const auto as_if_threw = [&](const FoundTurn& f, std::size_t step) {
      if (step == 2) {
        const FoundTurn& next = third.stopped ? fourth : third;
        return f.turn == next.turn && f.step == next.step && f.none == third.none && f.stopped == third.stopped && f.nodes == third.nodes &&
               dead_ends(f, next.conflicts, next.played);
      }
      if (step == 3) {
        return f.turn == fourth.turn && f.step == fourth.step && !f.none && !f.stopped && f.nodes == 0 &&
               dead_ends(f, second.conflicts + fourth.conflicts, second.played + fourth.played);
      }
      return !f.turn && !f.none && f.step == FinderStep::None && f.stopped && f.nodes == third.nodes && f.conflicts >= second.conflicts &&
             f.conflicts <= second.conflicts + fourth.conflicts && f.played >= second.played && f.played <= second.played + fourth.played;
    };
    std::array<std::size_t, 5> threw{};
    std::size_t step = 1;
    for (long long after = 0;; ++after) {
      REQUIRE(after < 200000);
      const std::string where = std::string(k.name) + ", allocation " + std::to_string(after);
      const auto fail = [&](const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what); };
      FoundTurn f;
      bool failed = false;
      try {
        MoveList moves;
        const fractal_test::FailingAllocation one(after);
        f = find_turn(k.state, nullptr, budget, moves, k.limit);
        failed = one.failed();
      } catch (const std::bad_alloc&) {
        ++threw[1];
        if (step > 1) fail("thrown to the caller by a later step than the first");
        continue;
      }
      if (!failed) {
        CHECK(f.turn == whole.turn && f.none == whole.none && f.step == whole.step && !f.failed);
        break;
      }
      if (!f.failed) fail("a step threw, and it is not said");
      std::size_t now = std::max<std::size_t>(step, 2);
      while (now <= 4 && !as_if_threw(f, now)) ++now;
      if (now > 4) {
        fail(std::string("no answer of a finder whose step ") + std::to_string(step) + " or a later one threw: the step says " +
             fractal::finder_step_name(f.step) + ", " + std::to_string(f.conflicts + f.played) + " dead ends, " + std::to_string(f.nodes) +
             " nodes" + (f.stopped ? ", stopped" : ""));
        continue;
      }
      step = now;
      ++threw[step];
    }
    std::printf("  %s: %zu allocations of step 1, %zu of step 2, %zu of step 3 and %zu of step 4 failed, one at a time\n", k.name, threw[1],
                threw[2], threw[3], threw[4]);
    for (std::size_t i = 1; i <= 4; ++i) CHECK_EQ(threw[i] > 0, k.in_step[i]);
  }
}

// ==== 12. The turn finder in the search (search.hpp, "The turn finder") =================================

namespace {

constexpr TurnFinderUse kBothUses[] = {TurnFinderUse::AfterDetector, TurnFinderUse::BeforeDetector};

// What the finder must answer at a node of the main search with killers on, and history or not: worked out by the
// detector's seam, which the search calls just before it asks the finder (AfterDetector), from the search's own
// tables as they stand there. The ply it is asked at is the nodes open below the root: entered (a poll of the stop
// predicate each, with no deepening) and not yet reported.
struct OrderWatch {
  const Search* search = nullptr;
  const fractal::OrderingValues* values = nullptr;
  int open = 0;
  struct Want {
    GameState state;
    std::optional<std::vector<Move>> turn;
    bool told = false;  // they change the answer
  };
  std::map<int, Want> at;  // by ply
};
OrderWatch* g_order_watch = nullptr;
MateResult order_watching_detector(const GameState& s, Detector d, const SearchBudget& b) {
  OrderWatch& w = *g_order_watch;
  fractal::QuietOrder q;
  q.history_max = w.search->options().history_max;
  q.levels = fractal::quiet_levels(true, q.history_max);
  if (w.search->options().history) q.history = &w.search->history();
  q.killers = &w.search->killers(w.open);
  MoveList scratch;
  const auto answer = [&](const std::optional<fractal::QuietOrder>& order) {
    const fractal::OptionScorer scorer(s, *w.values, fractal::ScoreRole::Below, {}, order);
    return find_turn(s, &scorer, SearchBudget::nodes(1), scratch).turn;
  };
  const std::optional<std::vector<Move>> want = answer(q);
  w.at.insert_or_assign(w.open, OrderWatch::Want{s, want, want != answer(std::nullopt)});
  return detect_mate(s, d, b);
}

// Every counter of the finder's (their names begin with finder_), summed; and the counters without them.
std::uint64_t finder_total(const fractal::SearchCounters& c) {
  std::uint64_t n = 0;
  for (const auto& [name, v] : fractal::named_counters(c)) n += std::string(name).starts_with("finder_") ? v : 0;
  return n;
}
fractal::SearchCounters without_finder(fractal::SearchCounters c) {
  c.finder_calls = c.finder_one_move = c.finder_clauses = c.finder_generator = c.finder_timelines = c.finder_proofs = 0;
  c.finder_unanswered = c.finder_failed = c.finder_conflicts_met = c.finder_nodes_spent = c.finder_root_turns = 0;
  return c;
}

// Generators of one node on top of the move count, detectors of one node.
SearchOptions starved(SearchOptions o) {
  o.generator_nodes = 1;
  o.detector_nodes = 1;
  return o;
}

// small_options with quiescence at the horizon (two turns, eight capture turns, four evasions: the defaults).
SearchOptions small_quiescence() {
  SearchOptions o = small_options(true);
  o.quiescence_turns = SearchOptions{}.quiescence_turns;
  return o;
}

struct FinderNodes {
  std::size_t asked = 0;
  std::size_t root_turns = 0;  // the finder's turn searched: at the root, at a node below it, at a q-node
  std::size_t inner_turns = 0;
  std::size_t q_turns = 0;
  std::size_t proofs = 0;
  std::size_t unanswered = 0;
  std::size_t root_clauses = 0;  // ... of its turns, those of its clause search (step 2)
  std::size_t inner_clauses = 0;
  std::size_t q_clauses = 0;
  std::size_t root_timelines = 0;  // ... and those of its new timelines (step 4)
  std::size_t inner_timelines = 0;
  std::size_t q_timelines = 0;
  std::uint64_t dead_ends = 0;  // its clause searches', conflicts and turns played together
};

// Every node of a run of small_options or small_quiescence (no hint, no killer, no history) under the
// finder's rule: who was asked and in what order, what a node that searched the finder's turn may
// claim, that the turn is the finder's own for the node's scores, and the counters against the nodes and
// against find_turn asked again at each.
void check_finder_nodes(const Run& run, int net, const SearchOptions& o, const std::string& where, FinderNodes& tally) {
  const fractal::OrderingValues ov = fractal::ordering_values(net_of(net));
  const bool before = o.turn_finder == TurnFinderUse::BeforeDetector;
  std::uint64_t asked = 0;
  std::uint64_t turns = 0;
  std::uint64_t root_turns = 0;
  std::uint64_t proofs = 0;
  std::uint64_t detector_nodes = 0;
  std::uint64_t witnesses = 0;
  std::uint64_t by_step[static_cast<std::size_t>(FinderStep::Timelines) + 1] = {};  // the turns, by the step that found them
  std::uint64_t dead_ends = 0;
  std::uint64_t nodes_spent = 0;
  MoveList scratch;
  for (std::size_t i = 0; i < run.nodes.size(); ++i) {
    const NodeLog& n = run.nodes[i];
    const NodeReport& r = n.rep;
    const auto fail = [&](const std::string& what) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               where + ", node at ply " + std::to_string(r.ply) + " depth " + std::to_string(r.depth) + " q " +
                                   std::to_string(r.q) + " (" + fractal::node_end_name(r.end) + "): " + what);
    };
    witnesses += r.witness ? 1 : 0;
    detector_nodes += r.detector ? 1 : 0;
    // The nodes that need one turn: a generator that stopped or failed having yielded none, in the main
    // search or at a q-node in check.
    const bool needs = (r.end == NodeEnd::Stopped || r.end == NodeEnd::Failed) && r.yielded == 0 && (r.q < 0 || r.in_check == 1);
    if (!needs) {
      if (r.finder || r.finder_turn || r.detector) fail("a finder or a detector asked where a turn is not needed");
      continue;
    }
    const bool finder_proof = r.finder && r.verdict && (before || r.detector_stop != fractal::BudgetStop::None);
    const bool answered = r.finder_turn || finder_proof;
    if (before) {
      if (!r.finder) fail("the finder not asked first");
      if (r.detector == answered) {
        fail(answered ? "the detector asked though the finder answered" : "the detector not asked though the finder did not answer");
      }
    } else {
      if (!r.detector) fail("the detector not asked first");
      const bool stopped = r.detector_stop != fractal::BudgetStop::None;
      if (r.finder != stopped) {
        fail(stopped ? "the finder not asked though the detector stopped" : "the finder asked though the detector answered");
      }
    }
    if (!r.finder) continue;
    ++asked;
    ++tally.asked;
    proofs += finder_proof ? 1 : 0;
    tally.unanswered += answered ? 0 : 1;
    if (finder_proof && !(r.result.bound == Bound::Exact && r.result.proven && r.searched == 0)) {
      fail("a proof of no turn that is no exact verdict");
    }
    // The finder asked again, its moves tried in the order of the node's own scores.
    const fractal::OptionScorer scorer(n.state, ov, r.ply == 0 ? fractal::ScoreRole::Root : fractal::ScoreRole::Below);
    const FoundTurn own =
        find_turn(n.state, &scorer, SearchBudget::nodes(o.turn_finder_nodes + count_moves(n.state)), scratch, o.turn_finder_conflicts);
    check_answer(n.state, own, where, o.turn_finder_conflicts);
    dead_ends += own.conflicts + own.played;
    nodes_spent += own.nodes;
    if (own.turn.has_value() != r.finder_turn || own.none != finder_proof) fail("the finder alone answers otherwise");
    if (!r.finder_turn) continue;
    ++by_step[static_cast<std::size_t>(own.step)];
    if (own.step == FinderStep::Clauses) (r.ply == 0 ? tally.root_clauses : r.q < 0 ? tally.inner_clauses : tally.q_clauses) += 1;
    if (own.step == FinderStep::Timelines) {
      (r.ply == 0 ? tally.root_timelines : r.q < 0 ? tally.inner_timelines : tally.q_timelines) += 1;
    }
    ++turns;
    root_turns += r.ply == 0 ? 1 : 0;
    (r.ply == 0 ? tally.root_turns : r.q < 0 ? tally.inner_turns : tally.q_turns) += 1;
    // One turn searched of maybe many: a lower bound at most, no loss, no verdict, no fallback.
    if (r.searched != 1 || r.turns.size() != (r.q < 0 ? 1U : 0U)) {
      fail("not one turn searched");
      continue;
    }
    if (!r.skipped) fail("no skip, though turns may be left");
    if (r.result.bound != Bound::Lower && r.result.bound != Bound::None) {
      fail(std::string("a claim ") + fractal::bound_name(r.result.bound) + " from one turn");
    }
    if (fractal::proves_loss(r.result)) fail("a proven loss from one turn");
    if (fractal::is_mated_score(r.result.value)) fail("a mated score from one turn");
    if (r.verdict || r.unproven_evaluation || r.witness) fail("a verdict, a fallback or a witness beside the finder's turn");
    // The turn: the finder's own for this state. The node reported last before this one is its one child, the
    // position that turn leads to.
    const std::optional<GameState> child = own.turn ? replayed(n.state, *own.turn) : std::nullopt;
    if (!child) {
      fail("a turn where the finder alone finds none");
    } else if (i == 0 || run.nodes[i - 1].rep.ply != r.ply + 1 || !(run.nodes[i - 1].state == *child)) {
      fail("another turn searched than the finder's " + text_of(*own.turn, false));
    } else if (r.q < 0 && !(r.turns.front() == *own.turn)) {
      fail("another turn taken than the finder's: " + text_of(r.turns.front(), false));
    }
  }
  tally.proofs += proofs;
  tally.dead_ends += dead_ends;
  const fractal::SearchCounters& c = run.out.counters;
  const auto expect = [&](std::uint64_t got, std::uint64_t want, const char* what) {
    if (got != want) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               where + ": " + what + " " + std::to_string(got) + ", the nodes say " + std::to_string(want));
    }
  };
  expect(c.finder_calls, asked, "finder calls");
  expect(c.finder_one_move + c.finder_clauses + c.finder_generator + c.finder_timelines, turns, "finder turns");
  expect(c.finder_one_move, by_step[static_cast<std::size_t>(FinderStep::OneMove)], "finder turns of one move");
  expect(c.finder_clauses, by_step[static_cast<std::size_t>(FinderStep::Clauses)], "finder turns of its clause search");
  expect(c.finder_generator, by_step[static_cast<std::size_t>(FinderStep::Generator)], "finder turns of its generator");
  expect(c.finder_timelines, by_step[static_cast<std::size_t>(FinderStep::Timelines)], "finder turns of its new timelines");
  expect(c.finder_conflicts_met, dead_ends, "dead ends of its clause searches");
  expect(c.finder_nodes_spent, nodes_spent, "nodes of its generators");
  expect(c.finder_proofs, proofs, "finder proofs");
  expect(c.finder_unanswered, asked - turns - proofs, "finder calls unanswered");
  expect(c.finder_failed, 0, "finder steps that threw");
  expect(c.finder_root_turns, root_turns, "the finder's turns at the root");
  expect(c.witnesses_searched, turns + witnesses, "witnesses searched");
  expect(c.witnesses_rejected, 0, "witnesses rejected");
  if (c.finder_unanswered == 0) {
    expect(c.detector_calls, detector_nodes, "detector calls (one a node that asked it, the root's among them)");
  }
}

// The proven claims of the root and of the nodes that asked the finder, in a run with quiescence, against
// the reference with Q at its horizon, where its tree is small enough: how many were held, and how many of
// those are of a q-node that searched the finder's turn.
struct QClaims {
  std::size_t held = 0;
  std::size_t of_turns = 0;
};
void check_q_claims(const Run& run, int net, const std::string& where, QClaims& claims) {
  QReference& ref = qreference(net, RefQOptions{});
  for (const NodeLog& n : run.nodes) {
    const NodeReport& r = n.rep;
    if (!r.result.proven || (r.ply > 0 && !r.finder)) continue;
    try {
      ref.limit(200);
      const int v = r.q < 0 ? ref.value(n.state, r.depth, r.ply) : ref.q_value(n.state, r.q, r.ply);
      ++claims.held;
      claims.of_turns += r.q > 0 && r.finder_turn ? 1 : 0;
      const std::string bad = claim_failure(r.result, v);
      if (!bad.empty()) {
        t5d_test::record_failure(__FILE__, __LINE__,
                                 where + ", ply " + std::to_string(r.ply) + " q " + std::to_string(r.q) + ": a false claim: " + bad);
      }
    } catch (const RefTooBig&) {
    }
  }
  ref.unlimited();
}

// The detector's calls as they were made: the state, and the budget it was given.
struct DetectorCall {
  GameState state;
  std::uint64_t nodes = 0;
  std::size_t stored = 0;
  friend bool operator==(const DetectorCall& a, const DetectorCall& b) {
    return a.nodes == b.nodes && a.stored == b.stored && a.state == b.state;
  }
};
std::vector<DetectorCall>* g_detector_log = nullptr;
MateResult logging_detector(const GameState& s, Detector d, const SearchBudget& b) {
  g_detector_log->push_back({s, b.max_nodes, b.max_stored});
  return detect_mate(s, d, b);
}

// One number of what a search returned and counted: the result, the turn, the line, the flags and every
// counter but the turn finder's own.
void feed_outcome(fractal_test::Fnv& h, const SearchOutcome& out, bool even) {
  const auto text = [&h](const std::string& t) {
    h.feed(static_cast<long long>(t.size()));
    for (const char c : t) h.feed(c);
  };
  h.feed(out.result.value);
  h.feed(static_cast<int>(out.result.bound));
  h.feed(out.result.proven ? 1 : 0);
  h.feed(static_cast<int>(out.turn_from));
  h.feed(out.stopped ? 1 : 0);
  h.feed(out.depth);
  text(out.turn ? text_of(*out.turn, even) : std::string("none"));
  text(line_text(out.line, even));
  for (const auto& [name, v] : fractal::named_counters(out.counters)) {
    if (!std::string(name).starts_with("finder_")) h.feed(static_cast<long long>(v));
  }
}

// The searches whose nodes ask the detector, over every fifth position and both nets: `kind` 0, the plain
// search with its generators at one node; 1, the detector at one node too; 2, the same with two retries at
// the root; 3 and 4, every default of the driver but a small table and cache, at the budgets of 0 and 1.
SearchOptions starved_kind(int kind) {
  SearchOptions o;
  if (kind < 3) {
    o = small_options(true);
  } else {
    o.table_entries = 4096;
    o.eval_cache = 256;
  }
  o.generator_nodes = 1;
  if (kind != 0 && kind != 3) o.detector_nodes = 1;
  if (kind == 2) o.root_detector_retries = 2;
  return o;
}

struct StarvedPin {
  std::uint64_t hash = 0;
  std::uint64_t nodes = 0;
  std::uint64_t detector_calls = 0;
};

StarvedPin starved_pin(int kind, const std::function<void(SearchOptions&)>& change, const std::function<void(const SearchOutcome&)>& look) {
  fractal_test::Fnv h;
  StarvedPin pin;
  for (std::size_t i = 0; i < positions().size(); i += 5) {
    const GameState& s = positions()[i].state;
    for (int net = 0; net < 2; ++net) {
      SearchOptions o = starved_kind(kind);
      if (change) change(o);
      const SearchOutcome out = run_search(net_of(net), s, 3, o).out;
      feed_outcome(h, out, s.multiverse().even());
      pin.nodes += out.counters.nodes;
      pin.detector_calls += out.counters.detector_calls;
      if (look) look(out);
    }
  }
  pin.hash = h.h;
  return pin;
}

}  // namespace

TEST(search_finder_off_counts_nothing_and_is_the_search_before_it) {
  // The searches that ask the detector, against what the search returned and counted BEFORE the turn finder
  // was written: recorded on 31 December 2026 from commit 5a776b6 by this case's own functions (every
  // counter that commit has). Case 9's pins hold the searches that ask none.
  const StarvedPin want[] = {
      {9352025899508393366ull, 150, 52},  {14608779918427530376ull, 106, 122}, {7985030030265658630ull, 76, 68},
      {15252696729733084481ull, 453, 64}, {13113453137358791851ull, 315, 147},
  };
  CHECK(SearchOptions{}.turn_finder == TurnFinderUse::Off);
  CHECK(SearchOptions::plain().turn_finder == TurnFinderUse::Off);
  CHECK_EQ(SearchOptions{}.quiescence_generator_nodes, std::uint64_t{0});
  const auto nothing = [](const SearchOutcome& out) { CHECK_EQ(finder_total(out.counters), std::uint64_t{0}); };
  for (int kind = 0; kind < 5; ++kind) {
    const StarvedPin got = starved_pin(kind, {}, nothing);
    std::printf("  starved searches %d: hash %llu, nodes %llu, detector calls %llu\n", kind, static_cast<unsigned long long>(got.hash),
                static_cast<unsigned long long>(got.nodes), static_cast<unsigned long long>(got.detector_calls));
    CHECK_EQ(got.hash, want[kind].hash);
    CHECK_EQ(got.nodes, want[kind].nodes);
    CHECK_EQ(got.detector_calls, want[kind].detector_calls);
    CHECK(got.detector_calls > 0);
    // Off, the finder's budget and its limit are never read.
    if (kind == 1) {
      CHECK_EQ(starved_pin(kind, [](SearchOptions& o) { o.turn_finder_nodes = 1; }, nothing).hash, want[kind].hash);
      for (const std::uint64_t limit : {std::uint64_t{0}, std::uint64_t{1}}) {
        CHECK_EQ(starved_pin(kind, [limit](SearchOptions& o) { o.turn_finder_conflicts = limit; }, nothing).hash, want[kind].hash);
      }
    }
  }
  // After the detector, the finder is not asked where the detector answers (kinds 0 and 3, the detector's
  // own budget): the same searches, and nothing counted.
  for (const int kind : {0, 3}) {
    const auto after = [](SearchOptions& o) { o.turn_finder = TurnFinderUse::AfterDetector; };
    CHECK_EQ(starved_pin(kind, after, nothing).hash, want[kind].hash);
  }
  // And where no detector is asked, no finder is, whatever its use.
  for (const TurnFinderUse use : kBothUses) {
    SearchOptions o = small_options(true);
    const SearchOutcome off = run_search(net1(), start_of("Small"), 3, o).out;
    o.turn_finder = use;
    CHECK(same(off, run_search(net1(), start_of("Small"), 3, o).out));
  }
  CHECK_EQ(std::string(fractal::turn_finder_use_name(TurnFinderUse::Off)), std::string("off"));
  CHECK_EQ(std::string(fractal::turn_finder_use_name(TurnFinderUse::AfterDetector)), std::string("after"));
  CHECK_EQ(std::string(fractal::turn_finder_use_name(TurnFinderUse::BeforeDetector)), std::string("before"));
}

TEST(search_finder_gives_a_starved_node_a_turn_and_a_lower_bound_at_most) {
  // Every generator at one node and every detector at one: the root, and every node below it, has only the
  // finder's turn. Off, the root asks its detector again and again, and each node below it falls back on its
  // evaluation.
  std::size_t searches = 0;
  std::size_t claims = 0;
  std::size_t off_again = 0;
  std::size_t off_fallbacks = 0;
  FinderNodes tally[2];
  for (const Pos& p : positions()) {
    if (!stops_before_a_turn(p.state)) continue;
    if (detect_mate(p.state, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict != Outcome::Ongoing) continue;
    const int depth = depths_of(p).back();
    for (int net = 0; net < 2; ++net) {
      SearchOptions o = starved(small_options(true));
      const Run off = run_search(net_of(net), p.state, depth, o);
      off_again += off.out.counters.detector_calls > 1 ? 1 : 0;
      for (const NodeLog& n : off.nodes) off_fallbacks += n.rep.ply > 0 && n.rep.unproven_evaluation ? 1 : 0;
      for (const TurnFinderUse use : kBothUses) {
        o.turn_finder = use;
        std::vector<DetectorCall> log;
        g_detector_log = &log;
        SearchSeams seams;
        seams.detect_mate = &logging_detector;
        const Run run = run_search(net_of(net), p.state, depth, o, seams);
        g_detector_log = nullptr;
        const std::string where =
            p.name + ", " + net_name(net) + ", depth " + std::to_string(depth) + ", " + fractal::turn_finder_use_name(use);
        ++searches;
        FinderNodes& t = tally[use == TurnFinderUse::BeforeDetector ? 1 : 0];
        check_finder_nodes(run, net, o, where, t);
        claims += check_nodes(run.nodes, net, where);
        check_spending(run, where);
        // The root's own calls of the detector: none before it, one after it, never one more.
        const auto at_root = std::count_if(log.begin(), log.end(), [&](const DetectorCall& c) { return c.state == p.state; });
        CHECK_EQ(at_root, use == TurnFinderUse::BeforeDetector ? 0 : 1);
        const NodeReport& root = run.nodes.back().rep;
        REQUIRE(root.ply == 0);
        CHECK(root.finder_turn);
        CHECK(run.out.turn_from == fractal::RootTurn::Witness);
        if (!run.out.turn || !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
        if (run.out.turn && !root.turns.empty()) CHECK(*run.out.turn == root.turns.front());
        CHECK(run.out.result.bound == Bound::Lower || run.out.result.bound == Bound::None);
        CHECK(!fractal::proves_loss(run.out.result));
        CHECK(!run.out.stopped);
        for (const NodeLog& n : run.nodes) {
          if (n.rep.unproven_evaluation) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": the fallback evaluation, though the finder answers");
          }
        }
      }
    }
  }
  // Told to stop, or at its node limit, before a node below the root is entered: the root's one turn is not
  // searched, and the search still ends with it, claiming nothing (5.4: the root must return a legal turn).
  for (const TurnFinderUse use : kBothUses) {
    for (const bool told : {false, true}) {
      SearchOptions o = starved(small_options(true));
      o.turn_finder = use;
      if (!told) o.node_limit = 1;
      SearchSeams seams;
      seams.should_stop = [told]() { return told; };
      const SearchOutcome out = run_search(boot(), start_of("Small"), 2, o, seams).out;
      CHECK(out.stopped);
      CHECK_EQ(out.counters.nodes, std::uint64_t{1});
      CHECK_EQ(out.counters.finder_root_turns, std::uint64_t{1});
      CHECK(out.turn_from == fractal::RootTurn::Witness);
      CHECK(out.turn.has_value() && replayed(start_of("Small"), *out.turn).has_value());
      CHECK(out.result.bound == Bound::None && !out.result.proven);
    }
  }
  std::printf(
      "  finder: %zu starved searches; its turn searched at %zu and %zu roots, %zu and %zu nodes below (after, before the detector); %zu "
      "proven claims held to the reference; off, %zu roots asked their detector again and %zu nodes fell back\n",
      searches, tally[0].root_turns, tally[1].root_turns, tally[0].inner_turns, tally[1].inner_turns, claims, off_again, off_fallbacks);
  for (const FinderNodes& t : tally) {
    CHECK(t.root_turns > 20);
    CHECK(t.inner_turns > 20);
    CHECK_EQ(t.unanswered, std::size_t{0});
  }
  CHECK(claims > 0);
  CHECK(off_again > 20);
  CHECK(off_fallbacks > 20);
}

TEST(search_finder_at_the_inner_nodes_alone_when_their_generators_fail) {
  // The root's generator runs to its end; every child of it that has a legal turn has its generator throw
  // and its detector stop (unproven_at). Off, those children are evaluations; with the finder each searches
  // one turn and returns a lower bound at most. That bounds the root's turns from above, so the root may
  // claim an upper bound; it may claim a value from below only for a mate it proved.
  std::size_t inner = 0;
  std::size_t taken = 0;
  for (const Pos& p : positions()) {
    // The positions whose tree of depth 2 the reference holds, every sixth of them.
    if (depths_of(p).back() < 2 || successors_with_a_turn(p.state).empty() || taken++ % 6 != 0) continue;
    const auto children = std::make_shared<const std::vector<GameState>>(successors_with_a_turn(p.state));
    for (int net = 0; net < 2; ++net) {
      for (const TurnFinderUse use : kBothUses) {
        SearchOptions o = small_options(false);
        o.turn_finder = use;
        const Run run = run_search(net_of(net), p.state, 2, o, unproven_at(children));
        const std::string where = p.name + ", " + net_name(net) + ", " + fractal::turn_finder_use_name(use);
        FinderNodes tally;
        check_finder_nodes(run, net, o, where, tally);
        check_nodes(run.nodes, net, where);
        inner += tally.inner_turns;
        CHECK_EQ(tally.inner_turns, children->size());
        CHECK_EQ(tally.root_turns, std::size_t{0});
        CHECK_EQ(run.out.counters.finder_root_turns, std::uint64_t{0});
        CHECK_EQ(run.out.counters.detector_calls,
                 use == TurnFinderUse::BeforeDetector ? std::uint64_t{0} : std::uint64_t{children->size()});
        CHECK_EQ(run.out.counters.unproven_evaluations, std::uint64_t{0});
        for (const NodeLog& n : run.nodes) {
          if (n.rep.ply == 1 && n.rep.finder_turn) CHECK(n.rep.end == NodeEnd::Failed);
        }
        const SearchResult& r = run.out.result;
        CHECK(!r.proven || r.bound == Bound::Upper || fractal::proves_win(r));
      }
    }
  }
  std::printf("  finder: %zu inner nodes whose generators threw, each given a turn\n", inner);
}

TEST(search_finder_at_q_nodes_in_check) {
  // The root's generator is whole; every q-node's stops at one node (quiescence_generator_nodes) and every
  // detector at one. A q-node in check needs a turn and has the finder's; one not in check never asks.
  QClaims claims;
  std::size_t off_fallbacks = 0;
  std::size_t searches = 0;
  FinderNodes tally[2];
  std::vector<Pos> cases = {{"mate in one", mate_in_one()},
                            {"mate in one beside optional boards", mate_in_one_beside_optional_boards()},
                            {"an optional board for each side", optional_for_both()},
                            {"Standard after e4 d5", fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}})}};
  for (std::size_t i = 0; i < positions().size(); i += 4) cases.push_back(positions()[i]);
  for (const Pos& p : cases) {
    for (int net = 0; net < 2; ++net) {
      SearchOptions o = small_quiescence();
      o.quiescence_generator_nodes = 1;
      o.detector_nodes = 1;
      const Run off = run_search(net_of(net), p.state, 1, o);
      for (const NodeLog& n : off.nodes) off_fallbacks += n.rep.q > 0 && n.rep.unproven_evaluation ? 1 : 0;
      for (const TurnFinderUse use : kBothUses) {
        // And with every generator at one node, the root's too.
        for (const std::uint64_t nodes : {o.generator_nodes, std::uint64_t{1}}) {
          SearchOptions with = o;
          with.turn_finder = use;
          with.generator_nodes = nodes;
          const Run run = run_search(net_of(net), p.state, 1, with);
          const std::string where =
              p.name + ", " + net_name(net) + ", generators at " + std::to_string(nodes) + ", " + fractal::turn_finder_use_name(use);
          ++searches;
          check_finder_nodes(run, net, with, where, tally[use == TurnFinderUse::BeforeDetector ? 1 : 0]);
          check_q_claims(run, net, where, claims);
          for (const NodeLog& n : run.nodes) {
            if (n.rep.unproven_evaluation) {
              t5d_test::record_failure(__FILE__, __LINE__, where + ": the fallback evaluation, though the finder answers");
            }
            if (n.rep.finder_turn && n.rep.q > 0) CHECK_EQ(n.rep.in_check, 1);
          }
        }
      }
    }
  }
  drop_qreferences();
  std::printf(
      "  finder: %zu searches with starved q-nodes; its turn searched at %zu and %zu q-nodes in check (after, before the detector), %zu "
      "and %zu proven mated; %zu proven claims held, %zu of them from the finder's turn; off, %zu fell back on their evaluation\n",
      searches, tally[0].q_turns, tally[1].q_turns, tally[0].proofs, tally[1].proofs, claims.held, claims.of_turns, off_fallbacks);
  for (const FinderNodes& t : tally) {
    CHECK(t.q_turns > 20);
    CHECK(t.root_turns > 0);
    CHECK(t.proofs > 0);
    CHECK_EQ(t.unanswered, std::size_t{0});
  }
  CHECK(claims.of_turns > 20);
  CHECK(off_fallbacks > 20);
}

TEST(search_finder_unanswered_leaves_the_detector_as_with_it_off) {
  // Two mandatory boards or more, no turn of one move, no clause search (steps 2 and 4 left out: a limit of 0) and the
  // finder's own generator at one node: it answers nothing. The search is then the one with it off: the same
  // detector calls on the same states under the same budgets, doubled at the root as often, the same polls of the
  // stop predicate, the same everything but the finder's counters.
  const std::vector<Pos> cases = {{"held by a bishop", two_mandatory_boards(Held::ByABishop)},
                                  {"mated on one of two", two_mandatory_boards(Held::Mated)},
                                  {"stalemated on one of two", two_mandatory_boards(Held::Stalemated)},
                                  {"three mandatory boards", wide_position(3, 1, 101)}};
  std::size_t compared = 0;
  std::size_t again = 0;
  std::size_t no_turn = 0;
  for (const Pos& p : cases) {
    REQUIRE(stops_before_a_turn(p.state));
    for (const int retries : {0, 2, fractal::kMaxRootDetectorRetries}) {
      for (const std::optional<std::uint64_t> stop_after : {std::optional<std::uint64_t>(), std::optional<std::uint64_t>(2)}) {
        const auto run_with = [&](TurnFinderUse use, std::vector<DetectorCall>& log, std::uint64_t& polls) {
          SearchOptions o = starved(small_options(true));
          o.root_detector_retries = retries;
          o.turn_finder = use;
          o.turn_finder_conflicts = kNoClauses;
          o.turn_finder_nodes = 1;
          SearchSeams seams;
          seams.detect_mate = &logging_detector;
          seams.should_stop = [&polls, stop_after]() { return ++polls > stop_after.value_or(~std::uint64_t{0} - 1); };
          g_detector_log = &log;
          Run run = run_search(boot(), p.state, 1, o, seams);
          g_detector_log = nullptr;
          return run;
        };
        std::vector<DetectorCall> want_log;
        std::uint64_t want_polls = 0;
        const Run want = run_with(TurnFinderUse::Off, want_log, want_polls);
        if (want_log.size() > 2) ++again;
        if (!want.out.turn) ++no_turn;
        for (const TurnFinderUse use : kBothUses) {
          std::vector<DetectorCall> log;
          std::uint64_t polls = 0;
          const Run got = run_with(use, log, polls);
          const std::string where = p.name + ", " + std::to_string(retries) + " retries, " + fractal::turn_finder_use_name(use) +
                                    (stop_after ? ", told to stop" : "");
          const NodeReport& root = got.nodes.back().rep;
          CHECK(root.ply == 0 && root.finder && root.detector && !root.finder_turn);
          // Asked once, however often the detector was asked again.
          CHECK_EQ(got.out.counters.finder_calls, std::uint64_t{1});
          CHECK_EQ(got.out.counters.finder_unanswered, std::uint64_t{1});
          CHECK(got.out.counters.finder_nodes_spent > 0 && got.out.counters.finder_nodes_spent <= 1 + count_moves(p.state));
          if (!(log == want_log)) {
            t5d_test::record_failure(
                __FILE__, __LINE__,
                where + ": other detector calls: " + std::to_string(log.size()) + " for " + std::to_string(want_log.size()));
          }
          CHECK_EQ(polls, want_polls);
          SearchOutcome stripped = got.out;
          stripped.counters = without_finder(stripped.counters);
          if (!same(stripped, want.out)) t5d_test::record_failure(__FILE__, __LINE__, where + ": another search than with it off");
          ++compared;
        }
      }
    }
  }
  CHECK(again > 4);
  CHECK(no_turn > 4);
  // Its budget is turn_finder_nodes on top of the move count: the least under which find_turn answers is
  // enough for the search's finder, and one node less is not.
  const GameState& s = cases.front().state;
  const std::uint64_t moves = count_moves(s);
  MoveList scratch;
  std::uint64_t least = moves + 1;
  while (!find_turn(s, nullptr, SearchBudget::nodes(least), scratch, kNoClauses).turn) ++least;
  REQUIRE(least > moves + 1);
  for (const std::uint64_t less : {std::uint64_t{0}, std::uint64_t{1}}) {
    SearchOptions o = starved(small_options(true));
    o.turn_finder = TurnFinderUse::BeforeDetector;
    o.turn_finder_conflicts = kNoClauses;
    o.turn_finder_nodes = least - moves - less;
    const Run run = run_search(boot(), s, 1, o);
    CHECK_EQ(run.out.counters.finder_generator, std::uint64_t{1 - less});
    CHECK_EQ(run.out.counters.finder_unanswered, less);
    CHECK_EQ(run.out.counters.finder_stopped_by_memory, std::uint64_t{0});  // its nodes, not the ceiling
    CHECK_EQ(run.out.counters.finder_root_turns, std::uint64_t{1 - less});
    CHECK_EQ(run.out.counters.detector_calls == 0, less == 0);
  }
  // The memory ceiling is the finder's too: under one that binds, a finder with nodes to spare proves nothing.
  for (const std::size_t ceiling : {std::size_t{0}, std::size_t{1}}) {
    SearchOptions o = starved(small_options(true));
    o.turn_finder = TurnFinderUse::BeforeDetector;
    SearchSeams seams;
    seams.memory_ceiling = ceiling;
    const Run run = run_search(boot(), cases[1].state, 1, o, seams);
    CHECK_EQ(run.out.counters.finder_unanswered, std::uint64_t{ceiling});
    CHECK_EQ(run.out.counters.finder_stopped_by_memory, std::uint64_t{ceiling});
    CHECK_EQ(run.out.counters.finder_proofs, std::uint64_t{1 - ceiling});
  }
  // After the detector, whatever stopped it: the finder is asked too when it was its positions held or the memory
  // ceiling and not its nodes.
  for (const std::size_t ceiling : {std::size_t{0}, std::size_t{1}}) {
    SearchOptions o = small_options(true);
    o.generator_nodes = 1;
    if (ceiling == 0) o.detector_stored = 0;
    o.turn_finder = TurnFinderUse::AfterDetector;
    SearchSeams seams;
    seams.memory_ceiling = ceiling;
    const Run run = run_search(boot(), start_of("Small"), 1, o, seams);
    const NodeReport& root = run.nodes.back().rep;
    CHECK(root.detector_stop == (ceiling == 0 ? fractal::BudgetStop::Positions : fractal::BudgetStop::Memory));
    CHECK(root.finder_turn);
    CHECK_EQ(run.out.counters.detector_calls, std::uint64_t{1});
  }
  std::printf(
      "  finder unanswered: %zu searches equal to the ones with it off, detector call by detector call (%zu of those asked again, %zu "
      "found no turn); a position answered at %llu nodes, its %llu moves among them, and not at one less\n",
      compared, again, no_turn, static_cast<unsigned long long>(least), static_cast<unsigned long long>(moves));
}

TEST(search_finder_a_proof_of_no_turn_is_a_verdict_through_in_check) {
  std::size_t verdicts = 0;
  const auto proof_at = [&](const GameState& root, int depth, const GameState& at, const SearchOptions& options, SearchSeams seams,
                            fractal::Value want, const std::string& where) {
    const Run run = run_search(boot(), root, depth, options, seams);
    const NodeReport* r = nullptr;
    for (const NodeLog& n : run.nodes) {
      if (n.state == at) r = &n.rep;
    }
    REQUIRE(r != nullptr);
    const auto fail = [&](const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what); };
    if (!r->finder || !r->verdict || r->finder_turn || r->searched != 0) fail("no verdict of the finder's");
    if (r->detector != (options.turn_finder == TurnFinderUse::AfterDetector)) fail("the detector asked otherwise than the use says");
    if (!(r->result == SearchResult{want, Bound::Exact, true})) {
      fail("the verdict is " + std::to_string(r->result.value) + " " + fractal::bound_name(r->result.bound));
    }
    if (!r->stored || r->stored->depth != fractal::kMaxPly || r->stored->moves_held != 0 || !r->stored->proven) {
      fail("no verdict's entry stored");
    }
    CHECK_EQ(run.out.counters.finder_proofs, std::uint64_t{1});
    CHECK_EQ(run.out.counters.finder_calls, std::uint64_t{1});
    CHECK_EQ(run.out.counters.detector_proofs, std::uint64_t{0});
    CHECK_EQ(run.out.counters.detector_calls, options.turn_finder == TurnFinderUse::AfterDetector ? std::uint64_t{1} : std::uint64_t{0});
    CHECK_EQ(run.out.counters.unproven_evaluations, std::uint64_t{0});
    ++verdicts;
    return run;
  };
  struct Case {
    const char* name;
    GameState state;
    bool checked;
  };
  const Case cases[] = {
      {"checkmate on one board", fractal_test::hand_built_checkmate(), true},
      {"stalemate on one board", fractal_test::hand_built_stalemate(), false},
      {"checkmate on one of two mandatory boards", two_mandatory_boards(Held::Mated), true},
      {"stalemate on one of two mandatory boards", two_mandatory_boards(Held::Stalemated), false},
  };
  for (const TurnFinderUse use : kBothUses) {
    SearchOptions o = starved(small_options(true));
    o.turn_finder = use;
    o.table_entries = 1024;
    const std::string how = std::string(", ") + fractal::turn_finder_use_name(use);
    // At the root, the generator and the detector stopped by their budgets.
    for (const Case& k : cases) {
      REQUIRE(stops_before_a_turn(k.state));
      const fractal::Value want = k.checked ? fractal::mated_at(0) : 0;
      const Run run = proof_at(k.state, 2, k.state, o, {}, want, k.name + how);
      CHECK_EQ(run.out.result.value, want);
      CHECK(!run.out.turn.has_value());
      CHECK(run.out.turn_from == fractal::RootTurn::None);
      CHECK_EQ(run.out.counters.checks_asked, std::uint64_t{1});
      CHECK_EQ(run.out.counters.mates, std::uint64_t{k.checked ? 1u : 0u});
      CHECK_EQ(run.out.counters.stalemates, std::uint64_t{k.checked ? 0u : 1u});
      // The check status is in_check's alone: its answer turned round turns the verdict round.
      SearchSeams turned;
      turned.in_check = k.checked ? &never_in_check : &always_in_check;
      g_checks_asked = 0;
      (void)proof_at(k.state, 2, k.state, o, turned, k.checked ? 0 : fractal::mated_at(0), k.name + how + ", in_check turned round");
      CHECK_EQ(g_checks_asked, std::size_t{1});
    }
    // Below the root and at a q-node: the mate in one, its mated successor's generator throwing and every
    // detector stopped. The root proves the win from the finder's proof.
    const GameState root = mate_in_one();
    GameState mated = root;
    fractal_test::play_on(mated, 0, "b1", "b7");
    mated.submit();
    const auto at = std::make_shared<const std::vector<GameState>>(std::vector<GameState>{mated});
    SearchOptions inner = small_options(true);
    inner.turn_finder = use;
    inner.table_entries = 1024;
    const Run below = proof_at(root, 2, mated, inner, unproven_at(at), fractal::mated_at(1), "a mated inner node" + how);
    CHECK(below.out.result == (SearchResult{fractal::mating_at(1), Bound::Exact, true}));
    SearchOptions q = small_quiescence();
    q.turn_finder = use;
    q.table_entries = 1024;
    const Run horizon = proof_at(root, 1, mated, q, unproven_at(at), fractal::mated_at(1), "a mated q-node" + how);
    CHECK(fractal::proves_win(horizon.out.result));
    CHECK_EQ(horizon.out.result.value, fractal::mating_at(1));
  }
  // A stalemated inner node: White's king c6 and queen d6, Black's king a8; after Qd6-c7 it is
  // hand_built_stalemate's board.
  const GameState root = fractal_test::single_line(
      2, {board_of({{"c6", pc(PieceKind::King, W)}, {"d6", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}})});
  GameState stale = root;
  fractal_test::play_on(stale, 0, "d6", "c7");
  stale.submit();
  REQUIRE(detect_mate(stale, Detector::Hypercuboid, SearchBudget::nodes(100000)).verdict == Outcome::Stalemate);
  for (const TurnFinderUse use : kBothUses) {
    SearchOptions o = small_options(true);
    o.turn_finder = use;
    o.table_entries = 1024;
    const auto at = std::make_shared<const std::vector<GameState>>(std::vector<GameState>{stale});
    (void)proof_at(root, 2, stale, o, unproven_at(at), 0, std::string("a stalemated inner node, ") + fractal::turn_finder_use_name(use));
  }
  std::printf("  finder: %zu proofs of no turn read as verdicts, mated and stalemate, at the root, below it and at a q-node\n", verdicts);
  CHECK_EQ(verdicts, std::size_t{2 * (8 + 2) + 2});
}

namespace {

// A detector that answers nothing, and after it an allocation made to fail: with the finder asked after the
// detector, one of the finder's.
long long g_fail_after = 0;
MateResult detector_then_a_failure(const GameState& s, Detector d, const SearchBudget&) {
  const MateResult r = detect_mate(s, d, SearchBudget::nodes(1));
  fractal_test::t_allocations_left = g_fail_after;
  return r;
}

}  // namespace

TEST(search_finder_a_step_that_throws_is_counted_and_proves_nothing) {
  // A root whose generator and detector stop, and an allocation of the finder's that fails (the case of 11, through
  // the search). Its clause search's: the finder's generator answers, a turn or a proof, and is counted; where that
  // stops, its new timelines answer, as they do where it is the generator that throws. The last step asked: nothing is
  // answered, and the root is as unproven as with the finder off.
  if (!fractal_test::kAllocationsCanFail) {
    std::printf("  a sanitised build: no allocation made to fail\n");
    return;
  }
  enum class Root { Held, Mated, Made };
  for (const Root root : {Root::Held, Root::Mated, Root::Made}) {
    const bool mated = root == Root::Mated;
    const GameState s = root == Root::Made ? only_new_timelines(2, Woken::Blacks) : two_mandatory_boards(mated ? Held::Mated : Held::ByABishop);
    const char* const name = root == Root::Made ? "two new timelines" : mated ? "mated" : "held by a bishop";
    REQUIRE(stops_before_a_turn(s));
    SearchOptions o = starved(small_options(true));
    o.root_detector_retries = 0;
    o.turn_finder = TurnFinderUse::AfterDetector;
    if (root == Root::Made) {
      o.turn_finder_nodes = 1;  // the finder's generator then has its move count and one node more, too few for a turn here
    }
    SearchSeams seams;
    seams.detect_mate = detector_then_a_failure;
    std::size_t passed_over = 0;
    std::size_t nothing = 0;
    // Every seventh allocation, from the first that no step 1 makes to the first that the finder has done without.
    for (g_fail_after = 0;; g_fail_after += 7) {
      REQUIRE(g_fail_after < 200000);
      SearchOutcome out;
      try {
        const fractal_test::FailingAllocation none(-1);  // disarms what is left when the search ends
        out = run_search(boot(), s, 1, o, seams).out;
      } catch (const std::bad_alloc&) {
        if (passed_over + nothing > 0) break;  // the search's own, past the finder
        continue;
      }
      const fractal::SearchCounters& c = out.counters;
      if (c.finder_failed == 0) break;  // no allocation left to fail
      const std::string where = std::string(name) + ", allocation " + std::to_string(g_fail_after);
      const auto fail = [&](const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what); };
      CHECK_EQ(c.finder_failed, std::uint64_t{1});
      CHECK_EQ(c.finder_calls, std::uint64_t{1});
      CHECK_EQ(c.finder_clauses, std::uint64_t{0});
      if (c.finder_unanswered == 1) {
        ++nothing;
        if (out.turn || out.result.proven || out.result.bound != Bound::None || c.mates + c.stalemates != 0) {
          fail("a claim after the last step threw");
        }
      } else if (mated) {
        ++passed_over;
        if (c.finder_proofs != 1 || c.mates != 1 || !out.result.proven || out.result.bound != Bound::Exact) fail("no proof by step 3");
      } else {
        ++passed_over;
        if ((root == Root::Made ? c.finder_timelines : c.finder_generator) != 1 || !out.turn || !replayed(s, *out.turn)) {
          fail(root == Root::Made ? "no legal turn by step 4" : "no legal turn by step 3");
        }
        if (out.result.bound != Bound::Lower && out.result.bound != Bound::None) fail("a claim from one turn");
      }
    }
    std::printf("  %s: a step that threw passed over for one that answers %zu times, and nothing answered %zu times\n", name, passed_over,
                nothing);
    CHECK(passed_over > 0);
    CHECK_EQ(nothing > 0, root != Root::Held);  // held by a bishop, step 2 answers and no later step is asked
  }
}

TEST(search_finder_in_the_whole_driver_is_deterministic_and_its_root_turn_is_replayed) {
  // Every default of the driver (deepening, the table, the heuristics, quiescence) with starved generators
  // and detectors: the first iteration's root searches the finder's turn, and each later one replays it as
  // its hint, so that the finder is asked for it once. Twice the same, on a search object that ran before.
  std::size_t searches = 0;
  std::size_t replayed_roots = 0;
  for (std::size_t i = 0; i < positions().size(); i += 7) {
    const Pos& p = positions()[i];
    if (!stops_before_a_turn(p.state)) continue;
    if (detect_mate(p.state, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict != Outcome::Ongoing) continue;
    for (const TurnFinderUse use : kBothUses) {
      SearchOptions o = starved_kind(4);
      o.turn_finder = use;
      const std::string where = p.name + ", " + fractal::turn_finder_use_name(use);
      const Run first = run_search(net1(), p.state, 3, o);
      Search again(net1(), o);
      (void)again.run(p.state, 2);
      again.clear();
      if (!same(first.out, again.run(p.state, 3))) t5d_test::record_failure(__FILE__, __LINE__, where + ": not the same twice");
      ++searches;
      CHECK_EQ(first.out.counters.finder_root_turns, std::uint64_t{1});
      CHECK_EQ(first.out.depth, 3);
      if (!first.out.turn || !replayed(p.state, *first.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
      CHECK(first.out.result.bound != Bound::Exact && first.out.result.bound != Bound::Upper);
      CHECK(!fractal::proves_loss(first.out.result));
      std::optional<std::vector<Move>> found;
      for (const NodeLog& n : first.nodes) {
        if (n.rep.ply != 0) continue;
        if (n.rep.finder_turn) found = n.rep.turns.front();
        if (n.rep.hint != fractal::HintUse::Replayed) continue;
        ++replayed_roots;
        CHECK(!n.rep.finder && !n.rep.detector);
        CHECK(found == std::optional<std::vector<Move>>(n.rep.hint_moves));
      }
    }
  }
  // Its moves are tried by the scores the node's generator has, killers and history among them, and no
  // killer hit is counted for them: where Black's generators throw before they score one option (at every
  // other position), a node counts none, whatever the killers its siblings left.
  std::size_t unscored = 0;
  std::uint64_t hits = 0;
  for (const std::uint64_t seed : {std::uint64_t{103}, std::uint64_t{104}}) {
    SearchOptions o = starved_kind(3);
    o.generator_nodes = SearchOptions{}.generator_nodes;
    o.node_limit = 6000;
    o.turn_finder = TurnFinderUse::BeforeDetector;
    SearchSeams seams;
    seams.on_generator = [](fractal::GeneratorPoint point, std::uint64_t, const GameState& s) {
      if (point == fractal::GeneratorPoint::Scoring && s.to_move() == B && s.zobrist() % 2 == 0) {
        throw std::runtime_error("test: the generator throws before it scores");
      }
    };
    const Run run = run_search(net1(), wide_position(3, 0, seed), 2, o, seams);
    hits += run.out.counters.killer_hits;
    for (const NodeLog& n : run.nodes) {
      if (!n.rep.finder) continue;
      ++unscored;
      CHECK_EQ(n.rep.killer_hits, std::uint64_t{0});
      CHECK(n.rep.finder_turn);
    }
  }
  CHECK(unscored > 20);
  CHECK(hits > 0);
  // And that order is the one it tries them in: on one board, where a turn is one move, the turn of each such node
  // is the one the search's killers and history put first as it was asked.
  std::size_t ordered = 0;
  std::size_t told[2] = {0, 0};  // by killers alone, and by both
  for (const bool history : {false, true}) {
    SearchOptions o = small_options(true);
    o.history = history;
    o.killers = true;
    o.detector_nodes = 1;
    o.node_limit = 6000;
    o.turn_finder = TurnFinderUse::AfterDetector;
    const fractal::OrderingValues ov = fractal::ordering_values(net1());
    OrderWatch watch;
    SearchSeams seams;
    seams.detect_mate = &order_watching_detector;
    seams.should_stop = [&watch]() {
      ++watch.open;
      return false;
    };
    seams.on_generator = [](fractal::GeneratorPoint point, std::uint64_t, const GameState& s) {
      if (point == fractal::GeneratorPoint::Scoring && s.to_move() == B && s.zobrist() % 2 == 0) {
        throw std::runtime_error("test: the generator throws before it scores");
      }
    };
    seams.on_node = [&](const NodeReport& r) {
      if (r.finder_turn && r.q < 0) {
        const auto want = watch.at.find(r.ply);
        if (want == watch.at.end() || !(want->second.state == *r.state)) {
          t5d_test::record_failure(__FILE__, __LINE__, "the order's watch lost the ply " + std::to_string(r.ply));
        } else {
          ++ordered;
          if (want->second.told) ++told[history ? 1 : 0];
          if (!r.turns.empty() && !(want->second.turn == std::optional<std::vector<Move>>(r.turns.front()))) {
            t5d_test::record_failure(__FILE__, __LINE__,
                                     "ply " + std::to_string(r.ply) + ": not the turn its killers and history put first");
          }
        }
      }
      if (r.ply > 0 && r.end != NodeEnd::Refused) --watch.open;
    };
    Search search(net1(), o, seams);
    watch.search = &search;
    watch.values = &ov;
    g_order_watch = &watch;
    (void)search.run(fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}}), 4);
    g_order_watch = nullptr;
  }
  CHECK(ordered > 20);
  CHECK(told[0] > 5);
  CHECK(told[1] > 5);
  std::printf("  finder in the driver: %zu starved searches of depth 3, the same twice; %zu later roots replayed its turn; no killer hit "
              "counted at %zu nodes whose generators scored nothing; %zu turns in the order of killers, which changed %zu with history "
              "beside them and %zu alone\n",
              searches, replayed_roots, unscored, ordered, told[1], told[0]);
  CHECK(replayed_roots >= 2 * searches);
  CHECK(searches >= 10);
}

// ==== 13. A generator budget for the q-nodes (SearchOptions::quiescence_generator_nodes) ================

TEST(search_quiescence_generator_nodes_zero_is_generator_nodes_node_for_node) {
  std::size_t compared = 0;
  std::size_t nodes = 0;
  std::size_t stopped = 0;
  for (std::size_t i = 0; i < positions().size(); i += 4) {
    const Pos& p = positions()[i];
    for (const std::uint64_t budget : {std::uint64_t{1}, std::uint64_t{9}, SearchOptions{}.generator_nodes}) {
      SearchOptions o = small_quiescence();
      o.generator_nodes = budget;
      const Run zero = run_search(net1(), p.state, 1, o);
      o.quiescence_generator_nodes = budget;
      const Run set = run_search(net1(), p.state, 1, o);
      const std::string where = p.name + ", " + std::to_string(budget) + " nodes";
      ++compared;
      if (!same(zero.out, set.out)) t5d_test::record_failure(__FILE__, __LINE__, where + ": another search");
      REQUIRE_EQ(zero.nodes.size(), set.nodes.size());
      for (std::size_t n = 0; n < zero.nodes.size(); ++n) {
        const NodeReport& a = zero.nodes[n].rep;
        const NodeReport& b = set.nodes[n].rep;
        ++nodes;
        stopped += a.q > 0 && a.end == NodeEnd::Stopped ? 1 : 0;
        if (!(zero.nodes[n].state == set.nodes[n].state) || a.ply != b.ply || a.q != b.q || a.end != b.end || !(a.result == b.result) ||
            a.generator_nodes != b.generator_nodes || a.generator_stop != b.generator_stop || a.yielded != b.yielded ||
            a.detector != b.detector) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": node " + std::to_string(n) + " differs");
          break;
        }
      }
    }
  }
  // With no quiescence there is no q-node to spend it.
  SearchOptions none = small_options(true);
  const SearchOutcome want = run_search(net1(), start_of("Small"), 2, none).out;
  none.quiescence_generator_nodes = 1;
  CHECK(same(want, run_search(net1(), start_of("Small"), 2, none).out));
  std::printf("  q-nodes' budget 0: %zu searches, %zu nodes, equal to the ones that name generator_nodes; %zu q-nodes stopped by it\n",
              compared, nodes, stopped);
  CHECK(stopped > 0);
}

TEST(search_quiescence_generator_nodes_bounds_the_q_nodes_generators_and_no_other) {
  // A small value: the q-nodes' generators stop, in check and not in check, and no node of the main search's
  // does. A small generator_nodes beside a large value: the other way round.
  struct Ends {
    std::size_t main_stopped = 0;
    std::size_t root_built = 0;
    std::size_t inner_built = 0;
    std::size_t q_built = 0;
    std::size_t q_in_check = 0;  // stopped q-nodes in check
    std::size_t q_quiet = 0;     // ... and not in check
  };
  const auto read = [](const Run& run, const SearchOptions& o, Ends& e, const std::string& where) {
    for (const NodeLog& n : run.nodes) {
      const NodeReport& r = n.rep;
      if (r.generator_nodes == 0) continue;
      const bool q = r.q >= 0;
      (q ? e.q_built : r.ply == 0 ? e.root_built : e.inner_built) += 1;
      const std::uint64_t allowed = (q ? o.quiescence_generator_nodes : o.generator_nodes) + count_moves(n.state);
      if (r.generator_nodes > allowed) {
        t5d_test::record_failure(
            __FILE__, __LINE__,
            where + ": a generator of " + std::to_string(r.generator_nodes) + " nodes, allowed " + std::to_string(allowed));
      }
      if (r.end != NodeEnd::Stopped) continue;
      CHECK(r.generator_stop == fractal::BudgetStop::Nodes);
      if (!q) {
        ++e.main_stopped;
      } else {
        ++(r.in_check == 1 ? e.q_in_check : e.q_quiet);
      }
    }
  };
  const std::uint64_t whole = SearchOptions{}.generator_nodes;
  Ends small;
  Ends large;
  std::vector<Pos> cases = {{"mate in one", mate_in_one()},
                            {"an optional board for each side", optional_for_both()},
                            {"Standard after e4 d5", fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}})}};
  for (std::size_t i = 0; i < positions().size(); i += 6) cases.push_back(positions()[i]);
  for (const Pos& p : cases) {
    const int depth = std::min(2, depths_of(p).back());
    SearchOptions o = small_quiescence();
    o.generator_nodes = whole;
    o.quiescence_generator_nodes = 1;
    const Run s = run_search(net1(), p.state, depth, o);
    read(s, o, small, p.name + ", the q-nodes' at 1");
    check_spending(s, p.name + ", the q-nodes' at 1");
    if (detect_mate(p.state, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict == Outcome::Ongoing) {
      CHECK(s.out.turn_from == fractal::RootTurn::Best);
    }
    o.generator_nodes = 1;
    o.quiescence_generator_nodes = whole;
    const Run l = run_search(net1(), p.state, depth, o);
    read(l, o, large, p.name + ", the q-nodes' whole");
    check_spending(l, p.name + ", the q-nodes' whole");
  }
  std::printf(
      "  q-nodes' budget 1: %zu q-nodes' generators stopped in check and %zu not in check, of %zu; none of %zu roots' and %zu inner "
      "nodes'; "
      "the other way round: %zu of the main search's stopped, none of %zu q-nodes'\n",
      small.q_in_check, small.q_quiet, small.q_built, small.root_built, small.inner_built, large.main_stopped, large.q_built);
  CHECK(small.q_in_check > 0);
  CHECK(small.q_quiet > 0);
  CHECK(small.root_built > 0);
  CHECK(small.inner_built > 0);
  CHECK_EQ(small.main_stopped, std::size_t{0});
  CHECK(large.main_stopped > 0);
  CHECK(large.q_built > 0);
  CHECK_EQ(large.q_in_check + large.q_quiet, std::size_t{0});
}

// ==== 14. The four settings: their ranges and the table's tag ==========================================

TEST(search_finder_options_are_range_checked_and_in_the_tables_tag) {
  using fractal::TranspositionTable;
  SearchOptions o = small_options(true);
  o.turn_finder_nodes = 0;
  CHECK_THROWS_AS(Search(boot(), o), std::invalid_argument);
  o = small_options(true);
  o.turn_finder = static_cast<TurnFinderUse>(3);
  CHECK_THROWS_AS(Search(boot(), o), std::invalid_argument);
  o = small_options(true);
  o.turn_finder = TurnFinderUse::BeforeDetector;
  o.turn_finder_nodes = 1;
  o.quiescence_generator_nodes = ~std::uint64_t{0};
  CHECK_NOTHROW(Search(boot(), o));
  // The largest value of each is a budget without a bound: the move count on top of it does not wrap round.
  {
    SearchOptions most = starved(small_options(true));
    most.turn_finder = TurnFinderUse::BeforeDetector;
    most.turn_finder_nodes = ~std::uint64_t{0};
    most.turn_finder_conflicts = 0;  // its generator asked, and no clause search
    CHECK_EQ(run_search(boot(), two_mandatory_boards(Held::ByABishop), 1, most).out.counters.finder_generator, std::uint64_t{1});
    SearchOptions q = small_quiescence();
    const GameState s = fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}});
    const SearchOutcome whole = run_search(boot(), s, 1, q).out;
    CHECK_EQ(whole.counters.generators_stopped, std::uint64_t{0});
    q.quiescence_generator_nodes = ~std::uint64_t{0};
    CHECK(same(whole, run_search(boot(), s, 1, q).out));
  }
  // The clause search's limit has no value it may not hold: 0 leaves the two steps that ask it out.
  CHECK_EQ(SearchOptions{}.turn_finder_conflicts, kFinderConflicts);
  CHECK_EQ(SearchOptions::plain().turn_finder_conflicts, kFinderConflicts);
  for (const std::uint64_t limit : {std::uint64_t{0}, std::uint64_t{1}, ~std::uint64_t{0}}) {
    o.turn_finder_conflicts = limit;
    CHECK_NOTHROW(Search(boot(), o));
    CHECK_EQ(Search(boot(), o).tag().turn_finder_conflicts, limit);
  }
  // The tag holds each, and a table bound by one search refuses another that differs in any one of them.
  SearchOptions base = small_options(true);
  base.table_entries = 256;
  struct Change {
    const char* name;
    std::function<void(SearchOptions&)> make;
  };
  const Change changes[] = {
      {"after the detector", [](SearchOptions& x) { x.turn_finder = TurnFinderUse::AfterDetector; }},
      {"before the detector", [](SearchOptions& x) { x.turn_finder = TurnFinderUse::BeforeDetector; }},
      {"the finder's nodes", [](SearchOptions& x) { x.turn_finder_nodes += 1; }},
      {"the finder's dead ends", [](SearchOptions& x) { x.turn_finder_conflicts += 1; }},
      {"no clause search", [](SearchOptions& x) { x.turn_finder_conflicts = 0; }},
      {"the q-nodes' nodes", [](SearchOptions& x) { x.quiescence_generator_nodes = 5000; }},
  };
  std::size_t refused = 0;
  for (const Change& c : changes) {
    SearchOptions other = base;
    c.make(other);
    auto table = std::make_shared<TranspositionTable>(256);
    Search first(boot(), base, {}, table);
    CHECK_NOTHROW(Search(boot(), base, {}, table));
    CHECK_THROWS_AS(Search(boot(), other, {}, table), std::invalid_argument);
    CHECK_EQ(int{first.tag().turn_finder}, 0);
    CHECK_EQ(first.tag().turn_finder_nodes, base.turn_finder_nodes);
    CHECK_EQ(first.tag().turn_finder_conflicts, base.turn_finder_conflicts);
    CHECK_EQ(first.tag().quiescence_generator_nodes, std::uint64_t{0});
    // The other way, and the table emptied: free for the other search.
    (void)first.run(start_of("Very Small"), 2);
    REQUIRE(table->occupied() > 0);
    table->clear();
    Search second(boot(), other, {}, table);
    CHECK_EQ(table->occupied(), std::size_t{0});
    CHECK_EQ(int{second.tag().turn_finder}, static_cast<int>(other.turn_finder));
    CHECK_EQ(second.tag().turn_finder_nodes, other.turn_finder_nodes);
    CHECK_EQ(second.tag().turn_finder_conflicts, other.turn_finder_conflicts);
    CHECK_EQ(second.tag().quiescence_generator_nodes, other.quiescence_generator_nodes);
    CHECK_THROWS_AS(Search(boot(), base, {}, table), std::invalid_argument);
    if (!(first.tag() == second.tag())) ++refused;
  }
  CHECK_EQ(refused, std::size_t{6});
  std::printf(
      "  the finder's use, nodes and dead ends and the q-nodes' budget: 2 values refused, 6 changes each refused by the other's table\n");
}

// ==== 15. The clause search alone (turn_clauses.hpp) ====================================================

namespace {

using fractal::ClauseAnswer;
using fractal::find_turn_by_clauses;

// A limit no search under it comes near: twice the finder's own, and some twenty times the most dead ends the cases
// that give it meet.
constexpr std::uint64_t kPlenty = 4000;

// A turn start of a seeded draw whose timelines have HISTORIES, so that a move may make a new timeline from
// the turn start (royal_position's boards of White's colour all stand at the ends of their timelines). An odd
// game, White to move, the present at half-turn 4: timeline 0 there; White's timelines and Black's, as many as
// drawn, the later ones of the side that made more inactive (T10); each with its end in the present, ahead of
// it or, when inactive, behind it too, and up to two boards before that. A new timeline may then move the
// present back and free the mandatory boards, or bring an inactive timeline's board into play and make it
// mandatory (T8, T12). White's kings stand on the boards at the ends, half as often on White's boards before
// them and seldom on Black's; three pawns, kings and rooks of ten have not moved; the colours exchanged for every
// other seed. Whether play could reach one is not asked: the rules read the boards alone.
struct Weave {
  int side = 4;         // the boards' files and ranks
  int whites = 2;       // White's timelines, at most
  int blacks = 4;       // ... and Black's
  int own = 1;          // White's other pieces on a board: 1 to `own` where it has no king, one less where it has
  int enemies = 3;      // Black's pieces on a board, at most
  int kings = 100;      // the boards at the ends that have a white king, of a hundred
  int black_kings = 0;  // ... and a black one
};

GameState woven_position(std::uint64_t seed, const Weave& w, const RuleOptions& rules = {}) {
  t5d_test::Rng rng(seed * 104729 + 17);
  const BoardSize size{w.side, w.side};
  const auto board = [&](bool king, bool black_king) {
    BoardBuilder b(size);
    const auto put = [&](Piece p) {
      for (int tries = 0; tries < 20; ++tries) {
        // The rank first, apart: the order in which a call's arguments are drawn is the compiler's.
        const int rank = p.kind() == PieceKind::Pawn ? 1 + rng.below(w.side - 2) : rng.below(w.side);
        const int s = make_square(rng.below(w.side), rank);
        if (!b.at(s).empty()) continue;
        const bool may_be_unmoved = p.kind() == PieceKind::Pawn || p.kind() == PieceKind::King || p.kind() == PieceKind::Rook;
        b.put(s, Piece(p.kind(), p.colour(), may_be_unmoved && rng.chance(30)));
        return;
      }
    };
    const PieceKind own[] = {PieceKind::Pawn, PieceKind::Knight, PieceKind::Bishop, PieceKind::Rook};
    const PieceKind enemy[] = {PieceKind::Queen, PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight};
    if (king) put(pc(PieceKind::King, W));
    if (black_king) put(pc(PieceKind::King, B));
    for (int n = king ? rng.below(w.own) : 1 + rng.below(w.own); n > 0; --n) put(pc(own[rng.below(4)], W));
    for (int n = rng.below(w.enemies + 1); n > 0; --n) put(pc(enemy[rng.below(4)], B));
    return b.publish();
  };
  const int whites = rng.below(w.whites + 1);
  const int blacks = rng.below(w.blacks + 1);
  Multiverse mv(size, false);
  const auto add = [&](int position, bool active) {
    const int draw = rng.below(10);
    int head = 4;
    if (position != 0 && active) head = draw < 6 ? 4 : draw < 8 ? 6 : 5;
    if (position != 0 && !active) head = draw < 3 ? 2 : draw < 6 ? 3 : draw < 8 ? 4 : 6;
    NewTimeline nt;
    nt.position = position;
    nt.first_half_turn = head - rng.below(3);
    if (position != 0) {
      nt.creator = position > 0 ? W : B;
      nt.creation_order = position > 0 ? position : -position;
    }
    for (int h = nt.first_half_turn; h <= head; ++h) {
      const bool king = rng.chance(h == head ? w.kings : h % 2 == 0 ? w.kings / 2 : 5);
      nt.boards.push_back(board(king, w.black_kings > 0 && rng.chance(w.black_kings)));
    }
    mv.add_timeline(std::move(nt));
  };
  add(0, true);
  for (int k = 1; k <= whites; ++k) add(k, blacks >= k - 1);
  for (int k = 1; k <= blacks; ++k) add(-k, whites >= k - 1);
  mv.set_to_move(W);
  const GameState s(std::move(mv), rules);
  return seed % 2 == 0 ? s : fractal_test::colour_swapped(s);
}

// IN REACH: a turn the clause search can make. It gives each board one of the moves generate_moves lists AT THE
// TURN START, and makes one new timeline at most. The generator's turns are wider in two ways:
//  - a turn of two branching moves or more;
//  - a jump onto a playable board that an earlier move of the same turn has played. That board is history by
//    then, so the jump makes a timeline (J6), and generate_moves, asked at that moment, flags it as branching;
//    asked at the turn start it lists the same squares without the flag, a jump that plays both boards.
// Every other move of a turn is one of the turn start's, flag for flag (under the default rules): a move adds
// boards of the opponent's colour alone, and a move of the mover's reads boards of the mover's. So a turn is in reach when at most one of
// its moves branches and each equals (Move's equality, the flags among its fields) one listed at the start. The
// order is no part of it: such moves are of different boards, and can be played with the branching one last.
bool in_reach(const std::vector<Move>& turn, const MoveList& at_start) {
  return std::count_if(turn.begin(), turn.end(), [](const Move& m) { return m.branching(); }) <= 1 &&
         std::all_of(turn.begin(), turn.end(),
                     [&](const Move& m) { return std::find(at_start.begin(), at_start.end(), m) != at_start.end(); });
}

// Whether a turn plays the board of timeline p.
bool plays(const std::vector<Move>& turn, int p) {
  return std::any_of(turn.begin(), turn.end(),
                     [p](const Move& m) { return m.from_timeline == p || (m.to_timeline == p && !m.branching()); });
}

// The legal turns of `s` by a generator that prefers none, listed until it is exhausted, until `enough` in reach
// are met (those are there, whatever is left) or until its budget stops it.
struct Listed {
  bool exhausted = false;
  std::size_t legal = 0;
  std::size_t reach = 0;
  std::size_t branching = 0;  // of those in reach, the ones that make a timeline
  std::size_t freeing = 0;    // ... and leave a board that was mandatory at the turn start
};

Listed list_turns(const GameState& s, std::uint64_t nodes, std::size_t enough) {
  Listed out;
  MoveList at_start;
  generate_moves(s, at_start);
  const std::vector<int> mandatory = s.mandatory_timelines();
  const Neutral neutral;
  TurnGenerator gen(s, neutral, TurnUnit::Actions, SearchBudget::nodes(nodes));
  while (out.reach < enough) {
    const std::optional<GeneratedTurn> t = gen.next();
    if (!t) break;
    ++out.legal;
    if (!in_reach(t->moves, at_start)) continue;
    ++out.reach;
    if (std::none_of(t->moves.begin(), t->moves.end(), [](const Move& m) { return m.branching(); })) continue;
    ++out.branching;
    if (std::any_of(mandatory.begin(), mandatory.end(), [&](int p) { return !plays(t->moves, p); })) ++out.freeing;
  }
  out.exhausted = gen.exhausted();
  return out;
}

// What every answer must be, whatever the rules in force: a turn that is legal - replayed whole, each move
// pseudo-legal when it is played, and submitted - and in reach, or none; within the limit; stopped only without
// a turn, and only once the limit is met.
void check_clause_answer(const GameState& s, const ClauseAnswer& a, std::uint64_t limit, const std::string& where) {
  const auto fail = [&](const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what); };
  if (a.turn && !replayed(s, *a.turn)) fail("an illegal turn: " + text_of(*a.turn, s.multiverse().even()));
  if (a.turn) {
    MoveList at_start;
    generate_moves(s, at_start);
    if (!in_reach(*a.turn, at_start)) fail("a turn out of its reach: " + text_of(*a.turn, s.multiverse().even()));
    if (a.played == 0) fail("a turn it did not play");
  }
  if (a.conflicts + a.played > limit) fail("more dead ends than its limit");
  if (a.stopped && a.turn) fail("stopped, with a turn");
  if (a.stopped && a.conflicts + a.played != limit) fail("stopped before its limit");
}

bool same_answer(const ClauseAnswer& a, const ClauseAnswer& b) {
  return a.turn == b.turn && a.conflicts == b.conflicts && a.played == b.played && a.stopped == b.stopped;
}

// The draws the cases below read: a king alone on nearly every board; fewer timelines with more pieces; and
// larger boards, with more timelines.
constexpr Weave kKings{4, 2, 4, 1, 3, 100, 0};
constexpr Weave kPieces{4, 1, 3, 2, 3, 80, 0};
constexpr Weave kFives{5, 4, 6, 1, 3, 100, 0};
constexpr Weave kSixes{6, 5, 7, 2, 3, 90, 0};

// The longest searches of 60,000 draws of kFives and 40,000 of kSixes: 300 dead ends and more, so past the third
// restart (after 64, 64 and 128), the ones with a turn first.
const std::vector<Pos>& longest_searches() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out;
    const auto add = [&out](const Weave& w, const char* name, std::initializer_list<std::uint64_t> seeds) {
      for (const std::uint64_t seed : seeds) out.push_back({std::string(name) + std::to_string(seed), woven_position(seed, w)});
    };
    add(kSixes, "woven, six wide, ", {32727, 30759, 30727, 13873, 25842});
    add(kFives, "woven, five wide, ", {32284, 47253, 30111, 42397});
    add(kFives, "woven, five wide, ", {12101, 20479, 10765});
    add(kSixes, "woven, six wide, ", {32401});
    return out;
  }();
  return all;
}

// The last positions of two of Fractal's own self-play games, as `position` sends them. Game 46 of NM16's 1,000
// ended there undecided: the search's generator and its detector both ran out of budget. Game 920 ended there when it
// was played with an earlier turn finder of two steps, neither of which finds a turn.
constexpr const char* kGame46 =
    "size 5x5 even fen [nbk*ur*/p*p*p*p*p*/5/5/5:-1:1:w][5/5/5/P*P*P*P*P*/R*UK*BN:0:1:w] moves (0T1)c1(-1T1)c2 submit (-1T1)b4(0T1)b4 "
    "submit (-1T2)c2c1 (0T2)b1(-1T1)a1 submit (1T1)c5(0T2)b5 submit (0T3)a1b1 (1T2)a1(0T3)b1 submit (-1T2)a4a3 (1T2)d5(0T2)e4 submit "
    "(-2T3)d1(1T3)d4 (-1T3)c1(-2T3)c1 submit (0T3)b4b3 (1T3)a4a3 (-2T3)e4(0T3)c2 (2T3)b5(1T2)c5 (3T3)e4(0T3)b1 (-1T3)d5(2T3)a2 submit "
    "(-6T4)a1a2 (-3T4)e1c2 (0T4)a2b3 (1T4)d4e5 (2T4)b1(-1T1)b4 submit (4T1)c5b4 (0T4)b5(-1T3)b4 submit (3T4)e1(4T2)e1 (0T5)d1(0T3)b1 "
    "submit (4T2)b4(4T1)b4 (5T3)b5(4T2)c5 submit (-9T3)e1(-7T4)e1 (-2T4)e1(-4T3)e1 (4T3)e1c2 submit (-4T3)a4a3 (4T3)d5(1T3)a2 submit "
    "(-10T4)d4e5 (-5T4)d1(-1T4)d5 (-4T4)e1d3 (4T4)c2d4 (5T4)b2b3 submit (-9T3)d5(-10T4)e5 (-7T4)a3a2 (-6T4)b4b3 (-4T4)c4d3 (-3T4)b4b3 "
    "(-1T4)c5d5 (2T4)b4b3 (4T4)e5(5T4)e5 (-2T4)b4(-1T4)b4 (-5T4)b1(-6T4)a2 (1T4)b5(-1T4)d5 (3T4)b4(4T4)b4 submit";
constexpr const char* kGame920 =
    "startpos moves (0T1)g1f3 submit (0T1)g8f6 submit (0T2)c2c4 submit (0T2)d7d5 submit (0T3)c4d5 submit (0T3)c7c6 submit (0T4)d1b3 "
    "submit (0T4)d8d5 submit (0T5)b1c3 submit (0T5)d5h5 submit (0T6)h2h4 submit (0T6)b8d7 submit (0T7)b3(0T5)d5 submit (1T5)c6d5 "
    "(0T7)h5(0T5)f3 submit (-1T6)e2f3 (0T8)f3(-1T6)f3 (1T6)b1(0T6)d1 submit (-1T6)d5(1T6)b3 (2T6)d5(0T4)b3 submit (-2T5)a2b3 "
    "(-1T7)b3b7 (1T7)a2b3 (2T7)b3(0T5)d5 submit (-2T5)d8d5 (-1T7)c8b7 (3T6)h5f3 (4T5)f6d5 (1T7)b8(-1T7)b7 submit (3T7)e2f3 (4T6)b1a3 "
    "(1T8)f3(3T7)f3 (-2T6)e1(-1T7)d1 submit (4T6)d5e3 (-2T6)b7(-1T7)b7 submit (-2T7)a1a7 (4T7)d2e3 submit (2T7)c6c5 (3T7)c6c5 "
    "(4T7)c6c5 (5T7)f6(6T7)d6 (-2T7)d5(0T7)f3 submit (-5T8)e2f3 (-2T8)f3(-1T6)f3 (-3T8)a1(-2T8)a1 (4T8)b3(4T6)d5 (3T8)c3(4T8)c5 "
    "(-1T8)c1(3T8)c5 (-4T8)c1(3T8)c8 (5T8)f3(3T7)f3 (2T8)c3(3T8)c5 (6T8)c1(2T8)c5 submit (-5T8)h5h4 (-4T8)c6c5 (-2T8)a8a7 (0T8)c6c5 "
    "(1T8)d5d4 (2T8)c5c4 (3T8)c5c4 (5T8)c6c5 (6T8)c6c5 (7T6)d5b3 (8T8)a8a7 (9T6)c6d5 (10T8)b8(12T8)c8 (-3T8)b7(-1T7)b7 (-1T8)b7(3T8)b3 "
    "(4T8)c8(-1T8)c3 (13T7)c8(12T8)c8 (14T8)b8(12T8)c8 submit (-8T9)b2c3 (-7T9)a2b3 (-5T9)h1h4 (1T9)a1a7 (7T7)a2b3 (8T9)a1a7 (9T7)b3b7 "
    "(10T9)c5b7 (12T9)b3b7 (13T8)b3b7 (14T9)c5b7 (-10T9)c1(-8T9)c3 (-9T9)c3(-7T9)b3 (-6T8)c3(-8T9)c3 (-4T9)f3(-5T8)f3 (-3T9)c3(-4T9)c5 "
    "(2T9)f3(3T7)f3 (0T9)c3(2T9)c4 (-1T9)c3(0T9)c5 (3T9)b3(1T7)b3 (4T9)f3(3T7)f3 (5T9)c3(4T9)c5 (6T9)c3(5T9)c5 submit (1T9)a8a7 "
    "(9T7)c8b7 (10T9)c8b7 (14T9)c8b7 (15T8)b8(13T8)b7 (19T8)h5h4 (23T9)d7c5 (-3T9)a7(-2T8)a7 (-1T9)b8(-1T7)b7 (7T7)b8(9T7)b7 "
    "(12T9)b8(10T9)b7 (8T9)b8(10T9)b7 (16T9)b8(14T9)b7 (11T8)b7(12T9)b7 submit (-16T10)b3b7 (-15T10)b3b7 (-14T10)b3b7 "
    "(-13T8)b1(-12T8)d1 (7T8)a1a2 (10T10)b3b7 (14T10)b3b7 (16T10)c3f6 (19T9)h1h4 (8T10)a7(8T9)a7 (9T8)b1(9T7)d1 (11T9)c5(14T9)c8 "
    "(12T10)b7(11T9)c8 (13T9)c3(12T9)c5 (15T9)c5(12T9)c8 submit (7T8)f6(7T7)d6 submit (-18T8)a1a7 (7T9)a2a7 submit (9T8)b7(9T7)b6 "
    "submit (-19T8)b7b6 submit (21T7)b8(19T8)b8 submit (21T8)b3b7 submit (21T8)f6(21T7)d6 submit (-21T8)b3b7 (21T9)b7c8 submit "
    "(0T9)f6(0T7)e6 submit (-22T8)f3(-21T8)f5 (9T9)e1(10T9)d1 submit (24T7)b8(23T9)b8 submit (24T8)b3b5 submit (25T7)f6(24T7)d6 submit "
    "(-24T8)b3d5 (-23T10)c5d7 (25T8)e1(24T8)d1 submit (9T9)b8(9T7)b7 submit (-25T8)e1(-24T8)d1 submit (24T8)e8(24T7)d8 submit "
    "(-26T8)b3d5 submit (25T8)b8(25T7)d8 submit (24T9)b5(23T10)c5 (25T9)b3b7 (-27T8)e1(-26T8)d1 submit";
GameState end_of(const char* arguments) {
  fractal::ReadResult<fractal::GamePosition> r = fractal::parse_position(arguments);
  if (!r.ok()) throw std::runtime_error("a game that does not read: " + r.error);
  if (!r.value->partial.empty()) throw std::runtime_error("a game that ends within a turn");
  return r.value->turn_start;
}

}  // namespace

TEST(search_clauses_find_a_turn_exactly_when_one_is_in_reach) {
  // Against brute force: every legal turn listed (list_turns), and of them the ones in reach (in_reach, above). A
  // turn exactly when there is one; never a stop, the limit being far off; and within the finder's own limit.
  struct Tally {
    std::size_t positions = 0;
    std::size_t with = 0;
    std::size_t without = 0;    // every turn listed, none in reach
    std::size_t few = 0;        // every turn listed, one to three in reach
    std::size_t branching = 0;  // ... and all of them make a timeline
    std::size_t freeing = 0;    // ... and leave a mandatory board
    std::size_t beyond = 0;     // every turn listed, and all out of reach
    std::size_t unsettled = 0;  // the generator stopped before either
    std::size_t several = 0;    // the turn found has two moves or more
    std::uint64_t dead_ends = 0;
    std::uint64_t most = 0;
  } tally;
  MoveList scratch;
  const auto look = [&](const GameState& s, std::uint64_t nodes, const std::string& name) {
    if (s.obligations_met()) return;
    ++tally.positions;
    const Listed want = list_turns(s, nodes, 4);
    const ClauseAnswer got = find_turn_by_clauses(s, kPlenty, scratch);
    check_clause_answer(s, got, kFinderConflicts, name);
    tally.dead_ends += got.conflicts + got.played;
    tally.most = std::max(tally.most, got.conflicts + got.played);
    if (got.turn && got.turn->size() > 1) ++tally.several;
    if (got.stopped) t5d_test::record_failure(__FILE__, __LINE__, name + ": stopped");
    REQUIRE(!got.stopped);  // the first is enough: each would run to its limit
    if (want.reach == 0 && !want.exhausted) {
      ++tally.unsettled;
      return;
    }
    ++(want.reach > 0 ? tally.with : tally.without);
    if (got.turn.has_value() != (want.reach > 0)) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               name + ": " + (got.turn ? "a turn" : "no turn") + " where " + std::to_string(want.reach) + " of " +
                                   std::to_string(want.legal) + " legal turns listed are in reach");
    }
    if (!want.exhausted) return;
    if (want.reach == 0) {
      if (want.legal > 0) ++tally.beyond;
      return;
    }
    ++tally.few;
    if (want.branching == want.reach) ++tally.branching;
    if (want.freeing == want.reach) ++tally.freeing;
  };
  look(two_mandatory_boards(Held::ByABishop), 100000, "held by a bishop");
  look(two_mandatory_boards(Held::Mated), 100000, "mated on one of two");
  look(two_mandatory_boards(Held::Stalemated), 100000, "stalemated on one of two");
  look(two_ways_out(), 100000, "two ways out");
  for (std::uint64_t seed = 1; seed <= 400; ++seed) look(royal_position(seed), 4000, "royal position " + std::to_string(seed));
  for (std::uint64_t seed = 1; seed <= 2000; ++seed) look(woven_position(seed, kKings), 4000, "woven, kings, " + std::to_string(seed));
  for (std::uint64_t seed = 1; seed <= 800; ++seed) look(woven_position(seed, kPieces), 4000, "woven, pieces, " + std::to_string(seed));
  for (int mandatory = 1; mandatory <= 4; ++mandatory) {
    for (std::uint64_t seed = 41; seed < 47; ++seed) {
      const GameState s = wide_position(mandatory, static_cast<int>(seed % 3), seed);
      const std::string name = "wide position, " + std::to_string(mandatory) + " mandatory boards, seed " + std::to_string(seed);
      look(s, 4000, name);
      look(fractal_test::colour_swapped(s), 4000, name + ", the colours exchanged");
    }
  }
  const std::size_t drawn = tally.positions;
  std::size_t k = 0;
  for (const fractal_test::Played& g : fractal_test::games()) {
    for (std::size_t t = k++ % 7; t < g.turn_starts.size(); t += 7) {
      look(g.turn_starts[t], 4000, g.name + ", turn start " + std::to_string(t));
    }
  }
  std::printf(
      "  clause search: %zu drawn positions and %zu turn starts of the seeded games: %zu with a turn in reach (%zu with one to three, all "
      "of which make a timeline at %zu and leave a mandatory board at %zu), %zu without (%zu of them with legal turns out of reach), %zu "
      "not settled; %llu dead ends, %llu at most; %zu turns of two moves or more\n",
      drawn, tally.positions - drawn, tally.with, tally.few, tally.branching, tally.freeing, tally.without, tally.beyond, tally.unsettled,
      static_cast<unsigned long long>(tally.dead_ends), static_cast<unsigned long long>(tally.most), tally.several);
  CHECK(tally.with > 1500);
  CHECK(tally.without > 500);
  CHECK(tally.few > 150);
  CHECK(tally.branching > 10);
  CHECK(tally.freeing > 10);
  CHECK(tally.beyond > 10);
  CHECK(tally.several > 500);
  CHECK(tally.unsettled < tally.positions / 10);
}

TEST(search_clauses_by_hand_what_a_turn_and_a_capture_rest_on) {
  MoveList scratch;
  const Piece king = pc(PieceKind::King, W);
  const Piece bishop = pc(PieceKind::Bishop, B);
  // The new timeline's half-turn. White's rook h7 stands on 0 at half-turn 4, White's king a1 on 0's boards of
  // half-turns 0 and 2, and a Black bishop a1 on the last. The board of -1 is mandatory and has no move (its pawn is
  // blocked, and bars the rook's way), so a turn must make a timeline and move the present back: the rook's jump to
  // half-turn 2 or to 0. Both new boards hold the king on a1; the bishop, one timeline away on 0 at half-turn 5,
  // takes it at half-turn 3 (one turn back) and not at 1. The jump to half-turn 2 comes first in the list.
  {
    Multiverse mv(BoardSize{}, false);
    const BoardRef with_king = board_of({{"a1", king}});
    const BoardRef pawn = board_of({{"c6", pc(PieceKind::Pawn, B)}});
    const BoardRef end = board_of({{"h7", pc(PieceKind::Rook, W)}, {"a1", bishop}});
    mv.add_timeline(NewTimeline{0, 0, {with_king, pawn, with_king, pawn, end}, std::nullopt, 0, std::nullopt});
    mv.add_timeline(NewTimeline{-1, 4, {board_of({{"h7", pc(PieceKind::Pawn, W)}, {"h8", pc(PieceKind::Knight, B)}})}, B, 1, std::nullopt});
    mv.set_to_move(W);
    const GameState s(std::move(mv));
    REQUIRE((s.mandatory_timelines() == std::vector<int>{-1, 0}));
    const Listed all = list_turns(s, 100000, 100);
    REQUIRE(all.exhausted);
    REQUIRE_EQ(all.legal, std::size_t{1});
    REQUIRE_EQ(all.freeing, std::size_t{1});
    for (const bool swapped : {false, true}) {
      const GameState g = swapped ? fractal_test::colour_swapped(s) : s;
      const ClauseAnswer got = find_turn_by_clauses(g, kPlenty, scratch);
      check_clause_answer(g, got, kPlenty, "the new timeline's half-turn");
      REQUIRE(got.turn.has_value());
      CHECK_EQ(got.turn->size(), std::size_t{1});
      CHECK_EQ(got.turn->front().to_half_turn, swapped ? 1 : 0);
      CHECK_EQ(got.played, std::uint64_t{2});  // the jump to half-turn 2 played first, and failed
    }
  }
  // Nothing to try: the same board of -1 beside a 0 whose only piece is a pawn on h7 (its step to -1 barred as the
  // rook's way was), which makes no timeline. No dead end is met and no limit: none, and no stop, whatever the limit.
  {
    Multiverse mv(BoardSize{}, false);
    mv.add_timeline(NewTimeline{0, 4, {board_of({{"h7", pc(PieceKind::Pawn, W)}})}, std::nullopt, 0, std::nullopt});
    mv.add_timeline(NewTimeline{-1, 4, {board_of({{"h7", pc(PieceKind::Pawn, W)}, {"h8", pc(PieceKind::Knight, B)}})}, B, 1, std::nullopt});
    mv.set_to_move(W);
    const GameState s(std::move(mv));
    const Listed all = list_turns(s, 1000, 1);
    REQUIRE(all.exhausted && all.legal == 0);
    for (const std::uint64_t limit : {std::uint64_t{0}, std::uint64_t{1}, kPlenty}) {
      const ClauseAnswer got = find_turn_by_clauses(s, limit, scratch);
      CHECK(!got.turn.has_value() && !got.stopped);
      CHECK_EQ(got.conflicts + got.played, std::uint64_t{0});
    }
  }
  // A place with no board. White's king a8 stands on 0, mandatory, with a pawn whose move comes first in the list; -1
  // is optional, and its next board is of half-turn 7; Black's bishop a8 stands on -2 at half-turn 9. From there the
  // king on 0's new board, of half-turn 5, is two steps away, across the place of -1's next board. While -1 is left
  // there is none: that stops the bishop by default, and does not under Q18's other reading, where the king must move.
  for (const bool crossed : {false, true}) {
    RuleOptions rules;
    rules.sliders_cross_void = crossed;
    Multiverse mv(BoardSize{}, false);
    mv.add_timeline(NewTimeline{0, 4, {board_of({{"a8", king}, {"h2", pc(PieceKind::Pawn, W)}})}, std::nullopt, 0, std::nullopt});
    mv.add_timeline(NewTimeline{-1, 6, {board_of({{"h7", pc(PieceKind::Pawn, W)}, {"h8", pc(PieceKind::Knight, B)}})}, B, 1, std::nullopt});
    mv.add_timeline(NewTimeline{-2, 9, {board_of({{"a8", bishop}})}, B, 2, std::nullopt});
    mv.set_to_move(W);
    const GameState s(std::move(mv), rules);
    REQUIRE((s.playable_timelines() == std::vector<int>{-1, 0}));
    const Listed all = list_turns(s, 100000, 100);
    REQUIRE(all.exhausted);
    const ClauseAnswer got = find_turn_by_clauses(s, kPlenty, scratch);
    const std::string where = crossed ? "a place with no board, crossed" : "a place with no board, not crossed";
    check_clause_answer(s, got, kPlenty, where);
    REQUIRE(got.turn.has_value());
    CHECK_EQ(all.reach, std::size_t{crossed ? 6u : 7u});
    CHECK_EQ(got.played, std::uint64_t{crossed ? 2u : 1u});
    CHECK_EQ(got.turn->front().piece.kind() == PieceKind::King, crossed);
    std::printf("  %s: %zu legal turns; found %s after %llu conflicts and %llu turns played\n", where.c_str(), all.legal,
                text_of(*got.turn, false).c_str(), static_cast<unsigned long long>(got.conflicts),
                static_cast<unsigned long long>(got.played));
  }
}

TEST(search_clauses_by_hand_a_jump_that_plays_both_boards_of_a_capture) {
  // White's king a1 of +1 and a Black rook a1 of 0, both boards mandatory: whatever White plays, the rook takes the
  // king across the timelines - but for one move, the king's jump onto the rook, since White's own men stand on
  // every other square it could step to. The capture's clause has that jump for both boards it runs through, and is
  // to be read as the one literal it is: the jump is forced as soon as one turn has failed, and nothing else tried.
  Multiverse mv(BoardSize{}, false);
  const Piece king = pc(PieceKind::King, W);
  const Piece pawn = pc(PieceKind::Pawn, W);
  const Piece knight = pc(PieceKind::Knight, W);
  mv.add_timeline(NewTimeline{
      0, 4, {board_of({{"a1", pc(PieceKind::Rook, B)}, {"a2", pawn}, {"b2", pawn}, {"b1", knight}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 4, {board_of({{"a1", king}, {"a2", pawn}, {"b2", pawn}, {"b1", knight}})}, W, 1, std::nullopt});
  mv.set_to_move(W);
  const GameState s(std::move(mv));
  REQUIRE((s.mandatory_timelines() == std::vector<int>{0, 1}));
  const Listed all = list_turns(s, 100000, 100);
  REQUIRE(all.exhausted);
  REQUIRE_EQ(all.legal, std::size_t{1});
  MoveList scratch;
  for (const bool swapped : {false, true}) {
    const GameState g = swapped ? fractal_test::colour_swapped(s) : s;
    const ClauseAnswer got = find_turn_by_clauses(g, kPlenty, scratch);
    check_clause_answer(g, got, kPlenty, "a jump that plays both boards of a capture");
    REQUIRE(got.turn.has_value());
    CHECK_EQ(got.turn->size(), std::size_t{1});
    CHECK(got.turn->front().piece.kind() == PieceKind::King);
    CHECK_EQ(got.conflicts, std::uint64_t{0});
    CHECK_EQ(got.played, std::uint64_t{2});
  }
}

TEST(search_clauses_on_larger_positions_are_legal_and_never_against_the_detector) {
  // Too many turns to list. Each answer against the submission test; against the position with the colours exchanged,
  // which has a turn in reach exactly when this one has, and whose boards, moves and options come in another order;
  // and against the detector where that ends (a turn where it proves there is none; none where it has one in reach).
  std::size_t turns = 0;
  std::size_t nothing = 0;
  std::size_t restarted = 0;  // turns found after the first restart (64 dead ends)
  std::size_t mated = 0;
  std::size_t witnesses = 0;
  MoveList scratch;
  MoveList at_start;
  const auto look = [&](const GameState& s, bool ask, const std::string& name) {
    const ClauseAnswer got = find_turn_by_clauses(s, kFinderConflicts, scratch);
    check_clause_answer(s, got, kFinderConflicts, name);
    if (got.stopped) t5d_test::record_failure(__FILE__, __LINE__, name + ": stopped");
    REQUIRE(!got.stopped);  // the first is enough: each would run to its limit
    ++(got.turn ? turns : nothing);
    if (got.turn && got.conflicts + got.played > 64) ++restarted;
    const GameState swapped = fractal_test::colour_swapped(s);
    const ClauseAnswer other = find_turn_by_clauses(swapped, kFinderConflicts, scratch);
    check_clause_answer(swapped, other, kFinderConflicts, name + ", the colours exchanged");
    if (other.turn.has_value() != got.turn.has_value() || other.stopped) {
      const std::string what = got.turn ? "a turn, and none" : "none, and a turn";
      t5d_test::record_failure(__FILE__, __LINE__, name + ": " + what + " with the colours exchanged");
    }
    if (!ask) return;
    const MateResult mr = detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(2000));
    if (mr.verdict == Outcome::Checkmate || mr.verdict == Outcome::Stalemate) {
      ++mated;
      if (got.turn) t5d_test::record_failure(__FILE__, __LINE__, name + ": a turn where the detector proves there is none");
    }
    if (mr.verdict != Outcome::Ongoing) return;
    generate_moves(s, at_start);
    if (!in_reach(mr.witness, at_start)) return;
    ++witnesses;
    if (!got.turn) t5d_test::record_failure(__FILE__, __LINE__, name + ": none where the detector has a turn in reach");
  };
  for (std::uint64_t seed = 1; seed <= 3000; ++seed) {
    look(woven_position(seed, kFives), seed % 4 == 0, "woven, five wide, " + std::to_string(seed));
  }
  for (const Pos& p : longest_searches()) look(p.state, true, p.name);
  for (std::uint64_t seed = 1; seed <= 40; ++seed) {
    look(wide_position(3 + static_cast<int>(seed % 6), static_cast<int>(seed % 11), seed), true, "wide position " + std::to_string(seed));
  }
  std::printf(
      "  clause search: %zu turns on larger positions, %zu of them after a restart, and none at %zu; the detector proves %zu mated and has "
      "a turn in reach at %zu\n",
      turns, restarted, nothing, mated, witnesses);
  CHECK(turns > 1000);
  CHECK(restarted > 25);
  CHECK(mated > 200);
  CHECK(witnesses > 200);
}

TEST(search_clauses_find_the_turn_at_the_ends_of_two_self_play_games) {
  struct End {
    const char* name;
    GameState state;
    std::size_t playable;
    int mandatory;
  };
  const End ends[] = {{"the end of game 46", end_of(kGame46), 19, 12}, {"the end of game 920", end_of(kGame920), 57, 11}};
  MoveList scratch;
  for (const End& e : ends) {
    REQUIRE_EQ(e.state.playable_timelines().size(), e.playable);
    REQUIRE_EQ(e.state.mandatory_count(), e.mandatory);
    const ClauseAnswer got = find_turn_by_clauses(e.state, kFinderConflicts, scratch);
    check_clause_answer(e.state, got, kFinderConflicts, e.name);
    REQUIRE(got.turn.has_value());
    // The finder: no turn of one move, so its step 2 answers, whatever step 3's budget.
    const FoundTurn f = find_turn(e.state, nullptr, SearchBudget::nodes(1), scratch);
    check_answer(e.state, f, e.name);
    CHECK_EQ(f.tried, std::uint64_t{count_moves(e.state)});
    CHECK(f.step == FinderStep::Clauses);
    CHECK(f.turn == got.turn);
    CHECK_EQ(f.conflicts, got.conflicts);
    CHECK_EQ(f.played, got.played);
    std::printf("  %s: %zu playable boards, %d mandatory, %llu moves; a turn of %zu moves after %llu conflicts and %llu turns played\n",
                e.name, e.playable, e.mandatory, static_cast<unsigned long long>(f.tried), got.turn->size(),
                static_cast<unsigned long long>(got.conflicts), static_cast<unsigned long long>(got.played));
  }
  // Game 920's is out of the reach of steps 1 and 3: with steps 2 and 4 left out, 10,000 nodes find nothing.
  const FoundTurn without = find_turn(ends[1].state, nullptr, SearchBudget::nodes(10000), scratch, kNoClauses);
  check_answer(ends[1].state, without, "game 920 without the clause search", kNoClauses);
  CHECK(without.stopped);
  CHECK(!without.turn.has_value());
}

TEST(search_clauses_a_limit_stops_it_and_never_changes_its_turn) {
  // The limit swept from 0 to past what the search needs. Below that it stops, having met just the limit; from
  // there on it gives the same turn after the same dead ends, however large the limit. Through find_turn the same:
  // step 2's answer where it has one, and where not its dead ends with step 4's after them, step 3 having stopped.
  std::size_t swept = 0;
  std::size_t with = 0;
  std::size_t limits = 0;
  MoveList scratch;
  MoveList full;
  generate_moves(wide_position(4, 6, 7), full);
  REQUIRE(full.size() > 50);
  const auto look = [&](const GameState& s, const std::string& name) {
    const ClauseAnswer whole = find_turn_by_clauses(s, kPlenty, scratch);
    REQUIRE(!whole.stopped);
    const std::uint64_t needs = whole.conflicts + whole.played;
    // The same again, the scratch list full of another position's moves.
    MoveList other = full;
    if (!same_answer(whole, find_turn_by_clauses(s, kPlenty, other))) {
      t5d_test::record_failure(__FILE__, __LINE__, name + ": not the same twice");
    }
    ++swept;
    if (whole.turn) ++with;
    const bool one_move = find_turn(s, nullptr, SearchBudget::nodes(1), scratch).step == FinderStep::OneMove;
    for (std::uint64_t limit = 0; limit <= needs + 2; ++limit) {
      const std::string where = name + ", limit " + std::to_string(limit) + " of " + std::to_string(needs);
      const ClauseAnswer got = find_turn_by_clauses(s, limit, scratch);
      check_clause_answer(s, got, limit, where);
      ++limits;
      if (limit < needs && (got.turn || !got.stopped)) t5d_test::record_failure(__FILE__, __LINE__, where + ": not stopped");
      // At the limit it needs, a search with a turn has it, and one without may say it stopped.
      if ((limit > needs || (limit == needs && whole.turn)) && !same_answer(got, whole)) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": another answer than with no limit");
      }
      if (one_move) continue;
      const FoundTurn f = find_turn(s, nullptr, SearchBudget::nodes(1), scratch, limit);
      check_answer(s, f, where + ", the finder", limit);
      CHECK_EQ(f.step == FinderStep::Clauses, got.turn.has_value());
      if (got.turn) CHECK(f.turn == got.turn);
      if (f.stopped) {
        CHECK(f.conflicts >= got.conflicts && f.played >= got.played);
      } else {
        CHECK_EQ(f.conflicts, got.conflicts);
        CHECK_EQ(f.played, got.played);
      }
    }
  };
  for (std::uint64_t seed = 1; seed <= 60; ++seed) look(woven_position(seed, kKings), "woven, kings, " + std::to_string(seed));
  for (std::uint64_t seed = 1; seed <= 30; ++seed) look(royal_position(seed), "royal position " + std::to_string(seed));
  std::printf("  clause search: %zu positions, %zu with a turn, under %zu limits\n", swept, with, limits);
  CHECK(with > 30);
  CHECK(swept - with > 20);
  // A state that is no turn start is refused, and a finder that leaves the step out refuses it too.
  GameState played = start_of("Small");
  generate_moves(played, scratch);
  played.apply(scratch.front());
  REQUIRE(played.obligations_met());
  CHECK_THROWS_AS(find_turn_by_clauses(played, 100, scratch), std::invalid_argument);
  CHECK_THROWS_AS(find_turn(played, nullptr, SearchBudget::nodes(1000), scratch, kNoClauses), std::invalid_argument);
}

TEST(search_clauses_under_every_reading_of_the_rules_give_a_legal_turn_or_none) {
  // Each alternative of t5d/rules.hpp, one at a time. The search plans by what the state machine shows of one move
  // at a time, played before any other of the turn: enough for every reading but four, under which it still gives
  // a legal turn or none, and never throws. Those four, with what a turn may then do that no single move shows:
  // playing an inactive timeline activates it (Q3); the order decides whether a move may still be made (Q4); a
  // board left out of the present counts once it is played (Q6); a new timeline decides whether an inactive one's
  // history can be landed on (Q20). Under the others a turn exactly when one is in reach, as in the first case. Last,
  // every reading of turns and activity together with Q18's.
  const auto plans = [](const RuleOptions& r) {
    return !r.play_activates && r.moves_after_shift && r.reactivation == Reactivation::Rewinds && r.inactive_history_is_destination;
  };
  std::vector<RuleOptions> rulesets = t5d_test::alternative_rulesets();
  RuleOptions together;
  together.activation = ActivationRule::Consecutive;
  together.play_activates = true;
  together.moves_after_shift = false;
  together.mandatory = MandatoryBoards::AllActive;
  together.reactivation = Reactivation::Deferred;
  together.sliders_cross_void = true;
  together.inactive_history_is_destination = false;
  rulesets.push_back(together);
  std::size_t readings = 0;
  std::size_t planned = 0;
  std::size_t turns = 0;
  std::size_t settled = 0;
  MoveList scratch;
  for (const RuleOptions& r : rulesets) {
    ++readings;
    if (plans(r)) ++planned;
    // More draws where what the plan may miss is rare: a slide across a place with no board (Q18), a turn whose last
    // move comes too late (Q4), a board that must be moved on after all (Q3).
    const std::uint64_t seeds = plans(r) && !r.sliders_cross_void ? 60 : 400;
    for (std::uint64_t seed = 1; seed <= seeds; ++seed) {
      const GameState s = woven_position(seed, seed % 3 == 0 ? kPieces : seed % 3 == 1 && !plans(r) ? kFives : kKings, r);
      const std::string name = describe(r) + ", woven position " + std::to_string(seed);
      REQUIRE(!s.obligations_met());
      const ClauseAnswer got = find_turn_by_clauses(s, kFinderConflicts, scratch);
      check_clause_answer(s, got, kFinderConflicts, name);
      if (got.turn) ++turns;
      if (got.stopped) t5d_test::record_failure(__FILE__, __LINE__, name + ": stopped");
      REQUIRE(!got.stopped);
      check_answer(s, find_turn(s, nullptr, SearchBudget::nodes(2000), scratch), name);
      if (!plans(r)) continue;
      const Listed want = list_turns(s, 1000, 1);
      if (want.reach == 0 && !want.exhausted) continue;
      ++settled;
      if (got.turn.has_value() != (want.reach > 0)) {
        t5d_test::record_failure(__FILE__, __LINE__, name + ": " + (got.turn ? "a turn" : "no turn") + " against every turn listed");
      }
    }
  }
  std::printf(
      "  clause search: %zu other readings of the rules, %zu it plans for: %zu turns, all legal; %zu answers held to every turn listed\n",
      readings, planned, turns, settled);
  CHECK_EQ(readings, std::size_t{27});
  CHECK_EQ(planned, std::size_t{22});
  CHECK(turns > 500);
  CHECK(settled > 800);
}

TEST(search_clauses_pins_answers_and_dead_ends) {
  // The turn, the conflicts and the turns played of every position below, in one number, and their sums: recorded
  // from this implementation. A clause lost or learnt weaker than it could be shows here alone, as more dead ends
  // on the way to the same answers.
  struct Pin {
    const char* name;
    std::uint64_t hash;
    std::uint64_t conflicts;
    std::uint64_t played;
    std::uint64_t turns;
  };
  const Pin want[] = {
      {"woven, kings", 1097528984392276991ull, 4832, 1241, 331},
      {"woven, five wide", 5408472561396664905ull, 11978, 2292, 556},
      {"royal", 7472478548066315526ull, 1768, 1402, 332},
      {"longest", 1781460988695558665ull, 5446, 155, 9},
      {"two ends", 10137642022067014014ull, 0, 2, 2},
  };
  MoveList scratch;
  for (int k = 0; k < 5; ++k) {
    fractal_test::Fnv h;
    Pin got{want[k].name, 0, 0, 0, 0};
    const auto feed = [&](const GameState& s) {
      const ClauseAnswer a = find_turn_by_clauses(s, kFinderConflicts, scratch);
      for (const char c : a.turn ? text_of(*a.turn, s.multiverse().even()) : std::string("none")) h.feed(c);
      h.feed(static_cast<long long>(a.conflicts));
      h.feed(static_cast<long long>(a.played));
      got.conflicts += a.conflicts;
      got.played += a.played;
      if (a.turn) ++got.turns;
    };
    if (k == 0) {
      for (std::uint64_t seed = 1; seed <= 500; ++seed) feed(woven_position(seed, kKings));
    } else if (k == 1) {
      for (std::uint64_t seed = 1; seed <= 1000; ++seed) feed(woven_position(seed, kFives));
    } else if (k == 2) {
      for (std::uint64_t seed = 1; seed <= 400; ++seed) feed(royal_position(seed));
    } else if (k == 3) {
      for (const Pos& p : longest_searches()) feed(p.state);
    } else {
      feed(end_of(kGame46));
      feed(end_of(kGame920));
    }
    std::printf("  clause pin: %s: hash %llu, conflicts %llu, played %llu, turns %llu\n", got.name, static_cast<unsigned long long>(h.h),
                static_cast<unsigned long long>(got.conflicts), static_cast<unsigned long long>(got.played),
                static_cast<unsigned long long>(got.turns));
    CHECK_EQ(h.h, want[k].hash);
    CHECK_EQ(got.conflicts, want[k].conflicts);
    CHECK_EQ(got.played, want[k].played);
    CHECK_EQ(got.turns, want[k].turns);
  }
}

// ==== 16. The clause search in the search ===============================================================

namespace {

constexpr Weave kBothKings{5, 3, 4, 3, 2, 40, 40};

// Three mandatory boards or four and no kings (wide_position), and the position of 11 whose legal turns are of two
// moves; each for both colours, where a generator of one node stops before a turn.
std::vector<Pos> several_mandatory_boards() {
  std::vector<Pos> out;
  const auto add = [&out](const std::string& name, const GameState& s) {
    if (stops_before_a_turn(s)) out.push_back({name, s});
    const GameState swapped = fractal_test::colour_swapped(s);
    if (stops_before_a_turn(swapped)) out.push_back({name + ", the colours exchanged", swapped});
  };
  add("held by a bishop", two_mandatory_boards(Held::ByABishop));
  for (std::uint64_t seed = 301; seed < 307; ++seed) {
    add("wide position " + std::to_string(seed), wide_position(3 + static_cast<int>(seed % 2), static_cast<int>(seed % 3), seed));
  }
  return out;
}

// Roots whose generator, at one node, stops before a turn, and where no one move is a turn, so that the finder's
// clause search answers: several_mandatory_boards(), and drawn positions with kings of both colours - of 1,500,
// every one whose turn leaves the opponent in need of the clause search too, in check or not, and the first twenty
// of the rest.
const std::vector<Pos>& clause_roots() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out = several_mandatory_boards();
    MoveList scratch;
    const auto asks = [&scratch](const GameState& s) { return find_turn(s, nullptr, SearchBudget::nodes(1), scratch); };
    std::size_t others = 0;
    for (std::uint64_t seed = 1; seed <= 1500; ++seed) {
      const GameState s = woven_position(seed, kBothKings);
      const FoundTurn f = asks(s);
      if (f.step != FinderStep::Clauses) continue;
      const std::optional<GameState> next = replayed(s, *f.turn);
      if (next && asks(*next).step != FinderStep::Clauses && ++others > 20) continue;
      if (stops_before_a_turn(s)) out.push_back({"woven position " + std::to_string(seed), s});
    }
    return out;
  }();
  return all;
}

// The searches of those roots: every generator and detector at one node and no retry, depth 2 without quiescence (the root and
// an inner node have the finder's turn alone) and depth 1 with it (the root, and a q-node in check).
SearchOptions clause_options(bool quiescence, TurnFinderUse use) {
  SearchOptions o = starved(quiescence ? small_quiescence() : small_options(true));
  o.root_detector_retries = 0;
  o.turn_finder = use;
  return o;
}
constexpr int clause_depth(bool quiescence) { return quiescence ? 1 : 2; }

// One number of such searches and what they counted, over roots that no turn finder chose: several_mandatory_boards()
// and the first 150 drawn positions whose generator stops, with a turn or without. The finder's own counters are
// among them, the ones it had when it was two steps, without the clause search.
std::uint64_t two_step_pin(TurnFinderUse use, const std::function<void(SearchOptions&)>& change) {
  std::vector<Pos> roots = several_mandatory_boards();
  for (std::uint64_t seed = 1; seed <= 150; ++seed) {
    const GameState s = woven_position(seed, kBothKings);
    if (stops_before_a_turn(s)) roots.push_back({"woven position " + std::to_string(seed), s});
  }
  fractal_test::Fnv h;
  for (const Pos& p : roots) {
    for (const bool quiescence : {false, true}) {
      SearchOptions o = clause_options(quiescence, use);
      if (change) change(o);
      const SearchOutcome out = run_search(boot(), p.state, clause_depth(quiescence), o).out;
      feed_outcome(h, out, p.state.multiverse().even());
      const fractal::SearchCounters& c = out.counters;
      for (const std::uint64_t v : {c.finder_calls, c.finder_one_move, c.finder_generator, c.finder_proofs, c.finder_unanswered,
                                    c.finder_failed, c.finder_nodes_spent, c.finder_root_turns}) {
        h.feed(static_cast<long long>(v));
      }
    }
  }
  return h.h;
}

}  // namespace

TEST(search_finder_a_turn_of_its_clause_search_is_a_nodes_one_turn) {
  // Asked before the detector and after it, with the clause search and without. check_finder_nodes reads every
  // node: the turn is find_turn's own there, replayed (the child searched is the position it leads to), one turn
  // searched and a lower bound at most; and every counter, by the step that answered and by the dead ends met.
  FinderNodes with[2];
  FinderNodes without[2];
  std::size_t searches = 0;
  for (const Pos& p : clause_roots()) {
    for (const TurnFinderUse use : kBothUses) {
      for (const bool quiescence : {false, true}) {
        for (const std::uint64_t limit : {kFinderConflicts, kNoClauses}) {
          SearchOptions o = clause_options(quiescence, use);
          o.turn_finder_conflicts = limit;
          const Run run = run_search(boot(), p.state, clause_depth(quiescence), o);
          ++searches;
          const std::string where = p.name + (quiescence ? ", quiescence, " : ", ") + fractal::turn_finder_use_name(use) + ", limit " +
                                    std::to_string(limit);
          FinderNodes& tally = (limit > 0 ? with : without)[use == TurnFinderUse::BeforeDetector ? 1 : 0];
          const std::size_t before = tally.root_clauses + tally.inner_clauses + tally.q_clauses;
          check_finder_nodes(run, 0, o, where, tally);
          check_nodes(run.nodes, 0, where, 0, 99);
          const fractal::SearchCounters& c = run.out.counters;
          CHECK_EQ(c.finder_clauses, std::uint64_t{tally.root_clauses + tally.inner_clauses + tally.q_clauses - before});
          CHECK(run.out.result.bound == Bound::Lower || run.out.result.bound == Bound::None);
          if (limit == 0) {
            CHECK_EQ(c.finder_clauses + c.finder_conflicts_met, std::uint64_t{0});
            continue;
          }
          CHECK_EQ(c.finder_root_turns, std::uint64_t{1});
          CHECK(run.nodes.back().rep.finder_turn);
          CHECK(run.out.turn_from == fractal::RootTurn::Witness);
          if (!run.out.turn || !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
        }
      }
    }
  }
  for (int k = 0; k < 2; ++k) {
    std::printf(
        "  finder's clause search, asked %s the detector: its turn at %zu roots, %zu inner nodes and %zu q-nodes in check, %llu dead ends; "
        "left out, %zu, %zu and %zu turns of the other steps, %zu nodes unanswered\n",
        k == 0 ? "after" : "before", with[k].root_clauses, with[k].inner_clauses, with[k].q_clauses,
        static_cast<unsigned long long>(with[k].dead_ends), without[k].root_turns, without[k].inner_turns, without[k].q_turns,
        without[k].unanswered);
  }
  std::printf("  %zu searches of %zu roots\n", searches, clause_roots().size());
  for (const FinderNodes& t : with) {
    CHECK(t.root_clauses > 50);
    CHECK(t.inner_clauses > 10);
    CHECK(t.q_clauses > 5);
    CHECK(t.dead_ends > t.root_clauses + t.inner_clauses + t.q_clauses);  // more than the turns it found, each played
    CHECK_EQ(t.unanswered, std::size_t{0});
  }
}

TEST(search_finder_without_its_clause_search_is_the_finder_of_two_steps) {
  // Recorded on 31 December 2026 from commit 7f3eb6d, whose finder had no clause search, by this file's own
  // functions.
  struct Want {
    TurnFinderUse use;
    std::uint64_t hash;
  };
  const Want want[] = {{TurnFinderUse::AfterDetector, 4221862797129829054ull}, {TurnFinderUse::BeforeDetector, 13662407828226437218ull}};
  for (const Want& w : want) {
    const std::uint64_t got = two_step_pin(w.use, [](SearchOptions& o) { o.turn_finder_conflicts = kNoClauses; });
    std::printf("  the finder of two steps, %s: hash %llu\n", fractal::turn_finder_use_name(w.use), static_cast<unsigned long long>(got));
    CHECK_EQ(got, w.hash);
    CHECK(two_step_pin(w.use, {}) != w.hash);  // with it, another finder
  }
}

TEST(search_finder_a_clause_search_stopped_by_its_limit_leaves_the_detector_as_with_it_off) {
  // No turn of one move, a clause search that needs more dead ends than it may meet, and the finder's generator at
  // one node, with no turn of step 4's either: nothing found. The search is the one with the finder off, but for its
  // counters, among them the dead ends met, conflicts and turns played together: step 2's, the limit itself, and step
  // 4's, which has as many again. With the limit it needs, the node is answered.
  constexpr std::uint64_t kFew = 3;
  std::size_t compared = 0;
  std::size_t again = 0;  // of those, the ones where step 4 met dead ends too
  std::uint64_t played = 0;
  MoveList scratch;
  for (std::uint64_t seed = 1; seed <= 120; ++seed) {
    const GameState s = woven_position(seed, kKings);
    const SearchBudget one = SearchBudget::nodes(1 + count_moves(s));
    const FoundTurn few = find_turn(s, nullptr, one, scratch, kFew);
    const FoundTurn enough = find_turn(s, nullptr, one, scratch);
    if (few.step != FinderStep::None || enough.step != FinderStep::Clauses || !stops_before_a_turn(s)) continue;
    ++compared;
    const std::string where = "woven position " + std::to_string(seed);
    const ClauseAnswer second = find_turn_by_clauses(s, kFew, scratch);
    CHECK(second.stopped);
    CHECK_EQ(second.conflicts + second.played, kFew);
    played += second.played;
    check_answer(s, few, where, kFew);
    const std::uint64_t met = few.conflicts + few.played;
    CHECK(met >= kFew && met <= 2 * kFew);
    again += met > kFew ? 1 : 0;
    const auto run_with = [&](TurnFinderUse use, std::uint64_t limit) {
      SearchOptions o = starved(small_options(true));
      o.root_detector_retries = 2;
      o.turn_finder = use;
      o.turn_finder_conflicts = limit;
      o.turn_finder_nodes = 1;
      return run_search(boot(), s, 1, o).out;
    };
    const SearchOutcome off = run_with(TurnFinderUse::Off, kFew);
    for (const TurnFinderUse use : kBothUses) {
      SearchOutcome got = run_with(use, kFew);
      CHECK_EQ(got.counters.finder_unanswered, std::uint64_t{1});
      CHECK_EQ(got.counters.finder_clauses, std::uint64_t{0});
      CHECK_EQ(got.counters.finder_conflicts_met, met);
      got.counters = without_finder(got.counters);
      if (!same(got, off)) t5d_test::record_failure(__FILE__, __LINE__, where + ": another search than with the finder off");
      const SearchOutcome answered = run_with(use, enough.conflicts + enough.played);
      CHECK_EQ(answered.counters.finder_unanswered, std::uint64_t{0});
      CHECK_EQ(answered.counters.finder_clauses, std::uint64_t{1});
      CHECK_EQ(answered.counters.finder_conflicts_met, enough.conflicts + enough.played);
      CHECK_EQ(answered.counters.finder_nodes_spent, std::uint64_t{0});
      CHECK(answered.turn == enough.turn);
    }
  }
  std::printf("  finder: %zu roots whose clause search stopped at %llu dead ends, with %llu turns played in all, step 4 meeting more at "
              "%zu: the search as with the finder off\n",
              compared, static_cast<unsigned long long>(kFew), static_cast<unsigned long long>(played), again);
  CHECK(compared > 5);
  CHECK(played > 0 && played < kFew * compared);  // of both kinds
}

TEST(search_finder_gives_the_ends_of_two_self_play_games_a_turn) {
  // The two ends of 15 as roots, the generator and the detector stopped: with the finder off no turn, as the games
  // had it; with it, its clause search's.
  for (const char* game : {kGame46, kGame920}) {
    const GameState s = end_of(game);
    REQUIRE(stops_before_a_turn(s));
    const SearchOutcome off = run_search(boot(), s, 1, clause_options(false, TurnFinderUse::Off)).out;
    CHECK(!off.turn.has_value());
    CHECK(off.turn_from == fractal::RootTurn::None);
    for (const TurnFinderUse use : kBothUses) {
      const SearchOutcome on = run_search(boot(), s, 1, clause_options(false, use)).out;
      REQUIRE(on.turn.has_value());
      CHECK(replayed(s, *on.turn).has_value());
      CHECK(on.turn_from == fractal::RootTurn::Witness);
      CHECK(on.result.bound == Bound::Lower || on.result.bound == Bound::None);
      CHECK_EQ(on.counters.finder_clauses, std::uint64_t{1});
      CHECK_EQ(on.counters.finder_root_turns, std::uint64_t{1});
    }
  }
}

// ==== 17. New timelines one after another (turn_finder.hpp, step 4) =====================================

namespace {

// Step 3 stopped at once: the budget under which step 4 is asked wherever steps 1 and 2 find nothing. (A generator of one
// node can end only where there is nothing to generate.)
const SearchBudget kOneNode = SearchBudget::nodes(1);

// The last position of game 584 of the same 1,000, played with a turn finder of three steps, none of which finds a turn:
// it takes seven new timelines and a move on a board that the seventh wakes behind the present.
constexpr const char* kGame584 =
    "size 5x5 odd fen [k*qbnr*/p*p*p*p*p*/5/P*P*P*P*P*/K*QBNR*:0:1:w] moves (0T1)d2d3 submit (0T1)b4b3 submit (0T2)a2b3 submit "
    "(0T2)a4b3 submit (0T3)c2b3 submit (0T3)c4b3 submit (0T4)c1d2 submit (0T4)c5b4 submit (0T5)d2b4 submit (0T5)b5b4 submit "
    "(0T6)b1(0T5)c1 submit (0T6)b4e1 (1T5)b5a4 submit (1T6)a1(0T7)b1 submit (0T7)e1(0T6)e1 (1T6)d5(0T6)d3 submit (-2T7)a1b1 "
    "(-1T7)d3e4 (0T8)d3e4 (1T7)b1(0T6)c1 submit (0T8)e5e4 (1T7)b4d2 (-1T7)e1(0T6)d1 (2T6)b4(0T4)d2 (-2T7)d3(-1T7)d1 submit "
    "(-5T8)e4d5Q (-3T7)e1d1 (-1T8)d1(-3T7)d1 (-4T5)d1(-3T7)d1 (2T7)d1(0T7)e1 (0T9)d1(0T7)e1 (-2T8)d1(-2T7)d3 submit (-5T8)e5d5 "
    "(-4T5)e4d3 (-2T8)b4e1 (0T9)e4e2 (2T7)e4d3 (4T7)b4e1 (5T7)e4d3 (7T7)e4d3 (-3T7)d5(-5T8)d5 (3T7)b4(1T7)d2 (6T7)d5(7T7)d3 "
    "(-1T8)b4(1T6)d2 submit (-9T7)c1d2 (-8T8)e2d3 (-4T6)e2d3 (-1T9)e4d5Q (2T8)e2d3 (4T8)d3e4 (5T8)e2d3 (7T8)e2d3 (3T8)e1(4T8)e1 "
    "(-7T8)d1(-5T8)e1 (6T8)d1(4T8)e1 (-3T8)d1(-3T7)d1 submit (-9T7)b4d2 (-8T8)e4d3 (-7T8)d2c1 (-3T8)e4d3 (-1T9)e5d5 (2T8)e5e1 "
    "(3T8)e4d3 (4T8)e1d1 (5T8)e5e1 (6T8)e4d3 (8T8)e4d3 (10T8)e4d3 (11T7)b4e1 (-4T6)d5(-5T8)d5 (7T8)d5(7T7)d3 (9T8)d1(7T7)d1 submit "
    "(-12T8)d3b4 (-7T9)e1(-6T9)e1 (-3T9)e2d3 (3T9)d1(5T9)e1 (6T9)e1(4T9)d1 (7T9)e1e5 (8T9)e2d3 (10T9)e2d3 (11T8)d1e1 "
    "(-8T9)d1(-6T9)e1 (-4T7)b1(-6T9)d1 (-9T8)d1(-7T8)d2 (-11T8)d1(-9T8)d2 (2T9)b1(4T9)d1 (9T9)e1(11T8)e1 submit (-12T8)a5b4 "
    "(-8T9)e5e1 (2T9)e1c1 (3T9)d3e2 (4T9)e5e4 (8T9)e5(7T9)e5 (10T9)e5e1 (11T8)e4d3 (13T9)e1d1 (14T8)b4d2 (15T8)e4d3 (16T9)e5e4 "
    "(17T8)e4d3 (-11T8)a5(-12T8)b4 (-9T8)d2(-9T7)d1 (-7T9)c1(-7T8)c1 (-6T9)d1(-8T8)d1 (-4T7)d2(1T7)d2 (5T9)d5(7T9)e5 "
    "(6T9)e5(7T9)e5 (9T9)d5(7T9)e5 (12T9)d1(10T9)e1 (-3T9)b4(0T6)e1 submit (-22T7)a1b1 (-20T10)a1b1 (-16T9)e1d1 (-15T9)e1d1 "
    "(-14T8)b1a1 (-13T9)e2e3 (-12T9)e1d1 (-11T9)e1c1 (-10T9)a1b1 (-6T10)e1(-8T10)e1 (-5T9)a1b1 (-4T8)a1b1 (-3T10)a1b1 "
    "(-2T9)b1(-1T10)b1 (0T10)b1c1 (2T10)a1(3T10)b1 (4T10)a1b1 (5T10)a1b1 (6T10)a1b1 (7T10)a1b1 (8T10)a1b1 (9T10)a1b1 (10T10)a1b1 "
    "(11T9)a1b1 (12T10)a1b1 (15T9)d1(13T10)d1 (16T10)a1b1 (17T9)a1b1 (-21T10)a1(-20T10)b1 (-19T10)a1(-20T10)b1 "
    "(-18T10)a1(-19T10)b1 (-17T8)c1(-16T9)c1 submit (-22T7)e1d1 (-21T10)e1(-19T10)d1 (-20T10)e5d3 (-18T10)e5d3 (-17T8)d2e1 "
    "(-16T9)e4d3 (-15T9)c1d1 (-8T10)b4e1 (0T10)e2b2 (4T10)e4e2 (6T10)d3e2 (10T10)e1d1 (11T9)d3e2 (12T10)b4e1 (13T10)e5e2 "
    "(15T9)d3e2 (16T10)e4e2 (17T9)d3e2 (18T10)e5d3 (19T10)e5d3 (-13T9)b4(-12T8)b4 (-12T9)b4(-12T8)b4 (-11T9)b4(-12T8)b4 "
    "(-10T9)d1(-8T8)d1 (-6T10)d5(-5T8)d5 (-5T9)d5(-5T8)d5 (-4T8)c5(-5T8)d5 (-2T9)e1(1T6)b1 (-1T10)d5(-1T9)d5 (2T10)c1(2T9)c1 "
    "(3T10)e2(4T9)e2 (7T10)e5(7T9)e5 (8T10)d5(7T10)d3 (9T10)b4(6T7)e1 (21T9)d1(19T10)d1 submit (-22T8)b1(-22T7)b1 submit "
    "(22T7)e1d1 (-22T8)d5(-22T7)d3 submit";

// A turn start of a seeded draw where most of Black's timelines are INACTIVE and one new timeline is seldom enough. An odd
// game, White to move, the present at half-turn 4. Timeline 0, White's first and perhaps more of White's stand there
// without a white piece: each is due, and is moved on only by a piece that arrives. White's pieces, half of them rooks,
// stand on the other timelines, a few in the present and most at half-turn 6, ahead of it: from there a rook reaches no
// board of half-turn 4 but its own timeline's, which is history, and the board it makes, of half-turn 5, frees none.
// Black has from two to `most` + 2 inactive timelines. Waking one does what its last board says: nothing, where Black is
// to move ahead of the present; the turn may end, where Black is to move at half-turn 3, behind it (T12); a board more is
// due, where White is to move in the present or at half-turn 2, with a white piece on it or without; or a board more may be
// moved on, where White is to move ahead of the present. A board of half-turn 2 below a last one of half-turn 3 is full of
// White's knights, so that no piece goes there. Kings are drawn on every other board; the colours are exchanged for every
// other seed. Whether play could reach one is not asked: the rules read the boards alone.
struct Sleepers {
  int side = 4;
  int most = 6;
  int kings = 25;   // the boards that have a white king, of a hundred drawn
  int enemies = 1;  // Black's pieces on a board, at most
  int own = 2;      // White's pieces on a board that has any, at most
  int behind = 15;  // of a hundred inactive timelines after the first, those that end at half-turn 3
  int due = 15;     // ... and those that end in the present or behind it with White to move
};

GameState sleeping_position(std::uint64_t seed, const Sleepers& w, const RuleOptions& rules = {}) {
  t5d_test::Rng rng(seed * 15485863 + 29);
  const BoardSize size{w.side, w.side};
  const auto put = [&](BoardBuilder& b, Piece p) {
    for (int tries = 0; tries < 20; ++tries) {
      // The rank first, apart: the order in which a call's arguments are drawn is the compiler's.
      const int rank = rng.below(w.side);
      const int s = make_square(rng.below(w.side), rank);
      if (!b.at(s).empty()) continue;
      b.put(s, p);
      return;
    }
  };
  const PieceKind own[] = {PieceKind::Rook, PieceKind::Rook, PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight, PieceKind::Queen};
  const PieceKind enemy[] = {PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight, PieceKind::Queen};
  const auto board = [&](bool white) {
    BoardBuilder b(size);
    if (rng.chance(w.kings)) put(b, pc(PieceKind::King, W));
    if (white) {
      for (int n = 1 + rng.below(w.own); n > 0; --n) put(b, pc(own[rng.below(6)], W));
    }
    for (int n = rng.below(w.enemies + 1); n > 0; --n) put(b, pc(enemy[rng.below(4)], B));
    return b.publish();
  };
  const auto stuck = [&]() {
    BoardBuilder b(size);
    put(b, pc(PieceKind::Knight, B));
    return b.publish();
  };
  const auto full = [&]() {
    BoardBuilder b(size);
    for (int s = 0; s < w.side * w.side; ++s) b.put(make_square(s % w.side, s / w.side), pc(PieceKind::Knight, W));
    return b.publish();
  };
  Multiverse mv(size, false);
  const auto add = [&](int position, int first, const std::vector<int>& kinds) {  // 0: no white piece but a king; 1: some; 2: stuck; 3: full
    NewTimeline nt;
    nt.position = position;
    nt.first_half_turn = first;
    if (position != 0) {
      nt.creator = position > 0 ? W : B;
      nt.creation_order = position > 0 ? position : -position;
    }
    for (const int kind : kinds) nt.boards.push_back(kind == 2 ? stuck() : kind == 3 ? full() : board(kind == 1));
    mv.add_timeline(std::move(nt));
  };
  add(0, 4, {2});
  const int whites = 1 + rng.below(3);
  const int blacks = whites + 3 + rng.below(w.most + 1);
  for (int k = 1; k <= whites; ++k) {
    if (k == 1 || rng.chance(50)) {
      add(k, 3, {0, 2});
    } else if (rng.chance(50)) {
      add(k, 5, {0});
    } else {
      add(k, 5, {0, 1});
    }
  }
  for (int k = 1; k <= blacks; ++k) {
    const int draw = rng.below(100);
    const bool later = k > whites + 2;  // the first inactive one, -(whites + 2), is neither behind nor due
    if (k <= whites + 1) {
      if (draw < 20) {
        add(-k, 4, {1});
      } else if (draw < 40) {
        add(-k, 4, {1, 0});
      } else {
        add(-k, 4, {0, 0, 1});
      }
    } else if (later && draw < w.behind) {
      add(-k, 2, {3, 0});
    } else if (later && draw < w.behind + w.due) {
      const int first = rng.chance(60) ? 4 : 2;
      add(-k, first, {rng.chance(70) ? 1 : 0});
    } else if (draw < 65) {
      add(-k, 4, {0, 0});
    } else {
      add(-k, 4, {0, 0, 1});
    }
  }
  mv.set_to_move(W);
  const GameState s(std::move(mv), rules);
  return seed % 2 == 0 ? s : fractal_test::colour_swapped(s);
}

// The draws the cases below read: few pieces; more kings and attackers; larger boards with more timelines asleep; and the
// fewest of both, most of whose legal turns can be listed.
constexpr Sleepers kFew{};
constexpr Sleepers kAttacked{4, 6, 40, 2, 2, 20, 10};
constexpr Sleepers kMany{5, 12, 15, 1, 2, 8, 12};
constexpr Sleepers kShort{4, 0, 25, 1, 1, 50, 10};

// the_rook_of_one_second by a seeded draw, on 4x4 boards: a move back to half-turn 2 ends the turn, and its new board, a copy
// with Black's pieces, often attacks White's kings on the boards of half-turn 3 from the first place and not from a later one.
// White has made one to three timelines, each with a king or two at half-turn 3. A rook stands on each of Black's active
// ones, one more than White's: on -1 at half-turn 4, due, with two or three black pieces on its board of half-turn 2; and on
// the others at half-turn 6, ahead of the present. One to three more are inactive, with boards of half-turns 4 to 7. The boards
// of half-turns 4 and 6 that a rook can jump to from the start have a black piece each: no two are alike, so that turns that
// lead to one position are one turn. The colours are exchanged for every other seed.
GameState back_position(std::uint64_t seed) {
  t5d_test::Rng rng(seed * 32452843 + 17);
  const BoardSize size{4, 4};
  const auto board = [&](const std::vector<Piece>& pieces) {
    BoardBuilder b(size);
    for (const Piece p : pieces) {
      for (int tries = 0; tries < 20; ++tries) {
        const int rank = rng.below(4);
        const int s = make_square(rng.below(4), rank);
        if (!b.at(s).empty()) continue;
        b.put(s, p);
        break;
      }
    }
    return b.publish();
  };
  const auto black = [&](int n) {
    const PieceKind kinds[] = {PieceKind::Queen, PieceKind::Bishop, PieceKind::Knight, PieceKind::Rook};
    std::vector<Piece> pieces;
    for (int i = 0; i < n; ++i) pieces.push_back(pc(kinds[rng.below(4)], B));
    return board(pieces);
  };
  const Piece rook = pc(PieceKind::Rook, W);
  const Piece king = pc(PieceKind::King, W);
  const BoardRef empty = board({});
  Multiverse mv(size, false);
  mv.add_timeline(NewTimeline{0, 4, {black(1)}, std::nullopt, 0, std::nullopt});
  const int whites = 1 + rng.below(3);
  const int asleep = 1 + rng.below(3);
  for (int k = 1; k <= whites; ++k) {
    mv.add_timeline(NewTimeline{k, 3, {rng.chance(70) ? board({king, king}) : board({king}), black(1), empty}, W, k, std::nullopt});
  }
  for (int k = 1; k <= whites + 1 + asleep; ++k) {
    NewTimeline nt{-k, 4, {}, B, k, std::nullopt};
    if (k > whites + 1) {
      nt.boards = {black(1), empty, black(1), empty};
    } else if (k == 1) {
      nt.first_half_turn = 2;
      nt.boards = {black(2 + rng.below(2)), empty, board({rook})};
    } else {
      nt.first_half_turn = 6;
      nt.boards = {board({rook})};
    }
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(W);
  const GameState s(std::move(mv));
  return seed % 2 == 0 ? s : fractal_test::colour_swapped(s);
}

// One finder's whole answer against another's.
bool same_found(const FoundTurn& a, const FoundTurn& b) {
  return a.turn == b.turn && a.none == b.none && a.step == b.step && a.tried == b.tried && a.whole == b.whole && a.conflicts == b.conflicts &&
         a.played == b.played && a.asked == b.asked && a.nodes == b.nodes && a.stopped == b.stopped &&
         a.failed == b.failed;
}

}  // namespace

TEST(search_finder_new_timelines_by_hand_where_one_is_not_enough) {
  // only_new_timelines, worked out by hand at its definition: every legal turn has one new timeline for each rook, so
  // steps 1 and 2 find none, and step 4 does as soon as step 3 stops. Its twin has no turn, and step 4 says nothing of it.
  MoveList scratch;
  std::size_t answered = 0;
  for (int n = 2; n <= 7; ++n) {
    for (const Woken woken : {Woken::Blacks, Woken::Stuck, Woken::Free}) {
      for (const bool swapped : {false, true}) {
        const GameState white = only_new_timelines(n, woken);
        const GameState s = swapped ? fractal_test::colour_swapped(white) : white;
        const std::string where = std::to_string(n) + " new timelines, " +
                                  (woken == Woken::Blacks ? "the last board woken Black's"
                                   : woken == Woken::Stuck ? "the last board woken stuck"
                                                           : "the last board woken free to move") +
                                  (swapped ? ", the colours exchanged" : "");
        REQUIRE_EQ(s.mandatory_count(), n + 1);
        REQUIRE_EQ(s.inactive_timelines().size(), static_cast<std::size_t>(n));
        const std::size_t moves = static_cast<std::size_t>(n) + (woken == Woken::Free ? 1 : 0);
        if (n <= 3) {
          // Every legal turn, listed.
          const Neutral neutral;
          TurnGenerator gen(s, neutral, TurnUnit::Actions, SearchBudget::nodes(100000));
          std::size_t legal = 0;
          while (std::optional<GeneratedTurn> t = gen.next()) {
            ++legal;
            CHECK_EQ(new_timelines_in(t->moves), static_cast<std::size_t>(n));
            CHECK_EQ(t->moves.size(), moves);
          }
          REQUIRE(gen.exhausted());
          if (n == 2) CHECK_EQ(legal, std::size_t{woken == Woken::Stuck ? 0u : 4u});
          CHECK_EQ(legal > 0, woken != Woken::Stuck);
        }
        REQUIRE(!one_move_by_hand(s, nullptr).turn.has_value());
        const ClauseAnswer second = find_turn_by_clauses(s, kFinderConflicts, scratch);
        CHECK(!second.turn.has_value() && !second.stopped);
        const FoundTurn f = find_turn(s, nullptr, kOneNode, scratch);
        check_answer(s, f, where);
        const FoundTurn left_out = find_turn(s, nullptr, kOneNode, scratch, kNoClauses);
        check_answer(s, left_out, where + ", step 4 left out", kNoClauses);
        CHECK(left_out.step == FinderStep::None);
        if (woken == Woken::Stuck) {
          REQUIRE(detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(100000)).verdict == Outcome::Stalemate);
          CHECK(!f.turn.has_value() && !f.none && f.stopped && f.step == FinderStep::None);
          // The proof is step 3's, when it ends.
          const FoundTurn proven = find_turn(s, nullptr, SearchBudget::nodes(1000), scratch);
          check_answer(s, proven, where + ", proven");
          CHECK(proven.none && proven.step == FinderStep::Generator);
          continue;
        }
        ++answered;
        CHECK(f.step == FinderStep::Timelines);
        REQUIRE(f.turn.has_value());
        CHECK_EQ(f.turn->size(), moves);
        CHECK_EQ(new_timelines_in(*f.turn), static_cast<std::size_t>(n));
        // Step 3 is asked first, and answers when it has the nodes.
        if (n <= 3) {
          const FoundTurn third = find_turn(s, nullptr, SearchBudget::nodes(3000), scratch);
          check_answer(s, third, where + ", step 3");
          CHECK(third.step == FinderStep::Generator);
          CHECK(third.turn == find_turn(s, nullptr, SearchBudget::nodes(3000), scratch, kNoClauses).turn);
          CHECK_EQ(third.conflicts + third.played, second.conflicts + second.played);
        }
        // Its moves are tried in step 1's order: whichever new timeline scores most is the first it makes.
        MoveList all;
        generate_moves(s, all);
        for (const Move& m : all) {
          if (!m.branching()) continue;
          const GivenScorer first([](int) { return 0.0; }, [&m](const Move& x) { return x == m ? 1.0 : 0.0; });
          const FoundTurn told = find_turn(s, &first, kOneNode, scratch);
          check_answer(s, told, where + ", one new timeline scored first");
          CHECK(told.step == FinderStep::Timelines);
          if (told.turn && !(told.turn->front() == m)) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": the first made is not the one scored first, " + text_of({m}, false));
          }
        }
      }
    }
  }
  std::printf("  step 4 by hand: %zu positions where from 2 to 7 new timelines are needed answered, and their twins without a turn said nothing of\n",
              answered);
  CHECK_EQ(answered, std::size_t{24});
}

TEST(search_finder_new_timelines_by_hand_where_the_first_or_the_last_must_be_one_move) {
  // the_rook_of_two_first and the_rook_of_one_second, worked out at their definitions, each legal turn listed; with the
  // colours exchanged too, and whichever move that makes a timeline scored first.
  struct Case {
    const char* name;
    GameState s;
    std::size_t turns;  // the legal turns by the positions they lead to
    Move first;         // begins every legal turn, or ends it
    bool ends;
  };
  MoveList scratch;
  const auto from = [&scratch](const GameState& s, int timeline) {  // the move of `timeline` that makes a timeline by itself
    generate_moves(s, scratch);
    std::optional<Move> found;
    for (const Move& m : scratch) {
      if (!m.branching() || m.from_timeline != timeline) continue;
      REQUIRE(!found.has_value());
      found = m;
    }
    REQUIRE(found.has_value());
    return *found;
  };
  const GameState two = the_rook_of_two_first();
  const GameState second = the_rook_of_one_second();
  const Case cases[] = {
      {"the rook of -2 first", two, 2, from(two, -2), false},
      {"the rook of -1 second", second, 1, from(second, -1), true},
  };
  std::size_t asked = 0;
  for (const Case& c : cases) {
    const Neutral neutral;
    TurnGenerator gen(c.s, neutral, TurnUnit::Successors, SearchBudget::nodes(100000));
    std::size_t legal = 0;
    while (std::optional<GeneratedTurn> t = gen.next()) {
      ++legal;
      CHECK_EQ(t->moves.size(), std::size_t{2});
      CHECK_EQ(new_timelines_in(t->moves), std::size_t{2});
    }
    REQUIRE(gen.exhausted());
    CHECK_EQ(legal, c.turns);
    // By itself the move leaves nothing due, or not: a royal can be taken after it where it must come last.
    GameState alone = c.s;
    alone.apply(c.first);
    CHECK_EQ(alone.obligations_met(), c.ends);
    CHECK_EQ(royals_safe(alone), !c.ends);
    for (const bool swapped : {false, true}) {
      const GameState s = swapped ? fractal_test::colour_swapped(c.s) : c.s;
      MoveList all;
      generate_moves(s, all);
      const auto look = [&](const TurnScorer* order, const std::string& where) {
        const FoundTurn f = find_turn(s, order, kOneNode, scratch);
        check_answer(s, f, where);
        CHECK(f.step == FinderStep::Timelines);
        ++asked;
        if (!f.turn || f.turn->size() != 2) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": " + (f.turn ? "a turn of another length" : "no turn"));
        } else if (!swapped && !((c.ends ? f.turn->back() : f.turn->front()) == c.first)) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": another move " + (c.ends ? "last" : "first"));
        }
      };
      const std::string name = std::string(c.name) + (swapped ? ", the colours exchanged" : "");
      look(nullptr, name);
      for (const Move& m : all) {
        if (!m.branching()) continue;
        const GivenScorer scored([](int) { return 0.0; }, [&m](const Move& x) { return x == m ? 1.0 : 0.0; });
        look(&scored, name + ", " + text_of({m}, false) + " scored first");
      }
    }
  }
  std::printf("  step 4 by hand: two positions where one new timeline must come first, or last, asked %zu times\n", asked);
}

TEST(search_finder_new_timelines_go_on_when_the_clause_searches_are_used_up) {
  // only_new_timelines for more of them than step 4 has clause searches: each new timeline takes a board that was due, so each
  // asks for one. The (n-1)-th gives the n-th new timeline itself, with the pawn's move where one is needed. At n = 17 it is
  // the sixteenth, and at n = 18 there is none left for it: the turn that new timelines alone end is found all the same, and
  // the one that needs the pawn is not.
  static_assert(fractal::kFinderSearches == 16);
  MoveList scratch;
  for (const int n : {8, 16, 17, 18}) {
    for (const Woken woken : {Woken::Blacks, Woken::Free}) {
      const GameState s = only_new_timelines(n, woken);
      const std::string where = std::to_string(n) + " new timelines" + (woken == Woken::Free ? " and a pawn's move" : "");
      const FoundTurn f = find_turn(s, nullptr, kOneNode, scratch);
      check_answer(s, f, where);
      CHECK_EQ(f.asked, static_cast<std::uint64_t>(std::min(n - 1, 16)));
      if (n == 18 && woken == Woken::Free) {
        CHECK(!f.turn.has_value());
        // The turn it misses: the new timelines of the other position, and the pawn's move.
        std::optional<std::vector<Move>> turn = find_turn(only_new_timelines(n, Woken::Blacks), nullptr, kOneNode, scratch).turn;
        REQUIRE(turn.has_value());
        generate_moves(s, scratch);
        const auto pawns = std::find_if(scratch.begin(), scratch.end(), [n](const Move& m) { return m.from_timeline == -2 * n; });
        REQUIRE(pawns != scratch.end());
        turn->push_back(*pawns);
        CHECK(replayed(s, *turn).has_value());
        continue;
      }
      CHECK(f.step == FinderStep::Timelines);
      REQUIRE(f.turn.has_value());
      CHECK_EQ(new_timelines_in(*f.turn), static_cast<std::size_t>(n));
      CHECK_EQ(f.turn->size(), static_cast<std::size_t>(n) + (woken == Woken::Free ? 1 : 0));
    }
  }
}

TEST(search_finder_new_timelines_give_the_end_of_a_self_play_game_its_turn) {
  // Game 584's end: alone, under every limit from 0 to past the need; and as a root whose generator and detector stop.
  const GameState s = end_of(kGame584);
  REQUIRE_EQ(s.playable_timelines().size(), std::size_t{57});
  REQUIRE_EQ(s.mandatory_count(), 2);
  MoveList scratch;
  const ClauseAnswer second = find_turn_by_clauses(s, kFinderConflicts, scratch);
  CHECK(!second.turn.has_value() && !second.stopped);
  const std::uint64_t budget = SearchOptions{}.turn_finder_nodes + count_moves(s);  // the search's
  const FoundTurn three = find_turn(s, nullptr, SearchBudget::nodes(budget), scratch, kNoClauses);
  check_answer(s, three, "game 584, step 4 left out", kNoClauses);
  CHECK(three.stopped && !three.turn.has_value());
  const FoundTurn f = find_turn(s, nullptr, SearchBudget::nodes(budget), scratch);
  check_answer(s, f, "game 584");
  CHECK(f.step == FinderStep::Timelines);
  REQUIRE(f.turn.has_value());
  CHECK_EQ(f.turn->size(), std::size_t{8});
  CHECK_EQ(new_timelines_in(*f.turn), std::size_t{7});
  CHECK_EQ(f.nodes, three.nodes);
  // What the turn does (T11, T12): the seventh new timeline puts the present back to a board of the mover's own, on a
  // timeline of the opponent's that was inactive, and that board is the only one due. The move on it ends the turn.
  {
    std::vector<Move> made;
    std::vector<Move> others;
    for (const Move& m : *f.turn) (m.branching() ? made : others).push_back(m);
    REQUIRE_EQ(others.size(), std::size_t{1});
    GameState g = s;
    for (const Move& m : made) {
      CHECK(g.present() == s.present() && !g.obligations_met());
      g.apply(m);
    }
    CHECK(g.present() < s.present());
    CHECK((g.mandatory_timelines() == std::vector<int>{others.front().from_timeline}));
    const std::vector<int>& asleep = s.inactive_timelines();
    CHECK(std::find(asleep.begin(), asleep.end(), others.front().from_timeline) != asleep.end());
    CHECK(*s.multiverse().timeline(others.front().from_timeline)->creator() == opposite(s.to_move()));
    g.apply(others.front());
    CHECK(g.obligations_met());
  }
  // The same again, the scratch list full of another position's moves.
  MoveList other;
  generate_moves(wide_position(4, 6, 7), other);
  CHECK(same_found(f, find_turn(s, nullptr, SearchBudget::nodes(budget), other)));
  const std::uint64_t second_needs = second.conflicts + second.played;
  const std::uint64_t needs = std::max(second_needs, f.conflicts + f.played - second_needs);
  std::optional<std::uint64_t> least;
  for (std::uint64_t limit = 0; limit <= needs + 3; ++limit) {
    const FoundTurn got = find_turn(s, nullptr, kOneNode, scratch, limit);
    check_answer(s, got, "game 584, limit " + std::to_string(limit), limit);
    CHECK(got.step == FinderStep::Timelines || got.step == FinderStep::None);
    if (limit == 0) CHECK(got.step == FinderStep::None);
    if (got.turn && !least) least = limit;
    if (limit > needs) {
      CHECK(got.turn == f.turn);
      CHECK_EQ(got.conflicts, f.conflicts);
      CHECK_EQ(got.played, f.played);
    }
  }
  REQUIRE(least.has_value());
  std::printf("  the end of game 584: %zu moves, a turn of %zu with %zu new timelines after %llu conflicts and %llu turns played, from a limit of "
              "%llu on\n",
              count_moves(s), f.turn->size(), new_timelines_in(*f.turn), static_cast<unsigned long long>(f.conflicts),
              static_cast<unsigned long long>(f.played), static_cast<unsigned long long>(*least));

  // The search: with the finder off no turn, as with a finder of three steps in the game; with it step 4's.
  REQUIRE(stops_before_a_turn(s));
  const SearchOutcome off = run_search(boot(), s, 1, clause_options(false, TurnFinderUse::Off)).out;
  CHECK(!off.turn.has_value() && off.turn_from == fractal::RootTurn::None);
  for (const TurnFinderUse use : kBothUses) {
    SearchOptions o = clause_options(false, use);
    const Run run = run_search(boot(), s, 1, o);
    const std::string where = std::string("game 584's end as a root, ") + fractal::turn_finder_use_name(use);
    FinderNodes tally;
    check_finder_nodes(run, 0, o, where, tally);
    check_nodes(run.nodes, 0, where, 0, 99);
    const SearchOutcome& on = run.out;
    REQUIRE(on.turn.has_value());
    CHECK(replayed(s, *on.turn).has_value());
    CHECK(on.turn_from == fractal::RootTurn::Witness);
    CHECK(on.result.bound == Bound::Lower || on.result.bound == Bound::None);
    CHECK_EQ(on.counters.finder_timelines, std::uint64_t{1});
    CHECK_EQ(on.counters.finder_generator + on.counters.finder_clauses + on.counters.finder_one_move, std::uint64_t{0});
    CHECK_EQ(on.counters.finder_root_turns, std::uint64_t{1});
    CHECK_EQ(on.counters.finder_unanswered, std::uint64_t{0});
    CHECK_EQ(tally.root_timelines, std::size_t{1});
    // Its two steps left out, it is unanswered again.
    o.turn_finder_conflicts = kNoClauses;
    const SearchOutcome without = run_search(boot(), s, 1, o).out;
    CHECK(!without.turn.has_value());
    CHECK_EQ(without.counters.finder_unanswered, std::uint64_t{1});
    CHECK_EQ(without.counters.finder_timelines, std::uint64_t{0});
  }
}

TEST(search_finder_new_timelines_on_positions_with_many_inactive_timelines) {
  // sleeping_position's draws and back_position's, each asked with step 3 stopped at once. A turn of step 4's: legal; out of
  // step 2's reach, which had found none; and leading to a position that a legal turn leads to, where all of those can be
  // listed. Where not, the detector's word: never a turn where it proves there is none. No turn of step 4's is no claim: `none`
  // is step 3's alone (check_answer), and the positions where a turn was there for it to find are counted. With nodes enough
  // step 3 answers first, and as without steps 2 and 4.
  struct Tally {
    std::size_t positions = 0;
    std::size_t earlier = 0;  // answered by step 1, 2 or 3
    std::size_t turns = 0;    // answered by step 4
    std::size_t several = 0;  // ... with three new timelines or more
    std::size_t most = 0;     // ... with the most
    std::size_t ended = 0;    // ... whose last move would end the turn by itself but for a royal to be taken
    std::size_t held = 0;     // ... held to every legal turn
    std::size_t witnessed = 0;  // ... or to the detector, which has a turn too
    std::size_t nothing = 0;  // unanswered
    std::size_t rightly = 0;  // ... and there is no turn
    std::size_t missed = 0;   // ... and there is one
    std::size_t third = 0;    // with nodes enough step 3 answers
  } tally;
  MoveList scratch;
  MoveList at_start;
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const auto look = [&](const GameState& s, const std::string& name) {
    const auto fail = [&](const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, name + ": " + what); };
    REQUIRE(!s.obligations_met());
    const fractal::OptionScorer own(s, ov, fractal::ScoreRole::Root);
    REQUIRE(own.fits());
    const TurnScorer* order = ++tally.positions % 2 == 0 ? nullptr : &own;
    const FoundTurn f = find_turn(s, order, kOneNode, scratch);
    check_answer(s, f, name);
    if (!f.stopped) {
      ++tally.earlier;
      return;
    }
    const ClauseAnswer second = find_turn_by_clauses(s, kFinderConflicts, scratch);
    // Every legal turn, by the positions they lead to.
    std::vector<std::pair<std::uint64_t, GameState>> reached;
    const Neutral neutral;
    TurnGenerator gen(s, neutral, TurnUnit::Successors, SearchBudget::nodes(2000));
    while (std::optional<GeneratedTurn> t = gen.next()) reached.emplace_back(t->result.zobrist(), t->result);
    const bool listed = gen.exhausted();
    const Outcome verdict = listed ? (reached.empty() ? Outcome::Stalemate : Outcome::Ongoing)
                                   : detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(20000)).verdict;
    if (f.turn) {
      ++tally.turns;
      const std::size_t made = new_timelines_in(*f.turn);
      if (made > 2) ++tally.several;
      tally.most = std::max(tally.most, made);
      GameState alone = s;
      if (f.turn->back().branching() && is_pseudo_legal(s, f.turn->back(), at_start)) {
        alone.apply(f.turn->back());
        if (alone.obligations_met()) ++tally.ended;
      }
      generate_moves(s, at_start);
      if (!second.stopped && in_reach(*f.turn, at_start)) fail("a turn in step 2's reach, which had found none");
      const std::optional<GameState> next = replayed(s, *f.turn);
      if (listed) {
        ++tally.held;
        if (!next || std::none_of(reached.begin(), reached.end(),
                                  [&](const auto& r) { return r.first == next->zobrist() && r.second == *next; })) {
          fail("a turn that leads where no legal turn does");
        }
      } else if (verdict == Outcome::Ongoing) {
        ++tally.witnessed;
      } else if (verdict != Outcome::Unknown) {
        fail("a turn where the detector proves there is none");
      }
    } else {
      ++tally.nothing;
      if (verdict == Outcome::Checkmate || verdict == Outcome::Stalemate) ++tally.rightly;
      if (verdict == Outcome::Ongoing) ++tally.missed;
    }
    const SearchBudget enough = SearchBudget::nodes(1000);
    const FoundTurn three = find_turn(s, order, enough, scratch, kNoClauses);
    if (three.stopped) return;
    ++tally.third;
    const FoundTurn whole = find_turn(s, order, enough, scratch);
    check_answer(s, whole, name + ", with nodes enough");
    if (whole.step != FinderStep::Generator || whole.turn != three.turn || whole.none != three.none || whole.nodes != three.nodes ||
        whole.conflicts != second.conflicts || whole.played != second.played) {
      fail("another answer than step 3's, which was asked first");
    }
  };
  for (std::uint64_t seed = 1; seed <= 500; ++seed) look(sleeping_position(seed, kFew), "asleep, few pieces, " + std::to_string(seed));
  for (std::uint64_t seed = 1; seed <= 400; ++seed) look(sleeping_position(seed, kAttacked), "asleep, attacked, " + std::to_string(seed));
  for (std::uint64_t seed = 1; seed <= 200; ++seed) look(sleeping_position(seed, kMany), "asleep, many, " + std::to_string(seed));
  for (std::uint64_t seed = 1; seed <= 300; ++seed) look(sleeping_position(seed, kShort), "asleep, short, " + std::to_string(seed));
  const Tally asleep = tally;
  for (std::uint64_t seed = 1; seed <= 1000; ++seed) look(back_position(seed), "back, " + std::to_string(seed));
  for (const Tally& t : {asleep, tally}) {
    std::printf(
        "  step 4: %zu drawn positions, %zu answered by an earlier step; %zu turns, %zu of three new timelines or more and one of %zu, %zu "
        "whose last move ends one by itself but for a royal, %zu held to every legal turn and %zu more where the detector has one; nothing "
        "at %zu, where %zu have no turn and %zu have one; step 3 first at %zu\n",
        t.positions, t.earlier, t.turns, t.several, t.most, t.ended, t.held, t.witnessed, t.nothing, t.rightly,
        t.missed, t.third);
  }
  CHECK(asleep.turns > 200);
  CHECK(asleep.several > 100);
  CHECK(asleep.most > 7);
  CHECK(asleep.held > 30);
  CHECK(asleep.witnessed > 100);
  CHECK(asleep.rightly > 300);
  CHECK(asleep.missed > 0);  // it is no proof
  CHECK(asleep.missed < asleep.turns / 10);
  CHECK(asleep.third > 200);
  CHECK(tally.ended - asleep.ended > 40);  // back_position's: turns that the clause search gives after the first new timeline
}

TEST(search_finder_new_timelines_a_limit_bounds_them_and_from_the_need_on_changes_nothing) {
  // Steps 2 and 4 each have the limit to themselves (check_answer). At 0 neither is asked. A smaller limit than step 4
  // needs may cost its turn or give another, always a legal one; from past what either needs on, the answer is the same,
  // dead end by dead end, and the same twice.
  std::size_t swept = 0;
  std::size_t limits = 0;
  std::size_t lost = 0;     // limits under which a turn is lost
  std::size_t another = 0;  // ... and under which it is another
  MoveList scratch;
  MoveList full;
  generate_moves(wide_position(4, 6, 7), full);
  const auto look = [&](const GameState& s, const std::string& name) {
    const SeededScorer scorer(swept + 1);
    const TurnScorer* order = swept % 2 == 0 ? nullptr : &scorer;
    const FoundTurn whole = find_turn(s, order, kOneNode, scratch);
    if (!whole.stopped) return;
    ++swept;
    MoveList other = full;
    if (!same_found(whole, find_turn(s, order, kOneNode, other))) t5d_test::record_failure(__FILE__, __LINE__, name + ": not the same twice");
    const ClauseAnswer second = find_turn_by_clauses(s, kFinderConflicts, scratch);
    REQUIRE(!second.stopped);
    const std::uint64_t second_needs = second.conflicts + second.played;
    const std::uint64_t needs = std::max(second_needs, whole.conflicts + whole.played - second_needs);
    for (std::uint64_t limit = 0; limit <= std::min<std::uint64_t>(needs + 2, 60); ++limit) {
      ++limits;
      const std::string where = name + ", limit " + std::to_string(limit) + " of " + std::to_string(needs);
      const FoundTurn got = find_turn(s, order, kOneNode, scratch, limit);
      check_answer(s, got, where, limit);
      if (limit == 0 && got.step != FinderStep::None) t5d_test::record_failure(__FILE__, __LINE__, where + ": a step not left out");
      if (limit > needs && !same_found(got, whole)) t5d_test::record_failure(__FILE__, __LINE__, where + ": another answer than with no limit");
      if (limit == 0 || !whole.turn) continue;
      if (!got.turn) {
        ++lost;
      } else if (got.turn != whole.turn) {
        ++another;
      }
    }
  };
  for (int n = 2; n <= 4; ++n) look(only_new_timelines(n, Woken::Free), std::to_string(n) + " new timelines by hand");
  for (std::uint64_t seed = 1; seed <= 150; ++seed) look(sleeping_position(seed, kFew), "asleep, few pieces, " + std::to_string(seed));
  for (std::uint64_t seed = 1; seed <= 100; ++seed) look(sleeping_position(seed, kAttacked), "asleep, attacked, " + std::to_string(seed));
  std::printf("  step 4: %zu positions under %zu limits; a limit too small lost the turn %zu times and gave another %zu times\n", swept, limits,
              lost, another);
  CHECK(swept > 100);
  CHECK(lost > 0);
  CHECK(another > 0);
}

TEST(search_finder_new_timelines_a_royal_that_can_be_taken_can_be_for_the_rest_of_the_turn) {
  // Why step 4 lets a move go for good once a royal can be taken after it: a turn changes no board that stands (T2), so a
  // capture of a royal that is there after some of its moves is there after the rest of them. Held on random turns, capture
  // by capture, under the default rules and each other reading, but for one: when a slide crosses places with no board
  // (Q18), a later move may set a board with a piece on it in its way. There step 4 can miss a turn, and no more.
  std::vector<RuleOptions> rulesets = t5d_test::every_ruleset();
  std::size_t walks = 0;
  std::size_t attacked = 0;
  std::size_t kept = 0;
  std::size_t stopped = 0;  // captures that a later move stopped, under Q18's other reading
  MoveList moves;
  for (const RuleOptions& r : rulesets) {
    for (std::uint64_t seed = 1; seed <= 100; ++seed) {
      for (const bool woven : {false, true}) {
        const GameState s = woven ? woven_position(seed, kKings, r) : sleeping_position(seed, kAttacked, r);
        t5d_test::Rng rng(seed * 2 + (woven ? 1 : 0));
        ++walks;
        GameState g = s;
        std::vector<RoyalCapture> before;
        while (g.may_move()) {
          generate_moves(g, moves);
          if (moves.empty()) break;
          g.apply(moves[static_cast<std::size_t>(rng.below(static_cast<int>(moves.size())))]);
          std::vector<RoyalCapture> now;
          for_each_royal_capture(g.multiverse(), g.rules(), opposite(s.to_move()), g.inactive_timelines(), [&now](const RoyalCapture& c) {
            now.push_back(c);
            return false;
          });
          REQUIRE_EQ(now.empty(), royals_safe(g));
          for (const RoyalCapture& c : before) {
            if (std::find(now.begin(), now.end(), c) != now.end()) {
              ++kept;
            } else if (r.sliders_cross_void) {
              ++stopped;
            } else {
              t5d_test::record_failure(__FILE__, __LINE__,
                                       describe(r) + ", seed " + std::to_string(seed) + ": a royal that could be taken no longer can");
            }
          }
          before = std::move(now);
        }
        if (!before.empty()) ++attacked;
      }
    }
  }
  std::printf("  %zu random turns under %zu readings of the rules, %zu of them with a royal that can be taken: %zu captures still there a move "
              "later, and %zu stopped by one where slides cross places with no board\n",
              walks, rulesets.size(), attacked, kept, stopped);
  CHECK(attacked > 1000);
  CHECK(kept > 1000);
  CHECK(stopped > 0);
}

TEST(search_finder_new_timelines_under_every_reading_of_the_rules_give_a_legal_turn_or_none) {
  // Each alternative of t5d/rules.hpp, one at a time, and the ones on turns and activity together with Q18's, as in 15 but
  // for Q5's: what step 4 answers is a legal turn or nothing, it never throws, and it never answers where the detector
  // proves there is no turn. Where every active board of the mover's is due (Q5), no new timeline frees one, and step 4 is
  // left the turns whose boards take two new timelines or more to move on: seldom in sleeping_position's draws, so
  // woven_position's are read there. And more draws where play on an inactive timeline wakes it (Q3), which one move does.
  std::vector<RuleOptions> rulesets = t5d_test::alternative_rulesets();
  RuleOptions together;
  together.activation = ActivationRule::Consecutive;
  together.play_activates = true;
  together.moves_after_shift = false;
  together.reactivation = Reactivation::Deferred;
  together.sliders_cross_void = true;
  together.inactive_history_is_destination = false;
  rulesets.push_back(together);
  MoveList scratch;
  std::size_t asked = 0;
  std::size_t turns = 0;
  std::size_t fewest = std::numeric_limits<std::size_t>::max();
  std::size_t mated = 0;
  for (const RuleOptions& r : rulesets) {
    std::size_t here = 0;
    const bool all_due = r.mandatory == MandatoryBoards::AllActive;
    const std::uint64_t seeds = all_due ? 600 : r.play_activates ? 240 : 80;
    for (std::uint64_t seed = 1; seed <= seeds; ++seed) {
      const GameState s = all_due ? woven_position(seed, kKings, r) : sleeping_position(seed, seed % 3 == 0 ? kAttacked : kFew, r);
      const std::string name = describe(r) + ", seed " + std::to_string(seed);
      REQUIRE(!s.obligations_met());
      const FoundTurn f = find_turn(s, nullptr, kOneNode, scratch);
      check_answer(s, f, name);
      if (!f.stopped) continue;
      ++asked;
      if (f.turn) ++here;
      const Outcome verdict = detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(2000)).verdict;
      if (verdict != Outcome::Checkmate && verdict != Outcome::Stalemate) continue;
      ++mated;
      if (f.turn) t5d_test::record_failure(__FILE__, __LINE__, name + ": a turn where the detector proves there is none");
    }
    turns += here;
    fewest = std::min(fewest, here);
  }
  std::printf("  step 4: %zu other readings of the rules, asked at %zu positions: %zu turns, all legal, %zu at least under each; the detector "
              "proves %zu without one\n",
              rulesets.size(), asked, turns, fewest, mated);
  CHECK_EQ(rulesets.size(), std::size_t{27});
  CHECK(turns > 400);
  CHECK(fewest > 4);
  CHECK(mated > 400);
}

TEST(search_finder_new_timelines_pins_answers_and_dead_ends) {
  // Step 4's turn and the dead ends of the finder's two clause searches at every position below, in one number, and their
  // sums; and the clause searches that step 4 asked for: recorded from this implementation. A move tried in another order, an
  // attempt fewer or from another place, or a clause search asked more often than the due boards change, or once the limit is
  // met, shows here first.
  struct Pin {
    const char* name;
    std::uint64_t hash;
    std::uint64_t conflicts;
    std::uint64_t played;
    std::uint64_t turns;
    std::uint64_t asked;
  };
  const Pin want[] = {
      {"asleep, few pieces", 8822753652868400367ull, 4447, 337, 269, 1428},
      {"asleep, few pieces, scored", 14079395087515874165ull, 4105, 336, 268, 1409},
      {"asleep, attacked", 5619382850147650734ull, 5729, 432, 141, 903},
      {"asleep, many, scored", 751576816182386992ull, 1442, 87, 85, 569},
      {"by hand, and a game's end", 4220694430922450688ull, 110, 16, 13, 124},
      {"asleep, attacked, a limit of 3", 1670432432877782122ull, 875, 193, 145, 780},
      {"back, scored", 15502875338716849388ull, 3191, 1502, 260, 1117},
  };
  MoveList scratch;
  for (int k = 0; k < 7; ++k) {
    fractal_test::Fnv h;
    Pin got{want[k].name, 0, 0, 0, 0, 0};
    const auto feed = [&](const GameState& s, const TurnScorer* order, std::uint64_t limit = kFinderConflicts) {
      const FoundTurn f = find_turn(s, order, kOneNode, scratch, limit);
      if (!f.stopped) return;
      for (const char c : f.turn ? text_of(*f.turn, s.multiverse().even()) : std::string("none")) h.feed(c);
      h.feed(static_cast<long long>(f.conflicts));
      h.feed(static_cast<long long>(f.played));
      got.conflicts += f.conflicts;
      got.played += f.played;
      got.asked += f.asked;
      if (f.turn) ++got.turns;
    };
    if (k == 0) {
      for (std::uint64_t seed = 1; seed <= 1000; ++seed) feed(sleeping_position(seed, kFew), nullptr);
    } else if (k == 1) {
      for (std::uint64_t seed = 1; seed <= 1000; ++seed) {
        const SeededScorer scorer(seed);
        feed(sleeping_position(seed, kFew), &scorer);
      }
    } else if (k == 2) {
      for (std::uint64_t seed = 1; seed <= 1000; ++seed) feed(sleeping_position(seed, kAttacked), nullptr);
    } else if (k == 3) {
      for (std::uint64_t seed = 1; seed <= 400; ++seed) {
        const SeededScorer scorer(seed);
        feed(sleeping_position(seed, kMany), &scorer);
      }
    } else if (k == 5) {
      for (std::uint64_t seed = 1; seed <= 1000; ++seed) feed(sleeping_position(seed, kAttacked), nullptr, 3);
    } else if (k == 6) {
      for (std::uint64_t seed = 1; seed <= 4000; ++seed) {
        const SeededScorer scorer(seed);
        feed(back_position(seed), &scorer);
      }
    } else {
      for (int n = 2; n <= 7; ++n) {
        for (const Woken woken : {Woken::Blacks, Woken::Stuck, Woken::Free}) feed(only_new_timelines(n, woken), nullptr);
      }
      feed(end_of(kGame584), nullptr);
    }
    std::printf("  step 4 pin: %s: hash %llu, conflicts %llu, played %llu, turns %llu, asked %llu\n", got.name,
                static_cast<unsigned long long>(h.h), static_cast<unsigned long long>(got.conflicts),
                static_cast<unsigned long long>(got.played), static_cast<unsigned long long>(got.turns),
                static_cast<unsigned long long>(got.asked));
    CHECK_EQ(h.h, want[k].hash);
    CHECK_EQ(got.conflicts, want[k].conflicts);
    CHECK_EQ(got.played, want[k].played);
    CHECK_EQ(got.turns, want[k].turns);
    CHECK_EQ(got.asked, want[k].asked);
  }
}

TEST(search_finder_a_turn_of_new_timelines_is_a_nodes_one_turn) {
  // At roots, asked before the detector and after it: check_finder_nodes reads every node, as for the clause search's turns
  // (16). The finder's generator has its move count and one node more, seldom enough.
  FinderNodes roots[2];
  std::size_t searches = 0;
  std::uint64_t named = 0;
  std::vector<Pos> cases;
  for (int n = 2; n <= 4; ++n) {
    cases.push_back({std::to_string(n) + " new timelines by hand", only_new_timelines(n, Woken::Blacks)});
    cases.push_back({std::to_string(n) + " new timelines by hand, and stuck", only_new_timelines(n, Woken::Stuck)});
  }
  for (std::uint64_t seed = 1; seed <= 250; ++seed) {
    const GameState s = sleeping_position(seed, seed % 2 == 0 ? kFew : kAttacked);
    if (stops_before_a_turn(s)) cases.push_back({"asleep " + std::to_string(seed), s});
  }
  for (const Pos& p : cases) {
    for (const TurnFinderUse use : kBothUses) {
      SearchOptions o = clause_options(false, use);
      o.turn_finder_nodes = 1;
      const Run run = run_search(boot(), p.state, 1, o);
      ++searches;
      const std::string where = p.name + ", " + fractal::turn_finder_use_name(use);
      check_finder_nodes(run, 0, o, where, roots[use == TurnFinderUse::BeforeDetector ? 1 : 0]);
      check_nodes(run.nodes, 0, where, 0, 99);
      const NodeReport& root = run.nodes.back().rep;
      // Counted under its own name (check_finder_nodes reads the field).
      for (const auto& [name, value] : fractal::named_counters(run.out.counters)) {
        if (std::string(name) == "finder_timelines") named += value;
      }
      CHECK_EQ(run.out.turn.has_value(), root.finder_turn);
      if (run.out.turn && !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
      CHECK(root.finder_turn || root.verdict || run.out.result.bound == Bound::None);
    }
  }
  // Below the root and at a q-node in check: one_turn_before_new_timelines, whose root's generator is whole and whose
  // children's throw, with a detector that stops. After Qb5-b2 White is in check and only two new timelines help.
  const GameState before = one_turn_before_new_timelines();
  GameState check = before;
  fractal_test::play_on(check, 0, "b5", "b2");
  check.submit();
  REQUIRE(in_check(check));
  const Listed all = list_turns(check, 100000, 100000);
  REQUIRE(all.exhausted);
  REQUIRE_EQ(all.legal, std::size_t{4});  // the four turns of only_new_timelines(2)
  REQUIRE_EQ(all.reach, std::size_t{0});
  const auto children = std::make_shared<const std::vector<GameState>>(successors_with_a_turn(before));
  REQUIRE(std::any_of(children->begin(), children->end(), [&check](const GameState& s) { return s == check; }));
  FinderNodes below;
  for (const TurnFinderUse use : kBothUses) {
    for (const bool quiescence : {false, true}) {
      SearchOptions o = quiescence ? small_quiescence() : small_options(false);
      o.turn_finder = use;
      o.turn_finder_nodes = 1;
      const Run run = run_search(boot(), before, clause_depth(quiescence), o, unproven_at(children));
      ++searches;
      const std::string where = std::string("one turn before, ") + (quiescence ? "quiescence, " : "") + fractal::turn_finder_use_name(use);
      const std::size_t was = below.inner_timelines + below.q_timelines;
      check_finder_nodes(run, 0, o, where, below);
      check_nodes(run.nodes, 0, where, 0, 99);
      CHECK_EQ(run.out.counters.finder_timelines, std::uint64_t{below.inner_timelines + below.q_timelines - was});
      const auto node = std::find_if(run.nodes.begin(), run.nodes.end(), [&check](const NodeLog& n) { return n.state == check; });
      REQUIRE(node != run.nodes.end());
      CHECK(node->rep.finder_turn && node->rep.ply == 1 && (node->rep.q > 0) == quiescence);
      CHECK(node->rep.result.bound == Bound::Lower || node->rep.result.bound == Bound::None);
    }
  }
  std::printf(
      "  finder's new timelines: %zu searches; its turn at %zu and %zu roots (after, before the detector), %zu and %zu left unanswered; %zu "
      "inner nodes and %zu q-nodes in check\n",
      searches, roots[0].root_timelines, roots[1].root_timelines, roots[0].unanswered, roots[1].unanswered, below.inner_timelines,
      below.q_timelines);
  CHECK_EQ(named, std::uint64_t{roots[0].root_timelines + roots[0].inner_timelines + roots[1].root_timelines + roots[1].inner_timelines});
  for (const FinderNodes& t : roots) {
    CHECK(t.root_timelines > 30);
    CHECK(t.unanswered > 30);
  }
  CHECK(below.inner_timelines > 1);
  CHECK(below.q_timelines > 1);
  CHECK_EQ(below.unanswered, std::size_t{0});
}

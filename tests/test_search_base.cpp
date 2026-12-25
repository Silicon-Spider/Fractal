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
// aspiration, no PVS. The hint of the band cases is packed sub-moves, as the table keeps it.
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
#include "fractal/evaluator.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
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

// tests/test_search_neutral.cpp - the tests of NEUTRAL BOARDS (include/fractal/search.hpp, "Neutral boards"; docs/SPEC.md
// 5.3; NT3; docs/gates/G1c-travel-and-checks.md).
//
// New code, written for Fractal from the spec's text, the header's definitions and the rulebook. It reads the copied
// engine through its public headers and the search's shared test header (tests/search_reference.hpp); it implements no
// rule, and takes no position or test from any other implementation or engine.
//
// THE CASES
//  1. The two switches: on by default, off in plain() and under set_heuristics(false), and each held by the table's tag, so
//     that a bound table refuses a search with one changed.
//  2. The scores: what every option of every playable board scores under each of the four settings, with branches last
//     (search.hpp) off and on, with history, with killers and with neither, at the root's role and below it; two worked
//     positions, one for each thing the header says the switches are for; the turns' sums read back, in order, and the same
//     set of turns under every setting; and no sub-move's rank changed.
//  3. The search: the root's turns in its scorer's order; and in a search that deepens, with history and killers as they
//     stand, those of the nodes of depth one and of quiescence's nodes in check.
//  4. NM15: with both on, and branches last too, the root's value is plain minimax's and every node's claim is true.
// The heuristics' suite (tests/test_search_heuristics.cpp) lists both switches in its option and tag cases, and holds every
// claim of the search with every switch at its default.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "evalshare.hpp"
#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "relation_games.hpp"
#include "sanitiser_sample.hpp"
#include "search_reference.hpp"
#include "t5d/board.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using namespace t5d;
using namespace fractal_search_test;
using fractal::BandLayout;
using fractal::HistoryTable;
using fractal::KillerSlots;
using fractal::NeutralBoards;
using fractal::OptionScorer;
using fractal::OrderingValues;
using fractal::QuietOrder;
using fractal::ScoreRole;
using fractal::SumReading;
using fractal::TableTag;
using fractal::TranspositionTable;

namespace {

struct Switch {
  const char* name;
  bool SearchOptions::*field;
  bool TableTag::HeuristicsTag::*held;
};
constexpr Switch kSwitches[] = {
    {"neutral_landing", &SearchOptions::neutral_landing, &TableTag::HeuristicsTag::neutral_landing},
    {"neutral_optional", &SearchOptions::neutral_optional, &TableTag::HeuristicsTag::neutral_optional},
};

constexpr int kSettings = 4;  // of the two switches: bit 0 the landing's, bit 1 the optional boards'
constexpr int kBothOn = 3;
NeutralBoards setting(int bits) { return NeutralBoards{(bits & 1) != 0, (bits & 2) != 0}; }

// The positions of the scorer's cases: the search's own small ones, those with several mandatory and optional boards
// (no royal on them), and turn starts of seeded games of the standard set-up, which branch and hold royals.
const std::vector<Pos>& order_positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out = positions();
    out.push_back({"three boards, one optional", wide_position(2, 1, 11)});
    out.push_back({"four mandatory boards", wide_position(4, 0, 21)});
    out.push_back({"five boards, three optional", wide_position(2, 3, 22)});
    for (const std::uint64_t seed : {601u, 602u, 603u, 604u}) add_seeded_game(out, "Standard", seed, 10);
    return out;
  }();
  return all;
}

// A history full of small numbers, and killers made from the position's own quiet moves.
HistoryTable some_history(const MoveList& moves, Colour mover, int most) {
  HistoryTable h;
  std::uint64_t x = 77;
  for (const Move& m : moves) {
    x = mix(x);
    h.update(mover, m, static_cast<int>(x % 41) - 20, most);
  }
  return h;
}
KillerSlots some_killers(const MoveList& moves) {
  KillerSlots k;
  std::vector<Move> quiet;
  for (const Move& m : moves) {
    if (!m.capture() && !m.promotes()) quiet.push_back(m);
  }
  if (quiet.size() >= 4) {
    k.record(std::vector<Move>{quiet[quiet.size() / 2]}, 4);
    k.record(std::vector<Move>{quiet[quiet.size() / 4], quiet.back()}, 4);
  }
  return k;
}

// What the main scorer is given: 0, no history and no killers (one quiet level); 1, history; 2, history and killers.
QuietOrder order_of(int kind, const HistoryTable& h, const KillerSlots& k, NeutralBoards neutral) {
  QuietOrder q;
  q.neutral = neutral;
  if (kind == 0) return q;
  q.history_max = 16384;
  q.levels = fractal::quiet_levels(true, q.history_max);
  q.history = &h;
  if (kind == 2) q.killers = &k;
  return q;
}

// Whether `m` lands on another playable board and so plays it as well: the arrival half of a jump.
bool lands_on_a_board(const GameState& s, const Move& m) {
  return m.jump() && !m.branching() && m.to_timeline != m.from_timeline && s.playable_by_mover(m.to_timeline);
}

// A turn's sum, board by board: the option each playable board plays.
std::int64_t sum_of(const GameState& s, const OptionScorer& scorer, const std::vector<Move>& turn) {
  std::int64_t sum = 0;
  for (const int p : s.playable_timelines()) {
    const auto leaves = std::find_if(turn.begin(), turn.end(), [&](const Move& m) { return m.from_timeline == p; });
    const auto lands = std::find_if(turn.begin(), turn.end(), [&](const Move& m) { return m.to_timeline == p && lands_on_a_board(s, m); });
    if (leaves != turn.end()) {
      sum += scorer.move_score(*leaves, p);
    } else if (lands != turn.end()) {
      sum += scorer.move_score(*lands, p);
    } else {
      sum += scorer.leave_score(p);
    }
  }
  return sum;
}

const OrderingValues& values() {
  static const OrderingValues v = fractal::ordering_values(boot());
  return v;
}

// The first turn of `turns` that `wanted` accepts, by its place; turns.size() for none.
std::size_t place_of(const std::vector<GeneratedTurn>& turns, const std::function<bool(const std::vector<Move>&)>& wanted) {
  for (std::size_t i = 0; i < turns.size(); ++i) {
    if (wanted(turns[i].moves)) return i;
  }
  return turns.size();
}

std::vector<GeneratedTurn> every_turn(const GameState& s, const OptionScorer& scorer) {
  std::vector<GeneratedTurn> out;
  TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(20000000));
  while (std::optional<GeneratedTurn> t = gen.next()) out.push_back(std::move(*t));
  REQUIRE(gen.exhausted());
  return out;
}

}  // namespace

// ==== 1. The switches ==================================================================================

TEST(neutral_both_switches_on_by_default_off_in_plain_and_with_the_heuristics_and_in_the_tables_tag) {
  const SearchOptions defaults;
  const SearchOptions plain = SearchOptions::plain();
  SearchOptions base;
  base.table_entries = 0;
  base.eval_cache = 64;
  const auto table = std::make_shared<TranspositionTable>(64);
  const Search first(net1(), base, {}, table);
  const TableTag bound = first.tag();
  for (const Switch& s : kSwitches) {
    CHECK(defaults.*s.field);
    CHECK(!(plain.*s.field));
    CHECK(bound.heuristics.*s.held);
    SearchOptions o;
    o.set_heuristics(false);
    if (o.*s.field) t5d_test::record_failure(__FILE__, __LINE__, std::string("set_heuristics(false) left on ") + s.name);
    o.set_heuristics(true);
    if (!(o.*s.field)) t5d_test::record_failure(__FILE__, __LINE__, std::string("set_heuristics(true) left off ") + s.name);
    SearchOptions changed = base;
    changed.*s.field = false;
    TableTag tag = Search(net1(), changed).tag();
    CHECK(!(tag.heuristics.*s.held));
    CHECK(!(tag == bound));
    tag.heuristics.*s.held = true;
    CHECK(tag == bound);  // that one field and no other
    CHECK_THROWS_AS(Search(net1(), changed, {}, table), std::invalid_argument);
  }
  // By name in the tool that times the evaluation (tools/bench/evalshare.*), beside the heuristics' switches: each its own.
  for (const Switch& asked : kSwitches) {
    const std::vector<std::string> args{"--records", "x", "--depth", "1", "--heuristics", "off", "--switches", asked.name};
    const SearchOptions got = fractal_evalshare::search_options(fractal_evalshare::read_settings(args));
    for (const Switch& s : kSwitches) CHECK_EQ(got.*s.field, s.name == asked.name);
  }
}

// ==== 2. The scores ======================================================================================

TEST(neutral_every_board_no_piece_moves_from_scores_as_its_switch_says_and_no_move_changes) {
  std::size_t left[2] = {0, 0};     // boards left: mandatory, optional
  std::size_t landed[2] = {0, 0};   // arrivals: on a mandatory board, on an optional one
  std::size_t moves_checked = 0;
  std::size_t twins = 0;
  for (const Pos& p : order_positions()) {
    const GameState& s = p.state;
    MoveList moves;
    generate_moves(s, moves);
    const HistoryTable history = some_history(moves, s.to_move(), 16384);
    const KillerSlots killers = some_killers(moves);
    for (int kind = 0; kind < 3; ++kind) {
      const std::int64_t neutral = kind == 0 ? 1 : 1 + 16384;
      for (const ScoreRole role : {ScoreRole::Root, ScoreRole::Below}) {
        for (const bool last : {false, true}) {  // branches last
          const OptionScorer without(s, values(), role, {}, order_of(kind, history, killers, {}), last);
          for (int bits = 0; bits < kSettings; ++bits) {
            const NeutralBoards on = setting(bits);
            const OptionScorer scorer(s, values(), role, {}, order_of(kind, history, killers, on), last);
            REQUIRE(scorer.fits());
            CHECK(scorer.layout() == without.layout());
            CHECK_EQ(scorer.neutral_score(), neutral);
            for (const int t : s.playable_timelines()) {
              const bool optional = !s.mandatory(t);
              const std::int64_t want = optional && on.optional ? neutral : 0;  // a mandatory board left: always 0
              if (scorer.leave_score(t) != want) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a board left scores otherwise");
              ++left[optional ? 1 : 0];
            }
            for (const Move& m : moves) {
              if (!s.playable_by_mover(m.from_timeline)) continue;
              if (scorer.move_score(m, m.from_timeline) != without.move_score(m, m.from_timeline)) {
                t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a move scores otherwise on the board it leaves");
              }
              ++moves_checked;
              if (!lands_on_a_board(s, m)) continue;
              const bool optional = !s.mandatory(m.to_timeline);
              const std::int64_t want = (optional ? on.optional : on.landing) ? neutral : 0;
              if (scorer.move_score(m, m.to_timeline) != want) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": an arrival scores otherwise");
              ++landed[optional ? 1 : 0];
              // Its J6 twin, which makes a timeline and plays no second board: scored where it leaves, as without the switches.
              Move twin = m;
              twin.flags = static_cast<std::uint8_t>(twin.flags | Move::kBranching);
              if (scorer.move_score(twin, twin.from_timeline) != without.move_score(twin, twin.from_timeline)) {
                t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a jump's twin scores otherwise on the board it leaves");
              }
              ++twins;
            }
          }
        }
      }
    }
  }
  std::printf("  %zu positions: %zu mandatory and %zu optional boards left, %zu and %zu arrivals, %zu moves and %zu twins unchanged\n",
              order_positions().size(), left[0], left[1], landed[0], landed[1], moves_checked, twins);
  CHECK(left[0] > 0 && left[1] > 0 && landed[0] > 0 && landed[1] > 0 && twins > 0);
}

namespace {

// White to move on two boards of the present, 0 and +1 (White's first branch, its first board Black's). `zero`, `one`:
// the two boards; `before`: the board of +1 a half-turn earlier.
GameState two_mandatory_boards(BoardRef zero, BoardRef before, BoardRef one) {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {std::move(zero)}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 1, {std::move(before), std::move(one)}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

}  // namespace

TEST(neutral_one_jump_that_plays_two_mandatory_boards_ties_with_two_quiet_moves) {
  // A rook on each of White's two mandatory boards. A rook's jump from one to the other plays both: a whole turn of one
  // move. Without neutral_landing it sums a quiet move's score below any turn of two quiet moves; with it the two are level.
  const BoardRef other = board_of({{"h5", pc(PieceKind::Knight, B)}});
  const GameState s = two_mandatory_boards(board_of({{"a1", pc(PieceKind::Rook, W)}, {"h8", pc(PieceKind::Knight, B)}}), other,
                                           board_of({{"d4", pc(PieceKind::Rook, W)}, {"h5", pc(PieceKind::Knight, B)}}));
  REQUIRE_EQ(s.mandatory_count(), 2);
  const HistoryTable none;
  const KillerSlots no_killers;
  const auto lone_jump = [&](const std::vector<Move>& t) { return t.size() == 1 && lands_on_a_board(s, t[0]) && !t[0].capture(); };
  const auto two_quiet = [](const std::vector<Move>& t) {
    return t.size() == 2 && std::none_of(t.begin(), t.end(), [](const Move& m) { return m.capture() || m.promotes(); });
  };
  std::map<bool, std::pair<double, double>> sums;  // by the switch: the lone jump's, and the best of two quiet moves
  for (const bool on : {false, true}) {
    const OptionScorer scorer(s, values(), ScoreRole::Root, {}, order_of(1, none, no_killers, NeutralBoards{on, false}));
    const std::vector<GeneratedTurn> turns = every_turn(s, scorer);
    const std::size_t jump = place_of(turns, lone_jump);
    const std::size_t two = place_of(turns, two_quiet);
    REQUIRE(jump < turns.size() && two < turns.size());
    sums[on] = {turns[jump].score, turns[two].score};
    if (!on) CHECK(two < jump);
  }
  CHECK_EQ(sums[false].first, 16385.0);
  CHECK_EQ(sums[false].second, 2 * 16385.0);
  CHECK_EQ(sums[true].first, sums[true].second);
  CHECK_EQ(sums[true].second, sums[false].second);
}

TEST(neutral_a_capture_on_an_optional_board_does_not_outrank_a_better_one_on_the_mandatory_board) {
  // White's mandatory board: a rook that can take a queen. Its optional board, ahead of the present: a knight that can
  // take a pawn. Without neutral_optional "knight takes pawn, and any quiet move" sums above "rook takes queen" by a quiet
  // move's score.
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {board_of({{"a1", pc(PieceKind::Rook, W)}, {"a7", pc(PieceKind::Queen, B)}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 4, {board_of({{"c3", pc(PieceKind::Knight, W)}, {"e4", pc(PieceKind::Pawn, B)}})}, B, 1, std::nullopt});
  mv.set_to_move(W);
  const GameState s(std::move(mv));
  REQUIRE(s.mandatory(0) && s.playable_by_mover(-1) && !s.mandatory(-1));
  const auto takes = [](const std::vector<Move>& t, PieceKind k) {
    std::size_t captures = 0;
    bool wanted = false;
    for (const Move& m : t) {
      if (!m.capture()) continue;
      ++captures;
      wanted = wanted || m.captured.kind() == k;
    }
    return captures == 1 && wanted;
  };
  const HistoryTable none;
  const KillerSlots no_killers;
  for (const bool on : {false, true}) {
    const OptionScorer scorer(s, values(), ScoreRole::Root, {}, order_of(1, none, no_killers, NeutralBoards{false, on}));
    const std::vector<GeneratedTurn> turns = every_turn(s, scorer);
    const std::size_t queen = place_of(turns, [&](const std::vector<Move>& t) { return t.size() == 1 && takes(t, PieceKind::Queen); });
    const std::size_t pawn = place_of(turns, [&](const std::vector<Move>& t) { return takes(t, PieceKind::Pawn); });
    REQUIRE(queen < turns.size() && pawn < turns.size());
    CHECK_EQ(queen < pawn, on);
    // Both captures at once still come first of all.
    CHECK_EQ(place_of(turns, [](const std::vector<Move>& t) { return t.size() == 2 && t[0].capture() && t[1].capture(); }), std::size_t{0});
  }
}

TEST(neutral_every_setting_yields_the_same_turns_each_sum_read_back_and_in_order) {
  std::size_t turns_read = 0;
  std::size_t moved = 0;  // settings that put some turn elsewhere
  std::size_t settings = 0;
  std::size_t taken = 0;
  for (const Pos& p : order_positions()) {
    const GameState& s = p.state;
    if (tree_size(s, 1, 1500) > 1500) continue;
    ++taken;
    MoveList moves;
    generate_moves(s, moves);
    const HistoryTable history = some_history(moves, s.to_move(), 16384);
    const KillerSlots killers = some_killers(moves);
    for (const bool last : {false, true}) {  // branches last
      std::vector<std::uint64_t> without;    // the successors' keys, in the order with both switches off
      std::multiset<std::uint64_t> without_set;
      for (int bits = 0; bits < kSettings; ++bits) {
        const OptionScorer scorer(s, values(), ScoreRole::Below, {}, order_of(2, history, killers, setting(bits)), last);
        REQUIRE(scorer.fits());
        std::vector<std::uint64_t> keys;
        std::optional<std::int64_t> before;
        for (const GeneratedTurn& t : every_turn(s, scorer)) {
          const std::optional<std::int64_t> sum = fractal::exact_integer(t.score);
          REQUIRE(sum.has_value());
          if (*sum != sum_of(s, scorer, t.moves)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a sum is not its boards' scores");
          SumReading want;
          for (const Move& m : t.moves) {
            if ((m.capture() && !(last && m.branching())) || m.promotes()) want.capture = true;
            else if (!s.mandatory(m.from_timeline)) ++want.optional_quiet;
          }
          if (!(scorer.layout().read(*sum) == want)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a sum that does not read back");
          if (want.optional_quiet > 0 ? *sum >= 0 : *sum < 0) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the candidate set's zero crossed");
          if (before && *sum > *before) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the turns out of order");
          before = *sum;
          keys.push_back(t.result.zobrist());
          ++turns_read;
        }
        if (bits == 0) {
          without = keys;
          without_set = std::multiset<std::uint64_t>(keys.begin(), keys.end());
        } else {
          if (std::multiset<std::uint64_t>(keys.begin(), keys.end()) != without_set) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": another set of turns");
          ++settings;
          if (keys != without) ++moved;
        }
      }
    }
  }
  std::printf("  %zu positions: %zu turns read back; %zu of %zu settings change the order\n", taken, turns_read, moved, settings);
  CHECK(taken >= 40);
  CHECK(moved > 0);
}

TEST(neutral_no_sub_moves_rank_changes) {
  std::size_t ranks = 0;
  std::size_t below_neutral = 0;  // moves that a neutral board in the record would have ranked lower
  for (const Pos& p : order_positions()) {
    const GameState& s = p.state;
    MoveList moves;
    generate_moves(s, moves);
    const HistoryTable history = some_history(moves, s.to_move(), 16384);
    const KillerSlots killers = some_killers(moves);
    OptionScorer without(s, values(), ScoreRole::Below, {}, order_of(2, history, killers, {}), true);
    OptionScorer neutral(s, values(), ScoreRole::Below, {}, order_of(2, history, killers, setting(kBothOn)), true);
    for (OptionScorer* scorer : {&without, &neutral}) {
      scorer->record_scores();
      const TurnGenerator gen(s, *scorer, TurnUnit::Successors, SearchBudget::nodes(200000));
      REQUIRE(scorer->recorded());
    }
    for (const Move& m : moves) {
      if (!s.playable_by_mover(m.from_timeline)) continue;
      if (without.rank(m) != neutral.rank(m)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a rank changed");
      ++ranks;
      if (s.mandatory(m.from_timeline) && without.move_score(m, m.from_timeline) < neutral.neutral_score()) ++below_neutral;
    }
  }
  std::printf("  %zu ranks compared, %zu of moves that score below a neutral board\n", ranks, below_neutral);
  CHECK(below_neutral > 0);
}

// ==== 3. The search =======================================================================================

TEST(neutral_the_root_takes_its_turns_in_its_scorers_order_with_history_and_killers_on_or_off) {
  // At depth 1 with every turn searched, the root takes its turns in the order its generator yields them: the order of a
  // scorer given the same neutral boards. A search that dropped them would keep the order without them.
  const fractal::OrderingValues ordering = fractal::ordering_values(net1());  // the scorer keeps a reference to it
  std::size_t compared = 0;
  std::size_t moved = 0;
  for (const Pos& p : order_positions()) {
    if (tree_size(p.state, 1, 400) > 400) continue;
    for (const bool ranked : {false, true}) {
      const HistoryTable none;
      const KillerSlots no_killers;
      std::vector<std::vector<Move>> order[kSettings];
      for (int bits = 0; bits < kSettings; ++bits) {
        const OptionScorer scorer(p.state, ordering, ScoreRole::Root, {}, order_of(ranked ? 2 : 0, none, no_killers, setting(bits)), true);
        for (const GeneratedTurn& t : every_turn(p.state, scorer)) order[bits].push_back(t.moves);
        SearchOptions o = small_options(false);
        o.history = o.killers = ranked;
        o.branches_last_root = true;
        o.neutral_landing = setting(bits).landing;
        o.neutral_optional = setting(bits).optional;
        const Run run = run_search(net1(), p.state, 1, o);
        REQUIRE(!run.nodes.empty() && run.nodes.back().rep.ply == 0);
        if (run.nodes.back().rep.turns != order[bits]) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the root's turns in another order than its scorer's");
        ++compared;
        if (bits > 0 && order[bits] != order[0]) ++moved;
      }
    }
  }
  std::printf("  %zu root searches in their scorer's order; the switches change %zu\n", compared, moved);
  CHECK(compared > 160 && moved > 0);
}

TEST(neutral_a_deepening_search_takes_its_turns_in_its_scorers_order_at_depth_one_and_in_check) {
  // The default search to depth 3, history and killers as the search before the node left them, the devices that leave turns
  // out by rank or count off. A node of depth 1 below which nothing updates either, and that made no quiet cut-off of its own,
  // ends with the history and the killers it began with: so the scorer it ordered its turns by can be made again, and its turns are the
  // first that one yields. The same for quiescence's nodes in check, which report no turns: their children are the nodes one
  // ply below that ended since the last node no deeper, in order.
  struct Count {
    std::size_t held = 0;
    std::size_t changed = 0;  // of them, those whose turns the switches change
  };
  std::map<std::string, Count> count;
  const OrderingValues ordering = fractal::ordering_values(net1());
  std::vector<Pos> list = {{"an optional board for each side", optional_for_both()},
                           {"a mate in one beside optional boards", mate_in_one_beside_optional_boards()},
                           {"three boards, one optional", wide_position(2, 1, 11)},
                           {"two mandatory boards", wide_position(2, 0, 5)}};
  for (const Pos& p : sampled(positions(), "a deepening search in its scorer's order")) list.push_back(p);
  for (const Pos& p : list) {
    SearchOptions o;
    o.eval_cache = 256;
    o.table_entries = 0;
    o.late_move_caps = false;
    o.rank_pruning = false;
    o.node_limit = 2500;
    CHECK(o.neutral_landing && o.neutral_optional && o.branches_last_root && o.branches_last_below && o.history && o.killers);
    const Search* self = nullptr;
    std::vector<std::pair<int, GameState>> ended;  // the nodes that ended under the one not yet ended: ply, position
    std::size_t in_check_met = 0;
    SearchSeams seams;
    seams.on_node = [&](const NodeReport& r) {
      std::size_t from = ended.size();
      while (from > 0 && ended[from - 1].first > r.ply) --from;
      std::vector<const GameState*> children;
      for (std::size_t i = from; i < ended.size(); ++i) {
        if (ended[i].first == r.ply + 1) children.push_back(&ended[i].second);
      }
      const bool in_check = r.q >= 0 && r.in_check == 1;
      const bool main = r.q < 0 && r.depth == 1 && r.quiet_cut.empty();
      const std::size_t taken = in_check ? children.size() : r.turns.size();
      // (One in ten of the nodes in check: there are many, and each costs two generators.)
      if ((main || (in_check && in_check_met++ % 10 == 0)) && taken > 0 && !r.witness && r.hint == fractal::HintUse::None) {
        const auto first_turns = [&](NeutralBoards neutral) {
          QuietOrder q;
          q.history_max = o.history_max;
          q.levels = fractal::quiet_levels(true, o.history_max);
          q.history = &self->history();
          q.killers = &self->killers(r.ply);
          q.neutral = neutral;
          const OptionScorer scorer(*r.state, ordering, r.ply == 0 ? ScoreRole::Root : ScoreRole::Below, {}, q, true);
          TurnGenerator gen(*r.state, scorer, TurnUnit::Successors);
          std::vector<GeneratedTurn> out;
          while (out.size() < taken) {
            std::optional<GeneratedTurn> t = gen.next();
            if (!t) break;
            out.push_back(std::move(*t));
          }
          return out;
        };
        const std::vector<GeneratedTurn> want = first_turns(setting(kBothOn));
        const std::vector<GeneratedTurn> without = first_turns({});
        bool equal = want.size() == taken;
        bool changed = without.size() != want.size();
        for (std::size_t i = 0; equal && i < taken; ++i) equal = in_check ? want[i].result == *children[i] : want[i].moves == r.turns[i];
        for (std::size_t i = 0; !changed && i < want.size(); ++i) changed = want[i].moves != without[i].moves;
        const char* kind = in_check ? "in check in quiescence" : r.ply == 0 ? "roots" : "below the root";
        if (!equal) {
          t5d_test::record_failure(__FILE__, __LINE__, p.name + ", ply " + std::to_string(r.ply) + ", " + kind + ": its " + std::to_string(taken) + " turns are not its scorer's first");
        }
        ++count[kind].held;
        if (changed) ++count[kind].changed;
      }
      ended.erase(ended.begin() + static_cast<std::ptrdiff_t>(from), ended.end());
      ended.emplace_back(r.ply, *r.state);
    };
    Search search(net1(), o, seams);
    self = &search;
    (void)search.run(p.state, 3);
  }
  for (const char* kind : {"roots", "below the root", "in check in quiescence"}) {
    std::printf("  %s: %zu held to their scorer's order, %zu whose turns the switches change\n", kind, count[kind].held, count[kind].changed);
    CHECK(count[kind].held > 0);
    CHECK(count[kind].changed > 0);
  }
}

// ==== 4. NM15 =============================================================================================

TEST(neutral_nm15_both_on_equals_plain_minimax_and_every_claim_holds) {
  std::size_t compared = 0;
  std::size_t claims = 0;
  for (const Pos& p : sampled(positions(), "the neutral boards against minimax")) {
    for (const int depth : depths_of(p)) {
      if (depth > 2) continue;
      const int want = reference(1).value(p.state, depth, 0);
      for (const bool limit : {false, true}) {
        SearchOptions o = small_options(limit);
        o.neutral_landing = o.neutral_optional = true;
        o.branches_last_root = o.branches_last_below = true;
        const Run run = run_search(net1(), p.state, depth, o);
        const std::string where = p.name + ", depth " + std::to_string(depth) + (limit ? ", candidate limit" : ", every turn");
        claims += check_nodes(run.nodes, 1, where);
        if (limit) continue;
        ++compared;
        if (run.out.result.value != want || run.out.result.bound != Bound::Exact || !run.out.result.proven) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": search " + std::to_string(run.out.result.value) + ", minimax " + std::to_string(want));
        }
      }
    }
  }
  std::printf("  %zu roots equal minimax, %zu claims held\n", compared, claims);
  CHECK(compared >= floor_of(150, 6));
  CHECK(claims > 0);
}

// tests/test_search_order.cpp - the tests of BRANCHES LAST (include/fractal/search.hpp, "Branches last";
// docs/SPEC.md 5.3, 5.5, 6.1 step 8, 6.2; NT3, NT4, NT6, NA3, NA5; arm NX37 in its wider form,
// docs/gates/ideas-2026-12-31.md, ruling 5 (a), and docs/gates/G1c-turn-order.md).
//
// New code, written for Fractal from the header's words and the note's. It reads the copied engine
// through its public headers and the search's shared test header (tests/search_reference.hpp); it
// implements no rule of the game, and takes no position or test from any other implementation or engine.
//
// THE RULE, restated here (rule_score, RuleScorer) and shared with no line of the search: under a main
// scorer with the switch on, a sub-move that makes a new timeline and does not promote scores as a quiet
// move of quiet rank 0, whatever it captures - 1 on a board that must be played, -O on one that need not
// be - and, when the hint holds it, H on top. Every other option scores as it does with the switch off.
//
// THE CASES:
//  - the switches: both on by default, off in plain() and under set_heuristics(false);
//  - every option of every playable board, at both roles, with the switch on and off, with and without a
//    hint, killers and history: its score is the rule's, and a killer hit is counted only for a move that
//    killers rank;
//  - every turn a generator yields under the scorer reads back from its sum as from its moves, and the
//    turns come in the bands' order;
//  - the nodes of a search (all of the main search's, and a sample of quiescence's in check) take the turns that
//    a generator under the rule's scorer yields first, in that order: the root under the root's switch, the
//    others under the other, at each of the four settings, and nodes of each kind are met whose turns the
//    switch changes;
//  - in a search that deepens, with a table, replayed hints, aspiration, the null move and reductions, the
//    nodes of the main search do the same; and in the default search as it plays, at nodes with one playable
//    board, every turn that the rule puts last is searched after every one it doesn't;
//  - below the root a branching capture from a board that need not be played is no candidate, and a node
//    with no other legal turn widens to it; the root takes every legal turn;
//  - below the root a branching capture from a board that must be played lies behind the late-move cap;
//  - NM15: with nothing left out, the root's value is plain minimax's at each setting; and with the
//    candidate limit on, every claim is true.
// NEUTRAL BOARDS (search.hpp), the order's other two switches, are off in every case here but the default search's: the rule
// above scores a board that no piece moves from 0. tests/test_search_neutral.cpp holds them, with this order on.
// The tag's fields and the option lists are held in tests/test_search_heuristics.cpp, with the honesty
// sweep's rows for the order and the digests of the search with it and all eight devices on.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "sanitiser_sample.hpp"
#include "search_reference.hpp"
#include "t5d/movegen.hpp"
#include "t5d/turngen.hpp"
#include "test_framework.hpp"

using namespace fractal_search_test;

namespace {

using fractal::BandLayout;
using fractal::HintUse;
using fractal::OptionScorer;
using fractal::OrderingValues;
using fractal::ScoreRole;
using fractal::SumReading;

const char* onoff(bool b) { return b ? "on" : "off"; }

// ---- the positions ---------------------------------------------------------------------------------------

// A timeline's boards from `first`, one a half-turn: `past` at the first, `now` at the last, and between them boards with
// one lone White pawn on h2, so that a line back in time from `now` to `past` is clear.
std::vector<BoardRef> line_of(int boards, BoardRef past, BoardRef now) {
  std::vector<BoardRef> out;
  out.push_back(std::move(past));
  for (int i = 2; i < boards; ++i) out.push_back(board_of({{"h2", pc(PieceKind::Pawn, W)}}));
  out.push_back(std::move(now));
  return out;
}

// Both sides with a capture back in time on a board that must be played and on one that need not be. White to move at
// half-turn 4. Timeline 0 (half-turns 2 to 4): White's rook d5 may take the pawn that stood on d5 at half-turn 2, or the
// knight on d7. Timeline -1, Black's branch (4 to 6), is ahead of the present, White's optional board: its rook b4 may take
// the pawn on b4 at half-turn 4. Timeline +1, White's branch (5 to 7), is Black's optional board on the next turn: Black's
// rook f5 may take the pawn on f5 at half-turn 5; and on timeline 0 Black's rook g3 may, once White has moved, take the pawn
// that stood on g3 at half-turn 3.
GameState captures_back_for_both() {
  Multiverse mv(BoardSize{}, false);
  std::vector<BoardRef> zero;
  zero.push_back(board_of({{"d5", pc(PieceKind::Pawn, B)}, {"a2", pc(PieceKind::Pawn, W)}}));
  zero.push_back(board_of({{"g3", pc(PieceKind::Pawn, W)}, {"a2", pc(PieceKind::Pawn, W)}}));
  zero.push_back(board_of({{"d5", pc(PieceKind::Rook, W)}, {"d7", pc(PieceKind::Knight, B)}, {"g3", pc(PieceKind::Rook, B)}, {"a2", pc(PieceKind::Pawn, W)}}));
  mv.add_timeline(NewTimeline{0, 2, std::move(zero), std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 4, line_of(3, board_of({{"b4", pc(PieceKind::Pawn, B)}}), board_of({{"b4", pc(PieceKind::Rook, W)}, {"c6", pc(PieceKind::Pawn, B)}})), B, 1,
                              std::nullopt});
  mv.add_timeline(NewTimeline{1, 5, line_of(3, board_of({{"f5", pc(PieceKind::Pawn, W)}}), board_of({{"f5", pc(PieceKind::Rook, B)}, {"e3", pc(PieceKind::Pawn, W)}})), W, 1,
                              std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// After White's one turn here (a2 to a3) Black's only piece is the rook d4 on timeline +1, and no Black piece stands on
// timeline 0, whose board must be played: the one legal turn is the rook's capture of the pawn that stood on its square at
// half-turn 1, which puts the present before that board. That capture makes a timeline and comes from a board that need not
// be played.
GameState one_reply_a_capture_back() {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {board_of({{"a2", pc(PieceKind::Pawn, W)}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 1, line_of(5, board_of({{"d4", pc(PieceKind::Pawn, W)}}), board_of({{"d4", pc(PieceKind::Rook, B)}})), W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// White to move at half-turn 4 with one pawn move; Black's rook d4, on the only board, may then take the pawn that stood on
// d4 at half-turn 3, among its fourteen quiet moves.
GameState reply_with_a_capture_back() {
  std::vector<BoardRef> boards;
  boards.push_back(board_of({{"d4", pc(PieceKind::Pawn, W)}, {"a2", pc(PieceKind::Pawn, W)}}));
  boards.push_back(board_of({{"d4", pc(PieceKind::Rook, B)}, {"a2", pc(PieceKind::Pawn, W)}}));
  return fractal_test::single_line(3, std::move(boards));
}

// White's brawn e7 may take the rook that stood on e8 at half-turn 2 and promote there: a branching promotion.
GameState promotion_back() {
  std::vector<BoardRef> boards;
  boards.push_back(board_of({{"e8", pc(PieceKind::Rook, B)}, {"a2", pc(PieceKind::Pawn, W)}}));
  boards.push_back(board_of({{"a2", pc(PieceKind::Pawn, W)}, {"h7", pc(PieceKind::Pawn, B)}}));
  boards.push_back(board_of({{"e7", pc(PieceKind::Brawn, W)}, {"a2", pc(PieceKind::Pawn, W)}, {"h6", pc(PieceKind::Pawn, B)}}));
  return fractal_test::single_line(2, std::move(boards));
}

std::vector<Pos> built() {
  // (Under other rules too: the search treats them otherwise in two places, the null move and the royal flags.)
  RuleOptions reversed;
  reversed.family = RuleFamily::ReversedRoyalty;
  return {{"captures back in time for both sides", captures_back_for_both()},
          {"the same under Reversed Royalty's rules", GameState(captures_back_for_both().multiverse(), reversed)},
          {"one reply, a capture back in time", one_reply_a_capture_back()},
          {"a reply with a capture back in time", reply_with_a_capture_back()},
          {"a promotion back in time", promotion_back()}};
}

// The built positions, then positions() (every `stride`-th; of those, a sanitiser build takes its sample and the `extras`),
// then with `wide` two wide ones, where jumps have J6 twins.
std::vector<Pos> order_positions(std::size_t stride = 1, std::initializer_list<std::size_t> extras = {}, bool wide = true) {
  std::vector<Pos> out = built();
  std::vector<Pos> taken;
  for (std::size_t i = 0; i < positions().size(); i += stride) taken.push_back(positions()[i]);
  for (const Pos& p : sampled(taken, "the order's positions", extras)) out.push_back(p);
  if (!wide) return out;
  out.push_back({"three boards, one optional", wide_position(2, 1, 11)});
  out.push_back({"six mandatory boards", wide_position(6, 0, 14)});
  return out;
}

// ---- the rule -------------------------------------------------------------------------------------------------

bool optional_of(const GameState& s, int timeline) { return s.playable_by_mover(timeline) && !s.mandatory(timeline); }

// The capture key of 5.3, from its words: the victim's value, then the attacker's, the lowest attacker first.
std::int64_t key_of(const OrderingValues& ov, const Move& m) {
  const int victim = m.capture() ? 1 + ov.rank[static_cast<std::size_t>(index_of(m.captured.kind()))] : 0;
  return std::int64_t{12} * victim + 11 - ov.rank[static_cast<std::size_t>(index_of(m.piece.kind()))];
}

// Whether the rule puts `m` last of the quiet moves.
bool last_by_rule(const Move& m, bool on) { return on && m.branching() && !m.promotes(); }

// The score of moving `m` on the board of `timeline`: `rank` its quiet rank when nothing puts it last.
std::int64_t rule_score(const GameState& s, const OrderingValues& ov, const BandLayout& l, const Move& m, int timeline, bool on, std::int64_t rank, bool hinted) {
  if (timeline != m.from_timeline) return 0;
  const bool last = last_by_rule(m, on);
  std::int64_t score;
  if (m.promotes() || (m.capture() && !last)) {
    score = l.capture + key_of(ov, m);
  } else {
    score = (optional_of(s, timeline) ? -l.optional : std::int64_t{1}) + (last ? 0 : rank);
  }
  return hinted ? score + l.hint : score;
}

// The rule as a generator's scorer, with no hint, no killers and no history (one quiet level).
class RuleScorer final : public TurnScorer {
 public:
  RuleScorer(const GameState& s, const OrderingValues& ov, bool on) : s_(s), ov_(ov), on_(on), l_(*BandLayout::make(static_cast<int>(s.playable_timelines().size()))) {}
  double leave(int) const override { return 0; }
  double move(const Move& m, int timeline) const override { return static_cast<double>(rule_score(s_, ov_, l_, m, timeline, on_, 0, false)); }

 private:
  const GameState& s_;
  const OrderingValues& ov_;
  bool on_;
  BandLayout l_;
};

// The first `n` turns a generator with no budget yields under the rule: their moves, and the positions they lead to.
struct FirstTurns {
  std::vector<std::vector<Move>> moves;
  std::vector<GameState> results;
};
FirstTurns first_by_rule(const GameState& s, const OrderingValues& ov, bool on, std::size_t n) {
  const RuleScorer scorer(s, ov, on);
  TurnGenerator gen(s, scorer, TurnUnit::Successors);
  FirstTurns out;
  while (out.moves.size() < n) {
    std::optional<GeneratedTurn> t = gen.next();
    if (!t) break;
    out.moves.push_back(std::move(t->moves));
    out.results.push_back(std::move(t->result));
  }
  return out;
}

// The search's options with every heuristic off, the order's switches as asked, no table and one search at the depth asked: no
// hint, and every quiet move of one rank.
SearchOptions bare(bool root, bool below, int quiescence, bool limit) {
  SearchOptions o;
  o.set_heuristics(false);
  o.table_entries = 0;
  o.deepen = false;
  o.aspiration_delta = 0;
  o.eval_cache = 256;
  o.quiescence_turns = quiescence;
  o.candidate_limit = limit;
  o.branches_last_root = root;
  o.branches_last_below = below;
  return o;
}

}  // namespace

// ==== The switches ==============================================================================================

TEST(order_both_switches_on_by_default_off_in_plain_and_with_the_heuristics) {
  const SearchOptions d;
  CHECK(d.branches_last_root);
  CHECK(d.branches_last_below);
  const SearchOptions p = SearchOptions::plain();
  CHECK(!p.branches_last_root);
  CHECK(!p.branches_last_below);
  SearchOptions o;
  o.set_heuristics(false);
  CHECK(!o.branches_last_root);
  CHECK(!o.branches_last_below);
  o.set_heuristics(true);
  CHECK(o.branches_last_root);
  CHECK(o.branches_last_below);
}

// ==== The scorer ================================================================================================

TEST(order_every_option_scores_as_the_rule_says) {
  // Every pseudo-legal move of every playable board of the order's positions, at both roles, with the switch on and off, under
  // three orders: none; history after a few updates of its cells and no killers; and history with two killers, the first holding a
  // branching move of the position where there is one. Each again with a hint of two of its moves, a branching capture among them
  // where there is one. The score is the rule's, on the board the move leaves and (0) on any other; the killer hits counted are
  // those of the moves that killers rank. The J6 twins that a generator adds to a turn start's moves are scored as well: each jump
  // onto another playable board of the mover's again, with its branching flag set.
  const OrderingValues ov = fractal::ordering_values(boot());
  t5d_test::Rng rng(20261231);
  constexpr int kMax = 64;
  std::size_t scored = 0, last_mandatory = 0, last_optional = 0, last_captures = 0, promotions = 0, hinted_last = 0, killers_last = 0, killers_ranked = 0, twins = 0;
  for (const Pos& p : order_positions()) {
    const GameState& s = p.state;
    if (s.playable_timelines().empty()) continue;
    MoveList moves;
    for (const int t : s.playable_timelines()) append_board_moves(s, t, moves);
    if (moves.empty()) continue;
    fractal::HistoryTable history;
    for (const Move& m : moves) {
      // A value of its own for each cell, reached by updates as the search makes them.
      for (int k = rng.below(4); k > 0; --k) history.update(s.to_move(), m, rng.between(-kMax, kMax), kMax);
    }
    fractal::KillerSlots killers;
    std::vector<Move> branching;
    std::vector<Move> captures_back;
    for (const Move& m : moves) {
      if (m.branching() && !m.promotes()) (m.capture() ? captures_back : branching).push_back(m);
    }
    const auto some = [&] { return moves[static_cast<std::size_t>(rng.below(static_cast<int>(moves.size())))]; };
    killers.record(std::vector<Move>{some()}, 4);
    killers.record(std::vector<Move>{branching.empty() ? some() : branching.front(), some()}, 4);
    std::vector<Move> hint_moves{captures_back.empty() ? some() : captures_back.front(), some()};
    std::vector<fractal::PackedMove> hint;
    for (const Move& m : hint_moves) {
      const std::optional<fractal::PackedMove> packed = fractal::pack(m);
      REQUIRE(packed.has_value());
      hint.push_back(*packed);
    }
    std::vector<Move> options(moves.begin(), moves.end());
    for (const Move& m : moves) {
      if (!m.jump() || m.branching() || !s.playable_by_mover(m.to_timeline)) continue;
      options.push_back(m);
      options.back().flags = static_cast<std::uint8_t>(options.back().flags | Move::kBranching);
      ++twins;
    }
    for (int order = 0; order < 3; ++order) {
      for (const bool with_hint : {false, true}) {
        for (const ScoreRole role : {ScoreRole::Root, ScoreRole::Below}) {
          for (const bool on : {false, true}) {
            std::uint64_t hits = 0;
            std::uint64_t want_hits = 0;
            std::optional<fractal::QuietOrder> q;
            if (order > 0) {
              q = fractal::QuietOrder{fractal::quiet_levels(true, kMax), kMax, &history, order == 2 ? &killers : nullptr, &hits, {}};
            }
            const std::span<const fractal::PackedMove> held = with_hint ? std::span<const fractal::PackedMove>(hint) : std::span<const fractal::PackedMove>();
            const OptionScorer scorer(s, ov, role, held, q, on);
            REQUIRE(scorer.fits());
            for (const Move& m : options) {
              std::int64_t rank = 0;
              const int killer = order == 2 ? killers.rank_of(m) : 0;
              if (order > 0) rank = killer > 0 ? 2 * kMax + killer : kMax + history.value(s.to_move(), m);
              const bool last = last_by_rule(m, on);
              const bool hinted = with_hint && std::any_of(hint.begin(), hint.end(), [&](const fractal::PackedMove& h) { return fractal::matches(h, m); });
              CHECK_EQ(scorer.ranks_last(m), last);
              if (last) CHECK_EQ(scorer.quiet_rank(m), 0);
              hits = 0;
              for (const int t : s.playable_timelines()) {
                const std::int64_t want = rule_score(s, ov, scorer.layout(), m, t, on, rank, hinted);
                const std::int64_t got = scorer.move_score(m, t);
                ++scored;
                if (got != want) {
                  t5d_test::record_failure(__FILE__, __LINE__, p.name + ": " + to_string(m, s.multiverse().even()) + " on timeline " + std::to_string(t) + ", the switch " + onoff(on) +
                                                                   ": scored " + std::to_string(got) + ", the rule says " + std::to_string(want));
                }
              }
              const bool in_capture_band = m.promotes() || (m.capture() && !last);
              want_hits = killer > 0 && !in_capture_band && !last ? 1 : 0;
              CHECK_EQ(hits, want_hits);
              if (!last) {
                if (on && m.branching() && m.promotes()) ++promotions;
                killers_ranked += static_cast<std::size_t>(want_hits);
                continue;
              }
              ++(optional_of(s, m.from_timeline) ? last_optional : last_mandatory);
              if (m.capture()) ++last_captures;
              if (hinted) ++hinted_last;
              if (killer > 0) ++killers_last;
            }
          }
        }
      }
    }
  }
  std::printf("  %zu scores: moves put last %zu on boards that must be played and %zu on others, %zu of them captures, %zu hinted, %zu held by a killer; "
              "%zu branching promotions kept their place; %zu killers ranked; %zu J6 twins among the options\n",
              scored, last_mandatory, last_optional, last_captures, hinted_last, killers_last, promotions, killers_ranked, twins);
  CHECK(twins > 0);
  CHECK(last_mandatory > 0);
  CHECK(last_optional > 0);
  CHECK(last_captures > 0);
  CHECK(hinted_last > 0);
  CHECK(killers_last > 0);
  CHECK(promotions > 0);
  CHECK(killers_ranked > 0);
}

TEST(order_every_turn_reads_from_its_sum_as_from_its_moves_and_arrives_in_band_order) {
  // With the switch on, a move put last reads as a quiet move, whatever it captures.
  const OrderingValues ov = fractal::ordering_values(boot());
  std::size_t turns = 0, only_captures_back = 0, optional_captures_back = 0, both_kinds = 0, twins = 0;
  for (const Pos& p : order_positions()) {
    const GameState& s = p.state;
    if (s.playable_timelines().empty()) continue;
    const OptionScorer scorer(s, ov, ScoreRole::Below, {}, std::nullopt, true);
    REQUIRE(scorer.fits());
    TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(2000000));
    std::optional<std::tuple<int, int>> before;
    double sum_before = 0;
    for (int k = 0; k < 3000; ++k) {
      const std::optional<GeneratedTurn> t = gen.next();
      if (!t) break;
      const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
      REQUIRE(sum.has_value());
      SumReading want;
      bool back = false;
      for (const Move& m : t->moves) {
        const bool last = last_by_rule(m, true);
        if (m.promotes() || (m.capture() && !last)) {
          want.capture = true;
        } else if (optional_of(s, m.from_timeline)) {
          ++want.optional_quiet;
          if (m.capture()) ++optional_captures_back;
        }
        if (last && m.capture()) back = true;
        // A J6 twin: it branches though it lands on what was the last board of a timeline when the turn began.
        if (last && m.to_half_turn == s.multiverse().timeline(m.to_timeline)->last_half_turn()) ++twins;
      }
      const SumReading got = scorer.layout().read(*sum);
      if (!(got == want)) {
        t5d_test::record_failure(__FILE__, __LINE__, p.name + ": turn " + std::to_string(k) + " " + text_of(t->moves, s.multiverse().even()) + " reads otherwise from its sum");
        break;
      }
      const std::tuple<int, int> now{-got.optional_quiet, got.capture ? 1 : 0};
      if (before && (now > *before || t->score > sum_before)) {
        t5d_test::record_failure(__FILE__, __LINE__, p.name + ": turn " + std::to_string(k) + " is out of order");
        break;
      }
      before = now;
      sum_before = t->score;
      ++turns;
      if (back) ++(want.capture ? both_kinds : only_captures_back);
    }
  }
  std::printf("  %zu turns: %zu whose captures all make a timeline, %zu with such a capture and one in the capture band, %zu such captures from a board that need not be played; %zu J6 twins\n",
              turns, only_captures_back, both_kinds, optional_captures_back, twins);
  CHECK(only_captures_back > 0);
  CHECK(both_kinds > 0);
  CHECK(optional_captures_back > 0);
  CHECK(twins > 0);
}

// ==== The search ================================================================================================

namespace {

struct NodeCount {
  std::size_t held = 0;     // nodes whose turns are the rule's first
  std::size_t changed = 0;  // of them, those whose turns are not the first under the other setting
};

// Every node of `run` that took a turn a generator yields under the main scorer: its turns are the first the rule's generator
// yields under the switch that is its own. A node of the main search reports its turns. A node in check in quiescence does not,
// so it is held by its children: the nodes one ply below it that were logged since the last node no deeper than itself. Of
// those about kHeldInCheck a search are held, spread over it and never twice as many: each costs a generator or two.
constexpr std::size_t kHeldInCheck = 25;
void hold_nodes(const Run& run, const OrderingValues& ov, bool root, bool below, const std::string& where, NodeCount (&count)[3]) {
  const auto in_check_there = [](const NodeLog& n) { return n.rep.q >= 0 && n.rep.in_check == 1; };
  const auto all = static_cast<std::size_t>(std::count_if(run.nodes.begin(), run.nodes.end(), in_check_there));
  const std::size_t every = std::max<std::size_t>(1, all / kHeldInCheck);
  std::size_t met = 0;
  for (std::size_t i = 0; i < run.nodes.size(); ++i) {
    const NodeLog& n = run.nodes[i];
    const NodeReport& r = n.rep;
    const bool main = r.q < 0;
    if (r.witness || (!main && r.in_check != 1)) continue;
    if (!main && met++ % every != 0) continue;
    std::vector<const GameState*> children;
    if (!main) {
      for (std::size_t k = i; k-- > 0 && run.nodes[k].rep.ply > r.ply;) {
        if (run.nodes[k].rep.ply == r.ply + 1) children.push_back(&run.nodes[k].state);
      }
      std::reverse(children.begin(), children.end());
    }
    const std::size_t taken = main ? r.turns.size() : children.size();
    if (taken == 0) continue;
    CHECK(r.hint == HintUse::None);
    const int kind = !main ? 2 : r.ply == 0 ? 0 : 1;
    const bool on = kind == 0 ? root : below;
    const FirstTurns want = first_by_rule(n.state, ov, on, taken);
    bool equal = want.moves.size() == taken;
    if (main) {
      equal = equal && want.moves == r.turns;
    } else {
      for (std::size_t k = 0; equal && k < taken; ++k) equal = want.results[k] == *children[k];
    }
    if (!equal) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ", ply " + std::to_string(r.ply) + (main ? "" : ", in check in quiescence") + ": its " + std::to_string(taken) +
                                                       " turns are not the rule's first");
      continue;
    }
    ++count[kind].held;
    if (first_by_rule(n.state, ov, !on, taken).moves != want.moves) ++count[kind].changed;
  }
}

}  // namespace

TEST(order_every_node_takes_its_turns_in_the_rules_order_at_each_setting_of_the_switches) {
  const OrderingValues ov = fractal::ordering_values(net1());
  NodeCount total[2][3] = {};  // by the setting of the switch a node reads, then by its kind: the root, below it, in check in quiescence
  std::size_t searches = 0;
  // (A sanitiser build's sample meets no node in check in quiescence whose turns the switch changes: 22 of every third, "Focused
  // - Just Brawns, seed 511, turn 2", is added by its index, one of the cheapest that does.)
  std::vector<Pos> list = order_positions(3, {22}, false);
  // Every third holds no root that its switch changes with Black to move, nor one with three playable boards: 10, "Very Small, seed
  // 501, turn 5", and 58, "Focused - Just Pawns, seed 509, turn 6", are one each.
  for (const std::size_t i : {std::size_t{10}, std::size_t{58}}) list.push_back(positions()[i]);
  std::size_t black_roots = 0;
  std::size_t wide_roots = 0;
  for (const Pos& p : list) {
    // The full-width tree of depth 2 is out of reach from three playable boards; one turn deep the root is held.
    const int depth = p.state.playable_timelines().size() > 2 ? 1 : 2;
    for (const bool root : {false, true}) {
      for (const bool below : {false, true}) {
        const std::string where = p.name + ", the root " + onoff(root) + ", below " + onoff(below);
        const Run run = run_search(net1(), p.state, depth, bare(root, below, 2, true));
        ++searches;
        NodeCount count[3] = {};
        hold_nodes(run, ov, root, below, where, count);
        if (root && count[0].changed > 0) {
          if (p.state.to_move() == B) ++black_roots;
          if (p.state.playable_timelines().size() > 2) ++wide_roots;
        }
        for (int k = 0; k < 3; ++k) {
          NodeCount& t = total[k == 0 ? (root ? 1 : 0) : (below ? 1 : 0)][k];
          t.held += count[k].held;
          t.changed += count[k].changed;
        }
      }
    }
  }
  const char* kinds[] = {"roots", "nodes below the root", "nodes in check in quiescence"};
  for (int on = 0; on < 2; ++on) {
    for (int k = 0; k < 3; ++k) {
      std::printf("  %s, their switch %s: %zu held to the rule, %zu whose turns the switch changes\n", kinds[k], onoff(on == 1), total[on][k].held, total[on][k].changed);
      CHECK(total[on][k].held > 0);
      CHECK(total[on][k].changed > 0);
    }
  }
  std::printf("  %zu searches; roots that their switch, on, changes: %zu with Black to move, %zu with three playable boards\n", searches, black_roots, wide_roots);
  CHECK(black_roots > 0);
  CHECK(wide_roots > 0);
}

// The searches above are one iteration each with nothing else on. The two cases below hold the order in the search as it goes: where
// it was dropped at one kind of node, only the recorded digests would show it.
TEST(order_a_deepening_search_takes_its_turns_in_the_rules_order) {
  // Both switches on, deepening to depth 6 under 4,000 nodes with a table, replayed hints, aspiration, PVS, the null move, internal
  // iterative reduction and late-move reductions, the last three from shallower depths than their defaults; killers and history off, so
  // that the rule's own scorer says each node's order, and the devices that leave turns out by rank or count off too. Every node of
  // the main search takes, after its replayed hint, the first turns that a generator under the rule yields, the hint's copy passed over.
  const OrderingValues ov = fractal::ordering_values(net1());
  std::vector<Pos> more;
  for (const std::size_t i : {std::size_t{9}, std::size_t{21}, std::size_t{27}, std::size_t{45}, std::size_t{68}, std::size_t{67}, std::size_t{81}, std::size_t{10}, std::size_t{58}}) {
    more.push_back(positions()[i]);
  }
  std::vector<Pos> list = built();
  for (const Pos& p : sampled(more, "a deepening search in the rule's order", {}, kSanitiserNe4Stride)) list.push_back(p);
  std::size_t nodes = 0;
  std::map<std::string, std::size_t> held;  // by kind, the nodes whose turns the switch changes
  for (const Pos& p : list) {
    SearchOptions o;
    o.history = false;
    o.killers = false;
    o.late_move_caps = false;
    o.rank_pruning = false;
    o.reverse_futility = false;
    o.null_min_depth = 2;
    o.null_base = 0;
    o.iir_min_depth = 2;
    o.lmr_after = 1;
    o.lmr_pv_less = 0;
    o.neutral_landing = false;  // the rule's scorer gives a board that no piece moves from 0
    o.neutral_optional = false;
    o.eval_cache = 256;
    o.table_entries = std::size_t{1} << 14;
    o.node_limit = 4000;
    const Run run = run_search(net1(), p.state, 6, o);
    for (const NodeLog& n : run.nodes) {
      const NodeReport& r = n.rep;
      if (r.q >= 0 || r.witness || r.hint == HintUse::Band || r.hint == HintUse::Failed) continue;
      const std::size_t from = r.hint == HintUse::Replayed ? 1 : 0;
      if (r.turns.size() <= from) continue;
      const FirstTurns first = first_by_rule(n.state, ov, true, r.turns.size());
      std::vector<std::vector<Move>> want;
      for (std::size_t k = 0; k < first.moves.size() && want.size() < r.turns.size() - from; ++k) {
        if (from == 1 && first.results[k].zobrist() == r.hint_child_key) continue;
        want.push_back(first.moves[k]);
      }
      ++nodes;
      if (std::vector<std::vector<Move>>(r.turns.begin() + static_cast<std::ptrdiff_t>(from), r.turns.end()) != want) {
        t5d_test::record_failure(__FILE__, __LINE__, p.name + ", ply " + std::to_string(r.ply) + ", depth " + std::to_string(r.depth) + ": its turns are not the rule's first");
        continue;
      }
      if (first_by_rule(n.state, ov, false, first.moves.size()).moves == first.moves) continue;
      const bool root = r.ply == 0;
      ++held[root ? "roots" : "below"];
      if (root && (r.alpha > -fractal::kInfinity || r.beta < fractal::kInfinity)) ++held["roots in an aspiration window"];
      if (from == 1) ++held[root ? "roots with a replayed hint" : "below, with a replayed hint"];
      if (r.null_child) ++held["children of a null move"];
      if (r.iir) ++held["nodes that reduced themselves"];
      if (r.asked_reduced) ++held["children searched reduced"];
      if (!root && r.depth >= 3) ++held["below, of depth 3 or more"];
      if (r.ply > 1) ++held["two turns down or more"];
    }
  }
  std::printf("  %zu nodes held to the rule; of those whose turns the switch changes:", nodes);
  for (const auto& [kind, count] : held) std::printf(" %s %zu;", kind.c_str(), count);
  std::printf("\n");
  for (const char* kind : {"roots", "below", "roots in an aspiration window", "roots with a replayed hint", "below, with a replayed hint", "children of a null move",
                           "nodes that reduced themselves", "children searched reduced", "below, of depth 3 or more", "two turns down or more"}) {
    if (held[kind] < floor_of(1, 0)) t5d_test::record_failure(__FILE__, __LINE__, std::string("no node of this kind that the switch changes: ") + kind);
  }
  CHECK(held["roots"] > 0);
  CHECK(held["below"] > 0);
}

TEST(order_in_the_default_search_what_the_rule_puts_last_is_searched_last_on_one_board) {
  // The search as it plays, killers, history and every device on, deepening to depth 6 under 6,000 nodes, hints replayed and hints
  // given to the band (the null move and internal iterative reduction from shallower depths than their defaults). Where a node has one
  // playable board each of its turns is one move, so the rule can be read off the turns it took: none that the rule puts last comes
  // before one it doesn't, the hint aside. A node that took turns of both kinds is held.
  std::vector<Pos> more;
  for (const Pos& p : positions()) {
    if (p.name.find("Kings") != std::string::npos || p.name == "Very Small, seed 501, turn 4" || p.name == "Very Small - Open, seed 503, turn 4" ||
        p.name == "Very Small - Open, seed 504, turn 4") {
      more.push_back(p);
    }
  }
  std::vector<Pos> list = built();
  for (const Pos& p : sampled(more, "the default search on one board", {}, kSanitiserNe4Stride)) list.push_back(p);
  std::map<std::string, std::size_t> held;
  for (const bool replay : {true, false}) {
    for (const Pos& p : list) {
      SearchOptions o;
      o.eval_cache = 256;
      o.table_entries = std::size_t{1} << 14;
      o.node_limit = 6000;
      o.hint_replay = replay;
      o.iir_min_depth = 3;
      o.null_min_depth = 2;
      o.null_base = 0;
      CHECK(o.branches_last_root && o.branches_last_below);
      SearchSeams seams;
      seams.on_node = [&](const NodeReport& r) {
        if (r.q >= 0 || r.witness || r.state->playable_timelines().size() != 1) return;
        const bool band = r.hint == HintUse::Band || r.hint == HintUse::Failed;
        bool last_met = false;
        bool other_met = false;
        bool wrong = false;
        for (std::size_t k = r.hint == HintUse::Replayed || band ? 1 : 0; k < r.turns.size(); ++k) {
          if (r.turns[k].size() != 1) return;  // a jump that made another board playable, and that board played too
          const bool last = last_by_rule(r.turns[k][0], true);
          if (!last && last_met) wrong = true;
          (last ? last_met : other_met) = true;
        }
        if (!last_met || !other_met) return;
        if (wrong) t5d_test::record_failure(__FILE__, __LINE__, p.name + ", ply " + std::to_string(r.ply) + ", depth " + std::to_string(r.depth) + ": a turn put last came before one that isn't");
        ++held[r.ply == 0 ? "roots" : "below"];
        if (r.hint == HintUse::Replayed) ++held["with a replayed hint"];
        if (band) ++held["with a hint for the band"];
        if (r.ply == 0 && (r.alpha > -fractal::kInfinity || r.beta < fractal::kInfinity)) ++held["roots in an aspiration window"];
        if (r.ply > 0 && !r.pv) ++held["below, in a null window"];
      };
      Search search(net1(), o, seams);
      (void)search.run(p.state, 6);
    }
  }
  std::printf("  nodes of one playable board that took turns of both kinds, each in the rule's order:");
  for (const auto& [kind, count] : held) std::printf(" %s %zu;", kind.c_str(), count);
  std::printf("\n");
  for (const char* kind : {"with a replayed hint", "with a hint for the band", "roots in an aspiration window", "below, in a null window"}) {
    if (held[kind] < floor_of(1, 0)) t5d_test::record_failure(__FILE__, __LINE__, std::string("no node of this kind: ") + kind);
  }
  CHECK(held["roots"] > 0);
  CHECK(held["below"] > 0);
}

TEST(order_below_the_root_a_branching_capture_from_an_optional_board_is_no_candidate) {
  // One turn below the root of the position with captures back for both sides, Black's rook on timeline +1, a board that need
  // not be played, may take a pawn back in time. With the switch on no node there takes a turn that holds such a move, and each
  // ends at the candidate set or in a cut-off; with it off they do, first of all. (Most nodes are cut off by their first turn. Those
  // that went through their candidates and stopped with such a turn left are counted apart.) The root, under a switch set as theirs,
  // takes every legal turn either way.
  const GameState s = captures_back_for_both();
  std::size_t root_turns[2] = {0, 0};
  for (const bool on : {false, true}) {
    const Run run = run_search(net1(), s, 2, bare(on, on, 0, true));
    std::size_t nodes = 0;
    std::size_t with = 0;
    std::size_t left_out = 0;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply == 0) {
        root_turns[on ? 1 : 0] = n.rep.turns.size();
        CHECK(n.rep.end == NodeEnd::Exhausted);
      }
      if (n.rep.ply != 1 || n.rep.turns.empty()) continue;
      ++nodes;
      const auto takes = [&](const std::vector<Move>& turn) {
        return std::any_of(turn.begin(), turn.end(), [&](const Move& m) { return m.branching() && m.capture() && optional_of(n.state, m.from_timeline); });
      };
      if (std::any_of(n.rep.turns.begin(), n.rep.turns.end(), takes)) ++with;
      if (on && n.rep.end != NodeEnd::CandidateLimit && n.rep.end != NodeEnd::Cutoff) {
        t5d_test::record_failure(__FILE__, __LINE__, std::string("a node ended otherwise: ") + fractal::node_end_name(n.rep.end));
      }
      // (A node widens only where it has no candidate: White may leave Black no piece on the board that must be played.)
      const std::vector<std::vector<Move>> first = first_by_rule(n.state, fractal::ordering_values(net1()), on, 1).moves;
      const bool candidate = !first.empty() && std::none_of(first[0].begin(), first[0].end(), [&](const Move& m) {
        return optional_of(n.state, m.from_timeline) && !m.promotes() && (!m.capture() || last_by_rule(m, on));
      });
      CHECK_EQ(n.rep.widened, !candidate);
      if (candidate && n.rep.end == NodeEnd::CandidateLimit) {
        const std::vector<std::vector<Move>> every = first_by_rule(n.state, fractal::ordering_values(net1()), on, 100000).moves;
        if (std::any_of(every.begin(), every.end(), takes)) ++left_out;
      }
    }
    std::printf("  the switches %s: %zu nodes one turn below the root, %zu took a capture back in time from the optional board, %zu stopped at the candidate set with one left\n",
                onoff(on), nodes, with, left_out);
    CHECK(nodes > 0);
    if (on) {
      CHECK_EQ(with, std::size_t{0});
      CHECK(left_out > 0);
    } else {
      CHECK(with > 0);
    }
  }
  CHECK_EQ(root_turns[0], root_turns[1]);
  // Widening: where that capture is the one legal turn, the node finds it with the switch on, as a turn outside the candidate
  // set, and with it off, as a candidate.
  const GameState one = one_reply_a_capture_back();
  for (const bool on : {false, true}) {
    const Run run = run_search(net1(), one, 2, bare(false, on, 0, true));
    std::size_t nodes = 0;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply != 1) continue;
      ++nodes;
      REQUIRE_EQ(n.rep.turns.size(), std::size_t{1});
      REQUIRE_EQ(n.rep.turns[0].size(), std::size_t{1});
      const Move& m = n.rep.turns[0][0];
      CHECK(m.branching() && m.capture() && optional_of(n.state, m.from_timeline));
      CHECK_EQ(n.rep.widened, on);
      CHECK(!n.rep.verdict);
    }
    CHECK_EQ(nodes, std::size_t{1});  // White has one move, a2 to a3
  }
}

TEST(order_below_the_root_a_branching_capture_lies_behind_the_late_move_cap) {
  // Black's rook, one turn below the root, has quiet moves and one capture back in time, on the one board, which must be
  // played. With the late-move caps on and every cap 1, a node of depth 1 with the switch on takes one quiet turn and stops
  // at the cap, the capture unsearched, a skip; with it off it takes the capture first.
  const GameState s = reply_with_a_capture_back();
  for (const bool on : {false, true}) {
    SearchOptions o = bare(false, on, 0, true);
    o.pvs = false;  // every window whole, so that no node here is cut off before its cap
    o.late_move_caps = true;
    o.late_move_cap = {1, 1, 1, 1};
    o.late_move_cap_pv_factor = 1;
    const Run run = run_search(net1(), s, 2, o);
    std::size_t nodes = 0;
    std::size_t capped = 0;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply != 1) continue;
      ++nodes;
      REQUIRE(!n.rep.turns.empty());
      const bool first = n.rep.turns[0][0].branching() && n.rep.turns[0][0].capture();
      const bool any = std::any_of(n.rep.turns.begin(), n.rep.turns.end(), [](const std::vector<Move>& t) { return t[0].branching() && t[0].capture(); });
      CHECK_EQ(first, !on);
      CHECK_EQ(any, !on);
      if (n.rep.end == NodeEnd::LateMoveCap) {
        ++capped;
        CHECK(n.rep.skipped);
        CHECK_EQ(n.rep.quiet_searched, std::uint64_t{1});
        REQUIRE(n.rep.cap_stop_reading.has_value());
        CHECK(!n.rep.cap_stop_reading->capture);
      }
    }
    std::printf("  below %s: %zu nodes, %zu stopped at the cap\n", onoff(on), nodes, capped);
    CHECK_EQ(nodes, std::size_t{1});  // White has one move, a2 to a3
    CHECK_EQ(capped, std::size_t{1});
  }
}

TEST(order_nm15_the_roots_value_does_not_depend_on_it_and_every_claim_is_true) {
  // (a) With nothing left out - the candidate limit off, no heuristic, no quiescence - the root's value is plain minimax's at
  // each setting of the switches, with both nets. (b) With the candidate limit on, every node's proven claim is true of the
  // full-width value at each setting. (The heuristics' suite holds the same with quiescence and every device on.)
  std::size_t compared = 0;
  std::size_t claims = 0;
  std::size_t differing = 0;  // settings whose search is another search than the first setting's, node for node
  std::vector<Pos> list = built();
  for (const Pos& p : sampled(positions(), "NM15 with the order")) list.push_back(p);
  for (const Pos& p : list) {
    for (const int depth : depths_of(p)) {
      for (int net = 0; net < 2; ++net) {
        const int want = reference(net).value(p.state, depth, 0);
        std::optional<std::uint64_t> evaluations;
        for (const bool root : {false, true}) {
          for (const bool below : {false, true}) {
            const std::string where = p.name + ", depth " + std::to_string(depth) + ", " + net_name(net) + ", the root " + onoff(root) + ", below " + onoff(below);
            const Run whole = run_search(net_of(net), p.state, depth, bare(root, below, 0, false));
            if (whole.out.result.value != want) {
              t5d_test::record_failure(__FILE__, __LINE__, where + ": the root's value is " + std::to_string(whole.out.result.value) + ", plain minimax's " + std::to_string(want));
            }
            ++compared;
            if (!evaluations) {
              evaluations = whole.out.counters.nodes;
            } else if (*evaluations != whole.out.counters.nodes) {
              ++differing;
            }
            const Run limited = run_search(net_of(net), p.state, depth, bare(root, below, 0, true));
            claims += check_nodes(limited.nodes, net, where);
          }
        }
      }
    }
  }
  std::printf("  %zu roots equal to plain minimax over four settings and two nets, %zu of them reached by another number of nodes than with both switches off; %zu claims held with the "
              "candidate limit on\n",
              compared, differing, claims);
  CHECK(compared > 0);
  CHECK(differing > 0);
  CHECK(claims > 0);
}

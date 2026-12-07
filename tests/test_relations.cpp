// tests/test_relations.cpp - the tests of Fractal's relation-fact source
// (include/fractal/relations.hpp; spec 3.3 item 4 and 7.3; docs/gates/G0.md, item 4).
//
// New code, written for Fractal. It reads the copied engine through its public headers
// and the copied test helpers (the synthetic player, the framework, the test Rng),
// implements no rule (every move it reads is the engine's), and takes no test position
// from any other implementation.
//
//  - The hand-worked positions are set up through the engine's own variant set-up and
//    move application, or built board by board where a case needs a board no game
//    reaches. Every expected fact there is worked out by hand from the rulebook
//    (docs/rules/README.md: the pieces 4.1-4.13, the colour rule L4, paths J7 and J8,
//    S7 and S8) and the reading of spec 7.3, and written beside its check.
//  - The other tests hold the facts to the engine's movegen by routes of their own, on
//    seeded random games (tests/relation_games.hpp, moved there from this file to be
//    shared with tests/test_features.cpp): generate_moves for the mover, piece-by-piece
//    moves on a passed multiverse the test builds itself, and a recoloured piece's
//    captures for a defence.
//  - The scopes (spec 8.5, NM6; arm NX4): with attacks alone the facts are the full
//    reading's attacks in order, and movegen is asked for no defence record (read from the
//    scratch's counts, since the facts cannot show it); with none there are no facts and
//    movegen is not called; the default is the full reading.
//  - The totals at the end are pins recorded from this implementation, so that a later,
//    faster scan can be held equal to it.

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fractal/relations.hpp"
#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using namespace t5d;
using fractal::RelationFact;
using fractal::RelationScratch;
using fractal_test::board_of;
using fractal_test::brief;
using fractal_test::facts_of;
using fractal_test::fail_at;
using fractal_test::games;
using fractal_test::play;
using fractal_test::play_on;
using fractal_test::Played;
using fractal_test::sq;
using fractal_test::standard_after;
using fractal_test::variant_named;

namespace {

// ---- reading facts: facts_of, sq and brief are in tests/relation_games.hpp ------------------

// Everything in a fact but its two pieces and squares.
struct Where {
  int attacker_timeline = 0;
  int attacker_half_turn = 0;
  bool attacker_on_copy = false;
  int victim_timeline = 0;
  int victim_half_turn = 0;
  bool victim_on_copy = false;
  bool victim_on_head = false;
  bool en_passant = false;
  int dl = 0;
  int dt = 0;
  bool passed = false;
};

Where where_of(const RelationFact& f) {
  return Where{f.attacker_timeline, f.attacker_half_turn, f.attacker_on_copy, f.victim_timeline,
               f.victim_half_turn,  f.victim_on_copy,     f.victim_on_head,   f.en_passant,
               f.dl,                f.dt,                 f.passed};
}

std::string render(const Where& w) {
  std::string s = "from (" + std::to_string(w.attacker_timeline) + "," + std::to_string(w.attacker_half_turn) + ")";
  if (w.attacker_on_copy) s += " copy";
  s += " onto (" + std::to_string(w.victim_timeline) + "," + std::to_string(w.victim_half_turn) + ")";
  if (w.victim_on_copy) s += " copy";
  if (w.victim_on_head) s += " head";
  if (w.en_passant) s += " ep";
  s += " d(" + std::to_string(w.dl) + "," + std::to_string(w.dt) + ")";
  if (w.passed) s += " passed";
  return s;
}

std::string joined(std::vector<std::string> v) {
  std::sort(v.begin(), v.end());
  std::string s;
  for (const std::string& x : v) s += (s.empty() ? "" : " ") + x;
  return s;
}

// The facts `pred` selects are exactly `expected` (as briefs, in any order), and each
// stands where `where` says.
template <class Pred>
void expect_facts(const std::vector<RelationFact>& facts, Pred pred, const std::vector<std::string>& expected,
                  const Where& where) {
  std::vector<std::string> found;
  for (const RelationFact& f : facts) {
    if (!pred(f)) continue;
    found.push_back(brief(f));
    CHECK_EQ(brief(f) + " " + render(where_of(f)), brief(f) + " " + render(where));
  }
  CHECK_EQ(joined(found), joined(expected));
}

// ---- playing moves through the engine: play, play_on and standard_after are in
// ---- tests/relation_games.hpp ------------------------------------------------------------------

// ---- boards and multiverses built by hand (board_of: tests/relation_games.hpp) -----------------

struct Line {
  int first_half_turn = 2;
  std::vector<BoardRef> boards;
};

// The timelines `low`, `low + 1`, ... holding `lines`, with `to_move` to move. White
// created the positive ones and Black the negative ones, each in order outward.
Multiverse multiverse_of(int low, std::vector<Line> lines, Colour to_move) {
  Multiverse mv(BoardSize{8, 8}, false);
  for (std::size_t i = 0; i < lines.size(); ++i) {
    const int p = low + static_cast<int>(i);
    NewTimeline nt;
    nt.position = p;
    nt.first_half_turn = lines[i].first_half_turn;
    nt.boards = std::move(lines[i].boards);
    if (p != 0) {
      nt.creator = p > 0 ? Colour::White : Colour::Black;
      nt.creation_order = p > 0 ? p : -p;
    }
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(to_move);
  return mv;
}

// ---- the test's own passed multiverse and fact keys ------------------------------------------

// Colour c's passed multiverse, built here: an unchanged copy of every head c is not to
// move on, without its en-passant square, appended after it (spec 7.3).
Multiverse passed_by_hand(const Multiverse& real, Colour c) {
  Multiverse mv = real;
  for (const TimelineRef& t : real.timelines()) {
    if (to_move_at(t->last_half_turn()) == c) continue;
    BoardBuilder copy(*t->head());
    copy.set_en_passant(kNoSquare);
    mv.append_board(t->position(), copy.publish());
  }
  return mv;
}

using FactKey = std::array<int, 16>;

FactKey key_of(const RelationFact& f) {
  return FactKey{f.attacker.code(),       f.attacker_square,       f.attacker_timeline,
                 f.attacker_half_turn,    f.attacker_on_copy ? 1 : 0, f.victim.code(),
                 f.victim_square,         f.victim_timeline,       f.victim_half_turn,
                 f.victim_on_copy ? 1 : 0, f.victim_on_head ? 1 : 0, f.en_passant ? 1 : 0,
                 f.dl,                    f.dt,                    f.passed ? 1 : 0,
                 0};
}

bool by_key(const RelationFact& a, const RelationFact& b) { return key_of(a) < key_of(b); }

std::vector<RelationFact> sorted(std::vector<RelationFact> v) {
  std::sort(v.begin(), v.end(), by_key);
  return v;
}

using fractal_test::Fnv;

// ---- the random games: tests/relation_games.hpp (shared with tests/test_features.cpp) ------

// The attacks of colour c, by the test's own route: each of c's pieces on each head, one
// by one, through append_moves_from - on the real multiverse where c is the mover and to
// move on that head, on `passed` (c's, built here) otherwise, from the copy where c is
// not to move. Mapped to facts here, and a promoting capture folded by sorting and
// dropping repeats (the facts carry no promotion piece).
std::vector<RelationFact> attacks_piece_by_piece(const GameState& s, Colour c, const Multiverse& passed,
                                                 std::size_t& odd_steps) {
  const Multiverse& real = s.multiverse();
  std::vector<RelationFact> out;
  MoveList moves;
  for (const TimelineRef& t : real.timelines()) {
    const int p = t->position();
    const int h = t->last_half_turn();
    if (t->head()->pieces(c) == 0) continue;
    const bool c_here = to_move_at(h) == c;
    const bool on_real = c_here && c == s.to_move();
    const Multiverse& mv = on_real ? real : passed;
    const int from_h = c_here ? h : h + 1;
    const Board& board = *mv.board_at(p, from_h);
    for (std::uint64_t bits = board.pieces(c); bits != 0; bits &= bits - 1) {
      const int square = std::countr_zero(bits);
      moves.clear();
      append_moves_from(mv, s.rules(), p, from_h, board, square, moves, s.inactive_timelines());
      for (const Move& m : moves) {
        if (!m.capture()) continue;
        const Timeline& vt = *real.timeline(m.to_timeline);
        RelationFact f;
        f.attacker = board.at(square);
        f.attacker_square = static_cast<std::int8_t>(square);
        f.attacker_timeline = p;
        f.attacker_half_turn = h;
        f.attacker_on_copy = from_h != h;
        f.victim = m.captured;
        f.victim_square = m.en_passant() ? m.aux_square : m.to_square;
        f.victim_timeline = m.to_timeline;
        f.victim_on_copy = m.to_half_turn > vt.last_half_turn();
        f.victim_half_turn = f.victim_on_copy ? m.to_half_turn - 1 : m.to_half_turn;
        f.victim_on_head = f.victim_half_turn == vt.last_half_turn();
        f.en_passant = m.en_passant();
        f.dl = m.to_timeline - p;
        if ((m.to_half_turn - from_h) % 2 != 0) ++odd_steps;
        f.dt = (m.to_half_turn - from_h) / 2;
        f.passed = !on_real;
        out.push_back(f);
      }
    }
  }
  out = sorted(std::move(out));
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

// `mv` rebuilt timeline by timeline, with the board at (timeline, half_turn) replaced by
// `board` (nothing replaced when `board` is empty). The timelines go in so that positions
// stay contiguous and every origin is there before the timeline that emanated from it: an
// initial timeline first, then outward, whichever end can take its next timeline.
Multiverse rebuilt(const Multiverse& mv, int timeline, int half_turn, const BoardRef& board) {
  Multiverse out(mv.board_size(), mv.even(), mv.ruleset());
  out.set_to_move(mv.to_move());
  const auto add = [&](int p) {
    const Timeline& t = *mv.timeline(p);
    NewTimeline nt;
    nt.position = p;
    nt.first_half_turn = t.first_half_turn();
    int h = t.first_half_turn();
    for (const BoardRef& b : t.boards()) {
      nt.boards.push_back(board && p == timeline && h == half_turn ? board : b);
      ++h;
    }
    nt.creator = t.creator();
    nt.creation_order = t.creation_order();
    nt.origin = t.origin();
    out.add_timeline(std::move(nt));
  };
  int lo = mv.min_timeline();
  for (const TimelineRef& t : mv.timelines()) {
    if (!t->creator()) {
      lo = t->position();
      break;
    }
  }
  int hi = lo;
  add(lo);
  const auto ready = [&](int p) {
    if (!mv.has_timeline(p)) return false;
    const std::optional<BoardCoord> origin = mv.timeline(p)->origin();
    return !origin || out.has_timeline(origin->timeline);
  };
  while (out.timeline_count() < mv.timeline_count()) {
    if (ready(hi + 1)) {
      add(++hi);
    } else if (ready(lo - 1)) {
      add(--lo);
    } else {
      throw std::runtime_error("no order of the timelines keeps them contiguous with their origins");
    }
  }
  return out;
}

// A fact with its victim's colour left out: what a defence and the capture it would be
// share.
FactKey key_but_victim_colour(RelationFact f) {
  f.victim = Piece(f.victim.kind(), Colour::White, f.victim.unmoved());
  return key_of(f);
}

// Whether `square` is where the pawn stands that colour c's pawns would take en passant on
// `board` (S7): beside the en-passant square on its file, one rank back from c's side.
bool en_passant_victim_square(const Board& board, int square, Colour c) {
  const int ep = board.en_passant();
  const int forward = c == Colour::White ? 1 : -1;
  return ep != kNoSquare && file_of(ep) == file_of(square) && rank_of(square) == rank_of(ep) - forward;
}

}  // namespace

// ==== hand-worked positions =====================================================================

TEST(relations_hand_worked_standard_start) {
  // Standard's start, one board (0, half-turn 2), White to move.
  //
  // White is the mover and to move there: read on the real multiverse, from the head.
  // Black is not to move there: read on Black's passed multiverse, from the copy at
  // half-turn 3, and every victim it reaches there stands on the head, half-turn 2.
  // Nothing leaves the board: White's pieces have no earlier board of White's colour
  // (L4), Black's copy has none of Black's (half-turn 1 is void, L6), and there is one
  // timeline. No piece can capture: the two armies are four ranks apart.
  //
  // Defences, plain chess (4.1-4.6), the same twenty for each side:
  //   Ra1: a2 pawn, b1 knight.  Nb1: d2 pawn (a3, c3 empty).  Bc1: b2, d2 pawns.
  //   Qd1: c1 bishop, e1 king, c2, d2, e2 pawns.  Ke1: d1 queen, f1 bishop, d2, e2, f2.
  //   Bf1: e2, g2.  Ng1: e2 (f3, h3 empty).  Rh1: h2 pawn, g1 knight.
  //   Pawns: nothing on the third rank, so none.
  const GameState s = variant_start(variant_named("Standard"));
  const std::vector<RelationFact> facts = facts_of(s);
  CHECK_EQ(facts.size(), std::size_t{40});
  expect_facts(
      facts, [](const RelationFact& f) { return f.attacker.colour() == Colour::White; },
      {"Ra1-Pa2", "Ra1-Nb1", "Nb1-Pd2", "Bc1-Pb2", "Bc1-Pd2", "Qd1-Bc1", "Qd1-Ke1",
       "Qd1-Pc2", "Qd1-Pd2", "Qd1-Pe2", "Ke1-Qd1", "Ke1-Bf1", "Ke1-Pd2", "Ke1-Pe2",
       "Ke1-Pf2", "Bf1-Pe2", "Bf1-Pg2", "Ng1-Pe2", "Rh1-Ph2", "Rh1-Ng1"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 2, .attacker_on_copy = false,
            .victim_timeline = 0, .victim_half_turn = 2, .victim_on_copy = false,
            .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = false});
  expect_facts(
      facts, [](const RelationFact& f) { return f.attacker.colour() == Colour::Black; },
      {"ra8-pa7", "ra8-nb8", "nb8-pd7", "bc8-pb7", "bc8-pd7", "qd8-bc8", "qd8-ke8",
       "qd8-pc7", "qd8-pd7", "qd8-pe7", "ke8-qd8", "ke8-bf8", "ke8-pd7", "ke8-pe7",
       "ke8-pf7", "bf8-pe7", "bf8-pg7", "ng8-pe7", "rh8-ph7", "rh8-ng8"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 2, .attacker_on_copy = true,
            .victim_timeline = 0, .victim_half_turn = 2, .victim_on_copy = true,
            .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = true});
  for (std::size_t i = 0; i < facts.size(); ++i) {
    CHECK(facts[i].defence());
    CHECK(fractal::is_input(facts[i]));
    // White's twenty first, then Black's.
    CHECK_EQ(facts[i].attacker.colour() == Colour::White, i < 20);
  }
}

TEST(relations_hand_worked_a_mutual_pawn_attack_and_history_defences) {
  // 1. e4 d5: White to move at (0, 4). Boards on timeline 0: half-turn 2 (the start),
  // 3 (after e4, Black to move), 4 (after d5, the head).
  //
  // White, the mover, is read on the real multiverse from the head (0, 4). Black is read
  // on its passed multiverse from the copy (0, 5), which holds the head's pieces and no
  // en-passant square; its victims there stand on the head, (0, 4). Neither board has
  // an en-passant square anyway: no white pawn stood beside d5 when it arrived (S7).
  //
  // Attacks (4.6): the e4 pawn takes forward-diagonally onto d5, and the d5 pawn onto e4.
  // Nothing else reaches an enemy: the armies' other pieces are four ranks apart, every
  // move into the past goes back exactly one turn (to (0, 2) for White, (0, 3) for Black;
  // a second turn back is void), and the pieces there stand on their starting squares.
  // No pawn captures across timelines: there is one timeline.
  //
  // White's defences on the head (16): as at the start, less those through e2, which is
  // empty now: Qd1 no longer defends e2 (its diagonal runs on to h5 unblocked), Ke1 and
  // Bf1 neither, and Ng1 defends nothing.
  //   Ra1: a2, b1.  Nb1: d2.  Bc1: b2, d2.  Qd1: c1, e1, c2, d2.  Ke1: d1, f1, d2, f2.
  //   Bf1: g2.  Rh1: h2, g1.
  // White's defences one turn back, onto (0, 2), Standard's start (22). Each piece's
  // moves with dT = -1 and no other step than its geometry allows (dL = 0: one timeline):
  //   Ra1, Rh1 (4.1, the time axis alone): their own earlier selves on a1, h1.
  //   Nb1 (4.5, two files and one turn): d1, the queen (b3, two ranks on, is empty).
  //   Ng1: e1, the king (g3 empty).
  //   Bc1 (4.2, a file or rank with the turn): b1, d1 and c2 (rank 0 is off the board).
  //   Bf1: e1, g1, f2.
  //   Qd1 (4.3): d1 itself, c1, e1, c2, d2, e2 (any of the eight squares around d1 on
  //   the board one turn back, and d1; those on rank 0 are off the board).
  //   Ke1 (4.4): e1 itself, d1, f1, d2, e2, f2.
  //   Pawns: a pawn captures across turns only with a timeline step (4.6), and there is
  //   no other timeline.
  // Black's defences on the copy (17), mirrored, the d-file now open from d8 to d5:
  //   Ra8: a7, b8.  Nb8: none (d7 is empty).  Bc8: b7 (d7 empty, the diagonal runs on).
  //   Qd8: c8, e8, c7, e7, and d5 down the file.  Ke8: d8, f8, e7, f7.  Bf8: e7, g7.
  //   Ng8: e7.  Rh8: h7, g8.
  // Black's defences one turn back, onto (0, 3), where every black piece still stands
  // on its starting square, d7 included (22): as White's, mirrored, with d7 in place:
  //   Ra8, Rh8: themselves.  Nb8: d8.  Ng8: e8.  Bc8: b8, d8, c7.  Bf8: e8, g8, f7.
  //   Qd8: d8, c8, e8, d7, c7, e7.  Ke8: e8, d8, f8, e7, d7, f7.
  //
  // So 79 facts: 2 attacks, 33 defences onto the head (inputs), and 44 onto history
  // boards, every one time-only and one turn back, which are not inputs - among them
  // the defences of a piece's own earlier self (Ra1-Ra1 and the rest).
  const GameState s = standard_after({{"e2", "e4"}, {"d7", "d5"}});
  REQUIRE(s.to_move() == Colour::White);
  REQUIRE_EQ(s.multiverse().timeline(0)->last_half_turn(), 4);
  CHECK_EQ(s.multiverse().head(0)->en_passant(), kNoSquare);
  const std::vector<RelationFact> facts = facts_of(s);
  CHECK_EQ(facts.size(), std::size_t{79});

  const auto white = [](const RelationFact& f) { return f.attacker.colour() == Colour::White; };
  const auto black = [](const RelationFact& f) { return f.attacker.colour() == Colour::Black; };
  expect_facts(
      facts, [&](const RelationFact& f) { return white(f) && !f.defence(); }, {"Pe4-pd5"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 4, .attacker_on_copy = false,
            .victim_timeline = 0, .victim_half_turn = 4, .victim_on_copy = false,
            .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = false});
  expect_facts(
      facts, [&](const RelationFact& f) { return black(f) && !f.defence(); }, {"pd5-Pe4"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 4, .attacker_on_copy = true,
            .victim_timeline = 0, .victim_half_turn = 4, .victim_on_copy = true,
            .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = true});
  expect_facts(
      facts, [&](const RelationFact& f) { return white(f) && f.defence() && f.dt == 0; },
      {"Ra1-Pa2", "Ra1-Nb1", "Nb1-Pd2", "Bc1-Pb2", "Bc1-Pd2", "Qd1-Bc1", "Qd1-Ke1", "Qd1-Pc2",
       "Qd1-Pd2", "Ke1-Qd1", "Ke1-Bf1", "Ke1-Pd2", "Ke1-Pf2", "Bf1-Pg2", "Rh1-Ph2", "Rh1-Ng1"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 4, .attacker_on_copy = false,
            .victim_timeline = 0, .victim_half_turn = 4, .victim_on_copy = false,
            .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = false});
  expect_facts(
      facts, [&](const RelationFact& f) { return white(f) && f.defence() && f.dt != 0; },
      {"Ra1-Ra1", "Rh1-Rh1", "Nb1-Qd1", "Ng1-Ke1", "Bc1-Nb1", "Bc1-Qd1", "Bc1-Pc2", "Bf1-Ke1",
       "Bf1-Ng1", "Bf1-Pf2", "Qd1-Qd1", "Qd1-Bc1", "Qd1-Ke1", "Qd1-Pc2", "Qd1-Pd2", "Qd1-Pe2",
       "Ke1-Ke1", "Ke1-Qd1", "Ke1-Bf1", "Ke1-Pd2", "Ke1-Pe2", "Ke1-Pf2"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 4, .attacker_on_copy = false,
            .victim_timeline = 0, .victim_half_turn = 2, .victim_on_copy = false,
            .victim_on_head = false, .en_passant = false, .dl = 0, .dt = -1, .passed = false});
  expect_facts(
      facts, [&](const RelationFact& f) { return black(f) && f.defence() && f.dt == 0; },
      {"ra8-pa7", "ra8-nb8", "bc8-pb7", "qd8-bc8", "qd8-ke8", "qd8-pc7", "qd8-pe7", "qd8-pd5",
       "ke8-qd8", "ke8-bf8", "ke8-pe7", "ke8-pf7", "bf8-pe7", "bf8-pg7", "ng8-pe7", "rh8-ph7",
       "rh8-ng8"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 4, .attacker_on_copy = true,
            .victim_timeline = 0, .victim_half_turn = 4, .victim_on_copy = true,
            .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = true});
  expect_facts(
      facts, [&](const RelationFact& f) { return black(f) && f.defence() && f.dt != 0; },
      {"ra8-ra8", "rh8-rh8", "nb8-qd8", "ng8-ke8", "bc8-nb8", "bc8-qd8", "bc8-pc7", "bf8-ke8",
       "bf8-ng8", "bf8-pf7", "qd8-qd8", "qd8-bc8", "qd8-ke8", "qd8-pd7", "qd8-pc7", "qd8-pe7",
       "ke8-ke8", "ke8-qd8", "ke8-bf8", "ke8-pe7", "ke8-pd7", "ke8-pf7"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 4, .attacker_on_copy = true,
            .victim_timeline = 0, .victim_half_turn = 3, .victim_on_copy = false,
            .victim_on_head = false, .en_passant = false, .dl = 0, .dt = -1, .passed = true});

  // Inputs: every attack and every defence onto the head (copy included), never one onto
  // history. A piece's own earlier self: time-only, back by whole turns, not an input.
  int inputs = 0;
  int earlier_selves = 0;
  for (const RelationFact& f : facts) {
    CHECK_EQ(fractal::is_input(f), !f.defence() || f.dt == 0);
    if (fractal::is_input(f)) ++inputs;
    if (f.defence() && f.attacker == f.victim && f.attacker_square == f.victim_square) {
      ++earlier_selves;
      CHECK_EQ(f.dl, 0);
      CHECK(f.dt < 0);
      CHECK(!f.victim_on_head);
      CHECK(!fractal::is_input(f));
    }
  }
  CHECK_EQ(inputs, 35);
  CHECK_EQ(earlier_selves, 8);  // Ra1, Rh1, Qd1, Ke1 and Black's four
}

TEST(relations_hand_worked_two_timelines) {
  // 1. Nf3 Nf6 2. (0T2)Nf3>>(0T1)f5 - the knight two ranks on and one turn back, onto a
  // history board, so a branch (J3, J5): timeline +1 starts at half-turn 3 with
  // Standard's start and a second white knight on f5; timeline 0 gets (0, 5) without the
  // knight on f3. 2... (+1T1)e6 on +1, the one mandatory board. White to move: heads
  // (0, 5) with Black to move and (+1, 4) with White to move; the present is +1's.
  //
  // White, the mover, reads +1 on the real multiverse from its head, and timeline 0 on
  // its passed multiverse from the copy (0, 6). Black reads both on its passed
  // multiverse: timeline 0 from its head (0, 5), +1 from the copy (+1, 5).
  GameState s = standard_after({{"g1", "f3"}, {"g8", "f6"}});
  play(s, 0, 4, "f3", 0, 2, "f5");
  s.submit();
  play_on(s, 1, "e7", "e6");
  s.submit();
  REQUIRE(s.to_move() == Colour::White);
  REQUIRE_EQ(s.multiverse().timeline_count(), 2);
  REQUIRE_EQ(s.multiverse().timeline(0)->last_half_turn(), 5);
  REQUIRE_EQ(s.multiverse().timeline(1)->first_half_turn(), 3);
  REQUIRE_EQ(s.multiverse().timeline(1)->last_half_turn(), 4);
  REQUIRE_EQ(s.present(), 4);
  const std::vector<RelationFact> facts = facts_of(s);
  const auto from = [](Colour c, int timeline, const char* square) {
    return [=](const RelationFact& f) {
      return f.attacker.colour() == c && f.attacker_timeline == timeline && f.attacker_square == sq(square);
    };
  };

  // The knight on (+1, 4) f5 (4.5). On its board: g7, a black pawn (d6, e7 - empty now -
  // h6, h4, g3, e3, d4 empty). One timeline down (dL = -1) with two ranks, at the same
  // half-turn: (0, 4), a history board of White's colour: f7, a black pawn, and f3, the
  // knight itself before it jumped. Two files instead: d5, h5, empty. Every other leap
  // lands on void: no timeline -1 or +2, no board before (+1, 3), none after half-turn 5.
  const auto knight = from(Colour::White, 1, "f5");
  expect_facts(
      facts, [&](const RelationFact& f) { return knight(f) && f.dl == 0; }, {"Nf5-pg7"},
      Where{.attacker_timeline = 1, .attacker_half_turn = 4, .attacker_on_copy = false,
            .victim_timeline = 1, .victim_half_turn = 4, .victim_on_copy = false,
            .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = false});
  expect_facts(
      facts, [&](const RelationFact& f) { return knight(f) && f.dl != 0; }, {"Nf5-pf7", "Nf5-Nf3"},
      Where{.attacker_timeline = 1, .attacker_half_turn = 4, .attacker_on_copy = false,
            .victim_timeline = 0, .victim_half_turn = 4, .victim_on_copy = false,
            .victim_on_head = false, .en_passant = false, .dl = -1, .dt = 0, .passed = false});

  // Black's pawn on e6 of +1, read from the copy (+1, 5): it takes the knight on f5
  // (4.6, forward rank and one file), a victim on the copy, so on +1's head (+1, 4). Its
  // timeline captures would need timeline +2. d5 is empty.
  expect_facts(
      facts, from(Colour::Black, 1, "e6"), {"pe6-Nf5"},
      Where{.attacker_timeline = 1, .attacker_half_turn = 4, .attacker_on_copy = true,
            .victim_timeline = 1, .victim_half_turn = 4, .victim_on_copy = true,
            .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = true});

  // Black's rook a8 on timeline 0, read from its head (0, 5) on Black's passed
  // multiverse (4.1): b8 and a7 on its board; one turn back, (0, 3), itself; one
  // timeline up, (+1, 5), the copy of +1's head, on which +1's own a8 rook stands - a
  // victim on +1's head (+1, 4). No timeline -1; nothing after half-turn 5.
  const auto rook0 = from(Colour::Black, 0, "a8");
  const Where rook_here{.attacker_timeline = 0, .attacker_half_turn = 5, .attacker_on_copy = false,
                        .victim_timeline = 0, .victim_half_turn = 5, .victim_on_copy = false,
                        .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = true};
  expect_facts(facts, [&](const RelationFact& f) { return rook0(f) && f.dl == 0 && f.dt == 0; },
               {"ra8-nb8", "ra8-pa7"}, rook_here);
  Where back = rook_here;
  back.victim_half_turn = 3;
  back.victim_on_head = false;
  back.dt = -1;
  expect_facts(facts, [&](const RelationFact& f) { return rook0(f) && f.dt != 0; }, {"ra8-ra8"}, back);
  Where up = rook_here;
  up.victim_timeline = 1;
  up.victim_half_turn = 4;
  up.victim_on_copy = true;
  up.dl = 1;
  expect_facts(facts, [&](const RelationFact& f) { return rook0(f) && f.dl != 0; }, {"ra8-ra8"}, up);

  // The same rook's twin on +1, read from the copy (+1, 5): b8 and a7 there (victims on
  // the copy); one turn back, (+1, 3), itself; one timeline down, (0, 5), timeline 0's
  // head, Black's colour and no copy for Black, where the other a8 rook stands.
  const auto rook1 = from(Colour::Black, 1, "a8");
  const Where twin_here{.attacker_timeline = 1, .attacker_half_turn = 4, .attacker_on_copy = true,
                        .victim_timeline = 1, .victim_half_turn = 4, .victim_on_copy = true,
                        .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = true};
  expect_facts(facts, [&](const RelationFact& f) { return rook1(f) && f.dl == 0 && f.dt == 0; },
               {"ra8-nb8", "ra8-pa7"}, twin_here);
  Where twin_back = twin_here;
  twin_back.victim_half_turn = 3;
  twin_back.victim_on_copy = false;
  twin_back.victim_on_head = false;
  twin_back.dt = -1;
  expect_facts(facts, [&](const RelationFact& f) { return rook1(f) && f.dt != 0; }, {"ra8-ra8"}, twin_back);
  Where twin_down = twin_here;
  twin_down.victim_timeline = 0;
  twin_down.victim_half_turn = 5;
  twin_down.victim_on_copy = false;
  twin_down.dl = -1;
  expect_facts(facts, [&](const RelationFact& f) { return rook1(f) && f.dl != 0; }, {"ra8-ra8"}, twin_down);

  // Black's pawn a7 on timeline 0 (4.6): b6 is empty; forward timeline (+1 for Black)
  // and one turn back is (+1, 3), a history board, where +1's a7 pawn stands. Forward a
  // turn is void.
  expect_facts(
      facts, from(Colour::Black, 0, "a7"), {"pa7-pa7"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 5, .attacker_on_copy = false,
            .victim_timeline = 1, .victim_half_turn = 3, .victim_on_copy = false,
            .victim_on_head = false, .en_passant = false, .dl = 1, .dt = -1, .passed = true});

  // White's pieces on timeline 0, read from the copy (0, 6), onto +1: one timeline up
  // and one turn back is +1's head (+1, 4), White's colour. Queen and king (4.3, 4.4)
  // with any file and rank step besides, rank -1 being off the board: c1, d1, e1, c2,
  // d2, e2 for the queen; d1, e1, f1, d2, e2, f2 for the king. The bishops (4.2, the
  // timeline and turn pair): their twins on c1 and f1. The rooks move along one axis, and
  // (+1, 6) is void; the knight b1 has no leap that lands on +1 (it would need (+1, 2),
  // (+1, 6) or timeline +2); White's pawns capture towards timeline -1.
  expect_facts(
      facts,
      [](const RelationFact& f) {
        return f.attacker.colour() == Colour::White && f.attacker_timeline == 0 && f.victim_timeline == 1;
      },
      {"Qd1-Bc1", "Qd1-Qd1", "Qd1-Ke1", "Qd1-Pc2", "Qd1-Pd2", "Qd1-Pe2", "Ke1-Qd1", "Ke1-Ke1",
       "Ke1-Bf1", "Ke1-Pd2", "Ke1-Pe2", "Ke1-Pf2", "Bc1-Bc1", "Bf1-Bf1"},
      Where{.attacker_timeline = 0, .attacker_half_turn = 5, .attacker_on_copy = true,
            .victim_timeline = 1, .victim_half_turn = 4, .victim_on_copy = false,
            .victim_on_head = true, .en_passant = false, .dl = 1, .dt = -1, .passed = true});

  // White's pieces on +1 are its pieces this turn, read on the real multiverse: none of
  // them reaches timeline 0's passed copy, which is no board of the real multiverse.
  int white_on_plus_one = 0;
  for (const RelationFact& f : facts) {
    if (f.attacker.colour() != Colour::White || f.attacker_timeline != 1) continue;
    ++white_on_plus_one;
    CHECK(!f.passed);
    CHECK(!f.attacker_on_copy);
    CHECK(!f.victim_on_copy);
    CHECK(f.victim_timeline != 0 || f.victim_half_turn <= 4);
  }
  CHECK(white_on_plus_one > 20);
  // And by timeline and reading, every fact as the reading says.
  for (const RelationFact& f : facts) {
    const bool white_fact = f.attacker.colour() == Colour::White;
    CHECK_EQ(f.attacker_half_turn, f.attacker_timeline == 0 ? 5 : 4);
    CHECK_EQ(f.attacker_on_copy, white_fact ? f.attacker_timeline == 0 : f.attacker_timeline == 1);
    CHECK_EQ(f.passed, !(white_fact && f.attacker_timeline == 1));
  }
}

TEST(relations_hand_worked_en_passant) {
  // 1. e4 Nf6 2. e5 d5: Black's pawn arrives on d5 beside White's on e5, so the head
  // (0, 6) has the en-passant square d6 (S7). White to move.
  //
  // White's e5 pawn (4.6, S7): takes the knight on f6, and d5 en passant - a move to d6
  // whose victim stands on d5. Those are the only attacks. White's other pieces are on
  // their first two ranks, the black ones on their last two but for f6 and d5, and a move
  // into the past goes one turn back at most (two for a knight's leap), onto boards
  // where Black's pieces are still farther. Black's knight on f6 reaches e4, g4, h5 and d7
  // (empty), e8, h7 and d5 (its own), g8 (empty); Black's d5 pawn reaches c4 and e4,
  // empty.
  const GameState s = standard_after({{"e2", "e4"}, {"g8", "f6"}, {"e4", "e5"}, {"d7", "d5"}});
  REQUIRE(s.to_move() == Colour::White);
  REQUIRE_EQ(s.multiverse().head(0)->en_passant(), sq("d6"));
  const std::vector<RelationFact> facts = facts_of(s);
  const Where on_board{.attacker_timeline = 0, .attacker_half_turn = 6, .attacker_on_copy = false,
                       .victim_timeline = 0, .victim_half_turn = 6, .victim_on_copy = false,
                       .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = false};
  expect_facts(facts, [](const RelationFact& f) { return !f.defence() && !f.en_passant; }, {"Pe5-nf6"},
               on_board);
  Where ep = on_board;
  ep.en_passant = true;
  expect_facts(facts, [](const RelationFact& f) { return f.en_passant; }, {"Pe5-pd5"}, ep);
  // movegen's move goes to d6, with d5 as the captured pawn's square.
  MoveList moves;
  generate_moves(s, moves);
  int en_passant_moves = 0;
  for (const Move& m : moves) {
    if (!m.en_passant()) continue;
    ++en_passant_moves;
    CHECK_EQ(int{m.to_square}, sq("d6"));
    CHECK_EQ(int{m.aux_square}, sq("d5"));
  }
  CHECK_EQ(en_passant_moves, 1);
}

TEST(relations_hand_worked_a_passed_copy_has_no_en_passant_square) {
  // A board no game reaches, built by hand, so that the en-passant square matters to the
  // colour passed: a white pawn on d5, a black pawn on e5 beside it, and the en-passant
  // square e6 (as if e7-e5 had just been played).
  //
  // At half-turn 2, White to move and the mover, the board is read as it is: the d5 pawn
  // takes e5 en passant (S7). Black's e5 pawn, read from its copy, reaches d4 and f4,
  // empty.
  const BoardRef board = board_of({{"d5", Piece(PieceKind::Pawn, Colour::White)},
                                   {"e5", Piece(PieceKind::Pawn, Colour::Black)}},
                                  "e6");
  {
    const GameState s(multiverse_of(0, {Line{2, {board}}}, Colour::White));
    expect_facts(
        facts_of(s), [](const RelationFact&) { return true; }, {"Pd5-pe5"},
        Where{.attacker_timeline = 0, .attacker_half_turn = 2, .attacker_on_copy = false,
              .victim_timeline = 0, .victim_half_turn = 2, .victim_on_copy = false,
              .victim_on_head = true, .en_passant = true, .dl = 0, .dt = 0, .passed = false});
  }
  // At half-turn 3, Black to move: White is read from its passed copy at half-turn 4,
  // which has no en-passant square (spec 7.3; R1's construction: no double step was
  // made), so the d5 pawn takes nothing - c6 and e6 are empty. Black's e5 pawn reaches
  // d4 and f4, empty. No fact at all.
  {
    const GameState s(multiverse_of(0, {Line{3, {board}}}, Colour::Black));
    CHECK(facts_of(s).empty());
  }
}

TEST(relations_hand_worked_a_promoting_capture_counts_once) {
  // 1. h4 g5 2. hxg5 h6 3. gxh6 Nf6 4. h7 Ng8: White's pawn on h7, Black's knight back on
  // g8, White to move at (0, 10). The pawn takes the knight forward-diagonally onto the
  // last rank (4.6) and promotes (S8); h8, straight ahead, holds Black's rook. Under the
  // promotion set {queen, rook, bishop, knight} movegen lists that capture four times,
  // once per piece: one relation, as under the queen alone.
  RuleOptions four;
  four.promotions = PromotionSet::of({PieceKind::Queen, PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight});
  std::vector<std::vector<RelationFact>> by_rules;
  for (const RuleOptions& rules : {RuleOptions{}, four}) {
    const GameState s = standard_after({{"h2", "h4"},
                                        {"g7", "g5"},
                                        {"h4", "g5"},
                                        {"h7", "h6"},
                                        {"g5", "h6"},
                                        {"g8", "f6"},
                                        {"h6", "h7"},
                                        {"f6", "g8"}},
                                       rules);
    REQUIRE(s.to_move() == Colour::White);
    REQUIRE_EQ(s.multiverse().timeline(0)->last_half_turn(), 10);
    MoveList moves;
    generate_moves(s, moves);
    int promoting = 0;
    for (const Move& m : moves) {
      if (m.capture() && m.from_square == sq("h7") && m.to_square == sq("g8")) {
        CHECK(m.promotes());
        ++promoting;
      }
    }
    CHECK_EQ(promoting, rules.promotions == four.promotions ? 4 : 1);
    const std::vector<RelationFact> facts = facts_of(s);
    expect_facts(
        facts,
        [](const RelationFact& f) { return f.attacker.colour() == Colour::White && f.attacker_square == sq("h7"); },
        {"Ph7-ng8"},
        Where{.attacker_timeline = 0, .attacker_half_turn = 10, .attacker_on_copy = false,
              .victim_timeline = 0, .victim_half_turn = 10, .victim_on_copy = false,
              .victim_on_head = true, .en_passant = false, .dl = 0, .dt = 0, .passed = false});
    by_rules.push_back(facts);
  }
  // The promotion set changes no relation.
  CHECK(by_rules[0] == by_rules[1]);
}

TEST(relations_hand_worked_an_inactive_timelines_history_under_q20) {
  // Three timelines, built by hand: 0 and +1 run from half-turn 2 to 3, empty; +2, White's
  // second creation while Black has made none, is inactive (T10). Its boards: (+2, 2) a
  // black knight on d4, (+2, 3) empty, (+2, 4) a white rook on d4. Black is to move; the
  // present is half-turn 3. White, not the mover, is to move on +2: read on White's
  // passed multiverse from the head, where copies stand on (0, 4) and (+1, 4).
  //
  // The rook (4.1) goes back one turn along its own square to (+2, 2) and takes the
  // knight there - a history board of an inactive timeline, which by default is a
  // destination like any other (Q20). Down the timeline axis it crosses the empty copies
  // (+1, 4) and (0, 4) and leaves the multiverse; its board is otherwise empty.
  // Under Q20's alternative an inactive timeline's history board is no destination: no
  // relation at all. (The knight, on a history board, is no attacker.)
  RuleOptions q20;
  q20.inactive_history_is_destination = false;
  for (const RuleOptions& rules : {RuleOptions{}, q20}) {
    const BoardRef empty = board_of({});
    const GameState s(
        multiverse_of(0,
                      {Line{2, {empty, empty}}, Line{2, {empty, empty}},
                       Line{2,
                            {board_of({{"d4", Piece(PieceKind::Knight, Colour::Black)}}), empty,
                             board_of({{"d4", Piece(PieceKind::Rook, Colour::White)}})}}},
                      Colour::Black),
        rules);
    REQUIRE(s.inactive_timelines() == std::vector<int>({2}));
    REQUIRE_EQ(s.present(), 3);
    const std::vector<std::string> expected =
        rules.inactive_history_is_destination ? std::vector<std::string>{"Rd4-nd4"} : std::vector<std::string>{};
    expect_facts(
        facts_of(s), [](const RelationFact&) { return true; }, expected,
        Where{.attacker_timeline = 2, .attacker_half_turn = 4, .attacker_on_copy = false,
              .victim_timeline = 2, .victim_half_turn = 2, .victim_on_copy = false,
              .victim_on_head = false, .en_passant = false, .dl = 0, .dt = -1, .passed = true});
  }
}

// ==== the facts against movegen, by other routes, on random games ===============================

TEST(relations_attacks_equal_the_engines_captures_by_two_routes) {
  // At every turn start of the random games:
  //  (a) the mover's facts on heads where it is to move are read on the real multiverse,
  //      and their attacks are exactly generate_moves' captures, a promoting capture
  //      once, an en-passant capture's victim on the captured pawn's square;
  //  (b) for each colour and head, the attack facts are exactly the captures of that
  //      colour's pieces there, generated piece by piece (append_moves_from) on the real
  //      multiverse or on a passed multiverse built here, as the reading prescribes, and
  //      mapped to facts here.
  // Compared as sorted lists, so that a missing fact and a spurious or repeated one fail.
  std::size_t turn_starts = 0;
  std::size_t mover_attacks = 0;
  std::size_t passed_attacks = 0;
  std::size_t promotions_folded = 0;
  std::size_t en_passant = 0;
  std::size_t onto_copies_elsewhere = 0;  // a victim on another timeline's passed copy
  std::size_t with_inactive_under_q20 = 0;
  std::size_t odd_steps = 0;
  RelationScratch scratch;
  std::vector<RelationFact> facts;
  MoveList moves;
  using CaptureKey = std::array<int, 9>;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      const Multiverse& real = s.multiverse();
      const Colour mover = s.to_move();
      ++turn_starts;
      if (!s.rules().inactive_history_is_destination && !s.inactive_timelines().empty()) ++with_inactive_under_q20;
      fractal::relation_facts(s, facts, scratch);

      // (a)
      generate_moves(s, moves);
      std::vector<CaptureKey> expected;
      std::size_t captures = 0;
      for (const Move& m : moves) {
        if (!m.capture()) continue;
        ++captures;
        expected.push_back(CaptureKey{m.from_timeline, m.from_half_turn, m.from_square, m.to_timeline,
                                      m.to_half_turn, m.en_passant() ? m.aux_square : m.to_square,
                                      m.piece.code(), m.captured.code(), m.en_passant() ? 1 : 0});
      }
      std::sort(expected.begin(), expected.end());
      expected.erase(std::unique(expected.begin(), expected.end()), expected.end());
      promotions_folded += captures - expected.size();
      std::vector<CaptureKey> found;
      for (const RelationFact& f : facts) {
        const bool to_move_here = to_move_at(f.attacker_half_turn) == f.attacker.colour();
        const bool own_head = f.attacker.colour() == mover && to_move_here;
        CHECK_EQ(f.passed, !own_head);
        CHECK_EQ(f.attacker_on_copy, !to_move_here);
        // Inputs (spec 7.3): every attack, and a defence onto a board that is its
        // timeline's head in the real multiverse - read here from the multiverse.
        const bool onto_head = real.timeline(f.victim_timeline)->last_half_turn() == f.victim_half_turn;
        CHECK_EQ(f.victim_on_head, onto_head);
        CHECK_EQ(fractal::is_input(f), !f.defence() || onto_head);
        // J2: the board read is the latest of its timeline, so a relation that keeps its
        // timeline goes back in time, whole turns at a time (L4).
        if (f.dl == 0 && (f.dt != 0 || f.victim_half_turn != f.attacker_half_turn)) CHECK(f.dt < 0);
        if (f.victim_on_copy && f.victim_timeline != f.attacker_timeline) ++onto_copies_elsewhere;
        if (f.en_passant) ++en_passant;
        if (f.defence()) continue;
        if (!own_head) {
          ++passed_attacks;
          continue;
        }
        ++mover_attacks;
        found.push_back(CaptureKey{f.attacker_timeline, f.attacker_half_turn, f.attacker_square,
                                   f.victim_timeline, f.victim_half_turn, f.victim_square,
                                   f.attacker.code(), f.victim.code(), f.en_passant ? 1 : 0});
      }
      std::sort(found.begin(), found.end());
      if (found != expected) {
        fail_at(__FILE__, __LINE__, game, turn,
                "the mover's attacks (" + std::to_string(found.size()) + ") are not its captures (" +
                    std::to_string(expected.size()) + ")");
      }

      // (b)
      for (const Colour c : {Colour::White, Colour::Black}) {
        const Multiverse passed = passed_by_hand(real, c);
        const std::vector<RelationFact> by_pieces = attacks_piece_by_piece(s, c, passed, odd_steps);
        std::vector<RelationFact> attacks;
        for (const RelationFact& f : facts) {
          if (f.attacker.colour() == c && !f.defence()) attacks.push_back(f);
        }
        if (sorted(attacks) != by_pieces) {
          fail_at(__FILE__, __LINE__, game, turn,
                  std::string(c == Colour::White ? "White" : "Black") + "'s attacks (" +
                      std::to_string(attacks.size()) + ") are not its pieces' captures (" +
                      std::to_string(by_pieces.size()) + ")");
        }
      }
    }
  }
  CHECK_EQ(odd_steps, std::size_t{0});
  // What the comparison covered. (As recorded: 812 turn starts; 7,381 attacks of the
  // mover's this turn and 9,333 read on passed multiverses; 123 promoting captures'
  // repeats folded; 8 en-passant facts; 32,579 facts onto another timeline's passed copy;
  // 39 turn starts under Q20's alternative with an inactive timeline.)
  CHECK(turn_starts > 700);
  CHECK(mover_attacks > 5000);
  CHECK(passed_attacks > 5000);
  CHECK(promotions_folded > 50);
  CHECK(en_passant > 0);
  CHECK(onto_copies_elsewhere > 10000);
  CHECK(with_inactive_under_q20 > 10);
}

TEST(relations_a_defence_is_the_capture_it_would_be_were_that_piece_an_enemy) {
  // Spec 7.3's definition, by recolouring: an own piece made an enemy where it stands
  // must be captured by exactly the pieces that had a defence onto it, read where they
  // were read, with the same displacement. Pieces on head boards (all of them on small
  // positions, a seeded sample on large ones) are recoloured with replace_head; pieces on
  // history boards (a seeded sample) in a multiverse rebuilt with that one board
  // replaced.
  //
  // What else recolouring changes, and why it does not matter here. Occupancy is the same,
  // so every path is blocked as before (J7). Castling rights and the castling attack test
  // (S1, S2) change, but castling never captures. En passant reads the square of the board
  // read from: a recoloured piece standing where the pawn stands that its own colour's
  // pawns would take en passant there could add a capture with no defence behind it. Only
  // a head its colour is to move on is read with its square (a copy has none, and history
  // boards are never read from), so such a piece is left out and counted. In engine games
  // none qualifies: the pawn there is always the double-stepper's, the other colour's.
  // Q19's alternative would let a slide pass its own earlier self without a defence; no
  // game here plays under it. Q8 and Q20 bar a landing alike for a capture and a defence.
  t5d_test::Rng rng(7300);
  RelationScratch scratch;
  std::vector<RelationFact> after;
  std::size_t on_heads = 0;
  std::size_t on_history = 0;
  std::size_t undefended = 0;
  std::size_t defended_by_several = 0;
  std::size_t defended_across_boards = 0;
  std::size_t onto_copies = 0;
  std::size_t left_out = 0;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      const Multiverse& real = s.multiverse();
      const std::vector<RelationFact> facts = facts_of(s);

      const auto compare = [&](const Multiverse& recoloured, int q, int hq, int square, Colour c) {
        std::vector<FactKey> defenders;
        for (const RelationFact& f : facts) {
          if (f.defence() && f.attacker.colour() == c && f.victim_timeline == q && f.victim_half_turn == hq &&
              f.victim_square == square) {
            defenders.push_back(key_but_victim_colour(f));
            if (f.dl != 0 || f.dt != 0) ++defended_across_boards;
            if (f.victim_on_copy) ++onto_copies;
          }
        }
        fractal::relation_facts(recoloured, s.rules(), s.to_move(), s.inactive_timelines(), after, scratch);
        std::vector<FactKey> attackers;
        for (const RelationFact& f : after) {
          if (f.attacker.colour() != c || f.victim_timeline != q || f.victim_half_turn != hq ||
              f.victim_square != square) {
            continue;
          }
          CHECK(!f.defence());
          CHECK(!f.en_passant);
          attackers.push_back(key_but_victim_colour(f));
        }
        std::sort(defenders.begin(), defenders.end());
        std::sort(attackers.begin(), attackers.end());
        if (defenders != attackers) {
          fail_at(__FILE__, __LINE__, game, turn,
                  "the piece on (" + std::to_string(q) + ", " + std::to_string(hq) + ") " + square_name(square) +
                      " has " + std::to_string(defenders.size()) + " defences and " +
                      std::to_string(attackers.size()) + " captures once recoloured");
        }
        if (defenders.empty()) ++undefended;
        if (defenders.size() >= 2) ++defended_by_several;
      };

      // Pieces on heads.
      std::vector<std::pair<int, int>> pieces;
      for (const TimelineRef& t : real.timelines()) {
        for (std::uint64_t bits = t->head()->occupied(); bits != 0; bits &= bits - 1) {
          pieces.emplace_back(t->position(), std::countr_zero(bits));
        }
      }
      // All of them on a position of up to `keep` pieces on its heads, a seeded sample of
      // `keep` on a larger one.
      const std::size_t keep = 40;
      for (std::size_t i = 0; i < pieces.size() && i < keep; ++i) {
        const std::size_t j = i + static_cast<std::size_t>(rng.below(static_cast<int>(pieces.size() - i)));
        std::swap(pieces[i], pieces[j]);
      }
      if (pieces.size() > keep) pieces.resize(keep);
      for (const auto& [q, square] : pieces) {
        const Board& head = *real.head(q);
        const Piece x = head.at(square);
        const int hq = real.timeline(q)->last_half_turn();
        // Only a head read as it is (its colour to move there) keeps its en-passant square.
        if (to_move_at(hq) == x.colour() && en_passant_victim_square(head, square, x.colour())) {
          ++left_out;
          continue;
        }
        BoardBuilder b(head);
        b.put(square, Piece(x.kind(), opposite(x.colour()), x.unmoved()));
        Multiverse recoloured = real;
        recoloured.replace_head(q, b.publish());
        compare(recoloured, q, hq, square, x.colour());
        ++on_heads;
      }

      // Pieces on history boards: the rebuild first reproduces the multiverse exactly.
      const Multiverse same = rebuilt(real, 0, 0, BoardRef{});
      CHECK(same == real);
      CHECK_EQ(same.zobrist(), real.zobrist());
      for (int k = 0; k < 6; ++k) {
        const Timeline& t = *real.timelines()[static_cast<std::size_t>(rng.below(real.timeline_count()))];
        if (t.length() < 2) continue;
        const int hq = t.first_half_turn() + rng.below(t.length() - 1);
        const Board& board = *t.board_at(hq);
        if (board.occupied() == 0) continue;
        int square = rng.below(kSquareCount);
        while (board.at(square).empty()) square = (square + 1) % kSquareCount;
        const Piece x = board.at(square);
        BoardBuilder b(board);
        b.put(square, Piece(x.kind(), opposite(x.colour()), x.unmoved()));
        compare(rebuilt(real, t.position(), hq, b.publish()), t.position(), hq, square, x.colour());
        ++on_history;
      }
    }
  }
  // (As recorded: 23,488 pieces on heads and 4,486 on history boards recoloured; 8,397 of
  // them undefended and 11,122 defended twice or more; 17,636 defences from another board
  // and 21,167 onto a passed copy compared.)
  CHECK(on_heads > 15000);
  CHECK(on_history > 3000);
  CHECK(undefended > 5000);
  CHECK(defended_by_several > 5000);
  CHECK(defended_across_boards > 10000);
  CHECK(onto_copies > 10000);
  CHECK_EQ(left_out, std::size_t{0});
}

TEST(relations_each_relation_appears_once_in_the_documented_order) {
  // At every turn start: no two facts have the same attacker (timeline and square: one
  // piece per square of a head) and the same victim (board and square); White's facts
  // come before Black's; within a colour by ascending timeline of the attacker's head;
  // within a head the attacks before the defences, each in movegen's order - read here
  // from append_moves_of on a passed multiverse built here, a promoting capture's
  // repeats dropped where they follow one another.
  using Place = std::array<int, 5>;
  std::size_t heads = 0;
  MoveList moves;
  RelationList geo;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      const Multiverse& real = s.multiverse();
      const std::vector<RelationFact> facts = facts_of(s);

      std::vector<Place> places;
      for (const RelationFact& f : facts) {
        places.push_back(Place{f.attacker_timeline, f.attacker_square, f.victim_timeline, f.victim_half_turn,
                               f.victim_square});
      }
      std::sort(places.begin(), places.end());
      if (std::adjacent_find(places.begin(), places.end()) != places.end()) {
        fail_at(__FILE__, __LINE__, game, turn, "a relation appears twice");
      }

      std::array<int, 3> last{-1, real.min_timeline(), 0};  // colour, timeline, attack 0 / defence 1
      for (const RelationFact& f : facts) {
        const std::array<int, 3> at{index_of(f.attacker.colour()), f.attacker_timeline, f.defence() ? 1 : 0};
        if (at < last) fail_at(__FILE__, __LINE__, game, turn, "facts out of the documented order");
        last = at;
      }

      // movegen's order within each head: (from square, to timeline, to half-turn, victim square).
      using Step = std::array<int, 4>;
      for (const Colour c : {Colour::White, Colour::Black}) {
        const Multiverse passed = passed_by_hand(real, c);
        for (const TimelineRef& t : real.timelines()) {
          const int p = t->position();
          const int h = t->last_half_turn();
          if (t->head()->pieces(c) == 0) continue;
          ++heads;
          const bool c_here = to_move_at(h) == c;
          const Multiverse& mv = c_here && c == s.to_move() ? real : passed;
          moves.clear();
          geo.clear();
          append_moves_of(mv, s.rules(), c, p, moves, geo, RelationKinds{true, false, false}, s.inactive_timelines());
          std::vector<Step> expected;
          const Move* previous = nullptr;
          for (const Move& m : moves) {
            if (!m.capture()) continue;
            const bool repeat = previous != nullptr && previous->promotes() && m.promotes() &&
                                previous->from_square == m.from_square && previous->to_timeline == m.to_timeline &&
                                previous->to_half_turn == m.to_half_turn && previous->to_square == m.to_square;
            previous = &m;
            if (repeat) continue;
            expected.push_back(Step{m.from_square, m.to_timeline, m.to_half_turn,
                                    m.en_passant() ? m.aux_square : m.to_square});
          }
          for (const GeometricRelation& r : geo) {
            expected.push_back(Step{r.from_square, r.to_timeline, r.to_half_turn, r.to_square});
          }
          std::vector<Step> found;
          for (const RelationFact& f : facts) {
            if (f.attacker.colour() != c || f.attacker_timeline != p) continue;
            found.push_back(Step{f.attacker_square, f.victim_timeline,
                                 f.victim_half_turn + (f.victim_on_copy ? 1 : 0), f.victim_square});
          }
          if (found != expected) fail_at(__FILE__, __LINE__, game, turn, "a head's facts are not in movegen's order");
        }
      }
    }
  }
  CHECK(heads > 3000);  // as recorded, 4,125
}

TEST(relations_never_change_the_moves) {
  // Asking movegen for relations as well changes none of its moves, nor their order: on
  // the real multiverse and on each colour's passed multiverse, for every timeline, and
  // for the mover's generate_moves (docs/gates/G0.md, item 4).
  std::size_t lists = 0;
  MoveList plain;
  MoveList with;
  RelationList geo;
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) {
      const Multiverse& real = s.multiverse();
      for (const Colour c : {Colour::White, Colour::Black}) {
        const Multiverse passed = passed_by_hand(real, c);
        for (const Multiverse* mv : {&real, &passed}) {
          for (const TimelineRef& t : mv->timelines()) {
            plain.clear();
            append_moves_of(*mv, s.rules(), c, t->position(), plain, s.inactive_timelines());
            for (const RelationKinds kinds : {RelationKinds{true, false, false}, RelationKinds{true, true, true}}) {
              with.clear();
              geo.clear();
              append_moves_of(*mv, s.rules(), c, t->position(), with, geo, kinds, s.inactive_timelines());
              CHECK(with == plain);
              ++lists;
            }
          }
        }
      }
      generate_moves(s, plain);
      generate_moves(s, with, geo, RelationKinds{true, true, true});
      CHECK(with == plain);
    }
  }
  CHECK(lists > 10000);  // as recorded, 16,712
}

// ==== the contract ===============================================================================

TEST(relations_movegens_contract_broken_throws) {
  // What movegen never produces, handed to the per-head step directly: each must throw
  // std::logic_error naming what is wrong. Standard - Turn Zero's start: timeline 0 holds
  // (0, 1), the T0 board with Black to move, and the head (0, 2), White to move. White
  // read there on the real multiverse.
  using fractal::detail::HeadReading;
  const GameState s = variant_start(variant_named("Standard - Turn Zero"));
  const Multiverse& real = s.multiverse();
  REQUIRE_EQ(real.timeline(0)->first_half_turn(), 1);
  REQUIRE_EQ(real.timeline(0)->last_half_turn(), 2);
  const Board& head = *real.head(0);
  HeadReading white;
  white.colour = Colour::White;
  white.timeline = 0;
  white.half_turn = 2;

  const auto run = [&](const std::vector<Move>& moves, const std::vector<GeometricRelation>& relations,
                       const HeadReading& reading) {
    std::vector<RelationFact> out;
    fractal::detail::append_head_facts(real, reading, moves, relations, out);
    return out;
  };
  const auto attacks = [&](const Move& m) { return run({m}, {}, white); };
  const auto defences = [&](const GeometricRelation& r) { return run({}, {r}, white); };

  // A well-formed capture as the step sees it (it does not re-derive geometry): the queen
  // on d1 takes the pawn on d7.
  Move m;
  m.from_timeline = 0;
  m.from_half_turn = 2;
  m.to_timeline = 0;
  m.to_half_turn = 2;
  m.from_square = static_cast<std::int8_t>(sq("d1"));
  m.to_square = static_cast<std::int8_t>(sq("d7"));
  m.piece = head.at(sq("d1"));
  m.captured = head.at(sq("d7"));
  m.flags = Move::kCapture;
  {
    const std::vector<RelationFact> out = attacks(m);
    REQUIRE_EQ(out.size(), std::size_t{1});
    CHECK_EQ(brief(out[0]), std::string("Qd1-pd7"));
    CHECK(!out[0].defence());
  }
  const auto broken = [&](auto change) {
    Move bad = m;
    change(bad);
    return bad;
  };
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.captured = Piece{}; })), std::logic_error,
                    "a capture with no captured piece");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.flags = 0; })), std::logic_error, "without the capture flag");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.from_half_turn = 1; })), std::logic_error, "not the board read");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.from_timeline = 1; })), std::logic_error, "not the board read");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.from_square = static_cast<std::int8_t>(sq("e4")); })),
                    std::logic_error, "capturing piece that is not");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.piece = Piece(PieceKind::Queen, Colour::Black); })),
                    std::logic_error, "capturing piece that is not");
  CHECK_THROWS_WITH(attacks(broken([&](Move& x) {
                      x.to_square = static_cast<std::int8_t>(sq("d2"));
                      x.captured = head.at(sq("d2"));
                    })),
                    std::logic_error, "a capture of a piece of the capturing colour");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.captured = Piece(PieceKind::Knight, Colour::Black); })),
                    std::logic_error, "not the piece on its square of the real board");
  // An en-passant capture whose captured pawn's square holds no such pawn, and one between boards.
  constexpr auto kEnPassantCapture = static_cast<std::uint8_t>(Move::kCapture | Move::kEnPassant);
  CHECK_THROWS_WITH(attacks(broken([](Move& x) {
                      x.flags = kEnPassantCapture;
                      x.aux_square = static_cast<std::int8_t>(sq("e5"));
                    })),
                    std::logic_error, "not the piece on its square of the real board");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) {
                      x.flags = kEnPassantCapture;
                      x.to_half_turn = 0;
                    })),
                    std::logic_error, "en-passant capture between boards");
  // Targets: an odd half-turn step (onto the T0 board, whose d7 pawn is there), a board
  // past the head of the real multiverse, a timeline it lacks, a half-turn before the
  // timeline's first board.
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.to_half_turn = 1; })), std::logic_error,
                    "an odd half-turn difference");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.to_half_turn = 3; })), std::logic_error,
                    "beyond its timeline's head in a reading of the real multiverse");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.to_timeline = 3; })), std::logic_error,
                    "which the real multiverse lacks");
  CHECK_THROWS_WITH(attacks(broken([](Move& x) { x.to_half_turn = 0; })), std::logic_error,
                    "neither in the real multiverse nor a passed copy");
  // Repeats: a capture listed twice, and a promoting capture whose repeat names the same
  // promotion piece; a promoting capture's repeats with other pieces fold into one.
  const std::vector<Move> twice{m, m};
  CHECK_THROWS_WITH(run(twice, {}, white), std::logic_error, "a capture repeated");
  Move queen = m;
  queen.flags = static_cast<std::uint8_t>(Move::kCapture | Move::kPromotion);
  queen.promotion = PieceKind::Queen;
  Move rook = queen;
  rook.promotion = PieceKind::Rook;
  const std::vector<Move> promotions{queen, rook};
  CHECK_EQ(run(promotions, {}, white).size(), std::size_t{1});
  const std::vector<Move> queen_twice{queen, queen};
  CHECK_THROWS_WITH(run(queen_twice, {}, white), std::logic_error, "a capture repeated");
  // Readings of no head board, or from a copy on the real multiverse.
  HeadReading history = white;
  history.half_turn = 1;
  CHECK_THROWS_WITH(run({m}, {}, history), std::logic_error, "no head board");
  HeadReading copy_on_real = white;
  copy_on_real.on_copy = true;
  CHECK_THROWS_WITH(run({}, {}, copy_on_real), std::logic_error, "from a passed copy on the real multiverse");

  // A well-formed defence: the queen on d1 defends the bishop on c1.
  GeometricRelation r;
  r.from_timeline = 0;
  r.from_half_turn = 2;
  r.to_timeline = 0;
  r.to_half_turn = 2;
  r.from_square = static_cast<std::int8_t>(sq("d1"));
  r.to_square = static_cast<std::int8_t>(sq("c1"));
  r.kind = GeometricRelation::Kind::Defence;
  {
    const std::vector<RelationFact> out = defences(r);
    REQUIRE_EQ(out.size(), std::size_t{1});
    CHECK_EQ(brief(out[0]), std::string("Qd1-Bc1"));
    CHECK(out[0].defence());
  }
  const auto broken_relation = [&](auto change) {
    GeometricRelation bad = r;
    change(bad);
    return bad;
  };
  CHECK_THROWS_WITH(defences(broken_relation([](GeometricRelation& x) { x.kind = GeometricRelation::Kind::XRay; })),
                    std::logic_error, "a kind not asked for");
  CHECK_THROWS_WITH(defences(broken_relation([](GeometricRelation& x) { x.kind = GeometricRelation::Kind::Pin; })),
                    std::logic_error, "a kind not asked for");
  CHECK_THROWS_WITH(defences(broken_relation([](GeometricRelation& x) { x.from_half_turn = 3; })), std::logic_error,
                    "not the board read");
  CHECK_THROWS_WITH(
      defences(broken_relation([](GeometricRelation& x) { x.from_square = static_cast<std::int8_t>(sq("e4")); })),
      std::logic_error, "defending square that holds no piece");
  CHECK_THROWS_WITH(
      defences(broken_relation([](GeometricRelation& x) { x.from_square = static_cast<std::int8_t>(sq("d7")); })),
      std::logic_error, "defending square that holds no piece");
  CHECK_THROWS_WITH(
      defences(broken_relation([](GeometricRelation& x) { x.to_square = static_cast<std::int8_t>(sq("e4")); })),
      std::logic_error, "a defence onto a square that is empty on the real board");
  CHECK_THROWS_WITH(
      defences(broken_relation([](GeometricRelation& x) { x.to_square = static_cast<std::int8_t>(sq("d7")); })),
      std::logic_error, "a defence onto a piece of the other colour");
  CHECK_THROWS_WITH(defences(broken_relation([](GeometricRelation& x) { x.to_half_turn = 1; })), std::logic_error,
                    "an odd half-turn difference");
  CHECK_THROWS_WITH(defences(broken_relation([](GeometricRelation& x) { x.to_timeline = 2; })), std::logic_error,
                    "which the real multiverse lacks");
}

// ==== the scopes (spec 8.5, NM6; arm NX4) ========================================================
//
// Each property in a case of its own: the facts read with attacks alone; the work that
// reading asks of movegen, from the scratch's counts (the facts cannot show it); no
// relations; the default; an unknown scope.

namespace {

// The full reading's attacks, in its order.
std::vector<RelationFact> attacks_of(const std::vector<RelationFact>& facts) {
  std::vector<RelationFact> out;
  for (const RelationFact& f : facts) {
    if (!f.defence()) out.push_back(f);
  }
  return out;
}

// The head readings a reading makes, counted here from the reading's definition: one per
// colour and head holding that colour's pieces.
std::uint64_t head_readings(const GameState& s) {
  std::uint64_t n = 0;
  for (const Colour c : {Colour::White, Colour::Black}) {
    for (const TimelineRef& t : s.multiverse().timelines()) n += t->head()->pieces(c) != 0 ? std::uint64_t{1} : std::uint64_t{0};
  }
  return n;
}

}  // namespace

TEST(relations_attacks_alone_are_the_full_readings_attacks_in_order) {
  // On every turn start of the random games, through both entry points: the facts read
  // with attacks alone are exactly the attacks of the full reading - every one, field for
  // field, in the same order - and no defence.
  using fractal::RelationScope;
  std::size_t turn_starts = 0;
  std::size_t attacks = 0;
  std::size_t dropped = 0;
  RelationScratch scratch;
  std::vector<RelationFact> full;
  std::vector<RelationFact> alone;
  std::vector<RelationFact> alone_by_multiverse;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      fractal::relation_facts(s, full, scratch);
      fractal::relation_facts(s, alone, scratch, RelationScope::AttacksAlone);
      fractal::relation_facts(s.multiverse(), s.rules(), s.to_move(), s.inactive_timelines(), alone_by_multiverse, scratch,
                              RelationScope::AttacksAlone);
      const std::vector<RelationFact> expected = attacks_of(full);
      if (alone != expected) fail_at(__FILE__, __LINE__, game, turn, "attacks alone are not the full reading's attacks");
      if (alone_by_multiverse != expected) {
        fail_at(__FILE__, __LINE__, game, turn, "attacks alone, read from the multiverse, are not the full reading's attacks");
      }
      ++turn_starts;
      attacks += alone.size();
      dropped += full.size() - expected.size();
    }
  }
  CHECK_EQ(turn_starts, std::size_t{812});
  CHECK_EQ(attacks, std::size_t{16714});    // the attacks pinned below
  CHECK_EQ(dropped, std::size_t{247166});  // the defences pinned below, onto heads and onto history
}

TEST(relations_attacks_alone_ask_movegen_for_no_defence_record) {
  // The saving, from the scratch's counts, on every turn start of the random games: with
  // attacks alone, movegen is called once per colour and head holding its pieces, as in
  // the full reading, and no call asks for a defence record nor gets one back. The full
  // reading's counts show the counts are live: every call asks, and one record comes back
  // per defence fact.
  using fractal::RelationScope;
  std::uint64_t calls = 0;
  std::uint64_t records = 0;
  std::vector<RelationFact> facts;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      const std::uint64_t heads = head_readings(s);
      RelationScratch alone;
      fractal::relation_facts(s, facts, alone, RelationScope::AttacksAlone);
      const fractal::MovegenCounts& a = alone.counts;
      if (a.readings != 1 || a.calls != heads || a.defence_requests != 0 || a.defence_records != 0) {
        fail_at(__FILE__, __LINE__, game, turn,
                "attacks alone: " + std::to_string(a.calls) + " calls of " + std::to_string(heads) + ", " +
                    std::to_string(a.defence_requests) + " asking for defences, " + std::to_string(a.defence_records) +
                    " defence records");
      }
      RelationScratch full;
      fractal::relation_facts(s, facts, full);
      const fractal::MovegenCounts& f = full.counts;
      const auto defences = static_cast<std::uint64_t>(std::count_if(facts.begin(), facts.end(), [](const RelationFact& x) { return x.defence(); }));
      if (f.readings != 1 || f.calls != heads || f.defence_requests != heads || f.defence_records != defences) {
        fail_at(__FILE__, __LINE__, game, turn, "the full reading's counts are not its calls and its defences");
      }
      // The same passed multiverses are built.
      if (a.passed_multiverses != f.passed_multiverses) fail_at(__FILE__, __LINE__, game, turn, "passed multiverses differ");
      calls += a.calls;
      records += f.defence_records;
    }
  }
  CHECK(calls > 3000);  // as recorded, 4,125: the heads the order case reads
  CHECK_EQ(records, std::uint64_t{247166});
}

TEST(relations_none_reads_nothing) {
  // With no relations, on every turn start of the random games and through both entry
  // points: no facts - a list that held some is cleared - and movegen is never called, nor
  // a passed multiverse built.
  using fractal::RelationScope;
  std::size_t turn_starts = 0;
  std::size_t cleared = 0;
  fractal::MovegenCounts one_reading;
  one_reading.readings = 1;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      const std::vector<RelationFact> full = facts_of(s);
      cleared += full.empty() ? std::size_t{0} : std::size_t{1};
      RelationScratch by_state;
      std::vector<RelationFact> facts = full;
      fractal::relation_facts(s, facts, by_state, RelationScope::None);
      if (!facts.empty()) fail_at(__FILE__, __LINE__, game, turn, "facts with no relations");
      if (!(by_state.counts == one_reading)) {
        fail_at(__FILE__, __LINE__, game, turn, "no relations, yet movegen was called " + std::to_string(by_state.counts.calls) + " times");
      }
      RelationScratch by_multiverse;
      facts = full;
      fractal::relation_facts(s.multiverse(), s.rules(), s.to_move(), s.inactive_timelines(), facts, by_multiverse,
                              RelationScope::None);
      if (!facts.empty()) fail_at(__FILE__, __LINE__, game, turn, "facts with no relations, read from the multiverse");
      if (!(by_multiverse.counts == one_reading)) {
        fail_at(__FILE__, __LINE__, game, turn, "no relations, read from the multiverse, yet movegen was called");
      }
      ++turn_starts;
    }
  }
  CHECK_EQ(turn_starts, std::size_t{812});
  CHECK(cleared > 800);  // lists that held facts were cleared
}

TEST(relations_the_default_scope_is_attacks_and_defences) {
  // A caller that names no scope reads the whole reading: the same facts as with the full
  // scope named, on every turn start of the random games.
  RelationScratch scratch;
  std::vector<RelationFact> unnamed;
  std::vector<RelationFact> named;
  std::size_t facts = 0;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      fractal::relation_facts(s, unnamed, scratch);
      fractal::relation_facts(s, named, scratch, fractal::RelationScope::AttacksAndDefences);
      if (unnamed != named) fail_at(__FILE__, __LINE__, game, turn, "the default reading is not the full one");
      facts += named.size();
    }
  }
  CHECK_EQ(facts, std::size_t{16714 + 130891 + 116275});
  CHECK_EQ(std::string(fractal::scope_name(fractal::RelationScope::AttacksAndDefences)), std::string("attacks and defences"));
  CHECK_EQ(std::string(fractal::scope_name(fractal::RelationScope::AttacksAlone)), std::string("attacks alone"));
  CHECK_EQ(std::string(fractal::scope_name(fractal::RelationScope::None)), std::string("none"));
}

TEST(relations_an_unknown_scope_is_refused) {
  // A scope that is none of the three throws std::invalid_argument, before anything is
  // read or cleared.
  const GameState s = variant_start(variant_named("Standard"));
  RelationScratch scratch;
  std::vector<RelationFact> facts = facts_of(s);
  const std::size_t before = facts.size();
  REQUIRE(before > 0);
  CHECK_THROWS_WITH(fractal::relation_facts(s, facts, scratch, static_cast<fractal::RelationScope>(3)), std::invalid_argument,
                    "none of the three");
  CHECK_EQ(facts.size(), before);
  CHECK_EQ(scratch.counts.readings, std::uint64_t{0});
}

// ==== the pins ===================================================================================

TEST(relations_pin_the_totals_on_the_random_games) {
  // Totals over every turn start of the random games, and a hash of every fact in output
  // order. RECORDED FROM THIS IMPLEMENTATION (src/relations.cpp as first written, 3
  // December 2026), not worked out: they hold a later, faster scan equal to this
  // reference, fact for fact and in order. A change that moves them changes the facts;
  // record them again only on purpose, with the reason in the gate report.
  std::size_t turn_starts = 0;
  std::size_t attacks = 0;
  std::size_t head_defences = 0;
  std::size_t history_defences = 0;
  std::size_t read_on_copies = 0;
  std::size_t leaving_the_board = 0;
  Fnv f;
  RelationScratch scratch;
  std::vector<RelationFact> facts;
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) {
      ++turn_starts;
      fractal::relation_facts(s, facts, scratch);
      f.feed(static_cast<long long>(facts.size()));
      for (const RelationFact& x : facts) {
        for (const int v : key_of(x)) f.feed(v);
        if (!x.defence()) {
          ++attacks;
        } else if (x.victim_on_head) {
          ++head_defences;
        } else {
          ++history_defences;
        }
        if (x.attacker_on_copy) ++read_on_copies;
        if (x.dl != 0 || x.dt != 0) ++leaving_the_board;
      }
    }
  }
  // Per turn start: 20.6 attacks, 161.2 defences onto heads, 143.2 onto history boards;
  // 236.1 of the 325.0 leave the attacker's board.
  CHECK_EQ(turn_starts, std::size_t{812});
  CHECK_EQ(attacks, std::size_t{16714});
  CHECK_EQ(head_defences, std::size_t{130891});
  CHECK_EQ(history_defences, std::size_t{116275});
  CHECK_EQ(read_on_copies, std::size_t{134102});
  CHECK_EQ(leaving_the_board, std::size_t{191740});
  CHECK_EQ(f.h, std::uint64_t{7774459719347857020ull});
}

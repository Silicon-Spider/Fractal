// tests/test_symmetry.cpp - the rules symmetries (spec 12.1, NM18; NL9).
//
// New code, written for Fractal from spec 12.1's words and the rulebook (docs/rules/README.md).
// It reads the copied engine through its public headers, the random games and the colour swap
// of tests/relation_games.hpp; it implements no rule, and takes no test position or test from
// any other implementation.
//
// Two maps of a position, each claimed by the spec to be an exact symmetry of the rules:
//
//  - THE FILE MIRROR, written here: every board's files reversed within its width, everything
//    else kept - the timelines and their positions, half-turns, creators and creation order,
//    the colours, the unmoved flags (on the mirrored square) and the en-passant squares
//    (mirrored like any square). The rulebook keys no rule to a file: pawns and brawns step
//    and capture by +-1 file alike (4.6, 4.7), en passant is the double step's square (S7),
//    and castling goes "towards an unmoved rook", the rook landing on "the square the king
//    crossed" (S1, S2, S5); kingside and queenside are names of the notation only (S6).
//  - THE COLOUR SWAP, tests/relation_games.hpp's: colours exchanged, ranks mirrored within the
//    board's height, timeline positions negated (in an even-start game L -> -1 - L, so that
//    label +n and label -n exchange), creators exchanged, every half-turn one later.
//
// The cases:
//  1. By hand: each map on small positions worked from the rulebook and the spec's words,
//     square by square and timeline by timeline, and each map undone by applying it again.
//  2. Move counts: on every turn start of the random games and each map, the image has the
//     same number of pseudo-legal moves (count_moves), the same number from each head board
//     (append_board_moves, the head mapped to its image's head), and the same multiset of
//     moves once each move is mapped.
//  3. Check status: in_check gives the same answer for a position and its image.
//  4. Legal turns: count_legal_successors - the distinct legal successor states, the unit the
//     search uses (t5d/search.hpp, "COUNTING") - and count_legal_actions give the same counts,
//     each within a node budget; a position where the budget stops either side is counted as
//     not compared. The mate verdicts (detect_mate) likewise, and on a hand-built checkmate and
//     stalemate (the random games reach checkmates but no stalemate).
//  Each runs under the default rules and under each alternative the random games use (the
//  rule sets of relation_games.hpp's numbered_rules), and prints how many positions each rule
//  set compared. The spec claims exactness under the default rules only.
//
// What holds, as recorded: the file mirror under all five rule sets; the colour swap under four
// of them. Under Q8's alternative (rule set 3) the colour swap is NOT a symmetry: there a board's
// absolute turn decides whether it may be landed on, and the swap moves every board one
// half-turn later. The swap's cases assert nothing of rule set 3 (they print its tallies), and
// the last case, symmetry_counter_example_the_colour_swap_is_no_symmetry_under_q8s_alternative,
// asserts the break itself on its smallest positions.

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/timeline.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"

using namespace t5d;
using fractal_test::colour_swapped;
using fractal_test::fail_at;
using fractal_test::games;
using fractal_test::numbered_rules;
using fractal_test::play;
using fractal_test::Played;
using fractal_test::sq;
using fractal_test::standard_after;
using fractal_test::swapped_position;

namespace {

// ---- the file mirror ----------------------------------------------------------------------------

int mirrored_square(int square, int width) {
  return square == kNoSquare ? kNoSquare : make_square(width - 1 - file_of(square), rank_of(square));
}

// The board with its files reversed within its width: each piece, unmoved flag and all, on the
// mirrored square; the en-passant square mirrored likewise.
BoardRef mirrored_board(const Board& b) {
  BoardBuilder nb(b.size());
  const int w = b.width();
  for (std::uint64_t bits = b.occupied(); bits != 0; bits &= bits - 1) {
    const int s = std::countr_zero(bits);
    nb.put(mirrored_square(s, w), b.at(s));
  }
  if (b.en_passant() != kNoSquare) nb.set_en_passant(mirrored_square(b.en_passant(), w));
  return nb.publish();
}

// The positions of a multiverse's timelines in an order a Multiverse can be built in: each
// next to the ones before it, and after the timeline it emanated from. It starts at an
// initial timeline (one with no creator) and grows the range at one end or the other.
std::vector<int> building_order(const Multiverse& mv) {
  int lo = mv.min_timeline();
  while (mv.timeline(lo)->creator()) ++lo;
  int hi = lo;
  std::vector<int> order{lo};
  const auto ready = [&](int p) {
    if (!mv.has_timeline(p)) return false;
    const std::optional<BoardCoord> from = mv.timeline(p)->origin();
    return !from || (lo <= from->timeline && from->timeline <= hi);
  };
  while (static_cast<int>(order.size()) < mv.timeline_count()) {
    if (ready(hi + 1)) {
      order.push_back(++hi);
    } else if (ready(lo - 1)) {
      order.push_back(--lo);
    } else {
      throw std::runtime_error("no order of the timelines keeps them next to each other and after their origins");
    }
  }
  return order;
}

// The position with every board mirrored file for file; nothing else changes.
GameState file_mirrored(const GameState& s) {
  const Multiverse& mv = s.multiverse();
  Multiverse out(mv.board_size(), mv.even());
  out.set_to_move(mv.to_move());
  for (const int p : building_order(mv)) {
    const Timeline& t = *mv.timeline(p);
    NewTimeline nt;
    nt.position = p;
    nt.first_half_turn = t.first_half_turn();
    for (const BoardRef& b : t.boards()) nt.boards.push_back(mirrored_board(*b));
    nt.creator = t.creator();
    nt.creation_order = t.creation_order();
    nt.origin = t.origin();
    out.add_timeline(std::move(nt));
  }
  return GameState(std::move(out), s.rules());
}

// The board at (p, h) of a position. A position with none there - as a wrong map can leave it -
// fails the case, rather than being read through a null pointer.
const Board& board_in(const GameState& g, int p, int h) {
  const Board* b = g.multiverse().board_at(p, h);
  if (b == nullptr) {
    t5d_test::record_failure(__FILE__, __LINE__,
                             "no board at timeline " + std::to_string(p) + ", half-turn " + std::to_string(h));
    throw t5d_test::RequireFailed{};
  }
  return *b;
}

// ---- the two maps, on positions and on moves ------------------------------------------------------

enum class Map : std::uint8_t { Mirror, Swap };

const char* name_of(Map m) { return m == Map::Mirror ? "the file mirror" : "the colour swap"; }

GameState image_of(const GameState& s, Map m) { return m == Map::Mirror ? file_mirrored(s) : colour_swapped(s); }

int image_timeline(int p, const GameState& s, Map m) {
  return m == Map::Mirror ? p : swapped_position(p, s.multiverse().even());
}

int image_square(int square, const GameState& s, Map m) {
  if (square == kNoSquare) return kNoSquare;
  if (m == Map::Mirror) return mirrored_square(square, s.multiverse().board_size().width);
  return make_square(file_of(square), s.multiverse().board_size().height - 1 - rank_of(square));
}

Piece image_piece(Piece p, Map m) {
  if (p.empty() || m == Map::Mirror) return p;
  return Piece(p.kind(), opposite(p.colour()), p.unmoved());
}

// A move of `s` as the same move of its image: its squares, boards and pieces mapped; its
// flags and promotion kept.
Move image_move(const Move& x, const GameState& s, Map m) {
  Move y = x;
  y.from_timeline = image_timeline(x.from_timeline, s, m);
  y.to_timeline = image_timeline(x.to_timeline, s, m);
  if (m == Map::Swap) {
    y.from_half_turn = x.from_half_turn + 1;
    y.to_half_turn = x.to_half_turn + 1;
  }
  y.from_square = static_cast<std::int8_t>(image_square(x.from_square, s, m));
  y.to_square = static_cast<std::int8_t>(image_square(x.to_square, s, m));
  y.aux_square = static_cast<std::int8_t>(image_square(x.aux_square, s, m));
  y.piece = image_piece(x.piece, m);
  y.captured = image_piece(x.captured, m);
  return y;
}

using MoveKey = std::tuple<int, int, int, int, int, int, int, int, int, int, int>;

MoveKey key_of(const Move& x) {
  return {x.from_timeline, x.from_half_turn, x.to_timeline, x.to_half_turn, x.from_square, x.to_square, x.aux_square,
          x.piece.code(),  x.captured.code(), static_cast<int>(x.promotion), x.flags};
}

void sort_moves(MoveList& v) {
  std::sort(v.begin(), v.end(), [](const Move& a, const Move& b) { return key_of(a) < key_of(b); });
}

// ---- the rule sets of the random games -----------------------------------------------------------

constexpr int kRuleSets = 5;

const char* rule_set_name(int k) {
  switch (k) {
    case 0: return "default rules";
    case 1: return "Q20 alternative (no landing on an inactive timeline's history)";
    case 2: return "four promotion pieces";
    case 3: return "Q8 alternative (no landing on a turn-zero board)";
    case 4: return "two promotion pieces and Q20 alternative";
    default: return "?";
  }
}

// Which of numbered_rules' sets a game is played under. The rule family is the variant's (Reversed
// Royalty's is a family of its own, which no rule reads: t5d/rules.hpp), so it is not compared.
int rule_set_of(const GameState& s) {
  RuleOptions r = s.rules();
  r.family = RuleFamily::Standard;
  for (int k = 0; k < kRuleSets; ++k) {
    if (r == numbered_rules(k)) return k;
  }
  throw std::runtime_error("a random game under rules the test does not number");
}

struct Tally {
  std::array<std::size_t, kRuleSets> compared{};
  std::array<std::size_t, kRuleSets> differing{};
  std::array<std::size_t, kRuleSets> not_compared{};
};

void print_tally(const char* what, Map m, const Tally& t) {
  for (int k = 0; k < kRuleSets; ++k) {
    const auto i = static_cast<std::size_t>(k);
    std::printf("  NM18 %s, %s, rule set %d (%s): %zu compared, %zu differing, %zu not compared\n", what, name_of(m), k,
                rule_set_name(k), t.compared[i], t.differing[i], t.not_compared[i]);
  }
}

std::string where(const GameState& s) {
  return "to move " + std::string(1, colour_letter(s.to_move())) + ", present " + std::to_string(s.present()) + ", " +
         std::to_string(s.multiverse().timeline_count()) + " timelines";
}

// ---- move counts ---------------------------------------------------------------------------------

// The differences between a position's moves and its image's, mapped; empty when they agree.
std::string move_difference(const GameState& s, const GameState& image, Map m) {
  const std::size_t a = count_moves(s);
  const std::size_t b = count_moves(image);
  if (a != b) return "count_moves " + std::to_string(a) + " vs " + std::to_string(b);
  for (const TimelineRef& t : s.multiverse().timelines()) {
    MoveList here, there;
    append_board_moves(s, t->position(), here);
    append_board_moves(image, image_timeline(t->position(), s, m), there);
    if (here.size() != there.size()) {
      return "head of timeline " + std::to_string(t->position()) + ": " + std::to_string(here.size()) + " vs " +
             std::to_string(there.size()) + " moves";
    }
  }
  MoveList mine, theirs, mapped;
  generate_moves(s, mine);
  generate_moves(image, theirs);
  if (mine.size() != theirs.size()) {
    return "generate_moves " + std::to_string(mine.size()) + " vs " + std::to_string(theirs.size());
  }
  for (const Move& x : mine) mapped.push_back(image_move(x, s, m));
  sort_moves(mapped);
  sort_moves(theirs);
  for (std::size_t i = 0; i < mapped.size(); ++i) {
    if (!(mapped[i] == theirs[i])) {
      return "the mapped moves differ: " + to_string(mapped[i], image.multiverse().even()) + " vs " +
             to_string(theirs[i], image.multiverse().even());
    }
  }
  return {};
}

}  // namespace

// ==== 1. the maps by hand ===========================================================================

TEST(symmetry_the_file_mirror_by_hand) {
  // Standard after 1. e4 a6 2. e5 d5: White to move at (0T3), half-turn 6, with d6 the
  // en-passant square (S7: Black's double step d7-d5 lands beside White's e5 pawn).
  const GameState s = standard_after({{"e2", "e4"}, {"a7", "a6"}, {"e4", "e5"}, {"d7", "d5"}});
  const GameState m = file_mirrored(s);
  REQUIRE(m.to_move() == Colour::White);
  CHECK_EQ(m.present(), s.present());
  CHECK_EQ(m.multiverse().timeline_count(), 1);
  const Board& before = *s.multiverse().head(0);
  const Board& after = *m.multiverse().head(0);
  CHECK_EQ(before.en_passant(), sq("d6"));
  CHECK_EQ(after.en_passant(), sq("e6"));
  // Files a..h become h..a; ranks, colours and unmoved flags stay.
  CHECK(after.at(sq("d5")) == Piece(PieceKind::Pawn, Colour::White));        // e5's pawn, moved
  CHECK(after.at(sq("e5")) == Piece(PieceKind::Pawn, Colour::Black));        // d5's pawn, moved
  CHECK(after.at(sq("h6")) == Piece(PieceKind::Pawn, Colour::Black));        // a6's pawn, moved
  CHECK(after.at(sq("a7")) == Piece(PieceKind::Pawn, Colour::Black, true));  // h7's, unmoved
  CHECK(after.at(sq("d1")) == Piece(PieceKind::King, Colour::White, true));  // the king from e1
  CHECK(after.at(sq("e1")) == Piece(PieceKind::Queen, Colour::White));       // the queen from d1
  CHECK(after.at(sq("h1")) == Piece(PieceKind::Rook, Colour::White, true));  // the rook from a1
  CHECK(after.at(sq("d8")) == Piece(PieceKind::King, Colour::Black, true));
  CHECK_EQ(after.piece_count(), before.piece_count());
  // Every earlier board too, square for square.
  for (int h = s.multiverse().timeline(0)->first_half_turn(); h <= s.multiverse().timeline(0)->last_half_turn(); ++h) {
    const Board& b = board_in(s, 0, h);
    const Board& c = board_in(m, 0, h);
    for (int x = 0; x < 8; ++x) {
      for (int y = 0; y < 8; ++y) CHECK(c.at(7 - x, y) == b.at(x, y));
    }
  }
  // The en-passant capture e5xd6 has its image d5xe6 (S7), with the victim's square mirrored.
  MoveList moves;
  generate_moves(s, moves);
  const auto en_passant = [](const MoveList& v) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const Move& x : v) {
      if (x.en_passant()) out.emplace_back(square_name(x.from_square) + square_name(x.to_square), square_name(x.aux_square));
    }
    return out;
  };
  CHECK(en_passant(moves) == (std::vector<std::pair<std::string, std::string>>{{"e5d6", "d5"}}));
  generate_moves(m, moves);
  CHECK(en_passant(moves) == (std::vector<std::pair<std::string, std::string>>{{"d5e6", "e5"}}));
  // The mirror twice is the position itself.
  CHECK(file_mirrored(m) == s);
  CHECK(!(m == s));
}

TEST(symmetry_the_file_mirror_by_hand_moves_castling_to_the_other_side) {
  // Castling is keyed to no file (S1, S2, S5): the king goes two squares towards an unmoved rook
  // on its rank, at least two squares away, the squares between empty and the king's square and
  // the one it crosses not attacked on the board; the rook lands on the square the king crossed.
  // Standard after 1. Nc3 Nc6 2. Nf3 Nf6 3. d4 d5 4. Qd3 Qd6 5. Bd2 Bd7 6. e3 e6 7. Be2 Be7:
  // White may castle both ways, e1-g1 with h1-f1 and e1-c1 with a1-d1. In the mirror the king
  // stands on d1, and the same rule gives d1-b1 with a1-c1 and d1-f1 with h1-e1: each the
  // mirror of one of the originals, the king's side and the queen's exchanged.
  const GameState s = standard_after({{"b1", "c3"}, {"b8", "c6"}, {"g1", "f3"}, {"g8", "f6"}, {"d2", "d4"},
                                      {"d7", "d5"}, {"d1", "d3"}, {"d8", "d6"}, {"c1", "d2"}, {"c8", "d7"},
                                      {"e2", "e3"}, {"e7", "e6"}, {"f1", "e2"}, {"f8", "e7"}});
  const GameState m = file_mirrored(s);
  const auto castles = [](const GameState& g) {
    MoveList v;
    generate_moves(g, v);
    std::vector<std::string> out;
    for (const Move& x : v) {
      if (x.castle()) out.push_back(square_name(x.from_square) + square_name(x.to_square) + "/" + square_name(x.aux_square));
    }
    std::sort(out.begin(), out.end());
    return out;
  };
  CHECK(castles(s) == (std::vector<std::string>{"e1c1/a1", "e1g1/h1"}));
  CHECK(castles(m) == (std::vector<std::string>{"d1b1/a1", "d1f1/h1"}));
  CHECK_EQ(move_difference(s, m, Map::Mirror), std::string());
  // Played, each castle and its image give mirrored boards: the rook on the crossed square.
  MoveList moves;
  generate_moves(s, moves);
  for (const Move& x : moves) {
    if (!x.castle()) continue;
    GameState a = s;
    GameState b = m;
    a.apply(x);
    b.apply(image_move(x, s, Map::Mirror));
    CHECK(*b.multiverse().head(0) == *mirrored_board(*a.multiverse().head(0)));
  }
}

TEST(symmetry_the_colour_swap_by_hand_in_an_odd_game) {
  // Standard after 1. Nf3 Nf6 2. (0T2)Nf3>>(0T1)f5: White's knight leaps two ranks forward and
  // one turn back (4.5) onto the history board (0T1) - half-turn 2 - and branches (J3): timeline
  // +1, White's first, starts at half-turn 3 with that board's copy and the knight on f5 (J5).
  // Black is to move at the present, half-turn 3.
  GameState s = standard_after({{"g1", "f3"}, {"g8", "f6"}});
  play(s, 0, 4, "f3", 0, 2, "f5");
  s.submit(CheckRuling::none());
  REQUIRE(s.to_move() == Colour::Black);
  REQUIRE_EQ(s.present(), 3);
  REQUIRE_EQ(s.multiverse().timeline_count(), 2);
  const Timeline& branch = *s.multiverse().timeline(1);
  REQUIRE(branch.creator() == Colour::White);
  REQUIRE_EQ(branch.first_half_turn(), 3);
  // The swap: White to move; timeline +1 is -1, Black's first, from (0, 3); every half-turn one
  // later; the knight on f5 of (+1, 3) is a black knight on f4 of (-1, 4).
  const GameState w = colour_swapped(s);
  REQUIRE(w.to_move() == Colour::White);
  CHECK_EQ(w.present(), 4);
  REQUIRE(w.multiverse().has_timeline(-1));
  CHECK(!w.multiverse().has_timeline(1));
  const Timeline& image = *w.multiverse().timeline(-1);
  CHECK(image.creator() == Colour::Black);
  CHECK_EQ(image.creation_order(), 1);
  CHECK_EQ(image.first_half_turn(), 4);
  REQUIRE(image.origin().has_value());
  CHECK(*image.origin() == (BoardCoord{0, 3}));
  CHECK_EQ(w.multiverse().timeline(0)->first_half_turn(), s.multiverse().timeline(0)->first_half_turn() + 1);
  const Board& b = board_in(w, -1, 4);
  CHECK(b.at(sq("f4")) == Piece(PieceKind::Knight, Colour::Black));
  CHECK(b.at(sq("e8")) == Piece(PieceKind::King, Colour::Black, true));  // White's king from e1
  CHECK(b.at(sq("d1")) == Piece(PieceKind::Queen, Colour::White));       // Black's queen from d8
  CHECK(b.at(sq("a2")) == Piece(PieceKind::Pawn, Colour::White, true));  // Black's a7 pawn
  // Every board, square for square: colours exchanged, ranks mirrored.
  for (const TimelineRef& t : s.multiverse().timelines()) {
    for (int h = t->first_half_turn(); h <= t->last_half_turn(); ++h) {
      const Board& x = *t->board_at(h);
      const Board& y = board_in(w, -t->position(), h + 1);
      for (int f = 0; f < 8; ++f) {
        for (int r = 0; r < 8; ++r) {
          const Piece p = x.at(f, r);
          CHECK(y.at(f, 7 - r) == (p.empty() ? Piece{} : Piece(p.kind(), opposite(p.colour()), p.unmoved())));
        }
      }
    }
  }
  // Twice, it is the position one whole turn later: the same boards, two half-turns on.
  const GameState twice = colour_swapped(w);
  CHECK(twice.to_move() == s.to_move());
  CHECK_EQ(twice.present(), s.present() + 2);
  for (const TimelineRef& t : s.multiverse().timelines()) {
    const Timeline* u = twice.multiverse().timeline(t->position());
    REQUIRE(u != nullptr);
    CHECK_EQ(u->first_half_turn(), t->first_half_turn() + 2);
    CHECK(u->creator() == t->creator());
    for (int h = t->first_half_turn(); h <= t->last_half_turn(); ++h) {
      CHECK(board_in(twice, t->position(), h + 2) == *t->board_at(h));
    }
  }
}

TEST(symmetry_the_colour_swap_by_hand_in_an_even_game) {
  // An even-start game (5x5 boards): the central timelines -0 and +0 (positions -1 and 0) and
  // White's first creation, +1 (position 1), from (+0, half-turn 2). White to move at half-turn 4.
  // Swapped, L becomes -1 - L: -0 and +0 exchange (-1 <-> 0) and +1 becomes -1 (position -2),
  // Black's first creation, from (-0, half-turn 3).
  const auto board = [](std::initializer_list<std::pair<const char*, Piece>> pieces) {
    BoardBuilder b(BoardSize{5, 5});
    for (const auto& [square, piece] : pieces) b.put(sq(square), piece);
    return b.publish();
  };
  const Piece wk(PieceKind::King, Colour::White, true);
  const Piece bk(PieceKind::King, Colour::Black, true);
  const Piece wp(PieceKind::Pawn, Colour::White, true);
  const Piece bn(PieceKind::Knight, Colour::Black);
  Multiverse mv(BoardSize{5, 5}, true);
  mv.set_to_move(Colour::White);
  mv.add_timeline(NewTimeline{-1, 4, {board({{"c1", wk}, {"c5", bk}, {"a2", wp}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{0, 2,
                              {board({{"c1", wk}, {"c5", bk}}), board({{"c1", wk}, {"c5", bk}}),
                               board({{"c1", wk}, {"c5", bk}, {"b3", bn}})},
                              std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 3, {board({{"c1", wk}, {"c5", bk}, {"e2", wp}}), board({{"c1", wk}, {"c5", bk}, {"e2", wp}})},
                              Colour::White, 1, BoardCoord{0, 2}});
  const GameState s(std::move(mv));
  REQUIRE_EQ(s.present(), 4);
  const GameState w = colour_swapped(s);
  REQUIRE(w.to_move() == Colour::Black);
  CHECK_EQ(w.present(), 5);
  REQUIRE_EQ(w.multiverse().min_timeline(), -2);
  REQUIRE_EQ(w.multiverse().max_timeline(), 0);
  // The labels: -0 <-> +0, +1 -> -1.
  CHECK_EQ(timeline_label_string(1, true), std::string("+1"));
  CHECK_EQ(timeline_label_string(-2, true), std::string("-1"));
  const Timeline& was_minus_zero = *w.multiverse().timeline(0);  // label +0
  const Timeline& was_plus_zero = *w.multiverse().timeline(-1);  // label -0
  const Timeline& was_plus_one = *w.multiverse().timeline(-2);   // label -1
  CHECK_EQ(was_minus_zero.first_half_turn(), 5);
  CHECK_EQ(was_plus_zero.first_half_turn(), 3);
  CHECK_EQ(was_plus_one.first_half_turn(), 4);
  CHECK(!was_minus_zero.creator().has_value());
  CHECK(!was_plus_zero.creator().has_value());
  CHECK(was_plus_one.creator() == Colour::Black);
  CHECK_EQ(was_plus_one.creation_order(), 1);
  REQUIRE(was_plus_one.origin().has_value());
  CHECK(*was_plus_one.origin() == (BoardCoord{-1, 3}));
  // Ranks mirror within the height of 5: a2 -> a4, e2 -> e4, b3 -> b3, c1 <-> c5.
  CHECK(was_minus_zero.head()->at(sq("a4")) == Piece(PieceKind::Pawn, Colour::Black, true));
  CHECK(was_minus_zero.head()->at(sq("c5")) == Piece(PieceKind::King, Colour::Black, true));
  CHECK(was_minus_zero.head()->at(sq("c1")) == Piece(PieceKind::King, Colour::White, true));
  CHECK(was_plus_one.head()->at(sq("e4")) == Piece(PieceKind::Pawn, Colour::Black, true));
  CHECK(was_plus_zero.head()->at(sq("b3")) == Piece(PieceKind::Knight, Colour::White));
  CHECK_EQ(move_difference(s, w, Map::Swap), std::string());
  CHECK_EQ(move_difference(s, file_mirrored(s), Map::Mirror), std::string());
}

// ==== 2.-4. on every turn start of the random games ==================================================
//
// Each property is measured on a turn start and on its image under each map, and the two
// compared; a measure a node budget stopped, on either side, leaves the turn start not
// compared. The tallies go by rule set (relation_games.hpp's numbered_rules: 0 the default
// rules, 1 Q20's alternative, 2 four promotion pieces, 3 Q8's alternative, 4 two promotion
// pieces with Q20's alternative), and are printed.
//
// The file mirror is asserted under every rule set. The colour swap is asserted under every
// rule set but Q8's alternative, where it is not a symmetry: there a board's absolute turn
// decides whether it may be landed on, and the swap moves every board one half-turn later.
// The case symmetry_counter_example_the_colour_swap_is_no_symmetry_under_q8s_alternative, below,
// states that with its smallest positions; the cases here print rule set 3's tallies for the
// swap and assert nothing of them.

namespace {

// Whether spec 12.1's claim that `m` is a symmetry is asserted under rule set k.
bool claimed(Map m, int k) { return m == Map::Mirror || k != 3; }

// The node budget of every search here: a turn start whose count needs more is not compared.
constexpr std::uint64_t kNodeBudget = 10000;

// The value of a property of one position, as text; nullopt when a budget stopped it.
using Measure = std::optional<std::string> (*)(const GameState&);

// The tallies, by rule set, of comparing `measure` on every turn start and on its image under
// `m`. A difference where the claim is made fails the case, naming the game and turn start;
// any other is printed (the first three of each rule set).
Tally compare_over_the_games(Map m, const char* what, Measure measure) {
  Tally t;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      const int k = rule_set_of(s);
      const auto i = static_cast<std::size_t>(k);
      const std::optional<std::string> here = measure(s);
      const std::optional<std::string> there = here ? measure(image_of(s, m)) : std::nullopt;
      if (!here || !there) {
        ++t.not_compared[i];
        continue;
      }
      ++t.compared[i];
      if (*here == *there) continue;
      ++t.differing[i];
      const std::string what_differs = std::string(what) + " under " + name_of(m) + ": " + *here + " vs " + *there;
      if (claimed(m, k)) {
        fail_at(__FILE__, __LINE__, game, turn, what_differs);
      } else if (t.differing[i] <= 3) {
        std::printf("  NM18, not claimed: %s, turn start %zu (%s): %s\n", game.name.c_str(), turn, where(s).c_str(),
                    what_differs.c_str());
      }
    }
  }
  print_tally(what, m, t);
  return t;
}

std::optional<std::string> check_status(const GameState& s) { return std::string(in_check(s) ? "in check" : "not in check"); }

std::optional<std::string> legal_turn_counts(const GameState& s) {
  const SearchBudget budget = SearchBudget::nodes(kNodeBudget);
  const ActionCount successors = count_legal_successors(s, std::numeric_limits<std::size_t>::max(), Detector::Hypercuboid, budget);
  if (!successors.stats.exhaustive) return std::nullopt;
  const ActionCount actions = count_legal_actions(s, std::numeric_limits<std::size_t>::max(), Detector::Hypercuboid, budget);
  if (!actions.stats.exhaustive) return std::nullopt;
  return std::to_string(successors.count) + " successors, " + std::to_string(actions.count) + " actions";
}

const char* verdict_name(Outcome v) {
  switch (v) {
    case Outcome::Ongoing: return "ongoing";
    case Outcome::Checkmate: return "checkmate";
    case Outcome::Stalemate: return "stalemate";
    default: return "unknown";
  }
}

std::optional<std::string> mate_verdict(const GameState& s) {
  const MateResult r = detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(kNodeBudget));
  if (r.verdict == Outcome::Unknown) return std::nullopt;
  return std::string(verdict_name(r.verdict));
}

// Every rule set compared every turn start: none is left out of a comparison no budget limits.
void check_all_compared(const Tally& t) {
  for (int k = 0; k < kRuleSets; ++k) {
    const auto i = static_cast<std::size_t>(k);
    CHECK_EQ(t.not_compared[i], std::size_t{0});
    CHECK(t.compared[i] > 0);
  }
}

void check_claim(Map m, const Tally& t) {
  for (int k = 0; k < kRuleSets; ++k) {
    if (claimed(m, k)) CHECK_EQ(t.differing[static_cast<std::size_t>(k)], std::size_t{0});
  }
}

// The moves compared, by kind, so that the comparison is seen to reach each rule a map could
// break: castling and en passant (the files of S1-S7), promotion (S8's last rank), double
// steps (4.6), and branching (J3).
struct Kinds {
  std::size_t moves = 0, castles = 0, en_passant = 0, promotions = 0, double_steps = 0, branching = 0;
};

Tally moves_over_the_games(Map m, Kinds& kinds) {
  Tally t;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      const int k = rule_set_of(s);
      const auto i = static_cast<std::size_t>(k);
      const std::string d = move_difference(s, image_of(s, m), m);
      ++t.compared[i];
      MoveList v;
      generate_moves(s, v);
      for (const Move& x : v) {
        ++kinds.moves;
        kinds.castles += x.castle() ? 1U : 0U;
        kinds.en_passant += x.en_passant() ? 1U : 0U;
        kinds.promotions += x.promotes() ? 1U : 0U;
        kinds.double_steps += x.double_step() ? 1U : 0U;
        kinds.branching += x.branching() ? 1U : 0U;
      }
      if (d.empty()) continue;
      ++t.differing[i];
      const std::string what_differs = std::string("moves under ") + name_of(m) + ": " + d;
      if (claimed(m, k)) {
        fail_at(__FILE__, __LINE__, game, turn, what_differs);
      } else if (t.differing[i] <= 3) {
        std::printf("  NM18, not claimed: %s, turn start %zu (%s): %s\n", game.name.c_str(), turn, where(s).c_str(),
                    what_differs.c_str());
      }
    }
  }
  print_tally("moves", m, t);
  std::printf("  NM18 moves compared: %zu, of which %zu castles, %zu en passant, %zu promotions, %zu double steps, "
              "%zu branching\n",
              kinds.moves, kinds.castles, kinds.en_passant, kinds.promotions, kinds.double_steps, kinds.branching);
  return t;
}

// Floors on how many turn starts a budget-limited comparison reached, by rule set: about four
// fifths of what was recorded (with the budget above, 173, 68, 237, 59 and 21 or 22 of 272,
// 160, 278, 59 and 43), so that a comparison cannot quietly shrink to nothing.
void check_reached(const Tally& t) {
  constexpr std::array<std::size_t, kRuleSets> kFloor = {140, 54, 190, 47, 16};
  for (int k = 0; k < kRuleSets; ++k) {
    const auto i = static_cast<std::size_t>(k);
    CHECK(t.compared[i] >= kFloor[i]);
  }
}

}  // namespace

TEST(symmetry_the_file_mirror_keeps_the_moves_of_every_random_turn_start) {
  // count_moves, the moves from each head board, and the moves themselves, mapped.
  Kinds kinds;
  const Tally t = moves_over_the_games(Map::Mirror, kinds);
  check_all_compared(t);
  check_claim(Map::Mirror, t);
  CHECK(kinds.castles > 0);
  CHECK(kinds.en_passant > 0);
  CHECK(kinds.promotions > 0);
  CHECK(kinds.double_steps > 0);
  CHECK(kinds.branching > 0);
}

TEST(symmetry_the_colour_swap_keeps_the_moves_of_every_random_turn_start_but_under_q8s_alternative) {
  Kinds kinds;
  const Tally t = moves_over_the_games(Map::Swap, kinds);
  check_all_compared(t);
  check_claim(Map::Swap, t);
}

TEST(symmetry_the_file_mirror_keeps_the_check_status_of_every_random_turn_start) {
  const Tally t = compare_over_the_games(Map::Mirror, "check status", check_status);
  check_all_compared(t);
  check_claim(Map::Mirror, t);
  std::size_t checks = 0;
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) checks += in_check(s) ? 1U : 0U;
  }
  std::printf("  NM18 check status: %zu of the turn starts are in check\n", checks);
  CHECK(checks > 0);
}

TEST(symmetry_the_colour_swap_keeps_the_check_status_of_every_random_turn_start_but_under_q8s_alternative) {
  const Tally t = compare_over_the_games(Map::Swap, "check status", check_status);
  check_all_compared(t);
  check_claim(Map::Swap, t);
}

TEST(symmetry_the_file_mirror_keeps_the_legal_turn_counts_of_the_random_turn_starts) {
  // count_legal_successors and count_legal_actions, each exhaustive within the node budget.
  const Tally t = compare_over_the_games(Map::Mirror, "legal turn counts", legal_turn_counts);
  check_reached(t);
  check_claim(Map::Mirror, t);
}

TEST(symmetry_the_colour_swap_keeps_the_legal_turn_counts_of_the_random_turn_starts_but_under_q8s_alternative) {
  const Tally t = compare_over_the_games(Map::Swap, "legal turn counts", legal_turn_counts);
  check_reached(t);
  check_claim(Map::Swap, t);
}

TEST(symmetry_the_file_mirror_keeps_the_mate_verdicts_of_the_random_turn_starts) {
  const Tally t = compare_over_the_games(Map::Mirror, "mate verdict", mate_verdict);
  check_reached(t);
  check_claim(Map::Mirror, t);
  // What the verdicts were: as recorded, 740 ongoing, 58 checkmates (the games are played
  // pseudo-legally, so a side can be left mated), no stalemate and 14 the budget stopped. The
  // hand-built case below carries the stalemate verdict.
  std::array<std::size_t, 4> verdicts{};
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) {
      ++verdicts[static_cast<std::size_t>(detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(kNodeBudget)).verdict)];
    }
  }
  std::printf("  NM18 mate verdicts of the random turn starts: %zu ongoing, %zu checkmate, %zu stalemate, %zu unknown\n",
              verdicts[static_cast<std::size_t>(Outcome::Ongoing)], verdicts[static_cast<std::size_t>(Outcome::Checkmate)],
              verdicts[static_cast<std::size_t>(Outcome::Stalemate)], verdicts[static_cast<std::size_t>(Outcome::Unknown)]);
}

TEST(symmetry_the_colour_swap_keeps_the_mate_verdicts_of_the_random_turn_starts_but_under_q8s_alternative) {
  const Tally t = compare_over_the_games(Map::Swap, "mate verdict", mate_verdict);
  check_reached(t);
  check_claim(Map::Swap, t);
}

namespace {

// A position of one timeline, timeline 0 of an odd game, its boards from half-turn `first` on;
// the player to move is the one to move on its last board.
GameState one_timeline(int first, std::vector<BoardRef> boards, const RuleOptions& rules = {}) {
  Multiverse mv(BoardSize{8, 8}, false);
  mv.set_to_move(to_move_at(first + static_cast<int>(boards.size()) - 1));
  mv.add_timeline(NewTimeline{0, first, std::move(boards), std::nullopt, 0, std::nullopt});
  return GameState(std::move(mv), rules);
}

}  // namespace

TEST(symmetry_both_maps_keep_the_verdicts_of_hand_built_checkmates_and_stalemates) {
  // The random games reach no stalemate. One board, Black to move at half-turn 3, the first board of
  // the only timeline, so that no piece can leave it: there is no earlier board and no other
  // timeline to go to (J2, L4).
  //  - Checkmate (C5): Black's king on a8 is in check from White's queen on b7, which White's
  //    king on c6 guards; a7 and b8 are the queen's, and taking it leaves the king capturable.
  //  - Stalemate (C5): the queen on c7 instead. a7, b7 and b8 are the queen's, a8 is not: no
  //    legal action, and not in check.
  using fractal_test::board_of;
  const Piece bk(PieceKind::King, Colour::Black);
  const Piece wk(PieceKind::King, Colour::White);
  const Piece wq(PieceKind::Queen, Colour::White);
  const GameState mate = one_timeline(3, {board_of({{"a8", bk}, {"b7", wq}, {"c6", wk}})});
  const GameState stalemate = one_timeline(3, {board_of({{"a8", bk}, {"c7", wq}, {"c6", wk}})});
  const auto verdict = [](const GameState& g) { return detect_mate(g, Detector::Hypercuboid).verdict; };
  const auto successors = [](const GameState& g) {
    return count_legal_successors(g, std::numeric_limits<std::size_t>::max(), Detector::Hypercuboid).count;
  };
  REQUIRE(verdict(mate) == Outcome::Checkmate);
  REQUIRE(verdict(stalemate) == Outcome::Stalemate);
  for (const Map m : {Map::Mirror, Map::Swap}) {
    const GameState a = image_of(mate, m);
    const GameState b = image_of(stalemate, m);
    CHECK(verdict(a) == Outcome::Checkmate);
    CHECK(verdict(b) == Outcome::Stalemate);
    CHECK(in_check(a));
    CHECK(!in_check(b));
    CHECK_EQ(successors(a), std::size_t{0});
    CHECK_EQ(successors(b), std::size_t{0});
    CHECK_EQ(move_difference(mate, a, m), std::string());
    CHECK_EQ(move_difference(stalemate, b, m), std::string());
  }
  // The images, written out: the mirror's king on h8, queen g7 (or f7), king f6; the swap's
  // White king on a1, Black's queen b2 (or c2) and king c3, White to move at half-turn 4.
  CHECK(image_of(mate, Map::Mirror).multiverse().head(0)->at(sq("g7")) == wq);
  CHECK(board_in(image_of(mate, Map::Swap), 0, 4).at(sq("b2")) == Piece(PieceKind::Queen, Colour::Black));
  CHECK(image_of(stalemate, Map::Swap).to_move() == Colour::White);
}

TEST(symmetry_counter_example_the_colour_swap_is_no_symmetry_under_q8s_alternative) {
  // NOT A SYMMETRY. Under Q8's alternative (turn_zero_reachable = false; rule set 3 of the random
  // games) a turn-zero board is no destination. The rulebook gives the alternative as a reading
  // of "history board" (L5, J3: "a board where a move has already occured" does not cover the
  // Turn Zero T0 board, Q8); the engine keys it to the board's turn, turn_of(h) == 0, that is
  // half-turns 0 and 1 (movegen, check and state). The colour swap moves every board one
  // half-turn later, so the board at half-turn 1 (turn 0, Black's) goes to half-turn 2 (turn 1,
  // White's), which may be landed on. Any shift by an odd number of half-turns - which a swap of
  // the colours needs, so that each board keeps its mover's colour - parts the two half-turns
  // of turn 0. The default rules (Q8: the T0 board is a history board like any other) read no
  // absolute turn, and there the swap is exact (the cases above).
  const Piece bk(PieceKind::King, Colour::Black, true);
  const Piece wk(PieceKind::King, Colour::White, true);
  const Piece bn(PieceKind::Knight, Colour::Black);
  RuleOptions q8;
  q8.turn_zero_reachable = false;
  using fractal_test::board_of;

  // 1. The moves. Kings alone, e1 and e8, on three boards, half-turns 1 to 3; Black to move at
  //    half-turn 3. Black's king steps within its board to d8, f8, d7, e7, f7, and one turn back
  //    (4.4, dT = -1) to the same five squares of the board at half-turn 1 - turn 0, so not
  //    under Q8's alternative. The swap's White king steps one turn back onto half-turn 2, turn 1.
  {
    const auto b = [&] { return board_of({{"e1", wk}, {"e8", bk}}); };
    const GameState s = one_timeline(1, {b(), b(), b()}, q8);
    const GameState w = colour_swapped(s);
    CHECK_EQ(count_moves(s), std::size_t{5});
    CHECK_EQ(count_moves(w), std::size_t{10});
    const auto all = std::numeric_limits<std::size_t>::max();
    CHECK_EQ(count_legal_successors(s, all, Detector::Hypercuboid).count, std::size_t{5});
    CHECK_EQ(count_legal_successors(w, all, Detector::Hypercuboid).count, std::size_t{10});
    CHECK_EQ(count_legal_actions(s, all, Detector::Hypercuboid).count, std::size_t{5});
    CHECK_EQ(count_legal_actions(w, all, Detector::Hypercuboid).count, std::size_t{10});
    // Under the default rules the same position and its swap agree: ten each.
    const GameState d = one_timeline(1, {b(), b(), b()});
    CHECK_EQ(count_moves(d), std::size_t{10});
    CHECK_EQ(move_difference(d, colour_swapped(d), Map::Swap), std::string());
    // And the file mirror keeps Q8's alternative: it moves no board in time.
    CHECK_EQ(move_difference(s, file_mirrored(s), Map::Mirror), std::string());
  }

  // 2. Check status. White to move at half-turn 2; the board at half-turn 1 (turn 0) has White's
  //    king on e1. Black's knight on e3 of half-turn 2 would take it by leaping two ranks back and
  //    one turn back (4.5) - after White's pass (R1), from the passed board - onto the turn-zero
  //    board: check under the default rules, none under Q8's alternative. In the swap the knight
  //    is White's, on e6, and the king Black's, on e8 of half-turn 2, turn 1: check under both.
  {
    const GameState s = one_timeline(1, {board_of({{"e1", wk}, {"e8", bk}}), board_of({{"e1", wk}, {"e8", bk}, {"e3", bn}})}, q8);
    REQUIRE(s.to_move() == Colour::White);
    const GameState w = colour_swapped(s);
    CHECK(!in_check(s));
    CHECK(in_check(w));
    const GameState d = one_timeline(1, {board_of({{"e1", wk}, {"e8", bk}}), board_of({{"e1", wk}, {"e8", bk}, {"e3", bn}})});
    CHECK(in_check(d));
    CHECK(in_check(colour_swapped(d)));
  }

  // 3. In the random games: of the 59 turn starts of Standard - Turn Zero under Q8's alternative,
  //    as recorded, 4 - Black to move, a knight able to leap back onto turn 0 - differ in their
  //    moves and in their legal turn counts; none in check status.
  std::size_t compared = 0;
  std::size_t differing = 0;
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) {
      if (rule_set_of(s) != 3) continue;
      ++compared;
      differing += move_difference(s, colour_swapped(s), Map::Swap).empty() ? 0U : 1U;
    }
  }
  std::printf("  NM18 the colour swap under Q8's alternative: %zu of %zu random turn starts differ in their moves\n",
              differing, compared);
  CHECK(differing > 0);
}

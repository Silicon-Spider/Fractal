// tests/eval_positions.hpp - the hand-built positions of the evaluation tests (spec 8,
// 8.1, 8.4), shared by tests/test_eval.cpp and tests/test_evaluator.cpp.
//
// New code, written for Fractal: moved here unchanged from tests/test_eval.cpp, where it
// was first written, so that the evaluation from scratch and the evaluator with its
// content cache read the same positions, in the same order, built from the same seeds
// (the pins of both suites rest on it). It builds positions through the engine's public
// headers and implements no rule; no position is taken from any other implementation.

#ifndef FRACTAL_TESTS_EVAL_POSITIONS_HPP
#define FRACTAL_TESTS_EVAL_POSITIONS_HPP

#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_support.hpp"

namespace fractal_test {

struct Line {
  int position = 0;
  std::optional<t5d::Colour> creator;
  int order = 0;
  int first = 2;
  int last = 2;
};

// A game state of the given timelines (listed so that each extends the range by one),
// every board from board_for(position, half-turn).
template <class F>
t5d::GameState build(bool even, t5d::Colour to_move, const std::vector<Line>& lines, F board_for) {
  using namespace t5d;
  Multiverse mv(BoardSize{}, even);
  for (const Line& l : lines) {
    NewTimeline nt;
    nt.position = l.position;
    nt.first_half_turn = l.first;
    for (int h = l.first; h <= l.last; ++h) nt.boards.push_back(board_for(l.position, h));
    nt.creator = l.creator;
    nt.creation_order = l.order;
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(to_move);
  return GameState(std::move(mv));
}

// A random 8x8 board of all twelve kinds, with no pawn or brawn on the first or last rank
// (a victim there would stand on a row that can never fire).
inline t5d::BoardRef clean_board(t5d_test::Rng& rng, int density) {
  using namespace t5d;
  BoardBuilder b(BoardSize{});
  for (int rank = 0; rank < 8; ++rank) {
    for (int file = 0; file < 8; ++file) {
      if (!rng.chance(density)) continue;
      Piece p = t5d_test::random_piece(rng);
      const bool promotes = p.kind() == PieceKind::Pawn || p.kind() == PieceKind::Brawn;
      if (promotes && (rank == 0 || rank == 7)) p = Piece(PieceKind::Knight, p.colour());
      b.put(file, rank, p);
    }
  }
  return b.publish();
}

inline t5d::BoardRef start_board() {
  static const t5d::BoardRef b = t5d::variant_start(variant_named("Standard")).multiverse().timeline(0)->head();
  return b;
}

// Standard's start with the pieces on `squares` removed.
inline t5d::BoardRef start_without(std::initializer_list<const char*> squares) {
  t5d::BoardBuilder b(*start_board());
  for (const char* s : squares) b.remove(sq(s));
  return b.publish();
}

inline t5d::BoardRef kings_only() {
  using namespace t5d;
  BoardBuilder b(BoardSize{});
  b.put(sq("e1"), Piece(PieceKind::King, Colour::White));
  b.put(sq("e8"), Piece(PieceKind::King, Colour::Black));
  return b.publish();
}

// One timeline holding `board` at half-turn 2 (White to move) or 3 (Black to move).
inline t5d::GameState one_timeline(const t5d::BoardRef& board, t5d::Colour to_move) {
  const int h = to_move == t5d::Colour::White ? 2 : 3;
  return build(false, to_move, {{0, std::nullopt, 0, h, h}}, [&](int, int) { return board; });
}

// 1.1's two-timeline position: timeline 0 from half-turn 2 to its head at 4 (White to move,
// mandatory), White's rook a1 gone; +1, White's first branch, from 3 to its head at 5
// (Black to move there: the opponent's), Black's queen d8 and pawn h7 gone.
inline t5d::GameState two_timelines() {
  const t5d::BoardRef rook_down = start_without({"a1"});
  const t5d::BoardRef queen_up = start_without({"d8", "h7"});
  return build(false, t5d::Colour::White, {{0, std::nullopt, 0, 2, 4}, {1, t5d::Colour::White, 1, 3, 5}},
               [&](int p, int) { return p == 0 ? rook_down : queen_up; });
}

// Three timelines, 0 and the first branch of each player, every head at one half-turn with
// `mover` to move (all mandatory); Black's pawn h7 gone from timeline 0.
inline t5d::GameState three_timelines(t5d::Colour mover) {
  const int h = mover == t5d::Colour::White ? 2 : 3;
  const t5d::BoardRef pawn_up = start_without({"h7"});
  return build(false, mover,
               {{0, std::nullopt, 0, h, h}, {1, t5d::Colour::White, 1, h, h}, {-1, t5d::Colour::Black, 1, h, h}},
               [&](int p, int) { return p == 0 ? pawn_up : start_board(); });
}

// Timeline 0 and White's branches +1 and +2, Black having made none: +2 is inactive. Black's
// knight b8 gone from +2.
inline t5d::GameState with_inactive() {
  const t5d::BoardRef knight_up = start_without({"b8"});
  return build(false, t5d::Colour::White,
               {{0, std::nullopt, 0, 2, 2}, {1, t5d::Colour::White, 1, 2, 2}, {2, t5d::Colour::White, 2, 2, 2}},
               [&](int p, int) { return p == 2 ? knight_up : start_board(); });
}

// `count` single-board timelines, all active (both players have made the same number of
// branches), every head at half-turn 2 with White to move: every head mandatory. Odd for
// an odd count, even (-0 and +0 initial) for an even one.
inline t5d::GameState mandatory_boards(int count) {
  const bool even = count % 2 == 0;
  std::vector<Line> lines;
  if (even) {
    lines.push_back({-1, std::nullopt, 0, 2, 2});
    lines.push_back({0, std::nullopt, 0, 2, 2});
  } else {
    lines.push_back({0, std::nullopt, 0, 2, 2});
  }
  const int each = (count - (even ? 2 : 1)) / 2;
  for (int k = 1; k <= each; ++k) {
    lines.push_back({k, t5d::Colour::White, k, 2, 2});
    lines.push_back({(even ? -1 : 0) - k, t5d::Colour::Black, k, 2, 2});
  }
  const t5d::BoardRef kings = kings_only();
  return build(even, t5d::Colour::White, lines, [&](int, int) { return kings; });
}

// Sixty-four white queens on one board, White to move: 420 defences on the board itself.
inline t5d::GameState queens_everywhere() {
  using namespace t5d;
  BoardBuilder b(BoardSize{});
  for (int s = 0; s < kSquareCount; ++s) b.put(s, Piece(PieceKind::Queen, Colour::White));
  return one_timeline(b.publish(), Colour::White);
}

// Timeline 0 and White's first branch, both at half-turn 2 with White to move, each board
// holding white queens on ranks 1 to 4: on each board 94 neighbouring pairs, so 188
// defences on the board itself, and more onto the other timeline's board.
inline t5d::GameState queens_on_two_timelines() {
  using namespace t5d;
  BoardBuilder b(BoardSize{});
  for (int s = 0; s < 32; ++s) b.put(s, Piece(PieceKind::Queen, Colour::White));
  const BoardRef half = b.publish();
  return build(false, Colour::White, {{0, std::nullopt, 0, 2, 2}, {1, Colour::White, 1, 2, 2}},
               [&](int, int) { return half; });
}

// The hand-built part of the position set, with what each is for.
inline std::vector<std::pair<std::string, t5d::GameState>> hand_built() {
  using t5d::Colour;
  std::vector<std::pair<std::string, t5d::GameState>> out;
  t5d_test::Rng rng(8128);
  // Ten timelines (tests/test_features.cpp's multiverse A): branches of both players, two
  // inactive (White made 6, Black 3), heads behind and ahead of the present: every head
  // role, near and far boards, 8 active timelines (class 3, its upper edge).
  {
    const std::vector<Line> a = {
        {0, std::nullopt, 0, 2, 10},    {1, Colour::White, 1, 10, 11}, {-1, Colour::Black, 1, 8, 12},
        {2, Colour::White, 2, 12, 13},  {-2, Colour::Black, 2, 13, 14}, {3, Colour::White, 3, 14, 15},
        {-3, Colour::Black, 3, 17, 18}, {4, Colour::White, 4, 19, 19},  {5, Colour::White, 5, 8, 9},
        {6, Colour::White, 6, 10, 10},
    };
    out.emplace_back("ten timelines, two inactive", build(false, Colour::White, a, [&](int, int) {
                       return clean_board(rng, 25);
                     }));
  }
  // Five active timelines (class 3, its lower edge): mandatory, optional and opponent heads.
  {
    const std::vector<Line> five = {
        {0, std::nullopt, 0, 2, 10}, {1, Colour::White, 1, 10, 11}, {-1, Colour::Black, 1, 9, 12},
        {2, Colour::White, 2, 11, 13}, {-2, Colour::Black, 2, 12, 14},
    };
    out.emplace_back("five timelines", build(false, Colour::White, five, [&](int, int) { return clean_board(rng, 25); }));
  }
  // Nine active timelines (class 4, its lower edge).
  {
    const std::vector<Line> nine = {
        {0, std::nullopt, 0, 2, 10},    {1, Colour::White, 1, 9, 11},   {-1, Colour::Black, 1, 9, 10},
        {2, Colour::White, 2, 10, 12},  {-2, Colour::Black, 2, 8, 11},  {3, Colour::White, 3, 11, 13},
        {-3, Colour::Black, 3, 11, 12}, {4, Colour::White, 4, 12, 14},  {-4, Colour::Black, 4, 12, 13},
    };
    out.emplace_back("nine timelines", build(false, Colour::White, nine, [&](int, int) { return clean_board(rng, 25); }));
  }
  out.emplace_back("64 mandatory boards", mandatory_boards(64));
  out.emplace_back("65 mandatory boards", mandatory_boards(65));
  out.emplace_back("64 queens", queens_everywhere());
  out.emplace_back("32 queens on each of two timelines", queens_on_two_timelines());
  out.emplace_back("two timelines (8.1)", two_timelines());
  out.emplace_back("three timelines, White to move (8.1)", three_timelines(Colour::White));
  out.emplace_back("three timelines, Black to move (8.1)", three_timelines(Colour::Black));
  out.emplace_back("an inactive branch (8.1)", with_inactive());
  return out;
}

}  // namespace fractal_test

#endif  // FRACTAL_TESTS_EVAL_POSITIONS_HPP

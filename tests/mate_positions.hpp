// tests/mate_positions.hpp - the hand-built checkmate and stalemate that tests/test_symmetry.cpp
// and tests/test_search_base.cpp read (rulebook C5, C13; spec 6.1 step 9).
//
// New code, written for Fractal: moved here unchanged from tests/test_symmetry.cpp, where it
// was first written, so that the symmetry tests and the search's verdict tests read the same
// positions. It builds positions through the engine's public headers and implements no rule;
// no position is taken from any other implementation.

#ifndef FRACTAL_TESTS_MATE_POSITIONS_HPP
#define FRACTAL_TESTS_MATE_POSITIONS_HPP

#include <optional>
#include <utility>
#include <vector>

#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"

namespace fractal_test {

// A position of one timeline, timeline 0 of an odd game, its boards from half-turn `first` on;
// the player to move is the one to move on its last board.
inline t5d::GameState single_line(int first, std::vector<t5d::BoardRef> boards, const t5d::RuleOptions& rules = {}) {
  using namespace t5d;
  Multiverse mv(BoardSize{8, 8}, false);
  mv.set_to_move(to_move_at(first + static_cast<int>(boards.size()) - 1));
  mv.add_timeline(NewTimeline{0, first, std::move(boards), std::nullopt, 0, std::nullopt});
  return GameState(std::move(mv), rules);
}

// One board, Black to move at half-turn 3, the first board of the only timeline, so that no
// piece can leave it: there is no earlier board and no other timeline to go to (J2, L4).
//  - Checkmate (C5): Black's king on a8 is in check from White's queen on b7, which White's
//    king on c6 guards; a7 and b8 are the queen's, and taking it leaves the king capturable.
//  - Stalemate (C5): the queen on c7 instead. a7, b7 and b8 are the queen's, a8 is not: no
//    legal action, and not in check.
inline t5d::GameState hand_built_checkmate() {
  using namespace t5d;
  const Piece bk(PieceKind::King, Colour::Black);
  const Piece wk(PieceKind::King, Colour::White);
  const Piece wq(PieceKind::Queen, Colour::White);
  return single_line(3, {board_of({{"a8", bk}, {"b7", wq}, {"c6", wk}})});
}

inline t5d::GameState hand_built_stalemate() {
  using namespace t5d;
  const Piece bk(PieceKind::King, Colour::Black);
  const Piece wk(PieceKind::King, Colour::White);
  const Piece wq(PieceKind::Queen, Colour::White);
  return single_line(3, {board_of({{"a8", bk}, {"c7", wq}, {"c6", wk}})});
}

}  // namespace fractal_test

#endif  // FRACTAL_TESTS_MATE_POSITIONS_HPP

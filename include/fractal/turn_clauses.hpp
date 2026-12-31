// Fractal - include/fractal/turn_clauses.hpp
//
// The clause search: one legal turn of a turn start, looked for by choosing what each board does
// and learning from every choice that fails. It is step 2 of the turn finder
// (include/fractal/turn_finder.hpp), for the positions where no single move is a legal turn, and
// step 4 asks it for the rest of a turn it has begun. New code written for Fractal.
//
// WHY. The turn generator and the depth-first detector both rule failed turns out by cutting the
// space of turns into boxes. With many boards that forgets: the same two boards fail together again
// in every other box, and the budget goes. This search writes each failure down once, as a clause
// ("one of these boards must do something else"), and never makes it again. The method is the
// conflict-driven clause learning of the satisfiability literature, with two watched literals, choices
// led by blame and restarts, written from those ideas: docs/gates/G1c-selfplay-review.md has the note
// and its sources.
//
// WHAT IT CHOOSES. Each of the mover's playable boards is left or takes one of its moves AS THEY ARE
// LISTED AT THE TURN START, a jump between two playable boards being the choice of both, and at most one
// move makes a new timeline. Two kinds of turn are out of its reach, and are left to the finder's steps 3
// and 4 and to the detector: a turn that makes two new timelines or more; and a turn with a jump onto a board that
// another move of the same turn has already played, which makes a timeline too (J3, J6) and is listed at
// the turn start only as the jump that plays both boards. So a position can have a legal turn with one new
// timeline and this search find none.
//
// WHERE THE RULES COME FROM. The rules engine, asked: t5d::generate_moves lists the moves,
// GameState::apply gives the boards each one leaves behind, GameState::mandatory says which boards
// must then still be played, and a full choice is played whole on a copy, where
// GameState::submission_status decides. If that finds a royal capturable, t5d::for_each_royal_capture
// lists the captures and t5d::capture_places the squares each rests on, and every capture becomes a
// clause: some board it runs through must hold something else there. No rule is written here. What the
// PLAN takes for granted is how a turn is put together: a board moves once, each move does in a turn what it
// does alone, and the new timeline can come last. That holds under the default rules and under every other
// reading of t5d/rules.hpp but Q3's, Q4's, Q6's and Q20's (tests/test_search_base.cpp, 15); where it does not,
// the turn played whole comes out otherwise than planned, and the search ends with no answer or misses a turn.
//
// WHAT IT COSTS. A DEAD END is a conflict among the clauses or a full turn played, and the limit counts the
// two together. It bounds the search, not the clock: a dead end costs more the more moves there are, since a
// clause about the new timeline can name nearly every move that makes one. The 1,483 self-play positions of
// docs/gates/G1c-selfplay-review.md took a fraction of a second each; drawn positions of 90 boards and 30,000
// moves, far past any of those, took over 20 seconds to meet 2,000 dead ends, and 170 MB. No clock is read and
// no memory ceiling asked.
//
// WHAT AN ANSWER MEANS. A turn is one the state machine accepted, played whole. No turn is no
// answer, whatever the reason (exhausted or not): it proves nothing and is never read as a verdict,
// so a clause that was too strong could cost a turn and never a wrong result.
//
// DETERMINISM. Integers only, no clock and no random numbers: the same state and budget give the
// same answer on every target.

#ifndef FRACTAL_TURN_CLAUSES_HPP
#define FRACTAL_TURN_CLAUSES_HPP

#include <cstdint>
#include <optional>
#include <vector>

#include "t5d/movegen.hpp"
#include "t5d/state.hpp"

namespace fractal {

struct ClauseAnswer {
  /// A legal turn: moves in an order in which they can be played.
  std::optional<std::vector<t5d::Move>> turn;
  /// The dead ends: the conflicts met among the clauses, and the full turns played on a copy (the legal
  /// one, when there is one, among them).
  std::uint64_t conflicts = 0;
  std::uint64_t played = 0;
  /// The budget ended it. False with no turn: every choice it makes was ruled out, or the rules in
  /// force are not ones it can plan for (either way it proves nothing).
  bool stopped = false;
};

/// Looks for one legal turn of `turn_start` until it finds one, has none left to try, or has met
/// `max_conflicts` dead ends (conflicts and turns played together). `scratch` is overwritten. Throws
/// std::invalid_argument for a state in which no board is due, which no turn start is. A state with moves
/// of the turn already made and a board still due is taken too: the answer is then the rest of that turn
/// (the turn finder's step 4 asks so).
ClauseAnswer find_turn_by_clauses(const t5d::GameState& turn_start, std::uint64_t max_conflicts, t5d::MoveList& scratch);

}  // namespace fractal

#endif  // FRACTAL_TURN_CLAUSES_HPP

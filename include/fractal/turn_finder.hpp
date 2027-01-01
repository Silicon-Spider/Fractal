// Fractal - include/fractal/turn_finder.hpp
//
// The turn finder: ONE legal turn of a position, looked for in the cheapest places first. The
// search asks it, when SearchOptions::turn_finder says so, at a node whose turn generator
// yielded nothing (docs/SPEC.md 5.4, "Budget rule"), before the depth-first detector or after it has
// stopped; only step 3's generator, exhausted, can stand for the detector's proof. By default it is asked
// AFTER the detector, by the owner's ruling of 1 January 2027 (docs/gates/G1c-selfplay-review.md, ruling 1),
// which the spec's words do not have yet. Spec 5.4 and NT5 name the detector as that step. And by spec 1 the
// search never checks a move's legality itself, and by 5.2 it never applies moves to find out whether they are legal (NF13):
// steps 1, 2 and 4 play a whole turn on a copy to learn whether it is a legal
// one. That is legality of the turn, by the submission test, as for the hint's replay (spec 6.1, step 5),
// and never of a move by itself; the ruling allows it, and those sentences are to say so. Step 4 goes further: of a turn it has
// only begun it asks whether a royal can be taken as the boards stand (t5d::royals_safe), and takes the last move
// back if so. That says nothing of the move in another turn, and nothing is claimed of it.
//
// New code written for Fractal, from the rulebook and from what was measured on the undecided
// self-play games. No engine's code was read for it.
//
// WHY. Under the default rules only the MANDATORY boards need a move (T5; an active board in the
// present); every other playable board may be left. A position late in a self-play game has dozens
// of playable boards, of which from 1 to 40 are mandatory, and one move into the past can free
// them all by moving the present back. The best-first generator, scored for play, starts with
// turns that move on many boards at once, and the detector starts with a turn that plays every
// board it can. Each board more is one more way to leave a royal to be taken, so both can spend
// their budgets among long turns while a turn of a single move is legal. All 18 of the undecided
// ends of the 1,000 games of 25 December had a legal turn, a single move at 17 of them.
//
// THE STEPS, in this order, each only when the one before found nothing:
//   1. ONE MOVE. Every pseudo-legal move is tried as a whole turn: applied, kept only when no
//      mandatory board is left (GameState::obligations_met), then put to the submission test
//      (GameState::submission_status under the engine's check ruling, T5 and C4). The moves are
//      tried in descending order of what `order` scores the move above leaving its board - a jump
//      onto another playable board plays both, so what it scores above leaving each of the two -
//      equals in t5d::generate_moves' order; without an `order`, in that order alone. So the turns
//      of one move are tried in the order of their sums, as a generator under `order` has them.
//   2. CLAUSES (turn_clauses.hpp). What each board does is chosen, and every royal capture a failed
//      choice leaves is written down as a clause that no later choice repeats. It finds turns of
//      several moves that hold each other up, with at most one new timeline among them and no jump onto
//      a board already played in the turn. It stops after `max_conflicts` dead ends (conflicts and turns
//      played, together).
//   3. FEWEST OPTIONAL BOARDS. A turn generator whose scorer gives nothing for moving on a
//      mandatory board or for leaving an optional one, and takes a point for each mandatory board
//      left and each optional board moved on. So its first turn is one for which the two counts
//      together are the least the rules allow. It runs under `budget`.
//   4. NEW TIMELINES, ONE AFTER ANOTHER. Each new timeline wakes one of the opponent's inactive ones, while
//      there are any (T11), and one that wakes behind the present moves the present back to it (T12). So a turn
//      may have to make many before the boards that were due are due no more: seven, at the end of self-play
//      game 584 with the finder on, where steps 1 to 3 find nothing. The moves that make a timeline at the
//      turn start and leave no royal to be taken are played one after another on a copy, in step 1's order,
//      each kept only while no royal can be taken. (A royal that can be taken once can be taken for the rest
//      of the turn: no board that stands is ever changed. Where a slide crosses places with no board, Q18's
//      other reading, a later move may set a board in its way, and this can cost a turn.) The clause search is
//      asked for the rest of the turn whenever other boards are due than before, and once whatever is due, after
//      the first new timeline of all: with its place taken, the next one stands elsewhere (J9), and a move that
//      would have ended the turn but for a royal taken from there or through it may end it now.
//      Four attempts at most, each from another place in the list. The step has `max_conflicts` dead ends of its
//      own, and is left out with step 2 when that is 0. They do not bound its work, for a clause search applies
//      every move again before it can meet one: so it asks for kFinderSearches at most, its attempts together.
//      When either is used up it goes on making timelines and asks no more. What it finds can hang on the order
//      of the moves. Its list is made once, at the turn start. A jump onto a board already played in the turn
//      makes a timeline too (J3, J6), and a turn that needs one is out of reach but where an earlier new
//      timeline of the step has played that board: there the clause search sees the jump, one in a turn at most.
// A turn found was played through the rules engine's state machine or yielded by its generator;
// the search replays it whole all the same before it uses it, as it does the detector's witness.
//
// WHAT IT PROVES. Finding nothing proves nothing, with one exception: step 3's generator EXHAUSTED
// having yielded no turn is the proof any exhausted generator is (spec 6.3, NA6), whatever its
// scorer. A generator stopped by its budget, or one that threw, proves nothing, and nor do steps 2 and
// 4 when they have nothing left to try.
//
// It is deterministic: no clock, no randomness, integers in every comparison (the scores are the
// integers a double holds exactly), and budgets in dead ends, nodes and positions held. It names no
// per-move exact legality and no unbudgeted verdict (tools/check_search_calls.py).

#ifndef FRACTAL_TURN_FINDER_HPP
#define FRACTAL_TURN_FINDER_HPP

#include <cstdint>
#include <optional>
#include <vector>

#include "t5d/move.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"

namespace fractal {

/// Which step answered.
enum class FinderStep : std::uint8_t {
  None = 0,   // no step: nothing found, nothing proven
  OneMove,    // step 1 found a turn
  Clauses,    // step 2 found a turn
  Generator,  // step 3 found a turn, or proved there is none
  Timelines,  // step 4 found a turn
};

const char* finder_step_name(FinderStep s) noexcept;

/// What the finder found.
struct FoundTurn {
  /// A legal turn: moves in an order in which they can be played.
  std::optional<std::vector<t5d::Move>> turn;
  /// Step 3's generator was exhausted having yielded no turn: there is no legal turn.
  bool none = false;
  FinderStep step = FinderStep::None;
  /// Moves step 1 applied, and those of them that left no mandatory board.
  std::uint64_t tried = 0;
  std::uint64_t whole = 0;
  /// The dead ends of the clause search, step 2's and step 4's: the conflicts it met and the full turns
  /// it played (ClauseAnswer), which `max_conflicts` counts together, for each of the two steps apart.
  std::uint64_t conflicts = 0;
  std::uint64_t played = 0;
  /// The clause searches step 4 asked for.
  std::uint64_t asked = 0;
  /// Step 3's generator: the nodes it spent, whether its budget stopped it, and whether that was the
  /// memory ceiling, an estimate that may differ between machines (search.hpp, "The budget rule").
  std::uint64_t nodes = 0;
  bool stopped = false;
  bool stopped_by_memory = false;
  /// Step 2, 3 or 4 threw. A step that threw is passed over for the next.
  bool failed = false;
};

/// Step 2's limit, and step 4's, when none is given: about five times the most dead ends it met (411, 5 of them turns
/// played) on the way to a turn at 1,262 positions of self-play games that ended undecided or came near
/// it (docs/gates/G1c-selfplay-review.md).
inline constexpr std::uint64_t kFinderConflicts = 2000;

/// The clause searches step 4 asks for, at most, its attempts together: about twice the most it needed (7) on the
/// way to a turn at 270 positions it answers, 55 of them from self-play games or play on from their positions.
inline constexpr std::uint64_t kFinderSearches = 16;

/// Looks for one legal turn of `turn_start` (header comment). `order` may be null. `budget` is
/// step 3's alone and must be limited. Step 1 applies each pseudo-legal move once, as every clause search
/// does before it chooses; step 4 applies each that makes a timeline five times at most, and asks for
/// kFinderSearches clause searches at most. Steps 2 and 4 each have `max_conflicts` dead ends, and are left
/// out when that is 0. `scratch` is overwritten.
/// Throws std::invalid_argument for a state that is not a turn start.
FoundTurn find_turn(const t5d::GameState& turn_start, const t5d::TurnScorer* order, const t5d::SearchBudget& budget,
                    t5d::MoveList& scratch, std::uint64_t max_conflicts = kFinderConflicts);

}  // namespace fractal

#endif  // FRACTAL_TURN_FINDER_HPP

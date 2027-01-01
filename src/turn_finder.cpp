// Fractal - src/turn_finder.cpp
//
// The turn finder (include/fractal/turn_finder.hpp, which says what it does and why). New code
// written for Fractal.

#include "fractal/turn_finder.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <numeric>
#include <stdexcept>
#include <utility>

#include "fractal/turn_clauses.hpp"
#include "t5d/check.hpp"
#include "t5d/movegen.hpp"

namespace fractal {

namespace {

using t5d::GameState;
using t5d::Move;

/// Step 3's scorer (header comment): a point off for each mandatory board left and each optional
/// board moved on. A jump between two playable boards is an option of both, so it is scored on
/// each.
class FewestOptional final : public t5d::TurnScorer {
 public:
  explicit FewestOptional(const GameState& turn_start) noexcept : state_(turn_start) {}
  double leave(int timeline) const override { return state_.mandatory(timeline) ? -1.0 : 0.0; }
  double move(const Move&, int timeline) const override { return state_.mandatory(timeline) ? 0.0 : -1.0; }

 private:
  const GameState& state_;
};

/// The order step 1 tries the moves in: by index into `moves`.
std::vector<std::size_t> trial_order(const t5d::MoveList& moves, const t5d::TurnScorer* order) {
  std::vector<std::size_t> at(moves.size());
  std::iota(at.begin(), at.end(), std::size_t{0});
  if (order == nullptr) return at;
  std::vector<double> gain(moves.size());
  for (std::size_t i = 0; i < moves.size(); ++i) {
    const Move& m = moves[i];
    gain[i] = order->move(m, m.from_timeline) - order->leave(m.from_timeline);
    // A jump onto another playable board plays that board as well (J4), and is an option of both.
    if (!m.branching() && m.to_timeline != m.from_timeline) gain[i] += order->move(m, m.to_timeline) - order->leave(m.to_timeline);
  }
  std::stable_sort(at.begin(), at.end(), [&gain](std::size_t a, std::size_t b) { return gain[a] > gain[b]; });
  return at;
}

/// Whether the turn made so far may be submitted (T5, C4): nothing is due and no royal can be taken.
bool may_submit(const GameState& s) {
  const t5d::SubmitStatus status = s.submission_status();
  return status != t5d::SubmitStatus::ObligationsUnmet && status != t5d::SubmitStatus::Unsafe;
}

/// Step 4's attempts, at most, each from another place in the list of moves.
constexpr std::size_t kTimelineAttempts = 4;

/// Step 4 (header comment): moves that make a timeline, one after another, and the clause search for the
/// rest of the turn after the first of them and whenever other boards are due.
void make_timelines(const GameState& turn_start, const t5d::TurnScorer* order, std::uint64_t max_conflicts, t5d::MoveList& scratch,
                    FoundTurn& found) {
  std::vector<Move> making;
  t5d::generate_moves(turn_start, scratch);
  for (const std::size_t i : trial_order(scratch, order)) {
    if (!scratch[i].branching()) continue;
    GameState after = turn_start;
    after.apply(scratch[i]);
    if (t5d::royals_safe(after)) making.push_back(scratch[i]);
  }
  std::uint64_t left = max_conflicts;
  const std::size_t attempts = std::min(kTimelineAttempts, making.size());
  for (std::size_t attempt = 0; attempt < attempts; ++attempt) {
    GameState state = turn_start;
    std::vector<Move> turn;
    std::vector<int> due;  // the boards due before; none in the first attempt, so that its first new timeline asks
    if (attempt > 0) due = state.mandatory_timelines();
    const std::size_t first = making.size() * attempt / attempts;
    for (std::size_t k = 0; k < making.size() && state.may_move(); ++k) {
      const Move& m = making[(first + k) % making.size()];
      if (!state.playable_by_mover(m.from_timeline)) continue;  // its board has moved
      GameState after = state;
      after.apply(m);
      if (!t5d::royals_safe(after)) continue;
      state = std::move(after);
      turn.push_back(m);
      if (may_submit(state)) {
        found.turn = std::move(turn);
        found.step = FinderStep::Timelines;
        return;
      }
      std::vector<int> now = state.mandatory_timelines();
      if (now == due) continue;
      due = std::move(now);
      if (left == 0 || found.asked == kFinderSearches) continue;
      ++found.asked;
      const ClauseAnswer rest = find_turn_by_clauses(state, left, scratch);
      found.conflicts += rest.conflicts;
      found.played += rest.played;
      left -= std::min(left, rest.conflicts + rest.played);
      if (!rest.turn) continue;
      turn.insert(turn.end(), rest.turn->begin(), rest.turn->end());
      found.turn = std::move(turn);
      found.step = FinderStep::Timelines;
      return;
    }
  }
}

}  // namespace

const char* finder_step_name(FinderStep s) noexcept {
  switch (s) {
    case FinderStep::None: return "none";
    case FinderStep::OneMove: return "one move";
    case FinderStep::Clauses: return "clauses";
    case FinderStep::Generator: return "generator";
    case FinderStep::Timelines: return "timelines";
  }
  return "?";
}

FoundTurn find_turn(const GameState& turn_start, const t5d::TurnScorer* order, const t5d::SearchBudget& budget,
                    t5d::MoveList& scratch, std::uint64_t max_conflicts) {
  if (turn_start.obligations_met()) throw std::invalid_argument("find_turn: the state is not a turn start");
  FoundTurn found;

  // 1. One move.
  t5d::generate_moves(turn_start, scratch);
  for (const std::size_t i : trial_order(scratch, order)) {
    GameState after = turn_start;
    after.apply(scratch[i]);
    ++found.tried;
    if (!after.obligations_met()) continue;
    ++found.whole;
    if (!may_submit(after)) continue;
    found.turn = std::vector<Move>{scratch[i]};
    found.step = FinderStep::OneMove;
    return found;
  }

  // 2. The clauses. A turn is one submission_status took, played whole (turn_clauses.hpp).
  if (max_conflicts > 0) {
    try {
      ClauseAnswer answer = find_turn_by_clauses(turn_start, max_conflicts, scratch);
      found.conflicts = answer.conflicts;
      found.played = answer.played;
      if (answer.turn) {
        found.turn = std::move(answer.turn);
        found.step = FinderStep::Clauses;
        return found;
      }
    } catch (const std::exception&) {
      found.failed = true;
    }
  }

  // 3. The generator, fewest optional boards first.
  try {
    const FewestOptional scorer(turn_start);
    t5d::TurnGenerator generator(turn_start, scorer, t5d::TurnUnit::Successors, budget);
    std::optional<t5d::GeneratedTurn> t = generator.next();
    found.nodes = generator.stats().nodes;
    if (t) {
      found.turn = std::move(t->moves);
      found.step = FinderStep::Generator;
    } else if (generator.exhausted()) {
      found.none = true;
      found.step = FinderStep::Generator;
    } else {
      found.stopped = true;
      found.stopped_by_memory = generator.stats().stopped_by_memory;
    }
  } catch (const std::exception&) {
    // It proves nothing and is not asked again (spec 5.4).
    found.turn.reset();
    found.none = false;
    found.step = FinderStep::None;
    found.failed = true;
  }
  if (found.turn || found.none || max_conflicts == 0) return found;

  // 4. New timelines, one after another.
  try {
    make_timelines(turn_start, order, max_conflicts, scratch, found);
  } catch (const std::exception&) {
    found.failed = true;
  }
  return found;
}

}  // namespace fractal

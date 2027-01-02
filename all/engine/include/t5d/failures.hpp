// t5d/failures.hpp: what one turn generator found to fail, kept for the next one of the same side to move (prototype, reuse
// switches `carry` and `carry1`, t5d/reuse.hpp). Fractal's own; not copied.
//
// A generator's stored failure says: no legal turn takes one of these options on each of these boards. It is written in
// options, which every position numbers afresh, so it dies with its generator. But what made it is one capture of a royal,
// and a capture is a LINE over boards: a piece of the opponent's at one end, the royal at the other, nothing between. Here
// the failure is kept as that line, in coordinates. The next generator asks each line what it says at its own position, and
// knows it before its first box. (Keeping what a failure taught is Dechter's, "Enhancement schemes for constraint
// processing", 1990; keeping it from one search to the next is what incremental SAT solvers do: Een and Sorensson,
// "Temporal induction by incremental SAT solving", 2003.)
//
// WHEN A LINE HOLDS. Place p of a line (p = 0 the attacker's, p = steps the royal's) is on timeline l + p*dl, at half-turn
// h + 2*p*dt, on the square p steps along. At the start of a turn the line rules out every turn that meets all of this:
//   1. The attacker is the opponent's.
//   2. A place on a board that stands already: the board exists, and the square holds what the line has there (the attacker,
//      the royal, or nothing), moved or unmoved alike. No turn changes a board that stands.
//   3. The attacker's board is the last of its timeline when the turn is over: the last one now, on a timeline the mover
//      can't play; or the one a turn adds to it. From any other board nothing moves.
//   4. A place one half-turn past the last board of a timeline the mover can play: the turn plays that board, and leaves
//      there what the line has. (Leaving the board unplayed makes no board, and a slide doesn't cross a missing one.)
//   5. A place on a timeline that doesn't exist yet: the turn creates it. New timelines are numbered outwards on the mover's
//      side in the order they are made, so the timeline's number is a place in the creation order; the creation made at that
//      place must start its board at the line's half-turn, with what the line has there. No line may touch two of them.
//   6. A line inside one new board holds for every creation, of any board and at any place in the order, whose new board has
//      the attacker, the royal and nothing between. Its timeline and half-turn are not kept: they say nothing.
//   A place anywhere else: the line can't hold.
// This needs the default readings of four rules: past_self_blocks, not sliders_cross_void, inactive_history_is_destination,
// turn_zero_reachable. Under any other nothing is carried. A line is asked at the position itself, so no position makes it
// stale. Other rules do: that the attacker takes along the line is what the rules it was found under say, and the line
// doesn't name them. So a store holds the lines of one ruleset, and empties itself when it is used under another.
#ifndef T5D_FAILURES_HPP
#define T5D_FAILURES_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <type_traits>
#include <vector>

#include "t5d/move.hpp"

namespace t5d {

class GameState;

namespace detail {

/// One capture of a royal, in coordinates (the header comment). Compared and hashed as its bytes: no holes.
struct FailureLine {
  std::int16_t timeline = 0;   // the attacker's board (both 0 for a line inside a new board)
  std::int16_t half_turn = 0;
  std::int8_t square = 0;      // the attacker's square
  std::int8_t x = 0;           // one step: file, rank, timeline, and whole turns
  std::int8_t y = 0;
  std::int8_t l = 0;
  std::int8_t t = 0;
  std::uint8_t steps = 1;      // the royal is this many steps away
  std::uint8_t attacker = 0;   // Piece codes, without the unmoved flag
  std::uint8_t royal = 0;
  std::uint8_t inside = 0;     // 1: the whole line lies in one board the turn creates (6)
  std::uint8_t unused[3] = {};

  friend bool operator==(const FailureLine& a, const FailureLine& b) noexcept { return std::memcmp(&a, &b, sizeof(FailureLine)) == 0; }
};
static_assert(sizeof(FailureLine) == 16 && std::has_unique_object_representations_v<FailureLine>);

/// The lines one side's generators found, each once, in the order they were found. Owned by the search that owns the
/// generators, one for each side to move, and emptied when the search begins; used by one thread.
class FailureStore {
 public:
  /// Every generator asks every line, and its budget isn't charged for it, so this bounds that work. (The most lines a side
  /// had in 49 searches of 100,000 nodes, in five long or wide games: 226.)
  static constexpr std::size_t kMostLines = 4096;
  static constexpr int kAnyBoards = 1 << 20;

  /// A generator uses only what restricts at most so many boards at its own position (kAnyBoards: everything; 0: nothing, it
  /// only adds).
  void set_most_boards(int most) noexcept { most_boards_ = most; }
  /// A new search begins: nothing is kept.
  void clear() noexcept {
    lines_.clear();
    index_.clear();
  }
  /// The lines are read and added to under this ruleset (RuleOptions::ruleset_id()) from now on; those of another go.
  void use_under(std::uint32_t ruleset) noexcept {
    if (ruleset == ruleset_) return;
    clear();
    ruleset_ = ruleset;
  }

  int most_boards() const noexcept { return most_boards_; }
  std::size_t size() const noexcept { return lines_.size(); }
  const FailureLine& operator[](std::size_t i) const noexcept { return lines_[i]; }
  std::size_t bytes() const noexcept {
    return lines_.capacity() * sizeof(FailureLine) + index_.capacity() * sizeof(std::uint32_t);
  }

  /// A generator found this line. A full store takes no new one.
  void found(const FailureLine& line) {
    if (on_found) on_found(line);
    if (index_.empty()) build_index(1024);
    std::size_t at = home(line);
    for (; index_[at] != 0; at = (at + 1) & (index_.size() - 1)) {
      if (lines_[index_[at] - 1] == line) return;
    }
    if (lines_.size() >= kMostLines) return;
    lines_.push_back(line);
    index_[at] = static_cast<std::uint32_t>(lines_.size());
    if (lines_.size() * 2 > index_.size()) build_index(index_.size() * 2);
  }
  /// Called with each line a generator finds (a test's or a tool's way to watch). Empty: never.
  std::function<void(const FailureLine&)> on_found;

 private:
  std::size_t home(const FailureLine& line) const noexcept {
    std::uint64_t w[2];
    std::memcpy(w, &line, sizeof(line));
    std::uint64_t h = (w[0] ^ (w[0] >> 32)) * 0x9e3779b97f4a7c15u;
    h = (h ^ (h >> 29) ^ w[1]) * 0xbf58476d1ce4e5b9u;
    return static_cast<std::size_t>(h ^ (h >> 32)) & (index_.size() - 1);
  }
  void build_index(std::size_t slots) {  // a power of two; an index + 1 a slot, 0 empty
    index_.assign(slots, 0);
    for (std::size_t i = 0; i < lines_.size(); ++i) {
      std::size_t at = home(lines_[i]);
      while (index_[at] != 0) at = (at + 1) & (slots - 1);
      index_[at] = static_cast<std::uint32_t>(i + 1);
    }
  }

  std::vector<FailureLine> lines_;
  std::vector<std::uint32_t> index_;
  std::uint32_t ruleset_ = 0;  // the lines' own; 0 is the default rules'
  int most_boards_ = kAnyBoards;
};

/// For the tests of the condition (tools/bench/fractal_failures.cpp): the reading a generator makes of a line, asked at one
/// position, and whether it rules out a given turn. One clause of the condition can be left out, to see that the tests
/// notice.
class FailureProbe {
 public:
  enum class LeftOut : std::uint8_t {
    Nothing = 0,
    Side,        // 1
    Standing,    // 2, what a square of a standing board holds
    LastBoard,   // 3
    Played,      // 4, that the board is played
    Left,        // 4, what the option leaves there
    OneTimeline, // 5, no second new timeline
    Place,       // 5, the place in the creation order
    HalfTurn,    // 5, the new board's half-turn
    NewBoard,    // 5, what the new board holds
    Inside,      // 6, what the new board holds
  };
  static constexpr int kClauses = 10;

  /// `turn_start` must outlive the probe.
  explicit FailureProbe(const GameState& turn_start);
  ~FailureProbe();
  FailureProbe(const FailureProbe&) = delete;
  FailureProbe& operator=(const FailureProbe&) = delete;

  /// Asks a line. -1: it doesn't hold here; else how many boards it restricts, a creation at a place counted as one.
  int ask(const FailureLine& line, LeftOut left_out = LeftOut::Nothing);
  /// Whether the line asked last named a place in the creation order.
  bool names_place() const;
  /// A turn of the position, its moves in the order they are played, to hold against the lines asked from now on.
  void add_turn(const std::vector<Move>& turn);
  /// How many of the turns added the line asked last rules out.
  std::size_t ruled_out() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace detail
}  // namespace t5d

#endif  // T5D_FAILURES_HPP

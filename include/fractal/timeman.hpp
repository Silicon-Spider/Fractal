// Fractal - include/fractal/timeman.hpp
//
// The time manager (docs/SPEC.md 6, row NA7; 11, the `go` limits and the option `Nodestime` of
// NE2; NE4; step 8 of spec 14.2, its time piece): from the limits of one `go` and the position,
// a SOFT and a HARD limit in milliseconds, or none; and the conversions the node clock needs.
// Pure integer functions: no clock is read here, and nothing here decides anything with floating
// point. The engine (include/fractal/engine.hpp) reads the clock and applies the limits.
//
// New code written for Fractal, from the spec's text and the session's design brief. No line of
// it is taken from another engine's code, and none of its constants is: each is a first guess,
// named below with its reason, to be tuned at G3.
//
// THE DEFINITIONS, in this file's words.
//
// THE INPUTS (11; Kairos's documents as the session's reading notes give them). For the player
// to move: the time left T and the increment I a turn, in milliseconds; the two delays, D a turn
// and L a timeline, the number A of active timelines at the start of the turn, the option
// MoveOverhead O; or `movetime` M. Every input is first CLAMPED: T, I, D, L, O and M to
// 0 .. kMaxClockMs (a negative value, which some interfaces send for a flag fallen, reads 0), A
// to 0 .. kMaxActiveTimelines. With the clamps every sum and product below stays under 2^62,
// so no input a `go` can carry overflows.
//
// THE DELAY of the turn is D + L x A: the two add, and A is counted at the turn start. A delay
// is time the clock waits before it runs down and that is lost if unused, so it is spent first:
// it goes whole into both limits.
//
// THE LIMITS, with T given:
//    main = max(0, T - O);   free = max(0, D + L x A - O);
//    soft = free + main / kSoftShareOfMain + kIncrementShareNum x I / kIncrementShareDen;
//    hard = free + min(main / kHardShareOfMain + I, main);   soft = min(soft, hard).
// With M given: soft = hard = max(1, M - O). Both given: each limit is the lesser of the two.
// Neither: no limit. Each limit is then clamped to kMaxClockMs, so that a limit in microseconds
// (x 1,000) or in nodes (x at most kMaxNodestime) stays under 2^61.
//
// THE NODE CLOCK (NE2's `Nodestime`, NE4). With Nodestime n > 0 every millisecond of a limit is
// n nodes (ms_to_nodes), and the time a count of nodes stands for is nodes / n, rounded down
// (nodes_to_ms). n is clamped to 0 .. kMaxNodestime. nps (nodes x 1,000 / ms, ms at least 1) is
// computed without overflow for every count.

#ifndef FRACTAL_TIMEMAN_HPP
#define FRACTAL_TIMEMAN_HPP

#include <cstdint>
#include <optional>

namespace fractal {

// ==== The constants (first guesses, to be tuned at G3) ==============================

/// The largest clock value read, in milliseconds: 2^40 ms, about 34.8 years. Every input and
/// every limit is clamped to it, so that no sum or product overflows (header comment).
inline constexpr std::int64_t kMaxClockMs = std::int64_t{1} << 40;
/// The most active timelines read: far above any position the rules engine can hold.
inline constexpr std::int64_t kMaxActiveTimelines = std::int64_t{1} << 20;
/// The largest Nodestime read (the option's maximum, NE2's range as the brief rules it).
inline constexpr std::int64_t kMaxNodestime = 1000000;
/// The soft limit's share of the main time: main / 40. A guess at the turns left in a game
/// when nothing says how many: the clock lasts 40 turns of the soft limit with no increment.
inline constexpr std::int64_t kSoftShareOfMain = 40;
/// The soft limit's share of the increment: three quarters. Most of what comes back each turn
/// is spent, a quarter kept as a margin against the turns that run past their soft limit.
inline constexpr std::int64_t kIncrementShareNum = 3;
inline constexpr std::int64_t kIncrementShareDen = 4;
/// The hard limit's share of the main time: main / 5, plus the increment, never above the main
/// time itself. One turn never spends more than a fifth of what is left, so a single long turn
/// cannot lose the game on time.
inline constexpr std::int64_t kHardShareOfMain = 5;

// ==== The limits ==================================================================

/// What the time manager reads for the player to move (header comment, "The inputs").
struct TimeInputs {
  std::optional<std::int64_t> time;        // T: the mover's time left, ms
  std::int64_t increment = 0;              // I, ms a turn
  std::int64_t delay = 0;                  // D, ms a turn
  std::int64_t timeline_delay = 0;         // L, ms a timeline
  std::int64_t active_timelines = 1;       // A, at the turn start
  std::int64_t overhead = 0;               // O: MoveOverhead, ms
  std::optional<std::int64_t> movetime;    // M, ms
};

/// A soft and a hard limit in milliseconds; none of either when no input gives one.
struct TimeLimits {
  std::optional<std::int64_t> soft;
  std::optional<std::int64_t> hard;

  friend bool operator==(const TimeLimits&, const TimeLimits&) noexcept = default;
};

/// The limits of `in` (header comment, "The limits"). Never throws, never overflows.
TimeLimits time_limits(const TimeInputs& in) noexcept;

/// `v` clamped to lo .. hi.
constexpr std::int64_t clamp_to(std::int64_t v, std::int64_t lo, std::int64_t hi) noexcept {
  return v < lo ? lo : (v > hi ? hi : v);
}

// ==== The node clock (NE2, NE4) ===================================================

/// Nodes a limit of `ms` milliseconds stands for under Nodestime `n` (both clamped first: ms
/// to 0 .. kMaxClockMs, n to 1 .. kMaxNodestime).
std::uint64_t ms_to_nodes(std::int64_t ms, std::int64_t n) noexcept;

/// The milliseconds `nodes` stand for under Nodestime `n` (n clamped to 1 .. kMaxNodestime):
/// nodes / n, rounded down.
std::int64_t nodes_to_ms(std::uint64_t nodes, std::int64_t n) noexcept;

/// Nodes a second: nodes x 1,000 / ms, rounded down, ms clamped to 1 .. kMaxClockMs; exact
/// for every count up to 1.8 x 10^16 nodes a millisecond, saturating past it.
std::uint64_t nodes_per_second(std::uint64_t nodes, std::int64_t ms) noexcept;

}  // namespace fractal

#endif  // FRACTAL_TIMEMAN_HPP

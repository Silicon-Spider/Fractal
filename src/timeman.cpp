// Fractal - src/timeman.cpp
//
// The time manager (include/fractal/timeman.hpp; docs/SPEC.md 6, NA7; 11, NE2, NE4).
//
// New code written for Fractal, from the spec's text and the session's design brief. Integer
// arithmetic only; the clamps of the header comment keep every term under 2^62.

#include "fractal/timeman.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>

namespace fractal {

TimeLimits time_limits(const TimeInputs& in) noexcept {
  const std::int64_t overhead = clamp_to(in.overhead, 0, kMaxClockMs);
  TimeLimits out;
  if (in.time) {
    const std::int64_t t = clamp_to(*in.time, 0, kMaxClockMs);
    const std::int64_t inc = clamp_to(in.increment, 0, kMaxClockMs);
    const std::int64_t d = clamp_to(in.delay, 0, kMaxClockMs);
    const std::int64_t l = clamp_to(in.timeline_delay, 0, kMaxClockMs);
    const std::int64_t a = clamp_to(in.active_timelines, 0, kMaxActiveTimelines);
    // The turn's delay, spent first (each term at most 2^60, the sum at most 2^61).
    const std::int64_t delay = d + l * a;
    const std::int64_t main = std::max<std::int64_t>(0, t - overhead);
    const std::int64_t free = std::max<std::int64_t>(0, delay - overhead);
    const std::int64_t hard = free + std::min(main / kHardShareOfMain + inc, main);
    const std::int64_t soft = free + main / kSoftShareOfMain + kIncrementShareNum * inc / kIncrementShareDen;
    out.hard = std::min(hard, kMaxClockMs);
    out.soft = std::min(std::min(soft, hard), kMaxClockMs);
  }
  if (in.movetime) {
    const std::int64_t m = clamp_to(*in.movetime, 0, kMaxClockMs);
    const std::int64_t both = std::max<std::int64_t>(1, m - overhead);
    out.soft = out.soft ? std::min(*out.soft, both) : both;
    out.hard = out.hard ? std::min(*out.hard, both) : both;
  }
  return out;
}

std::uint64_t ms_to_nodes(std::int64_t ms, std::int64_t n) noexcept {
  // At most 2^40 x 10^6 < 2^60.
  return static_cast<std::uint64_t>(clamp_to(ms, 0, kMaxClockMs)) * static_cast<std::uint64_t>(clamp_to(n, 1, kMaxNodestime));
}

std::int64_t nodes_to_ms(std::uint64_t nodes, std::int64_t n) noexcept {
  // nodes / n with n >= 1 is below 2^64 / 1; clamp to the signed range before converting.
  const std::uint64_t ms = nodes / static_cast<std::uint64_t>(clamp_to(n, 1, kMaxNodestime));
  constexpr auto kMost = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
  return static_cast<std::int64_t>(std::min(ms, kMost));
}

std::uint64_t nodes_per_second(std::uint64_t nodes, std::int64_t ms) noexcept {
  // ms clamped to 1 .. kMaxClockMs. nodes = q x t + r with r < t <= 2^40, so the result
  // q x 1,000 + r x 1,000 / t is exact, r x 1,000 < 2^50; only q x 1,000 can pass 2^64, for
  // more than 1.8 x 10^16 nodes a millisecond, and saturates.
  const auto t = static_cast<std::uint64_t>(clamp_to(ms, 1, kMaxClockMs));
  const std::uint64_t q = nodes / t;
  const std::uint64_t r = nodes % t;
  constexpr std::uint64_t kMost = std::numeric_limits<std::uint64_t>::max();
  const std::uint64_t part = r * 1000 / t;
  if (q > (kMost - part) / 1000) return kMost;
  return q * 1000 + part;
}

}  // namespace fractal

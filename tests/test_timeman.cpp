// tests/test_timeman.cpp - the tests of the time manager (include/fractal/timeman.hpp;
// docs/SPEC.md 6, NA7; 11, NE2's Nodestime).
//
// New code, written for Fractal from the spec's text and the session's design brief. Every
// expected figure is computed here by hand from the formulas of the header comment, one term at
// a time; none is read back from the function under test. Starts no thread.
//
// The cases, each isolated, each printing one line of what it compared:
//  1. No clock and no movetime: no limit.
//  2. The formulas one term at a time: the main time alone, the increment alone, the delay a
//     turn alone, the delay a timeline alone, and all of them together.
//  3. The two delays add (D + L x A), A counted as given, and are spent first: whole in both
//     limits.
//  4. The overhead comes off the main time and off the delay, never below zero.
//  5. movetime: max(1, M - O) both ways, and the lesser of it and the clock's limits.
//  6. A clock of zero.
//  7. Huge and negative inputs: clamped, no overflow, soft <= hard <= kMaxClockMs.
//  8. Monotonic in T, for each of several increments, delays and overheads.
//  9. The node clock: ms_to_nodes, nodes_to_ms and nodes_per_second, with their clamps.

#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>

#include "fractal/timeman.hpp"
#include "test_framework.hpp"

namespace {

using fractal::TimeInputs;
using fractal::TimeLimits;

TimeInputs clock_of(std::int64_t t, std::int64_t inc = 0, std::int64_t d = 0, std::int64_t l = 0, std::int64_t a = 1,
                    std::int64_t o = 0) {
  TimeInputs in;
  in.time = t;
  in.increment = inc;
  in.delay = d;
  in.timeline_delay = l;
  in.active_timelines = a;
  in.overhead = o;
  return in;
}

}  // namespace

TEST(timeman_no_clock_no_limit) {
  TimeInputs in;
  in.increment = 1000;
  in.delay = 500;
  const TimeLimits l = fractal::time_limits(in);
  CHECK(!l.soft.has_value());
  CHECK(!l.hard.has_value());
  std::printf("  no time and no movetime: no soft and no hard limit, whatever the increment and delays\n");
}

TEST(timeman_each_term_alone) {
  int compared = 0;
  // The main time alone: soft = T / 40, hard = min(T / 5, T).
  {
    const TimeLimits l = fractal::time_limits(clock_of(60000));
    CHECK_EQ(*l.soft, 1500);   // 60,000 / 40
    CHECK_EQ(*l.hard, 12000);  // 60,000 / 5
    compared += 2;
  }
  // The increment alone, with T = 0: soft = 3 x I / 4 = 750, hard = min(0 / 5 + I, 0) = 0, so
  // soft = min(soft, hard) = 0: an increment is not spent before it is on the clock.
  {
    const TimeLimits l = fractal::time_limits(clock_of(0, 1000));
    CHECK_EQ(*l.soft, 0);
    CHECK_EQ(*l.hard, 0);
    compared += 2;
  }
  // The increment with time on the clock: T = 10,000, I = 1,000: soft = 250 + 750 = 1,000,
  // hard = min(2,000 + 1,000, 10,000) = 3,000.
  {
    const TimeLimits l = fractal::time_limits(clock_of(10000, 1000));
    CHECK_EQ(*l.soft, 1000);
    CHECK_EQ(*l.hard, 3000);
    compared += 2;
  }
  // The increment capped by the main time: T = 1,000, I = 5,000: hard = min(200 + 5,000, 1,000)
  // = 1,000; soft = 25 + 3,750 = 3,775, then min with hard = 1,000.
  {
    const TimeLimits l = fractal::time_limits(clock_of(1000, 5000));
    CHECK_EQ(*l.hard, 1000);
    CHECK_EQ(*l.soft, 1000);
    compared += 2;
  }
  // The delay a turn alone (T = 0): free = D = 700, both limits 700.
  {
    const TimeLimits l = fractal::time_limits(clock_of(0, 0, 700));
    CHECK_EQ(*l.soft, 700);
    CHECK_EQ(*l.hard, 700);
    compared += 2;
  }
  // The delay a timeline alone (T = 0): free = L x A = 40 x 7 = 280.
  {
    const TimeLimits l = fractal::time_limits(clock_of(0, 0, 0, 40, 7));
    CHECK_EQ(*l.soft, 280);
    CHECK_EQ(*l.hard, 280);
    compared += 2;
  }
  // All together: T = 100,000, I = 2,000, D = 500, L = 100, A = 3, O = 50.
  // main = 99,950; free = 800 - 50 = 750; soft = 750 + 2,498 + 1,500 = 4,748;
  // hard = 750 + min(19,990 + 2,000, 99,950) = 22,740.
  {
    const TimeLimits l = fractal::time_limits(clock_of(100000, 2000, 500, 100, 3, 50));
    CHECK_EQ(*l.soft, 4748);
    CHECK_EQ(*l.hard, 22740);
    compared += 2;
  }
  CHECK_EQ(compared, 14);
  std::printf("  %d limits compared with hand-computed values: main time, increment, delay a turn, delay a timeline, all together\n",
              compared);
}

TEST(timeman_delays_add_and_are_spent_first) {
  int compared = 0;
  for (std::int64_t a = 0; a <= 8; ++a) {
    // T = 40,000: main share soft 1,000 and hard 8,000. D = 300, L = 25: the delay 300 + 25a
    // goes whole into both.
    const TimeLimits l = fractal::time_limits(clock_of(40000, 0, 300, 25, a));
    CHECK_EQ(*l.soft, 1000 + 300 + 25 * a);
    CHECK_EQ(*l.hard, 8000 + 300 + 25 * a);
    // Either delay alone gives its own part: they add.
    const TimeLimits d = fractal::time_limits(clock_of(40000, 0, 300, 0, a));
    const TimeLimits t = fractal::time_limits(clock_of(40000, 0, 0, 25, a));
    CHECK_EQ(*l.soft - 1000, (*d.soft - 1000) + (*t.soft - 1000));
    compared += 3;
  }
  CHECK_EQ(compared, 27);
  std::printf("  %d comparisons over A = 0..8: the delay D + L x A goes whole into both limits, and the two delays add\n", compared);
}

TEST(timeman_overhead) {
  int compared = 0;
  // O off the main time: T = 10,000, O = 2,000: main 8,000: soft 200, hard 1,600.
  {
    const TimeLimits l = fractal::time_limits(clock_of(10000, 0, 0, 0, 1, 2000));
    CHECK_EQ(*l.soft, 200);
    CHECK_EQ(*l.hard, 1600);
    compared += 2;
  }
  // O off the delay too: D = 500, O = 200, T = 0: free 300.
  {
    const TimeLimits l = fractal::time_limits(clock_of(0, 0, 500, 0, 1, 200));
    CHECK_EQ(*l.soft, 300);
    CHECK_EQ(*l.hard, 300);
    compared += 2;
  }
  // Never below zero: O above both.
  {
    const TimeLimits l = fractal::time_limits(clock_of(100, 0, 100, 0, 1, 5000));
    CHECK_EQ(*l.soft, 0);
    CHECK_EQ(*l.hard, 0);
    compared += 2;
  }
  CHECK_EQ(compared, 6);
  std::printf("  %d limits: the overhead comes off the main time and the delay, never below zero\n", compared);
}

TEST(timeman_movetime) {
  int compared = 0;
  TimeInputs in;
  in.movetime = 1000;
  in.overhead = 30;
  TimeLimits l = fractal::time_limits(in);
  CHECK_EQ(*l.soft, 970);
  CHECK_EQ(*l.hard, 970);
  compared += 2;
  in.movetime = 10;  // M - O < 1
  l = fractal::time_limits(in);
  CHECK_EQ(*l.soft, 1);
  CHECK_EQ(*l.hard, 1);
  compared += 2;
  // With a clock: each limit the lesser. T = 60,000 gives soft 1,500 and hard 12,000.
  TimeInputs both = clock_of(60000);
  both.movetime = 5000;
  l = fractal::time_limits(both);
  CHECK_EQ(*l.soft, 1500);
  CHECK_EQ(*l.hard, 5000);
  compared += 2;
  both.movetime = 1000;
  l = fractal::time_limits(both);
  CHECK_EQ(*l.soft, 1000);
  CHECK_EQ(*l.hard, 1000);
  compared += 2;
  CHECK_EQ(compared, 8);
  std::printf("  %d limits: movetime gives max(1, M - O) both ways, and the lesser of it and the clock's\n", compared);
}

TEST(timeman_clock_of_zero) {
  const TimeLimits l = fractal::time_limits(clock_of(0));
  REQUIRE(l.soft.has_value());
  REQUIRE(l.hard.has_value());
  CHECK_EQ(*l.soft, 0);
  CHECK_EQ(*l.hard, 0);
  TimeInputs m;
  m.movetime = 0;
  const TimeLimits lm = fractal::time_limits(m);
  CHECK_EQ(*lm.soft, 1);
  CHECK_EQ(*lm.hard, 1);
  std::printf("  a clock of zero: soft 0 and hard 0 (the root is still entered); movetime 0: 1 and 1\n");
}

TEST(timeman_huge_and_negative_inputs) {
  constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
  constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();
  const std::int64_t values[] = {kMin, -1, 0, 1, 1000, fractal::kMaxClockMs - 1, fractal::kMaxClockMs, kMax};
  int cases = 0;
  for (const std::int64_t t : values) {
    for (const std::int64_t x : values) {
      for (const std::int64_t a : {kMin, std::int64_t{0}, std::int64_t{3}, kMax}) {
        TimeInputs in = clock_of(t, x, x, x, a, (x == kMax ? 0 : x));
        in.movetime = (t == 0) ? std::optional<std::int64_t>(x) : std::nullopt;
        const TimeLimits l = fractal::time_limits(in);
        REQUIRE(l.soft.has_value());
        REQUIRE(l.hard.has_value());
        CHECK(*l.soft >= 0);
        CHECK(*l.soft <= *l.hard);
        CHECK(*l.hard <= fractal::kMaxClockMs);
        ++cases;
      }
    }
  }
  // The largest: every input at its clamp. main = 2^40, free = 2^40 + 2^40 x 2^20: the hard
  // limit is clamped to 2^40.
  const TimeLimits top = fractal::time_limits(clock_of(kMax, kMax, kMax, kMax, kMax, 0));
  CHECK_EQ(*top.hard, fractal::kMaxClockMs);
  CHECK_EQ(*top.soft, fractal::kMaxClockMs);
  // A negative time reads zero.
  const TimeLimits neg = fractal::time_limits(clock_of(-5000, 0, 0, 0, 1, 0));
  CHECK_EQ(*neg.hard, 0);
  CHECK_EQ(cases, 256);
  std::printf("  %d input sets from INT64_MIN to INT64_MAX: no overflow, 0 <= soft <= hard <= 2^40 every time\n", cases);
}

TEST(timeman_monotonic_in_time_left) {
  int steps = 0;
  for (const std::int64_t inc : {0, 100, 5000}) {
    for (const std::int64_t d : {0, 250}) {
      for (const std::int64_t o : {0, 30, 1000}) {
        std::int64_t last_soft = -1;
        std::int64_t last_hard = -1;
        for (std::int64_t t = 0; t <= 200000; t += 97) {
          const TimeLimits l = fractal::time_limits(clock_of(t, inc, d, 10, 2, o));
          CHECK(*l.soft >= last_soft);
          CHECK(*l.hard >= last_hard);
          last_soft = *l.soft;
          last_hard = *l.hard;
          ++steps;
        }
      }
    }
  }
  CHECK(steps > 30000);
  std::printf("  %d steps of T over 18 settings of I, D and O: neither limit ever falls as T rises\n", steps);
}

TEST(timeman_node_clock) {
  int compared = 0;
  CHECK_EQ(fractal::ms_to_nodes(1500, 1000), std::uint64_t{1500000});
  CHECK_EQ(fractal::ms_to_nodes(0, 1000), std::uint64_t{0});
  CHECK_EQ(fractal::ms_to_nodes(-5, 1000), std::uint64_t{0});
  CHECK_EQ(fractal::ms_to_nodes(7, 0), std::uint64_t{7});  // n clamped to 1
  CHECK_EQ(fractal::ms_to_nodes(std::numeric_limits<std::int64_t>::max(), std::numeric_limits<std::int64_t>::max()),
           static_cast<std::uint64_t>(fractal::kMaxClockMs) * static_cast<std::uint64_t>(fractal::kMaxNodestime));
  compared += 5;
  CHECK_EQ(fractal::nodes_to_ms(1500000, 1000), std::int64_t{1500});
  CHECK_EQ(fractal::nodes_to_ms(1999, 1000), std::int64_t{1});  // rounded down
  CHECK_EQ(fractal::nodes_to_ms(999, 1000), std::int64_t{0});
  CHECK_EQ(fractal::nodes_to_ms(std::numeric_limits<std::uint64_t>::max(), 1), std::numeric_limits<std::int64_t>::max());
  compared += 4;
  CHECK_EQ(fractal::nodes_per_second(5000, 2), std::uint64_t{2500000});
  CHECK_EQ(fractal::nodes_per_second(5000, 0), std::uint64_t{5000000});  // ms at least 1
  CHECK_EQ(fractal::nodes_per_second(1, 3), std::uint64_t{333});
  CHECK_EQ(fractal::nodes_per_second(std::numeric_limits<std::uint64_t>::max(), 1), std::numeric_limits<std::uint64_t>::max());
  CHECK_EQ(fractal::nodes_per_second(std::numeric_limits<std::uint64_t>::max(), fractal::kMaxClockMs),
           std::uint64_t{(std::numeric_limits<std::uint64_t>::max() / (std::uint64_t{1} << 40)) * 1000 +
                         (std::numeric_limits<std::uint64_t>::max() % (std::uint64_t{1} << 40)) * 1000 / (std::uint64_t{1} << 40)});
  compared += 5;
  // Under the node clock, nps of nodes and nodes_to_ms(nodes) is about n x 1,000 and the same
  // number on every run: nodes 123,456 at n 1,000 -> 123 ms -> 1,003,707 nps.
  CHECK_EQ(fractal::nodes_per_second(123456, fractal::nodes_to_ms(123456, 1000)), std::uint64_t{1003707});
  ++compared;
  CHECK_EQ(compared, 15);
  std::printf("  %d conversions of the node clock: ms to nodes, nodes to ms rounded down, nps exact and saturating\n", compared);
}

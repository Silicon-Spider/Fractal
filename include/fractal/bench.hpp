// Fractal - include/fractal/bench.hpp
//
// The positions of `bench` (docs/SPEC.md 11, NE4; 12.1, NM16; step 9 of spec 14.2, its second
// piece): a fixed set of positions held in the source as the arguments of 5DUCI's `position`,
// and the bench's default limits. The command itself is the command loop's
// (include/fractal/protocol.hpp, "Bench"). Data only: nothing here calls the engine or the search.
//
// New code written for Fractal, from the spec's text and the session's design brief. The
// positions are the starts of the sixteen named set-ups (t5d/variants.hpp, written by
// notation.hpp's write_position), then eight positions from games of the repository's
// t0database (data/t0database, MIT, "Copyright (c) 2022 MageOChicken"), each the game's record
// (data/t0database/to_5dpgn.py's t0db-NNNN.5dpgn, NNNN the row's GameNum) replayed by the rules
// engine's 5dpgn reader for a fixed number of turns and written by write_position. Each entry
// names its record and its turn count. Every position is a turn start.
//
// THE DEFINITIONS, in this file's words.
//
// A BENCH POSITION: a name, where it comes from, and the arguments of `position` (the text after
// the word) that give it. The table's order is the bench's order, and changing the table, like
// changing the search or the net, changes the bench's signature, which is then recorded again
// on purpose (tools/check_bench.py --record).
//
// THE DEFAULT LIMITS: kBenchNodes nodes a position and no depth limit (the deepening runs until
// the node limit or a proven result ends it). One thread and Hash kBenchHashMiB MiB
// (protocol.hpp) always; never a clock.

#ifndef FRACTAL_BENCH_HPP
#define FRACTAL_BENCH_HPP

#include <cstdint>
#include <span>
#include <string_view>

namespace fractal {

struct BenchPosition {
  std::string_view name;
  std::string_view source;
  /// The arguments of `position`: parse_position's input.
  std::string_view arguments;
};

/// The bench's positions, in the bench's order (header comment).
std::span<const BenchPosition> bench_positions() noexcept;

/// Nodes a position, by default (header comment, "The default limits").
inline constexpr std::uint64_t kBenchNodes = 5000;

}  // namespace fractal

#endif  // FRACTAL_BENCH_HPP

// tools/bench/searchcheck_rules.hpp - three rules of fractal-searchcheck
// (tools/bench/fractal_searchcheck.cpp, whose header comment states them), as functions a test
// can call: a whole number read from an option's text, the tool's exit status from its findings
// and --expect, and check 6's reason why a position whose facts show a capture yields no capture
// turn under the quiescence scorer (docs/SPEC.md 6.2; include/fractal/search.hpp, "The horizon"
// and "What it costs"). Held by tests/test_search_quiescence.cpp.
//
// New code, written for Fractal from the spec's text and the tool's own. It reads the copied
// engine through its public headers, holds no rule of the game, and calls neither per-move exact
// legality in a search nor the unbudgeted verdict functions: t5d::legal_moves here is a check
// tool's question about one position, as the tool asks it.

#ifndef FRACTAL_TOOLS_BENCH_SEARCHCHECK_RULES_HPP
#define FRACTAL_TOOLS_BENCH_SEARCHCHECK_RULES_HPP

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "fractal/relations.hpp"
#include "fractal/search.hpp"
#include "t5d/movegen.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"

namespace fractal_searchcheck {

// `text` as a whole number of type T from `least` to `most`, the whole text read; anything else
// throws std::invalid_argument naming `flag`.
template <class T>
T whole_number(std::string_view flag, std::string_view text, T least, T most) {
  T v{};
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (ec != std::errc{} || end != text.data() + text.size() || v < least || v > most) {
    throw std::invalid_argument(std::string(flag) + " wants a whole number from " + std::to_string(least) + " to " + std::to_string(most) +
                                ", not '" + std::string(text) + "'");
  }
  return v;
}

// --expect's value: a whole number from 0 to 2^64 - 1.
inline std::uint64_t read_expect(std::string_view text) { return whole_number<std::uint64_t>("--expect", text, 0, ~std::uint64_t{0}); }

// The tool's exit status after a run: 1 when there is any finding, or when --expect was given
// and the checksum differs from it; 0 otherwise. A matching checksum never clears a finding.
inline int exit_status(std::size_t findings, std::optional<std::uint64_t> expected, std::uint64_t checksum) noexcept {
  if (findings > 0) return 1;
  if (expected && *expected != checksum) return 1;
  return 0;
}

// The run's closing: the findings line the tool prints, the line on --expect (none without it) and
// the exit status, made from the findings' count given once, so that the count printed and the
// status cannot disagree.
struct Closing {
  std::string findings_line;
  std::string expect_line;
  int status = 0;
};

inline Closing closing(std::size_t findings, std::optional<std::uint64_t> expected, std::uint64_t checksum) {
  Closing c;
  c.findings_line = "findings: " + std::to_string(findings);
  if (expected) {
    c.expect_line = *expected == checksum ? "checksum as expected: " + std::to_string(*expected)
                                          : "CHECKSUM DIFFERS: expected " + std::to_string(*expected) + ", this run " + std::to_string(checksum);
  }
  c.status = exit_status(findings, expected, checksum);
  return c;
}

// Check 6's three reasons.
inline constexpr const char* kRefusedByExchangeTest = "quiescence: no capture turn yielded: every capture refused by the exchange test";
inline constexpr const char* kNoLegalCapture = "quiescence: no capture turn yielded: no capture is a legal move";
inline constexpr const char* kDesignatedMoveBound =
    "quiescence: no capture turn yielded: a legal capture, no capture turn (at most the designated move's cost)";

// Why a position whose facts show a capture yields no capture turn under the quiescence scorer:
// the generator made with the exchange test off yields a capture turn first (a sum of C or more),
// so the exchange test refused every capture; else no capture is a legal single move
// (t5d::legal_moves); else some is, and no turn holds one: at most the designated move's cost.
// `moves` are the position's pseudo-legal moves, `facts` its relation facts under `scope`, and
// `opponent` the mover's opponent; `b` is the generator's budget.
inline const char* no_capture_turn_why(const t5d::GameState& s, const fractal::OrderingValues& ordering, const t5d::MoveList& moves,
                                       const std::vector<fractal::RelationFact>& facts, t5d::Colour opponent, fractal::RelationScope scope,
                                       const t5d::SearchBudget& b) {
  const fractal::OptionScorer unfiltered(s, ordering, std::span<const t5d::Move>(moves), fractal::defended_squares(facts, opponent, scope), false);
  if (unfiltered.fits()) {
    t5d::TurnGenerator gen(s, unfiltered, t5d::TurnUnit::Successors, b);
    const std::optional<t5d::GeneratedTurn> t = gen.next();
    if (t) {
      const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
      if (sum && *sum >= unfiltered.layout().capture) return kRefusedByExchangeTest;
    }
  }
  t5d::MoveList legal;
  t5d::legal_moves(s, legal);
  if (std::none_of(legal.begin(), legal.end(), [](const t5d::Move& m) { return m.capture(); })) return kNoLegalCapture;
  return kDesignatedMoveBound;
}

}  // namespace fractal_searchcheck

#endif  // FRACTAL_TOOLS_BENCH_SEARCHCHECK_RULES_HPP

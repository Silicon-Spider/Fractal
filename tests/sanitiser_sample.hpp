// tests/sanitiser_sample.hpp - the sample the search's suites take in a sanitiser build
// (docs/gates/G1c-quiescence.md, "The suite under the sanitisers", ruling 41; the sixth and
// seventh delegates' decisions), shared by the search's suites that sweep lists of positions
// (tests/test_search_quiescence.cpp first).
//
// New code, written for Fractal: moved here from tests/test_search_quiescence.cpp, where it was
// first written, when a second suite (the heuristics piece's, G1c's step 8) came to need the
// same sample. What a header needs was added: each function is inline (one
// full-sample switch read once for the whole runner), and the names live in namespace
// fractal_search_test beside tests/search_reference.hpp's. Nothing it does changed. It implements
// no rule.

#ifndef FRACTAL_TESTS_SANITISER_SAMPLE_HPP
#define FRACTAL_TESTS_SANITISER_SAMPLE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "search_reference.hpp"
#include "test_framework.hpp"

namespace fractal_search_test {

// ---- the sample under a sanitiser ------------------------------------------------------------------
//
// THE ONE HELPER. In a build under CMake's FRACTAL_SANITIZE (address, undefined or thread:
// CMakeLists.txt defines FRACTAL_SANITIZED there) the sweeps of the search's suites take a sample,
// and every other build takes everything:
//  - the sweeps over the long lists of positions take every kSanitiserStride-th position from the
//    first, and the positions named by index beside the call;
//  - the quiescence suite's determinism sweep takes all six of its positions and both unlimited
//    searches of each in every build, and in a sanitiser build every kSanitiserLimitStride-th of the
//    node limits the other builds take, from the first;
//  - NE4 (the quiescence suite's case on every kernel path) takes every kSanitiserNe4Stride-th of
//    its ten positions, from the first, each under its four settings on every path.
// Every case of a suite runs in every build; only these sweeps thin, and only through sampled(), so
// that a search for its name lists them all. What the sample keeps:
//  - every assertion that a kind of node was reached holds in every build, the sample's included: a
//    position the stride would miss a kind on is added to the sample by its index, with that kind
//    named in a comment beside it;
//  - a floor on the sample's size is floor_of(the Release figure, the sample's): the Release figure
//    wherever everything is taken, and a stated number for the sample, measured and set a little below
//    what the sample gives;
//  - each thinned sweep prints "n of m positions (a sanitiser build)" or "n of m node limits (a
//    sanitiser build)", and the extras it took.
// THE FULL SAMPLE: in a sanitiser build the environment variable FRACTAL_FULL_SAMPLE=1 makes every
// sweep take every position and every node limit, and hold the Release floors ("m of m ... (a
// sanitiser build, the full sample)"). It can only enlarge the sample. It is read inside the #if below
// and nowhere else, so a build without FRACTAL_SANITIZED never reads it; such a build takes everything,
// and a sweep that thinned there would fail its case (sampled). The case
// quiescence_the_sanitiser_sample_by_index_stride_and_extras (tests/test_search_quiescence.cpp) holds
// sample_indices() to hand-written indices in every build, prints the three constants and the build's
// kind in one line, and reads this header and the sweeping suites' sources: the definition, the
// build's kind and the full-sample switch are named only in this header's block, in that case and in
// a counted set of lines of each suite, and the environment is read once, here.
#if defined(FRACTAL_SANITIZED)
inline constexpr bool kSanitiserBuild = true;
inline bool full_sample_asked() {
  const char* v = std::getenv("FRACTAL_FULL_SAMPLE");
  return v != nullptr && std::strcmp(v, "1") == 0;
}
#else
inline constexpr bool kSanitiserBuild = false;
#endif
// The sample's size. The seventh delegate's condition 9 gives three settings for the last two (one node
// limit in 4, 6 or 8; NE4's positions 0, 2, 4, 6, 8, or 0, 3, 6, 9, or 0, 4, 8): this is setting 2, the
// first whose pre-estimate put the scalar-path job at or under 2,400 s (docs/gates/G1c-quiescence.md).
inline constexpr std::size_t kSanitiserStride = 16;      // the long lists of positions
inline constexpr std::size_t kSanitiserLimitStride = 6;  // the determinism sweep's node limits
inline constexpr std::size_t kSanitiserNe4Stride = 3;    // NE4's ten positions

// Whether this run's sweeps take everything: always in a build without FRACTAL_SANITIZED; in a
// sanitiser build, only under FRACTAL_FULL_SAMPLE=1.
inline bool every_position() {
#if defined(FRACTAL_SANITIZED)
  static const bool full = full_sample_asked();
  return full;
#else
  return true;
#endif
}

// The indices of a list of `length` a sweep takes, in increasing order, each once: every one when
// `full`; else every `stride`-th from the first (0, stride, 2 x stride, ...) and the `extras`. Pure.
// Throws std::invalid_argument for a stride of 0, and for extras out of the list or not in strictly
// increasing order.
inline std::vector<std::size_t> sample_indices(std::size_t length, std::size_t stride, std::span<const std::size_t> extras, bool full) {
  if (stride == 0) throw std::invalid_argument("sample_indices: a stride of 0");
  for (std::size_t k = 0; k < extras.size(); ++k) {
    if (extras[k] >= length) throw std::invalid_argument("sample_indices: an extra index past the list's end");
    if (k > 0 && extras[k] <= extras[k - 1]) throw std::invalid_argument("sample_indices: extras not in strictly increasing order");
  }
  std::vector<std::size_t> out;
  for (std::size_t i = 0; i < length; ++i) {
    if (full || i % stride == 0 || std::find(extras.begin(), extras.end(), i) != extras.end()) out.push_back(i);
  }
  return out;
}

// A floor on what a sweep counted: `every` where everything is taken, `sample` where a sample is.
inline std::size_t floor_of(std::size_t every, std::size_t sample) { return every_position() ? every : sample; }

// The elements of `all` a sweep takes in this build at `stride` (sample_indices, above), printed in a
// sanitiser build as "n of m <unit>". The extras are validated in every build and take part only in a
// sanitiser build's sample. A build without the definition that thins fails the case.
template <class T, class Name>
std::vector<T> sampled_by(const std::vector<T>& all, std::size_t stride, const char* what, const char* unit, std::initializer_list<std::size_t> extras,
                          Name name_of) {
  const std::span<const std::size_t> extra_list(extras.begin(), extras.size());
  const std::vector<std::size_t> picked = sample_indices(all.size(), stride, extra_list, every_position());
  std::vector<T> out;
  for (const std::size_t i : picked) out.push_back(all[i]);
  if (kSanitiserBuild) {
    std::printf("  %s: %zu of %zu %s (a sanitiser build%s)\n", what, out.size(), all.size(), unit, every_position() ? ", the full sample" : "");
    if (!every_position()) {
      for (const std::size_t e : extras) {
        if (e % stride != 0) std::printf("    and by its index %zu: %s\n", e, name_of(all[e]).c_str());
      }
    }
  }
  if (!kSanitiserBuild && out.size() != all.size()) {
    t5d_test::record_failure(__FILE__, __LINE__, what + std::string(": a sample thinned outside a sanitiser build"));
  }
  return out;
}

// The positions of a sweep over a list, at `stride` (kSanitiserStride unless the case says).
inline std::vector<Pos> sampled(const std::vector<Pos>& all, const char* what, std::initializer_list<std::size_t> extras = {},
                                std::size_t stride = kSanitiserStride) {
  return sampled_by(all, stride, what, "positions", extras, [](const Pos& p) { return p.name; });
}

// The node limits of the determinism sweep, at kSanitiserLimitStride.
inline std::vector<std::uint64_t> sampled(const std::vector<std::uint64_t>& limits, const char* what, std::initializer_list<std::size_t> extras = {}) {
  return sampled_by(limits, kSanitiserLimitStride, what, "node limits", extras, [](std::uint64_t n) { return std::to_string(n); });
}

// ---- the end of the sample's helper: the only lines of this header that name the definition -------------

}  // namespace fractal_search_test

#endif  // FRACTAL_TESTS_SANITISER_SAMPLE_HPP

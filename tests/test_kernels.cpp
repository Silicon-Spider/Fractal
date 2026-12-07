// tests/test_kernels.cpp - the tests of the integer pipeline's kernels and their paths
// (include/fractal/kernels.hpp; spec 8.4; NM4).
//
// New code, written for Fractal, from the kernels' definitions in kernels.hpp. It takes no
// test or test input from any other implementation.
//
//  - Every kernel of every supported path, the scalar path included, against a PLAIN LOOP
//    written here in 64-bit arithmetic (sharing no code with the library: its own wrap, its
//    own floor division, its own clip), and against the scalar kernel: on seeded random
//    inputs and on the extremes - bytes at 0 and 127, weights at -127 and 127, accumulators
//    at -32,768 and 32,767 so that wrapping shows, every shift each type allows, values at
//    each clip edge (-1, 0, 127, 128 after the shift), 32-bit sums at the largest magnitudes
//    the net's validation allows, a role's sum over 600 boards of all-127 vectors, and
//    inputs with exactly one non-zero element at every position of the first head layer's
//    input and of each dense layer's. Each case is compared on its own and named in a
//    failure, so that one right answer cannot hide another's absence.
//  - Dispatch: the scalar path is always supported; best_path() is the widest supported;
//    a path not supported is refused by kernels() and by an Evaluator; each table is its
//    path's; FRACTAL_SIMD overrides the default and a bad value is refused.
//  - On an x86-64 or AArch64 build a SIMD path must be compiled and supported: a broken
//    detection fails here, it does not pass as "nothing to test".
//  - The feature check agrees with the compiler's own (__builtin_cpu_supports) on x86.
//  - kernels_report_the_paths prints what this build and machine have, for CI's logs.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "fractal/evaluator.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "test_framework.hpp"

using fractal::Kernels;
using fractal::Path;

namespace {

using I64 = std::int64_t;

constexpr std::size_t kPiece = 256;
constexpr std::size_t kRelation = 128;
constexpr std::size_t kSmall = 32;
constexpr std::size_t kHeadIn = 2944;
constexpr std::size_t kVector = 176;
constexpr std::size_t kPieceRows = 300;     // rows of the test piece table
constexpr std::size_t kRelationRows = 300;  // rows of the test relation table
constexpr I64 kLastPieceRow = static_cast<I64>(kPieceRows) - 1;
constexpr I64 kLastRelationRow = static_cast<I64>(kRelationRows) - 1;

static_assert(kPiece == fractal::kKernelPieceWidth && kRelation == fractal::kKernelRelationWidth &&
              kSmall == fractal::kKernelEmbedding && kHeadIn == fractal::kKernelHeadInputs &&
              kVector == fractal::kKernelVector);

// ---- the paths -----------------------------------------------------------------------------

const std::array<Path, 4> kAll = {Path::Scalar, Path::Avx2, Path::Avx512, Path::Neon};

// Every supported path, the scalar one first.
std::vector<Path> paths() {
  std::vector<Path> out;
  for (const Path p : kAll) {
    if (fractal::supported(p)) out.push_back(p);
  }
  return out;
}

std::string name(Path p) { return fractal::path_name(p); }

// ---- inputs ---------------------------------------------------------------------------------

// splitmix64, seeded: the same inputs on every platform.
struct Random {
  std::uint64_t s;
  explicit Random(std::uint64_t seed) : s(seed) {}
  std::uint64_t next() {
    std::uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }
  // Uniform in lo..hi, inclusive.
  I64 in(I64 lo, I64 hi) { return lo + static_cast<I64>(next() % static_cast<std::uint64_t>(hi - lo + 1)); }
  // A weight in -127..127, never zero.
  std::int8_t weight() {
    const I64 w = in(1, 127);
    return static_cast<std::int8_t>(next() % 2 == 0 ? w : -w);
  }
};

// ---- the plain loops (64-bit, sharing nothing with the library) ----------------------------

std::int16_t wrap(I64 x) {
  I64 m = x % 65536;
  if (m < 0) m += 65536;
  return static_cast<std::int16_t>(m >= 32768 ? m - 65536 : m);
}
I64 floor_shift(I64 x, int s) {
  const I64 d = I64{1} << s;
  I64 q = x / d;
  if (x % d != 0 && x < 0) --q;
  return q;
}
std::uint8_t clip_of(I64 x) { return static_cast<std::uint8_t>(x < 0 ? 0 : x > 127 ? 127 : x); }
std::int32_t to32(I64 x) {
  if (x < std::numeric_limits<std::int32_t>::min() || x > std::numeric_limits<std::int32_t>::max()) {
    throw std::logic_error("a test sum outside 32 bits: the inputs break validation's bound");
  }
  return static_cast<std::int32_t>(x);
}

// The largest value head input i may take (net.hpp's head_input_max, worked again here):
// 127 at a role's max, 8,191 elsewhere.
I64 head_max(std::size_t i) {
  const std::size_t j = i % 1472;
  if (j >= 1408) return 8191;
  return (j % 352) < 176 ? 8191 : 127;
}

// ---- comparing ------------------------------------------------------------------------------

// Records a failure naming the kernel, the path, the case and the first differing element.
template <class T>
bool same(const std::vector<T>& got, const std::vector<T>& want, const std::string& what) {
  for (std::size_t i = 0; i < want.size(); ++i) {
    if (got[i] != want[i]) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               what + ": element " + std::to_string(i) + " is " + std::to_string(I64{got[i]}) +
                                   ", should be " + std::to_string(I64{want[i]}));
      return false;
    }
  }
  return true;
}

// ---- 1. piece_update ------------------------------------------------------------------------

struct PieceTable {
  std::vector<std::int16_t> rows;  // kPieceRows x 256
  PieceTable() : rows(kPieceRows * kPiece) {
    Random r(11);
    for (std::size_t row = 0; row < kPieceRows; ++row) {
      for (std::size_t c = 0; c < kPiece; ++c) {
        std::int16_t v = 0;
        switch (row) {
          case 0: v = 1; break;
          case 1: v = 32767; break;
          case 2: v = -32768; break;
          case 3: v = -1; break;
          case 4: v = static_cast<std::int16_t>(static_cast<I64>(c) * 129 - 16000); break;  // distinct by column
          default: v = static_cast<std::int16_t>(r.in(-32768, 32767));
        }
        rows[row * kPiece + c] = v;
      }
    }
  }
};
const PieceTable& piece_table() {
  static const PieceTable t;
  return t;
}

std::vector<std::int16_t> piece_plain(const std::vector<std::int16_t>& acc, const std::vector<std::int32_t>& add,
                                      const std::vector<std::int32_t>& sub) {
  const std::vector<std::int16_t>& t = piece_table().rows;
  std::vector<std::int16_t> out(kPiece);
  for (std::size_t c = 0; c < kPiece; ++c) {
    I64 x = acc[c];
    for (const std::int32_t r : add) x += t[static_cast<std::size_t>(r) * kPiece + c];
    for (const std::int32_t r : sub) x -= t[static_cast<std::size_t>(r) * kPiece + c];
    out[c] = wrap(x);
  }
  return out;
}

std::vector<std::int16_t> piece_run(const Kernels& k, std::vector<std::int16_t> acc, const std::vector<std::int32_t>& add,
                                    const std::vector<std::int32_t>& sub) {
  k.piece_update(acc.data(), piece_table().rows.data(), add.data(), add.size(), sub.data(), sub.size());
  return acc;
}

struct PieceCase {
  std::string name;
  std::vector<std::int16_t> acc;
  std::vector<std::int32_t> add;
  std::vector<std::int32_t> sub;
};

std::vector<PieceCase> piece_cases() {
  std::vector<PieceCase> out;
  Random r(21);
  const auto filled = [](std::int16_t v) { return std::vector<std::int16_t>(kPiece, v); };
  std::vector<std::int16_t> mixed(kPiece);
  for (std::size_t c = 0; c < kPiece; ++c) mixed[c] = static_cast<std::int16_t>(r.in(-32768, 32767));
  out.push_back({"32,767 plus 1 wraps to -32,768", filled(32767), {0}, {}});
  out.push_back({"-32,768 minus 1 wraps to 32,767", filled(-32768), {}, {0}});
  out.push_back({"-32,768 plus -32,768, and 32,767 rows", filled(-32768), {2, 1, 1, 2}, {}});
  out.push_back({"32,767 minus -32,768 rows", filled(32767), {}, {2, 2, 1}});
  out.push_back({"no rows", mixed, {}, {}});
  out.push_back({"one row added", mixed, {7}, {}});
  out.push_back({"one row taken off", mixed, {}, {7}});
  out.push_back({"a row added and taken off", mixed, {9}, {9}});
  out.push_back({"distinct columns, added then taken off twice", mixed, {4}, {4, 4}});
  for (int t = 0; t < 6; ++t) {
    PieceCase c{"random " + std::to_string(t), {}, {}, {}};
    c.acc.resize(kPiece);
    for (auto& x : c.acc) x = static_cast<std::int16_t>(r.in(-32768, 32767));
    const auto n_add = static_cast<std::size_t>(r.in(0, 12));
    const auto n_sub = static_cast<std::size_t>(r.in(0, 12));
    for (std::size_t i = 0; i < n_add; ++i) c.add.push_back(static_cast<std::int32_t>(r.in(0, kLastPieceRow)));
    for (std::size_t i = 0; i < n_sub; ++i) c.sub.push_back(static_cast<std::int32_t>(r.in(0, kLastPieceRow)));
    out.push_back(c);
  }
  PieceCase most{"128 rows on and 128 off", mixed, {}, {}};
  for (int i = 0; i < 128; ++i) {
    most.add.push_back(static_cast<std::int32_t>(r.in(0, kLastPieceRow)));
    most.sub.push_back(static_cast<std::int32_t>(r.in(0, kLastPieceRow)));
  }
  out.push_back(most);
  return out;
}

// ---- 2. relation_add -----------------------------------------------------------------------

struct RelationTable {
  std::vector<std::int8_t> rows;  // kRelationRows x 128
  RelationTable() : rows(kRelationRows * kRelation) {
    Random r(12);
    for (std::size_t row = 0; row < kRelationRows; ++row) {
      for (std::size_t c = 0; c < kRelation; ++c) {
        std::int8_t v = 0;
        switch (row) {
          case 0: v = 1; break;
          case 1: v = 127; break;
          case 2: v = -128; break;
          case 3: v = -1; break;
          case 4: v = static_cast<std::int8_t>(static_cast<int>(c) - 64); break;  // distinct by column
          default: v = static_cast<std::int8_t>(r.in(-128, 127));
        }
        rows[row * kRelation + c] = v;
      }
    }
  }
};
const RelationTable& relation_table() {
  static const RelationTable t;
  return t;
}

std::vector<std::int16_t> relation_plain(const std::vector<std::int16_t>& acc, const std::vector<std::int32_t>& rows) {
  const std::vector<std::int8_t>& t = relation_table().rows;
  std::vector<std::int16_t> out(kRelation);
  for (std::size_t c = 0; c < kRelation; ++c) {
    I64 x = acc[c];
    for (const std::int32_t r : rows) x += t[static_cast<std::size_t>(r) * kRelation + c];
    out[c] = wrap(x);
  }
  return out;
}

std::vector<std::int16_t> relation_run(const Kernels& k, std::vector<std::int16_t> acc, const std::vector<std::int32_t>& rows) {
  k.relation_add(acc.data(), relation_table().rows.data(), rows.data(), rows.size());
  return acc;
}

// ---- 4, 5. dense layers ----------------------------------------------------------------------

struct Dense {
  std::size_t inputs = 0;
  std::size_t outputs = 0;
  std::vector<std::int8_t> w;     // outputs x inputs
  std::vector<std::int32_t> bias;  // outputs
};

// out[j] = bias[j] + sum w x in, in 64 bits, required inside 32.
template <class In>
std::vector<std::int32_t> dense_plain(const Dense& d, const std::vector<In>& in) {
  std::vector<std::int32_t> out(d.outputs);
  for (std::size_t j = 0; j < d.outputs; ++j) {
    I64 s = d.bias[j];
    for (std::size_t i = 0; i < d.inputs; ++i) s += I64{d.w[j * d.inputs + i]} * I64{in[i]};
    out[j] = to32(s);
  }
  return out;
}

// Validation's bound for a dense layer (net.hpp): bias + the positive weights at the largest
// inputs, and bias + the negative ones, inside 32 bits; every partial sum then is.
bool within_validation(const Dense& d, const std::vector<I64>& largest) {
  for (std::size_t j = 0; j < d.outputs; ++j) {
    I64 hi = d.bias[j];
    I64 lo = d.bias[j];
    for (std::size_t i = 0; i < d.inputs; ++i) {
      const I64 w = d.w[j * d.inputs + i];
      (w > 0 ? hi : lo) += w * largest[i];
    }
    if (hi > std::numeric_limits<std::int32_t>::max() || lo < std::numeric_limits<std::int32_t>::min()) return false;
  }
  return true;
}

Dense random_dense(std::size_t inputs, std::size_t outputs, Random& r, I64 bias_magnitude) {
  Dense d{inputs, outputs, std::vector<std::int8_t>(inputs * outputs), std::vector<std::int32_t>(outputs)};
  for (auto& w : d.w) w = r.weight();
  for (auto& b : d.bias) b = static_cast<std::int32_t>(r.in(-bias_magnitude, bias_magnitude));
  return d;
}

// Every weight `w`; each bias put where the sum of every weight times the largest input lands
// exactly on `edge` (INT32_MAX or INT32_MIN).
Dense extreme_dense(std::size_t inputs, std::size_t outputs, std::int8_t w, I64 edge, const std::vector<I64>& largest) {
  Dense d{inputs, outputs, std::vector<std::int8_t>(inputs * outputs, w), std::vector<std::int32_t>(outputs)};
  I64 total = 0;
  for (std::size_t i = 0; i < inputs; ++i) total += I64{w} * largest[i];
  for (auto& b : d.bias) b = to32(edge - total);
  return d;
}

std::vector<std::int32_t> dense_run(const Kernels& k, const Dense& d, const std::vector<std::uint8_t>& in) {
  std::vector<std::int32_t> out(d.outputs);
  if (d.inputs == kPiece && d.outputs == kSmall) {
    k.dense_256_32(out.data(), d.w.data(), d.bias.data(), in.data());
  } else if (d.inputs == kSmall && d.outputs == kSmall) {
    k.dense_32_32(out.data(), d.w.data(), d.bias.data(), in.data());
  } else if (d.inputs == kSmall && d.outputs == 1) {
    out[0] = k.dense_32_1(d.w.data(), d.bias[0], in.data());
  } else {
    throw std::logic_error("no dense kernel of that shape");
  }
  return out;
}

std::vector<std::int32_t> head_run(const Kernels& k, const Dense& d, const std::vector<std::uint16_t>& in, bool skip) {
  std::vector<std::int32_t> out(kSmall);
  (skip ? k.head1 : k.head1_all_blocks)(out.data(), d.w.data(), d.bias.data(), in.data());
  return out;
}

// ---- 7. pool --------------------------------------------------------------------------------

struct PoolState {
  std::vector<std::uint16_t> sums = std::vector<std::uint16_t>(kVector);
  std::vector<std::uint16_t> maxes = std::vector<std::uint16_t>(kVector);
};

void pool_plain(PoolState& s, const std::vector<std::uint8_t>& vec) {
  for (std::size_t c = 0; c < kVector; ++c) {
    const I64 sum = I64{s.sums[c]} + I64{vec[c]};
    s.sums[c] = static_cast<std::uint16_t>(sum > 65535 ? 65535 : sum);
    if (I64{vec[c]} > I64{s.maxes[c]}) s.maxes[c] = vec[c];
  }
}

void pool_run(const Kernels& k, PoolState& s, const std::vector<std::uint8_t>& vec) { k.pool(s.sums.data(), s.maxes.data(), vec.data()); }

// ---- helpers shared by the cases ---------------------------------------------------------------

// Runs `run(k)` on every supported path and holds each to `want` (the plain loop) and to the
// scalar kernel's result, naming the kernel, path and case.
template <class T, class Run>
void every_path(const std::string& what, const std::vector<T>& want, Run run) {
  const std::vector<T> scalar = run(fractal::kernels(Path::Scalar));
  same(scalar, want, what + ", scalar path against the plain loop");
  for (const Path p : paths()) {
    if (p == Path::Scalar) continue;
    same(run(fractal::kernels(p)), scalar, what + ", " + name(p) + " path against the scalar path");
  }
}

// Sets an environment variable, or removes it for nullptr.
void set_env(const char* key, const char* value) {
#if defined(_WIN32)
  _putenv_s(key, value == nullptr ? "" : value);
#else
  if (value == nullptr) {
    unsetenv(key);
  } else {
    setenv(key, value, 1);
  }
#endif
}

// Restores FRACTAL_SIMD as it was when made.
struct SimdVariable {
  std::optional<std::string> was;
  SimdVariable() {
    const char* v = std::getenv("FRACTAL_SIMD");
    if (v != nullptr) was = v;
  }
  ~SimdVariable() { set_env("FRACTAL_SIMD", was ? was->c_str() : nullptr); }
  SimdVariable(const SimdVariable&) = delete;
  SimdVariable& operator=(const SimdVariable&) = delete;
};

int rank(Path p) {
  switch (p) {
    case Path::Avx512: return 3;
    case Path::Avx2: return 2;
    case Path::Neon: return 1;
    case Path::Scalar: return 0;
  }
  return -1;
}

}  // namespace

// ==== 1. the piece accumulator ====================================================================

TEST(kernels_piece_update_wraps_on_every_path) {
  // piece_update against the plain loop and the scalar kernel: accumulators at both ends of
  // 16 bits with rows that pass them (a saturating add stops at the end; a wrapping one
  // goes round), rows taken off as well as put on, no rows, one, random lists, 128 each way.
  for (const PieceCase& c : piece_cases()) {
    every_path("piece_update, " + c.name, piece_plain(c.acc, c.add, c.sub),
               [&](const Kernels& k) { return piece_run(k, c.acc, c.add, c.sub); });
  }
}

// ==== 2. the relation accumulator =================================================================

TEST(kernels_relation_add_sign_extends_and_wraps_on_every_path) {
  // relation_add: bytes sign-extended (a row of -128 or -1 lowers the sum; zero extension
  // would raise it by 128 or 255), the sum wrapping at both ends, no rows, one, 250 random,
  // 300 rows of 127 (38,100 past 32,767).
  Random r(31);
  const auto filled = [](std::int16_t v) { return std::vector<std::int16_t>(kRelation, v); };
  std::vector<std::int16_t> mixed(kRelation);
  for (auto& x : mixed) x = static_cast<std::int16_t>(r.in(-32768, 32767));
  struct Case {
    std::string name;
    std::vector<std::int16_t> acc;
    std::vector<std::int32_t> rows;
  };
  std::vector<Case> cases = {
      {"32,767 plus 1 wraps", filled(32767), {0}},
      {"-32,768 plus -1 wraps", filled(-32768), {3}},
      {"0 plus -128 sign-extended", filled(0), {2}},
      {"0 plus -1 sign-extended", filled(0), {3}},
      {"0 plus 127", filled(0), {1}},
      {"distinct columns", mixed, {4}},
      {"no rows", mixed, {}},
      {"300 rows of 127 wrap", filled(0), std::vector<std::int32_t>(300, 1)},
      {"300 rows of -128 wrap", filled(0), std::vector<std::int32_t>(300, 2)},
  };
  Case many{"250 random rows", mixed, {}};
  for (int i = 0; i < 250; ++i) many.rows.push_back(static_cast<std::int32_t>(r.in(0, kLastRelationRow)));
  cases.push_back(many);
  for (const Case& c : cases) {
    every_path("relation_add, " + c.name, relation_plain(c.acc, c.rows),
               [&](const Kernels& k) { return relation_run(k, c.acc, c.rows); });
  }
}

// ==== 3. the 16-bit clip ==========================================================================

TEST(kernels_clip16_every_value_and_shift_on_every_path) {
  // clip16_256 and clip16_128 over every 16-bit value, in order (each vector a run of
  // consecutive values, so that a lane out of place shows), at every shift 0..15.
  for (int shift = 0; shift <= 15; ++shift) {
    for (const std::size_t width : {kPiece, kRelation}) {
      std::vector<std::int16_t> in(width);
      for (I64 start = -32768; start < 32768; start += static_cast<I64>(width)) {
        for (std::size_t c = 0; c < width; ++c) in[c] = static_cast<std::int16_t>(start + static_cast<I64>(c));
        std::vector<std::uint8_t> want(width);
        for (std::size_t c = 0; c < width; ++c) want[c] = clip_of(floor_shift(in[c], shift));
        const std::vector<std::uint8_t> scalar = [&] {
          std::vector<std::uint8_t> out(width);
          (width == kPiece ? fractal::kernels(Path::Scalar).clip16_256 : fractal::kernels(Path::Scalar).clip16_128)(
              out.data(), in.data(), shift);
          return out;
        }();
        const std::string what = "clip16_" + std::to_string(width) + ", shift " + std::to_string(shift) + ", from " +
                                 std::to_string(start);
        if (!same(scalar, want, what + ", scalar path against the plain loop")) return;
        for (const Path p : paths()) {
          std::vector<std::uint8_t> out(width);
          const Kernels& k = fractal::kernels(p);
          (width == kPiece ? k.clip16_256 : k.clip16_128)(out.data(), in.data(), shift);
          if (!same(out, scalar, what + ", " + name(p) + " path against the scalar path")) return;
        }
      }
    }
  }
}

TEST(kernels_clip16_at_each_edge_on_every_path) {
  // Each clip edge alone, filling a vector: for every shift, the smallest and largest
  // inputs that shift to -1, 0, 127 and 128, and the ends of 16 bits.
  for (int shift = 0; shift <= 15; ++shift) {
    std::vector<I64> values = {-32768, 32767};
    for (const I64 edge : {-1, 0, 127, 128}) {
      for (const I64 v : {edge * (I64{1} << shift), edge * (I64{1} << shift) + (I64{1} << shift) - 1}) {
        if (v >= -32768 && v <= 32767) values.push_back(v);
      }
    }
    for (const I64 v : values) {
      for (const std::size_t width : {kPiece, kRelation}) {
        const std::vector<std::int16_t> in(width, static_cast<std::int16_t>(v));
        const std::vector<std::uint8_t> want(width, clip_of(floor_shift(v, shift)));
        every_path("clip16_" + std::to_string(width) + ", shift " + std::to_string(shift) + ", every value " + std::to_string(v),
                   want, [&](const Kernels& k) {
                     std::vector<std::uint8_t> out(width);
                     (width == kPiece ? k.clip16_256 : k.clip16_128)(out.data(), in.data(), shift);
                     return out;
                   });
      }
    }
  }
}

// ==== 4. dense layers over bytes ===================================================================

TEST(kernels_dense_layers_on_every_path) {
  // dense_256_32, dense_32_32 and dense_32_1: random weights (never zero) and biases over
  // random bytes; every input 0, every input 127; every weight 127 and every weight -127 with
  // the bias that puts each sum exactly at the top or the bottom of 32 bits (the largest
  // magnitudes validation allows); alternating signs; and one input at 127 and the rest 0, at
  // every position (so that a dropped lane or block shows).
  struct Shape {
    std::size_t inputs;
    std::size_t outputs;
  };
  Random r(41);
  for (const Shape shape : {Shape{kPiece, kSmall}, Shape{kSmall, kSmall}, Shape{kSmall, 1}}) {
    const std::string kernel = "dense_" + std::to_string(shape.inputs) + "_" + std::to_string(shape.outputs);
    const std::vector<I64> largest(shape.inputs, 127);
    const auto run_case = [&](const std::string& what, const Dense& d, const std::vector<std::uint8_t>& in) {
      if (!within_validation(d, largest)) throw std::logic_error(what + ": a test layer validation refuses");
      every_path(kernel + ", " + what, dense_plain(d, in), [&](const Kernels& k) { return dense_run(k, d, in); });
    };
    for (int t = 0; t < 8; ++t) {
      const Dense d = random_dense(shape.inputs, shape.outputs, r, 1000000);
      std::vector<std::uint8_t> in(shape.inputs);
      for (auto& x : in) x = static_cast<std::uint8_t>(r.in(0, 127));
      run_case("random " + std::to_string(t), d, in);
    }
    const Dense d = random_dense(shape.inputs, shape.outputs, r, 1000000);
    run_case("every input 0", d, std::vector<std::uint8_t>(shape.inputs, 0));
    run_case("every input 127", d, std::vector<std::uint8_t>(shape.inputs, 127));
    const std::vector<std::uint8_t> top(shape.inputs, 127);
    run_case("weights 127, sums at 2^31 - 1", extreme_dense(shape.inputs, shape.outputs, 127, 2147483647, largest), top);
    run_case("weights -127, sums at -2^31", extreme_dense(shape.inputs, shape.outputs, -127, -2147483648LL, largest), top);
    Dense alternating = extreme_dense(shape.inputs, shape.outputs, 127, 0, largest);
    for (std::size_t i = 0; i < alternating.w.size(); ++i) alternating.w[i] = static_cast<std::int8_t>(i % 2 == 0 ? 127 : -127);
    for (auto& b : alternating.bias) b = 12345;
    std::vector<std::uint8_t> zigzag(shape.inputs);
    for (std::size_t i = 0; i < zigzag.size(); ++i) zigzag[i] = static_cast<std::uint8_t>(i % 3 == 0 ? 0 : 127);
    run_case("alternating weights of 127 and -127", alternating, zigzag);
    for (std::size_t i = 0; i < shape.inputs; ++i) {
      std::vector<std::uint8_t> one(shape.inputs, 0);
      one[i] = 127;
      run_case("input " + std::to_string(i) + " alone at 127", d, one);
    }
  }
}

// ==== 5. the first head layer =====================================================================

TEST(kernels_head1_on_every_path) {
  // head1 (zero blocks skipped) and head1_all_blocks: random inputs within each position's
  // range, with whole blocks and whole roles zero; every input at its largest with every
  // weight 127 or -127 and the bias that puts each sum exactly at the top or bottom of 32
  // bits; every input zero; and EXACTLY ONE non-zero input, at its largest, at every one of
  // the 2,944 positions (a skipped block, a dropped lane or a lost tail shows at one of them).
  Random r(51);
  std::vector<I64> largest(kHeadIn);
  for (std::size_t i = 0; i < kHeadIn; ++i) largest[i] = head_max(i);
  const auto run_case = [&](const std::string& what, const Dense& d, const std::vector<std::uint16_t>& in) {
    if (!within_validation(d, largest)) throw std::logic_error(what + ": a test layer validation refuses");
    const std::vector<std::int32_t> want = dense_plain(d, in);
    every_path("head1, " + what, want, [&](const Kernels& k) { return head_run(k, d, in, true); });
    every_path("head1_all_blocks, " + what, want, [&](const Kernels& k) { return head_run(k, d, in, false); });
  };
  const Dense d = random_dense(kHeadIn, kSmall, r, 1000000);
  for (int t = 0; t < 8; ++t) {
    std::vector<std::uint16_t> in(kHeadIn);
    for (std::size_t i = 0; i < kHeadIn; ++i) in[i] = static_cast<std::uint16_t>(r.in(0, largest[i]));
    // Zero some blocks of 32, and in some trials whole roles of 352, as empty roles are.
    for (std::size_t b = 0; b < kHeadIn / 32; ++b) {
      if (r.in(0, 2) == 0) {
        for (std::size_t i = 32 * b; i < 32 * b + 32; ++i) in[i] = 0;
      }
    }
    if (t % 2 == 1) {
      for (std::size_t i = 352; i < 3 * 352; ++i) in[i] = 0;
    }
    run_case("random " + std::to_string(t), random_dense(kHeadIn, kSmall, r, 100000000), in);
  }
  std::vector<std::uint16_t> top(kHeadIn);
  for (std::size_t i = 0; i < kHeadIn; ++i) top[i] = static_cast<std::uint16_t>(largest[i]);
  run_case("weights 127, sums at 2^31 - 1", extreme_dense(kHeadIn, kSmall, 127, 2147483647, largest), top);
  run_case("weights -127, sums at -2^31", extreme_dense(kHeadIn, kSmall, -127, -2147483648LL, largest), top);
  run_case("every input zero", d, std::vector<std::uint16_t>(kHeadIn, 0));
  run_case("every input at its largest", d, top);
  // One non-zero input at each position: compared position by position, the first
  // difference on each path reported.
  for (const bool skip : {true, false}) {
    const std::string kernel = skip ? "head1" : "head1_all_blocks";
    std::vector<std::uint16_t> in(kHeadIn, 0);
    for (const Path p : paths()) {
      const Kernels& k = fractal::kernels(p);
      for (std::size_t i = 0; i < kHeadIn; ++i) {
        in[i] = static_cast<std::uint16_t>(largest[i]);
        const std::vector<std::int32_t> want = dense_plain(d, in);
        const bool ok = same(head_run(k, d, in, skip), want,
                             kernel + ", " + name(p) + " path, input " + std::to_string(i) + " alone at its largest");
        in[i] = 0;
        if (!ok) break;
      }
    }
  }
}

// ==== 6. the 32-bit clip ==========================================================================

TEST(kernels_clip32_at_every_shift_on_every_path) {
  // clip32_32 at every shift 0..31: vectors of 32 different values - the smallest and
  // largest inputs that shift to -1, 0, 127 and 128, the ends of 32 bits, random values -
  // so that a lane out of place shows; and each edge alone filling a vector.
  Random r(61);
  for (int shift = 0; shift <= 31; ++shift) {
    std::vector<I64> edges = {std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()};
    for (const I64 edge : {-1, 0, 127, 128}) {
      for (const I64 v : {edge * (I64{1} << shift), edge * (I64{1} << shift) + (I64{1} << shift) - 1}) {
        if (v >= std::numeric_limits<std::int32_t>::min() && v <= std::numeric_limits<std::int32_t>::max()) edges.push_back(v);
      }
    }
    const auto run_case = [&](const std::string& what, const std::vector<std::int32_t>& in) {
      std::vector<std::uint8_t> want(kSmall);
      for (std::size_t c = 0; c < kSmall; ++c) want[c] = clip_of(floor_shift(in[c], shift));
      every_path("clip32_32, shift " + std::to_string(shift) + ", " + what, want, [&](const Kernels& k) {
        std::vector<std::uint8_t> out(kSmall);
        k.clip32_32(out.data(), in.data(), shift);
        return out;
      });
    };
    // Random values near this shift's clip window: -200 x 2^shift .. 200 x 2^shift, inside 32 bits.
    const I64 low = std::max<I64>(-(I64{200} << shift), std::numeric_limits<std::int32_t>::min());
    const I64 high = std::min<I64>(I64{200} << shift, std::numeric_limits<std::int32_t>::max());
    for (int t = 0; t < 4; ++t) {
      std::vector<std::int32_t> in(kSmall);
      for (std::size_t c = 0; c < kSmall; ++c) {
        // Edges at shifted places in each trial, random values elsewhere: near the clip
        // window, and anywhere in 32 bits.
        const std::size_t e = (c + static_cast<std::size_t>(7 * t)) % kSmall;
        if (e < edges.size()) {
          in[c] = static_cast<std::int32_t>(edges[e]);
        } else if (c % 2 == 0) {
          in[c] = static_cast<std::int32_t>(r.in(low, high));
        } else {
          in[c] = static_cast<std::int32_t>(r.in(std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()));
        }
      }
      run_case("mixed " + std::to_string(t), in);
    }
    for (const I64 v : edges) run_case("every value " + std::to_string(v), std::vector<std::int32_t>(kSmall, static_cast<std::int32_t>(v)));
  }
}

// ==== 7. pooling ==================================================================================

TEST(kernels_pool_saturates_and_takes_the_max_on_every_path) {
  // pool: random sums, maxes and vectors; a role's sum over 600 boards of all-127 vectors,
  // compared after every board (76,200 in all: it passes 65,535 and must stay there, and its
  // cap at 8,191 must be 8,191); sums at the edge of 65,535; maxes above the vector (kept)
  // and below it (replaced); vectors of distinct values (a lane out of place shows).
  Random r(71);
  const auto run_boards = [&](const std::string& what, const PoolState& start, const std::vector<std::vector<std::uint8_t>>& boards) {
    PoolState want = start;
    std::vector<PoolState> got(paths().size(), start);
    for (std::size_t b = 0; b < boards.size(); ++b) {
      pool_plain(want, boards[b]);
      for (std::size_t n = 0; n < paths().size(); ++n) {
        const Path p = paths()[n];
        pool_run(fractal::kernels(p), got[n], boards[b]);
        const std::string where = "pool, " + what + ", " + name(p) + " path, after board " + std::to_string(b + 1);
        if (!same(got[n].sums, want.sums, where + ", sums") || !same(got[n].maxes, want.maxes, where + ", maxes")) return;
      }
    }
  };
  std::vector<std::uint8_t> full(kVector, 127);
  run_boards("600 boards of 127", PoolState{}, std::vector<std::vector<std::uint8_t>>(600, full));
  {
    PoolState done;
    for (int b = 0; b < 600; ++b) pool_plain(done, full);
    CHECK_EQ(done.sums[0], std::uint16_t{65535});
    CHECK_EQ(static_cast<int>(done.sums[0] > 8191 ? 8191 : done.sums[0]), 8191);  // the cap of 76,200
  }
  PoolState edge;
  for (std::size_t c = 0; c < kVector; ++c) {
    edge.sums[c] = static_cast<std::uint16_t>(65535 - (c % 130));  // some reach 65,535 exactly, some pass it
    edge.maxes[c] = static_cast<std::uint16_t>(c % 128);
  }
  std::vector<std::uint8_t> distinct(kVector);
  for (std::size_t c = 0; c < kVector; ++c) distinct[c] = static_cast<std::uint8_t>((c * 37) % 128);
  run_boards("sums at the edge of 65,535", edge, {distinct, distinct});
  PoolState high;
  for (std::size_t c = 0; c < kVector; ++c) high.maxes[c] = 127;
  run_boards("maxes at 127, vectors below", high, {distinct});
  run_boards("maxes from zero", PoolState{}, {distinct});
  PoolState random_start;
  for (std::size_t c = 0; c < kVector; ++c) {
    random_start.sums[c] = static_cast<std::uint16_t>(r.in(0, 65535));
    random_start.maxes[c] = static_cast<std::uint16_t>(r.in(0, 127));
  }
  std::vector<std::vector<std::uint8_t>> boards(20, std::vector<std::uint8_t>(kVector));
  for (auto& b : boards) {
    for (auto& x : b) x = static_cast<std::uint8_t>(r.in(0, 127));
  }
  run_boards("random, 20 boards", random_start, boards);
}

// ==== dispatch ====================================================================================

TEST(kernels_dispatch) {
  // The scalar path is always compiled and supported; best_path() is supported and no
  // supported path is wider; each supported path's table is its own (it names its path, and
  // no two share a table or a kernel); a path not supported is refused by kernels() and by
  // an Evaluator; names round-trip.
  CHECK(fractal::compiled(Path::Scalar));
  CHECK(fractal::supported(Path::Scalar));
  const Path best = fractal::best_path();
  CHECK(fractal::supported(best));
  for (const Path p : kAll) {
    if (fractal::supported(p)) {
      CHECK(rank(p) <= rank(best));
      CHECK(fractal::compiled(p));
      CHECK_EQ(name(fractal::kernels(p).path), name(p));
    } else {
      CHECK_THROWS_AS(fractal::kernels(p), std::invalid_argument);
    }
    Path back = Path::Scalar;
    CHECK(fractal::path_named(fractal::path_name(p), back));
    CHECK_EQ(name(back), name(p));
  }
  const std::vector<Path> ps = paths();
  for (std::size_t a = 0; a < ps.size(); ++a) {
    for (std::size_t b = a + 1; b < ps.size(); ++b) {
      const Kernels& x = fractal::kernels(ps[a]);
      const Kernels& y = fractal::kernels(ps[b]);
      CHECK(&x != &y);
      CHECK(x.piece_update != y.piece_update);
      CHECK(x.head1 != y.head1);
      CHECK(x.pool != y.pool);
    }
  }
  Path unused = Path::Scalar;
  CHECK(!fractal::path_named("AVX2", unused));
  CHECK(!fractal::path_named("", unused));
  CHECK(!fractal::path_named(nullptr, unused));
  const fractal::Net net = fractal::bootstrap_net();
  for (const Path p : kAll) {
    fractal::EvaluatorOptions options;
    options.path = p;
    if (fractal::supported(p)) {
      CHECK_EQ(name(fractal::Evaluator(net, 16, options).path()), name(p));
    } else {
      CHECK_THROWS_WITH(fractal::Evaluator(net, 16, options), std::invalid_argument, "not");
    }
  }
}

TEST(kernels_fractal_simd_overrides_the_default) {
  // FRACTAL_SIMD names the default path, for default_path() and an Evaluator made without a
  // path; unset or empty, the default is best_path(); a name that is no path is refused; a
  // path named but not supported is refused when it is used. The variable is restored.
  const SimdVariable keep;
  const fractal::Net net = fractal::bootstrap_net();
  set_env("FRACTAL_SIMD", nullptr);
  CHECK_EQ(name(fractal::default_path()), name(fractal::best_path()));
  CHECK_EQ(name(fractal::Evaluator(net, 16).path()), name(fractal::best_path()));
  for (const Path p : kAll) {
    set_env("FRACTAL_SIMD", fractal::path_name(p));
    CHECK_EQ(name(fractal::default_path()), name(p));
    if (fractal::supported(p)) {
      CHECK_EQ(name(fractal::Evaluator(net, 16).path()), name(p));
      fractal::EvaluatorOptions scalar;
      scalar.path = Path::Scalar;  // an explicit path wins over the variable
      CHECK_EQ(name(fractal::Evaluator(net, 16, scalar).path()), "scalar");
    } else {
      CHECK_THROWS_AS(fractal::Evaluator(net, 16), std::invalid_argument);
    }
  }
  set_env("FRACTAL_SIMD", "sse9");
  CHECK_THROWS_WITH(fractal::default_path(), std::invalid_argument, "FRACTAL_SIMD=sse9");
  CHECK_THROWS_AS(fractal::Evaluator(net, 16), std::invalid_argument);
}

// ==== a SIMD target must have a SIMD path ===========================================================

TEST(kernels_a_simd_target_runs_a_simd_path) {
  // On an x86-64 or AArch64 build, the SIMD paths must be compiled and one must run here:
  // a build that left the files out, or a detection that reads nothing, fails here rather
  // than passing every path test with the scalar path alone.
#if defined(__x86_64__) || defined(_M_X64) || defined(__aarch64__) || defined(_M_ARM64)
  bool any = false;
  for (const Path p : kAll) any = any || (p != Path::Scalar && fractal::supported(p));
  CHECK(any);
  CHECK(fractal::best_path() != Path::Scalar);
#endif
#if defined(__x86_64__) || defined(_M_X64)
  CHECK(fractal::compiled(Path::Avx2));
  CHECK(fractal::compiled(Path::Avx512));
  CHECK(!fractal::compiled(Path::Neon));
  CHECK(fractal::cpu_features().x86);
  CHECK(fractal::cpu_features().osxsave);
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
  CHECK(fractal::compiled(Path::Neon));
  CHECK(fractal::supported(Path::Neon));
  CHECK(!fractal::compiled(Path::Avx2));
#endif
}

TEST(kernels_feature_check_agrees_with_the_compiler) {
  // On x86 the check of kernels.cpp (CPUID and XCR0, read by hand) against the compiler's
  // __builtin_cpu_supports, whose implementation reads XCR0 too (kernels.cpp's header).
#if (defined(__x86_64__) || defined(_M_X64)) && (defined(__GNUC__) || defined(__clang__))
  __builtin_cpu_init();
  const bool avx2 = __builtin_cpu_supports("avx2") != 0;
  const bool avx512 = avx2 && __builtin_cpu_supports("avx512f") != 0 && __builtin_cpu_supports("avx512bw") != 0;
  CHECK_EQ(fractal::supported(Path::Avx2), avx2);
  CHECK_EQ(fractal::supported(Path::Avx512), avx512);
#endif
}

TEST(kernels_report_the_paths) {
  // For CI's logs (.github/workflows/ci.yml runs this case on its own): the paths this build
  // compiled, those this machine runs, the best and the default, and what the x86 check read.
  std::string compiled;
  std::string supported;
  for (const Path p : kAll) {
    if (fractal::compiled(p)) compiled += " " + name(p);
    if (fractal::supported(p)) supported += " " + name(p);
  }
  const fractal::CpuFeatures& f = fractal::cpu_features();
  std::printf("kernel paths: compiled%s; supported here%s; best %s; default %s\n", compiled.c_str(), supported.c_str(),
              fractal::path_name(fractal::best_path()), fractal::path_name(fractal::default_path()));
  if (f.x86) {
    std::printf("x86 check: OSXSAVE %s, XCR0 0x%llx, the AVX2 file's features %s, the AVX-512 file's %s\n",
                f.osxsave ? "set" : "clear", static_cast<unsigned long long>(f.xcr0), f.avx2_file ? "all present" : "NOT all present",
                f.avx512_file ? "all present" : "NOT all present");
  }
  CHECK(!supported.empty());
}

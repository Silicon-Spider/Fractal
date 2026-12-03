// Fractal - include/fractal/kernels.hpp
//
// The kernels of the integer pipeline (docs/SPEC.md 8.4; NN11, NM4): the loops the
// evaluator (fractal/evaluator.hpp) spends its arithmetic in, each in a scalar form and in
// the SIMD forms of the targets 8.4 names - AVX2 and AVX-512 on x86-64, NEON on AArch64 -
// chosen at run time. Every path gives the same result as the scalar path, bit for bit, on
// every input the net's validation allows (net.hpp); tests/test_kernels.cpp holds each
// kernel of each path to the scalar one, and the scalar ones to plain loops. Step 5 of spec
// 14.2, its last part.
//
// New code written for Fractal, from the spec's text, ordinary integer arithmetic and the
// vendors' documentation of each intrinsic (src/kernels_avx2.cpp, src/kernels_avx512.cpp,
// src/kernels_neon.cpp name what each confirms). No floating point.
//
// THE KERNELS, each defined by the scalar loop it must equal. WRAPPING arithmetic keeps
// the low 16 bits as a two's-complement value; CLIP is a clamp to 0..127; x >> s is an
// arithmetic right shift, which rounds toward minus infinity. Every size is fixed to the
// net's shapes (net.hpp; kernels.cpp asserts them equal):
//  1. piece_update: acc (256 x int16) plus each table row named in `add` and minus each
//     named in `sub` (a row is 256 int16 at table + row x 256), wrapping. Any number of
//     rows, either list empty; with wrapping the order does not matter.
//  2. relation_add: acc (128 x int16) plus each table row named (a row is 128 int8 at
//     table + row x 128, each sign-extended to 16 bits), wrapping.
//  3. clip16_256, clip16_128: out[c] = clip(in[c] >> shift), 256 or 128 values, 16-bit in,
//     bytes out; shift 0..15.
//  4. dense_256_32, dense_32_32, dense_32_1: out[j] = bias[j] + sum over i of
//     w[j x inputs + i] x in[i], in 32 bits; inputs are bytes 0..127, weights int8
//     -127..127. dense_32_1 returns its one sum.
//  5. head1, head1_all_blocks: the same over the first head layer: 2,944 uint16 inputs,
//     each at most head_input_max (8,191 for a pooled sum, 127 for a max), into 32 sums.
//     head1 skips each block of 32 inputs that is all zero; head1_all_blocks reads every
//     block. They give the same sums: a block of zeros adds zero to every sum.
//  6. clip32_32: out[c] = clip(in[c] >> shift), 32 int32 in, bytes out; shift 0..31.
//  7. pool: for 176 components, sums[c] = min(sums[c] + vec[c], 65,535) (unsigned 16 bits,
//     SATURATING) and maxes[c] = max(maxes[c], vec[c]); vec is bytes 0..127.
// The 32-bit sums are exact in any order of adding. A product is a weight of at most 127 in
// magnitude times an input of at most 127 (8,191 for a pooled sum), so ANY sum of a layer's
// products, without the bias, is at most 256 x 127 x 127 = 4,129,024 in magnitude for the
// embedding, 32 x 127 x 127 for the 32-wide layers, and 127 x (the head inputs' largest
// values, 12,760,192) = 1,620,544,384 < 2^31 for the first head layer: no lane, no
// reduction of lanes and no partial sum of products leaves 32 bits, whatever the order. The
// bias is then added modulo 2^32, and the total lies in 32 bits by the net's validation
// (net.hpp), so it is the exact sum. The scalar kernels keep the reference's order (the
// bias, then the products in index order), whose every partial sum validation proves in
// range.
//
// THE PATHS. A path is COMPILED when this build holds its kernels: the scalar path always;
// AVX2 and AVX-512 in an x86-64 build with g++ or clang; NEON in an AArch64 build. It is
// SUPPORTED when it is compiled and this machine can run it: for the x86 paths, the CPU
// reports every feature the path's file is compiled with and the operating system saves
// the registers it uses (kernels.cpp, read once); NEON is part of every AArch64 processor.
// best_path() is the widest supported path. The environment variable FRACTAL_SIMD
// (scalar, avx2, avx512 or neon) overrides it as the default path, for tests and
// measurement; a value that names no path is refused.
//
// This header defines no inline function and no template, and includes only <cstddef> and
// <cstdint>: the files compiled with a wider instruction set include it, and must not emit
// any function another file could link to (src/kernels_avx2.cpp says why).

#ifndef FRACTAL_KERNELS_HPP
#define FRACTAL_KERNELS_HPP

#include <cstddef>
#include <cstdint>

namespace fractal {

/// A set of kernels: the scalar reference, or one instruction set's.
enum class Path : std::uint8_t { Scalar = 0, Avx2 = 1, Avx512 = 2, Neon = 3 };
inline constexpr int kPaths = 4;

// The shapes each kernel is fixed to (net.hpp's; kernels.cpp asserts them equal).
inline constexpr std::size_t kKernelPieceWidth = 256;     // kAccumulatorWidth
inline constexpr std::size_t kKernelRelationWidth = 128;  // kRelationWidth
inline constexpr std::size_t kKernelEmbedding = 32;       // kEmbeddingWidth, kHidden1, kHidden2
inline constexpr std::size_t kKernelHeadInputs = 2944;    // kHeadInputs
inline constexpr std::size_t kKernelHeadBlock = 32;       // inputs a block of head1's skip
inline constexpr std::size_t kKernelVector = 176;         // kBoardVectorWidth

/// The kernels of one path (the header comment defines each). Pointers into a table that
/// lives as long as the program.
struct Kernels {
  Path path;
  void (*piece_update)(std::int16_t* acc, const std::int16_t* table, const std::int32_t* add, std::size_t n_add,
                       const std::int32_t* sub, std::size_t n_sub);
  void (*relation_add)(std::int16_t* acc, const std::int8_t* table, const std::int32_t* rows, std::size_t n);
  void (*clip16_256)(std::uint8_t* out, const std::int16_t* in, int shift);
  void (*clip16_128)(std::uint8_t* out, const std::int16_t* in, int shift);
  void (*dense_256_32)(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in);
  void (*dense_32_32)(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in);
  std::int32_t (*dense_32_1)(const std::int8_t* w, std::int32_t bias, const std::uint8_t* in);
  void (*head1)(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in);
  void (*head1_all_blocks)(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in);
  void (*clip32_32)(std::uint8_t* out, const std::int32_t* in, int shift);
  void (*pool)(std::uint16_t* sums, std::uint16_t* maxes, const std::uint8_t* vec);
};

/// "scalar", "avx2", "avx512", "neon" (the FRACTAL_SIMD values).
const char* path_name(Path p) noexcept;

/// The path a name (path_name's) gives, in `out`; false for a name that is none.
bool path_named(const char* name, Path& out) noexcept;

/// Whether this build holds the path's kernels.
bool compiled(Path p) noexcept;

/// Whether the path is compiled and this machine can run it (header comment).
bool supported(Path p) noexcept;

/// The widest supported path: AVX-512, then AVX2, then NEON, then scalar.
Path best_path() noexcept;

/// FRACTAL_SIMD's path if the variable is set and not empty, else best_path(). Throws
/// std::invalid_argument for a value that names no path. The path need not be supported:
/// whoever runs it refuses it then.
Path default_path();

/// The kernels of `p`. Throws std::invalid_argument for a path that is not supported.
const Kernels& kernels(Path p);

/// What the x86 feature check read (kernels.cpp), for the logs: zero on other targets.
struct CpuFeatures {
  bool x86 = false;
  bool osxsave = false;
  std::uint64_t xcr0 = 0;       // XCR0, when OSXSAVE is set
  bool avx2_file = false;       // every feature src/kernels_avx2.cpp is compiled with, and the OS state
  bool avx512_file = false;     // likewise for src/kernels_avx512.cpp
};
const CpuFeatures& cpu_features() noexcept;

}  // namespace fractal

#endif  // FRACTAL_KERNELS_HPP

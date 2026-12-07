// Fractal - src/kernels_avx512.cpp
//
// The AVX-512 kernels of include/fractal/kernels.hpp, each written from the scalar loop it
// replaces (src/kernels_scalar.cpp) and from Intel's documentation of each intrinsic: the
// Intel Intrinsics Guide, version 3.6.9 (12 July 2024, the offline edition of
// https://www.intel.com/content/www/us/en/docs/intrinsics-guide/index.html). Beside each
// intrinsic's first use in this file is what its entry says that this file relies on, with
// the CPUID feature it names. Every kernel equals the scalar one bit for bit on every input
// the net's validation allows; why is said beside each.
//
// New code written for Fractal. No floating point. No other engine's code was consulted.
//
// THIS FILE IS COMPILED WITH -mavx512f -mavx512bw (CMakeLists.txt) AND NO OTHER FILE IS:
// AVX512F for the 512-bit registers, loads, 32-bit arithmetic, the reductions and the
// narrowing of 32-bit values; AVX512BW for every 8- and 16-bit operation on 512-bit
// registers. The two flags also enable AVX2 and what it implies, and this file uses AVX2's
// 256-bit operations where a layer is 32 bytes wide. As src/kernels_avx2.cpp explains, the
// compiler may use those instructions anywhere in this file, so it uses no standard-library
// template or inline function, gives every helper internal linkage, and exports only the
// constant-initialised table kAvx512Kernels, which src/kernels.cpp hands out only when the
// CPU reports AVX512F, AVX512BW and every feature -mavx2 implies, and the operating system
// saves the opmask and the full 512-bit registers (XCR0).

#include <immintrin.h>

#include <cstddef>
#include <cstdint>

#include "kernels_internal.hpp"

namespace fractal::detail {

namespace {

constexpr std::size_t kPiece = kKernelPieceWidth;        // 256
constexpr std::size_t kRelation = kKernelRelationWidth;  // 128
constexpr std::size_t kSmall = kKernelEmbedding;         // 32
constexpr std::size_t kHeadIn = kKernelHeadInputs;       // 2,944
constexpr std::size_t kBlock = kKernelHeadBlock;         // 32
constexpr std::size_t kBlocks = kHeadIn / kBlock;        // 92
constexpr std::size_t kVector = kKernelVector;           // 176

static_assert(kPiece == 256 && kRelation == 128 && kSmall == 32, "the shapes these kernels are written for");
static_assert(kHeadIn % kBlock == 0 && kBlock == 32 && kBlocks <= 255, "head1's blocks: one vector of 32");
static_assert(kVector == 5 * 32 + 16, "pool: five vectors of 32 and one of 16");

//  _mm512_loadu_si512 / _mm512_storeu_si512 (AVX512F): 512 bits from or to memory, any
//  alignment. _mm256_loadu_si256 / _mm256_storeu_si256 (AVX) and _mm_loadu_si128 (SSE2):
//  256 and 128 bits, any alignment.
__m512i load512(const void* p) { return _mm512_loadu_si512(p); }
void store512(void* p, __m512i v) { _mm512_storeu_si512(p, v); }
__m256i load256(const void* p) { return _mm256_loadu_si256(static_cast<const __m256i*>(p)); }
void store256(void* p, __m256i v) { _mm256_storeu_si256(static_cast<__m256i*>(p), v); }
__m128i load128(const void* p) { return _mm_loadu_si128(static_cast<const __m128i*>(p)); }

// a + b modulo 2^32, read back as two's complement (C++20): the exact sum when it is in
// range, as a valid net's sums are.
std::int32_t add_wrapping(std::int32_t a, std::int32_t b) {
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
}

// The sum of the eight 32-bit lanes of a 256-bit value, wrapping (as in kernels_avx2.cpp):
//  _mm256_castsi256_si128 (AVX), _mm256_extracti128_si256 (AVX2; imm8 = 1, the high half),
//  _mm_add_epi32 (SSE2), _mm_shuffle_epi32 (SSE2; 0x4E the 64-bit halves exchanged, 0xB1
//  neighbours exchanged), _mm_cvtsi128_si32 (SSE2; the lowest element).
std::int32_t lane_sum256(__m256i v) {
  __m128i s = _mm_add_epi32(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
  s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0x4E));
  s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0xB1));
  return _mm_cvtsi128_si32(s);
}

// ---- 1. the piece accumulator ------------------------------------------------------------
//  _mm512_add_epi16 / _mm512_sub_epi16 (AVX512BW, VPADDW / VPSUBW): thirty-two 16-bit adds
//  or subtracts keeping the low 16 bits: wrapping, the reference's wrap16 in any order of rows.
// The 256 columns are 8 vectors, held across all the rows.
void piece_update(std::int16_t* acc, const std::int16_t* table, const std::int32_t* add, std::size_t n_add,
                  const std::int32_t* sub, std::size_t n_sub) {
  __m512i a[8];
  for (std::size_t v = 0; v < 8; ++v) a[v] = load512(acc + 32 * v);
  for (std::size_t k = 0; k < n_add; ++k) {
    const std::int16_t* row = table + static_cast<std::size_t>(add[k]) * kPiece;
    for (std::size_t v = 0; v < 8; ++v) a[v] = _mm512_add_epi16(a[v], load512(row + 32 * v));
  }
  for (std::size_t k = 0; k < n_sub; ++k) {
    const std::int16_t* row = table + static_cast<std::size_t>(sub[k]) * kPiece;
    for (std::size_t v = 0; v < 8; ++v) a[v] = _mm512_sub_epi16(a[v], load512(row + 32 * v));
  }
  for (std::size_t v = 0; v < 8; ++v) store512(acc + 32 * v, a[v]);
}

// ---- 2. the relation accumulator ---------------------------------------------------------
//  _mm512_cvtepi8_epi16 (AVX512BW, VPMOVSXBW): the 32 bytes of a 256-bit value, each
//  sign-extended to 16 bits, in order. Then the wrapping add: wrap16(acc + the row's int8).
void relation_add(std::int16_t* acc, const std::int8_t* table, const std::int32_t* rows, std::size_t n) {
  __m512i a[4];
  for (std::size_t v = 0; v < 4; ++v) a[v] = load512(acc + 32 * v);
  for (std::size_t k = 0; k < n; ++k) {
    const std::int8_t* row = table + static_cast<std::size_t>(rows[k]) * kRelation;
    for (std::size_t v = 0; v < 4; ++v) a[v] = _mm512_add_epi16(a[v], _mm512_cvtepi8_epi16(load256(row + 32 * v)));
  }
  for (std::size_t v = 0; v < 4; ++v) store512(acc + 32 * v, a[v]);
}

// ---- 3. the 16-bit clip ------------------------------------------------------------------
//  _mm_cvtsi32_si128 (SSE2): the shift in the low 32 bits, the rest zero.
//  _mm512_sra_epi16 (AVX512BW, VPSRAW): the arithmetic right shift ("shifting in sign
//  bits") of each 16-bit value by count, the net's shifts being 0..15: the reference's floor.
//  _mm512_set1_epi16 (AVX512F): the value in all 32 elements.
//  _mm512_max_epi16 / _mm512_min_epi16 (AVX512BW, VPMAXSW / VPMINSW): signed maximum and
//  minimum: the clip's bottom, 0, and top, 127.
//  _mm512_cvtepi16_epi8 (AVX512BW, VPMOVWB): each 16-bit value TRUNCATED to its low byte, in
//  order, into 256 bits: exact for 0..127. Nothing saturates here, so both bounds are the
//  max and the min.
void clip16(std::uint8_t* out, const std::int16_t* in, std::size_t n, int shift) {
  const __m128i count = _mm_cvtsi32_si128(shift);
  const __m512i zero = _mm512_setzero_si512();  // _mm512_setzero_si512 (AVX512F): all zero.
  const __m512i top = _mm512_set1_epi16(127);
  for (std::size_t i = 0; i < n; i += 32) {
    const __m512i x = _mm512_min_epi16(_mm512_max_epi16(_mm512_sra_epi16(load512(in + i), count), zero), top);
    store256(out + i, _mm512_cvtepi16_epi8(x));
  }
}

void clip16_256(std::uint8_t* out, const std::int16_t* in, int shift) { clip16(out, in, kPiece, shift); }
void clip16_128(std::uint8_t* out, const std::int16_t* in, int shift) { clip16(out, in, kRelation, shift); }

// ---- 4. dense layers over bytes ----------------------------------------------------------
//  _mm512_maddubs_epi16 (AVX512BW, VPMADDUBSW): a's bytes UNSIGNED times b's SIGNED, adjacent
//  products added with signed 16-bit saturation. Inputs first (0..127), weights second
//  (-127..127): a pair is at most 32,258 in magnitude and never saturates.
//  _mm512_madd_epi16 (AVX512BW, VPMADDWD): signed 16-bit products, adjacent pairs added into
//  32-bit lanes; with ones, the sum of two pairs, exact.
//  _mm512_add_epi32 (AVX512F, VPADDD): 32-bit adds keeping the low 32 bits.
//  _mm512_reduce_add_epi32 (AVX512F, a sequence, no single instruction): the sum of the
//  sixteen 32-bit lanes, halving the vector each step (the guide's operation). g++ 16.2's
//  header does it with element-wise additions of int vectors and a last addition of two
//  ints, so it is exact only because no partial sum can leave 32 bits: the sum of all the
//  layer's products is at most 4,129,024 in magnitude (kernels.hpp), and any part of it less.
// The bias is then added modulo 2^32: the exact sum of a valid net.
void dense_256_32(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in) {
  const __m512i ones = _mm512_set1_epi16(1);
  __m512i x[kPiece / 64];
  for (std::size_t c = 0; c < kPiece / 64; ++c) x[c] = load512(in + 64 * c);
  for (std::size_t j = 0; j < kSmall; ++j) {
    const std::int8_t* row = w + j * kPiece;
    __m512i acc = _mm512_setzero_si512();
    for (std::size_t c = 0; c < kPiece / 64; ++c) {
      acc = _mm512_add_epi32(acc, _mm512_madd_epi16(_mm512_maddubs_epi16(x[c], load512(row + 64 * c)), ones));
    }
    out[j] = add_wrapping(bias[j], _mm512_reduce_add_epi32(acc));
  }
}

// 32 inputs, two outputs a step: outputs j and j + 1 have their 32 weights each side by side
// in memory, so one 512-bit load takes both, and the inputs are repeated in both halves.
//  _mm512_broadcast_i64x4 (AVX512F, VBROADCASTI64X4): the four 64-bit elements of a 256-bit
//  value repeated into both 256-bit halves.
//  _mm512_mask_reduce_add_epi32 (AVX512F, a sequence): the sum of the 32-bit lanes whose
//  mask bit is set, the others read as zero, in 32-bit adds. Lanes 0-7 hold output j's
//  products (bytes 0-31) and lanes 8-15 output j + 1's: masks 0x00FF and 0xFF00.
void dense_32_32(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in) {
  const __m512i ones = _mm512_set1_epi16(1);
  const __m512i x = _mm512_broadcast_i64x4(load256(in));
  for (std::size_t j = 0; j < kSmall; j += 2) {
    const __m512i acc = _mm512_madd_epi16(_mm512_maddubs_epi16(x, load512(w + j * kSmall)), ones);
    out[j] = add_wrapping(bias[j], _mm512_mask_reduce_add_epi32(0x00FF, acc));
    out[j + 1] = add_wrapping(bias[j + 1], _mm512_mask_reduce_add_epi32(0xFF00, acc));
  }
}

// One output of 32 inputs, in 256 bits (AVX2): _mm256_maddubs_epi16 and _mm256_madd_epi16
// (AVX2) as their 512-bit forms above, then lane_sum256. _mm256_set1_epi16 (AVX).
std::int32_t dense_32_1(const std::int8_t* w, std::int32_t bias, const std::uint8_t* in) {
  const __m256i pairs = _mm256_maddubs_epi16(load256(in), load256(w));
  return add_wrapping(bias, lane_sum256(_mm256_madd_epi16(pairs, _mm256_set1_epi16(1))));
}

// ---- 5. the first head layer -------------------------------------------------------------
// Inputs 0..8,191 read as signed 16-bit, weights sign-extended (_mm512_cvtepi8_epi16); a
// pair of products is at most 2,080,514 in magnitude (_mm512_madd_epi16): exact. All the
// layer's products together are at most 1,620,544,384 < 2^31 in magnitude (kernels.hpp), so
// no lane, no step of the reduction and no partial sum leaves 32 bits. The inputs must
// already be capped at 8,191.
// A block is 32 inputs, one vector. head1 lists the blocks that are not all zero:
//  _mm512_test_epi64_mask (AVX512F, VPTESTMQ): mask bit k set when 64-bit element k of a AND
//  b is not zero; with a = b = the block, the mask is zero exactly when all 32 inputs are.
// A block of zeros adds zero to every sum, so skipping it changes no sum.
void head_blocks(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in,
                 const std::uint8_t* blocks, std::size_t n) {
  for (std::size_t j = 0; j < kSmall; ++j) {
    const std::int8_t* row = w + j * kHeadIn;
    __m512i acc = _mm512_setzero_si512();
    for (std::size_t t = 0; t < n; ++t) {
      const std::size_t at = std::size_t{blocks[t]} * kBlock;
      acc = _mm512_add_epi32(acc, _mm512_madd_epi16(load512(in + at), _mm512_cvtepi8_epi16(load256(row + at))));
    }
    out[j] = add_wrapping(bias[j], _mm512_reduce_add_epi32(acc));
  }
}

void head1(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in) {
  std::uint8_t blocks[kBlocks];
  std::size_t n = 0;
  for (std::size_t b = 0; b < kBlocks; ++b) {
    const __m512i x = load512(in + b * kBlock);
    if (_mm512_test_epi64_mask(x, x) != 0) blocks[n++] = static_cast<std::uint8_t>(b);
  }
  head_blocks(out, w, bias, in, blocks, n);
}

void head1_all_blocks(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in) {
  std::uint8_t blocks[kBlocks];
  for (std::size_t b = 0; b < kBlocks; ++b) blocks[b] = static_cast<std::uint8_t>(b);
  head_blocks(out, w, bias, in, blocks, kBlocks);
}

// ---- 6. the 32-bit clip ------------------------------------------------------------------
//  _mm512_sra_epi32 (AVX512F, VPSRAD): the arithmetic right shift of 32-bit values, the
//  net's shifts being 0..31: the reference's floor.
//  _mm512_set1_epi32 (AVX512F): the value in all 16 elements.
//  _mm512_max_epi32 / _mm512_min_epi32 (AVX512F, VPMAXSD / VPMINSD): the clip's bottom, 0,
//  and top, 127.
//  _mm512_cvtepi32_epi8 (AVX512F, VPMOVDB): each 32-bit value TRUNCATED to its low byte, in
//  order, into 128 bits: exact for 0..127.
//  _mm_storeu_si128 (SSE2): 128 bits to memory, any alignment.
void clip32_32(std::uint8_t* out, const std::int32_t* in, int shift) {
  const __m128i count = _mm_cvtsi32_si128(shift);
  const __m512i zero = _mm512_setzero_si512();
  const __m512i top = _mm512_set1_epi32(127);
  for (std::size_t i = 0; i < kSmall; i += 16) {
    const __m512i x = _mm512_min_epi32(_mm512_max_epi32(_mm512_sra_epi32(load512(in + i), count), zero), top);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i), _mm512_cvtepi32_epi8(x));
  }
}

// ---- 7. pooling --------------------------------------------------------------------------
//  _mm512_cvtepu8_epi16 (AVX512BW, VPMOVZXBW): 32 bytes zero-extended to 16 bits, in order.
//  _mm512_adds_epu16 (AVX512BW, VPADDUSW): unsigned 16-bit adds saturating at 65,535: the
//  role's sum, whose cap at 8,191 then equals the reference's (kernels_avx2.cpp says why).
//  _mm512_max_epu16 (AVX512BW, VPMAXUW): the unsigned maximum: the role's max.
// 176 components are five vectors of 32 and a last 16, done with the AVX2 forms:
//  _mm256_cvtepu8_epi16, _mm256_adds_epu16, _mm256_max_epu16 (AVX2), as in kernels_avx2.cpp.
void pool(std::uint16_t* sums, std::uint16_t* maxes, const std::uint8_t* vec) {
  std::size_t c = 0;
  for (; c + 32 <= kVector; c += 32) {
    const __m512i v = _mm512_cvtepu8_epi16(load256(vec + c));
    store512(sums + c, _mm512_adds_epu16(load512(sums + c), v));
    store512(maxes + c, _mm512_max_epu16(load512(maxes + c), v));
  }
  const __m256i v = _mm256_cvtepu8_epi16(load128(vec + c));
  store256(sums + c, _mm256_adds_epu16(load256(sums + c), v));
  store256(maxes + c, _mm256_max_epu16(load256(maxes + c), v));
}

}  // namespace

constinit const Kernels kAvx512Kernels = {
    Path::Avx512, &piece_update, &relation_add,     &clip16_256, &clip16_128, &dense_256_32, &dense_32_32,
    &dense_32_1,  &head1,        &head1_all_blocks, &clip32_32,  &pool,
};

}  // namespace fractal::detail

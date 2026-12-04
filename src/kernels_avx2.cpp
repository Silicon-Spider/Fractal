// Fractal - src/kernels_avx2.cpp
//
// The AVX2 kernels of include/fractal/kernels.hpp, each written from the scalar loop it
// replaces (src/kernels_scalar.cpp) and from Intel's documentation of each intrinsic: the
// Intel Intrinsics Guide, version 3.6.9 (12 July 2024, the offline edition of
// https://www.intel.com/content/www/us/en/docs/intrinsics-guide/index.html). Beside each
// intrinsic's first use is what its entry says that this file relies on, with the CPUID
// feature it names. Every kernel equals the scalar one bit for bit on every input the net's
// validation allows; why is said beside each.
//
// New code written for Fractal. No floating point. No other engine's code was consulted.
//
// THIS FILE IS COMPILED WITH -mavx2 (CMakeLists.txt) AND NO OTHER FILE IS. The compiler may
// then use AVX2 instructions anywhere in it, not only in the intrinsics. A function this
// file defines with external linkage - an inline function or template of a header that it
// instantiates, such as std::min, or a member of std::array - is emitted as a weak copy that
// the linker may choose for every other file too; on a machine without AVX2 the program would
// then fault in code that never asked for AVX2. So this file uses no standard-library
// template or inline function, gives every helper internal linkage (the unnamed namespace),
// and exports only the table kAvx2Kernels, constant-initialised, which src/kernels.cpp hands
// out only when the machine runs AVX2 (kernels.cpp's check reads every feature -mavx2
// enables). The intrinsics themselves are the compiler's always-inline functions, never
// emitted out of line.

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

static_assert(kPiece % 128 == 0 && kRelation == 128 && kSmall == 32, "the shapes these kernels are written for");
static_assert(kHeadIn % kBlock == 0 && kBlock == 32 && kBlocks <= 255, "head1's blocks: two vectors of 16");
static_assert(kVector % 16 == 0, "pool: vectors of 16");

// Unaligned 256- and 128-bit loads and stores of integer data.
//  _mm256_loadu_si256 / _mm256_storeu_si256 (AVX): 256 bits from or to memory, "mem_addr does
//  not need to be aligned on any particular boundary".
//  _mm_loadu_si128 / _mm_storeu_si128 (SSE2): the same, 128 bits.
__m256i load256(const void* p) { return _mm256_loadu_si256(static_cast<const __m256i*>(p)); }
void store256(void* p, __m256i v) { _mm256_storeu_si256(static_cast<__m256i*>(p), v); }
__m128i load128(const void* p) { return _mm_loadu_si128(static_cast<const __m128i*>(p)); }

// The sum of the eight 32-bit lanes of v, wrapping modulo 2^32.
//  _mm256_castsi256_si128 (AVX): the low 128 bits, no instruction.
//  _mm256_extracti128_si256 (AVX2): imm8 = 1 gives a[255:128].
//  _mm_add_epi32 (SSE2): four 32-bit adds; the guide's operation keeps the low 32 bits.
//  _mm_shuffle_epi32 (SSE2): dst element k is a's element imm8[2k+1:2k]. 0x4E gives elements
//  2, 3, 0, 1 (the 64-bit halves exchanged); 0xB1 gives 1, 0, 3, 2 (neighbours exchanged).
//  _mm_cvtsi128_si32 (SSE2): the lowest 32-bit element.
std::int32_t lane_sum(__m256i v) {
  __m128i s = _mm_add_epi32(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
  s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0x4E));
  s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0xB1));
  return _mm_cvtsi128_si32(s);
}

// a + b modulo 2^32: unsigned arithmetic wraps, and C++20 converts the result back to the
// two's-complement value with the same low 32 bits. The sum of a valid net is in range, so
// it is the exact sum.
std::int32_t add_wrapping(std::int32_t a, std::int32_t b) {
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
}

// ---- 1. the piece accumulator ------------------------------------------------------------
// _mm256_add_epi16 / _mm256_sub_epi16 (AVX2, VPADDW / VPSUBW): sixteen 16-bit adds or
// subtracts, the guide's operation keeping the low 16 bits - wrapping, never saturating
// (the saturating forms are the adds/subs intrinsics). So each column is the reference's
// wrap16 of the sum, in any order of rows (8.4, "Accumulators wrap").
void piece_update(std::int16_t* acc, const std::int16_t* table, const std::int32_t* add, std::size_t n_add,
                  const std::int32_t* sub, std::size_t n_sub) {
  // 256 columns are 16 vectors; held in two halves of 8 across all the rows.
  for (std::size_t half = 0; half < kPiece; half += 128) {
    __m256i a[8];
    for (std::size_t v = 0; v < 8; ++v) a[v] = load256(acc + half + 16 * v);
    for (std::size_t k = 0; k < n_add; ++k) {
      const std::int16_t* row = table + static_cast<std::size_t>(add[k]) * kPiece + half;
      for (std::size_t v = 0; v < 8; ++v) a[v] = _mm256_add_epi16(a[v], load256(row + 16 * v));
    }
    for (std::size_t k = 0; k < n_sub; ++k) {
      const std::int16_t* row = table + static_cast<std::size_t>(sub[k]) * kPiece + half;
      for (std::size_t v = 0; v < 8; ++v) a[v] = _mm256_sub_epi16(a[v], load256(row + 16 * v));
    }
    for (std::size_t v = 0; v < 8; ++v) store256(acc + half + 16 * v, a[v]);
  }
}

// ---- 2. the relation accumulator ---------------------------------------------------------
// _mm256_cvtepi8_epi16 (AVX2, VPMOVSXBW): the sixteen bytes of a 128-bit value, each
// sign-extended to 16 bits, in order (element j from bits 8j+7:8j). Then the wrapping 16-bit
// add above: each column is wrap16(acc + the row's int8), the reference's step.
void relation_add(std::int16_t* acc, const std::int8_t* table, const std::int32_t* rows, std::size_t n) {
  __m256i a[8];
  for (std::size_t v = 0; v < 8; ++v) a[v] = load256(acc + 16 * v);
  for (std::size_t k = 0; k < n; ++k) {
    const std::int8_t* row = table + static_cast<std::size_t>(rows[k]) * kRelation;
    for (std::size_t v = 0; v < 8; ++v) a[v] = _mm256_add_epi16(a[v], _mm256_cvtepi8_epi16(load128(row + 16 * v)));
  }
  for (std::size_t v = 0; v < 8; ++v) store256(acc + 16 * v, a[v]);
}

// ---- 3. the 16-bit clip ------------------------------------------------------------------
// 32 values a step:
//  _mm_cvtsi32_si128 (SSE2): the shift in the low 32 bits, the rest zero, so the count the
//  shift reads (bits 63:0) is the shift itself.
//  _mm256_sra_epi16 (AVX2, VPSRAW): each 16-bit value shifted right "while shifting in sign
//  bits" by count (count > 15 gives all sign bits; the net's shifts are 0..15): the
//  arithmetic shift, which is the reference's floor.
//  _mm256_set1_epi16 (AVX): the value in all sixteen elements.
//  _mm256_min_epi16 (AVX2, VPMINSW): the signed minimum: the clip's top, 127.
//  _mm256_packus_epi16 (AVX2, VPACKUSWB): each signed 16-bit value to a byte with UNSIGNED
//  saturation - every negative value gives 0, 0..255 themselves - which is the clip's bottom.
//  It packs within each 128-bit lane: bytes 0-7 are a's elements 0-7, 8-15 b's 0-7, 16-23 a's
//  8-15, 24-31 b's 8-15.
//  _mm256_permute4x64_epi64 (AVX2, VPERMQ): dst's 64-bit element k is a's element
//  imm8[2k+1:2k], across lanes. 0xD8 takes elements 0, 2, 1, 3, restoring the order: a's 16
//  values, then b's.
void clip16(std::uint8_t* out, const std::int16_t* in, std::size_t n, int shift) {
  const __m128i count = _mm_cvtsi32_si128(shift);
  const __m256i top = _mm256_set1_epi16(127);
  for (std::size_t i = 0; i < n; i += 32) {
    const __m256i a = _mm256_min_epi16(_mm256_sra_epi16(load256(in + i), count), top);
    const __m256i b = _mm256_min_epi16(_mm256_sra_epi16(load256(in + i + 16), count), top);
    store256(out + i, _mm256_permute4x64_epi64(_mm256_packus_epi16(a, b), 0xD8));
  }
}

void clip16_256(std::uint8_t* out, const std::int16_t* in, int shift) { clip16(out, in, kPiece, shift); }
void clip16_128(std::uint8_t* out, const std::int16_t* in, int shift) { clip16(out, in, kRelation, shift); }

// ---- 4. dense layers over bytes ----------------------------------------------------------
//  _mm256_maddubs_epi16 (AVX2, VPMADDUBSW): a's bytes UNSIGNED times b's bytes SIGNED, and
//  each adjacent pair of products added, with signed 16-bit saturation. The inputs go first
//  (0..127) and the weights second (-127..127): a product is at most 127 x 127 = 16,129 in
//  magnitude and a pair at most 32,258 < 32,767, so the saturation never acts and each pair
//  is exact (8.4, "Byte products stay in range").
//  _mm256_madd_epi16 (AVX2, VPMADDWD): signed 16-bit products, adjacent pairs added into
//  32-bit lanes. With b all ones, each lane is the sum of two pairs, at most 64,516: exact.
//  _mm256_add_epi32 (AVX2, VPADDD): 32-bit adds, the low 32 bits kept (wrapping).
// A lane holds the sum of some products, and the lanes' sum (lane_sum) all of them: at most
// 256 x 127 x 127 = 4,129,024 in magnitude, never near the end of 32 bits (kernels.hpp).
// The bias is then added modulo 2^32, and a valid net's total is in range, so the result is
// the exact sum.
std::int32_t dot_bytes(const __m256i* in, const std::int8_t* w, std::size_t chunks, __m256i ones) {
  __m256i acc = _mm256_setzero_si256();  // _mm256_setzero_si256 (AVX): all zero.
  for (std::size_t c = 0; c < chunks; ++c) {
    acc = _mm256_add_epi32(acc, _mm256_madd_epi16(_mm256_maddubs_epi16(in[c], load256(w + 32 * c)), ones));
  }
  return lane_sum(acc);
}

void dense_256_32(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in) {
  const __m256i ones = _mm256_set1_epi16(1);
  __m256i x[kPiece / 32];
  for (std::size_t c = 0; c < kPiece / 32; ++c) x[c] = load256(in + 32 * c);
  for (std::size_t j = 0; j < kSmall; ++j) out[j] = add_wrapping(bias[j], dot_bytes(x, w + j * kPiece, kPiece / 32, ones));
}

void dense_32_32(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in) {
  const __m256i ones = _mm256_set1_epi16(1);
  const __m256i x = load256(in);
  for (std::size_t j = 0; j < kSmall; ++j) out[j] = add_wrapping(bias[j], dot_bytes(&x, w + j * kSmall, 1, ones));
}

std::int32_t dense_32_1(const std::int8_t* w, std::int32_t bias, const std::uint8_t* in) {
  const __m256i x = load256(in);
  return add_wrapping(bias, dot_bytes(&x, w, 1, _mm256_set1_epi16(1)));
}

// ---- 5. the first head layer -------------------------------------------------------------
// Inputs are 16-bit, 0..8,191 (a pooled sum) or 0..127 (a max): read as SIGNED 16-bit they
// are the same values. Weights are bytes, sign-extended to 16 bits (_mm256_cvtepi8_epi16).
// _mm256_madd_epi16: a product is at most 8,191 x 127 = 1,040,257 in magnitude and a pair
// 2,080,514: exact in a 32-bit lane. All the layer's products together are at most
// 1,620,544,384 in magnitude (kernels.hpp), so no lane and no lane sum leaves 32 bits; the
// bias is added modulo 2^32 as above. The inputs must already be capped at 8,191: an
// uncapped role sum (up to 65,535) would read as negative here.
// A block is 32 inputs, two vectors. head1 first lists the blocks that are not all zero:
//  _mm256_or_si256 (AVX2, VPOR): the bitwise or of the block's two vectors.
//  _mm256_testz_si256 (AVX, VPTEST): 1 when a AND b is zero; with a = b = the or, 1 exactly
//  when all 32 inputs are zero.
// A block of zeros adds zero to every sum, so skipping it changes no sum.
void head_blocks(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in,
                 const std::uint8_t* blocks, std::size_t n) {
  for (std::size_t j = 0; j < kSmall; ++j) {
    const std::int8_t* row = w + j * kHeadIn;
    __m256i acc = _mm256_setzero_si256();
    for (std::size_t t = 0; t < n; ++t) {
      const std::size_t at = std::size_t{blocks[t]} * kBlock;
      const __m256i x0 = load256(in + at);
      const __m256i x1 = load256(in + at + 16);
      const __m256i w0 = _mm256_cvtepi8_epi16(load128(row + at));
      const __m256i w1 = _mm256_cvtepi8_epi16(load128(row + at + 16));
      acc = _mm256_add_epi32(acc, _mm256_madd_epi16(x0, w0));
      acc = _mm256_add_epi32(acc, _mm256_madd_epi16(x1, w1));
    }
    out[j] = add_wrapping(bias[j], lane_sum(acc));
  }
}

void head1(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in) {
  std::uint8_t blocks[kBlocks];
  std::size_t n = 0;
  for (std::size_t b = 0; b < kBlocks; ++b) {
    const __m256i any = _mm256_or_si256(load256(in + b * kBlock), load256(in + b * kBlock + 16));
    if (_mm256_testz_si256(any, any) == 0) blocks[n++] = static_cast<std::uint8_t>(b);
  }
  head_blocks(out, w, bias, in, blocks, n);
}

void head1_all_blocks(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in) {
  std::uint8_t blocks[kBlocks];
  for (std::size_t b = 0; b < kBlocks; ++b) blocks[b] = static_cast<std::uint8_t>(b);
  head_blocks(out, w, bias, in, blocks, kBlocks);
}

// ---- 6. the 32-bit clip ------------------------------------------------------------------
//  _mm256_sra_epi32 (AVX2, VPSRAD): the arithmetic right shift of 32-bit values by count
//  (count > 31 gives all sign bits; the net's shifts are 0..31): the reference's floor.
//  _mm256_packs_epi32 (AVX2, VPACKSSDW): signed 32-bit to signed 16-bit with SIGNED
//  saturation, within 128-bit lanes: elements 0-3 a's 0-3, 4-7 b's 0-3, 8-11 a's 4-7, 12-15
//  b's 4-7. Saturation keeps the sign and is the identity on -32,768..32,767, which holds
//  0..127, so the clip that follows gives the clip of the unsaturated value.
//  Then the clip's top (_mm256_min_epi16, 127) and bottom (_mm256_packus_epi16's unsigned
//  saturation), as in the 16-bit clip. After the two packs, 32-bit element k of the result
//  holds four bytes of one source: k = 0..7 hold a0-3, b0-3, c0-3, d0-3, a4-7, b4-7, c4-7,
//  d4-7 of the four inputs a, b, c, d.
//  _mm256_permutevar8x32_epi32 (AVX2, VPERMD): dst element k is a's element idx[k], across
//  lanes; idx 0, 4, 1, 5, 2, 6, 3, 7 restores a0-7, b0-7, c0-7, d0-7.
//  _mm256_setr_epi32 (AVX): elements in the order given, the first lowest.
void clip32_32(std::uint8_t* out, const std::int32_t* in, int shift) {
  const __m128i count = _mm_cvtsi32_si128(shift);
  const __m256i top = _mm256_set1_epi16(127);
  const __m256i a = _mm256_sra_epi32(load256(in), count);
  const __m256i b = _mm256_sra_epi32(load256(in + 8), count);
  const __m256i c = _mm256_sra_epi32(load256(in + 16), count);
  const __m256i d = _mm256_sra_epi32(load256(in + 24), count);
  const __m256i ab = _mm256_min_epi16(_mm256_packs_epi32(a, b), top);
  const __m256i cd = _mm256_min_epi16(_mm256_packs_epi32(c, d), top);
  const __m256i bytes = _mm256_packus_epi16(ab, cd);
  store256(out, _mm256_permutevar8x32_epi32(bytes, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7)));
}

// ---- 7. pooling --------------------------------------------------------------------------
//  _mm256_cvtepu8_epi16 (AVX2, VPMOVZXBW): sixteen bytes zero-extended to 16 bits, in order.
//  _mm256_adds_epu16 (AVX2, VPADDUSW): UNSIGNED 16-bit adds with saturation at 65,535: the
//  role's sum. The reference sums in 32 bits and caps at 8,191; min(sum, 65,535) capped at
//  8,191 is min(sum, 8,191), and is above 8,191 exactly when the sum is, so the capped value
//  and its count are the reference's however many boards a role holds.
//  _mm256_max_epu16 (AVX2, VPMAXUW): the unsigned 16-bit maximum: the role's max.
void pool(std::uint16_t* sums, std::uint16_t* maxes, const std::uint8_t* vec) {
  for (std::size_t c = 0; c < kVector; c += 16) {
    const __m256i v = _mm256_cvtepu8_epi16(load128(vec + c));
    store256(sums + c, _mm256_adds_epu16(load256(sums + c), v));
    store256(maxes + c, _mm256_max_epu16(load256(maxes + c), v));
  }
}

}  // namespace

constinit const Kernels kAvx2Kernels = {
    Path::Avx2,  &piece_update, &relation_add,     &clip16_256, &clip16_128, &dense_256_32, &dense_32_32,
    &dense_32_1, &head1,        &head1_all_blocks, &clip32_32,  &pool,
};

}  // namespace fractal::detail

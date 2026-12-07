// Fractal - src/kernels_neon.cpp
//
// The NEON (Advanced SIMD) kernels of include/fractal/kernels.hpp, for AArch64, each
// written from the scalar loop it replaces (src/kernels_scalar.cpp) and from Arm's
// documentation: each intrinsic's instruction and architectures from the Arm Neon
// Intrinsics Reference (ACLE, neon_intrinsics/advsimd.md, the source of
// https://developer.arm.com/architectures/instruction-sets/intrinsics/), and each
// instruction's operation from the A64 instruction set's machine-readable specification
// (ISA_A64_xml_A_profile-2025-12, the pages of
// https://developer.arm.com/documentation/ddi0602/). Beside each intrinsic's first use is
// what this file relies on. Every intrinsic used is in the base AArch64 instruction set
// (the reference lists each as A64, most as v7/A32/A64 too): no optional extension such
// as the dot product.
//
// New code written for Fractal. No floating point. No other engine's code was consulted.
// It is written plainly, one operation at a time, because no machine here can compile or
// run it: CI's AArch64 job is the first to (.github/workflows/ci.yml).
//
// Advanced SIMD is part of every AArch64 processor, so this file needs no flag of its own.
// It keeps to the rule of the x86 files all the same (src/kernels_avx2.cpp says why): no
// standard-library template or inline function, every helper with internal linkage, only
// the constant-initialised table kNeonKernels exported.

#include <arm_neon.h>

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

static_assert(kPiece % 64 == 0 && kRelation == 128 && kSmall == 32, "the shapes these kernels are written for");
static_assert(kHeadIn % kBlock == 0 && kBlock == 32 && kBlocks <= 255, "head1's blocks: four vectors of 8");
static_assert(kVector % 16 == 0, "pool: vectors of 16");

// a + b modulo 2^32, read back as two's complement (C++20): the exact sum when it is in
// range, as a valid net's sums are.
std::int32_t add_wrapping(std::int32_t a, std::int32_t b) {
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
}

// ---- 1. the piece accumulator ------------------------------------------------------------
//  vld1q_s16 / vst1q_s16 (LD1 / ST1 {Vt.8H}): eight 16-bit elements from or to memory.
//  vaddq_s16 / vsubq_s16 (ADD / SUB Vd.8H): the operation is result = element1 + element2
//  (or -) in esize bits: the low 16 bits, wrapping - the reference's wrap16, in any order.
// 256 columns are 32 vectors, taken 64 columns (8 vectors) at a time across all the rows.
void piece_update(std::int16_t* acc, const std::int16_t* table, const std::int32_t* add, std::size_t n_add,
                  const std::int32_t* sub, std::size_t n_sub) {
  for (std::size_t part = 0; part < kPiece; part += 64) {
    int16x8_t a[8];
    for (std::size_t v = 0; v < 8; ++v) a[v] = vld1q_s16(acc + part + 8 * v);
    for (std::size_t k = 0; k < n_add; ++k) {
      const std::int16_t* row = table + static_cast<std::size_t>(add[k]) * kPiece + part;
      for (std::size_t v = 0; v < 8; ++v) a[v] = vaddq_s16(a[v], vld1q_s16(row + 8 * v));
    }
    for (std::size_t k = 0; k < n_sub; ++k) {
      const std::int16_t* row = table + static_cast<std::size_t>(sub[k]) * kPiece + part;
      for (std::size_t v = 0; v < 8; ++v) a[v] = vsubq_s16(a[v], vld1q_s16(row + 8 * v));
    }
    for (std::size_t v = 0; v < 8; ++v) vst1q_s16(acc + part + 8 * v, a[v]);
  }
}

// ---- 2. the relation accumulator ---------------------------------------------------------
//  vld1q_s8 (LD1 {Vt.16B}): sixteen signed bytes.
//  vget_low_s8 (DUP Vd.1D, Vn.D[0]): the low eight bytes.
//  vaddw_s8 (SADDW): element1 + SInt(element2), element2 from the low half, kept in 2 x 8
//  bits: the byte sign-extended and added with 16-bit wrapping.
//  vaddw_high_s8 (SADDW2, A64): the same with the upper eight bytes.
// So each column is wrap16(acc + the row's int8), the reference's step.
void relation_add(std::int16_t* acc, const std::int8_t* table, const std::int32_t* rows, std::size_t n) {
  for (std::size_t part = 0; part < kRelation; part += 64) {
    int16x8_t a[8];
    for (std::size_t v = 0; v < 8; ++v) a[v] = vld1q_s16(acc + part + 8 * v);
    for (std::size_t k = 0; k < n; ++k) {
      const std::int8_t* row = table + static_cast<std::size_t>(rows[k]) * kRelation + part;
      for (std::size_t v = 0; v < 8; v += 2) {
        const int8x16_t bytes = vld1q_s8(row + 8 * v);
        a[v] = vaddw_s8(a[v], vget_low_s8(bytes));
        a[v + 1] = vaddw_high_s8(a[v + 1], bytes);
      }
    }
    for (std::size_t v = 0; v < 8; ++v) vst1q_s16(acc + part + 8 * v, a[v]);
  }
}

// ---- 3. the 16-bit clip ------------------------------------------------------------------
//  vdupq_n_s16 (DUP Vd.8H, rn): the value in all eight elements.
//  vshlq_s16 (SSHL Vd.8H): each signed element shifted by the signed low byte of the second
//  operand's element; "If the shift value is negative, it is a truncating right shift" - the
//  operation is RShr(element, shift, rounding = FALSE) on the integer value, the floor. A
//  shift of -s, s = 0..15, is the reference's arithmetic right shift.
//  vmaxq_s16 / vminq_s16 (SMAX / SMIN): signed maximum and minimum: the clip's bottom, 0, and
//  top, 127.
//  vmovn_s16 (XTN Vd.8B): each element narrowed to its low byte ("element[esize-1:0]"),
//  truncating: exact for 0..127.
//  vreinterpret_u8_s8 (NOP): the same bits as unsigned bytes.
//  vst1_u8 (ST1 {Vt.8B}): eight bytes to memory.
void clip16(std::uint8_t* out, const std::int16_t* in, std::size_t n, int shift) {
  const int16x8_t right = vdupq_n_s16(static_cast<std::int16_t>(-shift));
  const int16x8_t zero = vdupq_n_s16(0);
  const int16x8_t top = vdupq_n_s16(127);
  for (std::size_t i = 0; i < n; i += 8) {
    const int16x8_t x = vminq_s16(vmaxq_s16(vshlq_s16(vld1q_s16(in + i), right), zero), top);
    vst1_u8(out + i, vreinterpret_u8_s8(vmovn_s16(x)));
  }
}

void clip16_256(std::uint8_t* out, const std::int16_t* in, int shift) { clip16(out, in, kPiece, shift); }
void clip16_128(std::uint8_t* out, const std::int16_t* in, int shift) { clip16(out, in, kRelation, shift); }

// ---- 4. dense layers over bytes ----------------------------------------------------------
// Inputs 0..127 are the same values read as signed bytes:
//  vld1q_u8 (LD1 {Vt.16B}) and vreinterpretq_s8_u8 (NOP).
//  vmull_s8 (SMULL Vd.8H, low halves): SInt x SInt in 16 bits: at most 16,129 in magnitude,
//  exact.
//  vmlal_high_s8 (SMLAL2 Vd.8H, A64): the upper halves' products added to the accumulator in
//  16 bits. Each element is then one product of the low half plus one of the high half: at
//  most 32,258 in magnitude, exact in 16 bits (8.4, "Byte products stay in range").
//  vpadalq_s16 (SADALP Vd.4S): adjacent 16-bit pairs added into the 32-bit accumulator, in
//  32 bits (wrapping): exact for pairs.
//  vdupq_n_s32 (DUP Vd.4S, rn): the value in all four elements.
//  vaddvq_s32 (ADDV Sd, Vn.4S, A64): the sum of the four elements in 32 bits, modulo 2^32.
// No lane and no lane sum can leave 32 bits: all the layer's products together are at most
// 4,129,024 in magnitude (kernels.hpp). The bias is added modulo 2^32: the exact sum of a
// valid net.
std::int32_t dot_bytes(const std::uint8_t* in, const std::int8_t* w, std::size_t n) {
  int32x4_t acc = vdupq_n_s32(0);
  for (std::size_t i = 0; i < n; i += 16) {
    const int8x16_t x = vreinterpretq_s8_u8(vld1q_u8(in + i));
    const int8x16_t y = vld1q_s8(w + i);
    const int16x8_t pairs = vmlal_high_s8(vmull_s8(vget_low_s8(x), vget_low_s8(y)), x, y);
    acc = vpadalq_s16(acc, pairs);
  }
  return vaddvq_s32(acc);
}

void dense_256_32(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in) {
  for (std::size_t j = 0; j < kSmall; ++j) out[j] = add_wrapping(bias[j], dot_bytes(in, w + j * kPiece, kPiece));
}

void dense_32_32(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in) {
  for (std::size_t j = 0; j < kSmall; ++j) out[j] = add_wrapping(bias[j], dot_bytes(in, w + j * kSmall, kSmall));
}

std::int32_t dense_32_1(const std::int8_t* w, std::int32_t bias, const std::uint8_t* in) {
  return add_wrapping(bias, dot_bytes(in, w, kSmall));
}

// ---- 5. the first head layer -------------------------------------------------------------
// Inputs 0..8,191 are the same values read as signed 16-bit:
//  vld1q_u16 (LD1 {Vt.8H}) and vreinterpretq_s16_u16 (NOP).
//  vmovl_s8 (SSHLL Vd.8H, #0) and vmovl_high_s8 (SSHLL2, A64): the low or high eight bytes
//  sign-extended to 16 bits (SInt, shifted by zero).
//  vget_low_s16 (DUP Vd.1D, Vn.D[0]): the low four elements.
//  vmlal_s16 (SMLAL Vd.4S) and vmlal_high_s16 (SMLAL2, A64): 16 x 16-bit products, each at
//  most 8,191 x 127 = 1,040,257 in magnitude, added to the 32-bit accumulator modulo 2^32.
//  All the layer's products together are at most 1,620,544,384 < 2^31 in magnitude
//  (kernels.hpp), so no lane and no lane sum leaves 32 bits. The inputs must already be
//  capped at 8,191.
// A block is 32 inputs, four vectors. head1 lists the blocks that are not all zero:
//  vorrq_u16 (ORR Vd.16B): the bitwise or.
//  vmaxvq_u16 (UMAXV Hd, Vn.8H, A64): the largest unsigned element: zero exactly when every
//  element of the or, so every input of the block, is zero.
// A block of zeros adds zero to every sum, so skipping it changes no sum.
void head_blocks(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in,
                 const std::uint8_t* blocks, std::size_t n) {
  for (std::size_t j = 0; j < kSmall; ++j) {
    const std::int8_t* row = w + j * kHeadIn;
    int32x4_t acc = vdupq_n_s32(0);
    for (std::size_t t = 0; t < n; ++t) {
      const std::size_t at = std::size_t{blocks[t]} * kBlock;
      for (std::size_t h = 0; h < kBlock; h += 16) {
        const int8x16_t bytes = vld1q_s8(row + at + h);
        const int16x8_t w0 = vmovl_s8(vget_low_s8(bytes));
        const int16x8_t w1 = vmovl_high_s8(bytes);
        const int16x8_t x0 = vreinterpretq_s16_u16(vld1q_u16(in + at + h));
        const int16x8_t x1 = vreinterpretq_s16_u16(vld1q_u16(in + at + h + 8));
        acc = vmlal_s16(acc, vget_low_s16(x0), vget_low_s16(w0));
        acc = vmlal_high_s16(acc, x0, w0);
        acc = vmlal_s16(acc, vget_low_s16(x1), vget_low_s16(w1));
        acc = vmlal_high_s16(acc, x1, w1);
      }
    }
    out[j] = add_wrapping(bias[j], vaddvq_s32(acc));
  }
}

void head1(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in) {
  std::uint8_t blocks[kBlocks];
  std::size_t n = 0;
  for (std::size_t b = 0; b < kBlocks; ++b) {
    const std::uint16_t* x = in + b * kBlock;
    const uint16x8_t any = vorrq_u16(vorrq_u16(vld1q_u16(x), vld1q_u16(x + 8)), vorrq_u16(vld1q_u16(x + 16), vld1q_u16(x + 24)));
    if (vmaxvq_u16(any) != 0) blocks[n++] = static_cast<std::uint8_t>(b);
  }
  head_blocks(out, w, bias, in, blocks, n);
}

void head1_all_blocks(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in) {
  std::uint8_t blocks[kBlocks];
  for (std::size_t b = 0; b < kBlocks; ++b) blocks[b] = static_cast<std::uint8_t>(b);
  head_blocks(out, w, bias, in, blocks, kBlocks);
}

// ---- 6. the 32-bit clip ------------------------------------------------------------------
//  vld1q_s32 (LD1 {Vt.4S}): four 32-bit elements.
//  vshlq_s32 (SSHL Vd.4S): by -s, s = 0..31, the truncating (floor) right shift, as above.
//  vmaxq_s32 / vminq_s32 (SMAX / SMIN): the clip's bottom and top.
//  vmovn_s32 (XTN Vd.4H): each element's low 16 bits; exact for 0..127.
//  vcombine_s16: two halves of four into one vector of eight, the first argument low.
//  vmovn_s16 (XTN Vd.8B) again to bytes, then vreinterpret_u8_s8 and vst1_u8.
void clip32_32(std::uint8_t* out, const std::int32_t* in, int shift) {
  const int32x4_t right = vdupq_n_s32(-shift);
  const int32x4_t zero = vdupq_n_s32(0);
  const int32x4_t top = vdupq_n_s32(127);
  for (std::size_t i = 0; i < kSmall; i += 8) {
    const int32x4_t a = vminq_s32(vmaxq_s32(vshlq_s32(vld1q_s32(in + i), right), zero), top);
    const int32x4_t b = vminq_s32(vmaxq_s32(vshlq_s32(vld1q_s32(in + i + 4), right), zero), top);
    const int16x8_t halves = vcombine_s16(vmovn_s32(a), vmovn_s32(b));
    vst1_u8(out + i, vreinterpret_u8_s8(vmovn_s16(halves)));
  }
}

// ---- 7. pooling --------------------------------------------------------------------------
//  vget_low_u8 (DUP Vd.1D, Vn.D[0]): the low eight bytes.
//  vmovl_u8 (USHLL Vd.8H, #0) and vmovl_high_u8 (USHLL2, A64): eight bytes zero-extended to
//  16 bits (UInt, shifted by zero).
//  vqaddq_u16 (UQADD Vd.8H): UInt + UInt, saturated to 16 unsigned bits (SatQ unsigned): the
//  role's sum, whose cap at 8,191 then equals the reference's (kernels_avx2.cpp says why).
//  vmaxq_u16 (UMAX Vd.8H): the unsigned maximum: the role's max.
//  vst1q_u16 (ST1 {Vt.8H}).
void pool(std::uint16_t* sums, std::uint16_t* maxes, const std::uint8_t* vec) {
  for (std::size_t c = 0; c < kVector; c += 16) {
    const uint8x16_t bytes = vld1q_u8(vec + c);
    const uint16x8_t lo = vmovl_u8(vget_low_u8(bytes));
    const uint16x8_t hi = vmovl_high_u8(bytes);
    vst1q_u16(sums + c, vqaddq_u16(vld1q_u16(sums + c), lo));
    vst1q_u16(sums + c + 8, vqaddq_u16(vld1q_u16(sums + c + 8), hi));
    vst1q_u16(maxes + c, vmaxq_u16(vld1q_u16(maxes + c), lo));
    vst1q_u16(maxes + c + 8, vmaxq_u16(vld1q_u16(maxes + c + 8), hi));
  }
}

}  // namespace

constinit const Kernels kNeonKernels = {
    Path::Neon,  &piece_update, &relation_add,     &clip16_256, &clip16_128, &dense_256_32, &dense_32_32,
    &dense_32_1, &head1,        &head1_all_blocks, &clip32_32,  &pool,
};

}  // namespace fractal::detail

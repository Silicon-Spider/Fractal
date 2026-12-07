// Fractal - src/kernels_scalar.cpp
//
// The scalar kernels of include/fractal/kernels.hpp: each is the plain loop that defines
// it there, in the reference's arithmetic (src/eval.cpp): 16-bit wrapping by an explicit
// step, 32-bit sums formed in the reference's order - the bias, then the products in index
// order - so that every partial sum is one the net's validation proves in range, and a
// right shift of a negative value as C++20 defines it, toward minus infinity. Every other
// path is held equal to these (tests/test_kernels.cpp), and these to loops written in the
// test.
//
// New code written for Fractal, from the spec's text and ordinary integer arithmetic. No
// floating point. Compiled like every other file of the library: no wider instruction set.

#include <cstddef>
#include <cstdint>

#include "kernels_internal.hpp"

namespace fractal::detail {

namespace {

constexpr std::size_t kPiece = kKernelPieceWidth;
constexpr std::size_t kRelation = kKernelRelationWidth;
constexpr std::size_t kSmall = kKernelEmbedding;
constexpr std::size_t kHeadIn = kKernelHeadInputs;

// The low 16 bits of x, read as a two's-complement value (8.4, "Accumulators wrap").
constexpr std::int16_t wrap16(std::int32_t x) noexcept {
  const std::uint32_t low = static_cast<std::uint32_t>(x) & 0xFFFFU;
  const std::int32_t value = low >= 0x8000U ? static_cast<std::int32_t>(low) - 0x10000 : static_cast<std::int32_t>(low);
  return static_cast<std::int16_t>(value);
}

constexpr std::uint8_t clip(std::int32_t x) noexcept {
  if (x < 0) return 0;
  if (x > 127) return 127;
  return static_cast<std::uint8_t>(x);
}

void piece_update(std::int16_t* acc, const std::int16_t* table, const std::int32_t* add, std::size_t n_add,
                  const std::int32_t* sub, std::size_t n_sub) {
  for (std::size_t k = 0; k < n_add; ++k) {
    const std::int16_t* row = table + static_cast<std::size_t>(add[k]) * kPiece;
    for (std::size_t c = 0; c < kPiece; ++c) acc[c] = wrap16(std::int32_t{acc[c]} + std::int32_t{row[c]});
  }
  for (std::size_t k = 0; k < n_sub; ++k) {
    const std::int16_t* row = table + static_cast<std::size_t>(sub[k]) * kPiece;
    for (std::size_t c = 0; c < kPiece; ++c) acc[c] = wrap16(std::int32_t{acc[c]} - std::int32_t{row[c]});
  }
}

void relation_add(std::int16_t* acc, const std::int8_t* table, const std::int32_t* rows, std::size_t n) {
  for (std::size_t k = 0; k < n; ++k) {
    const std::int8_t* row = table + static_cast<std::size_t>(rows[k]) * kRelation;
    for (std::size_t c = 0; c < kRelation; ++c) acc[c] = wrap16(std::int32_t{acc[c]} + std::int32_t{row[c]});
  }
}

void clip16_256(std::uint8_t* out, const std::int16_t* in, int shift) {
  for (std::size_t c = 0; c < kPiece; ++c) out[c] = clip(std::int32_t{in[c]} >> shift);
}

void clip16_128(std::uint8_t* out, const std::int16_t* in, int shift) {
  for (std::size_t c = 0; c < kRelation; ++c) out[c] = clip(std::int32_t{in[c]} >> shift);
}

void dense(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in, std::size_t inputs,
           std::size_t outputs) {
  for (std::size_t j = 0; j < outputs; ++j) {
    std::int32_t sum = bias[j];
    const std::int8_t* row = w + j * inputs;
    for (std::size_t i = 0; i < inputs; ++i) sum += std::int32_t{row[i]} * std::int32_t{in[i]};
    out[j] = sum;
  }
}

void dense_256_32(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in) {
  dense(out, w, bias, in, kPiece, kSmall);
}

void dense_32_32(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint8_t* in) {
  dense(out, w, bias, in, kSmall, kSmall);
}

std::int32_t dense_32_1(const std::int8_t* w, std::int32_t bias, const std::uint8_t* in) {
  std::int32_t sum = bias;
  for (std::size_t i = 0; i < kSmall; ++i) sum += std::int32_t{w[i]} * std::int32_t{in[i]};
  return sum;
}

// The scalar path reads every input: it is the definition, and a block of zeros adds zero.
void head1(std::int32_t* out, const std::int8_t* w, const std::int32_t* bias, const std::uint16_t* in) {
  for (std::size_t j = 0; j < kSmall; ++j) {
    std::int32_t sum = bias[j];
    const std::int8_t* row = w + j * kHeadIn;
    for (std::size_t i = 0; i < kHeadIn; ++i) sum += std::int32_t{row[i]} * std::int32_t{in[i]};
    out[j] = sum;
  }
}

void clip32_32(std::uint8_t* out, const std::int32_t* in, int shift) {
  for (std::size_t c = 0; c < kSmall; ++c) out[c] = clip(in[c] >> shift);
}

void pool(std::uint16_t* sums, std::uint16_t* maxes, const std::uint8_t* vec) {
  for (std::size_t c = 0; c < kKernelVector; ++c) {
    const std::uint32_t s = std::uint32_t{sums[c]} + std::uint32_t{vec[c]};
    sums[c] = static_cast<std::uint16_t>(s > 0xFFFFU ? 0xFFFFU : s);
    if (vec[c] > maxes[c]) maxes[c] = vec[c];
  }
}

}  // namespace

constinit const Kernels kScalarKernels = {
    Path::Scalar, &piece_update, &relation_add, &clip16_256, &clip16_128, &dense_256_32, &dense_32_32,
    &dense_32_1,  &head1,        &head1,        &clip32_32,  &pool,
};

}  // namespace fractal::detail

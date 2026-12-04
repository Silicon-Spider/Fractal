// Fractal - src/kernels.cpp
//
// The choice of kernels of include/fractal/kernels.hpp: which paths this build holds,
// which this machine runs, the default path and FRACTAL_SIMD, and the tables.
//
// New code written for Fractal. Compiled like every other file of the library, with no
// wider instruction set: it decides whether the files that have one may run.
//
// THE x86 CHECK, read once (cpu_features), follows Intel's documented procedure (Intel 64
// and IA-32 Architectures Software Developer's Manual, volume 1, chapters 13-15: "Detection
// of Intel AVX instructions" and "Detection of AVX-512 Foundation instructions"): a path's
// instructions may run only when the CPU reports each feature AND the operating system has
// enabled the state of the registers they use, which CPUID.1:ECX.OSXSAVE (bit 27) says
// XGETBV can read from XCR0. XCR0 bits 1 and 2 (SSE and AVX state) must be set for any
// 256-bit register; bits 5, 6 and 7 too (the opmask registers, the upper halves of ZMM0-15,
// ZMM16-31) for AVX-512. The CPU features required are every one the file's compiler flags
// enable, not only the one the file is named for, since the compiler may use any of them
// there: with g++ 16.2, -mavx2 enables SSE3, SSSE3, SSE4.1, SSE4.2, POPCNT, XSAVE, AVX and
// AVX2 (its predefined macros), and -mavx512f -mavx512bw those and AVX512F and AVX512BW.
// The bit numbers are Intel's, as the compilers' <cpuid.h> also defines them (asserted
// below where the header names them).
//
// GCC's own check, __builtin_cpu_supports, is documented only as reporting whether "the
// run-time CPU supports" a feature; its documentation says nothing of the operating
// system. Its source (gcc/common/config/i386/cpuinfo.h at the 16.2.0 release) does read XCR0:
// AVX2 counts only when XCR0 enables SSE and AVX state, and AVX512F and AVX512BW only when
// it enables those and the three AVX-512 states. Since the manual does not promise it, this
// file reads CPUID and XCR0 itself; tests/test_kernels.cpp holds the two to agreeing.

#include "fractal/kernels.hpp"

#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
#include <string>

#include "fractal/net.hpp"
#include "kernels_internal.hpp"

#if defined(FRACTAL_KERNELS_X86)
#include <cpuid.h>
#include <immintrin.h>
#endif

namespace fractal {

// Each kernel's fixed size is the net's shape.
static_assert(kKernelPieceWidth == static_cast<std::size_t>(kAccumulatorWidth));
static_assert(kKernelRelationWidth == static_cast<std::size_t>(kRelationWidth));
static_assert(kKernelEmbedding == static_cast<std::size_t>(kEmbeddingWidth));
static_assert(kKernelEmbedding == static_cast<std::size_t>(kHidden1));
static_assert(kKernelEmbedding == static_cast<std::size_t>(kHidden2));
static_assert(kKernelHeadInputs == static_cast<std::size_t>(kHeadInputs));
static_assert(kKernelVector == static_cast<std::size_t>(kBoardVectorWidth));
// head1's blocks of 32 never straddle two views, and each role's block of 352 and each past
// block of 32 is whole blocks: an empty role is skipped block by block.
static_assert(kPooledWidth % static_cast<int>(kKernelHeadBlock) == 0);
static_assert(kRoleBlockWidth % static_cast<int>(kKernelHeadBlock) == 0);
static_assert(kPastOffsetNear % static_cast<int>(kKernelHeadBlock) == 0);

namespace {

#if defined(FRACTAL_KERNELS_X86)

// CPUID leaf 1, ECX (Intel SDM vol. 2A, CPUID, "Feature Information").
constexpr unsigned kSse3 = 1U << 0;
constexpr unsigned kSsse3 = 1U << 9;
constexpr unsigned kSse41 = 1U << 19;
constexpr unsigned kSse42 = 1U << 20;
constexpr unsigned kPopcnt = 1U << 23;
constexpr unsigned kXsave = 1U << 26;
constexpr unsigned kOsxsave = 1U << 27;
constexpr unsigned kAvx = 1U << 28;
// CPUID leaf 7, sub-leaf 0, EBX ("Structured Extended Feature Flags").
constexpr unsigned kAvx2 = 1U << 5;
constexpr unsigned kAvx512f = 1U << 16;
constexpr unsigned kAvx512bw = 1U << 30;
// XCR0 (Intel SDM vol. 1, "XSAVE-Supported Features and State-Component Bitmaps").
constexpr std::uint64_t kXcr0Avx = 0x6;      // SSE (bit 1) and AVX (bit 2) state
constexpr std::uint64_t kXcr0Avx512 = 0xE6;  // and opmask (5), ZMM_Hi256 (6), Hi16_ZMM (7)

#if defined(bit_SSE3) && defined(bit_SSSE3) && defined(bit_POPCNT) && defined(bit_XSAVE) && defined(bit_OSXSAVE) && \
    defined(bit_AVX) && defined(bit_AVX2) && defined(bit_AVX512F) && defined(bit_AVX512BW)
static_assert(kSse3 == bit_SSE3 && kSsse3 == bit_SSSE3 && kPopcnt == bit_POPCNT && kXsave == bit_XSAVE &&
              kOsxsave == bit_OSXSAVE && kAvx == bit_AVX && kAvx2 == bit_AVX2 && kAvx512f == bit_AVX512F &&
              kAvx512bw == bit_AVX512BW);
#endif
#if defined(bit_SSE4_1) && defined(bit_SSE4_2)
static_assert(kSse41 == bit_SSE4_1 && kSse42 == bit_SSE4_2);
#endif

// XGETBV with ECX = 0: XCR0. Only called once CPUID has reported OSXSAVE.
//  _xgetbv (XSAVE, XGETBV): "Copy up to 64-bits from the value of the extended control
//  register (XCR) specified by a into dst"; 0 is XFEATURE_ENABLED_MASK, XCR0. The function
//  is compiled for XSAVE alone, so this file needs no flag. (g++'s declares it to return a
//  long long: the 64 bits, read as unsigned.)
__attribute__((target("xsave"))) std::uint64_t read_xcr0() { return static_cast<std::uint64_t>(_xgetbv(0)); }

CpuFeatures detect() {
  CpuFeatures f;
  f.x86 = true;
  unsigned eax = 0;
  unsigned ebx = 0;
  unsigned ecx1 = 0;
  unsigned edx = 0;
  if (__get_cpuid(1, &eax, &ebx, &ecx1, &edx) == 0) return f;
  unsigned ebx7 = 0;
  unsigned ecx7 = 0;
  if (__get_cpuid_count(7, 0, &eax, &ebx7, &ecx7, &edx) == 0) ebx7 = 0;
  f.osxsave = (ecx1 & kOsxsave) != 0;
  if (!f.osxsave) return f;
  f.xcr0 = read_xcr0();
  const unsigned leaf1 = kSse3 | kSsse3 | kSse41 | kSse42 | kPopcnt | kXsave | kOsxsave | kAvx;
  const bool avx_state = (f.xcr0 & kXcr0Avx) == kXcr0Avx;
  const bool avx512_state = (f.xcr0 & kXcr0Avx512) == kXcr0Avx512;
  f.avx2_file = avx_state && (ecx1 & leaf1) == leaf1 && (ebx7 & kAvx2) != 0;
  f.avx512_file = f.avx2_file && avx512_state && (ebx7 & kAvx512f) != 0 && (ebx7 & kAvx512bw) != 0;
  return f;
}

#else

CpuFeatures detect() { return CpuFeatures{}; }

#endif

}  // namespace

const CpuFeatures& cpu_features() noexcept {
  static const CpuFeatures features = detect();
  return features;
}

const char* path_name(Path p) noexcept {
  switch (p) {
    case Path::Scalar: return "scalar";
    case Path::Avx2: return "avx2";
    case Path::Avx512: return "avx512";
    case Path::Neon: return "neon";
  }
  return "unknown";
}

bool path_named(const char* name, Path& out) noexcept {
  if (name == nullptr) return false;
  for (const Path p : {Path::Scalar, Path::Avx2, Path::Avx512, Path::Neon}) {
    if (std::strcmp(name, path_name(p)) == 0) {
      out = p;
      return true;
    }
  }
  return false;
}

bool compiled(Path p) noexcept {
  switch (p) {
    case Path::Scalar: return true;
    case Path::Avx2:
    case Path::Avx512:
#if defined(FRACTAL_KERNELS_X86)
      return true;
#else
      return false;
#endif
    case Path::Neon:
#if defined(FRACTAL_KERNELS_NEON)
      return true;
#else
      return false;
#endif
  }
  return false;
}

bool supported(Path p) noexcept {
  if (!compiled(p)) return false;
  switch (p) {
    case Path::Scalar: return true;
    case Path::Avx2: return cpu_features().avx2_file;
    case Path::Avx512: return cpu_features().avx512_file;
    case Path::Neon: return true;  // Advanced SIMD is part of every AArch64 processor
  }
  return false;
}

Path best_path() noexcept {
  for (const Path p : {Path::Avx512, Path::Avx2, Path::Neon}) {
    if (supported(p)) return p;
  }
  return Path::Scalar;
}

Path default_path() {
  const char* value = std::getenv("FRACTAL_SIMD");
  if (value == nullptr || value[0] == '\0') return best_path();
  Path p = Path::Scalar;
  if (!path_named(value, p)) {
    throw std::invalid_argument(std::string("FRACTAL_SIMD=") + value + ": not a path (scalar, avx2, avx512 or neon)");
  }
  return p;
}

const Kernels& kernels(Path p) {
  if (!supported(p)) {
    throw std::invalid_argument(std::string("kernels: the ") + path_name(p) + " path is not " +
                                (compiled(p) ? "supported by this machine" : "in this build"));
  }
  switch (p) {
    case Path::Scalar: return detail::kScalarKernels;
#if defined(FRACTAL_KERNELS_X86)
    case Path::Avx2: return detail::kAvx2Kernels;
    case Path::Avx512: return detail::kAvx512Kernels;
#endif
#if defined(FRACTAL_KERNELS_NEON)
    case Path::Neon: return detail::kNeonKernels;
#endif
    default: break;
  }
  throw std::logic_error("kernels: no table for a supported path");
}

}  // namespace fractal

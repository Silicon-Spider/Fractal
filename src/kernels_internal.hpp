// Fractal - src/kernels_internal.hpp
//
// The tables of kernels each path's file defines (include/fractal/kernels.hpp), declared
// for src/kernels.cpp, which hands them out. Internal to the library.
//
// New code written for Fractal. Like kernels.hpp it defines no inline function and no
// template: the files compiled with a wider instruction set include it (src/kernels_avx2.cpp
// says why that matters). Each table is constant-initialised (constinit), so no code of
// those files runs before one of their kernels is called.

#ifndef FRACTAL_KERNELS_INTERNAL_HPP
#define FRACTAL_KERNELS_INTERNAL_HPP

#include "fractal/kernels.hpp"

namespace fractal::detail {

extern const Kernels kScalarKernels;  // src/kernels_scalar.cpp, every build

#if defined(FRACTAL_KERNELS_X86)
extern const Kernels kAvx2Kernels;    // src/kernels_avx2.cpp
extern const Kernels kAvx512Kernels;  // src/kernels_avx512.cpp
#endif

#if defined(FRACTAL_KERNELS_NEON)
extern const Kernels kNeonKernels;    // src/kernels_neon.cpp
#endif

}  // namespace fractal::detail

#endif  // FRACTAL_KERNELS_INTERNAL_HPP

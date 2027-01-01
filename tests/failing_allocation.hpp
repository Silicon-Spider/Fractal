// Fractal - tests/failing_allocation.hpp
//
// An allocation made to fail, to hold what a routine promises when memory runs out. New code, written
// for Fractal. The operator new of the test program is tests/test_net_file.cpp's (its "allocation
// watch"); this is the part of it another suite can ask for.
//
// NOT IN A SANITISED BUILD, where the operators are the sanitiser's: there kAllocationsCanFail is false,
// no allocation is made to fail, and a case says so.

#ifndef FRACTAL_TESTS_FAILING_ALLOCATION_HPP
#define FRACTAL_TESTS_FAILING_ALLOCATION_HPP

namespace fractal_test {

#if defined(FRACTAL_SANITIZED)
inline constexpr bool kAllocationsCanFail = false;
#else
inline constexpr bool kAllocationsCanFail = true;
#endif

/// This thread's allocations still to succeed before one throws std::bad_alloc; below zero, none is made to.
inline constinit thread_local long long t_allocations_left = -1;

/// Asked by the operator new at every request.
inline bool fail_this_allocation() noexcept { return t_allocations_left >= 0 && t_allocations_left-- == 0; }

/// While it stands, this thread's allocation after the next `succeed` ones fails: one, the later ones succeed again.
class FailingAllocation {
 public:
  explicit FailingAllocation(long long succeed) { t_allocations_left = succeed; }
  ~FailingAllocation() { t_allocations_left = -1; }
  FailingAllocation(const FailingAllocation&) = delete;
  FailingAllocation& operator=(const FailingAllocation&) = delete;
  /// Whether it has failed.
  static bool failed() { return t_allocations_left < 0; }
};

}  // namespace fractal_test

#endif  // FRACTAL_TESTS_FAILING_ALLOCATION_HPP

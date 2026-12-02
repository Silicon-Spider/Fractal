// engine/include/t5d/pool.hpp - Fractal's own (spec 3.3 item 1); not copied.
//
// Per-thread pools for the objects behind the rules engine's handles: boards,
// timelines and chunk lists, each made by std::allocate_shared with a
// PoolAllocator in place of std::make_shared, so the handle types stay what they
// were (std::shared_ptr). A freed block is kept for the next object of its size
// instead of going back to the heap, and the next one is taken from it.
//
// How it holds together (written for Fractal from the spec's wording, G1a ruling
// of 29 November 2026 on item 1):
//
//  * Blocks. Every block is one heap block of a size class (16-byte steps, up to
//    kLargest bytes), so any block can serve any object of its class, on any
//    thread; bigger requests go straight to the heap. A pool never carves blocks
//    out of a larger allocation, so no pool ever frees memory a live object uses:
//    a block goes back to the heap only once its object is gone.
//  * Pools. Each thread that allocates takes a pool (a Hub) of its own. A
//    PoolAllocator records the pool of the thread that made it, and a
//    shared_ptr keeps its allocator in its control block, so a block knows its
//    pool when it is freed.
//  * Release on the pool's own thread puts the block on a plain list: no lock and
//    no locked instruction, only a read of the bound. Release on another thread
//    pushes it onto the pool's shared stack, which only the owner empties, and
//    only whole (so a stack cannot be confused by a block that left and came
//    back). The owner takes the stack when its own list for that size is empty.
//  * A thread that ends first closes its pool's stacks, frees every block it kept
//    and gives the pool back for a later thread. A block of its released after
//    that, on any thread, goes to the heap while the pool is closed, or to the
//    stack of the thread that has taken the pool over. Pools themselves are never
//    freed, only reused, so there are at most as many as threads ever alive at
//    once, and a late release always finds its pool.
//  * Bound. A pool holds at most bound() bytes of free blocks on its own lists,
//    and at most bound() more waiting on its stacks from other threads; a block
//    freed past either goes back to the heap. So T threads hold at most
//    2 * T * bound() bytes of free blocks. Blocks waiting in a size the owner no
//    longer allocates stay until it trims or ends. Lowering the bound frees
//    nothing by itself: each thread sheds what it holds with trim(). stats()
//    reports what the calling thread's pool holds (kept_bytes + waiting_bytes),
//    so that the engine's memory setting can count it once the search has one,
//    as it will count the turn generator's tables (spec 3.3 items 1 and 6).
//
// PoolAllocators are interchangeable (is_always_equal): memory from one may be
// freed through any other, which only decides whose pool keeps the block. An
// allocator carried to another thread allocates from the heap there (only a
// pool's own thread takes from it) and frees to its maker's stack. A container
// that keeps no allocator (t5d/inline_vector.hpp) allocates from the pool of the
// thread that grows it and frees to the pool of the thread that frees it, so a
// one-way flow of such blocks between threads is not pooled.

#ifndef T5D_POOL_HPP
#define T5D_POOL_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace t5d::detail {

namespace pool {

inline constexpr std::size_t kGrain = 16;
inline constexpr std::size_t kClasses = 64;
inline constexpr std::size_t kLargest = kGrain * kClasses;  // larger requests go to the heap
inline constexpr std::size_t kDefaultBound = std::size_t{1} << 20;

class Hub;

/// The calling thread's pool, taken on first use; nullptr once the thread's pools
/// are gone (during its exit) or if none could be made.
Hub* this_thread() noexcept;
void* allocate(Hub* hub, std::size_t bytes);
void deallocate(Hub* hub, void* p, std::size_t bytes) noexcept;

/// What the calling thread's pool holds and has done (all zero without a pool).
struct Stats {
  std::size_t kept_bytes = 0;     // free blocks kept on its own lists: at most bound()
  std::size_t kept_blocks = 0;
  std::size_t waiting_bytes = 0;  // freed by other threads, not yet taken back: at most bound()
  std::uint64_t fresh = 0;        // blocks its own thread took from the heap, of a pooled size
  std::uint64_t reused = 0;       // blocks served from the pool
  std::uint64_t taken_back = 0;   // blocks other threads freed, taken back
  std::uint64_t returned = 0;     // freed blocks sent to the heap over the bound
};
Stats stats() noexcept;

/// The most bytes of free blocks a pool keeps on its own lists, and the most it
/// lets wait from other threads (one setting for every thread). Lowering it
/// frees nothing already held: see trim().
std::size_t bound() noexcept;
void set_bound(std::size_t bytes) noexcept;

/// Frees every block the calling thread's pool keeps, and those waiting for it.
void trim() noexcept;

/// Blocks the pools have taken from the heap and not given back, on every thread:
/// live objects' and free ones kept. Counted only as a block goes to or from the
/// heap, never as one is reused.
std::int64_t heap_blocks() noexcept;

}  // namespace pool

template <class T>
class PoolAllocator {
 public:
  using value_type = T;
  using is_always_equal = std::true_type;
  using propagate_on_container_move_assignment = std::true_type;

  PoolAllocator() noexcept : hub_(pool::this_thread()) {}
  template <class U>
  PoolAllocator(const PoolAllocator<U>& other) noexcept : hub_(other.hub()) {}

  T* allocate(std::size_t n) {
    static_assert(alignof(T) <= pool::kGrain && alignof(T) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__,
                  "PoolAllocator: alignment beyond a size step, or beyond what operator new gives");
    if (n > static_cast<std::size_t>(-1) / sizeof(T)) throw std::bad_array_new_length();
    return static_cast<T*>(pool::allocate(hub_, n * sizeof(T)));
  }
  void deallocate(T* p, std::size_t n) noexcept { pool::deallocate(hub_, p, n * sizeof(T)); }

  /// A container copied on another thread draws on that thread's pool.
  PoolAllocator select_on_container_copy_construction() const noexcept { return PoolAllocator(); }

  pool::Hub* hub() const noexcept { return hub_; }

  template <class U>
  friend bool operator==(const PoolAllocator&, const PoolAllocator<U>&) noexcept {
    return true;
  }

 private:
  pool::Hub* hub_;
};

/// std::make_shared, with the object and its count in a block from the calling thread's pool.
template <class T, class... Args>
std::shared_ptr<T> make_pooled(Args&&... args) {
  return std::allocate_shared<T>(PoolAllocator<std::remove_const_t<T>>(), std::forward<Args>(args)...);
}

}  // namespace t5d::detail

#endif  // T5D_POOL_HPP

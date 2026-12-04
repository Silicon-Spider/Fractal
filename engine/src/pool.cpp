// engine/src/pool.cpp - Fractal's own (spec 3.3 item 1); not copied. The per-thread
// pools of t5d/pool.hpp, which says how they hold together.

#include "t5d/pool.hpp"

#include <array>
#include <atomic>
#include <mutex>
#include <vector>

namespace t5d::detail::pool {

namespace {

struct FreeBlock {
  FreeBlock* next;
};

// The address that marks a closed stack: its pool has no thread.
FreeBlock closed_marker{nullptr};
FreeBlock* const kClosed = &closed_marker;

std::atomic<std::size_t> g_bound{kDefaultBound};
std::atomic<std::int64_t> g_heap_blocks{0};

// Every block the pools take from the heap or give back goes through these two.
void* heap_take(std::size_t bytes) {
  void* p = ::operator new(bytes);
  g_heap_blocks.fetch_add(1, std::memory_order_relaxed);
  return p;
}
void heap_give(void* p) noexcept {
  ::operator delete(p);
  g_heap_blocks.fetch_sub(1, std::memory_order_relaxed);
}

constexpr std::size_t class_of(std::size_t bytes) noexcept {
  return bytes == 0 ? 0 : (bytes - 1) / kGrain;
}
constexpr std::size_t class_bytes(std::size_t cls) noexcept { return (cls + 1) * kGrain; }
static_assert(class_of(0) == 0 && class_of(1) == 0 && class_of(kGrain) == 0 && class_of(kGrain + 1) == 1,
              "pool: the first size class is 1 to kGrain bytes");
static_assert(class_of(kLargest) == kClasses - 1 && class_bytes(kClasses - 1) == kLargest,
              "pool: the last size class ends at kLargest bytes");

void free_chain(FreeBlock* b) noexcept {
  while (b != nullptr && b != kClosed) {
    FreeBlock* next = b->next;
    heap_give(static_cast<void*>(b));
    b = next;
  }
}

}  // namespace

class Hub {
 public:
  Hub() noexcept {
    for (auto& s : waiting_) s.store(nullptr, std::memory_order_relaxed);
  }

  // ---- the owner's side: only the thread whose pool this is -----------------------

  void* take(std::size_t cls) {
    if (FreeBlock* b = own_[cls]; b != nullptr) {
      own_[cls] = b->next;
      stats_.kept_bytes -= class_bytes(cls);
      --stats_.kept_blocks;
      ++stats_.reused;
      return b;
    }
    if (FreeBlock* b = take_back(cls); b != nullptr) {
      ++stats_.reused;
      return b;
    }
    void* p = heap_take(class_bytes(cls));
    ++stats_.fresh;
    return p;
  }

  void keep(std::size_t cls, void* p) noexcept {
    if (stats_.kept_bytes + class_bytes(cls) > g_bound.load(std::memory_order_relaxed)) {
      ++stats_.returned;
      heap_give(p);
      return;
    }
    auto* b = static_cast<FreeBlock*>(p);
    b->next = own_[cls];
    own_[cls] = b;
    stats_.kept_bytes += class_bytes(cls);
    ++stats_.kept_blocks;
  }

  // Frees everything kept and waiting; leaves the stacks open.
  void trim() noexcept {
    for (std::size_t cls = 0; cls < kClasses; ++cls) {
      free_chain(own_[cls]);
      own_[cls] = nullptr;
      FreeBlock* waiting = waiting_[cls].exchange(nullptr, std::memory_order_acquire);
      waiting_bytes_.fetch_sub(bytes_in(waiting, cls), std::memory_order_relaxed);
      free_chain(waiting);
    }
    stats_.kept_bytes = 0;
    stats_.kept_blocks = 0;
  }

  // The thread is ending: frees everything and closes the stacks, so that later
  // releases go to the heap until another thread takes the pool.
  void close() noexcept {
    for (std::size_t cls = 0; cls < kClasses; ++cls) {
      free_chain(own_[cls]);
      own_[cls] = nullptr;
      FreeBlock* waiting = waiting_[cls].exchange(kClosed, std::memory_order_acq_rel);
      waiting_bytes_.fetch_sub(bytes_in(waiting, cls), std::memory_order_relaxed);
      free_chain(waiting);
    }
    stats_ = Stats{};
  }

  // A thread takes the pool over.
  void reopen() noexcept {
    for (auto& s : waiting_) s.store(nullptr, std::memory_order_release);
  }

  Stats stats() const noexcept {
    Stats s = stats_;
    // Read while other threads give: it counts a block from just before it is
    // pushed, so for a moment it can be above what the stacks hold, never below.
    const std::ptrdiff_t waiting = waiting_bytes_.load(std::memory_order_relaxed);
    s.waiting_bytes = waiting > 0 ? static_cast<std::size_t>(waiting) : 0;
    return s;
  }

  // ---- any other thread ---------------------------------------------------------------

  // The block's bytes are counted as waiting before it is pushed, and uncounted
  // again if it is not pushed. So the count is never below what the stacks hold,
  // and no block is pushed unless the count with it was within the bound: what
  // waits never passes the bound, however the threads interleave.
  void give(std::size_t cls, void* p) noexcept {
    const auto bytes = static_cast<std::ptrdiff_t>(class_bytes(cls));
    const std::ptrdiff_t counted = waiting_bytes_.fetch_add(bytes, std::memory_order_relaxed) + bytes;
    if (counted < 0 || static_cast<std::size_t>(counted) > g_bound.load(std::memory_order_relaxed)) {
      waiting_bytes_.fetch_sub(bytes, std::memory_order_relaxed);
      heap_give(p);
      return;
    }
    auto* b = static_cast<FreeBlock*>(p);
    FreeBlock* head = waiting_[cls].load(std::memory_order_relaxed);
    do {
      if (head == kClosed) {
        waiting_bytes_.fetch_sub(bytes, std::memory_order_relaxed);
        heap_give(p);
        return;
      }
      b->next = head;
    } while (!waiting_[cls].compare_exchange_weak(head, b, std::memory_order_release,
                                                  std::memory_order_relaxed));
  }

 private:
  static std::size_t count(FreeBlock* b) noexcept {
    std::size_t n = 0;
    for (; b != nullptr && b != kClosed; b = b->next) ++n;
    return n;
  }
  static std::ptrdiff_t bytes_in(FreeBlock* b, std::size_t cls) noexcept {
    return static_cast<std::ptrdiff_t>(count(b) * class_bytes(cls));
  }

  // Takes back what other threads freed into this size: one block to use, the rest
  // kept within the bound. Called only when the own list of that size is empty.
  FreeBlock* take_back(std::size_t cls) noexcept {
    if (waiting_[cls].load(std::memory_order_relaxed) == nullptr) return nullptr;
    FreeBlock* b = waiting_[cls].exchange(nullptr, std::memory_order_acquire);
    if (b == nullptr) return nullptr;
    std::size_t taken = 1;
    for (FreeBlock* rest = b->next; rest != nullptr; ++taken) {
      FreeBlock* next = rest->next;
      keep(cls, rest);
      rest = next;
    }
    waiting_bytes_.fetch_sub(static_cast<std::ptrdiff_t>(taken * class_bytes(cls)), std::memory_order_relaxed);
    stats_.taken_back += taken;
    b->next = nullptr;
    return b;
  }

  std::array<FreeBlock*, kClasses> own_{};
  Stats stats_{};
  std::array<std::atomic<FreeBlock*>, kClasses> waiting_;
  std::atomic<std::ptrdiff_t> waiting_bytes_{0};
};

namespace {

// Pools without a thread, for the next thread to take. Never destroyed, like the
// pools: a release during the process's exit can still reach them.
std::mutex& spare_lock() {
  static auto* m = new std::mutex;
  return *m;
}
std::vector<Hub*>& spare_hubs() {
  static auto* v = new std::vector<Hub*>;
  return *v;
}

// The calling thread's pool. Plain values, readable at any point of the thread's
// exit; the Owner's destructor gives the pool back and marks the thread gone.
thread_local Hub* tl_hub = nullptr;
thread_local bool tl_gone = false;

struct Owner {
  ~Owner() {
    Hub* h = tl_hub;
    tl_hub = nullptr;
    tl_gone = true;
    if (h == nullptr) return;
    h->close();
    try {
      std::lock_guard<std::mutex> lock(spare_lock());
      spare_hubs().push_back(h);
    } catch (...) {
      // Not kept for reuse: the pool stays closed, and late releases still find it.
    }
  }
  void touch() noexcept {}
};
thread_local Owner tl_owner;

Hub* acquire() noexcept {
  try {
    Hub* h = nullptr;
    {
      std::lock_guard<std::mutex> lock(spare_lock());
      if (!spare_hubs().empty()) {
        h = spare_hubs().back();
        spare_hubs().pop_back();
      }
    }
    if (h != nullptr) {
      h->reopen();
    } else {
      h = new Hub();
    }
    tl_owner.touch();  // its destructor gives the pool back when the thread ends
    tl_hub = h;
    return h;
  } catch (...) {
    return nullptr;  // no pool: blocks come from the heap and go back to it
  }
}

}  // namespace

Hub* this_thread() noexcept {
  if (tl_hub != nullptr) return tl_hub;
  if (tl_gone) return nullptr;
  return acquire();
}

void* allocate(Hub* hub, std::size_t bytes) {
  if (bytes > kLargest) return heap_take(bytes);
  const std::size_t cls = class_of(bytes);
  // Only the pool's own thread takes from it; an allocator carried to another
  // thread gets a fresh block, which any pool of its size can take later.
  if (hub == nullptr || hub != tl_hub) return heap_take(class_bytes(cls));
  return hub->take(cls);
}

void deallocate(Hub* hub, void* p, std::size_t bytes) noexcept {
  if (p == nullptr) return;
  if (bytes > kLargest || hub == nullptr) {
    heap_give(p);
    return;
  }
  const std::size_t cls = class_of(bytes);
  if (hub == tl_hub) {
    hub->keep(cls, p);
  } else {
    hub->give(cls, p);
  }
}

Stats stats() noexcept { return tl_hub != nullptr ? tl_hub->stats() : Stats{}; }

std::size_t bound() noexcept { return g_bound.load(std::memory_order_relaxed); }
void set_bound(std::size_t bytes) noexcept { g_bound.store(bytes, std::memory_order_relaxed); }

void trim() noexcept {
  if (tl_hub != nullptr) tl_hub->trim();
}

std::int64_t heap_blocks() noexcept { return g_heap_blocks.load(std::memory_order_relaxed); }

}  // namespace t5d::detail::pool

// src/small_blocks.cpp - the programs' own operator new and delete: small blocks from per-thread lists.
// fractal/small_blocks.hpp says how it holds together and which programs link it.

#include "fractal/small_blocks.hpp"

#ifdef FRACTAL_SANITIZED

namespace fractal::small_blocks {
bool is_small(const void*) noexcept { return false; }
std::size_t block_bytes(std::size_t n) noexcept { return n; }
std::size_t batch_blocks(std::size_t) noexcept { return 0; }
std::size_t committed() noexcept { return 0; }
void set_limit(std::size_t) noexcept {}
bool checked() noexcept { return false; }
FaultHandler set_fault_handler(FaultHandler) noexcept { return nullptr; }
}  // namespace fractal::small_blocks

#else

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#if defined(__GNUC__)
#define FRACTAL_APART [[gnu::noinline]]
#else
#define FRACTAL_APART
#endif

namespace fractal::small_blocks {
namespace {

#ifdef FRACTAL_CHECK_BLOCKS
constexpr bool kChecked = true;
#else
constexpr bool kChecked = false;
#endif

constexpr std::size_t kGrain = 16;         // every block's size is a multiple of it, and its address too
constexpr std::size_t kFine = 256;         // sizes go up by kGrain to here, then four to a doubling
constexpr unsigned kFineTop = std::bit_width(kFine) - 1;  // kFine is 2^kFineTop
constexpr unsigned kFineClasses = kFine / kGrain;         // classes 1 to this are the fine ones; no block is of class 0
constexpr unsigned kClasses = 1 + kFineClasses + 4 * (std::bit_width(kLargest) - 1 - kFineTop);
constexpr std::size_t kSlabs = kRange / kSlabBytes;
constexpr std::size_t kRunBytes = 8 << 10;  // about what is cut from a slab at a time
static_assert(sizeof(void*) == 8, "small blocks: a 64-bit address space");
static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ <= kGrain, "small blocks: operator new's alignment is the grain at most");
static_assert(std::has_single_bit(kSlabBytes) && kSlabBytes % (std::size_t{64} << 10) == 0,
              "small blocks: a slab is a whole number of the system's pages");

constexpr unsigned class_of(std::size_t n) noexcept {
  if (n <= kFine) return static_cast<unsigned>((n + kGrain - 1) / kGrain);  // 0 for 0: see take_slow()
  const auto top = static_cast<unsigned>(std::bit_width(n - 1)) - 1;        // 2^top <= n - 1 < 2^(top + 1)
  return 1 + kFineClasses + (top - kFineTop) * 4 + static_cast<unsigned>(((n - 1) >> (top - 2)) & 3);
}
constexpr std::size_t bytes_of(unsigned c) noexcept {
  if (c <= kFineClasses) return std::size_t{c} * kGrain;
  const unsigned k = c - 1 - kFineClasses;
  return (std::size_t{5} + k % 4) << (kFineTop - 2 + k / 4);
}
// How many blocks are in one batch of a class.
constexpr std::uint32_t batch_of(unsigned c) noexcept {
  return static_cast<std::uint32_t>(std::max<std::size_t>(2, kBatchBytes / bytes_of(c)));
}
constexpr bool classes_fit() noexcept {
  for (unsigned c = 1; c < kClasses; ++c) {
    const std::size_t b = bytes_of(c);
    if (b % kGrain != 0 || class_of(b) != c || class_of(bytes_of(c - 1) + 1) != c) return false;
  }
  return bytes_of(kClasses - 1) == kLargest;
}
static_assert(classes_fit(), "small blocks: every request gets the least class that holds it");

// A free block. The blocks of a list are linked by next. A whole list put aside - a batch - is known by its first block,
// which also has the number of blocks and the next batch of the stock.
struct Free {
  Free* next;
  std::uint32_t batch;  // the unit (see below) of the next batch's first block; 0: none
  std::uint32_t count;
};
static_assert(sizeof(Free) <= kGrain);
// A unit: a block's distance from the start of the range, in grains. Slab 0 is never used, so that 0 is no block.
static_assert(kRange / kGrain <= std::size_t{1} << 32);

// Where the range starts. Until it is reserved, and if it cannot be: an address that no block's can be less than kRange
// above, so that every block is malloc's.
constexpr std::uintptr_t kNowhere = std::uintptr_t{1} << 63;
constinit std::atomic<std::uintptr_t> range_start{kNowhere};
constinit std::uint8_t slab_class[kSlabs]{};  // written before the slab's first block is handed out

std::uintptr_t start() noexcept { return range_start.load(std::memory_order_relaxed); }
std::size_t distance(const void* p) noexcept { return reinterpret_cast<std::uintptr_t>(p) - start(); }
std::uint32_t unit(const Free* f) noexcept { return static_cast<std::uint32_t>(distance(f) / kGrain); }
Free* block(std::uint32_t u) noexcept { return reinterpret_cast<Free*>(start() + std::size_t{u} * kGrain); }

// ---- the system ------------------------------------------------------------------------------

void* reserve(std::size_t bytes) noexcept {
#ifdef _WIN32
  return VirtualAlloc(nullptr, bytes, MEM_RESERVE, PAGE_NOACCESS);
#else
  int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#ifdef MAP_NORESERVE
  flags |= MAP_NORESERVE;
#endif
  void* p = mmap(nullptr, bytes, PROT_NONE, flags, -1, 0);
  return p == MAP_FAILED ? nullptr : p;
#endif
}
bool commit(void* p, std::size_t bytes) noexcept {
#ifdef _WIN32
  return VirtualAlloc(p, bytes, MEM_COMMIT, PAGE_READWRITE) != nullptr;
#else
  return mprotect(p, bytes, PROT_READ | PROT_WRITE) == 0;
#endif
}

// ---- the checked build -------------------------------------------------------------------------

[[maybe_unused]] void say_and_stop(const char* what, const void* p) noexcept {
  std::fprintf(stderr, "small blocks: %s (block %p)\n", what, p);
  std::abort();
}
constinit std::atomic<FaultHandler> fault_handler{&say_and_stop};
void fault(const char* what, const void* p) noexcept { fault_handler.load()(what, p); }

constexpr int kHanded = 0xCD, kFreed = 0xDD;
constexpr std::size_t kBitsPerSlab = kSlabBytes / kGrain / 8;  // bytes of marks
constexpr std::size_t kMarkPage = std::size_t{64} << 10;       // a whole number of any system's pages
constinit std::atomic<std::atomic<std::uint8_t>*> marks{nullptr};

bool commit_marks(std::size_t slab) noexcept {
  auto* const first = reinterpret_cast<unsigned char*>(marks.load());
  return commit(first + slab * kBitsPerSlab / kMarkPage * kMarkPage, kMarkPage);
}
std::atomic<std::uint8_t>& mark(std::size_t d) noexcept { return marks.load(std::memory_order_relaxed)[d / kGrain / 8]; }
std::uint8_t mark_bit(std::size_t d) noexcept { return static_cast<std::uint8_t>(1u << (d / kGrain % 8)); }

// A block on its way out. Past the link, it must be as it was left when it was freed or cut.
void check_taken(void* p, std::size_t bytes) noexcept {
  const auto* const b = static_cast<const unsigned char*>(p);
  for (std::size_t i = sizeof(Free); i < bytes; ++i) {
    if (b[i] != kFreed) {
      fault("written to after it was freed", p);
      break;
    }
  }
  std::memset(p, kHanded, bytes);
  const std::size_t d = distance(p);
  mark(d).fetch_or(mark_bit(d));
}
// A block on its way back. False: it is not one.
bool check_given(void* p, std::size_t asked, bool sized) noexcept {
  const std::size_t d = distance(p);
  const unsigned c = slab_class[d / kSlabBytes];
  if (c == 0 || d % kSlabBytes % bytes_of(c) != 0) {
    fault("freed, but no block starts there", p);
    return false;
  }
  if (sized && std::max(class_of(asked), 1u) != c) {
    fault("freed with a size that is not its own", p);
    return false;
  }
  if ((mark(d).fetch_and(static_cast<std::uint8_t>(~mark_bit(d))) & mark_bit(d)) == 0) {
    fault("freed twice, or never handed out", p);
    return false;
  }
  std::memset(static_cast<unsigned char*>(p) + sizeof(Free), kFreed, bytes_of(c) - sizeof(Free));
  return true;
}

// ---- what the threads share --------------------------------------------------------------------

// A lock that needs no construction and is never destroyed, since blocks are taken before the first constructor of a
// program and freed after its last destructor; std::mutex does not promise that everywhere. It is held for a few
// instructions, or while blocks are cut or a slab is taken, which is rare.
class Lock {
 public:
  void lock() noexcept {
    for (int tries = 0; taken_.exchange(true, std::memory_order_acquire); ++tries) {
      while (taken_.load(std::memory_order_relaxed)) {
        if (++tries > 64) std::this_thread::yield();
      }
    }
  }
  void unlock() noexcept { taken_.store(false, std::memory_order_release); }

 private:
  std::atomic<bool> taken_{false};
};

constinit Lock slab_lock;  // over the next two, and taken after a stock's lock, never before
constinit std::size_t slabs_used = 1;  // slab 0 is never used
constinit bool reserve_tried = false;
constinit std::atomic<std::size_t> slab_limit{kSlabs - 1};
constinit std::atomic<std::size_t> slabs_taken{0};

// A new slab for a class; 0 if there is none to have.
std::uintptr_t new_slab(unsigned c) noexcept {
  const std::lock_guard<Lock> hold(slab_lock);
  if (!reserve_tried) {
    reserve_tried = true;
    void* const range = reserve(kRange);
    if (kChecked && range != nullptr) {
      marks.store(static_cast<std::atomic<std::uint8_t>*>(reserve(kSlabs * kBitsPerSlab)));
      if (marks.load() == nullptr) return 0;
    }
    if (range != nullptr) range_start.store(reinterpret_cast<std::uintptr_t>(range));
  }
  if (start() == kNowhere || slabs_used >= kSlabs || slabs_used > slab_limit.load()) return 0;
  const std::uintptr_t slab = start() + slabs_used * kSlabBytes;
  if (!commit(reinterpret_cast<void*>(slab), kSlabBytes)) return 0;
  if (kChecked && !commit_marks(slabs_used)) return 0;
  slab_class[slabs_used] = static_cast<std::uint8_t>(c);
  slabs_taken.store(slabs_used);
  ++slabs_used;
  return slab;
}

// A class's shared stock: whole batches, and the rest of the slab being cut up.
struct alignas(64) Stock {
  Lock lock;
  std::uint32_t batches = 0;  // the unit of the first batch's first block; 0: none
  std::uintptr_t cut = 0, end = 0;
};
constinit Stock stocks[kClasses];

void put_batch(unsigned c, Free* first, std::uint32_t count) noexcept {
  Stock& s = stocks[c];
  first->count = count;
  const std::lock_guard<Lock> hold(s.lock);
  first->batch = s.batches;
  s.batches = unit(first);
}

// A batch of the stock, or blocks newly cut; nullptr if there is no memory for either.
Free* get_batch(unsigned c) noexcept {
  Stock& s = stocks[c];
  const std::lock_guard<Lock> hold(s.lock);
  if (s.batches != 0) {
    Free* const first = block(s.batches);
    s.batches = first->batch;
    return first;
  }
  const std::size_t bytes = bytes_of(c);
  if (s.end - s.cut < bytes) {
    const std::uintptr_t slab = new_slab(c);
    if (slab == 0) return nullptr;
    s.cut = slab;
    s.end = slab + kSlabBytes;
  }
  const std::size_t count =
      std::min({std::max<std::size_t>(1, kRunBytes / bytes), std::size_t{batch_of(c)}, (s.end - s.cut) / bytes});
  Free* next = nullptr;
  for (std::size_t k = count; k-- > 0;) {  // the lowest address is handed out first
    void* const p = reinterpret_cast<void*>(s.cut + k * bytes);
    if (kChecked) std::memset(p, kFreed, bytes);
    next = ::new (p) Free{next, 0, 0};
  }
  next->count = static_cast<std::uint32_t>(count);
  s.cut += count * bytes;
  return next;
}

// ---- what a thread has of its own ----------------------------------------------------------------

// All zero means: nothing to take and no room to give, so a thread's first use of a class, either way, goes the slow
// way. So does every use after the thread's lists have been handed over.
struct List {
  Free* first;
  std::uint32_t room;   // how many more blocks the list may take; with first, a full batch in all
  std::uint32_t spare;  // the unit of a full batch put aside; 0: none
};
constinit thread_local List lists[kClasses]{};
enum class Stage : std::uint8_t { New, Open, Over };
constinit thread_local Stage stage = Stage::New;

void hand_over() noexcept {
  stage = Stage::Over;
  for (unsigned c = 1; c < kClasses; ++c) {
    List& l = lists[c];
    if (l.first != nullptr) put_batch(c, l.first, batch_of(c) - l.room);
    if (l.spare != 0) put_batch(c, block(l.spare), batch_of(c));
    l = List{};
  }
}
struct HandOver {
  ~HandOver() { hand_over(); }
  void touch() noexcept {}
};
thread_local HandOver at_the_end;

// Whether the thread may keep lists: from its first use until they are handed over.
bool open() noexcept {
  if (stage == Stage::New) {
    for (unsigned c = 1; c < kClasses; ++c) lists[c].room = batch_of(c);
    stage = Stage::Open;  // before the next line, which may itself allocate
    at_the_end.touch();   // its destructor runs when the thread ends
  }
  return stage == Stage::Open;
}

// The thread's list of the class is empty. nullptr: no small block is to be had.
Free* refill(unsigned c) noexcept {
  const bool keeps = open();
  List& l = lists[c];
  if (l.first != nullptr) {  // opening the lists has filled this one
    Free* const f = l.first;
    l.first = f->next;
    ++l.room;
    return f;
  }
  Free* f = nullptr;
  if (l.spare != 0) {
    f = block(l.spare);
    l.spare = 0;
  } else {
    f = get_batch(c);
    if (f == nullptr) return nullptr;
  }
  Free* const rest = f->next;
  const std::uint32_t count = f->count;
  if (keeps) {
    l.first = rest;
    l.room = batch_of(c) - (count - 1);
  } else if (rest != nullptr) {
    put_batch(c, rest, count - 1);
  }
  return f;
}

// The thread's list of the class has no room.
FRACTAL_APART void give_slow(Free* f, unsigned c) noexcept {
  if (!open()) {
    f->next = nullptr;
    put_batch(c, f, 1);
    return;
  }
  List& l = lists[c];
  if (l.room == 0) {  // a full batch: put it aside, and the one put aside before it goes to the stock
    if (l.spare != 0) put_batch(c, block(l.spare), batch_of(c));
    l.first->count = batch_of(c);
    l.spare = unit(l.first);
    l.first = nullptr;
    l.room = batch_of(c);
  }
  f->next = l.first;
  l.first = f;
  --l.room;
}

FRACTAL_APART void* take_slow(std::size_t n) {
  for (;;) {
    if (n <= kLargest) {
      const unsigned c = std::max(class_of(n), 1u);
      if (Free* const f = refill(c)) {
        if (kChecked) check_taken(f, bytes_of(c));
        return f;
      }
    }
    if (void* const p = std::malloc(std::max<std::size_t>(n, 1))) return p;
    const std::new_handler handler = std::get_new_handler();
    if (handler == nullptr) throw std::bad_alloc();
    handler();
  }
}

inline void* take(std::size_t n) {
  if (n <= kLargest) [[likely]] {
    const unsigned c = class_of(n);
    List& l = lists[c];
    if (Free* const f = l.first) [[likely]] {
      l.first = f->next;
      ++l.room;
      if (kChecked) check_taken(f, bytes_of(c));
      return f;
    }
  }
  return take_slow(n);
}

inline void give(void* p, std::size_t asked, bool sized) noexcept {
  const std::size_t d = distance(p);
  if (d < kRange) [[likely]] {
    if (kChecked && !check_given(p, asked, sized)) return;
    const unsigned c = slab_class[d / kSlabBytes];
    List& l = lists[c];
    Free* const f = static_cast<Free*>(p);
    if (l.room != 0) [[likely]] {
      f->next = l.first;
      l.first = f;
      --l.room;
      return;
    }
    give_slow(f, c);
    return;
  }
  std::free(p);
}

}  // namespace

bool is_small(const void* p) noexcept { return distance(p) < kRange; }
std::size_t block_bytes(std::size_t n) noexcept { return bytes_of(std::max(class_of(n), 1u)); }
std::size_t batch_blocks(std::size_t n) noexcept { return batch_of(std::max(class_of(n), 1u)); }
std::size_t committed() noexcept { return slabs_taken.load() * kSlabBytes; }
void set_limit(std::size_t bytes) noexcept { slab_limit.store(std::min(bytes / kSlabBytes, kSlabs - 1)); }
bool checked() noexcept { return kChecked; }
FaultHandler set_fault_handler(FaultHandler handler) noexcept { return fault_handler.exchange(handler); }

}  // namespace fractal::small_blocks

// The forms with an alignment are the standard library's, with their own delete; its nothrow forms call these.
void* operator new(std::size_t n) { return fractal::small_blocks::take(n); }
void* operator new[](std::size_t n) { return fractal::small_blocks::take(n); }
void operator delete(void* p) noexcept { fractal::small_blocks::give(p, 0, false); }
void operator delete[](void* p) noexcept { fractal::small_blocks::give(p, 0, false); }
void operator delete(void* p, std::size_t n) noexcept { fractal::small_blocks::give(p, n, true); }
void operator delete[](void* p, std::size_t n) noexcept { fractal::small_blocks::give(p, n, true); }

#endif  // FRACTAL_SANITIZED

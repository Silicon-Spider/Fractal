// fractal/small_blocks.hpp - the programs' own operator new and delete (src/small_blocks.cpp).
//
// A search takes and frees many small blocks, nearly all of them on one thread and in a few sizes, and the system's
// allocator is a large part of what it spends outside its own code. src/small_blocks.cpp replaces the global operator
// new and delete of a program that links it. It changes no answer: only where a block comes from.
//
// WHO LINKS IT. Programs only, by fractal_small_blocks() in CMakeLists.txt, never a library: a program may have one
// replacement, and some tests and tools bring their own, to count allocations or make one fail. A sanitised build leaves
// operator new to the sanitiser's runtime: there the file is empty but for the functions below, which then say that
// nothing is small.
//
// HOW IT HOLDS TOGETHER.
//  * Sizes. A request of up to kLargest bytes is rounded up to one of 44 sizes: every 16 bytes to 256, then four to a
//    doubling. So every block is aligned to 16 bytes, as operator new must. Larger requests go to malloc.
//  * Slabs. Small blocks are cut from slabs of 256 KiB, one size to a slab, all in one range of addresses reserved at the
//    first use. An address alone therefore says whether a block is small and what its size is: nothing is kept beside it.
//  * Threads. A thread keeps the blocks it frees, by size, in lists of its own, and takes from them first: no lock and no
//    locked instruction. It does not matter which thread a block came from.
//  * Batches. A thread keeps at most two batches of a size (kBatchBytes each, or two blocks). A third goes to the size's
//    shared stock, whole and in constant time, and a thread that has run out takes a batch from there before it cuts new
//    blocks. So blocks that one thread takes and another frees come round again.
//  * The end of a thread. Its lists go to the shared stock. A block freed later still, by a destructor that runs after
//    that, goes there on its own.
//  * Memory. A slab is never given back to the system and never changes its size, so what the program holds is, for each
//    size, the most it ever had in use at once, and the threads' batches. Those peaks come at different times, so a program
//    that goes from game to game keeps growing, more and more slowly, far past what it ever had in use. Self-play at 300
//    nodes a move never had more than 9 MiB of small blocks in use at once; it held 46 MiB of slabs after 60 games, and
//    after 300 the process had about twice what it has with the system's allocator (162 MiB against 83). Hence so few
//    sizes: with 84 of them it was 71 MiB after the 60 games. set_limit() bounds the slabs; past it, and when the system
//    has no more to give, a small request goes to malloc like a large one.
//  * When memory runs out. As the standard has it: the new-handler is called and the request tried again, and without a
//    handler std::bad_alloc is thrown.
//  * What is not replaced. The forms with an alignment stay the system's, with their own delete. The nothrow forms are the
//    standard library's, which call the ones here.
//
// THE CHECKED BUILD (FRACTAL_CHECK_BLOCKS defined) also keeps one bit for every 16 bytes that says whether a block is in
// use. It catches a block freed twice, a pointer that is no block's start, a size that is not the block's, and a write
// into a block after it was freed (when it is next handed out). It fills blocks with 0xCD when they are handed out and 0xDD
// when they are freed. It is slower, and for tests and for hunting a fault.

#ifndef FRACTAL_SMALL_BLOCKS_HPP
#define FRACTAL_SMALL_BLOCKS_HPP

#include <cstddef>

namespace fractal::small_blocks {

inline constexpr std::size_t kLargest = std::size_t{32} << 10;     // the largest small request, in bytes
inline constexpr std::size_t kSlabBytes = std::size_t{256} << 10;  // one size's blocks are cut from slabs of this
inline constexpr std::size_t kBatchBytes = std::size_t{64} << 10;  // what a thread keeps of a size: two batches at most
inline constexpr std::size_t kRange = std::size_t{32} << 30;       // addresses reserved (not memory)

/// Whether the block came from a slab. False for one from malloc, and always in a sanitised build.
bool is_small(const void* block) noexcept;

/// The bytes a request of n gets when it is small (n up to kLargest; 16 for 0).
std::size_t block_bytes(std::size_t n) noexcept;

/// How many blocks of the size of a request of n are in one batch.
std::size_t batch_blocks(std::size_t n) noexcept;

/// The memory of all slabs taken so far. It never falls.
std::size_t committed() noexcept;

/// No slab is taken that would bring committed() above this. What is held already stays. At first: kRange.
void set_limit(std::size_t bytes) noexcept;

/// Whether this is the checked build.
bool checked() noexcept;

/// The checked build calls this on a fault; once it returns, the free that was wrong is left undone. The first handler
/// says what happened on standard error and ends the program. Gives back the handler it replaces.
using FaultHandler = void (*)(const char* what, const void* block) noexcept;
FaultHandler set_fault_handler(FaultHandler handler) noexcept;

}  // namespace fractal::small_blocks

#endif  // FRACTAL_SMALL_BLOCKS_HPP

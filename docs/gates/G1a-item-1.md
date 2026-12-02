# G1a, item 1: positions that copy without the heap

Item 1 of spec §3.3 as ruled on 29 November 2026 (`docs/gates/G1a-rulings-corpus-and-item-1.md`): a copied position's timeline table is held inline for up to four timelines and comes from per-thread pools beyond that; boards, timelines and chunk lists come from per-thread pools; "No pool frees memory that a live object still uses, whichever thread ends first. Each thread's pools keep a bounded amount, counted against the engine's memory setting, as the generator's tables are." The target was 51 allocations or fewer for the eight-turn node on positions under 50 boards. Done on 2 December 2026 in three steps, each committed alone and checked in full. The measurements are entry 9 of `docs/MEASUREMENTS.md`.

## Summary

- **Heap allocations, on t0database turn starts:**

  | | After item 6d | After item 1 | Target |
  | --- | ---: | ---: | ---: |
  | Construction, under 50 boards | 3.15 | 2.15 | 18 |
  | Eight-turn node, under 50 boards | 87.88 | 40.82 | 51 |
  | Eight-turn node, 50 to 99 boards | 150.01 | 86.71 | |
  | Eight-turn node, 100 to 199 boards | 256.16 | 164.79 | |

- **The target of 51 is met,** at 40.82, as the estimate put it (about 41 to 42; `G1a-item-1-estimate.md`). At 50 to 99 boards the estimate said 86.7.
- **Faster:** the eight-turn node is 4.6% faster under 50 boards (23,016 to 21,959 ns) and 2.6% at 50 to 99 boards, at the low end of G0's estimate for item 1 after item 6 (2% to 15%).
- **No answer changed.** Both pins of `tests/test_legality.cpp` hold after every step. `fractal-legality --verify` agrees on all 22,761 turn starts after every step, at eight turns and at twelve. Both suites pass after every step. The commit tier passes after every step, and the nightly tier after the last (oracle layer ok, engine differential passed, the same four rulesets gated as after the corpus change).
- **A review came first.** The three steps were first written on a side branch; agents reviewed them (57 findings on the code, 20 on the tests) and two more settled the findings. One was important: blocks released by other threads had no bound. It is fixed, the fixes were folded into the steps, and the steps were made again on this branch.
- **Every new or changed test case was shown to fail under a planted fault,** 33 faults in all. One fault failed no case at first, and a case was strengthened until it did.
- **The memory bound is nearly full in the deepest case measured:** with 64 searches nested, a thread's handle pools keep 1,037,840 bytes of free blocks, 99% of the 1 MiB bound. Nothing went back over it. A ruling is asked for below.

**Who decided what.** On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question or consult it if you should edit the spec doc and if it says yes get that agent to do the edit." The questions item 1 raised went to such agents, with the findings of the review, and the last of them finished the item. Their decisions are marked **(delegate)** and listed again at the end, so that the owner can reverse any of them.

## The design, in Fractal's own words

Written from the ruled wording. No allocator library and no other engine was read for it; the ideas are common ones (a list only the owner touches beside a stack the owner takes whole; an ended thread's pool adopted by a later thread), and none of the oracle checkouts or of Temporal-5D holds anything like it (checked by search; the harness's copy check passes on the new files).

- **The table.** `t5d/inline_vector.hpp` is a sequence that keeps up to N elements inside the object and takes one block beyond that. A `Multiverse`'s timeline table is one with N = 4. It keeps no allocator: its block comes from the pool of the thread that grows it and goes to the pool of the thread that frees it.
- **Blocks.** `t5d/pool.hpp` gives every thread that allocates a pool of its own. Every block is one heap block of a size class, 16 bytes apart up to 1,024; a larger request goes straight to the heap. A pool never carves blocks out of a larger allocation. That is what makes the first ruled sentence true by construction: a block goes back to the heap only once its object is gone, so no pool can free memory a live object uses, whichever thread ends first.
- **Handles.** Boards, timelines and chunk lists are made with `std::allocate_shared` and a `PoolAllocator` in place of `std::make_shared`, so the handle types are what they were. The handle keeps its allocator, which names the pool of the thread that made it.
- **Release, as built.**
  - On the pool's own thread the block goes on a plain list: no lock and no locked instruction.
  - On another thread it is counted as waiting, then pushed on a stack of the maker's pool, which only the owner empties, and only whole, so a block that left and came back cannot confuse it. The owner takes a stack back when its own list for that size is empty.
  - A board, a timeline or a chunk list goes back to its maker's pool; a table goes to the pool of the thread that frees it. When that pool has no thread, or is at its bound, the block goes to the heap.
- **A thread that ends** frees every block its pool kept or had waiting, closes the stacks and gives the pool back for a later thread. A block of its released after that goes to the heap while the pool has no thread, or to the stacks of the thread that has taken it over. Pools are never freed, only reused, so a late release always finds its pool.
- **The bound.** A pool holds at most `bound()` bytes of free blocks on its own lists, and at most `bound()` more waiting on its stacks; a block freed past either goes to the heap. The default is 1 MiB, one setting for every thread.

## The three steps

Each is one change to copied code, with its own checks.

| Step | Commit | What | Eight-turn node, under 50 boards | 50 to 99 boards | 100 to 199 boards | Construction, under 50 |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Before | `1d35471` | After item 6d | 87.88 | 150.01 | 256.16 | 3.15 |
| 1 | `e4da92f` | The timeline table inline for up to four | 68.30 | 133.13 | 248.76 | 2.16 |
| 2 | `e28c1dd` | Boards, timelines and chunk lists from per-thread pools | 41.59 | 93.14 | 185.88 | 2.16 |
| 3 | `84eadb7` | The table beyond four from the pools | 40.82 | 86.71 | 164.79 | 2.15 |

The counts are allocations per position, the program's own, so they do not depend on the machine. They are the side branch's figures to the last digit: folding the review's fixes in moved none of them.

- **Step 1.** The `Multiverse`'s `std::vector` of timeline handles became a `TimelineTable`: up to four handles inside the `Multiverse`, the heap beyond. A copy reserves room for one more timeline only when its table is on the heap, so a table held inside allocates nothing until it outgrows four. Every caller of `timelines()` iterates it, sizes it or indexes it, and is unchanged.
- **Step 2.** Boards, timelines, chunks and chunk lists are made by `make_pooled`, from the per-thread pools of `t5d/pool.hpp`, behind the same `std::shared_ptr` handles.
- **Step 3.** The table's block beyond four timelines comes from the same pools.

**Times,** median of five runs per binary in alternating rounds, on a quiet machine (entry 9 has every row, with the spread):

| Nanoseconds per position | Before | Step 1 | Step 2 | Step 3 |
| --- | ---: | ---: | ---: | ---: |
| Under 50 boards: build | 4,228 | 4,122 | 4,123 | 4,093 |
| Under 50 boards: eight-turn node | 23,016 | 22,606 | 22,167 | 21,959 |
| 50-99 boards: eight-turn node | 60,932 | 60,324 | 59,598 | 59,356 |
| 100-199 boards: eight-turn node | 113,832 | 114,064 | 112,056 | 111,439 |

- **Under 50 boards the node is 4.6% faster.** Steps 1 and 2 take about 2% each, and every run of each is faster than every run of the binary before; step 3's 0.9% is inside the spread.
- **At 50 to 99 boards, 2.6% faster.** At 100 to 199 it reads 2.1% faster, inside the spread of 189 positions.
- **Construction is 2.5% faster under 50 boards** after step 1, with one allocation fewer.

## What a review changed

Before the steps moved to this branch they were reviewed by agents reading them along seven lines, and the findings were settled by two more (code: 57 findings; tests: 20). The review was stopped early, before every finding had its votes; one finding on the bench tool (I27) had no verdict, and the delegate settled it from a saved run. The tests' findings (T1 to T20) were settled by reading, not by a second vote.

- **Blocks waiting from other threads had no bound.** A block released on another thread waited on its maker's stack until the maker next allocated that size, trimmed or ended, and nothing limited how much waited. A thread that made a great deal, handed it to other threads and went idle would have kept all of it: a departure from "each thread's pools keep a bounded amount". The release now counts the block as waiting before it pushes it and uncounts it if it does not push it, so what waits never passes the bound, however the threads interleave.
- **A test that had asserted the defect was rewritten.** The tail of `pool_positions_made_on_threads_that_end_are_read_and_released_elsewhere` set the bound to 0 and required blocks to be waiting. Under the fix nothing waits at bound 0, so the lines now keep the default bound, trim first, and require `0 < waiting_bytes <= bound()` and the blocks to be taken back. That is a correction to a test of the wrong behaviour, not a weakened check: the bound is now tested by two cases of its own, each failing under its planted fault.
- **Smaller fixes:**
  - Assigning a larger table found its room after destroying its elements, so a failed allocation emptied it. It now finds the room first, and the header asserts that elements copy without throwing.
  - `std::launder` is gone from the table: it asks for an object at the address, and an empty table has none there.
  - The allocator refuses a byte count that would wrap (`std::bad_array_new_length`), and asserts its alignment against what `operator new` gives as well as the size step. Compile-time asserts hold the size classes' edges.
  - The benchmark's `--pool-bytes` first figure was 8 bytes off entry 7's, because the first measured thread paid for memory the pools keep for good. A discarded thread pays it first now, and the figure is 136,740 again. The tool also reads its stats before it uses them, and its header and labels say what it reads.
  - Comments that said more than the code did, and the 64-handle ceiling stated where the table is declared.
- **Folded, not added (delegate).** The side branch was unpublished and no step had had its checks, so the fixes went into the step each belongs to and the three steps were made again on this branch:
  - step 1: the table's `assign` finding room first, without `std::launder`, with the allocator parameter (defaulting to `std::allocator`) already in place so that the failing-allocator cases belong to it;
  - step 2: the bound on what waits, the concurrent cases, the allocator's guards, the bench tool's fixes (with the ceiling at 46), and the case of a thread whose first use of the pools is at its exit;
  - step 3: the pooled table's cases, the 64-handle ceiling in the comments and `PROVENANCE.md`, the ratchet row and the ceiling 45.
  - The tree after step 3 equals the side branch's final state, file for file. The old three commits and two work-in-progress commits with the fixes (`95fe910`, `19f9e27`) stay on the local branch `g1a-item-1` until the gate passes.

## Tests

`tests/test_inline_vector.cpp` (12 cases; 8 at step 1, before the pools) and `tests/test_pool.cpp` (17 cases, from step 2), Fractal's own. The generator's pins (`tests/test_legality.cpp`) and the copied suite hold every position to what it was, built with the pools.

- **What the table's cases hold:** the same contents as a `std::vector` at every size from 0 to 12, by `push_back`, `insert_front` and `assign`; what copies, assignments and moves do to the destination and the source, with use counts showing that nothing is copied twice, lost or left behind, and a counting allocator showing every block freed; that a failed allocation changes nothing; four timelines inside a `Multiverse` and a copy of five or more with room for one more; with the pools, the same contents, the blocks reused and none left over, and a table grown on one thread and freed on another staying with the thread that frees it.
- **What the pool cases hold:** a freed block serves the next object of its size; a block freed on another thread goes back to its pool; an object outlives the thread that made it, and its memory serves nothing else while it lives; a later thread takes over an ended thread's pool, with nothing counted from releases made while the pool had no thread, and two threads alive at once never share one; a pool keeps no more than its bound, on its own lists and waiting, and blocks taken back are kept within it too; a thread that ends or trims with blocks waiting frees them; size classes meet at 16, 17, 1,024 and 1,025 bytes; an oversized request is refused; an allocator carried to another thread takes from the heap and frees to its maker; a thread can make and free objects while it ends, after its pool is gone or before it ever had one; positions made on threads that end are read, copied, moved and released elsewhere.
- **Two cases put several threads on one pool's stacks at once.** Right code cannot fail them whatever the timing; a fault in an atomic step fails them only when the threads really interleave. On the final code each ran 200 times with no failure. Under the planted faults, out of 20 runs each:

  | Fault | Several threads release at once | Releases while the owner ends |
  | --- | ---: | ---: |
  | The push written as a plain store | 20 failed | 20 failed |
  | `take_back`'s exchange as a load, then a store | 20 failed | 0 failed |
  | `close`'s exchange as a load, then a store of the closed marker | 0 failed | 20 failed |
  | `close` as an exchange to null, then a store of the closed marker | 0 failed | 18 failed |
  | The closed test dropped from the push | 0 failed | 20 failed |

  The last fault also fails five single-threaded cases every time. The fourth failed 13 runs of 20 when the owner-ends case ran 200 rounds; it now runs 1,000 (0.4 s), and failed 18 and 20 of 20 in two sets of runs. These figures are from the desktop (24 logical processors) while other agents' work was using it; a machine with two cores may interleave less.
- **Faults planted,** one at a time in a copy of the final tree, each built and run against every new or changed case alone, then put back. Case names drop the prefix of their file (`pool_`, `inline_vector_`, `multiverse_`) where the file is plain.

  | Fault | Caught by |
  | --- | --- |
  | `give` pushes without asking the bound | `what_waits_from_other_threads_is_within_the_bound` |
  | A block turned away over the bound keeps its count | `what_waits_from_other_threads_is_within_the_bound` |
  | A block that finds its stack closed keeps its count | `a_later_thread_takes_over_an_ended_threads_pool`, once strengthened: no case caught it before |
  | `keep` in `take_back` replaced by a plain push | `blocks_taken_back_are_kept_within_the_bound_too` |
  | `free_chain(waiting)` deleted in `close` | `a_thread_that_ends_or_trims_with_blocks_waiting_frees_them`, `an_allocator_carried_to_another_thread…`, `releases_while_the_owner_ends_lose_no_block` |
  | `free_chain(waiting)` deleted in `trim` | `a_thread_that_ends_or_trims_with_blocks_waiting_frees_them` |
  | `spare_hubs().pop_back()` deleted | `two_threads_alive_at_once_never_share_a_pool` |
  | `\|\| hub != tl_hub` deleted in `allocate` (a carried allocator served from its maker's list) | `an_allocator_carried_to_another_thread…` |
  | `kept_bytes` not reduced in `take` | `a_freed_block_serves_the_next_object_of_its_size` |
  | `class_of` returning `bytes / 16` | The build, by `pool.cpp`'s compile-time asserts; with them removed, `size_classes_meet_at_their_edges` |
  | The thread's `Owner` never registered, so its pool is never given back (mine) | 16 cases |
  | `this_thread` without its test for a thread whose pool is gone (mine) | `a_thread_makes_and_frees_objects_while_it_ends` |
  | `select_on_container_copy_construction` returning `*this` | `an_allocator_carried_to_another_thread…` |
  | The byte count multiplied unchecked | `an_allocation_too_large_to_count_is_refused` |
  | `assign` destroys before it finds room | `a_failed_allocation_changes_nothing` |
  | `clear()` deleted in `assign`, filling in place | `assignment_and_move_release_what_they_replace`, `with_the_pools_assignment_and_move_free_what_they_replace` |
  | `clear()` deleted in `assign`, moving to a larger block | the same two, and `a_failed_allocation_changes_nothing` |
  | `clear()` deleted in move assignment | the same two, and `pool_positions_made_on_threads…` |
  | `release()` deleted in move assignment | the same two |
  | `other.capacity_ = N` deleted in `take_from` | the same two |
  | `grow_to` writes the capacity before it allocates | `a_failed_allocation_changes_nothing` |
  | `release()` frees straight to the heap, past the allocator | 7 cases, the pooled table's among them |
  | N = 2 in the `TimelineTable` alias | The build, by the table case's compile-time assert; with it removed, `timeline_table_is_inside_to_four…`, `copy_takes_no_block…` and `timeline_table_grown_on_one_thread…` |
  | The copy's reserve dropped | `timeline_table_is_inside_to_four…` |
  | The copy's reserve condition inverted | `timeline_table_is_inside_to_four…`, `copy_takes_no_block…` |
  | `std::allocator` in the `TimelineTable` alias | `copy_takes_no_block…`, `timeline_table_grown_on_one_thread…`, `pool_positions_made_on_threads…` |
  | The five atomic faults above | The two concurrent cases, as the table above says |

- **Not run:** a ThreadSanitizer build and allocation-failure injection through the engine, which G0 named for item 1. Sanitizers are at G1b under NM17, and the desktop has no clang or Linux; failure injection is owed with the search. The table's own failure path is tested with an allocator that fails on demand. The owner may pull both forward.
- **The thread-exit case rests on the C++ runtime:** a thread-exit destructor registered during the thread's exit must still run. The desktop's MinGW runtime does; CI's Linux jobs run the case on glibc.
- **Not yet built by g++ 13 or clang:** CI's Linux jobs build the branch when it is pushed.

## Limits, stated plainly

- **The bound is twice `bound()` a thread:** as much waiting as kept. T threads hold at most 2 × T × `bound()` bytes of free blocks, 2 MiB a thread at the default, 16 MiB for eight, plus the heap's overhead per block and about 1.1 KB per pool. Blocks waiting in a size the owner no longer allocates stay until it trims or ends. A pool without a thread holds nothing.
- **The bound is 99% used in the deepest case measured.** With 64 searches nested on the largest turn starts, a thread's handle pools keep 1,037,840 bytes, against 945,952 at step 2: the table's blocks are the difference. The delegate kept 1 MiB on step 2's figure, "with 10% to spare"; the spare is now 1%. Nothing went back over the bound, and a block over it only goes to the heap, so nothing breaks there. The bound stays as it is, to be revisited with the search (ruling 4).
- **"Counted against the engine's memory setting" is owed with the search.** There is no memory setting in code yet, only the copied searches' `SearchBudget::max_bytes` and `Hash` as a name in spec §11. The pools are bounded, measured (below) and report their bytes through `pool::stats()`; nothing reads them yet. That is the state the generator's tables are in (spec §3.3 item 6). The delegate judged that enough for item 1, on condition that the fix to the bound landed, the worst case is stated, the figures are in entry 9 and this report says the count is owed. A caller will reserve 2 × `bound()` × threads against the setting, or set `set_bound(share / (2 × threads))`.
- **Lowering the bound sheds nothing by itself.** `stats()` and `trim()` reach only the calling thread, and nothing in the engine calls `set_bound`. The search will have each thread trim itself.
- **Beyond 64 timelines the table comes from the heap,** because 1,024 bytes is the pools' largest block; the same holds for a chunk list past 64 chunks. No measured position passes 13 timelines.
- **A one-way flow of tables between threads is not pooled:** the table's block stays with the thread that frees it, and the thread that grew it takes a fresh one.
- **An allocator carried to another thread allocates from the heap there.** Only a pool's own thread takes from it. When a block's pool has no thread, the block goes to the heap.
- **Per-thread roots are not built.** They change no copied code and wait for Fractal's search. Nothing under `docs/gates/` records that ruling, and spec §3.3 item 1 still says "First each search thread builds its own root … Then allocation moves to per-thread pools": a ruling is asked for below.
- **Non-atomic handles are not done.** The ruling asks for a profile showing count updates at 3% or more of node time first; none was taken.
- **`sizeof(GameState)` is up 64 bytes,** 192 to 256 (and `Multiverse` 88 to 152), for the four handles held inside. The copied memory estimate (`position_bytes` in `search.cpp`, `successor_cost` in `hypercuboid.cpp`) rises with it and still counts a table block that no longer exists at four timelines or fewer, so it errs high, on the safe side. The naive detector on fractal-bench's n = 3 near-mate case stops at its memory ceiling after 997,118 nodes, where it stopped after 1,007,435: 1.0% fewer, with the same verdict (unknown). No pin moved.
- **If trouble had been found in the cross-thread stacks,** the fallback was the table's simpler route for every block: to the pool of the thread that frees it. Nothing called for it.

## What the pools keep

`fractal-legality --pool-bytes --no-pin`, on each step's binary. Bytes are the program's own count.

**The turn generator's pool** (item 6's tables) keeps what entry 7 recorded, to the byte, after every step: 136,740 bytes after the turn starts under 50 boards, 206,557 through 50 to 99, 228,577 after all of them, and 2,890,374 for 64 sets nested.

**The handle pools** of one thread, free blocks kept after the generators are gone:

| Case | Step 2: bytes (blocks) | Step 3: bytes (blocks) | Step 3: blocks from the heap, reused | Sent back over the bound |
| --- | ---: | ---: | ---: | ---: |
| In turn, under 50 boards | 100,016 (399) | 116,128 (509) | 509, 533,332 | 0 |
| In turn, through 50-99 boards | 101,504 (417) | 122,144 (548) | 548, 680,240 | 0 |
| In turn, all buckets | 115,328 (465) | 152,064 (661) | 661, 696,001 | 0 |
| Nested, 64 searches alive at once | 945,952 (3,349) | 1,037,840 (3,954) | 3,954, 2,711 | 0 |

- **At steady state a thread keeps 116 to 152 KB,** about a seventh of the bound.
- **Nothing waits in these figures:** each case runs on one thread.

## Checks

After each step, in the main tree with `build/engine` rebuilt:

| Check | Step 1 | Step 2 | Step 3 |
| --- | --- | --- | --- |
| `cmake --build build/engine` (warnings as errors) | clean | clean | clean |
| Copied suite with its inventory | 366 passed, 3 skipped; "29 suites as recorded" | the same | the same |
| Fractal's suite with its inventory | 33 passed; "5 suites as recorded" | 50 passed; "6 suites as recorded" | 54 passed; "6 suites as recorded" |
| `check_provenance.py` | "221 copied files; 181 unchanged, 40 changed as recorded, 5 of Fractal's own in the copied trees, 0 failing" | "180 unchanged, 41 changed as recorded, 7 of Fractal's own …, 0 failing" | the same as step 2 |
| `check_docs.py` | 0 problems | 0 problems | 0 problems |
| `harness.py verify` | corpus, rulebook, boundary, provenance, engine baseline, golden observations: ok | the same | the same |
| `gate --tier commit` | "SMOKE TEST - PASSED"; 41 records, 0 declined | the same | the same |
| `fractal-legality --verify`, 8 and 12 turns | 0 differences | 0 differences | 0 differences |
| `fractal-legality --ceilings` | 2.16 of 4, 68.30 of 72 | 2.16 of 4, 41.59 of 46 | 2.15 of 4, 40.82 of 45 |

- **`verify` lists 55 problems in the required sets of the release tier,** as it did before item 1 (`G1a-corpus-recorded.md`); it does not fail on them, and no tier run here can enable the proof channel.
- **The nightly tier,** on step 3, with nothing else running: "oracle layer [nightly]: ok" and "engine differential: PASSED"; the 41 baseline records, 0 declined; every oracle reproduced all its required values and outcomes over the 768 records; gated: Standard - Defended Pawn (15 records, 510 positions), Half Reflected (1, 21), Reversed Royalty (1, 122) and Two Timelines (2, 63), each held at every position. Turn Zero and the other rulesets are not gated, for the reasons the corpus report gives.
- **Selftest and the final checks,** on the tree with this report: `harness.py selftest` ran 697 tests in 1,470 s, "OK (skipped=5)"; then AGENTS.md's list again (the build, both suites with their inventories, `check_provenance.py`, `check_docs.py`, `verify`, the commit tier) with the same results as after step 3.
- **What was recorded again, each by its own command:** Fractal's test inventory at each step (`test_inline_vector.cpp` 8, then `test_pool.cpp` 17, then `test_inline_vector.cpp` 12), because the new cases are new tests; the ceilings, lowered from 5 and 92 to 4 and 72, 46 and 45, because the counts fell; the `PROVENANCE.md` rows and hashes of the three changed copied files and the three new ones. The tail of one test case was rewritten, as said above.

## What the spec should say

**Not edited (delegate, confirmed by the coordinator).** The code delegate foresaw a revision of §3.3 item 1 when item 1 is reported done. I left the spec as it is, because three of the sentences that revision would write rest on rulings that are not on file: that roots wait for the search, the bound as built, and the 64-handle ceiling. The text, with the figures measured, for the owner to apply or not:

- For "First each search thread builds its own root, which changes no copied code. Then allocation moves to per-thread pools behind the same handle types.": "Each search thread builds its own root, which changes no copied code; that comes with the search (§14.2). Allocation has moved to per-thread pools behind the same handle types."
- After "and beyond four it comes from the same pools": ", up to 64 timelines; a larger table comes from the heap".
- For "A board, a timeline or a table goes back to a pool on whichever thread releases it.": "A board, a timeline or a chunk list goes back to its maker's pool, and a table to the releasing thread's; when that pool has no thread or is at its bound, the block goes to the heap."
- Added: "A thread's pools keep at most 1 MiB of free blocks on their own lists and as much again waiting from other threads. Done (G1a, `docs/gates/G1a-item-1.md`): the eight-turn node under 50 boards at 40.82 heap allocations and construction at 2.15 (MEASUREMENTS entry 9), 4.6% faster."

## Decisions a delegate made

**The code delegate** (the review's conclusions on the code):

1. Build nothing more now for "counted against the engine's memory setting": the count is owed with the search, as for the generator's tables, on four conditions (the fix to the bound; the worst case stated; the figures in the measurements; this report saying the count is owed). Widening the register's open item to name the handle pools is left to the owner (ruling 2).
2. Keep one bound of 1 MiB for what is kept and what waits; revisit it with the search.
3. Take nothing out: the return-to-maker stacks stay, and roots and non-atomic handles are rightly absent.
4. Fold the fixes into the three steps, not a fourth commit, and make the steps again on this branch.
5. No spec edit at the review; a revision foreseen when item 1 is done, with the sentences above.
6. Report only, no change: the copied memory estimate left as copied; the table keeping no allocator; `Stats::fresh` reworded, not reordered; the ThreadSanitizer run deferred.

**The tests delegate:** the eleven test changes and additions of its conclusions (the bound with cross-thread frees, a thread ending or trimming with blocks waiting, two owners at once after an earlier one ended, the two concurrent cases, a table of five or more across threads, assignment and move on both sides, the size classes' edges, a carried allocator, the first use of the pools at a thread's exit, a failing allocator, and four small strengthenings); the sanitizer run as report-only.

**Mine, as the agent that finished the item:**

1. Two cases strengthened after planting the faults. The later thread's pool now reads nothing waiting from releases made while it had no thread: before, the fault of a release that finds its stack closed and keeps its count failed no case. The owner-ends case runs 1,000 rounds where it ran 200, because one atomic fault failed only 13 runs of 20 at 200.
2. Three faults planted beyond the lists: the thread's `Owner` never registered, `this_thread` without its test for a thread whose pool is gone, and the table's write before its allocation in the form of the capacity written first.
3. Which cases go with which step: step 1 holds the eight table cases that need no pool; step 2's positions case leaves out the check that the releasing thread kept a block, which holds only once the table is pooled.
4. The measurements and this report as a fourth, documents-only commit, because the times and the nightly tier need all three steps first.
5. The spec left unedited, with the text above (the coordinator agreed).
6. The bound kept at 1 MiB, at 99% in the nested case, and put to the owner (the coordinator agreed).

## Rulings needed

1. **The bound as built.** Each thread keeps at most `bound()` on its own lists and `bound()` more waiting from other threads: 2 MiB a thread at the default, 2 × T × `bound()` for T threads. **Proposed:** confirm, with a caller reserving that against the memory setting. **Recommended:** yes.
2. **The count against the memory setting, owed with the search,** as for the generator's tables; and whether the register's open item on that count should name the handle pools as well. **Recommended:** yes to both.
3. **The 64-handle ceiling.** A table of more than 64 timelines, and a chunk list of more than 64 chunks, takes its block from the heap. No measured position passes 13 timelines. **Recommended:** accept.
4. **The bound's size.** At step 3 the nested case keeps 99% of 1 MiB, where step 2 kept 90%. **Proposed:** keep 1 MiB and revisit when the search sets its depth and the memory setting exists. **Recommended:** yes.
5. **Tests deferred:** the ThreadSanitizer run (NM17, G1b) and allocation-failure injection through the engine (with the search). The owner may pull either forward.
6. **The rewritten test.** Its old tail asserted blocks waiting at bound 0, which was the defect. **Recommended:** confirm it as a correction, not a weakened check.
7. **Per-thread roots.** The spec says roots come first; item 1 was built without them, and nothing under `docs/gates/` records a ruling that they wait for the search. **Proposed:** roots come with the search (§14.2), and §3.3 item 1 is worded as above. **Recommended:** yes.
8. **The spec revision** proposed above, not made. **Recommended:** apply it once rulings 1, 3 and 7 are given.
9. **The copied memory estimate,** which errs high by a table block at four timelines or fewer: leave it as copied until the search's memory setting exists, or correct it as a change of its own. **Recommended:** leave it.

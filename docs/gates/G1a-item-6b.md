# G1a: item 6b, the turn generator's working memory

Item 6b of the review checklist (spec §3.3): per-thread pooled working memory for the turn generator. Done on 29 November 2026 in three steps, each committed alone and checked in full. It is the fifth to seventh change to copied code. The measurements are entry 5 of `docs/MEASUREMENTS.md`.

## Summary

- **Heap allocations, on t0database turn starts under 50 boards:**

  | | As copied | After 6a | After item 7 | After 6b | Target |
  | --- | ---: | ---: | ---: | ---: | ---: |
  | Construction | 181.0 | 36.88 | 18.24 | 3.15 | 18 |
  | Eight-turn node | 518.8 | 318.16 | 286.36 | 107.43 | 51 |
  | Each further turn | 41.0 | 33.6 | 32.3 | 12.7 | |

- **Construction meets its target. The eight-turn node doesn't, and 6b to 6d cannot make it.** About 100 of the 107 allocations left are the successor states the generator returns: their boards and timelines, and the copies made when a turn is recorded and handed back. Item 1, board storage in per-thread pools, is where those go. Ruling 1 below proposes a target for 6b to 6d alone, and keeps 51 for after item 1.
- **Faster:** the eight-turn node is 13% faster under 50 boards than after item 7 (26,462 ns to 22,917 ns), and 17% faster at 50 to 99 boards.
- **No answer changed.** Both pins hold after every step. Legality by second routes agrees on all 22,761 turn starts at eight and at twelve turns. Both suites pass, the copied suite's long tests included. The commit tier passes after every step, and the nightly tier after the last.
- **One fault of my own was found by planting faults,** and fixed before the step was committed (step 3).

## The three steps

The profile in `G1a-item-7.md` put most of what was left in small vectors rebuilt at every step of the search. Before writing step 2, the same subagent profiled again on step 1's commit, so steps 2 and 3 aimed at measured sites.

**Step 1, `e51fd6f`: bit sets and boxes held inline.** The search's bit sets (an axis's subset of values) and boxes (a subset per axis) were `std::vector<std::uint64_t>`, so every copy, every temporary and every new box was a heap allocation. They are now `SmallWords<4>` and `SmallWords<8>`, which hold up to four and eight words inside the object and use the heap only beyond that. The type is new, Fractal's own, in `engine/src/small_words.hpp`, with its own test, `tests/test_small_words.cpp`. Contents and uses are unchanged.

**Step 2, `2b14874`: the search's working memory kept.** The memory of each unit of work became a member of the generator, cleared where the local it replaces used to be made:

- a best-first step: its point, its region and the boxes left over;
- a judgement: the region of the orders' captures;
- a realisation: the plan of a point (each plain move's one or two axes now inline) and its flags;
- the abstract check: its lists, and its options and memo key per depth of its recursion.

None of these units runs inside another of its own kind. The abstract check does recurse, which is why its options and key are kept per depth. The depth is bounded by the number of axes, so the per-depth lists are sized once before the recursion starts, and no deeper step resizes them under a shallower one that holds a reference.

**Step 3, `1717a8a`: the tables kept per thread.** This is item 6b as the spec words it. The tables a search builds (its axes and their value lists, the move table, the scores) and the working memory of step 2 are lent by a pool kept per thread, and given back emptied, with the room they had grown to.

- **A pool, not one set per thread,** because searches nest: the engine's search will hold a generator open at each node while its children's run. The pool holds one set for each search that has ended on the thread, at most 64.
- **What a search computes cannot change:** every table is empty when lent, as it was when new. Only its capacity can be larger.
- **The queue and the resume cursor are not lent.** The generator's memory budget counts their capacity (`queue_bytes`), so a lent queue would make a stop depend on what ran earlier on the thread. Keeping them out costs about one allocation a search.
- **What does change is reporting.** `TurnGenerator::memory_bytes()` reports the lent tables' capacity, which is memory the search holds while it lives. Nothing reads that figure yet.
- **A thread's first search pays the old figure.** The tool measures many generators in a row on one thread, as the engine's search will make them, so its figures are for a warm pool.

## How each step was checked

After each step: both suites with their inventories, both pins, `fractal-legality --verify`, the ceilings, `tools/check_provenance.py`, `tools/check_docs.py`, `harness.py verify` and the commit tier. Steps 2 and 3 were also checked with `--verify --turns 12` and the copied suite's long tests (372). The nightly tier ran on the last step. Each step was timed against the one before in three alternating pairs on a quiet machine.

**Faults planted,** each in the code it tests, then put back:

| Fault | Caught by |
| --- | --- |
| `SmallWords` moves an inline run without its words | Its own test (320 failures), the generator pin, and two more legality tests |
| `SmallWords` copies half the words | Its own test (2,118 failures), the same three |
| A search's axis value lists handed back to the pool without being emptied | The generator pin; the suite fails (the generator crashes on the stale lists) |
| A stale entry (null) left in the reactivation list when it goes back | The suite fails (crash) |

**The fault found.** As first written, step 3 emptied the spare value lists a second time when the tables went back, which destroyed them, so the axes' value lists were never reused: construction read 6.15, not 3.15. Results were right, but the pooling was incomplete. The third fault above failed no test, because there was nothing stale to find, and that showed it. Fixed, the same fault fails the pin.

**A new test for the pool,** as G0's review asked for "pooled equals fresh". `legality_a_generator_with_tables_kept_equals_one_with_fresh_tables` hashes each of 41 samples' output three ways: alone on a new thread, which starts with an empty pool; all in order on one thread; and in reverse order on another thread with a second generator alive at once. It needs threads, so `fractal-tests` now links `Threads::Threads`.

**One thing tried and dropped.** Step 2 first kept the per-depth lists in `std::deque`s, and construction rose from 15.99 allocations to 21.99: in this standard library an empty `std::deque` allocates when it is made. They are `std::vector`s.

## What is left in the eight-turn node

From the second profile, on step 1's commit, with steps 2 and 3's savings taken off. Under 50 boards, per position:

| Where | Allocations | What would remove it |
| --- | ---: | --- |
| The successors' boards and timelines, made by `GameState::apply` | 30.8 | Item 1: board storage in per-thread pools |
| Recording an action: the successor copied, map nodes, the action's moves, vectors growing | 39.7 | About 8 by moving the realised state in instead of copying it (the proposed 6d). About 8.6 by reserving the record's vectors. The rest is what the record keeps |
| The turns handed back: their moves and successors | 16.7 | Nothing: it is what the generator returns |
| State copies in realisation | 12.0 | Item 1 makes them cheaper. A copy shares its boards and copies its timeline table |
| The generator object and its copy of the turn start | 2.0 | Nothing |
| Other, small | about 6 | Regions inside `capture_region` and `unrealised_region`, a `std::function`, `capture_places` |

With everything in the right-hand column that is part of item 6 done, the node would be at about 90. Reaching 51 needs the successors' boards, timelines and state copies to stop costing heap allocations, which is item 1's job.

## The ceilings

`fractal-legality --ceilings` in CI now holds construction to 5 and the eight-turn node to 112, lowered at each step (entry 5 lists them). Each step's counts were the same on every platform at item 7, and the type that changed in step 1 depends on no platform.

## Proposed doc changes

For the owner to apply or not; I have not edited either file.

1. **Spec §3.3 item 6.** Record 6b as done: the bit sets inline, the working memory kept, the tables pooled per thread, with the figures, construction 3.15 and the eight-turn node 107.43.
2. **Spec §3.3 item 6, the target.** As ruling 1 decides.
3. **Spec §3.6.** Add the pool's test, the "pooled equals fresh" that G0 asked for.

## Rulings needed

1. **The allocation target.** The ruling of 27 November said: if 6b to 6d land short, the report brings the measured figure and proposes a target. Construction is at 3.15 against 18. The eight-turn node is at 107.43 against 51, and about 90 is the floor for item 6.
   - **Proposed:** the eight-turn node is judged at 95 or fewer when item 6 is done, and the target of 51 stands, judged when item 1 is done. Item 1's pools are what can take the successors' allocations away, and it is next in the order.
   - **Recommended:** yes.
2. **Item 6d.** Still open from `G1a-item-7.md`, ruling 1: as worded, 6d has nothing to act on, and the proposal is "the realised state moved into the record, not copied" (about 8). The record's vectors reserved at first use (about 8.6) would go with it. Both are in `search.cpp`, which is copied.
   - **Recommended:** yes, so that item 6 can close.
3. **Memory a thread keeps.** The pool keeps up to 64 sets of tables per thread after their searches end, each as large as the largest position it served. By my estimate from the types' sizes, a set on a t0database position is tens of kilobytes; I have not measured it.
   - **Proposed:** keep the cap of 64 and record the figure when the engine's search is built, which is when nesting depth becomes known.
   - **Recommended:** yes.

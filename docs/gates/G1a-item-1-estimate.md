# G1a: what item 1 reaches, and its proposed wording

Ruling 1 of 29 November 2026 on item 6b's report: before item 1 starts, estimate from the profile what item 1 as worded reaches. The owner read the 6b table as about 60, because item 1 pools what sits behind the handles, while a state copy's allocation is its timeline table (`Multiverse::timelines_`, a plain `std::vector`), copied in realisation and into every turn handed back. If the estimate agrees, the ruling asks for item 1's wording to take the table in, proposed before starting, not a third target after.

The estimate agrees. This report gives it, the profile behind it and a proposed wording. Item 1 has not started.

## The estimate

Heap allocations per position in the eight-turn node, on t0database turn starts:

| | Under 50 boards | 50-99 boards |
| --- | ---: | ---: |
| Now, after item 6 (`eb74faa`) | 87.88 | 150.01 |
| Item 1 as worded: board, timeline and chunk objects from per-thread pools | about 61 | about 110 |
| Item 1 with the timeline table taken in: inline for up to 4 timelines, from the pool beyond (recommended) | about 41 to 42 | about 87 |
| Item 1 with the timeline table lent from the pool at every size | about 41 | about 87 |
| Target, judged after item 1 | 51 | |

**As worded, item 1 misses 51. With the table taken in, it meets it** with about 10 to spare.

## Where the 87.88 are

The same subagent profiled `eb74faa` in a separate worktree, under the same rules as before. This time it keyed each stack by size as well, which gives the timeline count of every copied table. Its groups add up to the tool's totals exactly.

| Group | Under 50 | 50-99 |
| --- | ---: | ---: |
| 1. Behind the handles: boards, timelines, chunk lists | 26.73 | 40.04 |
| 2. The state's timeline table | 20.34 | 23.31 |
| 3. Other vectors in the state | 4.63 | 11.47 |
| 4. Everything else | 36.17 | 75.19 |

**1. Behind the handles,** all made by `GameState::apply`; each board made costs a `Board` and a `Timeline`:

- a `Board` from `BoardBuilder::publish` (12.68);
- a `Timeline` copied on write by `Multiverse::append_board` (9.12);
- a new `Timeline` from `Multiverse::add_timeline` (3.56);
- the chunk lists (1.37).

Item 1's pools would serve all of it.

**2. The timeline table:** the `reserve` in `Multiverse`'s copy constructor, at every state copy:

- the realisation's copies of the turn start (8.08) and of each level (3.62);
- the successor copied into each turn handed back (7.64);
- the generator's own copy of the turn start (1.00).

Since 6d the record no longer copies a state.

**3. Other vectors in the state:**

- a branch's new timeline gets a vector of its one board, `nt.boards` in `state.cpp` (3.56);
- the inactive timelines' list, copied with the state and grown when it changes (1.07).

**4. Everything else:**

- the record's map node (8.62) and its copy of each action (7.64);
- the moves of each turn handed back (7.64), and their list growing (1.01);
- the record's tables reserved at its first action (3.92);
- the queue (1.53), the generator object (1.00), and what is left of the search (4.78).

**How many timelines the copied states hold,** under 50 boards (20.34 copies per position):

| Timelines | 1 | 2 | 3 | 4 | 5 | 6 | 7 or more |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Share of copies | 63.0% | 20.4% | 9.5% | 4.3% | 1.7% | 0.6% | 0.5% (at most 13) |

- **Under 50 boards:** a table holding 4 timelines inline covers 96.2% of copies, and 6 cover 99.3%. A copy in the realisation then gains one timeline, so the inline size must cover one more there; the figures allow for it.
- **At 50 to 99 boards:** 7 cover 95.6%.
- **Lent from the pool,** the table covers every size.

## What taking the table in changes

- **It is in copied code,** `engine/include/t5d/multiverse.hpp` and `engine/src/multiverse.cpp`: the member `timelines_` and the accessor `timelines()`, which returns `const std::vector<TimelineRef>&`.
- **Nothing else names the type.** All 24 files that call `timelines()` iterate it, or take its size or an element. A table with that interface needs no change at the call sites. Its declared type still changes, so `multiverse.hpp`'s public interface changes.
- **The two ways differ in their trade-offs:**
  - **Inline for up to N timelines,** with the heap beyond (like the search's bit sets, `small_words.hpp`). This needs no pool, and covers nearly every state under 50 boards. A `Multiverse` grows by N handles, ~~about 32 bytes~~ *about 64 bytes (corrected on 29 November: a handle, `std::shared_ptr<const Timeline>`, is 16 bytes)* for N = 4, and copying it copies them.
  - **Lent from a per-thread pool,** as item 1 pools the boards and timelines. It covers every size and keeps a `Multiverse` the size it is. But a table's life is the state's, which can outlive the thread that made it and be destroyed on another, so the pool must take a table back on any thread. Item 1's board pools face the same question.
- **Recommended:** inline for up to 4, with the per-thread pool beyond 4 once item 1's pools exist.
  - Under 50 boards, the inline part alone gives 41.6, and the pool takes the remaining 4% of copies.
  - At 50 to 99 boards the pool serves more of them, and the figure is the pooled one, 86.7.

## Proposed wording for item 1

Spec §3.3 item 1 says now:

> **Board storage.** Boards, timelines and chunk lists are reference-counted handles; one physical move on a copied position costs three heap allocations and 2T + 2t + 2c count updates (T timelines, t the touched timeline's tail, c one for a full chunk), and on MinGW each update is a locked instruction. First each search thread builds its own root, which changes no copied code. Then allocation moves to per-thread pools behind the same handle types. Non-atomic handles come last, and only if pooling leaves 3% or more of node time [NB2].

Proposed:

> **Board storage.** Boards, timelines and chunk lists are reference-counted handles; one physical move on a copied position costs three heap allocations and 2T + 2t + 2c count updates (T timelines, t the touched timeline's tail, c one for a full chunk), and on MinGW each update is a locked instruction. Copying a position also allocates its timeline table. First each search thread builds its own root, which changes no copied code. Then allocation moves to per-thread pools behind the same handle types. The position's timeline table holds up to four timelines inside the position, and beyond four it comes from the same pools. A board, a timeline or a table goes back to a pool on whichever thread releases it. Non-atomic handles come last, and only if pooling leaves 3% or more of node time [NB2].

**The target stays as ruled:** 51 or fewer for the eight-turn node, judged after item 1.

## What would be left

After item 1 with the table taken in, about 41 allocations are left under 50 boards.

- **About 7.6 cannot go** without changing what the generator returns: each turn handed back has a moves vector of its own.
- **Removable later,** none needed for the target:
  - the record's map node, by a flat index in `PositionSet`;
  - the record's action copies, by one move buffer;
  - small tables lent from the pool (the record's, the queue, the generator object);
  - a branch's one-board vector in `state.cpp`;
  - what is left of the search.

  None of these is proposed now.

## Rulings needed

1. **Item 1's wording** as proposed above, with the timeline table taken in, inline for up to four and from the pools beyond.
   - **Recommended:** yes.
   - The alternative is the table lent from the pool for every size: the same figure, one change fewer to `Multiverse`'s size, but every copy goes through the pool.

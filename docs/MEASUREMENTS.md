# Measurements

An append-only log of every speed and strength result, newest last. Each entry gives the machine, the commit, the build and the exact command, so anyone can re-run it (BUILD_PROMPT.md, *Records*).

Conventions:

- **Machine.** CPU model, cores and logical processors, RAM and OS, and whether the machine was otherwise quiet.
- **Build.** Compiler and version, build type and flags, as the tool prints them.
- **Commit.** The Fractal commit the binaries were built from.
- **Rates.** Medians over interleaved rounds, with the slowest and fastest round in brackets, unless an entry says otherwise. Percentiles are nearest rank.
- **Comparison.** Temporal-5D's figures quoted in the spec came from the same CPU model (Ryzen 9 9900X), so the Phase 0 entries compare against them directly.
- **Names.** The project was called Chronos until 15 November 2026, and this log now gives the current names throughout. At a commit from before the rename, the tools are `chronos-bench` and `chronos-relhist`, and the CMake option is `CHRONOS_WERROR`.

## 1. Phase 0 baselines: movegen, turn generation, the 5-timeline hypercuboid case (2026-11-15)

The copied rules engine, unchanged apart from the capi removal, measured before any §3.3 change (G0).

- **Machine:** AMD Ryzen 9 9900X 12-Core Processor (12 cores, 24 logical processors), 31.1 GiB (32 GB) RAM, Windows 11 Pro 10.0.26300.
  - The machine was quiet: 1.2% busy just before the run (PowerShell `Get-Counter '\Processor(_Total)\% Processor Time' -SampleInterval 2 -MaxSamples 3`, averaged). The bench itself doesn't sample load during the run.
  - One thread, pinned to logical processor 2, priority above normal.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Commit:** Fractal `6364eb0` on `phase-0-copy`; engine copied from Temporal-5D `c8a9c49`.
- **Commands:**

  ```
  cmake -S . -B build/engine -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe -DFRACTAL_WERROR=ON
  cmake --build build/engine
  python -I data/t0database/to_5dpgn.py build/t0db
  build/engine/fractal-bench --records build/t0db --json build/g0/bench.json
  python -I tools/bench/turngen_table.py build/g0/bench.json
  ```

- **Defaults:**
  - movegen: a warm-up round, then 15 interleaved rounds, each with one 200 ms sample per class and bucket (8 samples);
  - synthetic positions: 16 games per class, 6 one-move children per base position;
  - turn generation: 3 passes, at most 1,000 turns per generator, a 2,000,000-node budget.

  Total run time 137 s.

### Pseudo-legal movegen, one thread

Each sample calls `generate_moves` on a stream of positions, cycled to the sample's deadline.

- **Synthetic classes.** Temporal-5D M9's definition: seeded random play from Standard to N boards with T active timelines (seed = 1 + 1,000,003 N + 10,007 T + 37 g). The stream is 6 one-move children of each of the 16 games' end positions.
- **Records rows.** Every distinct turn start of the 716 t0database records that replay to the end in parse mode (no royal-safety test at submission), by board count.

| Positions | Positions/s, median [slowest, fastest round] | Thread CPU ns per position (pooled) | Moves | Boards | Active timelines | Temporal-5D M9 (same CPU, `2740e66`) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| N100 T6, synthetic | **157,707** [155,442, 159,630] | 6,319 | 448.5 | 104.1 | 6.35 | 171,804 |
| N160 T7, synthetic | 128,031 [126,642, 128,769] | 7,822 | 635.2 | 164.8 | 7.34 | 139,053 |
| N240 T8, synthetic | 100,813 [99,590, 101,339] | 9,933 | 817.8 | 246.3 | 8.16 | 102,263 |
| N400 T10, synthetic | 76,990 [74,894, 77,667] | 12,995 | 1,196.9 | 406.9 | 10.23 | 80,213 |
| N600 T12, synthetic | **57,279** [56,562, 57,664] | 17,577 | 1,622.0 | 606.2 | 12.19 | 58,002 |
| t0database, under 50 boards (19,410 positions) | 611,419 [577,093, 644,353] | 1,624 | 71.5 | 25.1 | 1.40 | - |
| t0database, 50-99 boards (3,162) | 398,444 [380,178, 402,087] | 2,515 | 130.3 | 63.6 | 2.70 | - |
| t0database, 100-199 boards (189) | 286,479 [277,764, 288,504] | 3,518 | 218.9 | 123.7 | 4.24 | - |

The synthetic rates are 1-8% below M9's. The seeds, the class definition and the timing loop are the same. Four things differ:

- the children chosen from each position;
- the engine commit (M9 measured `2740e66`; this copy is `c8a9c49`, whose movegen and state code changed in between);
- what shares a round (M9 interleaved its one-thread samples with multi-thread and expansion samples);
- pinning and priority.

The records rows time the positions themselves rather than their children, so they don't compare with M9's records. No t0database position reaches 200 boards.

### Turn generation, one thread

- **What runs.** The copied hypercuboid `TurnGenerator` (unit `Successors`) at each base position, pulled until it is done or has given 1,000 turns.
- **Scorer.** It has no chess knowledge. Each option scores a deterministic hash of the move, in [0.001, 1), and leaving a board scores 0.
- **Times.** Medians over the 3 passes per position, then over positions.
- **Columns.** "Up to 27 turns" times min(27, available) turns, until the generator is done if there are fewer; Temporal-5D's MCTS pulled about 27 turns per search node. "µs per turn, average to done" is (time until done or 1,000 turns) / turns. "µs per further turn" excludes the first: (done − first) / (turns − 1).
- **Positions with no legal turn.** The generator ends exhausted with none, which proves mate or stalemate. Most such t0database positions end their game. They are shown apart, because they cost a proof instead of turns.

| Positions | With a legal turn | First turn (construction + first `next()`), µs, median [p90] | Up to 27 turns, µs | µs per turn, average to done | µs per further turn | Turns/s (pooled) | No legal turn: count, median µs |
| --- | ---: | --- | ---: | ---: | ---: | ---: | --- |
| t0database, under 50 boards | 19,023 | **16.6** [52.1] | 91.5 | 3.10 | 2.83 | 167,434 | 387, 41.6 |
| t0database, 50-99 boards | 2,965 | 40.0 [125.9] | 174.9 | 5.13 | 4.73 | 139,620 | 197, 56.7 |
| t0database, 100-199 boards | 176 | 73.5 [354.2] | 309.5 | 7.13 | 6.88 | 120,081 | 13, 45.2 |
| N100 T6, synthetic | 14 | 703.7 [948.7] | 854.0 | 14.68 | 14.04 | 60,364 | 2, 508.0 |
| N160 T7, synthetic | 16 | 887.5 [1,882.3] | 1,265.2 | 19.20 | 18.40 | 34,159 | 0 |
| N240 T8, synthetic | 15 | 1,919.9 [3,083.5] | 3,096.5 | 27.48 | 25.99 | 34,388 | 1, 1,020.6 |
| N400 T10, synthetic | 12 | 3,938.8 [11,710.4] | 3,941.8 | 34.17 | 28.97 | 29,003 | 4, 3,608.8 |
| N600 T12, synthetic | 9 | 15,501.6 [101,041.7] | 15,504.9 | 54.80 | 37.39 | 13,199 | 7, 7,375.0 |

Notes:

- **Up to 27 turns.** Among positions with a legal turn, the time ran until the generator was done for 1,386 of 19,023, 418 of 2,965 and 10 of 176 in the three t0database buckets, which have fewer than 27 legal turns.
- **Synthetic rows.** They rest on 9-16 positions each, and random play is pseudo-legal, so it often ends without a legal turn. At N600 T12 the first turn takes between 3.9 ms and 101 ms.
- No generator was stopped by its node budget.

### The 5-timeline hypercuboid case

- **Position.** The near-mate family from `test_detectors.cpp` (`detectors_the_hypercuboid_stays_small_near_mate`): timelines -n..+n on 5x5 boards, all mandatory, a mate on timeline 0, and on every other board white rooks a1 and b1 and a black knight whose moves can't help. n = 2 is the 5-timeline case.
- **Measure.** `detect_mate`, median time per call. The hypercuboid figures come from thousands of calls. The naive search ran 3, 3 and 1 calls for n = 1, 2 and 3, so its n = 3 figure is a single run.

| n (timelines) | Hypercuboid | Naive | Temporal-5D (engine README) |
| --- | --- | --- | --- |
| 1 (3) | 126 nodes, 50.7 µs | 2,407 nodes, 0.75 ms | 126 against 2,407 nodes |
| **2 (5)** | **184 nodes, 75.4 µs** | **817,875 nodes, 0.589 s** | 184 nodes in under 1 ms, against 817,875 nodes in 0.6 s |
| 3 (7) | 248 nodes, 102.0 µs | stopped by the memory ceiling after 1,007,435 nodes, 0.705 s: unknown | 248 against 1,007,435 nodes and a stop |

All proven verdicts are checkmate, as the test expects. A `TurnGenerator` on the n = 2 position ends exhausted with no turn after 796 nodes, 464 µs.

## 2. Phase 0 outputs read again: turn width, relation families, live rows, Δt buckets, game lengths (2026-11-15)

Nothing was run again for this entry. It reads further figures out of the files Phase 0 wrote, for the spec's revision of 15 November 2026 (`docs/gates/G0-rulings.md`).

- **Inputs:** entry 1's `build/g0/bench.json`, and the outputs of G0's relation run on the same machine and build:

  ```
  build/engine/fractal-relhist --records build/t0db --games build/g0/start-games.txt --records-out build/g0/records.tsv --out build/g0/start.json
  build/engine/fractal-relhist --probe build/g0/probe.json
  ```

  `start-games.txt` lists the 507 start games of `data/splits/t0database-nd8.tsv`. The table step of entry 1 (`tools/bench/turngen_table.py`) first appears in commit `2346376`, not `6364eb0`.
- **Command:**

  ```
  python -I tools/phase0_figures.py --bench build/g0/bench.json --hist build/g0/start.json --probe build/g0/probe.json --records build/g0/records.tsv --split data/splits/t0database-nd8.tsv
  ```

### Turn starts with at least 1,000 legal turns

Entry 1's turn-generation run stopped each generator at 1,000 turns. These are the t0database turn starts that reached that cap.

| Positions | Turn starts | With a legal turn | At the cap | Share of those with a legal turn |
| --- | ---: | ---: | ---: | ---: |
| Under 50 boards | 19,410 | 19,023 | 2,302 | 12.1% |
| 50-99 boards | 3,162 | 2,965 | 1,376 | 46.4% |
| 100-199 boards | 189 | 176 | 124 | 70.5% |

That run's scorer gave every move a higher score than leaving its board, so with several playable boards its first turns play all of them.

### Relations by family, kind and where the victim stands

The start games: 2,496,465 relations over 15,387 distinct turn starts, 162.2 per position. An attack reaches an enemy piece and a defence an own one. Figures are per position.

| Family | Attacks onto heads | Attacks onto history | Defences onto heads | Defences onto history | All |
| --- | ---: | ---: | ---: | ---: | ---: |
| Same board | 6.90 | 0.00 | 53.11 | 0.00 | 60.00 (37.0%) |
| Timeline only | 0.84 | 1.18 | 7.69 | 11.82 | 21.54 (13.3%) |
| Time only | 0.00 | 5.19 | 0.00 | 44.17 | 49.36 (30.4%) |
| Both | 0.24 | 1.59 | 4.81 | 24.70 | 31.34 (19.3%) |
| **All** | 7.98 | 7.96 | 65.61 | 80.70 | 162.25 |

- Defences onto history boards are 1,241,663 relations, 49.7% of all.
- Attacks, and defences onto head boards, are 1,254,802: 81.5 per position, 60.0 of them on the attacker's own board and 21.5 leaving it.
- 1,478,807 relations (59.2%) are read on a passed copy.
- A victim on a passed copy counts as on its timeline's head.

### Live relation rows with defences kept only onto head boards

The same count as G0's (77,136 live rows, 20,376 for the gen-1 kinds), less the time-only defence rows: a time-only relation always lands on a history board.

| Rows | All twelve kinds | The six gen-1 kinds |
| --- | ---: | ---: |
| On the attacker's own board | 28,752 | 8,472 |
| Across boards | 39,552 | 9,600 |
| **Live** | **68,304** | **18,072** |
| Time-only defence rows, live at G0 and dropped here | 8,832 | 2,304 |

### Δt to the present in whole turns

G0's histogram of 25,202 head boards, with a half-turn distance rounded up to whole turns.

| Bucket | Behind | 0 | 1 | 2 | 3-4 | 5+ |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Head boards | 611 | 17,611 | 1,663 | 1,375 | 1,853 | 2,089 |
| Share | 2.4% | 69.9% | 6.6% | 5.5% | 7.4% | 8.3% |

### How the 692 usable human games end

| Timelines at the end | 1 | 2 | 3-4 | 5-8 | 9+ |
| --- | ---: | ---: | ---: | ---: | ---: |
| Games | 214 (30.9%) | 141 (20.4%) | 239 (34.5%) | 91 (13.2%) | 7 (1.0%) |

- Turns: 27,097 in all; mean 39.2, median 37, longest 99.
- Boards at the end: median 44, 95th percentile 85, most 186.

## 3. Legality after three changes to the copied code: the set scan, construction, two savings per turn (2026-11-17)

The first changes to copied code (`docs/gates/G1a-rules-review.md`), each measured against the engine as copied with the same tool on the same day.

- **Machine:** the desktop of entry 1. It was less quiet: 10.5% busy just before the runs (the same counter as entry 1, which read 1.2%). One thread, pinned to logical processor 2, priority above normal.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Commit:** none when measured. The changes were an uncommitted working tree on branch `phase-1a-rules`, on top of `e354801`. They were committed on 2026-11-22 as `ea9419e` (A), `629e898` (B) and `2604d61` (C); each of those commits has the late fix to `check.cpp` and one renamed variable there, which the binaries behind the tables did not (see the notes). Four binaries of `fractal-legality` were built, one per state of the engine:
  - *as copied:* `e354801`'s engine, with the tool's source added;
  - *A:* that, with this tree's `engine/src/check.cpp` (the set scan);
  - *B:* A, with this tree's `state.cpp` and `move_edits.hpp`, and its `hypercuboid.cpp` less item C's two hunks;
  - *C:* this tree.
- **Commands:**

  ```
  python -I data/t0database/to_5dpgn.py build/t0db
  fractal-legality --records build/t0db --passes 5 --json FILE        (each binary, twice, in the order copied, A, B, C)
  fractal-legality --records build/t0db --passes 5 --pool --json FILE (C only)
  python -I tools/bench/legality_table.py LABEL=FILE ...
  build/engine/fractal-bench --records build/t0db --json build/g1a/bench.json
  python -I tools/bench/turngen_table.py build/g1a/bench.json
  build/engine/fractal-legality --records build/t0db --verify --turns 12
  ```

- **What `fractal-legality` times.** Every distinct turn start of the 716 t0database records that replay to the end in parse mode, in entry 1's buckets. Each measure is five passes over a bucket's positions, and the median pass is reported in nanoseconds per position, with the heap allocations per position in brackets (the program's own `operator new` counts them).
  - *in_check:* R1's check status.
  - *scan succ:* `royal_capture_exists` on the first generated turn's successor, which is the submission test's scan on a position the search would reach.
  - *build:* a `TurnGenerator` constructed and destroyed. *first:* constructed, and one turn taken. *K turns:* constructed, and up to 8 turns taken.
  - *copy+apply:* a `GameState` copied and its first non-branching move applied.
- **Scorer.** The bands of spec §5.3 with no chess knowledge inside a band: a move on a mandatory board scores in [1, 2), leaving an optional board 0, a move on an optional board in [−2, −1), leaving a mandatory board −3. The score inside a band is a ten-step hash of the move, about 30 ns a move, and that is part of *build*. Entry 1's turn-generation figures used another scorer, in which every move outscores leaving; they are repeated below for comparison.

### Each state of the engine, second run

| Under 50 boards (19,410 positions; 71.5 moves and 1.25 playable boards on average; 7.63 turns taken of 8) | As copied | A | B | C | C with `--pool` |
| --- | ---: | ---: | ---: | ---: | ---: |
| movegen | 1,577 | 1,621 | 1,542 | 1,619 | 1,684 |
| copy+apply | 204 (3.2) | 205 (3.2) | 200 (3.2) | 204 (3.2) | 140 (3.2) |
| in_check | 1,581 (4.4) | 157 | 141 | 140 | 150 |
| scan succ | 2,523 | 382 | 500 | 344 | 322 |
| build | 15,108 (181.0) | 15,159 (181.0) | 5,177 (36.9) | 5,169 (36.9) | 4,638 (36.9) |
| first | 23,398 (247.1) | 21,022 (247.1) | 11,031 (103.0) | 10,756 (95.2) | 8,852 (95.2) |
| K turns | 51,975 (518.8) | 40,126 (518.8) | 30,252 (374.7) | 28,268 (318.2) | 22,424 (318.2) |
| First turn after the build | 8,290 (66.1) | 5,863 (66.1) | 5,853 (66.1) | 5,586 (58.3) | 4,214 (58.3) |
| Each further turn | 4,311 (41.0) | 2,882 (41.0) | 2,899 (41.0) | 2,642 (33.6) | 2,047 (33.6) |

| 50-99 boards (3,162 positions; 130.3 moves, 2.09 playable boards; 7.25 turns) | As copied | A | B | C | C with `--pool` |
| --- | ---: | ---: | ---: | ---: | ---: |
| in_check | 2,329 (5.3) | 259 | 264 | 263 | 266 |
| scan succ | 3,199 | 394 | 396 | 398 | 401 |
| build | 27,395 (314.9) | 27,290 (314.9) | 8,301 (47.6) | 8,354 (47.6) | 7,598 (47.6) |
| first | 48,423 (462.4) | 43,768 (462.4) | 25,795 (195.1) | 25,759 (182.9) | 22,016 (182.9) |
| K turns | 111,849 (1,076.7) | 94,180 (1,076.7) | 76,873 (809.3) | 74,748 (736.0) | 60,130 (736.0) |
| Each further turn | 10,140 (98.2) | 8,060 (98.2) | 8,166 (98.2) | 7,832 (88.4) | 6,093 (88.4) |

| 100-199 boards (189 positions; 218.9 moves, 3.67 playable boards; 7.38 turns) | As copied | A | B | C | C with `--pool` |
| --- | ---: | ---: | ---: | ---: | ---: |
| in_check | 3,326 (7.3) | 281 | 283 | 281 | 285 |
| scan succ | 4,325 | 430 | 428 | 430 | 442 |
| build | 48,866 (584.7) | 48,739 (584.7) | 13,292 (65.6) | 13,290 (65.6) | 12,366 (65.6) |
| first | 86,526 (820.4) | 77,098 (820.4) | 41,443 (301.3) | 40,833 (275.8) | 35,440 (275.8) |
| K turns | 193,250 (1,740.7) | 167,883 (1,740.7) | 133,153 (1,221.7) | 131,371 (1,111.3) | 109,651 (1,111.3) |
| Each further turn | 16,725 (144.2) | 14,228 (144.2) | 14,372 (144.2) | 14,189 (130.9) | 11,630 (130.9) |

Notes:

- **Two runs each.** The tables give each binary's second run. The first runs agree within 4% on every generator row. The first run of all, the engine as copied, read higher on the small rows (in_check 1,775, copy+apply 280), as a first run does. The scan rows last a few milliseconds a pass and are noisy: over both runs of A, B and C, *scan succ* under 50 boards read 427, 308, 323, 382, 500 and 344.
- **The generator did the same work in every state:** the same nodes and the same points judged per bucket, in all nine runs. Under 50 boards that is 79.1 nodes and 8.70 points judged for 7.63 turns.
- **`--pool` is an experiment in the measuring program,** not a change to the engine: freed blocks of up to 512 bytes are kept on free lists by size and handed back, in place of `malloc`.
- **No successor failed the scan** in any run.
- **One late fix, measured again.** The tables were taken before a guard was added to the set scan for multiverses of more than 256 timelines (four lines of `check.cpp`). The final binary, run twice more, agrees with column C within 2% on every generator row: under 50 boards, *K turns* 28,188 and 28,412, each further turn 2,639 and 2,682.
- **How far to trust the small rows.** The machine was less settled by then. Six alternating runs of the binary before the guard and the one after, nine passes each, read *in_check* under 50 boards at 219, 284 and 147 ns before and 165, 147 and 143 after, and *scan succ* at 610, 589 and 362 before and 424, 306 and 258 after: the spread between runs is larger than anything between the two binaries. Read the scan rows as 0.15 to 0.3 µs for check status and 0.3 to 0.6 µs for the submission scan, against 1.6 and 2.5 µs on the engine as copied.

### Entry 1's turn-generation table again, on state C

`fractal-bench`, as in entry 1: its scorer, medians over 3 passes per position and then over positions, among positions with a legal turn. Entry 1's figures are in brackets.

| Positions | First turn, µs, median [p90] | Up to 27 turns, µs | µs per further turn | Turns/s (pooled) | No legal turn: median µs to prove none |
| --- | --- | ---: | ---: | ---: | ---: |
| t0database, under 50 boards | **6.7** [25.2] (16.6 [52.1]) | 52.0 (91.5) | 1.72 (2.83) | 312,798 (167,434) | 25.7 (41.6) |
| t0database, 50-99 boards | 18.4 [68.4] (40.0 [125.9]) | 96.0 (174.9) | 2.70 (4.73) | 258,586 (139,620) | 35.3 (56.7) |
| t0database, 100-199 boards | 36.0 [225.8] (73.5 [354.2]) | 165.6 (309.5) | 3.73 (6.88) | 232,020 (120,081) | 28.1 (45.2) |
| N100 T6, synthetic | 342.6 [653.1] (703.7 [948.7]) | 410.0 (854.0) | 5.25 (14.04) | 155,756 (60,364) | 331.2 (508.0) |
| N160 T7, synthetic | 458.6 [1,456.6] (887.5 [1,882.3]) | 693.2 (1,265.2) | 6.88 (18.40) | 70,172 (34,159) | - |
| N240 T8, synthetic | 1,617.7 [2,710.8] (1,919.9 [3,083.5]) | 2,107.9 (3,096.5) | 13.09 (25.99) | 72,093 (34,388) | 728.3 (1,020.6) |
| N400 T10, synthetic | 2,779.0 [10,550.3] (3,938.8 [11,710.4]) | 2,781.8 (3,941.8) | 11.42 (28.97) | 57,900 (29,003) | 3,143.2 (3,608.8) |
| N600 T12, synthetic | 14,285.9 [96,250.0] (15,501.6 [101,041.7]) | 14,289.1 (15,504.9) | 11.93 (37.39) | 20,675 (13,199) | 6,412.8 (7,375.0) |

- Pseudo-legal movegen is unchanged, as it should be: 631,302 / 397,795 / 285,046 positions/s in the three t0database buckets (entry 1: 611,419 / 398,444 / 286,479).
- The 5-timeline near-mate case: the hypercuboid detector takes 59.4 µs at the same 184 nodes (entry 1: 75.4 µs); a `TurnGenerator` ends exhausted after the same 796 nodes in 433 µs (464 µs).
- The whole bench ran in 89 s, where entry 1's took 137 s.

### Checks run on state C

- `fractal-legality --verify`, 2.3 s: 22,761 positions; 604,020 comparisons of the set scan with the line scan, 3,198 of them with a capture; 3,184 positions in check; 256,488 generated turns replayed through the state machine; 597 positions with no turn, 596 checkmate and 1 stalemate by the detector; none undecided within 2,000,000 nodes; 0 differences. The engine as copied gives the same line, figure for figure.
- The copied tests: 366 pass, 3 skipped, 21 s. Fractal's own: 8 pass, 1.3 s.
- The harness: `selftest` 687 run, 5 skipped (4 need Kairos built, which it never is; 1 needs symlinks), 466 s; `gate --tier commit` 33 s; `gate --tier nightly` 7 minutes.

## 4. The turn generator's move buffers, reserved once and reused: item 7 (2026-11-28)

The fourth change to copied code (spec §3.3 item 7; `docs/gates/G1a-item-7.md`), measured against the engine just before it with the same tool on the same day.

- **Machine:** the desktop of entry 1. **It was not quiet.** Two jobs of other projects were running on about six of its 24 logical processors, and the counter of entry 1 read 33% busy just before the runs. One thread, pinned, priority above normal.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Commit:** *before* is `8e82eb3`, whose engine is entry 3's state C. *After* is the commit that adds this entry. The two binaries differ only in `engine/src/hypercuboid.cpp`.
- **Commands:**

  ```
  fractal-legality --records build/t0db --passes 5 --json FILE        (each binary, twice, in the order before, after, before, after)
  python -I tools/bench/legality_table.py LABEL=FILE ...
  fractal-legality --records build/t0db --ceilings --passes 1 --no-pin
  fractal-legality --records build/t0db --verify
  ```

- **What changed.** The generator lists its candidate moves in one buffer that it keeps, reserved once at 256 moves, and realisation's pseudo-legality test reuses that buffer. The move table and each axis's values are reserved from the candidate list before they are filled. The sequence a point's realisation plays is a member, cleared for each point.

Nanoseconds per position, with heap allocations per position in brackets, as in entry 3.

| Under 50 boards (19,410 positions) | Before, run 1 | After, run 1 | Before, run 2 | After, run 2 |
| --- | ---: | ---: | ---: | ---: |
| build | 6,022 (36.9) | 5,241 (18.2) | 5,677 (36.9) | 5,486 (18.2) |
| first | 12,876 (95.2) | 11,105 (72.2) | 11,602 (95.2) | 11,712 (72.2) |
| K turns | 30,564 (318.2) | 29,928 (286.4) | 31,101 (318.2) | 29,786 (286.4) |
| First turn after the build | 6,854 (58.3) | 5,863 (53.9) | 5,925 (58.3) | 6,227 (53.9) |
| Each further turn | 2,668 (33.6) | 2,839 (32.3) | 2,941 (33.6) | 2,726 (32.3) |

| 50-99 boards (3,162 positions) | Before, run 1 | After, run 1 | Before, run 2 | After, run 2 |
| --- | ---: | ---: | ---: | ---: |
| build | 9,595 (47.6) | 9,297 (25.6) | 10,204 (47.6) | 9,172 (25.6) |
| first | 27,399 (182.9) | 26,722 (154.7) | 27,479 (182.9) | 27,664 (154.7) |
| K turns | 80,279 (736.0) | 81,151 (697.9) | 80,737 (736.0) | 82,018 (697.9) |
| Each further turn | 8,454 (88.4) | 8,702 (86.9) | 8,515 (88.4) | 8,690 (86.9) |

| 100-199 boards (189 positions) | Before, run 1 | After, run 1 | Before, run 2 | After, run 2 |
| --- | ---: | ---: | ---: | ---: |
| build | 14,673 (65.6) | 13,831 (38.9) | 14,395 (65.6) | 13,847 (38.9) |
| first | 45,359 (275.8) | 44,231 (241.8) | 44,107 (275.8) | 45,537 (241.8) |
| K turns | 144,835 (1,111.3) | 145,533 (1,064.2) | 141,676 (1,111.3) | 144,547 (1,064.2) |
| Each further turn | 15,589 (130.9) | 15,876 (128.9) | 15,291 (130.9) | 15,516 (128.9) |

Notes:

- **The allocation counts are exact,** and the same in both runs: they are the program's own count and do not depend on the machine. Under 50 boards construction goes from 36.88 to 18.24 allocations, and a node that builds a generator and takes eight turns from 318.16 to 286.36. Against the engine as copied that is 181 to 18.24 and 519 to 286.36. The targets are 18 and 51.
- **The times are not a clean measurement,** because of the load. What they support: construction is faster, by 3% to 13% in every pair of runs; the whole node under 50 boards is 2% to 4% faster; and at 50 boards and more the node reads 0.5% to 2% slower in all four pairs. That is inside the spread between runs here, but it has the same sign each time, so it is not settled. The before runs here read 8% to 10% above entry 3's column C on *K turns* under 50 boards, which is the load. The runs are to be repeated when the machine is quiet, and the result appended here.
- **The generator did the same work:** the same nodes and the same points judged per bucket in all four runs, and no successor failed the scan.
- **Before, by another reading:** the before binary's counts are entry 3's column C to the last digit (36.9, 95.2 and 318.2 under 50 boards).

Checks:

- `fractal-legality --ceilings`: build 18.24 against a ceiling of 19, *K turns* 286.36 against 290. Run on the engine before the change, it fails on both (36.88 and 318.16).
- `fractal-legality --verify`, with the default eight turns: 22,761 positions; 435,884 comparisons of the set scan with the line scan, 3,195 of them with a capture; 3,184 positions in check; 172,420 generated turns replayed through the state machine; 597 positions with no turn, 596 checkmate and 1 stalemate; no difference.
- The copied tests: 366 pass, 3 skipped. Fractal's own: 23 pass. The pins of `tests/test_legality.cpp` did not move.

### Entry 4 again, on a quiet machine (2026-11-29)

The same two binaries, the next morning. The machine was quiet: the counter read 1.8% busy just before the runs, and no other project's job was running. Three pairs, alternating before and after, nine passes each.

```
fractal-legality --records build/t0db --passes 9 --json FILE        (each binary, three times, in the order before, after, ...)
```

| Under 50 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 5,145 (36.9) | 4,654 (18.2) | 5,111 (36.9) | 4,685 (18.2) | 5,182 (36.9) | 4,627 (18.2) |
| first | 10,510 (95.2) | 9,690 (72.2) | 10,530 (95.2) | 9,688 (72.2) | 10,514 (95.2) | 9,747 (72.2) |
| K turns | 27,665 (318.2) | 26,462 (286.4) | 27,707 (318.2) | 26,505 (286.4) | 27,663 (318.2) | 26,456 (286.4) |
| Each further turn | 2,588 (33.6) | 2,530 (32.3) | 2,591 (33.6) | 2,537 (32.3) | 2,587 (33.6) | 2,520 (32.3) |

| 50-99 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 8,381 (47.6) | 7,686 (25.6) | 8,347 (47.6) | 7,732 (25.6) | 8,381 (47.6) | 7,747 (25.6) |
| first | 24,870 (182.9) | 23,789 (154.7) | 24,886 (182.9) | 23,914 (154.7) | 24,642 (182.9) | 23,717 (154.7) |
| K turns | 73,630 (736.0) | 72,356 (697.9) | 73,517 (736.0) | 72,335 (697.9) | 73,342 (736.0) | 72,414 (697.9) |
| Each further turn | 7,795 (88.4) | 7,765 (86.9) | 7,775 (88.4) | 7,741 (86.9) | 7,786 (88.4) | 7,785 (86.9) |

| 100-199 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 13,313 (65.6) | 12,842 (38.9) | 13,326 (65.6) | 12,777 (38.9) | 13,358 (65.6) | 12,697 (38.9) |
| first | 40,908 (275.8) | 39,531 (241.8) | 41,003 (275.8) | 39,814 (241.8) | 40,973 (275.8) | 41,751 (241.8) |
| K turns | 133,620 (1,111.3) | 130,710 (1,064.2) | 132,276 (1,111.3) | 131,494 (1,064.2) | 133,360 (1,111.3) | 130,461 (1,064.2) |
| Each further turn | 14,530 (130.9) | 14,289 (128.9) | 14,304 (130.9) | 14,368 (128.9) | 14,479 (130.9) | 13,902 (128.9) |

- **The change is faster in every bucket.** Taking the middle run of each binary, under 50 boards construction goes from 5.15 to 4.65 µs (−10%), and the eight-turn node from 27.67 to 26.46 µs (−4.3%). At 50 to 99 boards they go from 8.38 to 7.73 µs and from 73.5 to 72.4 µs (−1.6%). At 100 to 199 boards they go from 13.33 to 12.78 µs and from 133.4 to 130.7 µs (−2.0%).
- **The three runs of each binary agree within 1% on every generator row under 50 boards,** and within 1.5% at 50 to 99 boards. The 189 positions of 100 to 199 boards spread more, as one would expect of so few; one *after* run's *first* row there reads above the *before* runs.
- **The slower reading at 50 boards and more in the first runs was the load.** Here the eight-turn node is faster there in all three pairs.
- **Against entry 3,** the before binary reads 2% below its column C under 50 boards (27,665 against 28,268 for *K turns*): entry 3's machine was 10.5% busy.

## 5. The turn generator's working memory: item 6b (2026-11-29)

Item 6b of spec §3.3, in steps; each step is measured against the one before with the same tool on the same day. This entry is added to as the steps land.

- **Machine:** the desktop of entry 1, quiet: the counter read 3.1% busy just before the runs, and no other project's job was running. One thread, pinned, priority above normal.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Commands:**

  ```
  fractal-legality --records build/t0db --passes 9 --json FILE        (each binary, three times, alternating)
  python -I tools/bench/legality_table.py LABEL=FILE ...
  fractal-legality --records build/t0db --ceilings --passes 1 --no-pin
  fractal-legality --records build/t0db --verify
  ```

### Step 1: bit sets and boxes held inline

*Before* is `193b311`, whose engine is entry 4's *after*. *After* is the commit that adds this section. The search's bit sets (one axis's subset of values) and boxes (a subset per axis) hold up to four and eight 64-bit words inside the object, where they were `std::vector`s (`engine/src/small_words.hpp`). Nothing else changed.

| Under 50 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 4,587 (18.2) | 4,565 (16.0) | 4,573 (18.2) | 4,574 (16.0) | 4,608 (18.2) | 4,568 (16.0) |
| first | 9,740 (72.2) | 9,535 (57.8) | 9,730 (72.2) | 9,511 (57.8) | 9,808 (72.2) | 9,514 (57.8) |
| K turns | 26,814 (286.4) | 25,669 (210.7) | 26,770 (286.4) | 25,640 (210.7) | 26,850 (286.4) | 25,585 (210.7) |
| Each further turn | 2,575 (32.3) | 2,434 (23.1) | 2,570 (32.3) | 2,433 (23.1) | 2,571 (32.3) | 2,424 (23.1) |

| 50-99 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 7,696 (25.6) | 7,688 (22.6) | 7,651 (25.6) | 7,630 (22.6) | 7,704 (25.6) | 7,707 (22.6) |
| first | 23,662 (154.7) | 23,122 (112.0) | 23,694 (154.7) | 23,141 (112.0) | 23,747 (154.7) | 22,982 (112.0) |
| K turns | 72,310 (697.9) | 67,737 (445.6) | 72,338 (697.9) | 67,802 (445.6) | 72,349 (697.9) | 67,799 (445.6) |
| Each further turn | 7,778 (86.9) | 7,133 (53.3) | 7,777 (86.9) | 7,140 (53.3) | 7,770 (86.9) | 7,165 (53.3) |

| 100-199 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 12,678 (38.9) | 12,691 (34.6) | 12,614 (38.9) | 12,731 (34.6) | 12,698 (38.9) | 12,798 (34.6) |
| first | 39,882 (241.8) | 38,546 (177.9) | 39,946 (241.8) | 38,414 (177.9) | 39,851 (241.8) | 38,650 (177.9) |
| K turns | 130,619 (1,064.2) | 123,475 (722.1) | 129,897 (1,064.2) | 122,617 (722.1) | 129,245 (1,064.2) | 124,305 (722.1) |
| Each further turn | 14,220 (128.9) | 13,310 (85.3) | 14,097 (128.9) | 13,196 (85.3) | 14,009 (128.9) | 13,424 (85.3) |

- **Allocations,** under 50 boards: construction 18.24 → 15.99, the eight-turn node 286.36 → 210.69. At 50 to 99 boards the node goes from 697.94 to 445.59, and at 100 to 199 from 1,064.16 to 722.06.
- **Time:** the eight-turn node is 4.3% faster under 50 boards, 6.3% at 50 to 99 and 5.5% at 100 to 199, in all three pairs. Construction is unchanged within the spread.
- **The generator did the same work:** the same nodes and points judged in every run, and no successor failed the scan.
- **Checks:** both pins of `tests/test_legality.cpp` hold. The copied tests pass (366, 3 skipped), and Fractal's own (24, with the new type's test). `fractal-legality --verify` agrees on all 22,761 turn starts. `harness.py verify` is ok and the commit tier passes, 0 declined. The ceilings are lowered to 17 and 215.

### Step 2: the search's working memory kept for the generator's life

*Before* is step 1's commit, `e51fd6f`. *After* is the commit that adds this section. The working memory of a best-first step (its point, region and remainder), of a judgement (the orders' region), of a realisation (the plan of a point and its flags) and of the abstract check (its lists, and its options and memo key per depth of its recursion) is kept in the generator and cleared where each local it replaces was made. A plain move's one or two axes are held inline in the plan. The machine read 7.6% busy just before the runs.

| Under 50 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 4,656 (16.0) | 4,698 (16.0) | 4,646 (16.0) | 4,634 (16.0) | 4,673 (16.0) | 4,686 (16.0) |
| first | 9,683 (57.8) | 9,790 (57.3) | 9,656 (57.8) | 9,694 (57.3) | 9,622 (57.8) | 9,717 (57.3) |
| K turns | 25,997 (210.7) | 24,795 (144.2) | 25,997 (210.7) | 24,538 (144.2) | 26,072 (210.7) | 24,179 (144.2) |
| Each further turn | 2,461 (23.1) | 2,263 (13.1) | 2,465 (23.1) | 2,239 (13.1) | 2,481 (23.1) | 2,181 (13.1) |

| 50-99 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 8,010 (22.6) | 8,194 (22.6) | 7,662 (22.6) | 7,657 (22.6) | 8,167 (22.6) | 7,670 (22.6) |
| first | 23,873 (112.0) | 23,238 (91.6) | 23,620 (112.0) | 23,164 (91.6) | 23,906 (112.0) | 22,728 (91.6) |
| K turns | 68,096 (445.6) | 62,729 (221.7) | 68,874 (445.6) | 63,048 (221.7) | 68,535 (445.6) | 61,718 (221.7) |
| Each further turn | 7,070 (53.3) | 6,314 (20.8) | 7,235 (53.3) | 6,376 (20.8) | 7,135 (53.3) | 6,234 (20.8) |

| 100-199 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 12,933 (34.6) | 12,678 (34.6) | 13,088 (34.6) | 12,739 (34.6) | 13,221 (34.6) | 12,663 (34.6) |
| first | 38,966 (177.9) | 38,979 (152.1) | 39,468 (177.9) | 38,740 (152.1) | 39,612 (177.9) | 38,677 (152.1) |
| K turns | 126,127 (722.1) | 117,900 (354.3) | 125,384 (722.1) | 117,918 (354.3) | 125,212 (722.1) | 114,864 (354.3) |
| Each further turn | 13,660 (85.3) | 12,368 (31.7) | 13,464 (85.3) | 12,409 (31.7) | 13,415 (85.3) | 11,940 (31.7) |

- **Allocations,** under 50 boards: construction stays at 15.99, and the eight-turn node goes from 210.69 to 144.22. At 50 to 99 boards the node goes from 445.59 to 221.70, and at 100 to 199 from 722.06 to 354.25. Each further turn under 50 boards now costs 13.1 allocations, where the engine as copied spent 41.0.
- **Time:** the eight-turn node is 5.6% faster under 50 boards, 8.5% at 50 to 99 and 6% at 100 to 199, taking the middle runs; every pair agrees. Construction and the first turn are unchanged within the spread.
- **A first attempt** kept the abstract check's per-depth lists in `std::deque`s. Construction rose from 15.99 to 21.99 allocations: in this standard library an empty `std::deque` allocates when it is made. The lists are `std::vector`s, sized before the recursion to the most depths it can reach (the axes plus one).
- **The generator did the same work:** the same nodes and points judged in every run, and no successor failed the scan.
- **Checks:** both pins of `tests/test_legality.cpp` hold. The copied tests pass (366, 3 skipped; with `--long`, 372), and Fractal's own (24). `fractal-legality --verify` agrees on all 22,761 turn starts with eight turns taken and with twelve. The commit tier passes, 0 declined. The ceilings are lowered to 17 and 150.

### Step 3: the search's tables kept per thread

*Before* is step 2's commit, `2b14874`. *After* is the commit that adds this section. The tables a search builds (its axes and their value lists, the move table, the scores) and its working memory are lent by a pool kept per thread, one set for each search that has ended on it, and given back emptied with the room they had grown to. The queue and the resume cursor are not lent: the budget counts their capacity, so a stop would otherwise depend on what ran before on the thread. The machine read 2.7% busy just before the runs.

| Under 50 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 4,569 (16.0) | 4,052 (3.2) | 4,605 (16.0) | 4,032 (3.2) | 4,574 (16.0) | 4,059 (3.2) |
| first | 9,547 (57.3) | 8,474 (23.2) | 9,553 (57.3) | 8,481 (23.2) | 9,562 (57.3) | 8,508 (23.2) |
| K turns | 24,259 (144.2) | 22,917 (107.4) | 24,240 (144.2) | 22,912 (107.4) | 24,268 (144.2) | 22,956 (107.4) |
| Each further turn | 2,219 (13.1) | 2,179 (12.7) | 2,215 (13.1) | 2,177 (12.7) | 2,218 (13.1) | 2,180 (12.7) |

| 50-99 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 7,691 (22.6) | 6,870 (3.6) | 7,661 (22.6) | 6,838 (3.6) | 7,640 (22.6) | 6,801 (3.6) |
| first | 22,628 (91.6) | 20,790 (43.0) | 22,672 (91.6) | 20,774 (43.0) | 22,759 (91.6) | 20,807 (43.0) |
| K turns | 61,884 (221.7) | 60,383 (169.9) | 62,008 (221.7) | 60,263 (169.9) | 62,154 (221.7) | 60,251 (169.9) |
| Each further turn | 6,276 (20.8) | 6,330 (20.3) | 6,289 (20.8) | 6,313 (20.3) | 6,298 (20.8) | 6,306 (20.3) |

| 100-199 boards | Before | After | Before | After | Before | After |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| build | 12,577 (34.6) | 11,000 (4.9) | 12,633 (34.6) | 11,040 (4.9) | 12,749 (34.6) | 11,002 (4.9) |
| first | 38,601 (152.1) | 35,056 (81.0) | 38,686 (152.1) | 34,975 (81.0) | 38,788 (152.1) | 35,260 (81.0) |
| K turns | 115,228 (354.3) | 112,450 (279.2) | 115,247 (354.3) | 111,843 (279.2) | 115,449 (354.3) | 112,747 (279.2) |
| Each further turn | 12,009 (31.7) | 12,129 (31.1) | 11,998 (31.7) | 12,047 (31.1) | 12,014 (31.7) | 12,143 (31.1) |

- **Allocations,** under 50 boards: construction 15.99 → 3.15, the eight-turn node 144.22 → 107.43. At 50 to 99 boards construction goes from 22.60 to 3.61 and the node from 221.70 to 169.88; at 100 to 199, from 34.57 to 4.94 and from 354.25 to 279.18. The tool measures many generators in a row on one thread, as the engine's search will make them, so the pool is warm: the figures are what a search pays once its thread has run a few. A thread's first search pays the old figure.
- **Time:** construction is 11% to 13% faster in every bucket, and the eight-turn node 5.5% faster under 50 boards and 2.7% to 2.8% above. Each further turn is unchanged within the spread.
- **A fault found on the way:** as first written, the spare value lists were emptied a second time when the tables went back, which destroyed them, so the axes' value lists were never reused (construction read 6.15). A planted fault, value lists handed back without being emptied, failed no test, and that showed it. Fixed, the same fault fails the generator pin and crashes the new test.
- **The generator did the same work:** the same nodes and points judged in every run, and no successor failed the scan.
- **Checks:** both pins hold. A new test holds each of 41 samples' output equal three ways: alone on a new thread (fresh tables), all in order on one thread, and in reverse order on another with a second generator alive at once. The copied tests pass (366; with `--long`, 372), and Fractal's own (25; with `--long`, 26). `fractal-legality --verify` agrees on all 22,761 turn starts at eight turns and at twelve. The ceilings are lowered to 5 and 112.

## 6. The realised state moved into the record: item 6d (2026-11-29)

Item 6d of spec §3.3, as ruled on 29 November 2026, in two steps. Heap allocations are the program's own count and do not depend on the machine. Times are added when the machine is quiet.

- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Commands:**

  ```
  fractal-legality --records build/t0db --ceilings --passes 1 --no-pin
  fractal-legality --records build/t0db --verify                (and with --turns 12)
  ```

### Step 1: a legal realised state moved into the record

*Before* is `8cb2623`, whose engine is entry 5's step 3. *After* is the commit that adds this section. When a realisation reaches a legal action, the realised state is moved into the record instead of copied. Only the realisation's visit moves: the detector's own start (`s0_`) and the naive detector, the reference, record by copy as before, and the general regime's walk, which can stand on the turn start, hands the visit a copy.

| Heap allocations per position | Before | After |
| --- | ---: | ---: |
| Under 50 boards: build | 3.15 | 3.15 |
| Under 50 boards: first | 23.19 | 22.15 |
| Under 50 boards: K turns | 107.43 | 99.42 |
| 50-99 boards: K turns | 169.88 | 161.09 |
| 100-199 boards: K turns | 279.18 | 267.57 |

- **One state copy fewer per recorded action:** 8.0 fewer allocations in the eight-turn node under 50 boards, the profile's figure for that copy.
- **Times: not yet taken.** Two attempts on 29 November were spoiled by another project's test run, which started during them: in some runs both binaries read 30% to 40% above the others.
- **Checks:** both pins hold. The copied tests pass (366; with `--long`, 372), and Fractal's own (25; with `--long`, 26). `fractal-legality --verify` agrees on all 22,761 turn starts at eight turns and at twelve. The commit tier passes, 0 declined. The ceilings are lowered to 5 and 104.

### Step 2: the record's tables reserved at its first action

*Before* is step 1's commit, `407d5be`. *After* is the commit that adds this section. At its first action the record reserves its tables for 16 actions (the states, and the kept actions with their texts and results), where each grew from one. The budget counts what the record holds, not its room, so no stop moves.

| Heap allocations per position | Before | After |
| --- | ---: | ---: |
| Under 50 boards: build | 3.15 | 3.15 |
| Under 50 boards: first | 22.15 | 22.11 |
| Under 50 boards: K turns | 99.42 | 87.88 |
| 50-99 boards: K turns | 161.09 | 150.01 |
| 100-199 boards: K turns | 267.57 | 256.16 |

- **Item 6's target is met:** the eight-turn node under 50 boards is at 87.88, against 95 for item 6 (ruling of 29 November). The target of 51 is judged after item 1.
- **More than the profile's estimate** of about 8.6, which counted the growth of three of the four tables (the states, the texts, the results). The fourth, the kept actions, grew the same way. (A state's move cannot throw, so growing the states' table moved them; it did not copy them.)
- **Times: not yet taken,** as for step 1.
- **Checks:** both pins hold. The copied tests pass (366; with `--long`, 372), and Fractal's own (25; with `--long`, 26). `fractal-legality --verify` agrees on all 22,761 turn starts at eight turns and at twelve. The commit tier passes, 0 declined. With the results table resized instead of reserved, the generator pin and 11 of the copied suite's turn-generator tests fail. The ceilings are lowered to 5 and 92.

## 7. What the turn generator's pool keeps a thread (2026-11-29)

The first condition of the ruling of 29 November on the pool of spec §3.3 item 6: measure what it keeps, with the bench tool, and record it here. Bytes are the program's own count and do not depend on the machine.

- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Commit:** the commit that adds this entry, whose engine is entry 6's step 2.
- **Command:**

  ```
  fractal-legality --records build/t0db --pool-bytes --no-pin
  ```

- **How it measures.** The tool's `operator new` keeps each block's size in its header and counts the bytes live. Each case runs on a thread of its own, whose pool starts empty. The pool is freed when the thread ends, so what it kept is the drop in live bytes from just before the thread ends to just after it is joined, less what a thread that runs no search frees (24 bytes, its own bookkeeping).
  - *In turn:* a generator on each turn start of the buckets named, one after another, each taking up to eight turns, as entries 4 to 6 make them. One set is kept, grown to the largest position it served.
  - *Nested:* 64 generators alive at once, on the 64 turn starts with the most boards (130 to 186), each taking up to eight turns, then all ended, the last opened first. 64 sets are kept, each grown to its own position.

| Case | Turn starts | Sets | Bytes kept |
| --- | ---: | ---: | ---: |
| In turn, under 50 boards | 19,410 | 1 | 136,740 |
| In turn, through 50-99 boards | 22,572 | 1 | 206,557 |
| In turn, all buckets | 22,761 | 1 | 228,577 |
| Nested, the 64 largest turn starts | 64 | 64 | 2,890,374 |

- **Two runs agree to the byte.**
- **One set** holds 137 KB after the turn starts under 50 boards and 229 KB after all of them, about the figures of the owner's review (130 KB and 220 KB).
- **64 sets kept 2.9 MB** when each served one of the 64 largest turn starts. That is less than the review's 7.8 MB, which I read as 64 sets of about 122 KB each: a set is as large as the largest position it served, so the figure depends on each set's history. If every one of 64 sets had served the largest turn start in the database, they would keep at most 64 × 229 KB, 14.6 MB. The engine's search will bound this by the size bound and memory setting the ruling asks for (spec §3.3 item 6).

### Entry 6's times (2026-11-29)

The times entry 6 left owed, taken later the same day once the other project's test runs had ended. The machine read 3% busy just before the runs and 7% just after, and it was not as steady as for entry 5. In three rounds the same binary varied by up to 8% under 50 boards, more than the change measures, so the runs were repeated in five rounds, and the median of the five is reported.

- **Binaries:** *after 6b* is entry 5's step 3 (`1717a8a`), *step 1* is `407d5be`, *step 2* is `eb74faa`. All three were built with the bench tool as it stood before `--pool-bytes` was added, so they measure the same way.
- **Command:** `fractal-legality --records build/t0db --passes 9 --json FILE`, each binary five times, in the order after 6b, step 1, step 2.

Nanoseconds per position, median of five runs, with the lowest and highest run in brackets:

| | After 6b | Step 1 | Step 2 |
| --- | ---: | ---: | ---: |
| Under 50 boards: build | 4,166 (4,155-4,207) | 4,159 (4,147-4,194) | 4,171 (4,153-4,199) |
| Under 50 boards: first | 8,588 (8,533-8,657) | 8,520 (8,494-8,560) | 8,534 (8,496-8,591) |
| Under 50 boards: K turns | 23,933 (23,076-24,154) | 23,712 (22,988-24,274) | 23,183 (22,421-23,382) |
| 50-99 boards: K turns | 62,511 (62,044-70,050) | 62,172 (60,675-62,828) | 62,356 (59,846-63,072) |
| 100-199 boards: K turns | 116,726 (115,175-119,569) | 114,644 (112,790-119,147) | 114,841 (113,377-116,411) |

- **Under 50 boards the eight-turn node is about 3% faster after both steps:** 23,933 to 23,183 ns. Most of it comes with step 2: each of step 2's five runs (22,421 to 23,381) is faster than four of the five runs before 6d (23,692 to 24,153; the fifth read 23,076).
- **At 50 boards and more the difference is within the spread:** under 1% at 50 to 99 boards and 1.6% at 100 to 199.
- **Construction and the first turn are unchanged,** as they should be: 6d changes only what is recorded.
- **The generator did the same work:** the same nodes and points judged in every run, and no successor failed the scan.

## 8. The oracle harness's times after the corpus change (2026-12-02)

The corpus change (`docs/gates/G1a-corpus-recorded.md`) took the oracle corpus from 41 records to 768. Its review predicted that `verify`, every gate run and the selftest would slow down, because the corpus check asks git four times about every pinned record. These are the times, so that the fix owed for it can be measured against them. No engine code changed.

- **Machine:** the desktop of entry 1, quiet: no other project's job running, and each command run alone.
- **Commit:** the commit that adds this entry; the one before it is `b923598`.
- **Interpreter:** Python 3.12 (`py -3.12`).

| Command | Before | After |
| --- | ---: | ---: |
| The corpus check alone (`corpus.verify`), on HEAD's manifest and on the new one, the same checkouts, two runs each | 2.0 s and 2.3 s, 158 git launches | 41.5 s and 42.1 s, 3,066 git launches |
| `harness.py verify` | not timed | 54 s |
| `harness.py gate --tier commit` | 33 s (entry 3) | 73 s |
| `harness.py selftest` | 459 s, 687 tests (28 November) | 1,091 s, 697 tests |
| of which `test_gate_live.py`, ten tests | not timed | 902 s |
| `harness.py gate --tier nightly` | about 7 minutes (entry 3) | 1,659 s |

- **The corpus check accounts for the growth of `verify` and of the commit tier:** about 40 s each. The commit tier runs it once in its static checks, as `verify` does, though it runs only the 41 commit records.
- **`test_gate_live.py` runs the gate 14 times,** each with the corpus check, which is most of the selftest's growth.
- **The nightly tier's growth is mostly real work:** every oracle search and the engine over 727 more games.
- **The fix is owed as the next change:** ask git once per pin whether its checkout is at the locked commit, and take each record's blob from one listing of the pinned tree.

## 9. Positions that copy without the heap: item 1 (2026-12-02)

Item 1 of spec §3.3 as ruled on 29 November 2026, in three steps (`docs/gates/G1a-item-1.md`). Heap allocations and bytes are the program's own count and do not depend on the machine.

- **Machine:** the desktop of entry 1, quiet: no other job running, and the counter read 6.6% busy just before the timed runs and 6.6% just after. One thread, pinned, priority above normal.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Commits:** *before* is `1d35471`, whose engine is entry 6's step 2. *Step 1* is `e4da92f`, *step 2* `e28c1dd`, *step 3* `84eadb7`.
- **Commands:**

  ```
  fractal-legality --records build/t0db --ceilings --passes 1 --no-pin --json FILE
  fractal-legality --records build/t0db --verify                 (and with --turns 12)
  fractal-legality --records build/t0db --pool-bytes --no-pin
  fractal-legality --records build/t0db --passes 9 --json FILE    (each binary five times, in the order before, step 1, step 2, step 3)
  fractal-bench --sections mate
  ```

### Allocations

| Heap allocations per position | Before | Step 1 | Step 2 | Step 3 |
| --- | ---: | ---: | ---: | ---: |
| Under 50 boards: build | 3.15 | 2.16 | 2.16 | 2.15 |
| Under 50 boards: first | 22.11 | 18.52 | 14.36 | 14.16 |
| Under 50 boards: K turns | 87.88 | 68.30 | 41.59 | 40.82 |
| Under 50 boards: each further turn | 9.9 | 7.5 | 4.1 | 4.0 |
| 50-99 boards: build | 3.61 | 2.77 | 2.77 | 2.61 |
| 50-99 boards: K turns | 150.01 | 133.13 | 93.14 | 86.71 |
| 100-199 boards: build | 4.93 | 4.57 | 4.57 | 3.93 |
| 100-199 boards: K turns | 256.16 | 248.76 | 185.88 | 164.79 |

- **Item 1's target is met:** the eight-turn node under 50 boards is at 40.82, against 51 (spec §3.3 item 6), and the estimate's 41 to 42 (`docs/gates/G1a-item-1-estimate.md`). At 50 to 99 boards it is at 86.71, against the estimate's 86.7.
- **Step 1, the table inline,** takes 19.6 allocations from the node under 50 boards: a copy of a position of four timelines or fewer no longer allocates its table. Construction loses one (3.15 to 2.16).
- **Step 2, the pools,** takes 26.7 more: the successors' boards and timelines, and the chunk lists, come from blocks the thread freed before. A thread's first positions pay the old figure; the tool makes many generators in a row on one thread, as the engine's search will.
- **Step 3, the table from the pools,** takes 0.8 more under 50 boards, where few positions pass four timelines, and 6.4 at 50 to 99 boards and 21.1 at 100 to 199, where many do.
- **The counts are the side branch's to the last digit** (68.30, 41.59, 40.82): folding the review's fixes into the steps moved none of them. With nine passes, as in the timed runs, the pools are warmer and step 2 reads 41.57 and step 3 40.80; each binary read the same counts in all five runs.

### Times

Nanoseconds per position, median of five runs, with the lowest and highest run in brackets:

| | Before | Step 1 | Step 2 | Step 3 |
| --- | ---: | ---: | ---: | ---: |
| Under 50 boards: build | 4,228 (4,222-4,263) | 4,122 (4,103-4,134) | 4,123 (4,116-4,158) | 4,093 (3,924-4,106) |
| Under 50 boards: first | 8,659 (8,656-8,742) | 8,542 (8,496-8,578) | 8,447 (8,373-8,502) | 8,418 (8,281-8,624) |
| Under 50 boards: K turns | 23,016 (22,972-23,050) | 22,606 (22,563-22,720) | 22,167 (21,977-22,279) | 21,959 (21,733-22,038) |
| 50-99 boards: build | 7,073 (6,966-7,211) | 7,013 (6,830-7,301) | 7,160 (6,853-7,299) | 7,118 (6,760-7,421) |
| 50-99 boards: K turns | 60,932 (60,361-61,103) | 60,324 (59,992-61,071) | 59,598 (59,354-59,942) | 59,356 (58,863-59,669) |
| 100-199 boards: build | 11,304 (11,081-11,472) | 11,051 (11,010-11,135) | 11,096 (10,960-11,199) | 11,015 (10,933-11,121) |
| 100-199 boards: K turns | 113,832 (112,323-115,662) | 114,064 (112,710-114,881) | 112,056 (110,580-112,512) | 111,439 (109,691-111,807) |

- **Under 50 boards the eight-turn node is 4.6% faster after the three steps:** 23,016 to 21,959 ns. Steps 1 and 2 each take about 2%, and every run of each is faster than every run of the binary before it. Step 3 takes 0.9%, inside the spread of step 2's runs.
- **At 50 to 99 boards the node is 2.6% faster** (60,932 to 59,356 ns), by 1.0%, 1.2% and 0.4% at the three steps. **At 100 to 199 boards it reads 2.1% faster** (113,832 to 111,439), but the runs of so few positions (189) spread by up to 3%, so that is not settled.
- **Construction is 2.5% faster under 50 boards after step 1** (4,228 to 4,122 ns), with one allocation fewer, and unchanged after it. At 50 boards and more it is within the spread.
- **The gain is at the low end of G0's estimate,** which put item 1 at 10% to 40% of node time on Windows before item 6 and 2% to 15% after it (`docs/gates/G0.md`).
- **The generator did the same work:** the same nodes and points judged in every run of every binary, and no successor failed the scan.

### What the pools keep

`fractal-legality --pool-bytes --no-pin`, as entry 7 measured the turn generator's pool. From step 2 the tool also reports the handle pools of the measured thread: free blocks kept once its generators are gone, the blocks its thread took from the heap, the blocks reused, and the blocks sent back to the heap over the bound.

| Case | Turn generator's pool | Handle pools, step 2: bytes (blocks) | Handle pools, step 3: bytes (blocks) | Sent back over the bound |
| --- | ---: | ---: | ---: | ---: |
| In turn, under 50 boards | 136,740 | 100,016 (399) | 116,128 (509) | 0 |
| In turn, through 50-99 boards | 206,557 | 101,504 (417) | 122,144 (548) | 0 |
| In turn, all buckets | 228,577 | 115,328 (465) | 152,064 (661) | 0 |
| Nested, the 64 largest turn starts | 2,890,374 | 945,952 (3,349) | 1,037,840 (3,954) | 0 |

- **The turn generator's pool keeps what entry 7 recorded, to the byte,** after every step. Before the review's fix to the tool, its first row read 136,732, 8 bytes under entry 7's: the first measured thread paid for the list of spare pools, which is kept for good. A discarded thread pays for it first now.
- **The handle pools keep 116 to 152 KB at steady state,** about a seventh of their bound of 1 MiB (1,048,576 bytes). At step 3, 533,332 blocks were reused under 50 boards against 509 taken from the heap.
- **With 64 searches nested they keep 1,037,840 bytes, 99% of the bound.** Nothing went back over it in any case. At step 2 it was 945,952, 90%; the table's blocks are the difference.
- **Nothing waits in these figures:** each case runs on one thread. What waits from other threads has a bound of its own, as large again (`t5d/pool.hpp`).

### Checks

- **`fractal-legality --verify`,** after each step, with the default eight turns: 22,761 positions; 435,884 comparisons of the set scan with the line scan, 3,195 of them with a capture; 3,184 positions in check; 172,420 generated turns replayed through the state machine; 597 positions with no turn, 596 checkmate and 1 stalemate; no difference. With twelve turns: 604,020 comparisons, 256,488 turns replayed, no difference.
- **The ceilings,** lowered at each step from 5 and 92: build 4, and the eight-turn node 72, 46 and 45.
- **Both pins of `tests/test_legality.cpp` hold.** The copied tests pass (366, 3 skipped), and Fractal's own (33 at step 1, 50 at step 2, 54 at step 3).
- **The copied memory estimate:** `sizeof(GameState)` is 64 bytes larger, 192 to 256, and the searches' estimate of a held position with it. The naive detector on fractal-bench's n = 3 near-mate case stops at its memory ceiling after 997,118 nodes from step 1 on, where the before binary stopped after 1,007,435, as in entry 1: 1.0% fewer. Its verdict, unknown, is the same, and no pin depends on it.

## 10. The records relabelled: which positions later entries measure (2026-12-03)

`data/t0database/to_5dpgn.py` now labels 18 games by the set-up they replay under (`docs/gates/G1a-t0database-labels.md`), so the records it writes by default are not the ones entries 1 to 9 were taken on. This entry puts the two sets side by side at one engine, so that a later figure can be held against an earlier one. Nothing is timed here: the counts are the program's own and do not depend on the machine.

- **The two sets.** `to_5dpgn.py OUT --as-source` writes every game as the source's server labels it, Standard - Turn Zero: the records of entries 1 to 9, byte for byte. `to_5dpgn.py OUT` writes the relabelled records: 15 games as Standard - Defended Pawn, 2 as Standard - Two Timelines and 1 as Standard.
- **From this entry on, every entry names its records.** A figure compared with entries 1 to 9, or with a baseline they give, is taken on the `--as-source` records, or beside its baseline on the same records.
- **Engine:** `86d1fd6`'s, item 1 done. The last row of the second table is the engine before item 1 (`1d35471`'s).
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Commands:**

  ```
  python -I data/t0database/to_5dpgn.py build/t0db                          (relabelled)
  python -I data/t0database/to_5dpgn.py build/t0db-as-source --as-source    (as entries 1 to 9)
  fractal-legality --records DIR --passes 1 --no-pin
  fractal-legality --records DIR --verify --no-pin
  ```

### The positions

| | As the source labels the games | Relabelled |
| --- | ---: | ---: |
| Records that replay to the end in parse mode | 716 | 733 |
| Turn starts under 50 boards | 19,410 | 19,927 |
| Turn starts at 50-99 boards | 3,162 | 3,192 |
| Turn starts at 100-199 boards | 189 | 189 |
| All distinct turn starts | 22,761 | 23,308 |
| Of them with no legal turn (checkmate, stalemate) | 597 (596, 1) | 612 (611, 1) |

- **The 17 more records** are the Defended Pawn and Two Timelines games, which stop within their first actions under the Turn Zero label. Game 115 replays to the end in parse mode under either label; relabelled as Standard its positions have no turn-zero board.
- **`--verify` finds 0 differences on both sets:** 435,884 scans compared on the first and 446,424 on the second.

### Allocations

| Heap allocations per position | As the source labels the games | Relabelled |
| --- | ---: | ---: |
| Under 50 boards: build | 2.15 | 2.15 |
| Under 50 boards: K turns | 40.82 | 40.81 |
| 50-99 boards: build | 2.61 | 2.61 |
| 50-99 boards: K turns | 86.71 | 86.53 |
| 100-199 boards: build | 3.93 | 3.93 |
| 100-199 boards: K turns | 164.79 | 164.79 |
| Before item 1, under 50 boards: build, K turns | 3.15, 87.88 | 3.15, 87.90 |

- **The two sets differ by at most 0.2 of an allocation in any band.** The first column is entry 9's step 3, to the last digit.
- **CI's ceilings** (build 4, the eight-turn node 45) are held on the relabelled records from this change on: 2.15 and 40.81.

## 11. The oracle harness's times with the corpus check batched (2026-12-03)

Entry 8 left a fix owed: the corpus check asked git four questions about every pinned record, each a process of its own. It now asks once a pinned source (`docs/gates/G1a-corpus-check-time.md`). These are the same commands again.

- **Machine:** the desktop of entry 1, quiet: no other project's job running, and each command run alone.
- **Commit:** the commit that adds this entry; the one before it is `9986f46`.
- **Interpreter:** Python 3.12 (`py -3.12`).

| Command | Entry 8, before the corpus grew | Entry 8, after it | Now |
| --- | ---: | ---: | ---: |
| The corpus check alone (`corpus.verify`), 768 records | 2.0 s and 2.3 s, 158 git launches | 41.5 s and 42.1 s, 3,066 git launches | 0.2 s, 12 git launches |
| The exclusions' check alone (`corpus.verify_excluded`), 69 entries | | | 0.04 s, 3 git launches |
| `harness.py verify` | not timed | 54 s | 11 s |
| `harness.py gate --tier commit` | 33 s (entry 3) | 73 s | 30 s |
| `harness.py selftest` | 459 s, 687 tests | 1,091 s, 697 tests (1,470 s in item 1's run) | 449 s, 705 tests |
| `harness.py gate --tier nightly` | about 7 minutes (entry 3) | 1,659 s (1,640 s on 3 December) | 1,605 s |

- **`verify` and the commit tier are back under their times before the corpus grew,** with 727 more records checked.
- **The selftest is back where it was,** with 18 more tests than on 28 November: `test_gate_live.py` runs the gate 14 times, and each run made the corpus check.
- **The nightly tier's time is the oracles' and the engine's work** over 768 records; the corpus check was 40 seconds of it.
- **Still one run of git a record:** reading the records a gate run or a recording feeds (`corpus.feed`). At entry 8's 13.5 ms a launch that is about 10 seconds for each reading of all 768 records. It was not timed apart from the tier, and it is left as it is.

## 12. The relation-fact source against Phase 0's histogram (2026-12-03)

The relation-fact source of spec §3.3 item 4 (`docs/gates/G1b-relations.md`) is the library form of the reading `fractal-relhist` made for G0. `fractal-relhist --check-source` builds the histogram a second time from the library's facts and fails unless every tuple and count is the tool's own. Nothing is timed: the counts are the programs' own and do not depend on the machine.

- **Engine:** `ad4d0ba`'s, with the source added; no copied file differs.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Records:** the `--as-source` records (entries 1 to 9) and the relabelled ones (entry 10).
- **Commands:**

  ```
  fractal-relhist --records build/t0db-as-source --games build/g0/start-games.txt --check-source
  fractal-relhist --records build/t0db-as-source --check-source
  fractal-relhist --records build/t0db --check-source
  ```

| | G0's 507 start games, as the source labels them | Every record, as the source labels them | Every record, relabelled |
| --- | ---: | ---: | ---: |
| Distinct turn starts | 15,387 | 22,761 | 23,308 |
| Relations | 2,496,465 | 3,711,610 | 3,791,525 |
| Attacks | 245,320 | 365,842 | 372,413 |
| Defences | 2,251,145 | 3,345,768 | 3,419,112 |
| Read on a passed multiverse | 1,478,807 | 2,195,811 | 2,239,692 |
| Inputs: attacks, and defences onto heads | 1,254,802 | 1,871,130 | 1,914,428 |
| Inputs leaving the attacker's board | 331,516 | 503,497 | 515,046 |
| Tuples of the histogram | 47,026 | 55,852 | 56,513 |
| Positions whose count differs between the two readings | 0 | 0 | 0 |

- **The first column is entry 2's** to the last digit: 2,496,465 relations over 15,387 turn starts, 162.2 a position, and 1,254,802 inputs, 81.5 a position, 21.5 of them leaving the board.
- **The histograms are equal** in all three runs, tuple by tuple.
- **Not a timing:** the tool takes 0.86 s over the relabelled records without the check and 1.35 s with it, three runs each within 0.03 s. That bounds the source with a map update a fact at about 21 µs a position. The cost of the attack channel is NM6's to measure.

## 13. The feature index on t0database: rows that fire, and Δt (2026-12-03)

The feature index of spec §7 (`docs/gates/G1b-features.md`) maps every relation fact to a row in each colour's view. `fractal-relhist --check-source` now does that for every fact of every turn start, fails on an input that lands on a dead row, and holds each head board's role to the tool's own reading. Nothing is timed but the live-row map's derivation: the counts are the programs' own.

- **Engine:** `86f1a27`'s, with the index added; no copied file differs.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Records:** the `--as-source` records for G0's start games (entries 1 to 9), and the relabelled ones (entry 10).
- **Commands:**

  ```
  fractal-relhist --records build/t0db-as-source --games build/g0/start-games.txt --check-source
  fractal-relhist --records build/t0db --check-source
  ```

| | G0's 507 start games, as the source labels them | Every record, relabelled |
| --- | ---: | ---: |
| Distinct turn starts | 15,387 | 23,308 |
| Relations, in each view | 2,496,465 | 3,791,525 |
| Not inputs (defences onto history boards) | 1,241,663 | 1,877,097 |
| Inputs on live rows: White's view, Black's view | 1,248,131 and 1,248,135 | 1,904,618 and 1,904,617 |
| Inputs on the dropped half of a symmetric pair: White's, Black's | 6,671 and 6,667 | 9,810 and 9,811 |
| Inputs on dead rows | 0 | 0 |
| Live rows that fire at least once, of 68,304 | 9,726 | 10,805 |
| Of them among the gen-1 kinds, of 18,072 | 9,726 | 10,805 |
| Head boards | 25,202 | 38,110 |
| Δt to the present: behind | 611 | 777 |
| Δt 0 | 17,611 | 26,740 |
| Δt 1 | 1,663 | 2,568 |
| Δt 2 | 1,375 | 2,118 |
| Δt 3-4 | 1,853 | 2,678 |
| Δt 5+ | 2,089 | 3,229 |
| Head roles differing from the tool's own reading | 0 | 0 |

- **The first column's Δt buckets are entry 2's** to the last digit, from the library's reading of "the present" and "rounded up" (`docs/gates/G1b-features.md`, rulings 1 and 2).
- **The 6,671 halves** are G0's count of relations on its dropped symmetric rows.
- **54% of the gen-1 rows fire in the start games,** and 60% over every record.
- **The live-row map is derived from movegen in about 6 ms:** the reach of every kind and side, both colours, and the 110,592 rows' fates. One run each; the figure is the tool's own clock around the first call.

## 14. Live relations a head board and view, against the bound of 250 (2026-12-03)

Spec §8.4 bounds the relations one board and view adds to its accumulator at 250, and asks G1 to report how often a position passes it. `fractal-relhist --check-source` now counts, for every head board and view of every turn start, the inputs that land on live rows with that board's piece as the attacker. Nothing is timed.

- **Engine and build:** entry 13's.
- **Commands:** entry 13's two.

| | G0's 507 start games, as the source labels them | Every record, relabelled |
| --- | ---: | ---: |
| Distinct turn starts | 15,387 | 23,308 |
| Board-views (head boards, twice) | 50,404 | 76,220 |
| The most live relations on one board-view | 160 | 168 |
| The most on the board itself | 69 | 69 |
| The most leaving it | 106 | 119 |
| Board-views with more than 100 | 744 | 1,410 |
| More than 150 | 8 | 40 |
| More than 200 | 0 | 0 |
| More than 250 | 0 | 0 |

- **No human position reaches the bound.** The largest count is two thirds of it, and one board-view in 1,900 passes 150.
- **The three maxima are each a column's own:** the board-view with 168 in all is not the one with 69 on the board or the one with 119 leaving it.
- **These are t0database's games,** whose multiverses reach 186 boards (entry 2). Self-play may go wider; the search's own positions are measured at G1c.

## 15. The evaluation from scratch over t0database: positions a stack, and what it costs (2026-12-03)

The scalar integer evaluation of spec §8 (`docs/gates/G1b-eval.md`) is run by `fractal-relhist --check-source` on every turn start, with the bootstrap net and with the test net of seed 1. It is the reference path: every board's record is rebuilt at every call and nothing is cached.

- **Engine:** `359458c`'s, with the evaluation added; no copied file differs.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Machine:** the desktop of entry 1, with nothing else of this project running; one run of each command. The time is the tool's own clock around the evaluations, and is a rough figure.
- **Records:** the `--as-source` records for G0's start games, and the relabelled ones (entry 10).
- **Commands:** entry 13's two.

| | G0's 507 start games, as the source labels them | Every record, relabelled |
| --- | ---: | ---: |
| Turn starts evaluated | 15,387 | 23,308 |
| With 1 active timeline (stack 1) | 10,643 | 16,125 |
| With 2 | 2,239 | 3,460 |
| With 3-4 | 2,089 | 3,066 |
| With 5-8 | 401 | 612 |
| With 9 or more | 15 | 45 |
| Relation rows cut by the bound of 250 | 0 | 0 |
| Bootstrap net: lowest and highest score | −2,669 and 2,150 | −2,669 and 2,150 |
| Scores at the clamp of ±32,000, either net | 0 | 0 |
| Checksum of the bootstrap net's scores | 6824496340402541888 | 16000372583468422575 |
| Checksum of test net 1's scores | 18438877201470782539 | 16538610305817644518 |
| Microseconds a position: the inputs read once, then both nets | 123.5 | 123.4 |

- **69% of human turn starts have one active timeline** and 0.2% have nine or more: 45 positions in all for the fifth stack. §8 expects this, and has G2 re-cut the stacks' edges from gen-1 data.
- **The checksums** are FNV-1a over the scores in the order the tool visits the positions. They are for a later path, the board records or a SIMD one, to meet on the same records.
- **The time is not NM6's.** It is the cost of reading a position's inputs and running this reference twice, about 62 µs a net.

## 16. Board records and the content cache over t0database: NM2, hits, and what it costs (2026-12-03)

The `Evaluator` of spec §8.2 and §8.3 (`docs/gates/G1b-evaluator.md`) is run by `fractal-relhist --check-source` on every turn start, one evaluator a net kept across every record, and each result is held to the evaluation from scratch of entry 15. The run fails if one differs.

- **Engine:** `63a9264`'s, with the evaluator added; no copied file differs.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Machine:** the desktop of entry 1, with nothing else of this project running; one run. The times are the tool's own clock around the calls, and are rough.
- **Records:** the relabelled ones (entry 10), every record in file order.
- **Command:** `fractal-relhist --records build/t0db --check-source`.
- **Cache:** 16,384 entries a net, about 29 MB.

| | |
| --- | ---: |
| Turn starts | 23,308 |
| Differing from the evaluation from scratch, bootstrap net or test net 1 | 0 |
| Lookups of a board's record (test net 1) | 168,811 |
| Hits | 142,175 (84.2%) |
| Records built from the lineage parent's | 26,634 |
| Records built from scratch | 2 |
| Evictions | 10,982 |
| Squares changed from the parent: 1 | 3,414 |
| 2 | 22,879 |
| 3 | 7 |
| 4 | 334 |
| More than 4 | 0 |
| Microseconds a position, both nets, from scratch (entry 15's measure) | 126.1 |
| Microseconds a position, both nets, through the evaluators | 62.6 |

- **NM2 holds on human play:** no turn start of 23,308 differs, with either net.
- **A record is built from its parent by changing at most four squares,** as §8.2 says of the default rules, and two in 86% of cases.
- **The evaluator takes half the reference's time** here. Its lookups are 7.2 a position: each head board and up to four past boards of each active timeline.
- **The times are not NM6's.** Both include reading the position's facts through movegen, which the evaluator does not cache.
- **Entry 15's checksums are unchanged** by the royal flags added to the reference: 16000372583468422575 and 16538610305817644518.

## 17. The kernels' paths: scalar, AVX2 and AVX-512, on the random games and on t0database (2026-12-03)

The evaluator of entry 16 with its arithmetic in the kernels of spec §8.4 (`include/fractal/kernels.hpp`), on each path this machine runs, counting off. Rough figures: one run each.

- **Engine:** `fb4ffa5`'s, with the kernels added; no copied file differs.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked; `src/kernels_avx2.cpp` alone with `-mavx2`, `src/kernels_avx512.cpp` alone with `-mavx512f -mavx512bw`.
- **Machine:** the desktop of entry 1. Not fully quiet: about 10% busy before the runs (other applications), one run of each command. The times are the tools' own clocks, and are rough.
- **Commands:** `build/engine/fractal-tests long_evaluator_paths_timings` (the random games' 812 turn starts in order, test net 1, a cache of 16,384 entries; cold is the first pass, warm the second); `build/engine/fractal-relhist --records build/t0db --check-source` (entry 16's run, now with an evaluator a net for each path).

Microseconds a position on the random games, test net 1:

| | Total | Facts | Records | Leaving rows | Pooling and head |
| --- | ---: | ---: | ---: | ---: | ---: |
| Reference (`fractal::evaluate`) | 110.8 | | | | |
| Scalar path, cold | 54.9 | 13.5 | 12.0 | 12.8 | 16.4 |
| Scalar path, warm | 42.9 | 13.2 | 0.6 | 12.6 | 16.3 |
| AVX2, cold | 25.7 | 13.3 | 4.2 | 6.7 | 1.3 |
| AVX2, warm | 21.8 | 13.2 | 0.5 | 6.6 | 1.3 |
| AVX-512, cold | 24.7 | 13.2 | 3.6 | 6.5 | 1.2 |
| AVX-512, warm | 21.3 | 13.0 | 0.4 | 6.5 | 1.2 |

The first head layer alone, over those positions' head inputs (on average 33.9 of its 92 blocks of 32 inputs are not all zero), nanoseconds a call:

| Path | Skipping zero blocks | Every block |
| --- | ---: | ---: |
| Scalar (reads every input) | 12,180 | 12,253 |
| AVX2 | 661 | 1,668 |
| AVX-512 | 555 | 1,328 |

On t0database, 23,308 turn starts, microseconds a position for the two nets (bootstrap and test net 1):

| | |
| --- | ---: |
| From scratch (entry 15's measure) | 123.7 |
| Evaluator, scalar path | 59.3 |
| Evaluator, AVX2 | 19.5 |
| Evaluator, AVX-512 | 18.1 |

- **Every path equals the reference** on all 23,308 turn starts with both nets, and entry 15's checksums are unchanged: 16000372583468422575 and 16538610305817644518.
- **The kernels take pooling and the head from 16 µs to about 1.3**, and halve the rows leaving the board and a cold record. What is left is reading the facts through movegen (13 µs) and finding the leaving rows (about 6.5), which are scalar.
- **The zero-block skip of the first head layer saves about 1 µs a call** on both SIMD paths, so it is kept.
- **On t0database the paths run one after another on each position,** each with its own evaluators: the later ones may find more of the position's data in the CPU's caches. The random games' figures run each path over every position in turn and do not have this bias.
- **The times are not NM6's.**

## 18. What an evaluation costs, and the attack channel's share: NM6 at G1b (2026-12-03)

Spec §8.5 has G1b record microseconds an evaluation by bucket, and NM6 the attack channel's cost with attacks alone and with defences. `fractal-evalcost` (`docs/gates/G1b-cost.md`) times the evaluator of entries 16 and 17 over every t0database turn start in Phase 0's buckets, under three relation scopes: none, attacks alone (arm NX4's inputs) and attacks and defences (v1's).

- **Machine:** the desktop of entry 1, quiet: nothing else of this project running; the counter read 6.6% busy just before the runs and 1.8% just after. One thread, pinned to logical processor 2, priority above normal.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked; the kernel files with their own flags (entry 17).
- **Engine:** the commit that adds this entry; no copied file differs from `ad4d0ba`'s.
- **Records:** the relabelled ones (entry 10): 733 records, 23,308 distinct turn starts, in record order. No position has 200 boards or more.
- **Net:** the test net of seed 1. Its weights are random; the time does not depend on them.
- **Commands:**

  ```
  fractal-evalcost --records build/t0db --passes 9                    (three times)
  fractal-evalcost --records build/t0db --passes 9 --cache 131072
  fractal-evalcost --records build/t0db --passes 9 --path avx2
  fractal-evalcost --records build/t0db --passes 9 --path scalar
  ```

- **What is timed.** Each figure is the median of nine passes over a bucket, in nanoseconds a position. *As met:* a fresh evaluator carried through the bucket's positions in record order, which is how a search moving along lines meets boards; its cache holds 16,384 records. *Warm:* the same evaluator over the same positions again. *The scan:* `relation_facts` alone. *From scratch:* `fractal::evaluate`, which rebuilds every board. The evaluator's totals are taken with its timers off, and the stages in passes of their own with them on.

### An evaluation, on the AVX-512 path

Nanoseconds a position, as met. The three runs' medians are within 0.5% of each other in the first two buckets and 0.6% in the third; the first run's are given, with the lowest and highest of the three in brackets for v1's reading.

| Boards | Turn starts | No relations | Attacks alone | Attacks and defences | From scratch |
| --- | ---: | ---: | ---: | ---: | ---: |
| Under 50 | 19,927 | 1,754 | 5,957 | 11,069 (11,024-11,069) | 68,922 |
| 50-99 | 3,192 | 3,155 | 11,172 | 20,469 (20,429-20,469) | 107,597 |
| 100-199 | 189 | 4,128 | 16,784 | 32,217 (32,024-32,217) | 169,787 |

### The attack channel

What reading relations adds to an evaluation with none, as met:

| Boards | Attacks alone | Attacks and defences | The channel's share of v1's evaluation |
| --- | ---: | ---: | ---: |
| Under 50 | 4,203 | 9,315 | 84% |
| 50-99 | 8,017 | 17,314 | 85% |
| 100-199 | 12,656 | 28,089 | 87% |

The scan alone, `relation_facts`, and what it returns a position:

| Boards | Attacks alone | Attacks and defences | Attacks | Defences onto heads | Defences onto history | Movegen calls |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Under 50 | 3,609 | 5,406 | 13.4 | 58.3 | 70.2 | 2.82 |
| 50-99 | 6,891 | 10,334 | 30.3 | 107.3 | 136.2 | 5.66 |
| 100-199 | 10,965 | 16,939 | 42.9 | 199.3 | 226.2 | 10.71 |

### Where v1's evaluation spends its time

Under 50 boards, as met, timers on, AVX-512:

| | In all | Reading the facts | Records | Rows leaving the board | Pooling and the head |
| --- | ---: | ---: | ---: | ---: | ---: |
| No relations | 1,859 | 61 | 747 | 92 | 931 |
| Attacks alone | 6,044 | 3,897 | 771 | 361 | 977 |
| Attacks and defences | 11,160 | 6,093 | 2,265 | 1,783 | 1,000 |

At 50 to 99 boards the full reading's stages are 20,513 in all: 11,610, 3,102, 4,298 and 1,501. At 100 to 199: 32,233 in all: 19,201, 3,933, 7,063 and 2,040.

### The cache, and the other paths

Attacks and defences, nanoseconds a position:

| Boards | As met, 16,384 entries | Warm, 16,384 | Warm, 131,072 | Hits as met | AVX2, as met | Scalar, as met |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Under 50 | 11,069 | 10,587 | 9,035 | 82.9% | 11,349 | 30,516 |
| 50-99 | 20,469 | 17,864 | 17,624 | 82.1% | 21,001 | 47,025 |
| 100-199 | 32,217 | 28,346 | 28,256 | 85.0% | 32,622 | 66,458 |

- **An evaluation under 50 boards takes 11.1 µs,** where 85% of human turn starts fall, and 1.75 µs with no relations.
- **The attack channel is 84% of it:** 9.3 µs with defences and 4.2 µs with attacks alone. Defences cost 5.1 µs of that, more than the attacks do.
- **More than half of the evaluation is reading the facts through movegen:** 6.1 µs of 11.2. The move generator is asked 2.8 times a position, and builds a passed multiverse for 1.1 colours.
- **Asking movegen for defence records costs 1.8 µs** of the scan. The rest of what defences cost is in the rows: 1.5 µs in records, for the on-board sums of boards the cache does not hold, and 1.4 µs in the rows leaving the board.
- **The under-50 bucket is not warm at 16,384 entries:** its second pass hits 87.0%, because the bucket's 19,927 positions hold more boards than the cache does. At 131,072 entries it hits 99.9% and takes 9.0 µs, so a miss costs about 2 µs in all.
- **AVX2 is within 3% of AVX-512,** and the scalar path takes 2.8 times as long under 50 boards: pooling and the head are 14.5 µs there against 1.0.
- **For scale:** the turn generator's eight-turn node under 50 boards takes 21,959 ns on the records of entries 1 to 9 (entry 9). How the two add up in a search is NN12's question, measured at G1c.

## 19. The base search on every t0database turn start, and what a generator spends in its trees (2026-12-04)

Spec §5.4 has the generator's budget "sized at G1 from positions in Fractal's own search trees". `fractal-searchcheck` (`docs/gates/G1c-base-search.md`) runs the base search of step 8 on every distinct t0database turn start, holds each search to the rules engine, and records what each generator the search built spent. This entry is the first data for that sizing. It does not size the budgets: the trees are two turns deep and 1,000 nodes at most.

- **Machine:** the desktop of entry 1, nothing else of this project running. One thread, not pinned, normal priority. The times are for scale.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked; the kernel files with their own flags (entry 17).
- **Engine:** the commit that adds this entry; no copied file differs from `ad4d0ba`'s.
- **Records:** the relabelled ones (entry 10): 733 records, 23,308 distinct turn starts, in record order. No position has 200 boards or more.
- **Search:** depth 2, a limit of 1,000 nodes a search, the evaluator on the AVX-512 path with 4,096 cache entries. A generator may spend 100,000 nodes on top of its position's move count and hold 100,000 positions; the detector 100,000 nodes and 100,000 positions.
- **Commands:**

  ```
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net bootstrap
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net test:1
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net test:1 --limit off --stride 4
  ```

- **Every run found nothing:** each root turn replays as a legal turn, a turn is returned exactly where the detector finds one, and each proven mate is a checkmate by the detector. Every tenth position is searched twice and gave the same result, line and counters.

### The three runs

| | Bootstrap net, limit on | Test net 1, limit on | Test net 1, limit off, every fourth |
| --- | ---: | ---: | ---: |
| Positions | 23,308 | 23,308 | 5,827 |
| Search nodes | 11,800,086 | 19,122,678 | 5,346,917 |
| Leaves | 10,691,483 | 18,492,578 | 5,281,149 |
| Generators built | 1,108,603 | 630,100 | 65,768 |
| Generators exhausted | 55,825 | 55,608 | 12,436 |
| Generators stopped, all by nodes | 43 | 60 | 0 |
| Generators that threw | 0 | 0 | 0 |
| Generator nodes spent | 169,917,794 | 167,422,850 | 37,606,327 |
| Turns pulled | 11,786,028 | 19,119,594 | 5,346,235 |
| Cut-offs | 1,023,973 | 511,719 | 43,073 |
| Candidate stops | 15,354 | 31,789 | 0 |
| Widenings | 2,734 | 2,348 | 0 |
| Verdicts: mated, stalemate | 21,543, 45 | 23,866, 13 | 5,689, 0 |
| Detector calls, stopped | 39, 1 | 59, 1 | 0 |
| Witnesses searched | 38 | 58 | 0 |
| Unproven evaluations | 1 | 1 | 0 |
| Proven losses at distance 0 | 611 | 611 | 154 |
| Proven wins at distance 1 | 434 | 388 | 61 |
| Root turn: best searched, first pulled, none | 18,992, 3,704, 612 | 19,246, 3,450, 612 | 3,304, 2,369, 154 |
| Searches the node limit stopped | 6,952 | 15,671 | 5,145 |
| Checksum | 5524131176771300913 | 7794781173325365430 | 7277671440006013630 |
| Search seconds | 315.2 | 460.2 | 121.4 |
| Nodes a second | 37,435 | 41,552 | 44,038 |

Nodes a second by boards on the position: under 50, 41,201, 44,492 and 45,526; 50 to 99, 27,493, 29,845 and 37,521; 100 to 199, 27,760, 27,917 and 26,833.

### A generator, in these trees

| | Bootstrap net, limit on | Test net 1, limit on | Test net 1, limit off |
| --- | --- | --- | --- |
| Nodes spent: median, 90%, 99%, 99.9%, most | 68, 195, 1,713, 8,333, 100,684 | 78, 398, 3,630, 10,153, 100,739 | 106, 752, 6,398, 14,539, 95,140 |
| Positions held: median, 90%, 99%, 99.9%, most | 0, 1, 257, 998, 999 | 1, 60, 581, 998, 999 | 1, 111, 998, 998, 999 |
| Bytes a position held, where 100 or more were held: median, 99%, most | 2,873, 8,337, 15,905 | 2,935, 6,348, 14,058 | 2,677, 6,790, 12,183 |

The detector on each of the 23,308 positions, with 10,000,000 nodes allowed: 40 nodes at the median, 96 at the 90th percentile, 227 at the 99th, 412 at the 99.9th, 1,394 at most; 8 positions held at most.

- **The node budget is far above the usual spend and still binds.** 100,000 is twelve times the bootstrap run's 99.9th percentile, and 43 generators in 1,108,603 reached it. The most one spent is the budget plus its move count.
- **The detector covers almost every stop.** It supplied a turn on 38 of 39 calls, and on 58 of 59. Once in each run it stopped too, below the root, and the node took its unproven evaluation.
- **Positions held is capped by the node limit here,** not by the position: a generator keeps each successor it emits, and no node pulled more than 999 turns. The bytes a position costs are the figure to carry forward: 100,000 positions at the most seen, 15.9 KB, are 1.6 GB, under the copied ceiling of 2 GiB.
- **The memory ceiling and the positions budget never bound.**
- **The bytes are the engine's estimate and are not reproducible:** it counts tables lent from a per-thread pool that earlier searches have grown. They are printed and never compared.
- **With the bootstrap net the search cuts off twice as often** as with random weights (1,023,973 cut-offs against 511,719) and so enters fewer nodes on the same positions.
- **3,704 of 23,308 depth-2 searches did not finish one root turn in 1,000 nodes.** The base search has no table, no hint and no pruning. This is the figure the later pieces move.
- **Sizing is owed** before G1c closes, from deeper trees with the whole search.

## 20. The search's driver on every t0database turn start (2026-12-05)

G1c's second piece (`docs/gates/G1c-driver.md`) adds the transposition table, the hint, PVS, iterative deepening and aspiration to the base search of entry 19. `fractal-searchcheck` runs it on every distinct t0database turn start and holds each search to the rules engine, as in entry 19; `--driver plain` runs the base search, node for node, and `--driver full` the driver. The counts are the content of this entry: a node-limited single-thread search gives the same counts on every target. The times were taken on a machine that is not the project's desktop and are for scale only.

- **Machine:** MacBook Air, Apple M4, 16 GB, fanless, macOS, Apple clang 15.0.0, the NEON path. Other agents' builds and test runs shared the machine throughout. The seven long runs below ran at once, each on one thread.
- **Build:** Apple clang 15.0.0 (clang-1500.1.0.2.5) with libc++, Release, warnings as errors, `build/engine`.
- **Engine:** the driver's working tree on `phase-1c-search`, on top of `0a420dc`; no copied file differs from `0a420dc`'s.
- **Records:** the relabelled ones (entry 10): 733 records, 23,308 distinct turn starts, in record order. No position has 200 boards or more.
- **Search:** as in entry 19, but the evaluator's cache holds 16,384 entries, and the full driver has a table of 262,144 entries, cleared before each position (`--fresh on`), and deepens to the depth asked; aspiration starts at depth 4.
- **Commands:**

  ```
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net bootstrap --limit on --driver plain
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net test:1 --limit on --driver plain
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net test:1 --limit off --stride 4 --driver plain
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net bootstrap --limit on
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net test:1 --limit on
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --net test:1 --limit off --stride 4
  fractal-searchcheck --records build/t0db --depth 4 --nodes 5000 --net bootstrap --limit on
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --stride 50 --net test:1 --driver plain    (CI's line, three times)
  fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --stride 50 --net test:1                   (CI's line, three times)
  ```

- **Every run found nothing:** each root turn replays as a legal turn, a turn is returned exactly where the detector finds one, each proven mate is a checkmate by the detector at the end of its line, and every tenth position searched twice by a new search gave the same outcome, iteration reports and counters.
- **Plain is entry 19's search.** Its three runs print entry 19's three checksums and every counter of its table, on another target and compiler.

### The driver at depth 2

| | Bootstrap net, limit on | Test net 1, limit on | Test net 1, limit off, every fourth |
| --- | ---: | ---: | ---: |
| Positions | 23,308 | 23,308 | 5,827 |
| Search nodes (plain) | 13,055,284 (11,800,086) | 20,239,741 (19,122,678) | 5,391,928 (5,346,917) |
| Leaves | 12,251,922 | 19,789,880 | 5,339,171 |
| Generators built (plain) | 802,129 (1,108,603) | 448,237 (630,100) | 51,232 (65,768) |
| Generators stopped | 0 | 0 | 0 |
| Detector calls | 0 | 0 | 0 |
| Cut-offs | 715,103 | 317,195 | 28,664 |
| Iterations | 42,118 | 42,112 | 10,508 |
| Table probes, hits | 803,362, 30,763 | 449,861, 49,797 | 52,757, 7,553 |
| Table cuts, deeper cuts | 0, 0 | 0, 0 | 0, 0 |
| Table stores | 791,151 | 419,120 | 43,382 |
| Hints replayed, matched again, outside the candidate set | 30,533, 28,834, 39 | 49,600, 37,647, 63 | 7,526, 3,776, 0 |
| PVS re-searches | 32,761 | 205,327 | 48,469 |
| Aspiration fail lows, highs | 0, 0 | 0, 0 | 0, 0 |
| Proven losses at distance 0, wins at distance 1 (plain) | 611, 276 (611, 434) | 611, 218 (611, 388) | 154, 34 (154, 61) |
| Root turn: best searched, none | 22,696, 612 | 22,696, 612 | 5,673, 154 |
| Searches the node limit stopped (plain) | 8,156 (6,952) | 17,471 (15,671) | 5,196 (5,145) |
| Outcomes from an interrupted iteration | 6,926 | 15,863 | 3,672 |
| Checksum | 8550297471691864673 | 14382558094335282988 | 4146965724207511817 |

- **No table cut at depth 2:** iteration 1 stores only the root, and iteration 2's nodes one turn down find no entry of depth 1 or more. The table serves the hint.
- **The root's turn is never the first one pulled:** iteration 1's turn is always in hand, where plain took the first turn pulled in 3,704, 3,450 and 2,369 searches.
- **Fewer mates at distance 1 under the same node limit** than plain's: iteration 1 spends nodes first, so the limit more often stops iteration 2 before the mating turn is searched.
- **Every move of every turn start packed** into a table word: 1,879,263 of them, none too wide.

### The driver at depth 4, 5,000 nodes, bootstrap net, limit on

| Positions | Search nodes | Generators built, stopped | Detector calls | Table hits, cuts, deeper cuts | Hints replayed, hint cuts | Re-searches | Iterations | Fail lows, highs | Proven mates | Checksum |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 23,308 | 111,142,206 | 7,630,908, 272 | 1 | 1,331,264, 781,585, 0 | 544,951, 239,551 | 88,291 | 65,155 | 2,682, 38 | 611 + 394 + 89 | 7831904659110873203 |

- **No deeper cut in 781,585 table cuts.** Every claim of every node was of the depth asked.
- **Proven mates:** 611 losses at distance 0, 394 wins at distance 1, and 89 further off (87 losses, 2 wins), each line replayed to a checkmate.
- **The 272 generator stops were all by nodes;** the one detector call gave a witness that was searched; 22,052 searches the node limit stopped and 14,216 outcomes from an interrupted iteration.

### Times, for scale

Not comparable with entries 1 to 19: another machine and compiler, and the machine was shared. No time here carries a target or a verdict, and none is set beside a desktop figure. The long runs above ran seven at once on a loaded machine, each once, so no time of theirs is given. CI's two lines (467 positions, every 50th), each run three times, the whole run's wall time as the tool prints it:

- **`--driver plain`:** 13.9 s, 30.1 s and 49.2 s.
- **The full driver:** 35.8 s, 49.7 s and 11.8 s.

The spread, from 11.8 s to 49.7 s for the same work, is the load of the shared machine, not the search: every one of the six runs printed the same counters and checksum (10077710911993804378 and 1885327506247645378). The earlier runs of the driver's report, about 16 s each, fall inside it.

## 21. Forty self-play games' cost by board cap, with and without quiescence (2026-12-06)

G1c's third piece (`docs/gates/G1c-quiescence.md`) makes quiescence the default search. This entry records what that costs in Fractal's own games: the forty games of the self-play slice (NM16, g mod 25 == 0) under five board caps, each game's seconds at the slice's cap, and the bench. It is compared with nothing in entries 1 to 19, and it sets no target and gives no verdict: the times were taken on a machine that is not the project's desktop and are for scale only. The checksums and the ends are the content; they are the same on every target.

- **Machine:** MacBook Air, Apple M4, 16 GB, fanless, macOS, Apple clang 15.0.0 (clang-1500.1.0.2.5) with libc++, Release, the NEON path, one thread. Other agents' builds and test runs shared the machine; the load average is given beside each figure.
- **Engines:** without quiescence, the main tree at `7e60a2a` for the slice runs and at `000a563` for the bench; with it, the quiescence piece merged with `000a563` (`4dcaf1c`). The engine and self-play sources are the same at `000a563` and `7e60a2a`. No copied file differs.
- **Records:** the relabelled t0database records (entry 10), read for the slice's openings.
- **One run each, a departure from the first delegate's condition 5.** That condition asks for the spread of at least three runs. Only the full cap with quiescence has three times (2,731, 2,248 and 1,977 s). Every other figure here, the four lower caps on both sides, the full cap without quiescence, each game's seconds and the bench, is one run: each is a count-bearing run made for scale, its counts and checksums are exact, and its seconds are not for comparison.
- **Commands:** `fractal-selfplay --slice --no-recheck --records build/t0db --cap-boards C`, for C = 60, 100, 150 and 200, and without `--cap-boards` (ND13's cap: 200 turns or 400 boards); `fractal bench`.

| Board cap | Without quiescence: s wall | Checksum | Verdicts, at the cap | With quiescence: s wall | Checksum | Verdicts, at the cap |
| ---: | ---: | --- | --- | ---: | --- | --- |
| 60 | 6.6 | 18182643913587755519 | 14, 26 | 26.6 | 15889321310518509463 | 22, 18 |
| 100 | 11.8 | 17673968168538161526 | 20, 20 | 171.4 | 10615971162286910943 | 25, 15 |
| 150 | 17.2 | 8617707406982974689 | 22, 18 | 224.2 | 15353776376912350143 | 26, 14 |
| 200 | 37.3 | 3594530720228885756 | 22, 18 | 350.5 | 6797759152357739787 | 26, 14 |
| 400 | 118.1 | 7618870708595925310 | 27, 13 | 2,731.2 | 6520802781558933272 | 30, 10 |

No run had an undecided end or a fault. Without quiescence the runs were made at load average 5 to 6 (the full cap 115.4 user s); with it at load 2 to 6 (the full cap 2,657.8 user s and 47,449 x 10^9 instructions retired). The slice at the full cap with quiescence was also timed at 2,248 s and 1,977 s by the piece's recording and check, on other loads.

**Each game at the full cap.** The end with quiescence also gives its turns (T), boards (B) and timelines.

| Game | Before, s | Before, end | After, s | After, end | After, T, B and timelines at the end |
| ---: | ---: | --- | ---: | --- | --- |
| 0 | 4.377 | cap boards | 3.100 | cap boards | T  32 B 429 timelines 107 |
| 25 | 0.004 | mate | 0.005 | mate | T   5 B   8 timelines   3 |
| 50 | 6.543 | cap boards | 12.428 | cap boards | T  34 B 410 timelines 104 |
| 75 | 0.207 | mate | 0.745 | mate | T  25 B  47 timelines   9 |
| 100 | 3.912 | cap boards | 37.582 | cap boards | T  32 B 481 timelines 111 |
| 125 | 0.047 | stalemate | 0.032 | stalemate | T  10 B  73 timelines  21 |
| 150 | 0.066 | mate | 0.056 | mate | T   9 B  24 timelines   7 |
| 175 | 0.029 | stalemate | 0.014 | stalemate | T   8 B  27 timelines   7 |
| 200 | 1.463 | mate | 0.116 | mate | T  17 B  26 timelines   4 |
| 225 | 0.600 | mate | 8.447 | cap boards | T  27 B 400 timelines  91 |
| 250 | 0.107 | mate | 0.092 | mate | T  24 B  59 timelines  10 |
| 275 | 2.602 | mate | 0.396 | mate | T  22 B  74 timelines  15 |
| 300 | 4.640 | mate | 363.117 | mate | T  22 B 378 timelines  73 |
| 325 | 2.252 | mate | 0.289 | mate | T  18 B  55 timelines  12 |
| 350 | 0.191 | mate | 0.099 | mate | T  10 B  41 timelines  13 |
| 375 | 0.043 | mate | 0.021 | mate | T  12 B  13 timelines   1 |
| 400 | 0.007 | mate | 0.002 | mate | T   8 B   9 timelines   1 |
| 425 | 0.287 | stalemate | 0.050 | mate | T  11 B  25 timelines   7 |
| 450 | 4.956 | cap boards | 5.621 | cap boards | T  23 B 408 timelines 104 |
| 475 | 0.117 | mate | 0.044 | mate | T  27 B  29 timelines   2 |
| 500 | 26.861 | cap boards | 0.067 | mate | T  11 B  20 timelines   6 |
| 525 | 0.017 | mate | 0.004 | mate | T   7 B  19 timelines   4 |
| 550 | 0.068 | mate | 0.433 | mate | T   9 B  51 timelines  17 |
| 575 | 0.041 | stalemate | 0.021 | mate | T  10 B  29 timelines   8 |
| 600 | 14.101 | cap boards | 14.657 | cap boards | T  35 B 403 timelines 100 |
| 625 | 0.488 | mate | 0.259 | mate | T  12 B  36 timelines  10 |
| 650 | 0.126 | mate | 0.224 | mate | T  18 B  81 timelines  12 |
| 675 | 5.272 | mate | 7.995 | cap boards | T  35 B 418 timelines 102 |
| 700 | 4.526 | cap boards | 1.459 | mate | T   5 B  54 timelines  15 |
| 725 | 15.453 | cap boards | 1638.497 | mate | T  33 B 321 timelines  80 |
| 750 | 0.031 | mate | 0.015 | mate | T   3 B  10 timelines   4 |
| 775 | 0.033 | mate | 0.805 | mate | T  13 B  53 timelines  12 |
| 800 | 5.671 | cap boards | 3.375 | cap boards | T  31 B 425 timelines  90 |
| 825 | 0.318 | mate | 0.651 | mate | T  46 B 120 timelines  26 |
| 850 | 0.267 | mate | 5.610 | mate | T  39 B 296 timelines  64 |
| 875 | 2.591 | cap boards | 52.917 | mate | T  63 B 344 timelines  83 |
| 900 | 1.510 | cap boards | 546.680 | cap boards | T  55 B 446 timelines 106 |
| 925 | 0.226 | mate | 0.452 | mate | T  39 B  58 timelines   8 |
| 950 | 2.926 | cap boards | 0.192 | mate | T  21 B  41 timelines   7 |
| 975 | 4.740 | cap boards | 24.322 | cap boards | T  52 B 449 timelines  77 |

Three games carry 93% of the cost with quiescence: 725, 900 and 300. Before it the dearest game, 500, took 26.9 s.

**The bench.** `fractal bench`, 24 positions at 5,000 nodes each with its own budgets: without quiescence 120,000 nodes in 5.05 user s (signature 5910712389654120484), with it 117,377 nodes in 6.33 user s (signature 15630643317106850130), load average 2 to 6.

## 22. Where the search spends its work in dear self-play searches, quiescence 2 and 0 (2026-12-06)

The eighth delegate's condition 17 asks for a profile of where the search spends its work in the self-play slice's dearest searches. It is made on the quiescence commit, with `quiescence_turns` 2 and 0, before the heuristics piece merges. A scratch program outside the tree reaches each game's engine turn k through the self-play tool's own start and a replay of the game's record. It searches the position, and attributes every generator and detector call to the kind of node that built it, through the search's seams (`on_node`, `on_generator`, `detect_mate`). No file under `src/`, `include/`, `engine/` or `tools/bench/` changed, and no pin moved. The counts are the content of this entry. Under condition 19 the entry proposes nothing.

- **Machine:** MacBook Air, Apple M4, 16 GB, fanless, macOS, Apple clang 15.0.0, the NEON path. Other agents' work shared the machine throughout. The long runs ran two at a time, each on one thread, at load averages of 5 to 14.
- **Build:** Apple clang 15.0.0 with libc++, Release, warnings as errors, `build/engine` at `4dcaf1c`. The program links that build's libraries.
- **Engine:** `4dcaf1c` (quiescence merged); no copied file changed.
- **Games:** from the slice's run at ND13's cap (checksum 6520802781558933272), but for game 38, which is from its own run at `--nodes 20`:
  - game 300, engine turns 3 and 4;
  - game 725, turns 23 to 29;
  - game 900, turns 18 to 21;
  - game 38 at `--nodes 20`, its sixteen turns;
  - game 0, turns 29 to 32, a wide game that is cheap.

  33 positions in all, each taken before its submit. The last search of a game that ended in mate submits nothing and is not profiled (game 38's 17th search, game 725's 30th).
- **Search:** as self-play sets it:
  - Threads 1, Hash 64 MiB, the bootstrap net, root detector retries 4;
  - the game's own node limit (19, 300, 276, 318 and 273), deepening to the greatest depth;
  - budgets of 100,000 generator nodes plus the move count and 100,000 positions, and 100,000 detector nodes and positions;
  - `quiescence_captures` 8, `quiescence_evasions` 4.

  Each position is searched fresh (a new Search with an empty table) at `quiescence_turns` 2 and at 0. It is also searched as the game's own search at 2: one Search over every engine turn from the first, keeping its table. That reproduction's counters equal the self-play engine path's at all 52 searches of games 38, 0 and 300, and it chose the record's turn at all 102 searches it ran.
- **Commands** (the program and its runner are outside the tree):

  ```
  profile --mode fresh --data <slice data> --game 300 --setting-nodes 300 --turns 3..4 --q 2     (and --q 0)
  profile --mode game  --data <slice data> --game 300 --setting-nodes 300 --turns 3..4 --q 2 --engine-check
  the same for game 725 (--turns 23..29), game 900 (--turns 18..21, with the t0database records, split and variants),
  game 38 (--data <game 38's run> --setting-nodes 20 --turns 1..16) and game 0 (--turns 29..32);
  the game-mode runs of games 725 and 900 without --engine-check; the fresh runs of games 38 and 0 and every
  quiescence-0 run with --neutral-check
  ```

- **Every search reconciled.** For each of the 99 searches, the counts summed over the kinds equal the search's own counters on 21 checks (nodes, q-nodes, generators, generator nodes, stops, turns pulled, detector calls, stops and nodes). With every seam set, the 53 cheap searches gave the same counters, turn and result as with none.

### By kind of node, quiescence 2 against 0

Each game's profiled searches, summed. Seconds are the sum of single runs, for scale only:

| game | q | source | searches | nodes | q-nodes | generators | gen. nodes: root | below | q not in check | q in check | all | detector calls | det. nodes: root | below | q in check | all | seconds (sum) |
| ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 300 | 2 | fresh | 2 | 552 | 548 | 185 | 104,111 | 3,099 | 100,472 | 18,152,407 | 18,360,089 | 181 | 538 | 0 | 154,193 | 154,731 | 109.1 |
| 300 | 0 | fresh | 2 | 552 | 0 | 3 | 104,111 | 3,987 | 0 | 0 | 108,098 | 1 | 538 | 0 | 0 | 538 | 0.1 |
| 300 | 2 | game | 2 | 552 | 548 | 185 | 103,669 | 3,099 | 100,472 | 18,152,407 | 18,359,647 | 181 | 538 | 0 | 154,193 | 154,731 | 103.7 |
| 725 | 2 | fresh | 7 | 2,226 | 1,931 | 1,406 | 1,281,372 | 113,386 | 570,390 | 64,305,903 | 66,271,051 | 609 | 9,428 | 0 | 34,864,726 | 34,874,154 | 2041.8 |
| 725 | 0 | fresh | 7 | 2,226 | 0 | 65 | 1,292,022 | 145,288 | 0 | 0 | 1,437,310 | 1 | 9,428 | 0 | 0 | 9,428 | 3.7 |
| 725 | 2 | game | 7 | 2,226 | 1,931 | 1,374 | 1,233,053 | 113,386 | 566,708 | 64,269,550 | 66,182,697 | 608 | 0 | 0 | 34,864,726 | 34,864,726 | 1854.1 |
| 900 | 2 | fresh | 4 | 1,092 | 1,088 | 414 | 29,762 | 0 | 15,249,357 | 0 | 15,279,119 | 0 | 0 | 0 | 0 | 0 | 479.9 |
| 900 | 0 | fresh | 4 | 1,092 | 0 | 4 | 34,150 | 0 | 0 | 0 | 34,150 | 0 | 0 | 0 | 0 | 0 | 0.3 |
| 900 | 2 | game | 4 | 1,092 | 1,088 | 414 | 29,762 | 0 | 15,249,357 | 0 | 15,279,119 | 0 | 0 | 0 | 0 | 0 | 462.2 |
| 38 | 2 | fresh | 16 | 304 | 281 | 135 | 200,043 | 210 | 7,090 | 4,511,422 | 4,718,765 | 47 | 5,100 | 0 | 56,503 | 61,603 | 2.7 |
| 38 | 0 | fresh | 16 | 304 | 0 | 27 | 201,408 | 939 | 0 | 0 | 202,347 | 2 | 5,100 | 0 | 0 | 5,100 | 0.2 |
| 38 | 2 | game | 16 | 304 | 282 | 126 | 110,051 | 210 | 7,456 | 3,692,649 | 3,810,366 | 37 | 0 | 0 | 52,983 | 52,983 | 2.9 |
| 0 | 2 | fresh | 4 | 1,200 | 1,194 | 120 | 119,783 | 6,870 | 562,973 | 0 | 689,626 | 1 | 1,472 | 0 | 0 | 1,472 | 3.2 |
| 0 | 0 | fresh | 4 | 1,200 | 0 | 5 | 122,640 | 9,376 | 0 | 0 | 132,016 | 1 | 1,472 | 0 | 0 | 1,472 | 1.2 |
| 0 | 2 | game | 4 | 1,200 | 1,194 | 109 | 120,408 | 6,870 | 516,493 | 0 | 643,771 | 1 | 1,472 | 0 | 0 | 1,472 | 1.7 |

### The dear searches, fresh

| game | turn | boards | timelines | playable | in check | q2: generators | q2: gen. nodes | q2: in q in check | q2: in q not in check | q2: detector calls / nodes | q2: s | q0: generators | q0: gen. nodes | q0: detector calls | q0: s |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 300 | 3 | 64 | 22 | 22 | 0 | 2 | 104,525 | 0 | 100,472 | 0 / 0 | 0.2 | 1 | 4,053 | 0 | 0.1 |
| 300 | 4 | 94 | 32 | 30 | 0 | 183 | 18,255,564 | 18,152,407 | 0 | 181 / 154,731 | 109.0 | 2 | 104,045 | 1 | 0.1 |
| 725 | 23 | 216 | 52 | 48 | 0 | 67 | 681,774 | 616,833 | 62,511 | 0 / 0 | 3.0 | 1 | 4,162 | 0 | 0.2 |
| 725 | 24 | 248 | 60 | 36 | 1 | 163 | 8,210,273 | 8,079,764 | 110,001 | 60 / 2,885,820 | 210.3 | 1 | 27,371 | 0 | 0.2 |
| 725 | 25 | 266 | 64 | 42 | 0 | 303 | 29,693,411 | 29,677,944 | 8,702 | 296 / 29,600,000 | 1803.5 | 1 | 6,765 | 0 | 0.2 |
| 725 | 26 | 281 | 67 | 37 | 1 | 177 | 9,804,244 | 9,554,344 | 172,872 | 93 / 875,529 | 7.9 | 1 | 77,946 | 0 | 0.2 |
| 725 | 27 | 301 | 75 | 50 | 0 | 317 | 16,145,449 | 15,926,593 | 214,934 | 159 / 1,503,377 | 13.7 | 1 | 5,218 | 0 | 0.2 |
| 725 | 28 | 317 | 79 | 41 | 1 | 61 | 1,247,281 | 33,075 | 1,370 | 1 / 9,428 | 2.2 | 59 | 1,244,738 | 1 | 1.7 |
| 725 | 29 | 320 | 80 | 41 | 0 | 318 | 488,619 | 417,350 | 0 | 0 / 0 | 1.3 | 1 | 71,110 | 0 | 1.0 |
| 900 | 18 | 215 | 44 | 38 | 0 | 2 | 4,708 | 0 | 1,527 | 0 / 0 | 0.1 | 1 | 3,181 | 0 | 0.1 |
| 900 | 19 | 261 | 57 | 52 | 0 | 85 | 175,189 | 0 | 173,652 | 0 / 0 | 0.2 | 1 | 2,820 | 0 | 0.1 |
| 900 | 20 | 317 | 74 | 61 | 0 | 76 | 205,317 | 0 | 203,165 | 0 / 0 | 0.6 | 1 | 4,454 | 0 | 0.1 |
| 900 | 21 | 386 | 93 | 82 | 0 | 251 | 14,893,905 | 0 | 14,871,013 | 0 / 0 | 478.9 | 1 | 23,695 | 0 | 0.1 |

- **The work is at q-nodes.** At quiescence 2, 98.2% of the 33 positions' 105,318,650 generator nodes were spent at q-nodes, and 82.6% at q-nodes in check. At quiescence 0 the same positions spent 1,913,921, most of it at the root. Detector nodes were 35,091,960 against 16,538.
- **Every generator its budget stopped had yielded no turn and held no position** (974 at quiescence 2 fresh). None was stopped by positions or by memory, none threw, and no detector call was stopped by positions or memory.
- **Game 300's turn 4.** 180 generators at q-nodes in check stopped at about 100,000 nodes each with no turn. The detector then found a turn at every one, in 856.6 nodes a call.
- **Game 725's turn 25.** All 296 such detector calls were stopped at their 100,000 nodes, giving 296 unproven evaluations.
- **Game 900's turn 21** spent its work at q-nodes not in check: 250 capture generators spent 14,871,013 generator nodes, 124 of them stopped having yielded no turn (12,756,769 nodes in all), and no detector was called.
- **Game 0's four wide searches** had no q-node in check, and one of 115 capture generators stopped.
- **Fresh and the game's own** chose the same turn at 26 of 33 positions, and gave identical counts kind by kind at 16.
- **Time does not follow the counts:** seconds a million generator and detector nodes ran from 0.62 to 32.16 across the searches of 1 s or more.

### Times, for scale

These figures are not comparable with entries 1 to 19: the machine and compiler are different, and the machine was shared. Each search ran once, so condition 5's spread of three runs is not given: the seconds are single runs, kept beside the counts for scale and stated as a departure from that condition. Three positions have two runs of identical counts, fresh and the game's own: 109.0 and 103.6 s; 478.9 and 461.2 s; 13.7 and 12.0 s. Two more differ only at the root (by 10,334 and 36,660 generator nodes): 210.3 and 153.4 s; 7.9 and 8.9 s. No time here carries a target or a verdict, and none is set beside a desktop figure.

## 23. What the t0database games play on optional boards, against the candidate set (2026-12-16)

Spec §5.5's candidate set [NT6] takes, below the root, only the turns that leave each optional board or capture or promote on it. `fractal-optional` (new, `tools/bench/fractal_optional.cpp`) replays the records and counts, at every turn start: what the game's turn played on optional boards, whether the candidate set holds that turn, where the turn comes in the search's order when it does not, what the optional band holds, and how many legal turns lie inside the set and outside it. It is the count behind `docs/gates/optional-boards-2026-12-16.md`. Nothing is timed: the counts are the program's own and do not depend on the machine.

- **Engine:** `7f8742c`'s. The commit that adds this entry adds the tool and its build lines; no file under `src/`, `include/` or `engine/` differs.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked.
- **Records:** the relabelled ones (entry 10): 761 files, of which 733 replay to the end in parse mode. Turn starts are counted game by game, 28,683 in all, where entry 10 counts 23,308 distinct ones: a position two games share is counted in each.
- **Terms.**
  - An *optional board* is a playable board of the mover's that is not mandatory (T6), by the search's own test.
  - A move is *from* the board it leaves, and *quiet* unless it captures or promotes.
  - A turn is *outside the candidate set* when it holds a quiet move from an optional board.
  - A move is *alone a turn* when, applied by itself to the turn start, it meets the turn's obligations (T5): a branch that rewinds the present (T8, T12), or an arrival on the last mandatory board (T6). It is alone a *legal* turn when it also leaves no royal capturable (C4).
- **Held to the search.** An optional board and a quiet move are the search's own two tests, so the tool does not check the candidate set's definition. It checks the band arithmetic. For each turn the games played, it sums the search scorer's option scores (the role below the root, no hint, the bootstrap net's ordering values) and reads the sum as the search does (`BandLayout::read`). At all 28,683 turns the reading gives the tool's count of quiet moves from optional boards, and its answer on whether the turn captures or promotes. The tool exits 1 on a difference.
- **Two budgets for the pull.** At each turn start with an optional board the tool pulls the search's generator under the search's scorer. The generator has 2,000,000 nodes, a wide budget, unless `--as-search` is given. That gives it the budget the search gives a node's own: 100,000 nodes on top of the position's move count, and 100,000 positions held (`SearchOptions`' defaults; spec §5.4). The mode changes the pull that counts turns and nothing else. The test of whether a legal turn lies inside the set pulls one turn, and keeps its 2,000,000 nodes in every run.
- **Held to the generator.** Wherever the pull went far enough the tool checks three things. All three counts are 0 in each of the three runs that pull, and the tool exits 1 on a difference.
  - The generator yields the game's turn, known by the position after it: at every turn start counted exactly, and at every one counted to the cap where the game's turn is a candidate.
  - Its one-move turns outside the candidate set are as many as the quiet moves that pass the submission test alone: at the 3,164 turn starts where 10,000 pulls passed them all, at 3,568 with 100,000, and at 3,282 under the search's budget.
  - No turn with one quiet move from an optional board comes after a turn with two.
- **Parse mode and the engine's check ruling agree.** With `--strict` the same 733 games replay, and every count below is the same but those that need the pull of legal turns, which that run leaves out.
- **Commands** (run times for scale, one run each):

  ```
  python -I data/t0database/to_5dpgn.py build/t0db               (the relabelled records)
  fractal-optional --records build/t0db --examples 40                 (75 s)
  fractal-optional --records build/t0db --strict --turns 0            (under 1 s)
  fractal-optional --records build/t0db --turns 100000                (9 minutes)
  fractal-optional --records build/t0db --as-search --turns 1000000   (105 s)
  ```

### The turns the games played

| | Under 50 boards | 50-99 | 100-199 | All |
| --- | ---: | ---: | ---: | ---: |
| Turn starts | 25,419 | 3,089 | 175 | 28,683 |
| Moves played | 26,627 | 3,883 | 310 | 30,820 |
| The mover in check (R1) | 2,080 | 601 | 32 | 2,713 |
| With an optional board | 2,628 (10.3%) | 1,379 (44.6%) | 115 (65.7%) | 4,122 (14.4%) |
| Of them in check; not | 813; 1,815 | 257; 1,122 | 26; 89 | 1,096; 3,026 |
| Optional boards a turn start | 0.12 | 0.71 | 1.65 | 0.19 |
| Played a move from or onto an optional board | 299 (1.18%) | 76 (2.46%) | 2 (1.14%) | 377 (1.31%) |
| Played a move from one | 275 (1.08%) | 66 (2.14%) | 1 (0.57%) | 342 (1.19%) |
| Jumps from a mandatory board onto one, in moves | 24 | 10 | 1 | 35 |
| Outside the candidate set | 137 (0.54%) | 32 (1.04%) | 1 (0.57%) | 170 (0.59%) |
| Of them in check; not | 120; 17 | 28; 4 | 1; 0 | 149; 21 |
| A capture or promotion from one and no quiet move, in check; not | 119; 19 | 30; 4 | 0; 0 | 149; 23 |

No turn start has 200 boards or more.

- **The spec's figure holds on these records.** §5.2 quotes Temporal-5D's measurement log, on 692 games: an optional board played in 1.2% / 2.5% / 1.1% of turns. Here it is 1.18% / 2.46% / 1.14%, on 733 games.
- **The candidate set leaves out 170 of the 28,683 turns played, 0.59%,** and 149 of them were played in check.
- **In check with an optional board, 298 of 1,096 turns moved from one:** 149 by a capture or promotion and no quiet move, which the candidate set holds, and 149 with a quiet move, which it does not. Not in check it is 44 of 3,026.

### The moves played from optional boards

Every turn start, 346 moves in 342 turns:

| Move | Played | In check | Alone a turn | From an inactive timeline |
| --- | ---: | ---: | ---: | ---: |
| A capture or promotion | 173 | 149 | 163 | 2 |
| Quiet, within the board, by a pawn or brawn | 0 | 0 | 0 | 0 |
| Quiet, within the board, by another piece | 10 | 2 | 0 | 0 |
| A quiet jump onto a mandatory board | 4 | 0 | 4 | 0 |
| A quiet jump onto another optional board | 1 | 0 | 0 | 0 |
| A quiet branching jump | 158 | 148 | 153 | 0 |
| All | 346 | 299 | 320 | 2 |

- **320 of the 346 moves are alone a turn,** captures and quiet moves alike.
- **16 of the 30,820 moves played are quiet moves from an optional board that are not.** Ten stay within the board: six king moves, two rook moves and two knight moves, by the 17 turns `--examples` prints.

### The turns outside the candidate set

Every turn start, by the turn's first quiet move from an optional board:

| First quiet move | Turns | In check | One move | Without them: no check lost | a check lost | A legal turn inside the set | None | In check with one inside | Of them one move |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Within the board, by a piece | 7 | 1 | 0 | 7 | 0 | 7 | 0 | 1 | 0 |
| A jump onto a mandatory board | 4 | 0 | 4 | | | 4 | 0 | 0 | 0 |
| A jump onto another optional board | 1 | 0 | 0 | 1 | 0 | 1 | 0 | 0 | 0 |
| A branching jump | 158 | 148 | 153 | 3 | 2 | 89 | 69 | 79 | 77 |
| All | 170 | 149 | 157 | 11 | 2 | 101 | 69 | 80 | 77 |

- **"Without them"** is the turn with its quiet moves from optional boards taken out. For the 157 one-move turns nothing is left. Each of the other 13 is still a legal turn: 11 lose no check the game's turn gave, and 2 lose one. None leaves a royal capturable.
- **"A legal turn inside the set":** a generator under the search's scorer yields a first turn that sums at least zero. "None": its first turn sums below zero. There the search pulls from the full set until a turn it has searched is not mated (§5.5, §6.3). No generator ran out of its 2,000,000 nodes.
- **In check, 146 of the 149 turns are a single quiet branching jump.** At 69 of them no legal turn lay inside the candidate set, and at 77 one did.
- **Not in check, a legal turn lay inside the set at all 21.**

### The game's turn in the search's order

Where the game's turn lies outside the candidate set: its place among the turns the generator yields from outside the set, under the search's scorer with no hint. The game's turn is known by the position after it. Under each row is the same for those of its turns that are one quiet branching move and nothing else. The last column is the median number of one-move turns from an optional board at the row's turn starts. Every turn start, with the wide budget and up to 100,000 turns pulled:

| Turn starts | | The first | 2nd to 10th | 11th to 100th | 101st to 1,000th | Later | The pull ended first | Sums as the first does | One-move turns there, median |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| In check, no legal turn inside the set | 69 | 25 | 35 | 8 | 0 | 1 | 0 | 62 | 2 |
| Of them one branching move | 69 | 25 | 35 | 8 | 0 | 1 | 0 | 62 | 2 |
| In check, a legal turn inside the set | 80 | 6 | 19 | 35 | 15 | 3 | 2 | 34 | 4 |
| Of them one branching move | 77 | 6 | 19 | 33 | 15 | 3 | 1 | 32 | 4 |
| Not in check | 21 | 0 | 0 | 0 | 3 | 14 | 4 | 0 | 5 |
| Of them one branching move | 7 | 0 | 0 | 0 | 0 | 7 | 0 | 0 | 5 |

With 10,000 pulled, and again under the search's budget, the places up to the 1,000th are the same. The next two columns then read, row by row: 0 and 1; 0 and 1; 3 and 2; 3 and 1; 12 and 6; 6 and 1.

- **Where no legal turn lies inside the set, the search as built searches the first of these turns,** and goes on only while every turn it has searched is mated (`docs/gates/G1c-rulings-2026-12-04.md`, ruling 4). The game's turn was the first at 25 of the 69: 17 of 49 under 50 boards, and 8 of 20 at 50 to 99.
- **At 62 of the 69 the game's turn sums as the first turn does:** it is the first at 25, and at 37 the first is another one-move turn. A one-move turn sums lowest of the turns with one quiet move from an optional board, so only another one-move turn ties with it. The quiet rank is 0 for every move until history is built, and turns of one sum come in the generator's fixed order. At the other 7 the first turn sums higher.
- **Where a legal turn lies inside the set, the search does not come to these turns** unless every candidate is mated. The game's turn is among the first ten of them at 25 of the 80 turn starts in check, and among the first hundred at 60. Out of check it is among the first hundred at none of the 21.
- **So the search as built, at a node below the root with no hint, leaves out the game's turn at 145 of the 28,683 turn starts, 0.51%,** unless the mate guard widens the node: the 101 with a legal turn inside the set, and 44 of the 69 without.
- **The 146 one-move branches played in check, by how far a node must pull to meet them.** Ten turns from outside the set reach the game's turn at 85 of the 146: 60 of the 69, and 25 of the 77. A hundred reach it at 126 (68 and 58), and a thousand at 141 (68 and 73). The search's budget reaches it at 144 (68 and 76), and the wide budget with 100,000 pulled at 145 (69 and 76).

### What the optional band holds

The pseudo-legal moves that `generate_moves` lists from the optional boards of turn starts that have one. The turn generator's axes hold two kinds of option more, which no row counts: arrivals, and the branching twin (J6) of every jump between two playable boards (`engine/include/t5d/turngen.hpp`).

| | Under 50 boards | 50-99 | 100-199 | All |
| --- | ---: | ---: | ---: | ---: |
| Optional boards | 3,096 | 2,182 | 288 | 5,566 |
| Of them on an inactive timeline (turn starts that have one) | 150 (81) | 214 (102) | 108 (35) | 472 (218) |
| Quiet moves an optional board | 52.8 | 55.3 | 52.6 | 53.8 |
| Captures or promotions an optional board | 3.88 | 4.34 | 2.41 | 3.99 |
| Quiet moves from optional boards a turn start: mean | 62.1 | 87.5 | 131.7 | 72.6 |
| Median; 90th percentile; most | 53; 103; 374 | 60; 184; 622 | 125; 192; 700 | 55; 140; 700 |
| The option space with the optional band over the space without it, as a power of ten: median; 90th percentile; most | 1.13; 2.25; 6.83 | 1.22; 3.87; 8.73 | 2.81; 5.55; 10.05 | 1.18; 2.82; 10.05 |

The last row is the sum over a turn start's optional boards of log10((1 + c + q) / (1 + c)), with c and q a board's capturing and quiet options. It is a ratio of two spaces of options. It is not the ratio of legal turns, and no bound on that ratio follows from it. It is not an upper bound: at the 69 turn starts with no legal turn inside the set, the ratio of legal turns has no finite value. And nothing makes it a lower one, since legality need not thin the two spaces alike.

A board on an inactive timeline is never mandatory while the timeline stays inactive (T6, T11), so below the root a quiet move on it is never a candidate.

The quiet options by class, every turn start:

| Quiet move from an optional board | In check | Not in check | All |
| --- | ---: | ---: | ---: |
| Within the board, by a pawn or brawn | 13,054 | 40,769 | 53,823 |
| Within the board, by another piece | 28,129 | 81,546 | 109,675 |
| A jump onto a mandatory board | 1,533 | 3,131 | 4,664 |
| A jump onto another optional board | 2,430 | 11,114 | 13,544 |
| A branching jump | 29,391 | 88,089 | 117,480 |
| All | 74,537 | 224,649 | 299,186 |

### Legal turns inside the candidate set and outside it

At turn starts with an optional board, a generator under the search's scorer is pulled for up to 10,000 turns and 2,000,000 generator nodes. The turns that sum at least zero are the candidate set, and they come first. A turn start is counted exactly when the generator was exhausted, and to the cap when the candidates were all counted and the turns after them reached the cap. It is not counted when the candidates alone reached the cap or the nodes ran out. Where the count stopped at the cap, the ratio is a lower bound.

| | Under 50 boards | 50-99 | 100-199 | All | All, 100,000 pulled |
| --- | ---: | ---: | ---: | ---: | ---: |
| Turn starts counted exactly; to the cap; not counted | 2,141; 340; 147 | 913; 297; 169 | 25; 65; 25 | 3,079; 702; 341 | 3,315; 695; 112 |
| Legal turns inside the candidate set: median; 90th percentile | 100; 929 | 158; 1,898 | 676; 7,268 | 120; 1,316 | 140; 3,974 |
| The same in check (turn starts) | 9; 136 (806) | 14; 361 (241) | 35; 912 (15) | 10; 157 (1,062) | 10; 182 (1,077) |
| The same not in check (turn starts) | 210; 1,325 (1,675) | 240; 2,588 (969) | 1,110; 7,476 (75) | 224; 2,037 (2,719) | 260; 6,832 (2,933) |
| No legal turn inside the set | 49 | 20 | 0 | 69 | 69 |
| Every legal turn over those inside: median; 90th percentile | 9.9; 40.2 | 9.6; 29.9 | 12.2; 38.8 | 9.8; 37.2 | 11.0; 57.3 |
| At least 2; 10; 100 times (turn starts with one inside) | 1,999; 1,207; 52 (2,432) | 950; 564; 28 (1,190) | 65; 47; 4 (90) | 3,014; 1,818; 84 (3,712) | 3,334; 2,195; 268 (3,941) |

- **Over the turn starts counted, the legal turns number about ten times the candidate set at the median:** 9.8 times over the 3,712 with a legal turn inside the set, and 11.0 over the 3,941 with 100,000 pulled. A ratio that stopped at the cap is a lower bound, and the tail grows with the cap.
- **The medians are not bounds on all 4,122 turn starts.** The 341 not counted, 112 with 100,000 pulled, are not left out at random: at each the candidates alone reached the cap, or the generator's nodes ran out.
- **In check the candidate set is small:** 10 legal turns at the median, against 224 out of check. With 100,000 pulled it is 10 against 260.
- **Under the search's own budget the full set is not pulled to its end at 968 of the 4,122 turn starts:** 457 of 2,628, 421 of 1,379 and 90 of 115 by size. The other 3,154 are counted exactly. That run's cap of 1,000,000 turns cannot bind: a generator spends a node on every action it tests (`SearchBudget::max_nodes`), so under this budget it yields fewer turns than 100,000 and the position's move count.
- **The 69 turn starts with no legal turn inside the set** are the 69 of the table before: at each, the game's turn was a single quiet branching jump, played in check.

### One-move turns from an optional board

A quiet move from an optional board that alone is a legal turn, every turn start:

| | In check | Not in check |
| --- | ---: | ---: |
| Turn starts with an optional board | 1,096 | 3,026 |
| Of them with such a move | 579 | 952 |
| Such moves | 2,756 | 6,832 |
| A turn start that has one: mean; median; 90th percentile; most | 4.8; 3; 11; 21 | 7.2; 5; 17; 93 |
| Branching jumps: such moves; turn starts that have one; the game's turn was one | 2,748; 579; 146 | 4,886; 822; 7 |
| Of those turn starts, with a legal turn inside the set; the game's turn was one | 510; 77 | 822; 7 |
| Jumps onto a mandatory board: such moves; turn starts that have one; the game's turn was one | 8; 8; 0 | 1,946; 485; 4 |
| Of those turn starts, with a legal turn inside the set; the game's turn was one | 8; 0 | 485; 4 |
| Quiet moves that are alone a turn and leave a royal capturable | 1,939 | 4,721 |
| The game's turn was one of them | 146 | 11 |

- **In check the game played a one-move branch at 146 of the 579 turn starts that had one.** By size it is 117 of 464, 28 of 109 and 1 of 6.
- **Those 146 are two cases.** At 69 no legal turn lay inside the candidate set, and the game played a one-move branch at every one. At the other 510 a legal turn lay inside it, and the game played the branch at 77, 15%: 68 of 415, 8 of 89 and 1 of 6 by size.
- **Not in check it played one at 7 of 822:** 6 of 568, 1 of 223 and 0 of 31. It played a one-move jump onto a mandatory board at 4 of the 485 that had one: 3 of 341, 1 of 136 and 0 of 8. A legal turn lay inside the set at every one of them.
- **In check every turn start with a one-move turn has a branching one.** Eight also have a jump onto a mandatory board, and none of those was played.
- **A branch that passes is one in eleven.** In check, 2,748 of the 29,391 quiet branching options from optional boards are alone a legal turn: 26.8 options a turn start with an optional board, of which 2.5 pass. By size the options are 24.1, 34.9 and 31.3 a turn start.

### Legal turns with one quiet move from an optional board

By the scorer's bands these are the first turns outside the candidate set: a turn with two such moves comes after all of them. A turn start is counted where the pull passed them all, which is where it met a turn with two or the generator was exhausted. Every turn start, in check and not: with the wide budget and up to 10,000 turns pulled, with the wide budget and up to 100,000, and under the search's budget, where the cap of 1,000,000 is beyond what the budget can yield:

| | In check, 10,000 | Not, 10,000 | In check, 100,000 | Not, 100,000 | In check, the search's budget | Not, the search's budget |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Turn starts where the pull passed them all; where it did not | 1,010; 86 | 2,154; 872 | 1,054; 42 | 2,514; 512 | 1,013; 83 | 2,269; 757 |
| Such turns a turn start: mean | 498.4 | 2,270.6 | 1,702.4 | 7,208.1 | 550.7 | 2,771.9 |
| Median; 90th percentile; most | 78; 1,125; 9,818 | 1,990; 4,928; 9,887 | 94; 1,350; 81,384 | 2,386; 15,370; 95,248 | 79; 1,136; 15,670 | 2,126; 6,162; 19,453 |
| Of them with a branching jump as that move: mean | 228.6 | 1,016.2 | 821.0 | 3,406.7 | 271.4 | 1,301.9 |
| Median; 90th percentile; most | 30; 560; 5,660 | 752; 2,479; 6,213 | 33; 730; 52,676 | 938; 6,951; 65,700 | 30; 578; 12,004 | 812; 3,195; 14,331 |
| Turns that are that one move and nothing else, in all | 2,548 | 3,599 | 2,672 | 4,902 | 2,581 | 3,954 |

- **The group is wide and its tail is long.** In check it is 94 turns at the median and 1,702 on average with 100,000 pulled, over the 1,054 turn starts where the pull passed it. At the other 42 the pull ended first, and they are in neither figure. By size the average is 1,275, 2,533 and 11,454, and the median 75, 154 and 888.
- **A node's own budget does not pass the group everywhere.** Under the search's budget the pull passed it at 1,013 of the 1,096 turn starts in check and not at 83: 34 of 813, 35 of 257 and 14 of 26 by size. Out of check it did not at 757 of 3,026. Where it did not, the budget ended among the candidates or inside the group, and the tool does not say which.
- **The one-move turns come last in it,** as the search is built, with every quiet rank 0. Each then sums lowest of the group, so a node that takes them from the generator pulls the whole group first.
- **The generator and the submission test agree on them,** at every turn start counted here: the generator's one-move turns are as many as the quiet moves that pass the submission test alone.

## 24. How many iterations the search completes at four node budgets, on t0database turn starts (2026-12-17)

`docs/gates/test-list-2026-12-17.md` sorts the tests for G3 by what they need, and some act only at depth 4 or more. This entry counts how deep the search as built gets. It sizes nothing and gives no verdict. The counts are the content: a node-limited single-thread search gives the same on every target. The times are for scale.

- **Engine:** the tree at `e72ae17`; nothing under `src/`, `include/` or `engine/` has changed since `8e093da`, and the tool was built on 16 December 2026.
- **Machine and build:** the desktop of entry 1, GNU g++ 16.2.0 (MSYS2 ucrt64), Release, the AVX-512 path, one thread. Another session was using the machine.
- **Records:** the relabelled ones (entry 10), 23,308 distinct turn starts, every S-th taken in record order.
- **Search:** the default options (quiescence 2 turns, 8 captures, 4 evasions; a table of 262,144 entries cleared before each position; the four budgets at 100,000), the bootstrap net, a depth limit of 12.
- **Commands,** one run each, for N and S of 300 and 10, 1,000 and 20, 7,000 and 50, 50,000 and 250:

  ```
  fractal-searchcheck --records build/t0db --depth 12 --nodes N --net bootstrap --stride S --repeat 100000
  ```

- **Every run found nothing.** `--repeat 100000` turns off the tool's second search of each tenth position.

| Nodes a search | 300 | 1,000 | 7,000 | 50,000 |
| --- | ---: | ---: | ---: | ---: |
| Positions, with a legal turn | 2,331, 2,262 | 1,166, 1,130 | 467, 449 | 94, 89 |
| Iterations started | 4,214 | 2,499 | 1,248 | 296 |
| Searches the node limit stopped | 2,211 | 1,091 | 436 | 86 |
| Iterations completed, at least; a position with a turn | 2,003; 0.89 | 1,408; 1.25 | 812; 1.81 | 210; 2.36 |
| Outcomes from an interrupted iteration | 1,569 | 689 | 301 | 48 |
| Nodes | 668,896 | 1,098,326 | 3,071,114 | 4,301,001 |
| Of them quiescence nodes | 96.3% | 96.3% | 97.2% | 97.3% |
| Quiescence nodes in check; ended by the evasion cap | 31,497; 20.2% | 53,111; 18.4% | 126,853; 19.4% | 176,663; 23.9% |
| Capture searches begun; ended by the capture cap | 113,177; 14.8% | 186,271; 17.1% | 383,263; 23.2% | 505,817; 29.5% |
| Hints replayed whole; nodes with a hint in the band | 5,508; 5 | 7,560; 9 | 19,234; 368 | 14,725; 1,202 |
| Aspiration windows failed low, high | 0, 0 | 6, 0 | 18, 1 | 10, 4 |
| Generators built | 166,389 | 275,666 | 582,141 | 786,370 |
| Of them stopped, all by nodes | 11 | 13 | 75 | 1,124 |
| Generator nodes spent | 25,140,713 | 41,824,258 | 124,538,546 | 343,856,276 |
| Share the stopped ones spent, at least | 4.4% | 3.1% | 6.0% | 32.7% |
| A generator's nodes: median, 99%, 99.9% | 97, 641, 2,941 | 101, 664, 3,673 | 129, 850, 9,296 | 169, 1,308, 100,188 |
| Detector calls; a turn found; stopped | 8; 8; 0 | 6; 6; 0 | 30; 26; 1 | 205; 196; 9 |
| Checksum | 11398291380133319674 | 9410115305848493220 | 17552512964411968750 | 9525489810752531909 |
| Nodes a second, for scale | 24,212 | 24,140 | 18,572 | 11,824 |

- **Iterations completed** is the iterations started less the searches the limit stopped. A search stopped exactly between two iterations is counted as if it had lost one, so the figure is a lower bound.
- **The share of the stopped generators** counts each at 100,000 nodes, the least one spends before its budget stops it.
- **Capture searches begun** are the quiescence nodes not in check that neither cut off on the standing evaluation nor lacked a capture.
- **The samples differ:** the four runs take different positions, and the last has 94. The columns show a trend, not a comparison position by position.

## 25. How 251 of NM16's games end with every pruning heuristic off and with all eight on (2026-12-09 and 2026-12-20)

The ninth delegate's decision of 8 December 2026 (its conditions 24 to 30; `docs/gates/G1c-heuristics.md`, ruling 1; `docs/gates/G1c-selfplay.md`, ruling 18) asks for a reading of the same games by the search the branch pins and by the pruning heuristics' last commit, which turns all eight devices on by default. That commit's recording was refused and it is kept out of the branch, so its arm is played on a kept tree. The reading is never the run of record: NM16's 1,000 games are not run, and no rate here is NM16's. It sets no target and gives no verdict, and nothing was tuned from it. Every game is `go nodes N` on one thread and reads no clock, so no figure but the seconds depends on the machine's load or its power.

- **Machine:** MacBook Air, Apple M4, 16 GB, fanless, macOS, Apple clang 15.0.0 with libc++, Release, warnings as errors, the NEON path. Other programs shared the machine throughout.
- **Engine, every switch off:** the main tree's `fractal-selfplay` at `d9a292c` (the search of `9083146`: quiescence at the horizon, no pruning heuristic). It is the search both self-play pins are recorded on, and the search of the branch today: with every switch off the heuristics piece changes no node of it.
- **Engine, all eight on:** `a11163c`, the kept last commit (the branch's search with the eight switches of `SearchOptions` on by default), built in a worktree of its own. No copied file differs.
- **Games:** 0 to 99, 500 to 625 and 800 to 824, 251 in all, fixed by the ninth delegate on 8 December before the all-on search had played any game.
- **Settings:** the tool's defaults (the cap of 200 turns or 400 boards, 4 root detector retries, the bootstrap net, one thread, 64 MiB of table) and `--records build/t0db`, one process a range of at most 25 consecutive games, `--no-recheck`. Each undecided game was then played alone with the recheck on (the detector under 102,400,000 nodes). A game that reached two hours of processor time was to be stopped and named: none did in either arm's ranges, and three of the games played alone did.
- **One run each, a departure from the first delegate's condition 5.** The games are counts: a second run of a range prints the same lines (the arm with every switch off was played twice, `G1c-selfplay.md`, "The reading's first arm"). Seconds are single runs, for scale only.
- **Commands:**

  ```
  fractal-selfplay --games A..B --records build/t0db --no-recheck     (each range, with each arm's build)
  fractal-selfplay --games G..G --records build/t0db                  (each undecided game alone, the recheck on)
  ```

- **When:** every switch off on 9 December, two processes at a time. All eight on on 20 December from 11:03 to 16:07, three processes at a time and one game alone beside them, on mains power.

### The ends

| Games | Devices | Mate | Stalemate | Board cap | Turn cap | Undecided | Total |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 to 99 (set-ups; 0 to 15 at 300 nodes) | off | 62 | 9 | 28 | 0 | 1 | 100 |
| 0 to 99 (set-ups; 0 to 15 at 300 nodes) | on | 63 | 7 | 23 | 4 | 3 | 100 |
| 500 to 625 (set-ups) | off | 81 | 10 | 32 | 0 | 3 | 126 |
| 500 to 625 (set-ups) | on | 80 | 11 | 26 | 6 | 3 | 126 |
| 800 to 824 (start-game positions) | off | 10 | 0 | 12 | 1 | 2 | 25 |
| 800 to 824 (start-game positions) | on | 11 | 0 | 10 | 2 | 2 | 25 |
| **All** | off | **153** | **19** | **72** | **1** | **6** | 251 |
| **All** | on | **154** | **18** | **59** | **12** | **8** | 251 |

With every switch off 172 games end in a verdict, 73 at the cap and 6 undecided; with all eight on 172, 71 and 8. No game had a fault.

| Every switch off \ all eight on | Mate | Stalemate | Board cap | Turn cap | Undecided |
| --- | ---: | ---: | ---: | ---: | ---: |
| Mate | 127 | 3 | 11 | 10 | 2 |
| Stalemate | 4 | 15 | 0 | 0 | 0 |
| Board cap | 22 | 0 | 47 | 1 | 2 |
| Turn cap | 0 | 0 | 0 | 1 | 0 |
| Undecided | 1 | 0 | 1 | 0 | 4 |

- 194 of the 251 pairs end in the same kind of end, and 109 are equal in end, engine turns, T, boards and timelines.
- Roots that asked their detector: 216 (6 of them again) in 101 games with every switch off; 185 (10 again) in 84 games with all eight on. The roots that asked again are the undecided ends, and with all eight on two more (games 531 and 574), which then ended otherwise.

**Beside the first run** (`G1c-selfplay.md`, "The first run": 5 December, the driver's search before quiescence, which finished games 0 to 52 and 500 to 625):

| Games 0 to 52 and 500 to 625 (179) | Mate | Stalemate | Board cap | Turn cap | Undecided |
| --- | ---: | ---: | ---: | ---: | ---: |
| The first run (5 December: the driver's search, no quiescence, no pruning) | 93 | 31 | 49 | 1 | 5 |
| Every switch off (quiescence, the pinned search) | 114 | 13 | 48 | 0 | 4 |
| All eight on | 114 | 12 | 37 | 10 | 6 |

### The undecided ends

With every switch off: games 46, 536, 545, 584, 801 and 820 (their table is in `G1c-selfplay.md`, "The reading's first arm"). With all eight on: games 12, 46, 52, 536, 584, 600, 815 and 820.

- **b, undecided with the devices only: 4** (games 12, 52, 600 and 815). **c, undecided without them only: 2** (545 and 801). Undecided in both: 4 (46, 536, 584 and 820), each the same game turn for turn. **b - c = 2**, under the ninth delegate's threshold of 6. With six such pairs a split of 4 and 2 or wider comes by chance about two times in three (1 - 20/64; arithmetic).
- **Every undecided end of the all-on arm was put to the engine with every switch off.** A diagnostic of the session's, kept outside the repository, replays one engine's game through the other by the tool's own seam (`Seams::engine_turn`): the second engine searches every position as it would, the logged turn is put in place of its own, and at the logged game's last position it is asked as at any other. It is built against each tree's libraries. At all eight last positions the engine with every switch off also found no turn and proved none absent, with the same line of game (engine turns, T, boards, timelines, roots asked and again).

| Game | Start | N | Engine turns | T | Boards | Timelines | Roots asked, again | Alone, the recheck on (the detector under 102,400,000 nodes) | The other engine's own turn was this arm's, along its path | The other engine at the last position | The other engine's own game |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | --- | --- | --- | --- | --- |
| 12 | Misc - Timeline Battleground | 300 | 20 | 20 | 339 | 56 | 6, 1 | stopped too, by its budget | 19 of 20 | undecided here too | mate at T 13, 252 boards |
| 46 | Misc - Timeline Strategos | 258 | 10 | 16 | 80 | 20 | 1, 1 | a turn exists | 10 of 10 | undecided here too | undecided at T 16, 80 boards |
| 52 | Standard - Defended Pawn | 333 | 26 | 30 | 397 | 83 | 4, 1 | not finished: stopped at 7,227 s of processor time, the two-hour limit, of which the game itself takes about 6,000 s and the recheck had about twenty minutes | 12 of 26 | undecided here too | mate at T 13, 23 boards |
| 536 | Small | 333 | 16 | 17 | 294 | 106 | 1, 1 | not finished: stopped at 7,209 s of processor time, the two-hour limit | 16 of 16 | undecided here too | undecided at T 17, 294 boards |
| 584 | Small | 294 | 22 | 24 | 234 | 62 | 1, 1 | stopped too, by its budget | 22 of 22 | undecided here too | undecided at T 24, 234 boards |
| 600 | Small | 333 | 34 | 35 | 287 | 71 | 2, 1 | stopped too, by its budget | 28 of 34 | undecided here too | board cap at T 35, 403 boards |
| 815 | t0db-0195 turn 24 | 327 | 21 | 45 | 300 | 61 | 4, 1 | stopped too, by its budget | 19 of 21 | undecided here too | board cap at T 43, 405 boards |
| 820 | t0db-0684 turn 20 | 327 | 11 | 31 | 275 | 63 | 2, 1 | not finished: stopped at 7,207 s of processor time, the two-hour limit | 11 of 11 | undecided here too | undecided at T 31, 275 boards |

- **So neither of the ninth delegate's thresholds is crossed** (its condition 30): no undecided end of the all-on arm is decided by the other engine at the same position, and b - c is 2. No undecided end was found that the devices' order made.
- **What the 251 pairs do not show:** that the devices leave the rate of such ends unchanged. 6 of 251 and 8 of 251 can show only a large change.
- **The two arms end undecided at ten distinct positions.** Under 102,400,000 detector nodes one has a turn (game 46), six stopped too (12, 545, 584, 600, 801 and 815) and three were not finished in two hours of processor time (536, 820 and 52).
- **Game 600 is the slice's game** that refused the last commit's recording, and the same game with the same line that refused history's alone on 7 December. For it the diagnostic was also run the other way: the engine with every switch off ends its own game at the board cap, and the all-on engine along that path ends there too (25 of its 34 own turns were the other's).

### The games that run to the turn cap

No condition asked for this. With all eight on, 12 games run to the 200-turn cap, against 1 with every switch off:

| Game | Start | N | All eight on: engine turns | T | Boards | Timelines | Every switch off: end | T | Boards | Timelines |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: | ---: |
| 5 | Standard - Reversed Royalty | 300 | 200 | 200 | 201 | 1 | mate | 40 | 255 | 57 |
| 9 | Focused - Just Kings | 300 | 200 | 200 | 392 | 3 | mate | 11 | 25 | 7 |
| 10 | Focused - Just Pawns | 300 | 200 | 200 | 201 | 1 | mate | 42 | 91 | 12 |
| 41 | Focused - Just Kings | 297 | 199 | 200 | 396 | 3 | mate | 11 | 25 | 7 |
| 505 | Focused - Just Kings | 309 | 199 | 200 | 396 | 3 | mate | 11 | 25 | 7 |
| 521 | Focused - Just Kings | 273 | 199 | 200 | 396 | 3 | mate | 11 | 25 | 7 |
| 549 | Standard - Reversed Royalty | 282 | 199 | 200 | 201 | 1 | board cap | 30 | 414 | 96 |
| 553 | Focused - Just Kings | 333 | 199 | 200 | 396 | 3 | mate | 11 | 25 | 7 |
| 569 | Focused - Just Kings | 273 | 198 | 200 | 396 | 3 | mate | 11 | 25 | 7 |
| 617 | Focused - Just Kings | 312 | 198 | 200 | 396 | 3 | mate | 11 | 25 | 7 |
| 812 | t0db-0426 turn 60 | 291 | 140 | 200 | 202 | 1 | mate | 93 | 140 | 11 |
| 823 | t0db-0533 turn 5 | 276 | 195 | 200 | 202 | 1 | turn cap | 200 | 202 | 1 |

- Ten of the twelve are mates with every switch off, one a board cap and one a turn cap in both.
- Seven are games of Focused - Just Kings, of its fourteen among the 251: a mate at T 11 with 25 boards and 7 timelines without the devices, 198 to 200 engine turns on 3 timelines with them. The other seven Just Kings games end, with the devices, in 3 mates and 4 stalemates (without them 5 mates and 2 stalemates). Game 41 did the same with history alone on 8 December.
- The five others (games 5, 10, 549, 812 and 823) each end at T 200 with 201 or 202 boards on one timeline. In four of them the search with every switch off had 11 to 96 timelines at its end; game 823 is the same in both arms.
- Over all the mates are level, 153 and 154: 22 games at the board cap without the devices are mates with them, 11 mates end at the board cap with them and 10 at the turn cap. Fewer games end at the board cap, 59 against 72, and the games at either cap are 73 and 71.
- A turn-cap end is ND13's cap, counted as the cap by NM16, and no fault. Both sides of every game are the same engine at 258 to 333 nodes a turn on the bootstrap net, so this is no measure of strength; only a match can read it (§12.3). Nothing was tuned and no device was singled out.

### Power and seconds

- **A departure from the ninth delegate's condition 27** ("on mains power"). The reading itself ran on mains power. The games played alone and the diagnostic's runs began on mains power at 16:09 on 20 December; the supply was taken away some time after 16:47, and they ran on the battery until the session's governor paused the two still running (game 52's) at 19:52. The laptop slept on an empty battery without going down. On mains power again they were resumed at 08:28 on 21 December and ended by 10:18. No run was repeated for it: the games read no clock.
- **Seconds, for scale only and not comparable between the arms** (other programs and the session's own runs shared the machine, differently each day): with all eight on the games' seconds sum to 45,184 (the longest: game 604, 6,013 s, at the board cap; game 52, 5,751 s; game 552, 3,606 s). With every switch off the first playing of that arm summed to 31,213 s, the longest game 604 at 4,720 s.

## 26. Where the search spends its work in entry 22's dear searches, every pruning heuristic off and all eight on (2026-12-21)

The ninth delegate's condition 19 asks for entry 22's profile again on the tree of the pruning heuristics' last commit, with every device on and with every device off, the off counts to equal entry 22's. That commit is kept out of the branch (`docs/gates/G1c-heuristics.md`, ruling 1), so the profile is taken on the kept tree (the twelfth delegate's condition 42). The counts are the content of this entry. It proposes nothing, and nothing was tuned from it.

- **Machine:** MacBook Air, Apple M4, 16 GB, fanless, macOS, Apple clang 15.0.0 with libc++, Release, the NEON path, on mains power. The two arms ran side by side, with the mates-in-one run and the playing of the records beside them, at load averages 5.6 to 7.9.
- **Engine:** `a11163c`, the kept last commit, built in a worktree of its own. The program is entry 22's scratch program, outside the tree, linked against that build's libraries, with one flag added that sets every switch of the heuristics on or off (`SearchOptions::set_heuristics`). No file of the tree changed and no pin moved.
- **Positions:** entry 22's 33: game 300's engine turns 3 and 4, game 725's 23 to 29, game 900's 18 to 21, game 38 at `--nodes 20` (its sixteen turns) and game 0's 29 to 32, each taken before its submit. They are reached by replaying the pinned search's records of those games. The files of 6 December were no longer among the session's, so games 300, 725, 900 and 38 were played again on 21 December by the main tree's build at `8b0c32c` (every switch off), and game 0's record is the reading's (entry 25).
- **Search:** as self-play sets it (entry 22): one thread, 64 MiB of table, the bootstrap net, 4 root detector retries, the game's own node limit (276, 318, 273, 19 and 300), `quiescence_turns` 2. Each position is searched fresh, by a new Search with an empty table, once with every device off and once with every device on.
- **One run each, a departure from the first delegate's condition 5:** these are counts. Seconds are single runs beside other long runs, for scale only.
- **Commands:**

  ```
  profile --mode fresh --data <the game's record> --game 725 --setting-nodes 300 --turns 23..29 --q 2 --heuristics off     (and on)
  the same for game 300 (--turns 3..4), game 900 (--turns 18..21, with the t0database records, split and variants),
  game 38 (--setting-nodes 20 --turns 1..16) and game 0 (--turns 29..32)
  ```

### Every device off against every device on

Each game's profiled searches, summed:

| game | devices | searches | nodes | q-nodes | generators | gen. nodes: root | below | q not in check | q in check | all | detector calls | det. nodes: all | generators stopped by nodes | detector calls stopped | unproven evaluations | seconds (sum) |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 300 | off | 2 | 552 | 548 | 185 | 104,111 | 3,099 | 100,472 | 18,152,407 | 18,360,089 | 181 | 154,731 | 182 | 0 | 0 | 213.3 |
| 300 | on | 2 | 552 | 548 | 185 | 104,111 | 3,099 | 100,472 | 18,152,407 | 18,360,089 | 181 | 154,731 | 182 | 0 | 0 | 216.3 |
| 725 | off | 7 | 2,226 | 1,931 | 1,406 | 1,281,372 | 113,386 | 570,390 | 64,305,903 | 66,271,051 | 609 | 34,874,154 | 619 | 323 | 323 | 4886.5 |
| 725 | on | 7 | 2,226 | 1,931 | 1,406 | 1,281,606 | 113,386 | 570,390 | 64,313,487 | 66,278,869 | 609 | 34,874,154 | 619 | 323 | 323 | 4885.3 |
| 900 | off | 4 | 1,092 | 1,088 | 414 | 29,762 | 0 | 15,249,357 | 0 | 15,279,119 | 0 | 0 | 124 | 0 | 0 | 1071.0 |
| 900 | on | 4 | 1,092 | 1,088 | 414 | 32,425 | 0 | 15,249,357 | 0 | 15,281,782 | 0 | 0 | 124 | 0 | 0 | 1072.3 |
| 38 | off | 16 | 304 | 281 | 135 | 200,043 | 210 | 7,090 | 4,511,422 | 4,718,765 | 47 | 61,603 | 47 | 0 | 0 | 8.1 |
| 38 | on | 16 | 304 | 281 | 135 | 200,480 | 206 | 7,090 | 4,505,329 | 4,713,105 | 47 | 58,590 | 47 | 0 | 0 | 8.1 |
| 0 | off | 4 | 1,200 | 1,194 | 120 | 119,783 | 6,870 | 562,973 | 0 | 689,626 | 1 | 1,472 | 2 | 0 | 0 | 6.3 |
| 0 | on | 4 | 1,200 | 1,194 | 120 | 119,783 | 6,870 | 562,973 | 0 | 689,626 | 1 | 1,472 | 2 | 0 | 0 | 6.3 |

- **Off equals entry 22.** For each of the five games the searches, nodes, q-nodes, generators, generator nodes by kind of node and in all, detector calls and detector nodes equal entry 22's fresh rows at quiescence 2: 105,318,650 generator nodes and 35,091,960 detector nodes over the 33 positions.
- **With every device on, nothing of the shape changes.** Every position reaches the same depth and searches the same nodes and q-nodes, builds the same number of generators and makes the same detector calls. The same 974 generators are stopped by their node budget, the same 323 detector calls are stopped and the same 323 evaluations are unproven.
- **What differs is generator nodes, by 4,821 in 105,318,650,** at the root in games 725, 900 and 38, at q-nodes in check in games 725 and 38 and, by four, at nodes below the root in game 38; and in game 38's detector nodes, 58,590 against 61,603. Games 300 and 0 are equal in every count.
- **Why so little:** at these node limits every one of the 33 searches ends at depth 0 or 1, but game 725's turn 28, and 98.2% of the generator nodes are spent at q-nodes (entry 22). No device prunes or reduces there: a q-node not in check keeps the quiescence scorer whatever the switches, and a q-node in check orders its evasions by killers and history (`include/fractal/search.hpp`, "QUIESCENCE IS UNCHANGED"), which is where the counts of games 725 and 38 differ.
- **What moves is under the main scorer.** The generator nodes that differ are the root's (+234, +2,663 and +437 in games 725, 900 and 38), those below the root (−4 in game 38) and those of q-nodes in check (+7,584 in game 725 and −6,093 in game 38). The q-nodes not in check, which keep the quiescence scorer, are equal in all five games. That agrees with what NM16's mates in one show of the same scorer at depth one (`docs/gates/G1c-mates.md`, "The kept tree, all eight on"; `docs/gates/G1c-heuristics.md`, ruling 23).
- **So entry 22's profile stands for the all-on search.** The devices neither move where the dear self-play searches spend their work nor make them cheaper.

### The dear searches

| game | turn | off: depth | nodes | q-nodes | generators | gen. nodes | det. calls / nodes | s | turn | on: depth | nodes | q-nodes | generators | gen. nodes | det. calls / nodes | s | turn |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | --- | ---: | --- |
| 300 | 3 | 1 | 276 | 275 | 2 | 104,525 | 0 / 0 | 0.4 | same | 1 | 276 | 275 | 2 | 104,525 | 0 / 0 | 0.4 | same |
| 300 | 4 | 1 | 276 | 273 | 183 | 18,255,564 | 181 / 154,731 | 212.9 | same | 1 | 276 | 273 | 183 | 18,255,564 | 181 / 154,731 | 215.9 | same |
| 725 | 23 | 1 | 318 | 317 | 67 | 681,774 | 0 / 0 | 4.6 | same | 1 | 318 | 317 | 67 | 689,262 | 0 / 0 | 4.7 | same |
| 725 | 24 | 1 | 318 | 317 | 163 | 8,210,273 | 60 / 2,885,820 | 419.3 | same | 1 | 318 | 317 | 163 | 8,210,507 | 60 / 2,885,820 | 419.3 | same |
| 725 | 25 | 1 | 318 | 317 | 303 | 29,693,411 | 296 / 29,600,000 | 4395.9 | differs | 1 | 318 | 317 | 303 | 29,693,507 | 296 / 29,600,000 | 4395.0 | differs |
| 725 | 26 | 1 | 318 | 317 | 177 | 9,804,244 | 93 / 875,529 | 22.0 | same | 1 | 318 | 317 | 177 | 9,804,244 | 93 / 875,529 | 21.8 | same |
| 725 | 27 | 1 | 318 | 317 | 317 | 16,145,449 | 159 / 1,503,377 | 36.6 | same | 1 | 318 | 317 | 317 | 16,145,449 | 159 / 1,503,377 | 36.2 | same |
| 725 | 28 | 11 | 318 | 29 | 61 | 1,247,281 | 1 / 9,428 | 4.8 | same | 11 | 318 | 29 | 61 | 1,247,281 | 1 / 9,428 | 5.0 | same |
| 725 | 29 | 1 | 318 | 317 | 318 | 488,619 | 0 / 0 | 3.4 | same | 1 | 318 | 317 | 318 | 488,619 | 0 / 0 | 3.4 | same |
| 900 | 18 | 1 | 273 | 272 | 2 | 4,708 | 0 / 0 | 0.2 | same | 1 | 273 | 272 | 2 | 4,708 | 0 / 0 | 0.2 | same |
| 900 | 19 | 1 | 273 | 272 | 85 | 175,189 | 0 / 0 | 0.5 | same | 1 | 273 | 272 | 85 | 175,189 | 0 / 0 | 0.5 | same |
| 900 | 20 | 1 | 273 | 272 | 76 | 205,317 | 0 / 0 | 1.3 | same | 1 | 273 | 272 | 76 | 205,317 | 0 / 0 | 1.4 | same |
| 900 | 21 | 1 | 273 | 272 | 251 | 14,893,905 | 0 / 0 | 1069.0 | same | 1 | 273 | 272 | 251 | 14,896,568 | 0 / 0 | 1070.2 | same |

The turn column says whether the fresh search's turn is the game's own (entry 22: fresh and the game's own search chose the same turn at 26 of 33 positions). Seconds here are two to three times entry 22's (4,886.5 s against 2,041.8 s for game 725), for the load.

## 27. The evaluation's share of search time on the MacBook Air, every pruning heuristic off and all eight on: readings for NN12 (2026-12-23)

The twelfth delegate's decision of 21 December 2026 (its condition 47; `docs/gates/G1c-selfplay.md`, "Delegate decisions") asks for the share read here by the same command in both configurations of the search. **These are readings, not NN12's measurement.** NN12's verdict is the desktop's, on the search the owner names as finished and on the workload he rules (`docs/gates/G1c-evalshare.md`, ruling 1; the first delegate's conditions, `docs/gates/G1c-driver.md`, "Delegate decisions"). The entry sets no target and gives no verdict, nothing was tuned from it, and its figures are compared with nothing in entries 1 to 19, which are the desktop's.

- **Machine:** MacBook Air, Apple M4 (10 cores), 16 GB, fanless, macOS, the NEON path. **Not quiet.** The owner's programs ran throughout, a game client in front among them; the five busiest at each run's start are at the entry's end, and the load average was 4.0 to 5.4 across workload (a)'s runs and 4.4 to 13.7 across (b)'s at the runs' starts and ends. The session ran nothing else: the runs were made one at a time. One thread, not pinned (the platform gives no pinning), priority as given.
- **Power:** every run was started on mains power, and a run the machine had slept inside would have been made again: none was. The first run of (b) in each configuration ended on battery, the machine unplugged inside it; every other run began and ended on mains. Between runs the script waited for mains twice.
- **Build:** Apple clang 15.0.0 with libc++, Release, `-O2 -DNDEBUG`, warnings as errors, as the tool prints it.
- **Commit:** `7831656` on `phase-1c-search` (CI's run 51191853150), the build `AGENTS.md`'s list was run on; the program is `fractal-evalshare` (`docs/gates/G1c-evalshare.md`).
- **The search:** the branch's default search, as the tool's header prints it: quiescence at the horizon, the candidate limit on, each generator and each detector call held to 100,000 nodes and 100,000 positions, 40 root detector retries, a table of 262,144 entries; one thread; a new search with an empty table and cache for every position, timed and untimed. **Every switch off** is `--heuristics off`, the branch's default. **All eight on** sets the eight pruning devices' switches with `--switches` on the same build; the last commit, which turns them on by default, is kept out of the branch and was not built for this.
- **Net:** test net 1 (`--net test:1`): spec §8.5 names a test net, whose every weight is non-zero.
- **Positions:** every 50th turn start of each of Phase 0's board-count buckets over the t0database record games as the tool reads them (761 files, 733 replayed to their end, 23,308 distinct turn starts): 467 positions, 399 under 50 boards, 64 of 50 to 99, 4 of 100 to 199 and none of 200 or more.
- **Workloads,** the first two alternatives of ruling 1 of `G1c-evalshare.md`: **(a)** depth 1 with no node limit, three passes a run; **(b)** depth 2 with a limit of 100,000 nodes a search, one pass a run, the positions the limit stops counted apart and left out of the figures. A run of (b) with three passes takes about three and a half hours here, so its three passes were made as three runs.
- **What a figure is.** The share is evaluation time over timed search time, each summed over a bucket's positions in one pass; evaluation time is the sum of the evaluator's four phase timers. Each pass also searches every position untimed: the clock's cost is (timed - untimed) / untimed, and the share less the clock is (evaluation time - (timed - untimed)) / untimed. A run's figure is the median of its passes.
- **Runs:** three of each workload in each configuration, the two configurations by turns, one run at a time: 09:57 to 13:50 for (a), 13:50 on 23 December to 00:54 on 24 December, with waits for mains power from 15:02 to 16:22 and from 17:28 to 20:14, for (b).
- **Commands,** each with `--json FILE`:

  ```
  build/engine/fractal-evalshare --records build/t0db --depth 1 --stride 50 --passes 3 --net test:1 --heuristics off
  build/engine/fractal-evalshare --records build/t0db --depth 1 --stride 50 --passes 3 --net test:1 --switches history,killers,reverse_futility,null_move,iir,late_move_caps,lmr,rank_pruning
  build/engine/fractal-evalshare --records build/t0db --depth 2 --nodes 100000 --stride 50 --passes 1 --net test:1 --heuristics off
  build/engine/fractal-evalshare --records build/t0db --depth 2 --nodes 100000 --stride 50 --passes 1 --net test:1 --switches history,killers,reverse_futility,null_move,iir,late_move_caps,lmr,rank_pruning
  ```

### The runs

The checksum is over the value, bound, proof, nodes, evaluations and stop of every position in order: it is the same in the three runs of a workload and configuration, so they searched the same trees and differ in seconds alone.

| Run | Workload | Configuration | Started | Run s | User s | Load average at its start and end | Power at its start and end | Positions | Cut short | Nodes | Checksum |
| --- | --- | --- | --- | ---: | ---: | --- | --- | ---: | ---: | ---: | --- |
| a-off-1 | (a) | every switch off | 23 Dec 09:57 | 2,392.3 | 2,151.8 | 4.60; 5.36 | mains; mains | 467 | 0 | 1,634,091 | 12122052033089213740 |
| a-on-1 | (a) | all eight on | 23 Dec 10:39 | 2,300.1 | 2,060.2 | 4.51; 4.16 | mains; mains | 467 | 0 | 1,584,803 | 9122223112193047339 |
| a-off-2 | (a) | every switch off | 23 Dec 11:17 | 2,306.7 | 2,112.7 | 4.16; 4.86 | mains; mains | 467 | 0 | 1,634,091 | 12122052033089213740 |
| a-on-2 | (a) | all eight on | 23 Dec 11:56 | 2,240.3 | 2,054.1 | 4.71; 4.84 | mains; mains | 467 | 0 | 1,584,803 | 9122223112193047339 |
| a-off-3 | (a) | every switch off | 23 Dec 12:33 | 2,322.1 | 2,108.0 | 4.84; 4.03 | mains; mains | 467 | 0 | 1,634,091 | 12122052033089213740 |
| a-on-3 | (a) | all eight on | 23 Dec 13:12 | 2,244.8 | 2,051.4 | 4.03; 4.49 | mains; mains | 467 | 0 | 1,584,803 | 9122223112193047339 |
| b-off-1 | (b) | every switch off | 23 Dec 13:50 | 4,332.3 | 3,917.9 | 4.49; 4.37 | mains; battery | 400 | 67 | 3,745,964 | 2633517537583147527 |
| b-on-1 | (b) | all eight on | 23 Dec 16:22 | 3,931.1 | 3,469.4 | 5.15; 5.60 | mains; battery | 422 | 45 | 3,968,989 | 11024727910455399297 |
| b-off-2 | (b) | every switch off | 23 Dec 20:14 | 4,366.8 | 3,898.7 | 13.69; 5.29 | mains; mains | 400 | 67 | 3,745,964 | 2633517537583147527 |
| b-on-2 | (b) | all eight on | 23 Dec 21:27 | 4,074.0 | 3,469.2 | 5.35; 8.91 | mains; mains | 422 | 45 | 3,968,989 | 11024727910455399297 |
| b-off-3 | (b) | every switch off | 23 Dec 22:35 | 4,504.4 | 3,874.9 | 8.52; 5.48 | mains; mains | 400 | 67 | 3,745,964 | 2633517537583147527 |
| b-on-3 | (b) | all eight on | 23 Dec 23:50 | 3,858.7 | 3,455.8 | 5.53; 6.58 | mains; mains | 422 | 45 | 3,968,989 | 11024727910455399297 |

### (a) Depth 1, no node limit, three passes a run, every switch off

| Boards | Positions | Cut short | Nodes | Evaluations a node | Share, run 1 | Run 2 | Run 3 | Lowest and highest pass of all | Clock's cost, each run | Share less the clock, each run |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- | --- |
| <50 | 399 | 0 | 1,041,406 | 1.000 | 65.2% | 65.3% | 65.4% | 64.9% to 66.1% | 0.2%; 0.2%; 0.1% | 65.7%; 65.1%; 65.3% |
| 50-99 | 64 | 0 | 538,277 | 1.000 | 61.8% | 61.7% | 62.1% | 61.5% to 63.0% | -1.6%; -0.8%; 0.6% | 62.3%; 61.8%; 62.0% |
| 100-199 | 4 | 0 | 54,408 | 1.000 | 75.2% | 74.9% | 74.7% | 74.1% to 75.5% | -0.8%; -0.1%; -1.5% | 75.1%; 75.4%; 75.0% |
| 200+ | 0 | 0 | | | | | | | | |
| all | 467 | 0 | 1,634,091 | 1.000 | 64.5% | 64.6% | 64.8% | 64.4% to 65.5% | -0.5%; -0.2%; 0.3% | 64.8%; 64.6%; 64.7% |

### (a) Depth 1, no node limit, three passes a run, all eight on

| Boards | Positions | Cut short | Nodes | Evaluations a node | Share, run 1 | Run 2 | Run 3 | Lowest and highest pass of all | Clock's cost, each run | Share less the clock, each run |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- | --- |
| <50 | 399 | 0 | 996,615 | 1.000 | 65.0% | 65.0% | 65.1% | 64.9% to 65.1% | -2.2%; -0.5%; 0.2% | 65.7%; 65.2%; 64.9% |
| 50-99 | 64 | 0 | 534,567 | 1.000 | 60.5% | 60.5% | 60.7% | 60.4% to 60.8% | 0.2%; -0.1%; -0.7% | 60.4%; 60.4%; 60.9% |
| 100-199 | 4 | 0 | 53,621 | 1.000 | 76.0% | 75.5% | 75.8% | 75.2% to 76.1% | -1.3%; 1.2%; -0.6% | 76.3%; 75.6%; 75.4% |
| 200+ | 0 | 0 | | | | | | | | |
| all | 467 | 0 | 1,584,803 | 1.000 | 64.0% | 64.0% | 64.1% | 63.9% to 64.1% | -1.4%; -0.2%; -0.1% | 64.5%; 64.1%; 64.0% |

### (b) Depth 2, 100,000 nodes a search, one pass a run, every switch off

| Boards | Positions | Cut short | Nodes | Evaluations a node | Share, run 1 | Run 2 | Run 3 | Lowest and highest pass of all | Clock's cost, each run | Share less the clock, each run |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- | --- |
| <50 | 361 | 38 | 3,437,236 | 0.932 | 70.5% | 70.0% | 69.4% | 69.4% to 70.5% | -4.5%; 1.9%; -4.0% | 71.9%; 69.4%; 70.7% |
| 50-99 | 39 | 25 | 308,728 | 0.948 | 65.3% | 62.8% | 63.1% | 62.8% to 65.3% | 0.0%; 3.5%; 1.8% | 65.3%; 61.5%; 62.4% |
| 100-199 | 0 | 4 | | | | | | | | |
| 200+ | 0 | 0 | | | | | | | | |
| all | 400 | 67 | 3,745,964 | 0.933 | 70.1% | 69.4% | 69.0% | 69.0% to 70.1% | -4.2%; 2.0%; -3.6% | 71.4%; 68.8%; 70.1% |

### (b) Depth 2, 100,000 nodes a search, one pass a run, all eight on

| Boards | Positions | Cut short | Nodes | Evaluations a node | Share, run 1 | Run 2 | Run 3 | Lowest and highest pass of all | Clock's cost, each run | Share less the clock, each run |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- | --- |
| <50 | 371 | 28 | 3,240,822 | 0.944 | 73.1% | 72.9% | 73.5% | 72.9% to 73.5% | 1.2%; -0.9%; -0.7% | 72.7%; 73.2%; 73.7% |
| 50-99 | 49 | 15 | 650,687 | 0.953 | 59.7% | 60.4% | 60.0% | 59.7% to 60.4% | 2.3%; 0.4%; 2.8% | 58.8%; 60.2%; 58.9% |
| 100-199 | 2 | 2 | 77,480 | 0.888 | 55.5% | 60.0% | 54.5% | 54.5% to 60.0% | 0.7%; 8.8%; -1.3% | 55.2%; 56.5%; 55.1% |
| 200+ | 0 | 0 | | | | | | | | |
| all | 422 | 45 | 3,968,989 | 0.945 | 69.8% | 69.8% | 70.1% | 69.8% to 70.1% | 1.4%; -0.5%; 0.1% | 69.4%; 70.0%; 70.0% |

### What the readings show

Over all the positions a workload finishes; a run's figure is the median of its passes.

| Workload | Configuration | Positions | Run 1 | Run 2 | Run 3 | Lowest and highest pass |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| (a) depth 1, no limit | every switch off | 467 | 64.5% | 64.6% | 64.8% | 64.4% to 65.5% |
| (a) depth 1, no limit | all eight on | 467 | 64.0% | 64.0% | 64.1% | 63.9% to 64.1% |
| (b) depth 2, 100,000 nodes | every switch off | 400 of 467 | 70.1% | 69.4% | 69.0% | 69.0% to 70.1% |
| (b) depth 2, 100,000 nodes | all eight on | 422 of 467 | 69.8% | 69.8% | 70.1% | 69.8% to 70.1% |

- **Every figure is above one half:** in each bucket, run and pass, from 54.5% (the two positions of 100 to 199 boards that (b) finishes with all eight on, one run) to 76.1% (the four positions of that bucket in (a), all eight on, one pass). That is this machine's reading on the NEON path with a test net, beside other programs. It is not NN12's verdict, and no verdict is drawn from it.
- **The two configurations read within a point of each other.** In (a), all eight on reads about half a point below every switch off, in every run and pass (63.9% to 64.1% against 64.4% to 65.5%); the trees differ (1,584,803 nodes against 1,634,091). In (b) the two overlap (69.8% to 70.1% against 69.0% to 70.1%), and they are not over the same positions: the limit stops 67 positions with every switch off and 45 with all eight on.
- **The two workloads differ by more than their spread.** (b) reads 4.8 points above (a) with every switch off and 5.8 points above with all eight on (median runs), where the runs of one workload and configuration are within 1.1 points of each other and its passes within 1.1. Ruling 1 of `G1c-evalshare.md` asks which is of record.
- **By bucket,** (a) reads 65.0% to 65.4% under 50 boards, 60.5% to 62.1% from 50 to 99 and 74.7% to 76.0% on the four positions from 100 to 199. (b) reads 69.4% to 73.5% under 50 boards and 59.7% to 65.3% from 50 to 99, and it finishes none of the four from 100 to 199 with every switch off and two of them with all eight on.
- **The counts are the same in every run of a configuration** (one checksum each), so the spread is the machine's alone.
- **The clock's measured cost is noise around zero:** -1.4% to +0.3% over all positions in (a) and -4.2% to +2.0% in (b), negative where the untimed searches ran slower than the timed. The five clock reads an evaluation, by the read's measured time (20.2 to 64.3 ns across the runs), come to 0.05% to 0.22% of a pass's search time.
- **For scale only,** on a loaded machine: a pass's timed searches took 370 to 394 s in (a) and 497 to 587 s in (b), 149 to 157 microseconds an evaluation in (a) and 100 to 109 in (b).

### What else ran

The five busiest programs at each run's start, by `ps`, in percent of one core, by kind: the window server at 42 to 54% in every run; a game client at 24 to 38% in every run; a game shop's helper at 18 to 26% in ten runs; a browser's processes at 13 to 40% in every run; a JavaScript runtime at 26% and 28% in the first two; a shader compiler at 35% in `b-off-2`, the run that began at a load average of 13.7; and system services at 102% and 19% in `b-off-3` and at 73% in `b-on-3`. None is the session's but perhaps the runtime; the session ran nothing beside a run.

## 28. The generators' budgets at three settings on 1,097 t0database turn starts, and the finished search's misses under ten: figures for the budgets' sizing (2026-12-25)

G1c ruling 9 accepts the four budgets "for now" and leaves their sizing owed before G1c closes, "from deeper trees" (`docs/gates/G1c-rulings-2026-12-04.md`). The tenth delegate's decision of 8 December 2026 (its conditions 22 to 24; `docs/gates/G1c-mates.md`, "The eleven positions under other budgets") fixes the positions and the settings and has the rest of them measured "on the finished search", which the owner named on 24 December 2026 as the search with the eight pruning devices on (`docs/gates/G1c-rulings-2026-12-24.md`). **These are figures, and the entry proposes nothing:** a change of a budget, an option, the order or a default is a written proposal in a gate report, built only on the owner's ruling, and the budgets' values and the cure of each of NM16's two clauses are his. No file of the tree changed for the measurement and no pin moved. Every search is at depth 1 on one thread with no node limit and reads no clock but its two-hour stop. So the counts of a search that finished do not depend on the machine's load or its power; the counts of the three searches that the stop cut short do, and so do the sums that hold them ("The three searches not finished", "What the settings cost"). Depth 1 is the depth of NM16's first clause: what generators spend in the deeper trees of Fractal's own games is in entries 22 and 26, and this entry adds nothing to that.

- **Machine:** MacBook Air, Apple M4 (10 cores), 16 GB, fanless, macOS, the NEON path. **Not quiet** ("What else ran"). Its figures are not comparable with entries 1 to 19, which are the desktop's, and no byte is measured here: the sizing's bytes and time are the desktop's to confirm before G1c closes (the first delegate's condition 4).
- **The counts are Apple clang's alone.** No CI target runs these searches: the mates mode has no CI line (`G1c-mates.md`, ruling 6), and the program is not in the tree.
- **Power:** on mains power at the run's start and at its end. The run's script looks once a minute and stops its processes after five minutes off mains power: it logged no stop. Part 1's searches sum to 98,485 wall seconds against 97,777 processor seconds, and no search's wall time is more than 88.9 s over its processor time.
- **Build:** `sizing.cpp`, a scratch program outside the tree: the eleven positions' program of 8 December with its positions read from a file, no enumeration, a share of the positions a process, and a run that takes up where it stopped. Apple clang 15.0.0 with libc++, `-O2 -DNDEBUG -std=c++20`, the tree's warnings as errors, linked against the main tree's Release libraries (`fractal_mates`, `fractal_selfplay`, `fractal_core`, the rules engine).
- **Commit:** `ba424b0` on `phase-1c-search`, whose engine is that of `f9e17d5`, the commit that turns the eight devices on by default: nothing under `src/`, `include/` or `engine/` differs between `f9e17d5` and the branch's head `d7c19a7`.
- **The settings, written at 19:07:31 AEDT on 24 December 2026, before any search of this measurement was run.** They stand as they were written:

  > **The settings, written before any was run.** The search is `SearchOptions{}` on the tree with the eight pruning devices on by default (`ba424b0`, whose engine is `f9e17d5`'s), with the evaluator's cache at 16,384 (as the mates mode sets it) and the engine's net (bootstrap), one thread, depth 1, a cleared table, no node limit, and only `generator_nodes` and `generator_stored` set (every generator's budgets: there is no budget for the root alone). No setting holds more than 200,000 positions. Each search is made once, by a scratch program outside the tree (`sizing.cpp`, the eleven positions' program with its positions read from a file and no enumeration) that links the main tree's libraries (`fractal_mates`, `fractal_selfplay`, `fractal_core`, the rules engine).
  >
  > **Part 1, the rest of the sizing's positions** (the tenth delegate's condition 23). The 1,097 positions of set (a) that are one of the 503 with a mate in one known on either tree (the enumeration's witness or either search's confirmed claim, in the full runs of 9 December on `3fa4195` and of 21 December on `a11163c`), or one of every 25th position of set (a) from the first (615; 21 are both). Each at three settings, in this order: 100,000:100,000, then 3,000,000:100,000, then 3,000,000:200,000 (`generator_nodes`:`generator_stored`). The first is the defaults and is the session's addition, made before any run, as a check of the program and of the carried tree: the mates mode's full run on `a11163c` holds each position's claim and search nodes at these budgets, and this program must print the same at every one of the 1,097.
  >
  > **Part 2, the finished search's misses under every setting** (the session's addition, made before any run). The thirteen misses of the all-on search (t0db-0005 turn 30, t0db-0045 turn 32, t0db-0053 turn 41, t0db-0053 turn 42, t0db-0174 turn 34, t0db-0261 turn 29, t0db-0365 turn 22, t0db-0428 turn 28, t0db-0564 turn 49, t0db-0589 turn 40, t0db-0592 turn 67, t0db-0651 turn 31, t0db-0654 turn 44) and set (b)'s turn start 13850, each at the ten settings of the eleven positions' table: `generator_nodes` 100,000, 300,000, 1,000,000, 3,000,000 and 10,000,000, each with `generator_stored` 100,000 and with 200,000, the settings in this order.
  >
  > **For each search:** claim or none ("a mate in one, its turn mates": a proven win at distance 1 whose turn, replayed whole and submitted, the detector judges checkmate under the check's detector budget, 1,000,000 nodes and 200,000 positions; a claim whose turn does not replay or does not mate is written so; "no claim" otherwise); the turns the root's generator yielded and searched; what stopped the root (exhausted, nodes, positions held, memory); the place of the first mating turn among the root's children when one was met (the first child, counting from 1, whose search returned a proven `mated_at(1)`), else none; the generator nodes the root spent, and the generator nodes the whole search spent; the search's detector calls and nodes; the search's nodes, value, bound and turn; the process's processor seconds and wall seconds, for scale, with the load average at the search's start and end. A search whose processor time passes 7,200 s is stopped by the search's stop predicate and written "not finished".
  >
  > **How it is run.** On mains power, three processes at once, each taking the positions whose place in the list is its number modulo 3, part 1 and then part 2. A process that is stopped takes up at the first search not yet written, and a search that was cut short is made again whole. Seconds are for scale and are never compared: other programs run beside it. A position is "found" where a mate in one is known and the search claims it, "missed" where one is known and the search does not; where none is known a claim that mates makes one known.
  >
  > The figures propose nothing: a change of a budget, the order or a default is a written proposal on the owner's ruling.

- **Positions.** Set (a) is the mates check's count of record, the 15,371 turn starts of the start games, and set (b) every t0database turn start (`G1c-mates.md`, "The sets"). Part 1's 1,097 positions have 2 to 176 boards. Of the 503 with a mate in one known, the enumeration shows the mate at 475 and 28 are undecided positions where a search's own mate was confirmed; 335 have fewer than 50 boards, 159 have 50 to 99 and 9 have 100 to 199. Of the 615 at every 25th place, 513, 94 and 8; 594 of them have no mate in one known (578 with none, 16 undecided).
- **How it was run.** Three processes at once, with 366, 366 and 365 positions of part 1 and 5, 5 and 4 of part 2; each process made a part's first setting over its positions, then the next. The run was started at 01:32 on 25 December 2026 and stopped by the session at 01:34, for a timing the session owed, with 117 searches written; it was started again at 02:44 and ended at 16:18 the same day, every process with exit status 0. The 3,291 searches of part 1 took 97,777 processor seconds and the 140 of part 2 took 3,599. Each search of a part was made once to its end: a search in flight at the stop was made again whole, and 39 searches are in both parts.
- **Commands,** for each process I of 0, 1 and 2, from the repository's root; the program and its two lists of positions are kept in the session's scratch directory, outside git:

  ```
  sizing build/t0db positions.tsv part1-I.tsv I/3 100000:100000 3000000:100000 3000000:200000
  sizing build/t0db misses14.tsv part2-I.tsv I/3 100000:100000 100000:200000 300000:100000 300000:200000 1000000:100000 1000000:200000 3000000:100000 3000000:200000 10000000:100000 10000000:200000
  ```

- **The run's checks on itself.** At the defaults all 1,097 searches print the claim and the search nodes of the mates mode's full run of 21 December on the kept tree `a11163c` (`G1c-mates.md`, "The kept tree, all eight on"): 1,097 equal, none different. The 39 searches that both parts make (thirteen positions at three settings, in different processes) are equal in every count. 915 roots are exhausted at all three settings and 22 more at both of the larger: each root prints the same turns, the same generator nodes of its own and the same positions held at every setting that exhausts it (the searches below it have the budgets of the setting, and the whole search's counts differ between settings at three of the 915: t0db-0456 turn 29, t0db-0497 turn 39, t0db-0498 turn 40).
- **One run each, a departure from the first delegate's condition 5,** as in entry 25. The figures of a search that finished are counts, which the checks above find the same wherever a search was made twice; the seconds are single readings beside other programs, for scale only. No search that was stopped at two hours was made twice, and where it stopped is this run's alone. Medians and percentiles are nearest rank.
- **Words.** A position is found where a mate in one is known and the search claims one whose turn, replayed whole, the detector judges checkmate; missed where one is known and the search claims none; not finished where the search was stopped at 7,200 processor seconds. A root stops when its generator is exhausted (every legal turn yielded), at its node budget, or at its budget of positions held. No root was stopped by the memory ceiling, and no search claimed a mate whose turn does not replay or does not mate.

### What each setting finds of the 503

| Generator nodes / positions held | Found | Missed | Not finished | Of the 475 the enumeration shows: found, missed, not finished | Of the 28 undecided: found, missed |
| --- | ---: | ---: | ---: | --- | --- |
| 100,000 / 100,000 | 486 | 17 | 0 | 462, 13, 0 | 24, 4 |
| 3,000,000 / 100,000 | 496 | 6 | 1 | 469, 5, 1 | 27, 1 |
| 3,000,000 / 200,000 | 496 | 5 | 2 | 469, 4, 2 | 27, 1 |

- **Against the defaults,** 3,000,000 nodes with 100,000 held finds eleven more (t0db-0005 turn 30, t0db-0053 turn 41, t0db-0261 turn 29, t0db-0310 turn 46, t0db-0365 turn 22, t0db-0428 turn 28, t0db-0564 turn 49, t0db-0592 turn 67, t0db-0651 turn 31, t0db-0702 turn 42, t0db-0759 turn 47) and does not finish one the defaults find (t0db-0226 turn 33). With 200,000 held it finds those eleven and t0db-0045 turn 32, and does not finish two the defaults find (t0db-0226 turn 33 and t0db-0347 turn 34).
- **Where no mate in one is known,** no setting claims one: 594 positions, 1,782 searches.
- **Missed at all three settings:** t0db-0053 turn 42, t0db-0174 turn 34, t0db-0589 turn 40, t0db-0654 turn 44, t0db-0666 turn 39.

| Boards | Positions | 100,000 / 100,000: found, missed, not finished | 3,000,000 / 100,000: found, missed, not finished | 3,000,000 / 200,000: found, missed, not finished |
| --- | ---: | --- | --- | --- |
| <50 | 335 | 330, 5, 0 | 333, 1, 1 | 333, 0, 2 |
| 50-99 | 159 | 147, 12, 0 | 154, 5, 0 | 154, 5, 0 |
| 100-199 | 9 | 9, 0, 0 | 9, 0, 0 | 9, 0, 0 |
| 200+ | 0 | 0, 0, 0 | 0, 0, 0 | 0, 0, 0 |
| all | 503 | 486, 17, 0 | 496, 6, 1 | 496, 5, 2 |

### The seventeen with a mate known and no claim at the defaults

Each cell: the result, with the place of the first mating turn among the root's children where one was found; the turns the root yielded; what stopped the root ("held" is the positions held). The thirteen of class "missed" are NM16's thirteen of 475; the four undecided are the positions where the search with every switch off claimed a mate that was confirmed and the all-on search claims none.

| Position | Boards | Class on the all-on search | 100,000 / 100,000 | 3,000,000 / 100,000 | 3,000,000 / 200,000 |
| --- | ---: | --- | --- | --- | --- |
| t0db-0005 turn 30 | 50 | missed | missed; 17,006, nodes | found at 28,543; 100,001, held | found at 28,543; 200,006, held |
| t0db-0045 turn 32 | 49 | missed | missed; 15,796, nodes | missed; 100,001, held | found at 133,785; 135,485, exhausted |
| t0db-0053 turn 41 | 58 | missed | missed; 19,362, nodes | found at 87,453; 100,001, held | found at 87,453; 200,001, held |
| t0db-0053 turn 42 | 61 | missed | missed; 15,027, nodes | missed; 100,001, held | missed; 200,001, held |
| t0db-0174 turn 34 | 59 | missed | missed; 8,767, nodes | missed; 100,001, held | missed; 200,001, held |
| t0db-0261 turn 29 | 43 | missed | missed; 17,887, nodes | found at 98,612; 100,001, held | found at 98,612; 200,001, held |
| t0db-0310 turn 46 | 66 | undecided | missed; 22,904, nodes | found at 42,607; 100,022, held | found at 42,607; 200,002, held |
| t0db-0365 turn 22 | 27 | missed | missed; 14,760, nodes | found at 15,319; 100,002, held | found at 15,319; 154,654, exhausted |
| t0db-0428 turn 28 | 37 | missed | missed; 18,235, nodes | found at 74,709; 100,001, held | found at 74,709; 200,001, held |
| t0db-0564 turn 49 | 54 | missed | missed; 14,192, nodes | found at 52,189; 100,001, held | found at 52,189; 200,001, held |
| t0db-0589 turn 40 | 57 | missed | missed; 15,765, nodes | missed; 100,003, held | missed; 200,001, held |
| t0db-0592 turn 67 | 77 | missed | missed; 16,852, nodes | found at 19,547; 100,001, held | found at 19,547; 200,001, held |
| t0db-0651 turn 31 | 48 | missed | missed; 16,630, nodes | found at 83,836; 100,003, held | found at 83,836; 200,001, held |
| t0db-0654 turn 44 | 59 | missed | missed; 19,312, nodes | missed; 100,001, held | missed; 200,003, held |
| t0db-0666 turn 39 | 63 | undecided | missed; 17,757, nodes | missed; 100,002, held | missed; 200,018, held |
| t0db-0702 turn 42 | 53 | undecided | missed; 16,435, nodes | found at 19,957; 100,002, held | found at 19,957; 200,010, held |
| t0db-0759 turn 47 | 63 | undecided | missed; 17,802, nodes | found at 42,736; 100,001, held | found at 42,736; 200,001, held |

### The three searches not finished

Each is a position the defaults find. Each was stopped at two hours of processor time with a mating turn already met and the root still searching the turns after it, so it makes no claim and is counted neither found nor missed.

| Position | Boards | Generator nodes / positions held | Result | Root's turns yielded | Root's turns searched | Root stop | First mating child | All generators' nodes | Detector calls | Search nodes | Processor s |
| --- | ---: | --- | --- | ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| t0db-0226 turn 33 | 40 | 100,000 / 100,000 | found | 14,644 | 14,644 | nodes | 32 | 84,653,518 | 353 | 94,848 | 77.7 |
| t0db-0226 turn 33 | 40 | 3,000,000 / 100,000 | not finished | 75,500 | 75,499 | stopped at two hours | 32 | 9,444,578,686 | 2,534 | 617,472 | 7,304.5 |
| t0db-0226 turn 33 | 40 | 3,000,000 / 200,000 | not finished | 80,740 | 80,739 | stopped at two hours | 32 | 11,081,641,189 | 3,020 | 660,480 | 7,205.1 |
| t0db-0347 turn 34 | 49 | 100,000 / 100,000 | found | 17,838 | 17,838 | nodes | 9 | 52,385,186 | 164 | 155,688 | 86.7 |
| t0db-0347 turn 34 | 49 | 3,000,000 / 100,000 | found | 100,004 | 100,004 | positions held | 9 | 1,918,067,422 | 25 | 871,873 | 3,512.5 |
| t0db-0347 turn 34 | 49 | 3,000,000 / 200,000 | not finished | 154,077 | 154,076 | stopped at two hours | 9 | 5,469,163,503 | 715 | 1,372,160 | 7,252.0 |

### The place of the first mating turn among the root's children

Over the found of the 503. At every search that finished, in both parts, the root searched every turn its generator yielded, those after the mating turn as those before it.

| Generator nodes / positions held | Found | First | 2 to 10 | 11 to 100 | 101 to 1,000 | 1,001 to 10,000 | 10,001 to 100,000 | Over 100,000 | Median | Latest |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 100,000 / 100,000 | 486 | 62 | 123 | 176 | 71 | 43 | 11 | 0 | 20 | 17,242 |
| 3,000,000 / 100,000 | 496 | 62 | 123 | 175 | 71 | 43 | 22 | 0 | 22 | 98,612 |
| 3,000,000 / 200,000 | 496 | 62 | 122 | 175 | 71 | 43 | 22 | 1 | 23 | 133,785 |

The eleven positions that 3,000,000 nodes add to those the defaults find have their first mating turn at root child 15,319 to 98,612, and t0db-0045 turn 32 has it at 133,785.

### What stops the root

| Generator nodes / positions held | Positions | Exhausted | Node budget | Positions held | Not finished | Root's turns: median; most | Most turns of an exhausted root | Most generator nodes of an exhausted root |
| --- | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| 100,000 / 100,000, all 1,097 | 1,097 | 915 | 182 | 0 | 0 | 65; 22,904 | 13,223 | 77,093 |
| 3,000,000 / 100,000, all 1,097 | 1,097 | 937 | 0 | 159 | 1 | 65; 100,022 | 98,175 | 708,249 |
| 3,000,000 / 200,000, all 1,097 | 1,097 | 955 | 0 | 140 | 2 | 65; 200,020 | 198,710 | 1,684,175 |
| 100,000 / 100,000, the 503 | 503 | 344 | 159 | 0 | 0 | 2,608; 22,904 | 13,122 | 77,093 |
| 3,000,000 / 100,000, the 503 | 503 | 362 | 0 | 140 | 1 | 2,608; 100,022 | 98,175 | 708,249 |
| 3,000,000 / 200,000, the 503 | 503 | 377 | 0 | 124 | 2 | 2,608; 200,020 | 198,710 | 1,684,175 |
| 100,000 / 100,000, every 25th, 615 | 615 | 588 | 27 | 0 | 0 | 55; 20,127 | 13,223 | 64,069 |
| 3,000,000 / 100,000, every 25th, 615 | 615 | 592 | 0 | 23 | 0 | 55; 100,010 | 70,933 | 490,385 |
| 3,000,000 / 200,000, every 25th, 615 | 615 | 595 | 0 | 20 | 0 | 55; 200,004 | 139,056 | 888,830 |

- **At the defaults** the node budget stops 182 of the 1,097 roots (27 of the 615 at every 25th place), after 7,729 to 22,904 turns and 100,093 to 100,506 generator nodes, at 20 to 176 boards. None is stopped by its positions held.
- **At 3,000,000 nodes** no root is stopped by its node budget. Of those 182, with 100,000 held 22 are exhausted, 159 stop at the positions held (after 438,932 to 1,018,741 generator nodes) and 1 is not finished; with 200,000 held 40 are exhausted, 140 stop at the positions held (after 906,763 to 2,016,872 generator nodes) and 2 are not finished.
- **Every root the defaults exhaust** (915) is exhausted at the other two settings, with the same turns, the same generator nodes of its own and the same positions held.

| Boards, every 25th | Positions | 100,000 / 100,000: exhausted, nodes, held, not finished | 3,000,000 / 100,000: exhausted, nodes, held, not finished | 3,000,000 / 200,000: exhausted, nodes, held, not finished |
| --- | ---: | --- | --- | --- |
| <50 | 513 | 501, 12, 0, 0 | 502, 0, 11, 0 | 503, 0, 10, 0 |
| 50-99 | 94 | 82, 12, 0, 0 | 85, 0, 9, 0 | 87, 0, 7, 0 |
| 100-199 | 8 | 5, 3, 0, 0 | 5, 0, 3, 0 | 5, 0, 3, 0 |
| 200+ | 0 | 0, 0, 0, 0 | 0, 0, 0, 0 | 0, 0, 0, 0 |
| all | 615 | 588, 27, 0, 0 | 592, 0, 23, 0 | 595, 0, 20, 0 |

### What a root's generator spends when it is exhausted, every 25th position

From the run at 3,000,000 nodes and 200,000 held, which exhausts 595 of the 615 roots and stops 20 at the positions held. The count within 100,000 nodes is the count the defaults exhaust (588), and the count within 100,000 held is the count 3,000,000 nodes with 100,000 held exhaust (592). The widest exhausted root of the 615 yields 139,056 turns for 888,830 generator nodes.

| Root's generator nodes, at most | 100 | 1,000 | 10,000 | 30,000 | 100,000 | 300,000 | 1,000,000 | 3,000,000 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Roots exhausted, of 615 | 43 | 493 | 540 | 575 | 588 | 589 | 595 | 595 |

| Root's positions held, at most | 100 | 1,000 | 10,000 | 30,000 | 100,000 | 200,000 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Roots exhausted, of 615 | 484 | 522 | 585 | 590 | 592 | 595 |

### What the settings cost

Sums over each group's searches, the three not finished included as far as they ran: where those stopped depends on this machine's speed, so the rows of all 1,097 and of the 503 at the two larger settings are this run's alone. The one not finished at 3,000,000 nodes and 100,000 held is 9,444,578,686 of that setting's all-generators' nodes and 7,304 of its processor seconds; the two at 200,000 held are 16,550,804,692 and 14,457. Seconds are for scale only.

| Generator nodes / positions held | Positions | Root's generator nodes | All generators' nodes | Detector calls (searches with any) | Detector nodes | Search nodes | Processor s | Longest search, s |
| --- | ---: | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| 100,000 / 100,000, all 1,097 | 1,097 | 22,929,153 | 2,072,957,064 | 1,725 (34) | 30,819,879 | 15,077,025 | 2,340 | 128.1 |
| 3,000,000 / 100,000, all 1,097 | 1,097 | 107,526,686 | 33,836,361,154 | 3,571 (18) | 55,128,718 | 72,117,849 | 33,681 | 7,304.5 |
| 3,000,000 / 200,000, all 1,097 | 1,097 | 194,757,518 | 64,214,817,500 | 6,116 (20) | 129,357,267 | 131,904,913 | 61,756 | 7,252.0 |
| 100,000 / 100,000, the 503 | 503 | 19,227,247 | 1,961,748,993 | 1,672 (32) | 30,799,297 | 13,671,847 | 2,206 | 128.1 |
| 3,000,000 / 100,000, the 503 | 503 | 92,900,492 | 33,302,533,585 | 3,567 (17) | 55,125,388 | 66,809,769 | 32,898 | 7,304.5 |
| 3,000,000 / 200,000, the 503 | 503 | 169,946,373 | 63,219,444,861 | 6,112 (19) | 129,353,937 | 123,011,675 | 60,204 | 7,252.0 |
| 100,000 / 100,000, every 25th, 615 | 615 | 4,279,887 | 139,939,080 | 53 (2) | 20,582 | 1,741,257 | 170 | 24.9 |
| 3,000,000 / 100,000, every 25th, 615 | 615 | 17,140,894 | 669,022,579 | 4 (1) | 3,330 | 6,765,910 | 962 | 181.2 |
| 3,000,000 / 200,000, every 25th, 615 | 615 | 29,662,630 | 1,232,781,152 | 4 (1) | 3,330 | 11,649,854 | 2,017 | 358.8 |
| 100,000 / 100,000, every 25th with no mate known, 594 | 594 | 3,701,906 | 111,208,071 | 53 (2) | 20,582 | 1,405,178 | 135 | 24.9 |
| 3,000,000 / 100,000, every 25th with no mate known, 594 | 594 | 14,626,194 | 533,827,569 | 4 (1) | 3,330 | 5,308,080 | 784 | 181.2 |
| 3,000,000 / 200,000, every 25th with no mate known, 594 | 594 | 24,811,145 | 995,372,639 | 4 (1) | 3,330 | 8,893,238 | 1,552 | 358.8 |

| Generator nodes / positions held | Searches over 60 s | Over 600 s | Over 3,600 s | 90th percentile, s | 99th percentile, s |
| --- | ---: | ---: | ---: | ---: | ---: |
| 100,000 / 100,000 | 8 | 0 | 0 | 5.6 | 39.9 |
| 3,000,000 / 100,000 | 70 | 10 | 2 | 29.2 | 537.4 |
| 3,000,000 / 200,000 | 103 | 14 | 5 | 49.7 | 1,194.5 |

The dearest searches at each setting:

| Generator nodes / positions held | Position | Boards | Result | Root's turns | Root stop | All generators' nodes | Detector calls | Search nodes | Processor s |
| --- | --- | ---: | --- | ---: | --- | ---: | ---: | ---: | ---: |
| 100,000 / 100,000 | t0db-0476 turn 48 | 61 | found | 20,198 | nodes | 144,820,334 | 38 | 178,189 | 128.1 |
| 100,000 / 100,000 | t0db-0703 turn 50 | 66 | found | 20,691 | nodes | 107,322,891 | 23 | 62,935 | 127.4 |
| 100,000 / 100,000 | t0db-0347 turn 34 | 49 | found | 17,838 | nodes | 52,385,186 | 164 | 155,688 | 86.7 |
| 100,000 / 100,000 | t0db-0039 turn 25 | 34 | found | 18,646 | nodes | 67,397,017 | 432 | 90,869 | 80.5 |
| 3,000,000 / 100,000 | t0db-0226 turn 33 | 40 | not finished | 75,500 | stopped at two hours | 9,444,578,686 | 2,534 | 617,472 | 7,304.5 |
| 3,000,000 / 100,000 | t0db-0360 turn 40 | 47 | found | 100,004 | positions held | 1,424,327,804 | 449 | 734,812 | 3,640.4 |
| 3,000,000 / 100,000 | t0db-0347 turn 34 | 49 | found | 100,004 | positions held | 1,918,067,422 | 25 | 871,873 | 3,512.5 |
| 3,000,000 / 100,000 | t0db-0703 turn 50 | 66 | found | 100,004 | positions held | 3,222,927,876 | 19 | 223,998 | 2,057.3 |
| 3,000,000 / 200,000 | t0db-0347 turn 34 | 49 | not finished | 154,077 | stopped at two hours | 5,469,163,503 | 715 | 1,372,160 | 7,252.0 |
| 3,000,000 / 200,000 | t0db-0226 turn 33 | 40 | not finished | 80,740 | stopped at two hours | 11,081,641,189 | 3,020 | 660,480 | 7,205.1 |
| 3,000,000 / 200,000 | t0db-0666 turn 39 | 63 | missed | 200,018 | positions held | 6,924,623,924 | 658 | 1,478,484 | 5,746.7 |
| 3,000,000 / 200,000 | t0db-0360 turn 40 | 47 | found | 200,001 | positions held | 1,614,221,324 | 489 | 1,484,689 | 4,697.9 |

### The fourteen under ten settings

Part 2: the all-on search's thirteen misses of set (a) and set (b)'s turn start 13850. Eleven of the fourteen are the positions of 8 December's table, made then on the search with every switch off (`G1c-mates.md`, "The eleven positions under other budgets"); its count is the last column.

| Generator nodes / positions held | Found | Missed | Root stops (exhausted, nodes, positions held) | All generators' nodes | Processor s | Found of the eleven of 8 December | Found of them then, every switch off |
| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| 100,000 / 100,000 | 0 | 14 | 0, 14, 0 | 44,284,050 | 66 | 0 | 0 |
| 100,000 / 200,000 | 0 | 14 | 0, 14, 0 | 44,284,050 | 67 | 0 | 0 |
| 300,000 / 100,000 | 3 | 11 | 0, 14, 0 | 115,968,253 | 165 | 1 | 3 |
| 300,000 / 200,000 | 3 | 11 | 0, 14, 0 | 115,968,253 | 162 | 1 | 3 |
| 1,000,000 / 100,000 | 8 | 6 | 0, 1, 13 | 287,836,120 | 393 | 5 | 5 |
| 1,000,000 / 200,000 | 10 | 4 | 1, 13, 0 | 416,070,395 | 591 | 7 | 7 |
| 3,000,000 / 100,000 | 8 | 6 | 0, 0, 14 | 296,939,752 | 404 | 5 | 5 |
| 3,000,000 / 200,000 | 10 | 4 | 2, 0, 12 | 496,621,961 | 674 | 7 | 7 |
| 10,000,000 / 100,000 | 8 | 6 | 0, 0, 14 | 296,939,752 | 402 | 5 | 5 |
| 10,000,000 / 200,000 | 10 | 4 | 2, 0, 12 | 496,621,961 | 675 | 7 | 7 |

Each cell: the result, with the place of the first mating turn among the root's children where one was found; the turns the root yielded; what stopped the root.

| Position | Boards | 100,000 / 100,000 | 100,000 / 200,000 | 300,000 / 100,000 | 300,000 / 200,000 | 1,000,000 / 100,000 | 1,000,000 / 200,000 | 3,000,000 / 100,000 | 3,000,000 / 200,000 | 10,000,000 / 100,000 | 10,000,000 / 200,000 |
| --- | ---: | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| t0db-0005 turn 30 | 50 | missed; 17,006, nodes | missed; 17,006, nodes | found at 28,543; 46,000, nodes | found at 28,543; 46,000, nodes | found at 28,543; 100,001, held | found at 28,543; 164,465, nodes | found at 28,543; 100,001, held | found at 28,543; 200,006, held | found at 28,543; 100,001, held | found at 28,543; 200,006, held |
| t0db-0045 turn 32 | 49 | missed; 15,796, nodes | missed; 15,796, nodes | missed; 43,416, nodes | missed; 43,416, nodes | missed; 100,001, held | found at 133,785; 135,485, exhausted | missed; 100,001, held | found at 133,785; 135,485, exhausted | missed; 100,001, held | found at 133,785; 135,485, exhausted |
| t0db-0053 turn 41 | 58 | missed; 19,362, nodes | missed; 19,362, nodes | missed; 57,065, nodes | missed; 57,065, nodes | found at 87,453; 100,001, held | found at 87,453; 186,110, nodes | found at 87,453; 100,001, held | found at 87,453; 200,001, held | found at 87,453; 100,001, held | found at 87,453; 200,001, held |
| t0db-0053 turn 42 | 61 | missed; 15,027, nodes | missed; 15,027, nodes | missed; 42,287, nodes | missed; 42,287, nodes | missed; 100,001, held | missed; 149,693, nodes | missed; 100,001, held | missed; 200,001, held | missed; 100,001, held | missed; 200,001, held |
| t0db-0174 turn 34 | 59 | missed; 8,767, nodes | missed; 8,767, nodes | missed; 27,598, nodes | missed; 27,598, nodes | missed; 98,273, nodes | missed; 98,273, nodes | missed; 100,001, held | missed; 200,001, held | missed; 100,001, held | missed; 200,001, held |
| t0db-0261 turn 29 | 43 | missed; 17,887, nodes | missed; 17,887, nodes | missed; 53,700, nodes | missed; 53,700, nodes | found at 98,612; 100,001, held | found at 98,612; 182,831, nodes | found at 98,612; 100,001, held | found at 98,612; 200,001, held | found at 98,612; 100,001, held | found at 98,612; 200,001, held |
| t0db-0365 turn 22 | 27 | missed; 14,760, nodes | missed; 14,760, nodes | found at 15,319; 49,379, nodes | found at 15,319; 49,379, nodes | found at 15,319; 100,002, held | found at 15,319; 152,336, nodes | found at 15,319; 100,002, held | found at 15,319; 154,654, exhausted | found at 15,319; 100,002, held | found at 15,319; 154,654, exhausted |
| t0db-0428 turn 28 | 37 | missed; 18,235, nodes | missed; 18,235, nodes | missed; 58,414, nodes | missed; 58,414, nodes | found at 74,709; 100,001, held | found at 74,709; 196,941, nodes | found at 74,709; 100,001, held | found at 74,709; 200,001, held | found at 74,709; 100,001, held | found at 74,709; 200,001, held |
| t0db-0564 turn 49 | 54 | missed; 14,192, nodes | missed; 14,192, nodes | missed; 43,099, nodes | missed; 43,099, nodes | found at 52,189; 100,001, held | found at 52,189; 143,831, nodes | found at 52,189; 100,001, held | found at 52,189; 200,001, held | found at 52,189; 100,001, held | found at 52,189; 200,001, held |
| t0db-0589 turn 40 | 57 | missed; 15,765, nodes | missed; 15,765, nodes | missed; 46,031, nodes | missed; 46,031, nodes | missed; 100,003, held | missed; 172,693, nodes | missed; 100,003, held | missed; 200,001, held | missed; 100,003, held | missed; 200,001, held |
| t0db-0592 turn 67 | 77 | missed; 16,852, nodes | missed; 16,852, nodes | found at 19,547; 56,538, nodes | found at 19,547; 56,538, nodes | found at 19,547; 100,001, held | found at 19,547; 174,863, nodes | found at 19,547; 100,001, held | found at 19,547; 200,001, held | found at 19,547; 100,001, held | found at 19,547; 200,001, held |
| t0db-0651 turn 31 | 48 | missed; 16,630, nodes | missed; 16,630, nodes | missed; 49,783, nodes | missed; 49,783, nodes | found at 83,836; 100,003, held | found at 83,836; 168,259, nodes | found at 83,836; 100,003, held | found at 83,836; 200,001, held | found at 83,836; 100,003, held | found at 83,836; 200,001, held |
| t0db-0654 turn 44 | 59 | missed; 19,312, nodes | missed; 19,312, nodes | missed; 53,042, nodes | missed; 53,042, nodes | missed; 100,001, held | missed; 172,160, nodes | missed; 100,001, held | missed; 200,003, held | missed; 100,001, held | missed; 200,003, held |
| set (b) 13850 | 58 | missed; 18,069, nodes | missed; 18,069, nodes | missed; 54,840, nodes | missed; 54,840, nodes | missed; 100,001, held | found at 112,139; 176,801, nodes | missed; 100,001, held | found at 112,139; 200,001, held | missed; 100,001, held | found at 112,139; 200,001, held |

- **None is found at 100,000 nodes,** and holding 200,000 positions changes no count while the node budget binds: at 100,000 and at 300,000 nodes the two rows are equal in every count.
- **At 300,000 nodes** three are found (t0db-0005 turn 30, t0db-0365 turn 22, t0db-0592 turn 67). **At 1,000,000 nodes** eight are found with 100,000 held (t0db-0005 turn 30, t0db-0053 turn 41, t0db-0261 turn 29, t0db-0365 turn 22, t0db-0428 turn 28, t0db-0564 turn 49, t0db-0592 turn 67, t0db-0651 turn 31) and ten with 200,000 held (those, t0db-0045 turn 32 and set (b) 13850).
- **3,000,000 and 10,000,000 nodes find what 1,000,000 finds** at the same positions held, and 10,000,000 is equal to 3,000,000 in every count.
- **Four are found under no setting:** t0db-0053 turn 42, t0db-0174 turn 34, t0db-0589 turn 40, t0db-0654 turn 44. They are the four that 8 December's table finds under none.
- **Beside 8 December's table,** on the eleven positions both hold: the same counts found from 1,000,000 nodes up, and one found at 300,000 nodes where the search with every switch off found three. t0db-0261 turn 29 and t0db-0651 turn 31 were found then at 300,000 nodes with the first mating turn at root child 42,109 and 41,144; here it is at 98,612 and 83,836, and they are found from 1,000,000 nodes. The two searches are different searches: the comparison is of counts, and no cause is read from it.

### What the figures show, and nothing more

- **Of the 503,** the defaults find 486, 3,000,000 nodes find 496 with either number of positions held, and the misses fall from 17 to 6 and 5. Of the 475 the enumeration shows, NM16's count, the misses are 13 at the defaults, 5 with one not finished at 3,000,000 nodes and 100,000 held, and 4 with two not finished at 200,000 held.
- **Two positions the defaults find are not finished at a larger setting.** The defaults find each in under 90 s; at a larger setting the search is stopped at two hours, with its first mating turn among the root's first 32 children and the root still searching the turns after it.
- **Five of the 503 are missed at all three settings,** and four of those five under all ten of part 2, 10,000,000 nodes included. At 3,000,000 nodes the five roots yield 100,001 to 100,003 turns with 100,000 held and 200,001 to 200,018 with 200,000 held, every one searched, and no child's search returns a proven mate.
- **The node budget alone stops roots at the defaults** (182 of 1,097; 27 of every 25th position). At 3,000,000 nodes the positions held stop them instead, and the node budget stops none.
- **Most roots are small.** Of every 25th position, 493 of 615 roots are exhausted within 1,000 generator nodes and 588 within 100,000; 20 are not exhausted at 3,000,000 nodes and 200,000 held.
- **The cost is in the roots the defaults stop.** Those 182 roots take 93.7%, 99.4% and 99.7% of the processor seconds of all 1,097 at the three settings. All generators' nodes over every 25th position grow 4.8 and 8.8 times from the defaults to the two larger settings; over the 503 they grow 17.0 and 32.2 times, the searches not finished counted as far as they ran; the processor seconds over all 1,097 grow from 2,340 to 33,681 and 61,756. The 90th percentile of a search's seconds stays under a minute at every setting.
- **Nothing here is a proposal.** The values of the four budgets and the cure of each of NM16's two clauses are the owner's (ruling 7 of `G1c-mates.md`, whose alternatives stand as they were written; `docs/gates/G1c-step10.md`).

### What else ran

The load average at the searches' starts and ends was 2.1 to 12.4 across part 1 and 1.9 to 7.2 across part 2, with the measurement's own three processes in it. The owner's programs ran throughout, and no list of them was taken inside the run. Four minutes after its end the busiest, by `ps`, in percent of one core and by kind, were a game client at 15%, a system location service at 12%, a game's editor at 7%, the sound service at 5% and the window server at 4%, beside the session's three self-play processes (NM16's 1,000 games, which began when this run ended). During the run the session read CI's logs, edited reports, ran the documents check and tried the games' runner against a stand-in program for some seconds; it built nothing and ran no test or search beside it. CI's four runs of `d7c19a7`, two of `ci` and two of `selfplay-slice`, ran on GitHub's machines from 02:45 to 03:49.

## 29. How NM16's 1,000 self-play games end on the search with the eight pruning devices on (2026-12-25 and 2026-12-26)

NM16 asks that 1,000 self-play games end in a verdict or at the cap with no illegal turn. Ruling 17 of `docs/gates/G1c-selfplay.md`, a delegate's for the owner to confirm or reverse, has them played once the search is finished and the budgets are sized, in ranges of at most 25 games joined by `--combine`. The owner named the search with the eight pruning devices on as the finished one on 24 December 2026 (`docs/gates/G1c-rulings-2026-12-24.md`), and the sizing's measurement (entry 28) had ended before the first game was played. "Once the budgets are sized" is read here as "once the sizing is measured": the games are played on the budgets as they are, a reading of the session's that is his to reverse. **This is the laptop's run. Ruling 17 has the run stand when the desktop has repeated the command, and that is owed.** Every game is `go nodes N` on one thread and reads no clock, so no figure but the seconds depends on the machine's load or its power. **These are figures, and the entry proposes nothing:** the cure of NM16's clause, by the generator's budgets or by the clause's words, is the owner's (`G1c-selfplay.md`, ruling 2).

- **Machine:** MacBook Air, Apple M4 (10 cores), 16 GB, fanless, macOS, the NEON path. **Not quiet** ("What else ran"). **The counts are Apple clang's alone:** CI's four targets play the slice's forty games, not the 1,000.
- **Power:** on mains power until about 17:22 on 25 December, when the laptop was unplugged. The runner looks every half minute and pauses its processes after five minutes off mains power: it paused them at 17:26:58, with eight ranges whole and eight in flight. At 17:53:53, on the owner's word that day ("let the games run on battery power"), the runner was started again to play on battery power while the charge is above 10%, and the paused processes went on: a pause of 1,615 s. From then it pauses them at its second look in a row that finds the charge at that floor or under and the laptop off mains power, and its log's words for such a pause are still "off mains power for five minutes". It paused them once more, from 19:58:57 to 20:18:59, for 1,202 s in all. That pause began when the charge had reached the floor and ended when the laptop was on mains power again, where it stayed to the run's end. The power watch's own log, each change of the state it wrote for the runner ("AC" lets the games play) with its reason: 17:53 AC (battery 84%); 19:58 BATT (battery 10% at or under 10%); 20:18 AC (mains). A pause changes no game and no checksum: the tool reads no clock.
- **The tool:** `build/engine/fractal-selfplay` as built on 24 December from `f9e17d5`, the commit that turns the eight devices on by default (Apple clang 15.0.0 with libc++, Release, warnings as errors; SHA-256 `17d78862faf0c87b6c150c08ed7c3084aba6eaf4014d0a49d86680635c37b82f`). No source of the tool, the engine or the rules differs between `f9e17d5` and `d7c19a7`. The runner played a copy of that file kept beside its settings, so that no later build could change the tool between two ranges.
- **Commit:** `d7c19a7` on `phase-1c-search`, the commit for which the workflow `selfplay-slice` printed the slice's pin on all four targets (runs 51617751509 and 51617761972).
- **Settings, written at 10:51:12 on 25 December 2026 (Sydney time), before any game was played:** the tool's defaults, which are the slice pin's settings (seed 20261205; 300 nodes a turn for games 0 to 15 and N = 300 x (85 + r) / 100 for the rest; the cap of 200 turns or 400 boards; 4 root detector retries; the generator's and the detector's budgets at 100,000 nodes and 100,000 positions; the bootstrap net; one thread; 64 MiB of table; no clock), `--records build/t0db`, and `--no-recheck`, as the slice's check and the reading of entry 25 ran. Forty ranges of 25 consecutive games, one process a range. A process was to be stopped only when one game had taken more than six hours of the process's own processor time, the game then played alone for up to 24 hours and never replaced.
- **Three changes after the run began, each written beside the settings with its time, and none able to change a game or a checksum.** At 16:33:57, with two ranges written: each undecided game is played alone with the recheck on after the run, as the reading's were (below). At 16:47:46, on the owner's word that day: nine processes at once in place of three. At 17:53, on his word again: on battery power, to a floor of 10% of charge ("Power"). The runner was stopped and started again for each of the last two, and the processes then playing or paused were left to go on.
- **Commands,** from the repository's root:

  ```
  fractal-selfplay --games A..B --records build/t0db --no-recheck --commit d7c19a7 --machine "MacBook Air, Apple M4, Apple clang 15.0.0, Release"     (each of the forty ranges)
  fractal-selfplay --combine 0..24.txt 25..49.txt ... 975..999.txt                                                                              (the forty files, in order)
  fractal-selfplay --games G..G --records build/t0db --commit d7c19a7 --machine "..."                                                           (each undecided game alone, the recheck on)
  ```

- **When:** 25 December 2026, from 16:18, when the sizing's last search had ended, to 00:08 on 26 December (Sydney time): three processes at once until 16:47, nine from then, and none from 17:26:58 to 17:53:53 and from 19:58:57 to 20:18:59, the runner's two pauses.
- **One run each, a departure from the first delegate's condition 5.** The games are counts, and a second run of a range prints the same lines: the 251 games that the reading of 20 December played on the kept tree print the same lines here (below). Seconds are single runs, for scale only.
- **The run's checks on itself.** 20 of the forty processes ended with status 0 and 11 with status 1, the tool's status for a range that holds an undecided end; the runner did not see the status of 9 (50..74, 125..149, 150..174, 175..199, 250..274, 275..299, 325..349, 350..374 and 375..399), whose processes were playing when it was started again, and each of those files is whole. Each of the forty files ends "complete 25 games", and together they hold games 0 to 999, each once. `--combine` took the forty and exited 1, its status for a whole run that holds an undecided end. No game reached the six-hour limit, so none was played alone and none is not ended; no process ended with an error. The session's own count of the 1,000 game lines equals the tool's first table and its `nm16:` line, and every range printed the same settings but for the line of the record games, which the tool loads only for a range that holds a game started from one: the thirty-two ranges of games 0 to 799 print `records none`, and the eight ranges of games 800 to 999 each print `records 464 record games, FNV-1a 64 11879391892468625045 of their numbers`.

### The run's closing lines

```
checksum 14011802319388813988 over 1000 games (0 to 999)
slice checksum 3231556643579234487 over 40 games (every 25th)
nm16: 1000 of 1000 games: 681 verdicts, 301 at the cap, 18 undecided, 0 faults: the whole run; NOT MET
undecided: game 12 (game 12 nodes 300 | source set-up Misc - Timeline Battleground)
undecided: game 46 (game 46 nodes 258 | source set-up Misc - Timeline Strategos)
undecided: game 52 (game 52 nodes 333 | source set-up Standard - Defended Pawn)
undecided: game 130 (game 130 nodes 339 | source set-up Standard - Two Timelines)
undecided: game 131 (game 131 nodes 300 | source set-up Standard - Half Reflected)
undecided: game 284 (game 284 nodes 294 | source set-up Misc - Timeline Battleground)
undecided: game 340 (game 340 nodes 291 | source set-up Standard - Defended Pawn)
undecided: game 384 (game 384 nodes 300 | source set-up Standard)
undecided: game 536 (game 536 nodes 333 | source set-up Small)
undecided: game 584 (game 584 nodes 294 | source set-up Small)
undecided: game 600 (game 600 nodes 333 | source set-up Small)
undecided: game 632 (game 632 nodes 309 | source set-up Small)
undecided: game 771 (game 771 nodes 345 | source set-up Standard - Half Reflected)
undecided: game 815 (game 815 nodes 327 | source t0db-0195 turn 24)
undecided: game 820 (game 820 nodes 327 | source t0db-0684 turn 20)
undecided: game 890 (game 890 nodes 255 | source t0db-0671 turn 24)
undecided: game 920 (game 920 nodes 291 | source t0db-0080 turn 12)
undecided: game 972 (game 972 nodes 345 | source t0db-0678 turn 10)
```

**The slice checksum is the pin's** (`tools/inventory/selfplay-slice.txt`: 3231556643579234487), and the slice's forty games, those with g mod 25 = 0, end as the pin holds them: 29 verdicts, 10 at the cap and 1 undecided, game 600. It is the first of ruling 17's three conditions for the run to stand. The second was met on 25 December, when `selfplay-slice` printed that pin on all four targets for `d7c19a7`. The third, the desktop's repeat, is owed.

### The ends

| Games | Mate | Stalemate | Board cap | Turn cap | Undecided | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 to 15 (set-up starts, 300 nodes) | 8 | 1 | 3 | 3 | 1 | 16 |
| 16 to 799 (set-ups with an opening) | 490 | 74 | 176 | 32 | 12 | 784 |
| 800 to 999 (t0database starts) | 107 | 1 | 83 | 4 | 5 | 200 |
| **All** | **605** | **76** | **262** | **39** | **18** | 1,000 |

**681 of the 1,000 games end in a verdict, 301 at the cap and 18 undecided. No game had a fault:** the tool's count is 0. A fault is its word for an illegal turn, a verdict that the detector's cross-check contradicts, a game with no turn from any cause but the root's detector stopped by its budget, or a search that ends in the middle of a turn or fails (`G1c-selfplay.md`, "The cap, the ends and the faults"). An undecided end is a game in which the engine found no turn and proved none absent (ruling 2 of that report). **So NM16's self-play clause is not met by this search: 18 of 1,000.**

### The undecided games

| Game | Start | N | Opening | Engine turns | T | Boards | Timelines | Roots asked, again | Seconds | Alone, with the recheck on (the detector under 102,400,000 nodes) |
| ---: | --- | ---: | --- | ---: | ---: | ---: | ---: | --- | ---: | --- |
| 12 | set-up Misc - Timeline Battleground | 300 | 0/0 | 20 | 20 | 339 | 56 | 6, 1 | 450.8 | stopped too, by its budget (the reading's answer, on the kept tree) |
| 46 | set-up Misc - Timeline Strategos | 258 | 6/6 | 10 | 16 | 80 | 20 | 1, 1 | 13.6 | a turn exists (the reading's answer, on the kept tree) |
| 52 | set-up Standard - Defended Pawn | 333 | 4/4 | 26 | 30 | 397 | 83 | 4, 1 | 2,991.7 | not finished in two hours (the reading's answer, on the kept tree) |
| 130 | set-up Standard - Two Timelines | 339 | 8/8 | 41 | 49 | 392 | 72 | 3, 1 | 16,073.3 | not finished in two hours (in the first queue, and again in the second) |
| 131 | set-up Standard - Half Reflected | 300 | 6/6 | 19 | 25 | 324 | 76 | 4, 1 | 4,387.9 | not finished in two hours (in the first queue, and again in the second) |
| 284 | set-up Misc - Timeline Battleground | 294 | 4/4 | 8 | 12 | 289 | 64 | 3, 1 | 5,341.6 | stopped too, by its budget |
| 340 | set-up Standard - Defended Pawn | 291 | 3/3 | 25 | 28 | 246 | 68 | 2, 1 | 369.0 | a turn exists |
| 384 | set-up Standard | 300 | 6/6 | 24 | 30 | 373 | 87 | 4, 1 | 1,569.4 | stopped too, by its budget |
| 536 | set-up Small | 333 | 1/1 | 16 | 17 | 294 | 106 | 1, 1 | 1,131.9 | not finished in two hours (the reading's answer, on the kept tree) |
| 584 | set-up Small | 294 | 2/2 | 22 | 24 | 234 | 62 | 1, 1 | 1,318.1 | stopped too, by its budget (the reading's answer, on the kept tree) |
| 600 | set-up Small | 333 | 1/1 | 34 | 35 | 287 | 71 | 2, 1 | 25.9 | stopped too, by its budget (the reading's answer, on the kept tree) |
| 632 | set-up Small | 309 | 1/1 | 16 | 17 | 294 | 106 | 1, 1 | 1,075.5 | not finished in two hours (in the first queue, and again in the second) |
| 771 | set-up Standard - Half Reflected | 345 | 8/8 | 21 | 29 | 173 | 43 | 2, 1 | 638.0 | stopped too, by its budget |
| 815 | t0db-0195 turn 24 | 327 | 0/0 | 21 | 45 | 300 | 61 | 4, 1 | 325.4 | stopped too, by its budget (the reading's answer, on the kept tree) |
| 820 | t0db-0684 turn 20 | 327 | 0/0 | 11 | 31 | 275 | 63 | 2, 1 | 417.7 | not finished in two hours (the reading's answer, on the kept tree) |
| 890 | t0db-0671 turn 24 | 255 | 0/0 | 4 | 28 | 54 | 14 | 1, 1 | 291.2 | a turn exists |
| 920 | t0db-0080 turn 12 | 291 | 0/0 | 15 | 27 | 179 | 51 | 1, 1 | 390.5 | stopped too, by its budget (in the second queue; not finished in two hours in the first) |
| 972 | t0db-0678 turn 10 | 345 | 0/0 | 22 | 32 | 298 | 34 | 7, 1 | 362.9 | stopped too, by its budget |

By start: 1 from a set-up's own start (games 0 to 15), 12 from a set-up after an opening (16 to 799) and 5 from a t0database position (800 to 999). At its last position each has between 54 and 397 boards on 14 to 106 timelines, after 4 to 41 engine turns. Every one is under the cap of 400 boards.

**The rechecks.** Ruling 2 has an undecided game's last position "put once more to the detector under 102,400,000 nodes and the answer recorded". The ranges ran with `--no-recheck`, so each undecided game is played alone afterwards with the recheck on, and stopped and named "not finished" at two hours of its process's processor time, the reading's limit. The 8 games that the reading rechecked on the kept tree (12, 46, 52, 536, 584, 600, 815 and 820) print the same lines here, and are not rechecked again: the reading's answers are given, and are the reading's. The 10 others were played alone by a copy of the reading's queue script, in a first queue from 00:11:39 to 02:35:55 on 26 December 2026, on mains power. 6 ended: the detector answered "a turn exists" for 2 (340 and 890) and was "stopped too, by its budget" for 4 (284, 384, 771 and 972). Each of them printed its range's line of the game but for the seconds and the recheck's words. 4 were stopped at two hours of processor time (130, 131, 632 and 920). The tool prints nothing of a game before its end, so a stopped game has no line.

**The first queue was started with nine places, which was a mistake of the session's.** The settings' part on the rechecks, written at 16:33:57 on 25 December, says three at once, and the session's script started nine: by the queue's log nine processes played until 00:34:43, eight until 00:42:14, seven until 00:48:45, six until 00:53:16, five until 02:10:23 and four to the end. An answer of the detector's is given under its budget of nodes and the tool reads no clock, so the 6 answers above do not depend on the count of processes. The limit can: it is counted in a process's own processor time, and the laptop has four fast cores and six slow ones, so the same two hours can do less work when more processes play at once. So the 4 stopped games were played again in a second queue, by the same script with three places, under the same limit, on mains power. That was written beside the settings at 02:40:14 on 26 December, the second in which the queue was started: the note was written first, which only the note itself says. The second queue ran from 02:40:14 to 05:58:51; three processes played until 04:43:19 and one to the end. 1 ended, where the detector was "stopped too, by its budget" for 1 (920), and 3 were stopped at two hours again (130, 131 and 632). Each that ended printed its range's line of the game but for the seconds and the recheck's words. Game 920's line in the second queue gives 4,514 s by the clock for its play and its recheck together, and by the log no other game of the queue was being played beside it, from 04:43:19 to its end; the first queue had stopped it at 7,203 s of processor time. For this game, then, the first queue's two hours of processor time did less work than 4,514 s by the clock did in the second.

**What "not finished in two hours" says.** The two hours are a process's own processor time, and they hold the game's own play as well as the recheck. The tool shows nothing of a game before its end, so no file records how long the detector had. The reading's three (52, 536 and 820) were stopped by the same rule on the kept tree (entry 25, which reckons that game 52's recheck had about twenty minutes). For this run's, the table's seconds are each game's own play by the clock in its range, among up to nine processes; the limit is in processor time, which no file gives for a range, so the two are set side by side for want of better. By them the play of games 131 and 632 (4,388 s and 1,075 s) is inside the limit, so the detector was probably asked there and did not end in what was left of the two hours. Game 130's play took 16,073 s by the clock, 2,817 s of them in the runner's pauses and 13,256 s without them, more than the limit's 7,200 s: its last position may never have been reached in either queue. The limit was fixed before any of these games was played and is not lengthened here. To play them alone with no limit is the owner's to ask for.

### Beside the reading of 20 December (entry 25)

The reading's all-on arm played 251 of these games (0 to 99, 500 to 625 and 800 to 824) on the kept tree `a11163c`, whose search is this one. **All 251 print the same line here in every field but the seconds:** the same ends, engine turns, T, boards, timelines, depth and roots asked. Its 8 undecided games (12, 46, 52, 536, 584, 600, 815 and 820) are the run's undecided games among those 251.

| Games | Mate | Stalemate | Board cap | Turn cap | Undecided | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| The reading's 251, on the kept tree (entry 25) | 154 | 18 | 59 | 12 | 8 | 251 |
| The same 251, in this run | 154 | 18 | 59 | 12 | 8 | 251 |
| The other 749, played here for the first time | 451 | 58 | 203 | 27 | 10 | 749 |

The reading's rate, 8 in 251, gave about 32 undecided ends in 1,000 (entry 25's arithmetic). The run has 18: 8 in the reading's 251 and 10 in the other 749.

### By set-up (the tool's first table)

The tool's own table, with its three columns of refused starts joined into one (at the cap, mated, stalemated: a start that is refused is drawn again, `tools/bench/selfplay.cpp`).

| Group | Games | Mate | Stalemate | Turn cap | Board cap | Undecided | Fault | Starts refused | Distinct games |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard | 50 | 19 | 0 | 0 | 30 | 1 | 0 | 0 | 48 |
| Standard - Turn Zero | 50 | 19 | 0 | 1 | 30 | 0 | 0 | 0 | 50 |
| Standard - Two Timelines | 50 | 9 | 0 | 0 | 40 | 1 | 0 | 0 | 49 |
| Standard - Half Reflected | 50 | 13 | 0 | 4 | 31 | 2 | 0 | 0 | 50 |
| Standard - Defended Pawn | 50 | 23 | 0 | 2 | 23 | 2 | 0 | 0 | 50 |
| Standard - Reversed Royalty | 50 | 31 | 0 | 4 | 15 | 0 | 0 | 0 | 50 |
| Very Small - Open | 50 | 50 | 0 | 0 | 0 | 0 | 0 | 4 | 47 |
| Very Small | 50 | 49 | 0 | 1 | 0 | 0 | 0 | 6 | 48 |
| Small | 50 | 41 | 0 | 0 | 5 | 4 | 0 | 0 | 49 |
| Focused - Just Kings | 50 | 20 | 10 | 20 | 0 | 0 | 0 | 9 | 33 |
| Focused - Just Pawns | 50 | 42 | 6 | 2 | 0 | 0 | 0 | 0 | 50 |
| Focused - Just Brawns | 50 | 48 | 1 | 1 | 0 | 0 | 0 | 3 | 47 |
| Misc - Timeline Battleground | 50 | 43 | 0 | 0 | 5 | 2 | 0 | 2 | 50 |
| Misc - Timeline Tactician | 50 | 40 | 10 | 0 | 0 | 0 | 0 | 5 | 49 |
| Misc - Timeline Strategos | 50 | 28 | 21 | 0 | 0 | 1 | 0 | 6 | 46 |
| Misc - Timeline Formations | 50 | 23 | 27 | 0 | 0 | 0 | 0 | 9 | 49 |
| t0database starts | 200 | 107 | 1 | 4 | 83 | 5 | 0 | 0 | 200 |
| source: set-up start | 16 | 8 | 1 | 3 | 3 | 1 | 0 | 0 | 16 |
| source: set-up and opening | 784 | 490 | 74 | 32 | 176 | 12 | 0 | 44 | 749 |
| source: t0database | 200 | 107 | 1 | 4 | 83 | 5 | 0 | 0 | 200 |
| **All** | 1,000 | 605 | 76 | 39 | 262 | 18 | 0 | 44 | 965 |

**The turn cap.** 39 games run to the cap of 200 turns: Focused - Just Kings 20 of 50; Standard - Half Reflected 4 of 50; Standard - Reversed Royalty 4 of 50; t0database starts 4 of 200; Standard - Defended Pawn 2 of 50; Focused - Just Pawns 2 of 50; Standard - Turn Zero 1 of 50; Very Small 1 of 50; Focused - Just Brawns 1 of 50. Entry 25 found the same of the reading's games, 12 of 251 against 1 with every switch off, and it is reported there to the owner; it is no fault and no failure of NM16's clause, and nothing was tuned.

**Distinct games.** 965 of the 1,000 games are distinct by the tool's count, which takes a game's record from its source on: 35 games repeat, turn for turn from the same start, another game of their own set-up. All 35 are among the games that start from a set-up and an opening: Focused - Just Kings 17; Misc - Timeline Strategos 4; Very Small - Open 3; Focused - Just Brawns 3; Standard 2; Very Small 2; Standard - Two Timelines 1; Small 1; Misc - Timeline Tactician 1; Misc - Timeline Formations 1. No game that starts from a set-up alone or from a record is a repeat.

### The roots that asked their detector (the tool's third table)

The tool's own rows: the searches whose root asked its detector, those that asked it again, and the call at which it answered. "Never" is a root whose retries ran out.

| Group | Searches | Asked | Asked again | Answered at call 1 | Call 2 | Call 3 | Call 4 | Call 5 | Never | Verdicts the cross-check left undecided |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Set-up start | 850 | 9 | 1 | 8 | 0 | 0 | 0 | 0 | 1 | 0 |
| Set-up and opening | 17,692 | 519 | 17 | 502 | 2 | 1 | 1 | 1 | 12 | 0 |
| T0database | 4,985 | 205 | 5 | 200 | 0 | 0 | 0 | 0 | 5 | 0 |
| **All** | 23,527 | 733 | 23 | 710 | 2 | 1 | 1 | 1 | 18 | 0 |

Of 23,527 searches, 733 asked the detector (3.12%), 23 of them more than once, and 18 never had an answer, as many as the run's 18 undecided games.

### Seconds, for scale only

The games' seconds sum to 207,852; the run took 28,177 s on the wall, from 16:18:56 to 00:08:33, of which 2,817 s were the runner's pauses. The longest games: 130 (16,073 s, undecided), 604 (10,429 s, cap boards), 756 (7,730 s, cap boards), 552 (6,586 s, mate), 284 (5,342 s, undecided), 352 (5,189 s, cap boards). 68 games took more than ten minutes, 15 more than an hour, and none six hours. The same 251 games took 45,184 s in the reading, with three processes at once, and 51,843 s here: other programs shared the machine differently each day, and the figures are not a comparison of the two trees.

### What the figures show, and nothing more

- **NM16's self-play clause is not met by the search with the eight devices on:** 18 of its 1,000 games end undecided, 681 in a verdict and 301 at the cap. No game had a fault.
- **The run reproduces the slice's pin,** checksum and ends, and the reading's 251 games line for line.
- **What they do not show.** The desktop's repeat, which ruling 17 asks before the run stands. Any target but Apple clang's: CI plays the slice's forty. How the search with every switch off ends the 1,000: it was not played, and the reading's 251 are entry 25's. Why a root's detector stops: each undecided end is a count here, and the roots' budgets are entry 28's subject.
- **Nothing here is a proposal.** No budget, option, default or word of NM16 was changed for the run or after it.

### What else ran

Other programs of the owner's shared the machine throughout. Of the session's own: until 16:47 three processes played and after it nine, on ten cores, but for the runner's pauses; the documents' checks of the push of `58fb3b7` (the provenance check, the copy check, the search-call check and `harness.py verify`, twice, between 16:49 and 16:54); two trials of `--combine` and of this entry's own script on the ranges then whole; scripts that wait on CI; and agents that read files. No build, no test suite and no other search of the session's ran beside the games.

## 30. How NM16's 1,000 self-play games end with moves that make a timeline last in the order (2027-01-01)

The 1,000 games of entry 29 again, on the default search of `phase-1c-turn-order`: entry 29's search with BRANCHES LAST on, at the root and below it (`docs/gates/G1c-turn-order.md`). The starts are entry 29's: the tool draws a game's opening turns in the order it always has, whatever the search's switches say. Every game is `go nodes N` on one thread and reads no clock, so no figure but the seconds depends on the machine.

- **Machine:** the desktop, Ryzen 9 9900X (12 cores, 24 threads), 31 GB, Windows 11, the AVX-512 path. **Not quiet:** other sessions' builds, matches and tests ran beside it.
- **The tool:** `fractal-selfplay`, MSYS2 ucrt64 g++ 16.2.0, Release, warnings as errors; SHA-256 `2cb3b53afc712f9031aeaabcb3cdc58bd30cf0029c634a4403a2e00672f30c9e`. A copy was played, so that no later build could change it.
- **Commit:** `f688099` with the change uncommitted: `src/search.cpp` and `include/fractal/search.hpp` with the git blobs `e5de2f69` and `02f522b5`. What changed in them after the run is comments alone, and the pins of the bench and of the slice print the same on the finished tree.
- **Settings:** the tool's defaults, which are the slice pin's and entry 29's; `--no-recheck` in the ranges, and each undecided game played alone afterwards with the recheck on.
- **Commands,** from the repository's root, ten processes at once:

  ```
  fractal-selfplay --games A..B --records build/t0db --no-recheck --commit "f688099 with branches last" --machine "desktop, Ryzen 9 9900X, ..."     (forty ranges of 25)
  fractal-selfplay --combine 0..24.txt 25..49.txt ... 975..999.txt
  fractal-selfplay --games G..G --records build/t0db ...                                                                                       (games 484 and 556)
  ```

- **When:** 1 January 2027, 00:02:50 to 00:18:52 (Sydney time). One run each.
- **The run's checks on itself.** Each of the forty files ends "complete 25 games". The slice checksum is the pin's. A second program, the scratch copy that the order was first measured on, played the 1,000 games from the same starts, and its two lines for each game are the same but for the seconds.

### The run's closing lines

```
checksum 17531166604598955285 over 1000 games (0 to 999)
slice checksum 16585615163827489940 over 40 games (every 25th)
nm16: 1000 of 1000 games: 857 verdicts, 141 at the cap, 2 undecided, 0 faults: the whole run; NOT MET
undecided: game 484 (game 484 nodes 303 | source set-up Standard - Defended Pawn)
undecided: game 556 (game 556 nodes 258 | source set-up Misc - Timeline Battleground)
```

### The ends

| Games | Mate | Stalemate | Board cap | Turn cap | Undecided | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 to 15 (set-up starts, 300 nodes) | 10 | 1 | 0 | 5 | 0 | 16 |
| 16 to 799 (set-ups with an opening) | 645 | 39 | 6 | 92 | 2 | 784 |
| 800 to 999 (t0database starts) | 161 | 1 | 1 | 37 | 0 | 200 |
| **All** | 816 | 41 | 7 | 134 | 2 | 1,000 |
| Entry 29 | 605 | 76 | 262 | 39 | 18 | 1,000 |

**857 of the 1,000 games end in a verdict, where 681 did; 141 at the cap, where 301 did; and 2 undecided, where 18 did. No game had a fault. So NM16's self-play clause is still not met: 2 of 1,000.** The board cap ends 7 games and not 262, and the turn cap 134 and not 39. With a rule that breaks loops, the scratch copy ends one game at the turn cap in place of the 134, so nearly all of them are loops ([ideas-2026-12-31-measured.md](gates/ideas-2026-12-31-measured.md), section 10).

### The undecided games

| Game | Start | N | Opening | Engine turns | T | Boards | Timelines | Alone, with the recheck on (the detector under 102,400,000 nodes) |
| ---: | --- | ---: | --- | ---: | ---: | ---: | ---: | --- |
| 484 | set-up Standard - Defended Pawn | 303 | 3/3 | 47 | 50 | 352 | 12 | a turn exists |
| 556 | set-up Misc - Timeline Battleground | 258 | 4/6 (the generator yielded none for the fifth) | 8 | 12 | 143 | 16 | a turn exists |

Both are new: neither was undecided in entry 29, and none of its 18 is undecided here.

### By set-up (the tool's first table), beside entry 29's ends

| Group | Games | Mate | Stalemate | Turn cap | Board cap | Undecided | Entry 29: the same five |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Standard | 50 | 36 | 0 | 12 | 2 | 0 | 19, 0, 0, 30, 1 |
| Standard - Turn Zero | 50 | 36 | 0 | 13 | 1 | 0 | 19, 0, 1, 30, 0 |
| Standard - Two Timelines | 50 | 47 | 0 | 0 | 3 | 0 | 9, 0, 0, 40, 1 |
| Standard - Half Reflected | 50 | 39 | 0 | 11 | 0 | 0 | 13, 0, 4, 31, 2 |
| Standard - Defended Pawn | 50 | 45 | 0 | 4 | 0 | 1 | 23, 0, 2, 23, 2 |
| Standard - Reversed Royalty | 50 | 42 | 0 | 8 | 0 | 0 | 31, 0, 4, 15, 0 |
| Very Small - Open | 50 | 50 | 0 | 0 | 0 | 0 | 50, 0, 0, 0, 0 |
| Very Small | 50 | 50 | 0 | 0 | 0 | 0 | 49, 0, 1, 0, 0 |
| Small | 50 | 50 | 0 | 0 | 0 | 0 | 41, 0, 0, 5, 4 |
| Focused - Just Kings | 50 | 24 | 4 | 22 | 0 | 0 | 20, 10, 20, 0, 0 |
| Focused - Just Pawns | 50 | 35 | 1 | 14 | 0 | 0 | 42, 6, 2, 0, 0 |
| Focused - Just Brawns | 50 | 37 | 0 | 13 | 0 | 0 | 48, 1, 1, 0, 0 |
| Misc - Timeline Battleground | 50 | 49 | 0 | 0 | 0 | 1 | 43, 0, 0, 5, 2 |
| Misc - Timeline Tactician | 50 | 46 | 4 | 0 | 0 | 0 | 40, 10, 0, 0, 0 |
| Misc - Timeline Strategos | 50 | 40 | 10 | 0 | 0 | 0 | 28, 21, 0, 0, 1 |
| Misc - Timeline Formations | 50 | 29 | 21 | 0 | 0 | 0 | 23, 27, 0, 0, 0 |
| t0database starts | 200 | 161 | 1 | 37 | 1 | 0 | 107, 1, 4, 83, 5 |
| **All** | 1,000 | 816 | 41 | 134 | 7 | 2 | 605, 76, 39, 262, 18 |

### The roots that asked their detector (the tool's third table)

Of 42,246 searches, 17 asked the detector (entry 29: 733 of 23,527), 2 of them more than once, and 2 never had an answer, the two undecided games.

### Seconds, for scale only

The games' seconds sum to 7,857; the run took 962 s on the wall. The longest games: 902 (294 s, mate), 716 (211 s, mate), 609 (162 s, cap boards), 668 (132 s, mate). Entry 29's sum is 207,852 s, on a laptop.

### Mates in one, on the same search

NM16's first clause, `fractal-searchcheck --mates start --records build/t0db`, was run whole on the same machine, in one process: 14,582 s, from 23:36 on 31 December 2026 to 03:39 on 1 January 2027 (Sydney time). SHA-256 of the tool `529d402a34765732429bcc2cd2f0565e83285ce3e755eec36b35139fac669821`. It lists every legal turn at each position with the generator and the detector alone, and holds the search's claim to that. Its listing is December's, by all five totals (126,756,771 turns yielded; 9,726,258 successors in check). A small program over the tool's own library ran the search alone on every position as well, and gives the same claim and the same search nodes at each.

| What | The search before | This search |
| --- | ---: | ---: |
| All 15,371 start positions: of the 475 where the listing shows a mate in one, found at depth one | 462 | 463 |
| Of the 14,387 where it shows none, claimed | 0 | 0 |
| Of the 509 it can't decide, claimed, and the turn mates by replay and the detector | 24 | 38 |
| Claimed turns that don't mate | 0 | 0 |
| Checksum of the whole count | 4213352810767119543 | 18235821755153974755 |
| `--stride 150` (103 positions, 4 with a mate) | 3 found, 13015234281849163559 | the same |
| `--stride 25` (615 positions, 21 with a mate) | 20 found, 9650398769167572733 | the same |

| Boards | Positions | With a mate in one | Found | Missed | Undecided |
| --- | ---: | ---: | ---: | ---: | ---: |
| Under 50 | 13,162 | 324 | 321 | 3 | 229 |
| 50 to 99 | 2,064 | 144 | 135 | 9 | 228 |
| 100 to 199 | 145 | 7 | 7 | 0 | 52 |

Against the search before, four of the 475 are gained (t0db-0005 turn 30, 0261 turn 29, 0365 turn 22, 0592 turn 67) and three lost (0047 turn 49, 0053 turn 43, 0588 turn 46). **So the clause is not met: 12 of 475 are missed, where 13 were.** Of the 518 mates in one known from any run, the search before finds 486 and this one 501: six are lost and twenty-one gained.

### What the figures show, and nothing more

- **NM16's two clauses are not met by this search,** and both are nearer.
- **The run reproduces the slice's pin,** checksum and ends.
- **What they do not show.** Any target but this one: CI plays the slice's forty games. How strong the search is: a game's end says nothing of that.

## 31. How NM16's 1,000 self-play games end with the travel fix in the order as well (2027-01-01)

The 1,000 games of entry 30 again, on the default search of `phase-1c-travel-fix`: entry 30's search with NEUTRAL BOARDS on, both parts (`docs/gates/G1c-travel-and-checks.md`). The starts are the same. Every game is `go nodes N` on one thread and reads no clock, so no figure but the seconds depends on the machine.

- **Machine:** the desktop, Ryzen 9 9900X (12 cores, 24 threads), 31 GB, Windows 11, the AVX-512 path. **Not quiet:** other sessions' builds and tests ran beside it, and filled the machine for its last quarter of an hour.
- **The tool:** `fractal-selfplay`, MSYS2 ucrt64 g++ 16.2.0, Release, warnings as errors; SHA-256 `01eae847057581da6158a7ccbe07be3621223715a114cbf55cf61a1352012f9e`. A copy was played, so that no later build could change it.
- **Commit:** `c0886b4` with the change uncommitted: `src/search.cpp` and `include/fractal/search.hpp` with the git blobs `d0005d1c` and `c8766203`. What changed in them after the run is one comment, and the pins of the bench and of the slice print the same on the finished tree.
- **Settings and commands:** entry 30's, ten processes at once over forty ranges of 25 games, `--no-recheck`, then `--combine`. The two undecided games were played alone afterwards with the recheck on.
- **When:** 1 January 2027, 10:49:20 to 11:23:53 (Sydney time). One run each.
- **The run's checks on itself.** Each of the forty files ends "complete 25 games". The slice checksum is the pin's.

### The run's closing lines

```
checksum 1973284710644041605 over 1000 games (0 to 999)
slice checksum 16925465164101564386 over 40 games (every 25th)
nm16: 1000 of 1000 games: 854 verdicts, 144 at the cap, 2 undecided, 0 faults: the whole run; NOT MET
undecided: game 252 (game 252 nodes 333 | source set-up Misc - Timeline Battleground)
undecided: game 604 (game 604 nodes 333 | source set-up Misc - Timeline Battleground)
```

### The ends

| Games | Mate | Stalemate | Board cap | Turn cap | Undecided | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 to 15 (set-up starts, 300 nodes) | 10 | 1 | 0 | 5 | 0 | 16 |
| 16 to 799 (set-ups with an opening) | 631 | 53 | 5 | 93 | 2 | 784 |
| 800 to 999 (t0database starts) | 158 | 1 | 4 | 37 | 0 | 200 |
| **All** | 799 | 55 | 9 | 135 | 2 | 1,000 |
| Entry 30 | 816 | 41 | 7 | 134 | 2 | 1,000 |

**854 of the 1,000 games end in a verdict, where 857 did in entry 30; 144 at the cap, where 141 did; and 2 undecided, where 2 did. No game had a fault. So NM16's self-play clause is still not met, by as many games as before.** 482 of the 1,000 games went another way than in entry 30, and 45 of those ended another way.

**More games end in stalemate, 55 for 41.** 18 that ended in mate in entry 30 end in stalemate here, and 4 went the other way, which is more than chance gives (two-sided sign test, p = 0.004). 14 of the 18 are in two small set-ups, Timeline Formations and Timeline Strategos. Both kinds of end are verdicts, so the clause does not feel it. Why it happens was not looked into.

### The undecided games

| Game | Start | N | Opening | Engine turns | T | Boards | Timelines | Alone, with the recheck on (the detector under 102,400,000 nodes) |
| ---: | --- | ---: | --- | ---: | ---: | ---: | ---: | --- |
| 252 | set-up Misc - Timeline Battleground | 333 | 7/7 | 1 | 8 | 134 | 35 | stopped at that budget too, so whether it has a turn is not known |
| 604 | set-up Misc - Timeline Battleground | 333 | 4/6 (the generator yielded none for the fifth) | 10 | 14 | 166 | 18 | a turn exists |

Neither was undecided in entry 30, and entry 30's two (484 and 556) are not undecided here.

### By set-up (the tool's first table), beside entry 30's ends

| Group | Games | Mate | Stalemate | Turn cap | Board cap | Undecided | Entry 30: the same five |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Standard | 50 | 37 | 0 | 12 | 1 | 0 | 36, 0, 12, 2, 0 |
| Standard - Turn Zero | 50 | 36 | 0 | 13 | 1 | 0 | 36, 0, 13, 1, 0 |
| Standard - Two Timelines | 50 | 48 | 0 | 0 | 2 | 0 | 47, 0, 0, 3, 0 |
| Standard - Half Reflected | 50 | 39 | 0 | 11 | 0 | 0 | 39, 0, 11, 0, 0 |
| Standard - Defended Pawn | 50 | 44 | 0 | 5 | 1 | 0 | 45, 0, 4, 0, 1 |
| Standard - Reversed Royalty | 50 | 42 | 0 | 8 | 0 | 0 | 42, 0, 8, 0, 0 |
| Very Small - Open | 50 | 49 | 1 | 0 | 0 | 0 | 50, 0, 0, 0, 0 |
| Very Small | 50 | 50 | 0 | 0 | 0 | 0 | 50, 0, 0, 0, 0 |
| Small | 50 | 50 | 0 | 0 | 0 | 0 | 50, 0, 0, 0, 0 |
| Focused - Just Kings | 50 | 23 | 4 | 23 | 0 | 0 | 24, 4, 22, 0, 0 |
| Focused - Just Pawns | 50 | 33 | 4 | 13 | 0 | 0 | 35, 1, 14, 0, 0 |
| Focused - Just Brawns | 50 | 37 | 0 | 13 | 0 | 0 | 37, 0, 13, 0, 0 |
| Misc - Timeline Battleground | 50 | 48 | 0 | 0 | 0 | 2 | 49, 0, 0, 0, 1 |
| Misc - Timeline Tactician | 50 | 47 | 3 | 0 | 0 | 0 | 46, 4, 0, 0, 0 |
| Misc - Timeline Strategos | 50 | 37 | 13 | 0 | 0 | 0 | 40, 10, 0, 0, 0 |
| Misc - Timeline Formations | 50 | 21 | 29 | 0 | 0 | 0 | 29, 21, 0, 0, 0 |
| t0database starts | 200 | 158 | 1 | 37 | 4 | 0 | 161, 1, 37, 1, 0 |
| **All** | 1,000 | 799 | 55 | 135 | 9 | 2 | 816, 41, 134, 7, 2 |

Of 42,550 searches, 34 asked the detector at the root (entry 30: 17 of 42,246), 2 of them more than once, and 2 never had an answer, the two undecided games. The games' seconds sum to 15,898, on a crowded machine.

### Mates in one, on the same search

NM16's first clause was counted without running the tool's own count whole. That count, `fractal-searchcheck --mates start`, lists every legal turn at each of the 15,371 start positions with the generator and the detector alone, and holds the search's claim to the list. The list does not depend on the search, so entry 30's stands. The search alone was run on every position by a small program over the same library, in ten processes (10:36 to 10:54), and each claim's turn was checked by replay and the detector.

| What | Entry 30's search | This search |
| --- | ---: | ---: |
| Of the 475 where the list shows a mate in one, found at depth one | 463 | 463 |
| Of the 14,387 where it shows none, claimed | 0 | 0 |
| Of the 509 it can't decide, claimed, and the turn mates | 38 | 38 |
| Claimed turns that don't mate | 0 | 0 |
| Nodes searched, all positions | 44,576,138 | 44,307,231 |

**The claim is the same at every one of the 15,371 positions,** so the clause is still not met: 12 of 475 are missed, the same twelve. At all twelve the root's generator stops at its budget before it comes to the mating turn. The checksum of the tool's own count on this search was not taken.

## 32. An evaluation inside a search and alone, on one machine and the same positions (2026-12-31)

Entry 18 times the evaluator alone, on the desktop, at the games' own turn starts. Entry 27's figures come to 149 to 157 µs an evaluation inside a search at depth 1 and 100 to 109 at depth 2, on a laptop. The two differ in machine and in positions, so they could not say whether a search makes an evaluation dearer. The owner asked for both on one machine. This entry sets no target, gives no verdict on NN12 and compares its times with no other entry's.

- **Machine:** a shared cloud machine, Intel Xeon at 2.80 GHz, 4 cores, Linux, g++ 13.3.0, Release, `-O2 -DNDEBUG`, the AVX-512 path. Quiet: load average 0.98 to 0.99, which is the run itself. One thread, pinned.
- **Commit:** the evaluator and the search of `f688099`.
- **Net:** test net 1. The search's own evaluator cache, 4,096 entries.
- **The program for the table** is a scratch program outside the tree, linked against that build. It holds a copy of `src/evaluator.cpp` with one call added that records each position evaluated. It searches every 400th turn start of t0database to depth 1 under a limit of 1,500 nodes (59 roots, 10 stopped by the limit), then evaluates the recorded positions again in the same order with no search around them. Search and evaluator take turns, three passes, and each evaluation's figure is its median.
- **Commands** of the project's own tools beside it:

  ```
  build/engine/fractal-evalcost --records build/t0db --passes 5
  build/engine/fractal-evalshare --records build/t0db --depth 1 --nodes 1500 --stride 400 --passes 1 --net test:1
  ```

| Positions | Evaluations | Timelines, mean | Boards, mean | µs an evaluation | of it, facts | records | leaving rows | pooling and head |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Turn starts of the games, under 50 boards | 19,927 | 1.41 | 25.0 | 37.6 | 20.8 | 7.6 | 6.4 | 3.2 |
| Turn starts, 50 to 99 boards | 3,192 | 2.83 | 63.5 | 73.7 | 41.8 | 11.0 | 15.7 | 5.3 |
| Turn starts, 100 to 199 boards | 189 | 5.37 | 123.7 | 117.9 | 73.3 | 14.2 | 26.4 | 7.8 |
| **Inside the search,** roots under 50 boards | 23,682 | 3.32 | 36.0 | 88.3 | 57.8 | 4.9 | 23.4 | 5.7 |
| **The same positions alone** | 23,682 | 3.32 | 36.0 | 84.7 | 55.8 | 4.5 | 22.7 | 5.3 |
| Inside the search, every root | 29,359 | 3.44 | 44.5 | 84.1 | 55.6 | 4.5 | 21.6 | 5.8 |
| The same positions alone | 29,359 | 3.44 | 44.5 | 80.6 | 53.6 | 4.1 | 20.9 | 5.4 |

| Timelines | Turn starts, µs | Inside the search, µs | Alone, the search's positions, µs |
| --- | ---: | ---: | ---: |
| 1 | 23.5 | 24.2 | 23.3 |
| 2 | 53.4 | 49.4 | 46.8 |
| 3 to 4 | 96.0 | 76.3 | 72.4 |
| 5 to 8 | 167.6 | 143.6 | 138.7 |
| 9 to 16 | 319.9 | 361.7 | 351.9 |

- **A search does not make an evaluation dearer.** The same positions in the same order cost 4% less with no search around them. The phases do not add up to the whole exactly: they are timed apart.
- **It evaluates wider positions.** From roots of the same bucket the positions a search evaluates have 3.32 timelines where the turn starts have 1.41, and the cost follows the timelines.
- **`fractal-evalcost` gives the same figure for the turn starts:** 37.4 µs as met, under 50 boards, attacks and defences.
- **The share:** 69.8% of the scratch program's search time, and 72.9% by `fractal-evalshare` over the 49 positions the limit did not stop. Neither is NN12's reading: the node limit and the machine are this entry's.
- **What is repeated.** 96.2% of the board records a search asks for are in the cache, and the relation facts are read anew at every evaluation, 6.88 move-generator calls each. Facts and the rows leaving boards take are 88% of an evaluation inside the search.
- **What it does not show.** The desktop's figures, a search without a node limit (one was begun and stopped after five minutes: a few wide positions decide its length), or any position past 199 boards at the root.

## 33. The undecided ends of entry 29 have legal turns, and what the turn finder does at them (2026-12-31)

Entry 29 leaves open why the root's detector stops at 18 of the 1,000 games' ends. The owner asked for those games to be checked. This entry gives what stands at the ends, what a new search for one legal turn (`include/fractal/turn_finder.hpp`, off by default) does there, and how that search was held against the detector. The finding and the design are in `docs/gates/G1c-selfplay-review.md`.

- **Machine:** a shared cloud machine, Intel Xeon at 2.80 GHz, 4 cores, Linux, g++ 13.3.0, Release, `-O2 -DNDEBUG`. **Not quiet:** builds, tests and self-play games ran beside it, so the times are for scale only. The counts depend on no clock.
- **Commit:** the finder of `72aa8d9`, unless a line says otherwise.
- **The positions:** each game was played again with the default search to its last position, some on a scratch build that is faster and searches the same nodes, and its record was read back by the engine's own notation reader. Boards and timelines match entry 29's table at all 18.
- **The programs** are scratch programs outside the tree, linked against that build. A turn counts only when it was replayed move by move from the turn start and passed the submission test.

### At the 18 ends

A single move is a legal turn at 17 of the 18. Game 46's end needs more than one.

| Game | Timelines | Mandatory boards | In check | Pseudo-legal moves | Single moves that are a legal turn | Found by | ms, best of 5 |
| ---: | ---: | ---: | --- | ---: | ---: | --- | ---: |
| 12 | 56 | 30 | yes | 1,798 | 257 | one move | 0.2 |
| 46 | 20 | 12 | no | 361 | 0 | clauses, a turn of 10 moves | 0.9 |
| 52 | 83 | 24 | no | 3,648 | 667 | one move | 1.1 |
| 130 | 72 | 3 | yes | 1,588 | 16 | one move | 1.2 |
| 131 | 76 | 2 | yes | 3,050 | 44 | one move | 1.2 |
| 284 | 64 | 3 | yes | 1,206 | 3 | one move | 1.1 |
| 340 | 68 | 39 | yes | 2,723 | 202 | one move | 0.6 |
| 384 | 87 | 35 | yes | 3,211 | 314 | one move | 0.9 |
| 536 and 632 | 106 | 1 | no | 1,982 | 11 | one move | 0.5 |
| 584 | 62 | 2 | yes | 902 | 1 | one move | 0.2 |
| 600 | 71 | 9 | no | 1,468 | 58 | one move | 0.2 |
| 771 | 43 | 15 | yes | 1,876 | 199 | one move | 0.5 |
| 815 | 61 | 29 | yes | 4,624 | 41 | one move | 1.6 |
| 820 | 63 | 1 | no | 3,122 | 48 | one move | 0.4 |
| 890 | 14 | 1 | no | 984 | 33 | one move | 0.1 |
| 920 | 51 | 5 | no | 2,151 | 50 | one move | 0.7 |
| 972 | 34 | 22 | yes | 2,939 | 144 | one move | 0.4 |

- **What it says of entry 29.** Its recheck gave the detector 102,400,000 nodes. It found a turn at 3 of the 18 and stopped at 9, and 6 games were stopped at two hours of play and recheck together. That measured the detector and not the positions. Games 536 and 632 are the same game turn for turn, so the 18 ends are 17 positions.
- **One more end.** An earlier form of the finder, without the clause search, played game 920 on to a later turn and stopped there. That position has 66 timelines, 11 mandatory boards, 2,794 moves and no single move that is a turn. The clause search answers it with a turn of two moves in 17 ms.

### At 1,483 positions from inside the searches

The positions are distinct. 1,084 of them are where a search needed one turn and no single move was one, saved while 12 of these games were played on; they come from 7 of the 12. The other 399 are where the detector had been asked in games 340, 771 and 820, 380 of them in 771.

A dead end is a contradiction met (a conflict) or a full turn played that failed.

| Answered by | Positions |
| --- | ---: |
| One move | 399 |
| Clauses, at most 2,000 dead ends (411 at most used, half within 13 conflicts) | 863 |
| Its generator exhausted: no legal turn | 118 |
| New timelines, one after another | 19 |
| Nothing: the detector is asked next | 84 |

The detector proves that all 84 have no legal turn. At the 19 its own turns make two to four new timelines, and the clause search tries one at most. No turn was illegal. The clause search took 0.09 s at most. In every order of the moves tried (none given, the search's two, three at random) the same step answers and the clause search gives the same turn. Which single move the first step finds depends on the order. At all 118 proofs the detector too finds no legal turn.

### At game 584's next end

Played again with the finder's first three steps and a q-node generator budget of 10,000, game 584 took another line from its 21st turn and stopped undecided at turn 26, two turns later than in December: 251 boards, 61 timelines, 2 mandatory boards, in check, 1,069 moves. It looks like a mate, since one of the two boards has no safe move and a scratch solver found no legal turn with one, two, three, four or six new timelines. It is not one. The fourth step finds a turn of seven new timelines and one move more, in 0.04 s, after 6 dead ends (2 conflicts and 4 turns played).

### On positions reached by playing on, and on drawn ones

These were asked with the fourth step as first built. It was then changed in three ways: it asks for at most 16 clause searches, no two of its attempts begin with the same move, and it asks once more after its first new timeline.

| | The positions above and what was reached by playing on | Drawn at random, wide |
| --- | ---: | ---: |
| Turn starts | 46,886 | 14,073 |
| One move | 37,371 | 11,591 |
| Clauses | 2,943 | 646 |
| Its generator: a turn | 14 | 105 |
| Its generator: none, proven | 2,164 | 518 |
| New timelines, one after another | 61 | 207 |
| Nothing | 4,333 | 1,006 |
| of them with a legal turn all the same | 3 | 98 |
| of them never settled | 0 | 288 |

- **No turn was illegal.** The proofs were not checked in this run. The detector agrees at the 424 of the drawn ones put to it since, as at the 118 of the table before.
- **One of the 3** was put in and not reached: it was known from an earlier random game.
- **As it stands now** it answers one of the 3, and 25 of 101 drawn positions it had missed (the 98, and three of an earlier trial set).
- **What it still misses** are mostly turns in which a piece jumps onto a board that was already played in the same turn, which makes a timeline too (J3, J6). The detector answers the 2 that are left, in under 1,000 nodes each.
- **What the fourth step costs.** Its slowest played-on position took 0.72 s as first built and takes 0.19 s now. A built position of 122 playable boards and 30,508 moves went from 12.4 s to 1.8 s. The worst of the positions built for it, 222 playable boards and 93,733 moves, takes 9.6 s. The time grows with the number of moves.

### Against the detector on t0database

| | Turn starts |
| --- | ---: |
| All | 30,512 |
| The detector finds a turn | 29,883 |
| The clause search alone finds a turn | 29,882 |
| The detector proves there is none | 629 |
| The two disagree | 0 |
| The clause search's turn is illegal | 0 |

The one it misses is `t0db-0070` at turn start 28. The clause search took 2.5 s over all of them and the detector 0.7 s, so on ordinary positions the detector is the faster of the two.

### What it does not show

How strong play is with the finder on. How the 1,000 games end with it: entry 35 has that. Timed play.

## 34. The checks and trials behind the self-play review: the finder against brute force and a solver, the q-node budget, the speed changes (2026-12-31)

What `docs/gates/G1c-selfplay-review.md` cites and no other entry holds. All of it was taken on 31 December 2026 on entry 33's machine, which was not quiet: read the counts, and take the times for scale only. The programs are scratch programs outside the tree.

### The turn finder

| Check | Made on | What was found |
| --- | --- | --- |
| Every turn within the clause search's reach, listed by brute force, at 249,123 drawn positions | the clause search as first built | It finds a turn at the 184,756 that have one and none at the 64,367 that do not |
| The same after its last change (it asks the rules engine what each move leaves due) | the clause search as it stands | No difference at 5,021 positions |
| The search with the finder on, against an exhaustive solver: drawn positions, budgets, stops, generators made to throw, heuristics on and off | the finder and the search as they stand | 9,348 searches, 17,716 turns of the finder's (1,662 by its clause search, 23 by new timelines). The solver settled 33,413 of 37,749 claims of a proven mate and 27,430 of 27,495 verdicts, none false; no illegal turn. The rest were too large for it and were not checked |
| The search with the finder off: 3,999 random settings, each run twice | before the clause search and step 4 | The same results, node reports, polls and counters as the commit before the finder. On the final code the bench's signature and the short self-play pin hold |

### A generator budget for the quiescence nodes

The slice (the 40 games with g mod 25 = 0) by `fractal-selfplay` on a scratch build with the four speed changes below, one process, one run each.

| Q-nodes' generator budget | Seconds | Mate or stalemate | Cap | Undecided |
| --- | ---: | ---: | ---: | ---: |
| 100,000, as it stands (the slice's pinned checksum) | 1,230 | 29 | 10 | 1 |
| 10,000 | 344 | 30 | 10 | 0 |

- **Ten of the forty games change:** 50, 100, 275, 300, 600, 625, 700, 850, 900 and 925. Whether play is weaker was not measured.
- **At 100,000** q-nodes spend 277 of the slice's 287 million generator nodes, 104 million of them at q-nodes not in check. 42 of its 859 searches spend over a million generator and detector nodes each.
- **The evaluation** takes about 81 s of the 344 s: 239,000 nodes at 0.34 ms. That is about 7% of the 1,230 s. Scaled to the 1,000 games it is about 1% of entry 29's 207,852 s, which another machine took on a build without the speed changes.

### Four speed changes to the copied engine, in a scratch copy only

The set scan before the line scan when captures are listed; one list of captures for the two readers of it; a flat table for the abstract check's memory; the last branch of an order played in place. Every checksum and every count for each search compared was the same.

| Game | Before, s | After, s |
| --- | ---: | ---: |
| 890 | 289 | 46 |
| 300, its first four searches | 226 | 57 |
| 46 | 24 | 8 |
| 100 | 16 | 12 |

### The second check of a verdict

The naive detector on the 153 verdicts of every third game of the default seed to a cap of 60 boards, under 1,000,000 nodes. It contradicted none at any size.

| Positions held, at most | Agreed | Seconds |
| --- | ---: | ---: |
| 5,000 (what the tool uses) | 99 | 1.5 |
| 20,000 | 106 | 6.2 |
| No limit (the memory ceiling stopped 9) | 120 | 92 |

At six mates of games to larger caps, 62 to 183 boards, it ran out every time.

### What it does not show

Strength, with any of these settings. The speed changes on the desktop, or on the whole of the 1,000 games.

## 35. The 1,000 games with the turn finder on and a q-node generator budget of 10,000: 2 end undecided (2026-12-31)

The run that `docs/gates/G1c-selfplay-review.md` waited for: NM16's 1,000 games again, with the two options that report proposes. **NM16's clause is not met with them: 2 games end undecided, where entry 29 has 18.** Both options are off by default, so this is not the search as it stands.

- **Machine:** entry 33's, not quiet: test suites and sanitiser builds ran beside most of it.
- **The tool:** `fractal-selfplay` on a scratch build, the pull request's code with entry 34's four speed changes to the copied engine, which are in no branch. Its commit line reads `d945ec3 and the four speed changes`. That commit was rewritten before it was pushed. `d777de4` holds the same search: what differs from the run's source, besides the speed changes, is comments, the engine's author line, the new test file and what the journal does on a full disk. 37 of the quicker games, 29 of them with turns of the finder's, were played again on an unchanged build of the pull request and gave the same lines but for the seconds.
- **Settings:** entry 29's, but for `--turn-finder before` and `--quiescence-generator-nodes 10000`.

  ```
  COST_FAST=1 fractal-selfplay --records build/t0db --no-recheck --turn-finder before --quiescence-generator-nodes 10000 --jobs 4 --journal run.journal --progress --commit ... > run.txt
  ```

  `COST_FAST=1` switches the scratch build's speed changes on.

- **It was stopped and gone on with from its journal** at the machine's limit of two hours a command, with three threads and then four, and paused once while tests ran. A game that was being played at a stop was played again from its start. By `G1c-selfplay.md`'s ruling 17 the games around a stopped one are played again too, which was not done (ruling 8 of the review).
- **`fractal-selfplay --combine`, built from the pull request, took the file:** every record was played again and agrees with its line.

```
checksum 17194063020375921549 over 1000 games (0 to 999)
slice checksum 16940687005374611871 over 40 games (every 25th)
second check: 304 verdicts agreed by the naive detector, 475 left undecided (the lines of 1000 of 1000 games say)
memory ceiling: 0 generators, 0 detector calls and 0 checks of a verdict stopped by it (the lines of 1000 of 1000 games say)
nm16: 1000 of 1000 games: 735 verdicts, 263 at the cap, 2 undecided, 0 faults: the whole run; NOT MET
undecided: game 102 (game 102 nodes 315 | source set-up Very Small - Open); the root's detector stopped by nodes after 5 calls, its generator by nodes
undecided: game 668 (game 668 nodes 267 | source set-up Misc - Timeline Battleground); the root's detector stopped by nodes after 5 calls, its generator by nodes
```

### The ends, beside entry 29's

| Start | Games | Mate or stalemate | in entry 29 | At the cap | in entry 29 | Undecided | in entry 29 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard | 50 | 23 | 19 | 27 | 30 | 0 | 1 |
| Standard - Turn Zero | 50 | 23 | 19 | 27 | 31 | 0 | 0 |
| Standard - Two Timelines | 50 | 13 | 9 | 37 | 40 | 0 | 1 |
| Standard - Half Reflected | 50 | 22 | 13 | 28 | 35 | 0 | 2 |
| Standard - Defended Pawn | 50 | 26 | 23 | 24 | 25 | 0 | 2 |
| Standard - Reversed Royalty | 50 | 38 | 31 | 12 | 19 | 0 | 0 |
| Very Small - Open | 50 | 49 | 50 | 0 | 0 | 1 | 0 |
| Very Small | 50 | 49 | 49 | 1 | 1 | 0 | 0 |
| Small | 50 | 45 | 41 | 5 | 5 | 0 | 4 |
| Focused - Just Kings | 50 | 30 | 30 | 20 | 20 | 0 | 0 |
| Focused - Just Pawns | 50 | 47 | 48 | 3 | 2 | 0 | 0 |
| Focused - Just Brawns | 50 | 49 | 49 | 1 | 1 | 0 | 0 |
| Misc - Timeline Battleground | 50 | 42 | 43 | 7 | 5 | 1 | 2 |
| Misc - Timeline Tactician | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Misc - Timeline Strategos | 50 | 50 | 49 | 0 | 0 | 0 | 1 |
| Misc - Timeline Formations | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| t0database starts | 200 | 129 | 108 | 71 | 87 | 0 | 5 |
| **All** | 1,000 | 735 | 681 | 263 | 301 | 2 | 18 |

- **None of the 18 games of entry 29 ends undecided here.** The two that do ended otherwise there.
- **38 fewer games reach the cap,** 16 of them t0database starts. On gen 1's four set-ups (Standard, Turn Zero, Half Reflected and Defended Pawn) it is 106 of 200, where entry 29 has 121. The whole rate is 26%, and NQ9 predicts under 20%.
- **Which of the two options did what is not known:** they were on together.

### The two undecided ends

| Game | Start | Turn | Boards | Timelines | Engine turns |
| ---: | --- | ---: | ---: | ---: | ---: |
| 102 | Very Small - Open | 17 | 128 | 40 | 10 |
| 668 | Misc - Timeline Battleground | 38 | 206 | 62 | 31 |

At both the finder's four steps find nothing, and the detector stops again under 102,400,000 nodes. Eight forms of a wider finder, prototypes outside the tree, find no turn either. So it is open whether these positions have a legal turn that nothing here finds, or are a mate or stalemate that nothing here proves.

### What else the tables show

- **The turn finder answered 1,042 roots.** 1,020 of the engine's 29,348 turns (3%) were forced: the one turn found was the only one the root had.
- **The detector** was asked at 56 of 30,085 searches' roots. In entry 29 it was 733 of 23,527.
- **Turns that make a new timeline,** by the active timelines at the turn's start: 7% at one, 12% at two, 64% at three or four, 73% at five to eight and 76% (9,562 of 12,538) at nine or more.
- **The second check** agreed with 304 verdicts of the games and their starts, contradicted none and ran out at 475.
- **Seconds, for scale only:** the games' own sum to 70,612. 21 games took more than ten minutes, 20 without the pause. The longest three, 81 (5,257 s), 193 and 241, were being played at the pause and hold about 43 minutes of it each.

### What it does not show

Strength. The same run on an unchanged engine, on another machine or by another compiler. Whether either undecided end has a legal turn.

## 36. The 1,000 games with the turn finder on top of the order that puts new timelines last: 1 ends undecided, a mate not proven in time (2027-01-01)

Entry 35's run again on the merged tree, where moves that make a new timeline go last by default (entry 30). **NM16's self-play clause is still not met: 1 of 1,000 games ends undecided.** Entry 30, the same search with the finder off, has 2. The finder and the q-node budget are off by default, so this is not the search as it stands.

- **Machine:** entry 33's, not quiet: four test runs shared it for most of the time.
- **The tool:** `fractal-selfplay` at `af86edd`, the merge of the order into this branch, by g++ 13.3.0 in Release. **An unchanged build:** the scratch speed changes of entry 34 are not in it.
- **Settings:** entry 29's and 30's, but for `--turn-finder before` and `--quiescence-generator-nodes 10000`. The starts are theirs too.

  ```
  fractal-selfplay --records build/t0db --no-recheck --turn-finder before --quiescence-generator-nodes 10000 --jobs 3 --journal run.journal --progress --commit af86edd --machine "..." > run.txt
  ```

- **One run, never stopped.** `--combine` took its output: every record was played again and agrees with its line.

```
checksum 10753031652631212002 over 1000 games (0 to 999)
slice checksum 18430236803917837873 over 40 games (every 25th)
second check: 334 verdicts agreed by the naive detector, 566 left undecided (the lines of 1000 of 1000 games say)
memory ceiling: 0 generators, 0 detector calls and 0 checks of a verdict stopped by it (the lines of 1000 of 1000 games say)
nm16: 1000 of 1000 games: 856 verdicts, 143 at the cap, 1 undecided, 0 faults: NOT MET
undecided: game 236 (game 236 nodes 306 | source set-up Misc - Timeline Battleground); the root's detector stopped by nodes after 5 calls, its generator by nodes
```

### The ends, beside entry 30's

| Start | Games | Mate or stalemate | in entry 30 | At the cap | in entry 30 | Undecided | in entry 30 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard | 50 | 38 | 36 | 12 | 14 | 0 | 0 |
| Standard - Turn Zero | 50 | 36 | 36 | 14 | 14 | 0 | 0 |
| Standard - Two Timelines | 50 | 46 | 47 | 4 | 3 | 0 | 0 |
| Standard - Half Reflected | 50 | 37 | 39 | 13 | 11 | 0 | 0 |
| Standard - Defended Pawn | 50 | 45 | 45 | 5 | 4 | 0 | 1 |
| Standard - Reversed Royalty | 50 | 42 | 42 | 8 | 8 | 0 | 0 |
| Very Small - Open | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Very Small | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Small | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Focused - Just Kings | 50 | 28 | 28 | 22 | 22 | 0 | 0 |
| Focused - Just Pawns | 50 | 36 | 36 | 14 | 14 | 0 | 0 |
| Focused - Just Brawns | 50 | 37 | 37 | 13 | 13 | 0 | 0 |
| Misc - Timeline Battleground | 50 | 49 | 49 | 0 | 0 | 1 | 1 |
| Misc - Timeline Tactician | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Misc - Timeline Strategos | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Misc - Timeline Formations | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| t0database starts | 200 | 162 | 162 | 38 | 38 | 0 | 0 |
| **All** | 1,000 | 856 | 857 | 143 | 141 | 1 | 2 |

- **Both of entry 30's undecided games end otherwise here:** 484 at the cap and 556 in mate. The finder answered no root in either, so a turn below the root or the q-node budget changed them earlier.
- **The finder has far less to do on this order.** It answered 6 of the 42,327 searches' roots, where it answered 1,042 of 30,085 in entry 35. 3 of the engine's 41,470 turns were forced, where 1,020 of 29,348 were.
- **134 of the 143 games at the cap stop at the cap of turns,** as 134 of 141 do in entry 30. Entry 30 puts nearly all of its own down to loops, for which a rule was given on 1 January 2027 (`docs/gates/search-changes-2026-12-31-rulings.md`, ruling 3).

### The undecided end

Game 236, Misc - Timeline Battleground, at turn 32: 250 boards, 30 timelines, White to move with two mandatory boards, 201 pseudo-legal moves. One of the two boards has no single move that is safe. The finder's four steps find nothing, with 6 dead ends.

**It is checkmate.** The detector proves it after 49,344,097 nodes, in 60 s. The largest of the root's five calls gives it 1,600,000. So what this run leaves undecided is a mate that the root's calls are too small to prove, and no legal turn was missed at a game's end.

**With nine retries in place of four the game ends in mate.** It was played again alone with `--retries 9` and the run's other settings. It is the same turn for turn up to its end, and took 199 s. The tool sets 4 where the engine's own default is 40 (`docs/gates/G1c-selfplay.md`, ruling 3).

### Games 102 and 668 of entry 35

The detector was given 2,000,000,000 nodes at the end of game 668, for 32 minutes, and stopped again. Both games play otherwise on the new order and end in mate.

### What it does not show

Strength with either option on, or what each of the two options does alone. The seconds of the games sum to 5,743, for scale only: entry 35's sum is 70,612 on the same machine, with the speed changes.

## 37. The 1,000 games on the default search with ten root retries: none ends undecided (2027-01-01)

The 1,000 games of entry 30 again, with one setting of the self-play tool changed: a root whose detector stops asks it again up to ten times, each time with double the nodes, and not up to four. The search is the default one, with the turn finder off. **858 games end in a verdict, 142 at the cap, none undecided and none with a fault.** That is what NM16's self-play clause asks for. The number of retries was set by a ruling (`docs/gates/G1c-selfplay.md`, ruling 3), so whether this run counts is the owner's to say (`docs/gates/G1c-selfplay-review.md`, ruling 10).

- **Ten was chosen after entry 36,** when it was known which games run out of four. It is not a lucky value: no root runs out of ten, so any number from 10 to the engine's own default of 40 gives these same 1,000 games. Games 484 and 556 were also played at 40, and their records are equal.
- **Machine and tool:** entry 36's, the same binary, from `af86edd`. Short checks ran beside it now and then.
- **Settings:** entry 30's but for `--retries 10`.

  ```
  fractal-selfplay --records build/t0db --no-recheck --retries 10 --jobs 4 --journal r10.journal --progress --commit af86edd --machine "..." > r10.txt
  ```

- **One run, never stopped,** in 2,142 s on four cores. `--combine` took its output: every record was played again and agrees with its line.

```
checksum 57345856859168139 over 1000 games (0 to 999)
slice checksum 16585615163827489940 over 40 games (every 25th)
second check: 334 verdicts agreed by the naive detector, 568 left undecided (the lines of 1000 of 1000 games say)
memory ceiling: 0 generators, 0 detector calls and 0 checks of a verdict stopped by it (the lines of 1000 of 1000 games say)
nm16: 1000 of 1000 games: 858 verdicts, 142 at the cap, 0 undecided, 0 faults: every game played ended in a verdict or at the cap
```

The slice's checksum is the pin's, at four retries: no game of the slice runs out of them, so raising the number moves neither self-play pin's checksum.

### What the retries change

| Games | Mate | Stalemate | Board cap | Turn cap | Undecided | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Ten retries | 817 | 41 | 8 | 134 | 0 | 1,000 |
| Four (entry 30) | 816 | 41 | 7 | 134 | 2 | 1,000 |

**Two games change, and they are the two that were undecided.** Of 42,256 searches, 17 asked the root's detector and two of those asked it again:

| Game | The call that found a turn | Its nodes at most | The game's seconds | Goes on to | With four retries, the turn finder at the same end |
| ---: | ---: | ---: | ---: | --- | --- |
| 484 | 11, the last that ten retries allow | 102,400,000 | 366 | the board cap, 8 turns later | a single move is a legal turn, found after 22 single moves were tried |
| 556 | 7 | 6,400,000 | 106 | mate, 3 turns later | its clause search, after 1 dead end |

- **Game 484 uses every retry.** So ten has no room to spare on these games, and another search or net may need more.
- **The finder's column is the tool's recheck** (`--games 484` and `--games 556` at four retries). Game 484 took 35 s in that form, recheck included, and 282 s alone with ten retries: the detector's last six calls are about four minutes.

### The same games on two machines

With these two games played again at four retries and the other 998 kept, the tool prints **17531166604598955285**, entry 30's checksum. That run was made on Windows by g++ 16.2.0, and this one on Linux by g++ 13.3.0. So the 1,000 games are the same turn for turn on both, and the merge of the order with this branch moved none of them.

### What it does not show

- **NM16 is not met as a whole.** Its first clause is not: 463 of 475 mates in one are found (entry 30).
- **The search is not finished.** The mate check and the rule for loops, both ruled on 1 January 2027, change games, so the 1,000 are played again once they are in.

## 38. The 1,000 games on the search with the travel fix, the turn finder asked after the detector: none ends undecided (2027-01-01)

The 1,000 games of entry 31 again, with the turn finder on: a node whose generator yields nothing asks the detector first, as it does now, and the finder only once the detector's first call has stopped (`--turn-finder after`). **856 games end in a verdict, 144 at the cap, none undecided and none with a fault.** That is what NM16's self-play clause asks for. The finder is off by default, so this is not the search as it stands, which leaves 2 undecided (entry 31). Whether it goes on is `docs/gates/G1c-selfplay-review.md`, ruling 1.

- **Machine:** entry 33's, not quiet: the whole test suite and sanitiser builds ran beside the first third.
- **The tool:** `fractal-selfplay` at `0a4fe1a`, the merge of the travel fix into this branch, by g++ 13.3.0 in Release. An unchanged build.
- **Settings:** entry 31's, but for `--turn-finder after` and `--retries 10`. The q-nodes keep the generator budget of every other node.

  ```
  fractal-selfplay --records build/t0db --no-recheck --turn-finder after --retries 10 --jobs 4 --journal after.journal --progress --commit 0a4fe1a --machine "..." > after.txt
  ```

- **The ten retries do nothing here.** No root asks its detector a second time, so any number of retries gives these games. Games 252 and 604 and the slice were also played at the tool's own four: their records are equal.
- **Stopped once, at game 367,** and gone on with from its journal with four threads in place of two. `--combine` took its output: every record was played again and agrees with its line.

```
checksum 6669196576172761570 over 1000 games (0 to 999)
slice checksum 16925465164101564386 over 40 games (every 25th)
second check: 361 verdicts agreed by the naive detector, 539 left undecided (the lines of 1000 of 1000 games say)
memory ceiling: 0 generators, 0 detector calls and 0 checks of a verdict stopped by it (the lines of 1000 of 1000 games say)
nm16: 1000 of 1000 games: 856 verdicts, 144 at the cap, 0 undecided, 0 faults: every game played ended in a verdict or at the cap
```

**The slice's checksum is the pin's:** the finder changes none of its forty games.

### The ends, beside entry 31's

| Start | Games | Mate or stalemate | in entry 31 | At the cap | in entry 31 | Undecided | in entry 31 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard | 50 | 37 | 37 | 13 | 13 | 0 | 0 |
| Standard - Turn Zero | 50 | 36 | 36 | 14 | 14 | 0 | 0 |
| Standard - Two Timelines | 50 | 48 | 48 | 2 | 2 | 0 | 0 |
| Standard - Half Reflected | 50 | 39 | 39 | 11 | 11 | 0 | 0 |
| Standard - Defended Pawn | 50 | 44 | 44 | 6 | 6 | 0 | 0 |
| Standard - Reversed Royalty | 50 | 42 | 42 | 8 | 8 | 0 | 0 |
| Very Small - Open | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Very Small | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Small | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Focused - Just Kings | 50 | 27 | 27 | 23 | 23 | 0 | 0 |
| Focused - Just Pawns | 50 | 37 | 37 | 13 | 13 | 0 | 0 |
| Focused - Just Brawns | 50 | 37 | 37 | 13 | 13 | 0 | 0 |
| Misc - Timeline Battleground | 50 | 50 | 48 | 0 | 0 | 0 | 2 |
| Misc - Timeline Tactician | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Misc - Timeline Strategos | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| Misc - Timeline Formations | 50 | 50 | 50 | 0 | 0 | 0 | 0 |
| t0database starts | 200 | 159 | 159 | 41 | 41 | 0 | 0 |
| **All** | 1,000 | 856 | 854 | 144 | 144 | 0 | 2 |

801 mates, 55 stalemates, 135 at the cap of turns and 9 at the cap of boards, where entry 31 has 799, 55, 135 and 9.

### The two games that entry 31 leaves undecided

| Game | At its end in entry 31 | The finder there | The detector there | In this run |
| ---: | --- | --- | --- | --- |
| 252 | 134 boards, 35 timelines | a single move is a legal turn, after 10 moves tried | stops under 102,400,000 nodes | the same game to that position, then mate 2 turns later |
| 604 | 166 boards, 18 timelines | its clause search finds one, after 17 dead ends | finds one under 102,400,000 nodes (entry 31) | another game from an earlier turn on, and mate |

- **Entry 31 leaves open whether game 252's end has a legal turn. It has one.**
- **Ten retries without the finder are not enough on this search.** Played so, 604 ends in mate and 252 is undecided after 11 calls and 18 minutes. So of entry 31's 1,000 games 1 would end undecided, and entry 37's finding, that ten retries are enough, does not hold since the travel fix.
- **The finder works below the root.** 33 of the 42,571 searches asked the root's detector, and its first call answered every one. In game 252 the turn comes from a node of the search before, which the next root finds in the table.

### What it does not show

Strength with the finder on. The finder asked before the detector, on this search. The games once the mate check and the rule for loops are in. The seconds of the games sum to 11,445, for scale only.

## 39. The 1,000 games on the search as it stands, the turn finder on by default: none ends undecided (2027-01-01)

Entry 38's games again by the self-play tool's own settings, after the owner had the turn finder turned on (`docs/gates/G1c-selfplay-review.md`, ruling 1): the finder asked once a detector has stopped, and four root retries. **856 games end in a verdict, 144 at the cap, none undecided and none with a fault. So NM16's self-play clause is met by the search as it stands.** NM16 as a whole is not: its first clause finds 463 of 475 mates in one (entry 31).

- **Machine:** entry 33's, not quiet: test suites and the check list ran beside the first third.
- **The tool:** `fractal-selfplay` by g++ 13.3.0 in Release, from `f5c0339` with the change uncommitted. The change is the commit `e931bbc`: `include/fractal/search.hpp` and `src/search.cpp` have the same git blobs there as in the build that played.
- **Settings:** the tool's defaults.

  ```
  fractal-selfplay --records build/t0db --no-recheck --jobs 4 --journal run.journal --progress --commit "..." --machine "..." > run.txt
  ```

- **One run, never stopped,** in 3,156 s on four cores. `--combine` took its output: every record was played again and agrees with its line.

```
checksum 6669196576172761570 over 1000 games (0 to 999)
slice checksum 16925465164101564386 over 40 games (every 25th)
second check: 361 verdicts agreed by the naive detector, 539 left undecided (the lines of 1000 of 1000 games say)
memory ceiling: 0 generators, 0 detector calls and 0 checks of a verdict stopped by it (the lines of 1000 of 1000 games say)
nm16: 1000 of 1000 games: 856 verdicts, 144 at the cap, 0 undecided, 0 faults: every game played ended in a verdict or at the cap
```

**All 1,000 records are entry 38's,** which were played at ten retries, and the slice's checksum is the pin's. So entry 38's tables are this run's too.

**What it does not show.** Strength with the finder on. The games once the mate check and the rule for loops are in: those change games, so the 1,000 are played again on the finished search.

## 40. NM16's two counts with a mate check at the root, and what the check costs (2027-01-01)

Both counts on the default search of `phase-1c-mate-check`: entry 31's search with THE ROOT'S MATE CHECK on (`docs/gates/G1c-mate-check.md`). Earlier that day both were made on entry 30's search with the check; those stand beside them here. The games start where entries 29 to 31's did. Neither count reads a clock, so no figure but the seconds depends on the machine.

- **Machine:** the desktop, Ryzen 9 9900X (12 cores, 24 threads), 31 GB, Windows 11, the AVX-512 path. **Not quiet:** other sessions' tests and matches ran beside it.
- **The tools:** MSYS2 ucrt64 g++ 16.2.0, Release, warnings as errors. Copies were run: `fractal-searchcheck` SHA-256 `3c3ae71bd17c247a91d80690aed251cbbf6062e6bcbd825c3fffa11b068a88cb`, `fractal-selfplay` `5239ed9830991f1e7d2714f05a9e4b683c7c77a6b5c19e217a63981dd9bbf135`.
- **Commit:** the merge of `9d73e3c` into `60e3cf9`, before it was committed. The earlier runs: the search of `2f67060`.
- **Settings:** the defaults of both tools; the games with `--no-recheck`, and each undecided one played alone afterwards with the recheck on.
- **When:** 1 January 2027, Sydney time: the mates 13:27:35 to 14:04:00, the games 13:27:35 to 13:41:39.
- **Commands,** from the repository's root:

  ```
  fractal-searchcheck --mates start --records build/t0db --jobs 8 --times FILE
  fractal-selfplay --games A..B --records build/t0db --no-recheck --commit "..." --machine "..."     (forty ranges of 25, eight at once)
  fractal-selfplay --combine 0..24.txt 25..49.txt ... 975..999.txt
  ```

### Mates in one at depth one

```
examined: 15371
with a mate in one (the enumeration's witness): 475
found at depth one: 475
missed: 0
false mates: 0 (where no legal turn mates: 0; whose turn does not replay or mate: 0)
no mate in one, none claimed: 14387
undecided: 509 (the enumeration's budget: 508; a detector's budget: 1; the search's turn: 0; of them, the search's mate confirmed by replay and detector: 41)
the search's mates judged again by a turn generator run to its end: 516 confirmed (379 of them by the naive detector too, which shares no search with it), 0 refuted, 0 not finished within the enumeration's budget
checksum over (class, existence, turns, detector calls, the search's claim) of every position in order: 16208580811598138994
findings: 0
```

| | Entry 30's search | With the check | Entry 31's search | With the check |
| --- | ---: | ---: | ---: | ---: |
| Found, of the 475 that the enumeration knows | 463 | 475 | 463 | 475 |
| Claims confirmed at the 509 it can't decide | 38 | 41 | 38 | 41 |
| Checksum | 18235821755153974755 | 16208580811598138994 | not run whole | 16208580811598138994 |

453 of the 516 claims are the check's. Between the two searches with the check, no claim differs. The enumeration's verdict and its count of turns are entry 30's at all 15,371 positions.

### The 1,000 games

```
checksum 14398498922796919244 over 1000 games (0 to 999)
slice checksum 428742246481572561 over 40 games (every 25th)
nm16: 1000 of 1000 games: 859 verdicts, 139 at the cap, 2 undecided, 0 faults: the whole run; NOT MET
undecided: game 252 (game 252 nodes 333 | source set-up Misc - Timeline Battleground)
undecided: game 604 (game 604 nodes 333 | source set-up Misc - Timeline Battleground)
```

| Games | Mate | Stalemate | Board cap | Turn cap | Undecided | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 to 15 (set-up starts, 300 nodes) | 10 | 1 | 0 | 5 | 0 | 16 |
| 16 to 799 (set-ups with an opening) | 638 | 48 | 3 | 93 | 2 | 784 |
| 800 to 999 (t0database starts) | 161 | 1 | 1 | 37 | 0 | 200 |
| **All** | 809 | 50 | 4 | 135 | 2 | 1,000 |
| Entry 31's search | 799 | 55 | 9 | 135 | 2 | 1,000 |
| Entry 30's search with the check | 823 | 37 | 5 | 134 | 1 | 1,000 |
| Entry 30's search | 816 | 41 | 7 | 134 | 2 | 1,000 |

859 end in a verdict, where 854 did without the check; 139 at the cap, where 144 did; and 2 undecided, where 2 did. 809 end in mate, where 799 did, and 50 in stalemate, where 55 did. No game had a fault. **So the clause is not met, by two games: game 252, where the detector decides nothing within 102,400,000 nodes either; game 604, where the detector finds a legal turn when it is given more nodes.**

### The undecided games

| Game | Start | N | Opening | Engine turns | T | Boards | Timelines | Alone, with the recheck on (the detector under 102,400,000 nodes) |
| ---: | --- | ---: | --- | ---: | ---: | ---: | ---: | --- |
| 252 | set-up Misc - Timeline Battleground | 333 | 7 of 7 | 1 | 8 | 134 | 35 | Stopped too, by its budget |
| 604 | set-up Misc - Timeline Battleground | 333 | 4 of 6 | 10 | 14 | 166 | 18 | A legal turn exists |
| 556 | set-up Misc - Timeline Battleground | 258 | 4 of 6 | 8 | 12 | 143 | 16 | A legal turn exists, on entry 30's search with the check |

### What the check costs

A scratch program ran the check alone, with no limit on the whole of it, at the 15,371 start positions and at the 1,902 turn starts of NM16's every 25th game. What it spent is one for each move played, plus the detector's nodes.

| Turn starts | Median | 90% | 99% | 99.9% | Most |
| --- | ---: | ---: | ---: | ---: | ---: |
| Start positions with no mate found (14,917): spent | 109 | 345 | 1,672 | 8,843 | 19,091 |
| Start positions with a mate found (454): spent | 267 | 2,745 | 15,305 | 210,458 | 210,458 |
| Self-play with no mate found (1,881): spent | 33 | 178 | 689 | 4,643 | 7,102 |

The time, in microseconds: the least of five runs at each position, with the limits as built.

| Turn starts | Median | 90% | 99% | 99.9% | Most | Mean |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Start positions, no mate (14,917) | 62 | 159 | 610 | 3,769 | 37,732 | 103 |
| Start positions, a mate (453) | 94 | 922 | 24,985 | 96,438 | 96,438 | 1,148 |
| Start position at the limit (1) | 320,688 | 320,688 | 320,688 | 320,688 | 320,688 | 320,688 |
| Self-play, no mate (1,881) | 32 | 101 | 569 | 2,301 | 3,227 | 62 |
| Self-play, a mate (21) | 45 | 475 | 1,115 | 1,115 | 1,115 | 167 |

At the 1,881 self-play positions a search of 300 nodes with the check off took 40,332 at the median, 109,124 at 90% and 102,205 on average, so the check is 0.06% of the two together.

All 454 mates were confirmed by a turn generator run to its end, in at most 10,808 nodes. 429 of them are among the 475 that the enumeration knows, and 25 are at positions that it can't decide.

### A match, the check on against off

A scratch match, not a test under §12.3: each search against itself with the check off, one thread and 300 nodes a turn each, both sides with the engine's own budgets and the bootstrap net. 400 turn starts of the start games, each played twice with the colours exchanged. A game ends at a proven mate, at mate or stalemate, or as a draw at 200 turns or 150 boards.

| Search | Won | Lost | Drawn | Elo (95%, by pairs) |
| --- | ---: | ---: | ---: | ---: |
| Entry 30's | 374 | 231 | 195 | +62.8 (50.0 to 75.7) |
| Entry 31's | 353 | 259 | 188 | +41.0 (30.6 to 51.5) |

The two sides play the same moves until the check finds a mate that the other search misses, so this shows the size of the gain.

## 41. The 1,000 games with the mate check and the turn finder together: none ends undecided (2027-01-01)

Entry 40's 1,000 games again on the merge of `phase-1c-search` at `c60bdf2` into this branch, where the turn finder is asked once a detector has stopped (entry 39). **861 games end in a verdict, 139 at the cap, none undecided and none with a fault. So NM16's self-play clause is met with both in.** Entry 40, the mate check without the finder, has 859, 139 and 2. Entry 39, the finder without the check, has 856, 144 and 0.

- **Machine:** entry 33's, Linux, g++ 13.3.0, Release. Not quiet: the test suite ran beside it.
- **The tool:** `fractal-selfplay` at `a521f86`, the merge. An unchanged build, and the tool's defaults.

  ```
  fractal-selfplay --records build/t0db --no-recheck --jobs 3 --journal run.journal --progress --commit a521f86 --machine "..." > run.txt
  ```

- **One run, never stopped,** in 2,543 s. `--combine` took its output: every record was played again and agrees with its line.

```
checksum 10550619709486778779 over 1000 games (0 to 999)
slice checksum 428742246481572561 over 40 games (every 25th)
second check: 568 verdicts agreed by the naive detector, 337 left undecided (the lines of 1000 of 1000 games say)
memory ceiling: 0 generators, 0 detector calls and 0 checks of a verdict stopped by it (the lines of 1000 of 1000 games say)
nm16: 1000 of 1000 games: 861 verdicts, 139 at the cap, 0 undecided, 0 faults: every game played ended in a verdict or at the cap
```

**The slice's checksum is entry 40's and the pin's,** so the finder changes none of its forty games here either.

| Games | Mate | Stalemate | Board cap | Turn cap | Undecided | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| The mate check and the finder | 811 | 50 | 4 | 135 | 0 | 1,000 |
| The mate check alone (entry 40) | 809 | 50 | 4 | 135 | 2 | 1,000 |
| The finder alone (entry 39) | 801 | 55 | 9 | 135 | 0 | 1,000 |

**Games 252 and 604, which entry 40 leaves undecided, both end in mate.** 15 of the 40,322 searches asked the root's detector, none of them twice.

### Mates in one, on the same search

`fractal-searchcheck --mates start --records build/t0db --jobs 3`, whole, from the same build and on the same machine:

```
examined: 15371
with a mate in one (the enumeration's witness): 475
found at depth one: 475
missed: 0
false mates: 0 (where no legal turn mates: 0; whose turn does not replay or mate: 0)
no mate in one, none claimed: 14387
undecided: 509 (the enumeration's budget: 508; a detector's budget: 1; the search's turn: 0; of them, the search's mate confirmed by replay and detector: 41)
the search's mates judged again by a turn generator run to its end: 516 confirmed (379 of them by the naive detector too, which shares no search with it), 0 refuted, 0 not finished within the enumeration's budget
checksum over (class, existence, turns, detector calls, the search's claim) of every position in order: 16208580811598138994
findings: 0
```

**Entry 40's checksum, 16208580811598138994:** the same claim at every one of the 15,371 positions. So the turn finder changes none of them, and 475 of the 475 mates in one that the enumeration knows are found on the search that plays the games above.

### What it does not show

Strength with both in. The games with the rule for loops, which is ruled and not in: 135 of the 139 games at the cap stop at the cap of turns.


## 42. A search with the relation scan, the quicker evaluation and the programs' own allocator (2027-01-01)

The search of `phase-1c-search` at `9d73e3c` against the same search with the three changes of `docs/gates/G1c-safe-speedups.md`. Every search counted the same nodes and evaluations and gave the same value.

- **Machine:** the desktop, Ryzen 9 9900X (12 cores, 24 threads), 31 GB, Windows 11, the AVX-512 path. **Not quiet:** other sessions' builds and tests ran beside it.
- **Build:** GNU g++ 16.2.0 (MSYS2 ucrt64), Release, `-O2 -DNDEBUG`, statically linked; the kernel files with their own flags (entry 17).
- **Commit:** `9d73e3c` with the changes uncommitted.
- **Method:** 300 nodes a search, one thread, the bootstrap net. The builds search each position in turn, the order moving with each round. A search's cost is the least of its rounds, in the thread's own cycles. Intervals are 95%, from 2,000 draws of whole games. The timing program is a scratch tool (`build/prototypes-2026-12-31/carry-and-speed/tools/nbuilds.py`, git-ignored).

| Sample | Searches | Scan and evaluation | And the allocator | Median search | The old build twice |
| --- | ---: | ---: | ---: | ---: | ---: |
| Human positions under 50 boards, 3 rounds | 134 | 0.496 [0.479, 0.513] | **0.482 [0.466, 0.498]** | 0.467 | 1.006 |
| Human positions of 50 to 99 boards, 2 rounds | 24 | 0.593 [0.538, 0.660] | **0.541 [0.490, 0.611]** | 0.524 | 1.024 |
| 40 self-play games (5 to 965 by 24), least of 2 runs, in seconds | | 0.804 | **0.755** | | |

The self-play games take 110.5 s in all before and 83.4 s after. A few wide games hold most of it, and there the turn generator, which did not change, takes most of the time.

**Evaluation's share** (`fractal-evalshare --records build/t0db --depth 2 --nodes 300 --stride 150 --passes 1 --net bootstrap --heuristics on`): under 50 boards 69.6% before and 39.5% after, over the 26 positions whose searches were not cut short. The checksum is the same, 6249662740059953052. One pass, and only 4 positions of 50 boards or more, so this is no reading of NN12's clause; entry 27's settings are.

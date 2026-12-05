# G1c: the driver

The second piece of step 8 of spec §14.2: the transposition table in the search and its hint [NA2], iterative deepening, aspiration windows and PVS [NA1], on top of the base of the search ([G1c-base-search.md](G1c-base-search.md)), whose 25 rulings the owner gave as recommended on 4 December 2026 ([G1c-rulings-2026-12-04.md](G1c-rulings-2026-12-04.md)). It has no static evaluation at interior nodes, no pruning, no null move, no killers or history, no quiescence, no clock and one thread: those are the pieces after it. It is on `phase-1c-search`, on top of `0a420dc`, under the conditions of `docs/gates/G1b.md` ruling 11 and of the delegate decision of 4 December that part c may be built and tested on the session's MacBook Air (Apple M4) rather than the desktop. **This is a draft by the builder: every figure below was measured on that machine under Apple clang 15.0.0, and the session has not yet read or rerun it.**

**Result.** The driver is built; with `SearchOptions::plain()` the search is the base's node for node, and the full driver equals plain minimax where it must and reported no false mate anywhere it was tried.

- **Plain is the base.** The base suite's six pins are unchanged under `plain()`, and `fractal-searchcheck --driver plain` prints the base's four checksums: CI's 10077710911993804378 and MEASUREMENTS entry 19's three.
- **NM15 on the driver.** With the candidate limit off, the base's 366 comparisons in four variants of the driver (1,464 searches) all equal plain minimax, every root exact and proven, and no table cut was ever from an entry deeper than asked. With the limit on, 732 comparisons give 64 proven mates and none is refuted.
- **On every t0database turn start,** 23,308 of them at depth 2 under 1,000 nodes, with both nets and the limit on, and every fourth with the limit off: the full driver returns a legal turn wherever one exists, every proven mate is a checkmate by the detector, no packed word is shared by two moves of one turn start, and no table cut was from a deeper entry. Findings 0 in every run. Deeper, at depth 4 under 5,000 nodes with the bootstrap net, the same on every turn start: 781,585 table cuts, none from a deeper entry, and 1,094 proven mates, 89 of them further than one turn, each line replayed to a checkmate.
- **30 test cases** in a new suite and one long one, besides the first builder's 15 for the table. 42 faults planted in the driver by the builder: 40 fail a case that is not a pin, and the two others are harmless (below). The first builder planted 25 in the table and the packing.
- **Three independent reviews** (below) planted 23 faults of their own: 12 failed no case, or only a pin. Six cases were added and checks added to six more, and each of the 12 now fails a case that is not a pin, as do five faults planted in the three additions and one in the tool.
- **Three additions the next pieces need:** a stop predicate that stops a search exactly as the node limit does, `Search::set_node_limit`, and each complete iteration's line in its report.
- **Fifteen rulings of the design and twenty-two further choices** are listed at the end, each with its alternative. The last, the thread-sanitiser job, is a delegate's decision.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/tt.hpp`, `src/tt.cpp` | The packed sub-move, the table, re-basing and the tag (the first builder's; unchanged by this half) |
| `include/fractal/search.hpp`, `src/search.cpp` | The probe and the store, the hint, PVS, the driver; the new options, counters, `NodeReport` fields, `IterationReport`, `RootTurn::Hint`, the shared-table constructor, `Search::clear()`; the header comment restated for a search with a table. After the reviews: the stop predicate (`SearchSeams::should_stop`), `Search::set_node_limit`, `IterationReport::line`, and the header comment's sentences on the hint's copy left unpulled (ruling 32) and the fallback's depth 0 (ruling 33) |
| `tests/search_reference.hpp` | The base's reference, positions and node checks, moved by the first builder. This half changed three things: `small_options` starts from `plain()`; `check_nodes` holds a claim at the depth it is of (`claim_depth`) and allows a turn searched with none yielded when it was the replayed hint; `same()` also compares the depth, the interrupted flag, the iteration reports (their lines included) and where the turn came from. Its header comment now says so |
| `tests/test_search_base.cpp` | Runs on `plain()`; its band cases take the hint as packed sub-moves. No case's meaning and no pin changed. Its header comment no longer says the shared code moved unchanged |
| `tests/test_search_driver.cpp` | 30 cases and one long one (24 before the reviews) |
| `tools/bench/fractal_searchcheck.cpp` | `--driver full\|plain`, `--table ENTRIES`, `--fresh on\|off`, and the new checks; check 5 (searched twice) also compares the depth, the interrupted flag, where the turn came from and the iteration reports |
| `tools/tests/test_check_search_calls.py` | One more test: every library file that holds the search or its table is on the call check's list |
| `CMakeLists.txt` | The new suite, and the comments |
| `.github/workflows/ci.yml` | In the Linux, Windows and ARM jobs, the search-check line gains `--driver plain`, and the same line with the full driver is added beside it. The thread-sanitiser job's first step leaves out the two new suites and is held to its own inventory (ruling 37) |
| `tools/run_tests.py`, `tools/tests/test_run_tests.py` | `--skip-suite FILE`: a run that leaves a suite out, held to an inventory that says so and checked against it before any test runs; 10 tests of the option (ruling 37) |
| `tools/inventory/fractal-tests-thread.tsv` | New: the thread-sanitiser job's inventory, recorded by `--write-inventory` with both `--skip-suite` options: the 14 suites that ran there before as they were, `test_search_driver.cpp` 0 passed and 30 skipped, `test_tt.cpp` 0 and 15 |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`, because two suites were added: `test_search_driver.cpp` (24, then 30 after the reviews, recorded again once for the six cases added) and `test_tt.cpp` 15. No other line moved |

- **The node, in order:** the probe, the hint, the generator, the store. A node is a PV node when its window is wider than one.
- **The probe** happens at every node of depth 1 or more, the root included. At a node that is neither a PV node nor the root, an entry at least as deep whose value is usable cuts: EXACT always, LOWER at or above beta, UPPER at or below alpha, each with the stored proven bit unchanged. A mate re-based past `kMaxPly` gives no bound; its hint is still used.
- **A table cut is not a skip,** and its claim is of the entry's depth. A deeper cut (from an entry deeper than the node, a verdict's apart) is counted. PROVEN now reads "the claim holds of a full-width value of the node to at least its depth".
- **The hint.** At the root, the driver's record of the last complete iteration's best turn; else, and below the root, the table's. A whole hint is replayed: each packed sub-move unpacked against the state as it stands, applied, then the turn submitted under the engine's check ruling. It is searched first with the full window whatever the candidate set; if it reaches beta the node builds no generator. Each turn the generator then yields is compared with the hint's child, by key and by `t5d::same_position`, before any candidate test, and the match is passed over. A hint that cannot be replayed whole goes to the scorer's band.
- **PVS.** The first turn searched gets the full window, every later one a null window, searched again at once when it lands strictly inside.
- **The store.** Every node of depth 1 or more that the node limit did not cut short, and that the table did not cut, stores its result re-based, its depth and its best turn (all of it and marked whole when it has at most three sub-moves that pack; else the first three that pack). A verdict is stored EXACT and proven at depth 255 with no turn; the unproven evaluation with no bound.
- **The driver** deepens from 1 to the depth asked on one table that persists across runs of one `Search`. From depth 4 a window of ±50 around the last complete value; a failed side is widened, its delta doubled, and opens after four failures. The outcome is the last complete iteration's, or an interrupted search's whose root held a best above its alpha, or the root's replayed hint, or the base's fallbacks. Deepening ends at a proven win or loss or at a root with no turn.
- **`plain()`** is no table, no deepening, no aspiration and no PVS: the base. `deepen` and `pvs` are test seams, not switches of play; `hint_replay` is NT3's switch.
- **The stop predicate** (`SearchSeams::should_stop`, empty by default) is the time piece's and the protocol's way to stop a search. It is polled where the node limit is tested, after it: at the entry of every node below the root, before the node is counted, and before each later root search; the first root is always entered. True stops the search by the node limit's own code, and `SearchOutcome::stopped` covers both. The calls that answered false are the nodes entered less the first root. It must be cheap. A search it stopped is as honest as one the node limit stopped (ruling 34).
- **`Search::set_node_limit`** replaces the node limit for later runs, as the engine will for each `go`; never during a run (ruling 35).
- **`IterationReport::line`** is a complete iteration's principal variation, the root's turn first, for the protocol's `info` lines; empty for an iteration cut short (ruling 36).

## How it was made

- **The design is the session's** (a brief three reviewers had tried to break). Two delegated builders built it: the first the table, the packing and the shared test header; this one the rest, from the brief, the first builder's handover and the two maps of the tree written that day.
- **It was written from spec §6 and from what is in this repository.** No other engine was opened, nothing under `oracles/third_party`, and nothing from the ideas pass of 1 December was used.
- **No copied file changed.** The table's and the hint's moves come from the engine's own move generator through its public headers.
- **The first builder's table and packing were used as built.** Nothing in them was found wrong or short.

## The table in the search

| Counter (summed over the runs named) | NM15, limit off, four variants (1,464 searches) | t0database, bootstrap net, limit on (23,308) | t0database, test net 1, limit on (23,308) |
| --- | ---: | ---: | ---: |
| Table cuts | 4,510 | 0 | 0 |
| Deeper cuts | 0 | 0 | 0 |
| Hints replayed | 4,231 | 30,533 | 49,600 |
| Hint cuts | 1,072 | 0 | 0 |
| The generator's copy of the hint passed over | 3,087 | 28,834 | 37,647 |
| Hints not met again (must be 0) | 0 | 0 | 0 |
| Nodes given a hint band | 896 | 0 | 1 |
| PVS re-searches | 4,066 | 32,761 | 205,327 |
| Aspiration fail lows / highs | 539 / 227 | 0 / 0 | 0 / 0 |

- **Where the table cuts.** From a cleared table, within one run, a cut needs an entry at least as deep as the node: the same position asked twice at one depth, as when an aspiration re-search asks the root's children again, or a verdict's entry, stored at depth 255. The NM15 figure is not split by source. At depth 2 on t0database iteration 1 stores only the root, and iteration 2's nodes one turn down find no entry of depth 1 or more, so there are no cuts there; the table serves the hint.
- **No deeper cut occurred** in any search from a cleared table: all 1,464 limit-off NM15 searches, the 732 with the limit on, every node-limit sweep and all six depth-2 t0database runs. So every claim those searches made was of exactly the depth asked, and NM15's first half holds with the table on. A case that searches to depth 3 and then to depth 2 on the same table produces 16 deeper cuts; each is counted and each claim is held to the reference at the entry's depth.
- **Mates in the table.** A mate in one stored by one search was found again through a cut by the next, as a null-window search, with Qb1-b7 first and distance 1. Planted mates 255 turns below their node, probed one ply down, gave no bound 18 times, and 20 of their turns were replayed as hints.
- **Fewer mates proven under the same node limit.** At depth 2 under 1,000 nodes the full driver proves 276 wins at distance 1 on the bootstrap run where plain proves 434 (test net 1: 218 and 388). Iteration 1 spends nodes first, so the limit more often stops iteration 2 before the mating turn is searched, and the outcome is iteration 1's. No mate is proven that is not one in either.

## NM15 on the driver

The reference is the base's plain minimax (`tests/search_reference.hpp`), sharing no code with the search. The positions and depths are the base's: 82 positions, 366 comparisons.

| Variant | Limit | Searches | Every value equal | Root exact and proven | Deeper cuts |
| --- | --- | ---: | --- | --- | ---: |
| The defaults (table, hint, PVS, deepening; aspiration from depth 4) | off | 366 | yes | yes | 0 |
| No table | off | 366 | yes | yes | 0 |
| Aspiration and the hint's replay off | off | 366 | yes | yes | 0 |
| Aspiration from depth 2, delta 10 | off | 366 | yes | yes | 0 |
| The defaults | on | 366 | 64 proven mates in the two, none refuted | | 0 |
| Aspiration from depth 2, delta 10 | on | 366 | | | 0 |

- **Every node of every search above** was held to the base's honest-bounds checks, now over table cuts, hint cuts and null windows: 286,362 proven claims with the limit off and 123,847 with it on, each true of the reference at the depth it is of.
- **Every iteration** of every limit-off search equals the reference at its own depth.
- **Every replayed hint** (4,231) was held to the generator: its turn replays to the child reported, a generator over the node with no budget yields that child, it was the node's first child, and at an exhausted node each distinct successor was searched once.
- **Every entry left in the table** under a key a node reported (8,562) agrees with the result of some node of that key that stored it, re-based, at its depth; no UPPER or EXACT entry came from a node that skipped a turn.
- **Plain and the driver agree** on all 366 with the limit off, and plain leaves all 17 of the driver's counters at 0.

## On t0database

`fractal-searchcheck` gains `--driver full|plain` (default full), `--table ENTRIES` and `--fresh on|off` (default on: the table cleared before each position, so that each search is independent of the others and the checksum can be compared). With the full driver `--depth D` deepens to D. New findings: two moves of a turn start that pack to one word; a replayed hint the generator never yielded again; an outcome from an interrupted iteration that the node limit did not stop, or that is EXACT or UPPER; a search that was not stopped whose outcome is not its last iteration's, or that ended early without a proof. The base's check that a stopped search has no upper or exact bound at the root now applies to an outcome taken from a search cut short (interrupted, or the fallback): the full driver's outcome after a later iteration is stopped is the last complete iteration's, exact and proven. With `--fresh off` nothing is searched twice. The deeper cuts are printed, with the first position where one occurred.

On this machine (below), Apple clang 15.0.0, depth 2, 1,000 nodes a search, on the code as in this report:

| Run | Driver | Positions | Findings | Search nodes | Generators built | Stopped by budget | Detector calls | Proven mates (loss at 0 + win at 1) | Checksum |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Bootstrap net, limit on | plain | 23,308 | 0 | 11,800,086 | 1,108,603 | 43 | 39 | 611 + 434 | 5524131176771300913 |
| Test net 1, limit on | plain | 23,308 | 0 | 19,122,678 | 630,100 | 60 | 59 | 611 + 388 | 7794781173325365430 |
| Test net 1, limit off, every fourth | plain | 5,827 | 0 | 5,346,917 | 65,768 | 0 | 0 | 154 + 61 | 7277671440006013630 |
| Bootstrap net, limit on | full | 23,308 | 0 | 13,055,284 | 802,129 | 0 | 0 | 611 + 276 | 8550297471691864673 |
| Test net 1, limit on | full | 23,308 | 0 | 20,239,741 | 448,237 | 0 | 0 | 611 + 218 | 14382558094335282988 |
| Test net 1, limit off, every fourth | full | 5,827 | 0 | 5,391,928 | 51,232 | 0 | 0 | 154 + 34 | 4146965724207511817 |

- **Plain prints entry 19's three checksums** and every counter of the base's table in `G1c-base-search.md`, on a different machine and compiler: the integer search is the same.
- **The full driver's counters,** besides those in the table: bootstrap net 42,118 iterations, 30,763 table hits, 32,761 re-searches, 6,926 outcomes from an interrupted iteration, 8,156 searches the node limit stopped, 39 hints outside the candidate set; test net 1 42,112 iterations, 49,797 hits, 205,327 re-searches, 15,863 interrupted, 17,471 stopped, 63 outside; the limit-off run 10,508 iterations, 48,469 re-searches. No table cut, no deeper cut, no hint cut, no hint failed or not met again, no aspiration (it starts at depth 4), no generator stopped and no detector call in any of the three. Every turn start's moves packed: 1,879,263 of them, none too wide.
- **The root's turn** was the best searched in 22,696 positions and none in 612 (611 checkmates and one stalemate) in both full runs. Plain took the first turn pulled in 3,704 and 3,450 positions where the limit cut the only iteration; the driver never did, since iteration 1's turn is always in hand.

Deeper: the full driver to depth 4 under 5,000 nodes a search, bootstrap net, limit on, every turn start (`--depth 4 --nodes 5000 --net bootstrap --limit on`):

| Positions | Findings | Search nodes | Generators built | Stopped by budget | Detector calls | Table hits | Table cuts | Deeper cuts | Hints replayed | Hint cuts | Re-searches | Iterations | Fail lows / highs | Checksum |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 23,308 | 0 | 111,142,206 | 7,630,908 | 272 | 1 | 1,331,264 | 781,585 | 0 | 544,951 | 239,551 | 88,291 | 65,155 | 2,682 / 38 | 7831904659110873203 |

- **No deeper cut in 781,585 table cuts.** Within one search no position was met at two plies at depths that would let one entry serve the other. The claims of every node were of the depth asked.
- **Proven mates:** 611 losses at distance 0, 394 wins at distance 1, and 89 further off (87 losses, 2 wins); `fractal-searchcheck` replayed each line of more than one turn to a position the detector calls checkmate.
- **The rest:** 22,052 searches the node limit stopped, 14,216 outcomes from an interrupted iteration; the 272 generator stops were all by nodes; the one detector call supplied a witness that was searched; no hint failed or was not met again; 474 hints outside the candidate set; 3,525 nodes given a band; no mate unusable after re-basing. Every turn start's moves packed. The run took 86 minutes here, under load, which is not a measurement.

## Tests

`tests/test_search_driver.cpp`, 30 cases in the default run and one long one: 24 by the builder, 6 after the reviews, and checks added to 6 of the 24. Each case is isolated. The searches use a table of 4,096 entries and an evaluator cache of 256 so that thousands of them stay quick; the pins use the default table.

| Cases | What they hold |
| --- | --- |
| NM15, two | Above: four variants with the limit off, two with it on; every node, hint and entry checked. After the reviews, every driver run checked here and in the sweeps also accounts for its counters from its node reports (nodes entered; table probes, hits and stores), holds each iteration's node count (rising; a complete one's equal to the nodes entered by its end; the last the search's) and replays every complete iteration's line from the root, turn by turn, each turn submitted (2,312 lines in the limit-off case), its last complete line the outcome's. With the limit off 4,446 table cuts were from an entry of exactly the depth asked, as a cut needs (fault 54) |
| The hint, five | Planted entries that fail the replay - words that are no move here, one move on one of two mandatory boards, one jump between two of three mandatory boards that leaves the third (the present not moved back), a7-a6 with the king in check from Qh5 - each fails, goes to the band and changes no value (8 searches). A best turn of four sub-moves on four mandatory boards is stored not whole, banded, and the turn holding its three sub-moves comes first. The root's own record of four or more sub-moves is replayed. A hint outside the candidate set (the tempting roots) is searched first and counted, 50 times. With the replay off no hint is replayed and 275 nodes take a band |
| Mates through the table, two | Above |
| A stopped generator after the hint, one | 41 positions whose generator cannot yield a turn under a budget of one node plus the move count: the root searches its planted hint, skips, returns at most LOWER, proves no loss, asks no detector; with the node limit inside the hint's search the outcome's turn is the hint, `RootTurn::Hint`, legal |
| PVS and the table's bounds, three | 56 re-searches, 36 of them null windows that failed high on a planted false bound and whose re-search failed low, values still the reference's. Planted UPPER at +30,000 and LOWER at -30,000 do not cut (16 searches), and each search probed a planted entry at a null-window child, a node that could cut. The node limit inside a root re-search, 33 times in 62 limits: the first result taken (the root's best is the null window's worth, read from the logged child), the root at most LOWER |
| Deepening under node limits, one and a long one | 213 limits over four positions, limit on and off: a legal turn every time, no loss proven by a stopped search, no win refuted, no interrupted result exact or upper, 122 interrupted outcomes each from a root whose best was above its alpha; nothing stored by a node cut short; two new searches and one cleared search give the same outcome, iterations, counters and table hash. The limit fell inside a hint's search 38 times, a PVS re-search 22, an aspiration re-search 113 |
| Aspiration, five | Windows of delta 1, 3 and 5 with 0 to 4 widenings, and at the clamp: 690 searches, 564 fail lows and 306 fail highs, every value the reference's, none at the clamp. Under node limits, 68 searches cut short in a root that had failed low take the last complete iteration. The options out of range are refused. After the reviews: the widening schedule, 1,534 root windows of three schedules (delta 1 with 0 and 2 widenings, delta 2 with 1) each equal to the one the reference's values give, 145 iterations widening a side twice or more and 290 opening a side after its widenings; and a value on its window's edge, the delta set to the distance between the reference's values at d - 1 and d, so the root returns exactly on lo (94 searches) or hi (43), fails there and ends EXACT, and under 1,224 node limits 173 roots cut short with a best equal to their alpha give the outcome no turn |
| A persistent table, three | Three short games played by one search each (217 turns): every turn legal, the four proven mates held to the reference and each line replayed to a position the depth-first detector calls checkmate under 10,000,000 nodes (the check where the tree is too large for the reference), the same from a new search, a turn whenever one exists under node limits of 1, 3, 10, 40 and 150. 0 deeper cuts occurred in those games. A search to depth 3 then 2 on one table: 16 deeper cuts, each counted, each claim held at the entry's depth. Each run advances the table's generation (0, 1, 2; `clear()` back to 0), and a second run's stores replace the first run's deeper entries: 42 planted LOWER entries of depth 200 replaced by a LOWER or UPPER bound in 6 second runs |
| Determinism, one | 112 searches compared from a cleared table and on both kernel paths of this machine (scalar and NEON), the table's contents included |
| The calls it may make, one | `in_check` 23 times and the detector 95 times, each where the base allowed; 1,733 table and hint cuts asked neither |
| Who may share a table, one | A second search with another net, candidate limit, any of the four budgets (the generator's nodes and positions, the detector's nodes and positions), or relation scope is refused; the node limit, the window and the cache may differ; `clear()` empties and binds again |
| Plain is the base, one | Above |
| The stop predicate and the node limit set between runs, three | For every count n over the node-limit sweep's cases (every n up to 400 nodes, else about 200 of them), a predicate that answers true once it has answered false n - 1 times gives the outcome, every counter and the table word for word of the node limit n: 1,163 searches, 1,155 of them stopped (685 interrupted outcomes, 8 fallbacks), each also held to every check of a driver's run and to the rules of a stopped outcome. A predicate always false changes nothing and is called once a node entered but the first root (56 searches, with and without a node limit); one true at once is the node limit 1, its turn legal, its result proving nothing (78 positions; 4 with no legal turn give their verdict). `set_node_limit` on a search run before and cleared equals a new search made with that limit (20 runs) |
| Pins, one | Value, line, nodes and depth at depth 3 for the base's six positions, under the default options with a cache of 256, recorded from this implementation on 4 December 2026: the same values and lines as the base's pins, in 144, 244, 504, 631, 92 and 1,604 nodes (the base: 180, 263, 466, 3,041, 1,062 and 1,396). The mate in one ends at depth 2, at the proven win |

## Faults planted

Each planted alone in `src/search.cpp`, the suite rebuilt and the driver's 24 cases run, the file restored and its SHA-256 checked after each (a scratch script outside the tree). The first builder planted 25 in `src/tt.cpp` (the check word not tested or a plain XOR, the occupied bit not tested, the branching flag or the promotion kind left out of the packing, an unpack that takes the piece's first move or does not clear its scratch, mates not re-based, a table shared across nets accepted, and the rest): 24 fail a `tt_` case and one is harmless; they are in that builder's handover and are not repeated here.

| # | Fault | Caught by, besides the pin |
| ---: | --- | --- |
| 1 | A table cut at a PV node | NM15 limit off; NM15 limit on; replay off; the mate through the table; and 3 more |
| 2 | A cut from an entry shallower than asked | NM15 limit off; NM15 limit on; the hint outside the candidates; replay off; and 3 more |
| 3 | A LOWER entry used as EXACT | NM15 limit off; NM15 limit on; replay off; the node-limit sweep; and 2 more |
| 4 | An UPPER entry used above alpha | The bounds that must not cut |
| 5 | A mate not re-based at store | NM15 limit off; NM15 limit on; replay off; the mate through the table; and 2 more |
| 6 | A mate not re-based at probe | NM15 limit off; NM15 limit on; the mate through the table; mates past kMaxPly; and 2 more |
| 7 | A re-based mate past kMaxPly used | Mates past kMaxPly |
| 8 | An EXACT stored after a skip | NM15 limit on; the hint outside the candidates; replay off; the node-limit sweep |
| 9 | A store from an aborted node | PVS under the node limit; the node-limit sweep |
| 10 | The proven bit set on every store | NM15 limit on; the hint outside the candidates; replay off |
| 11 | The proven bit dropped on a hit | NM15 limit off; NM15 limit on; the mate through the table; the node-limit sweep; and 1 more |
| 12 | A hint replayed without the submission test | The planted hints |
| 13 | The replayed hint searched again when the generator yields it | NM15 limit off; NM15 limit on; the hint outside the candidates; the mate through the table; and 4 more |
| 14 | The first yielded turn passed over as the hint without comparing | NM15 limit off; NM15 limit on; the hint outside the candidates; mates past kMaxPly; and 4 more |
| 15 | The hint compared by key alone | Not caught: harmless (below) |
| 16 | The candidate test run before the hint is recognised | Not caught: harmless (below) |
| 17 | A stopped generator after a hint not counted as a skip | The stopped generator after the hint |
| 18 | A cut-off counted as a skip | NM15 limit off; NM15 limit on; mates past kMaxPly; PVS, high then low; and 4 more |
| 19 | A table cut reported as a skip | NM15 limit off; NM15 limit on; replay off; the mate through the table; and 5 more |
| 20 | A hint cut typed EXACT | NM15 limit off; NM15 limit on; the hint outside the candidates; mates past kMaxPly; and 3 more |
| 21 | The root's hint not recorded as its fallback turn | The stopped generator after the hint |
| 22 | Both PVS results taken | NM15 limit off; NM15 limit on; the hint outside the candidates; mates past kMaxPly; and 5 more |
| 23 | No re-search after a null-window fail high | NM15 limit off; PVS, high then low; PVS under the node limit; the node-limit sweep; and 2 more |
| 24 | A null window on the first turn | The bounds that must not cut |
| 25 | A null window on the replayed hint | NM15 limit off; aspiration; plain is the base |
| 26 | An aspiration fail low taken as the iteration's value | NM15 limit off; aspiration; aspiration under node limits |
| 27 | An aspiration fail high taken as the iteration's value | NM15 limit off; aspiration |
| 28 | The aspiration window not clamped | Aspiration |
| 29 | A stopped search's interrupted result typed EXACT | PVS under the node limit; the node-limit sweep |
| 30 | A fail-low root's turn taken as the outcome's | The node-limit sweep; aspiration under node limits |
| 31 | A partial hint replayed as if whole | The four-board band |
| 32 | A verdict stored without re-basing | NM15 limit off; NM15 limit on; the mate through the table; the node-limit sweep; and 1 more |
| 33 | A deeper cut not counted | The deeper cuts |
| 34 | A table shared across nets accepted (the search does not bind it) | The shared table |
| 35 | Deepening ends at any proven result | NM15 limit off; NM15 limit on; the hint outside the candidates; replay off; and 7 more |
| 36 | An interrupted iteration's turn never taken | The node-limit sweep |
| 37 | A later root entered past the node limit | The node-limit sweep |
| 38 | The hint band not given to the scorer | The four-board band |
| 39 | The root's own record not replayed (the table's hint at the root) | The root's own record |
| 40 | A best turn of more than three sub-moves stored as whole | The four-board band |
| 41 | Clear() does not bind a shared table again | The shared table |
| 42 | A verdict's entry counted as a deeper cut | NM15 limit off; NM15 limit on |
| 43 | `run()` does not advance the table's generation (the tests review's M01) | The generation case |
| 44 | `Search::tag()` leaves out the detector's nodes (M02) | The shared table |
| 45 | `Search::tag()` leaves out the generator's positions held (M21) | The shared table |
| 46 | A re-search cut short takes the aborted second result (M07) | PVS under the node limit |
| 47 | An aspiration root fails low only below its alpha (M03) | The value on the window's edge |
| 48 | An aspiration root fails high only above its beta (M04) | The value on the window's edge |
| 49 | An interrupted outcome from a root whose best equals its alpha (M06) | The value on the window's edge |
| 50 | The failed lower side's delta not doubled (M10) | The widening schedule |
| 51 | The lower side opened one failure late (M19) | The widening schedule |
| 52 | An iteration's node count not recorded (M17) | NM15 limit off (the counts every driver run is held to) |
| 53 | A store not counted (M08) | NM15 limit off (the same) |
| 54 | A table cut needs an entry strictly deeper than asked (M13) | NM15 limit off (cuts from an entry of exactly the depth asked occur); before, the pins alone |
| 55 | The probe made only at PV nodes | The bounds that must not cut (the planted entries probed where they could cut) |
| 56 | The stop predicate not polled before a later root | The stop predicate equals the node limit; the predicate always false |
| 57 | The stop predicate polled after the node is counted | The stop predicate equals the node limit |
| 58 | A stopped search's interrupted outcome typed EXACT | The stop predicate equals the node limit (its own checks of a stopped outcome) |
| 59 | A complete iteration's line not recorded | NM15 limit off (the lines every driver run is held to) |
| 60 | An iteration's report not the same in two searches of one position (a counter kept across searches added to its node count) | `fractal-searchcheck`, CI's full-driver line: "findings: 1", "the same search twice differs in the iteration reports" |

- **The first pass left six faults uncaught or unbuilt,** and cases were added for four: no case had an honest bound above alpha (or below beta) at a node that may cut, so "the bounds that must not cut" plants them (4); the store check compared an entry with what its node said it stored, and now also with the node's result (10); "a cut-off counted as a skip" is caught by a node check added for it, that with the candidate limit off a cut-off never skips (18); "the root's own record" is a case of its own (39). A null window on the first turn (24) was caught only by the pins until the planted-bounds case. Three plants (5, 33, 42) first failed to build because they left a variable unused under `-Werror`, and were planted again with it marked unused.
- **Fault 15, the hint recognised by key alone, is harmless** short of a 64-bit collision: two different positions with one key. `t5d::same_position` differs from the key only there (it ignores a timeline's origin, as the key does), so no test position can tell them apart. The comparison stays because it is free where the key is not trusted (ruling 2).
- **Faults 43 to 59 were planted after the reviews,** each alone in `src/search.cpp`, `fractal-tests` rebuilt and the case named run, the file restored and its SHA-256 checked after each (a scratch script outside the tree). Only the case named was run, so other cases may catch them too. Faults 43 to 54 are the twelve of the tests review that no case caught but a pin, each planted as that review planted it; 50 and 51 were also planted on both sides at once and fail the same case. Fault 55 stands for the planted-bounds case's new check; 56 to 59 are the additions'. Fault 60 is the tool's: check 5 (searched twice) catches it only through the comparison of the iteration reports added after the reviews, and the tool exited 1. After fault 60 the tree was rebuilt whole, and `git diff --stat` showed only the intended changes.
- **Fault 16, the candidate test before the hint, is harmless to every claim.** The hint's copy reaches the candidate test only when it plays a quiet move on an optional board, and such a turn comes after every candidate; by then the bound test at the top of the loop has nearly always stopped the node. Where it has not, the fault passes over the copy as a non-candidate and stops, setting a skip: the node returns LOWER where it could have returned its exact value. It can weaken a bound and never makes a false one, and the copy is never searched twice either way.

## What it costs

Timings here are this machine's, under load from other agents' builds, and are for scale only; none is a measurement.

- **Fractal's suite** took 97.6 s in the saved run that recorded the inventory before the reviews (274 cases), and 251.2 s in the saved run that recorded it after them (280 cases), with other agents' builds and runs on the machine; the new suite's 24 cases took 43 s of a run alone before the reviews. The six cases added after them took, each run alone and under load, 0.7 s (the generation), 3.8 s (the widening schedule), 17.2 s (the value on the window's edge), 4.6 s (the predicate against the node limit), 8.0 s (the predicate always false or true at once) and 0.2 s (`set_node_limit`); the checks added to every driver run add to the cases that make one. The base report gave 31 s for the suite on the desktop before this piece. The long case takes 9 s. The address and undefined-behaviour job runs the default suite on both kernel paths, so it grows with it: 19 min 51 s on `0a420dc` (run 47307165261), against a cap of 60. The thread job took 36 min 43 s on that run, 23 min 33 s of it Fractal's suite; with this piece's two suites it was estimated at about 70 minutes, past its cap, so it leaves them out (ruling 37). CI will show what both take now.
- **The CI step** is now two: `--driver plain` and the full driver, each about 16 s here on 467 positions when the review ran them; after the reviews, three runs each took 13.9 to 49.2 s and 11.8 to 49.7 s under load (`docs/MEASUREMENTS.md` entry 20). The full driver clears a table of 262,144 entries (10 MB) before each position.
- **A table of the default size** is 262,144 entries of 40 bytes, 10 MB a search. The tests use 4,096 entries.

## A correction to the base's proof typing

Made on 5 December 2026, after the reviews, on `phase-1c-search` at `3935ee1`, on the MacBook Air under Apple clang 15.0.0 (clang-1500.1.0.2.5), Release, warnings as errors. It changes the base's proof typing, so it holds for `plain()` and the full driver alike; it has no switch.

**What was wrong: a proven win dropped, nothing false claimed.** At the end of a node the window types the bound: EXACT when alpha < best < beta. EXACT is proven only when both halves are: the best turn proven worth at least its value (`lower_support`) and every turn proven worth at most its value (`upper_ok`). Then "an unproven score is never a mate" replaced an unproven mate score by ±32,000 with bound NONE. So a node that was not cut off, held a turn proven to mate, and had one sibling not proven at most (a child the candidate limit cut short, whose own lower bound rested on grandchildren cut short in turn) returned +32,000, NONE, unproven. The win it had proven was dropped: the driver's early end never fired, and the protocol would print no mate. The mirror held for a loss: a node every turn of which was proven to lose, whose best turn's loss was proven only as a bound, returned -32,000, NONE.

**The change.** Where the window types the bound EXACT and the exact claim is not proven, the node keeps the half it proved, before the "never a mate" rule:

- a mating score (at least `kMateLeast`) with `lower_support`: (value, LOWER, proven), a win (`proves_win`);
- a mated score (at most `-kMateLeast`) with `upper_ok` and no skip: (value, UPPER, proven), a loss (`proves_loss`). With a skip the bound is already LOWER or NONE, and the rule that a node that skipped never proves a loss applies first.

A value that is not a mate score keeps EXACT, not proven. This is ruling 21 of the base ("a complete node may carry a proven mate score as the weak bound") applied at the node that found the mate. It is sound by the header comment's own definitions: the LOWER claim rests only on `lower_support`, the UPPER claim only on `upper_ok` with no skip, which are exactly the conditions "Results" gives for each half, so nothing is claimed that those rules did not already prove. The typing moved, unchanged but for these two lines, into a function of its own, `fractal::node_result(best, alpha, beta, skipped, lower_support, upper_ok)`, which `Search::node` calls and a test holds case by case. `include/fractal/search.hpp`'s "Results" says so.

**The table and the driver, read and tested.** A node may now store (mating score, LOWER, proven) where it stored (32,000, NONE, unproven). The store's form checks (`src/tt.cpp`, `check_form` and `decode`) refuse a mate score only with the proven bit clear, and a proven result only with bound NONE: this entry passes both. Re-basing reads the value alone, whatever the bound. A later probe uses it under the existing rules: a LOWER entry cuts only at or above beta, at a node that is neither a PV node nor the root. Nothing in `tt.hpp` or `src/tt.cpp` changed. `Search::run` ends deepening at a complete iteration whose result proves a win or a loss; a root whose window was open returns a mate score strictly inside it, so such an iteration is complete, and its outcome is that iteration's result, line and turn. A case holds all of this (below). With aspiration, the last complete value being a mate score already opens the window; a root that fails high on a narrow window widens until the window opens, then returns its mate inside it (the same case, with aspiration from depth 2). The mate guard and widening read the best value, not the result, and did not change.

**Measured** with `fractal-searchcheck --records build/t0db --stride 40 --nodes 200000 --net test:1 --driver plain` (583 turn starts), test net 1, the candidate limit on:

| Depth | Proven wins at distance 1, before | After | Searches the node limit stopped, before / after | Checksum before | Checksum after |
| ---: | ---: | ---: | --- | --- | --- |
| 2 | 21 | 21 | 64 / 64 | 14381645264871036570 | 14381645264871036570 |
| 3 | 4 | 15 | 269 / 269 | 14465281640615173846 | 3858337019429769759 |

- **At depth 2 nothing moved:** the same 21 wins, every counter and the checksum. Each sibling of a mating turn has only leaves below it there, so it is proven at most even where the limit cuts it short.
- **At depth 3 the proven wins at distance 1 rose from 4 to 15,** and the proven losses further off than distance 0 from 3 to 6; every counter (nodes, cut-offs, candidate stops, the node limit's stops) is the same before and after, so only the results' value, bound and proven bit moved, and the checksum with them. "findings: 0" both times: every proven mate the tool saw is a checkmate by the detector. The 6 still missing against depth 2 were not traced one by one; the node limit stopped 269 searches at depth 3 against 64 at depth 2, and a search it stopped proves a win only from what it searched.
- **Against the brief:** it quoted 5 wins and 227 stopped searches at depth 3 on the committed base (`0a420dc`), against 4 and 269 here. The session traced it to its own brief: the run those figures came from had `--net bootstrap`, and the brief called that "the test net". The two runs used different nets, so their counts are not comparable, and nothing in the tree is at fault. The session then ran the changed code with that net (`--depth 3 --nodes 200000 --stride 40 --net bootstrap --driver plain`): 227 searches stopped by the node limit, the brief's count exactly, and 17 wins proven at distance 1 where the brief's run on the committed base had 5; "findings: 0".
- Each run took about 28 minutes at depth 2 and 90 at depth 3 here, two at once, under load: for scale only.

**Pins and checksums.** No pin moved and no checksum CI holds moved, so nothing was recorded again.

- The base's six pins (`search_pins_value_line_and_nodes_at_depth_three`, under `plain()`) and the driver's six (`driver_pins_value_line_nodes_and_depth_at_depth_three`) print the values, lines, node counts and depths they printed before. Neither checks a bound, and no pinned root had a sibling unproven at most: the mate in one has one board, so no node below it is cut short.
- CI's two lines (`--depth 2 --nodes 1000 --stride 50 --net test:1`): `--driver plain` 10077710911993804378 before and after, the full driver 1885327506247645378 before and after, "findings: 0", every counter the same. At depth 2 each sibling of a mating turn has only leaves below it, so it is proven at most even where the limit cuts it short, and no root drops a win.
- `docs/MEASUREMENTS.md` entries 19 and 20 are not edited.

**Tests.** Three cases and one long one in `tests/test_search_base.cpp` (section 10), two and one long one in `tests/test_search_driver.cpp` (section 15); `tests/search_reference.hpp` gains the position and the seams they share, and `check_nodes` a ply from which claims are held to the reference (default 0, every claim, as before).

| Case | What it holds |
| --- | --- |
| `search_proof_typing_node_result_case_by_case` | 24 cases by hand (each half kept, each half's support required, skips, a mate at its window's edge, the least mate scores, non-mate values at and inside the clamp), then 432 results over a grid of values, windows and the three flags: no unproven mate, no proven NONE, nothing EXACT or UPPER after a skip, no loss proven after a skip, each proven half with its support, every non-mate value typed by its window alone, and every proven half of a mate inside its window kept |
| `search_proof_typing_a_mate_in_one_beside_optional_boards_is_proven_at_depths_three_and_four` | A new position: the mate in one's board, with a White pawn on an optional board for White and a Black pawn on one for Black, so that the candidate limit can cut short every node below the root. `plain()`, the limit on, both nets, depths 3 and 4: the outcome proves a win at distance 1, as LOWER (the exact claim was not proven), the line's first turn is Qb1-b7 and the detector calls the result checkmate; 108 siblings were not proven at most. Every node's checks, its claims held to the reference at depth 3 (at depth 4 in the long case) |
| `search_proof_typing_a_node_all_of_whose_turns_lose_proves_the_loss_as_upper_and_never_after_a_skip` | Black to move, every Black turn lets White mate at once (proven from the generator and the detector first). Below each White node every child that has a turn returns an unproven evaluation (its generator made to throw before its first turn, its detector made to stop: the seams). Each White node returns (mating, LOWER, proven); the root (mated at ply 2, UPPER, proven), a proven loss; limit on and off, both nets, every claim held to the reference. With the root's generator made to throw when asked for a second turn, the root skips and returns (-32,000, NONE, unproven), never a loss |
| `driver_proof_typing_a_mate_in_one_beside_optional_boards_is_proven_at_depths_three_and_four` | The same position on the full driver, both nets, depths 3 and 4, deepening (it ends at depth 2, the first iteration that proves the win) and in one iteration (`deepen` off: the table, the hint, PVS): the win at distance 1 proven every time, 4 of the 8 outcomes as LOWER; every check of a driver's run, the claims against the reference at depth 3 |
| `driver_proof_typing_a_root_that_proves_its_win_as_lower_ends_deepening_there` | The mate in one, every child of the root that has a turn made to return an unproven evaluation: asked for depth 4, the driver (defaults, and aspiration from depth 2 with delta 10) ends at depth 2 with (mating at 1, LOWER, proven), two iterations, the last complete and its line the outcome's, Qb1-b7, `RootTurn::Best`; the root's last search inside its window and not cut short; the root's entry in the table (mating at 1, LOWER, proven, depth 2); every check of a driver's run. With aspiration the root failed high first |
| The two long cases | The depth-4 searches of the two position cases, every claim from two turns down held to the reference (from one turn down the reference's memo grew past 1.5 GB) |

The second case fails on the code before the change (the outcome 32,000, NONE, unproven at both depths and both nets), and so do the third (the root -32,000, EXACT, unproven, and each White node 32,000, NONE), the fourth (the four one-iteration searches) and the fifth (32,000, NONE; deepening went on to depth 4): planted by turning the new rule off, the suite rebuilt, the five cases run, `src/search.cpp` restored and its SHA-256 checked. The base's and the driver's reference checks over their own positions (NM15, honest bounds, the sweeps) pass on the changed code.

**Faults planted,** each alone in `node_result`, `fractal-tests` rebuilt and the five new cases run, the file restored and its SHA-256 checked after each (a scratch script outside the tree):

| Fault | Caught by |
| --- | --- |
| The new LOWER given without `lower_support` | The case-by-case case (12 failures) |
| The new UPPER given with a skip (returned at once, before the skip rules, whenever a mated best lies inside the window with `upper_ok`) | The case-by-case case (16); the losing node's case, its root after a skip (16) |
| The new UPPER given without `upper_ok` | The case-by-case case (12) |
| The rule applied to a value that is not a mate (each half kept for any positive or negative value) | The case-by-case case (14) |

- **The first fault cannot happen in a search,** only in `node_result` called directly: a mating best at a node whose window types it EXACT comes from a child that returned a mated score, which is always proven, and EXACT or UPPER unless the child's window lay at or below that mated score, when the parent's best could not lie inside its own window. So `lower_support` holds wherever the rule can apply, and only the case that calls the function catches the fault. The fourth claims nothing false either (each half it keeps is supported): it is caught because the case holds a non-mate value to its window's typing.


**Checks,** on the tree as left, under Apple clang 15.0.0 (clang-1500.1.0.2.5) on the MacBook Air:

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, warnings as errors |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_search_base.cpp 27 0 0", "test_search_driver.cpp 32 0 0", "total 292 0 0"; "inventory: 17 suites as recorded (fractal-tests.tsv)", after the inventory was recorded again once by `--write-inventory` (it had reported "test_search_base.cpp: recorded 24 passed, 0 skipped; this run 27 passed" and "test_search_driver.cpp: recorded 30 passed, 0 skipped; this run 32 passed"; the diff is those two lines) |
| The thread job's line, without the sanitiser | "test_search_base.cpp 27 0 0", "test_search_driver.cpp 0 0 32", "total 245 0 47"; "inventory: 17 suites as recorded (fractal-tests-thread.tsv)", after it was recorded again by its own command with both `--skip-suite` options (the diff: `test_search_base.cpp` 24 to 27 passed, `test_search_driver.cpp` 30 to 32 skipped). The three base cases start no thread and run there, about 3 s of this machine's time natively |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "194 files of this repository"; "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "4 search sources, 0 findings" |
| `python -m unittest discover -s tools/tests` | "Ran 35 tests", "OK" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-searchcheck`, CI's two lines | `--driver plain` 10077710911993804378, the full driver 1885327506247645378; "findings: 0" each |
| `fractal-tests long_driver` | Both cases "ok"; "2 passed, 0 failed, 2 run" |
| `fractal-tests long_search` | All three cases "ok"; the process was then stopped while freeing memory at exit (below), so it printed no summary line |

- **Not run:** the nightly tier; `fractal-legality --verify` (no copied code changed); g++, MSYS2 and the sanitisers, which CI runs.
- **`long_search` is slow to exit here:** after its last case passes, the reference's memo is freed at exit, and with this machine short of memory it had not finished after 85 minutes, when it was stopped. It does so without the new long case too (`long_search_nm15` and `long_search_honest` alone were still freeing it after 10 minutes, and were stopped): it is not this change's. The new long case alone, with the driver's, ran in 5 s.

## Two additions for the engine

Made on 5 December 2026 by the session, after the correction above, on the MacBook Air under Apple clang 15.0.0 (clang-1500.1.0.2.5), Release, warnings as errors. The engine object above the search (time, threads and the memory setting; its report is `G1c-engine.md`, in the same pull request) needed two things of the search that only the search can give. Neither shapes a value: with the defaults, and with no stop predicate set, the search is the one before, node for node, and both of CI's checksums are unchanged.

**The table's generation may be its owner's** (`SearchOptions::new_generation`, default on). `Search::run` starts a new generation of its table at each run. The generation is one plain byte of the table, and `tt.hpp` says `new_search()` may not run beside anything else on the same table. With Lazy SMP the threads of one search each run a `Search` over one shared table, so each wrote that byte as the others probed and stored: the thread sanitiser reported the race in the engine's first build. With the option off, `run()` leaves the generation alone, and the table's owner calls `TranspositionTable::new_search()` once, before any thread starts. The engine's first answer was to let the threads enter `run()` one at a time, which advanced the generation once a thread and delayed the first test of the hard limit by every helper's start (its reviews measured 30 to 53 ms against a hard limit of 20 ms with 32 threads). The option is not in the table's tag: it changes which entries a store replaces only through the generation's value, as two runs in a row always did.

**The stop predicate bounds the root's detector retries.** A root whose generator yields nothing asks its detector again with its budgets doubled, up to 40 times (ruling 2 of the base, confirmed on 4 December with the item it left owed: "In timed play the hard limit bounds the root's asking again"). The search now polls `SearchSeams::should_stop` before each retry. Told to stop there, the root asks no more and the search ends as one cut short, with no turn found and nothing proven. The node limit is not polled there: it never stopped a root from finding its turn, and it still does not, so a node-limited search is the same search as before (NE4). What stays owed: a detector call already running is not interrupted and runs to its budget, so the longest wait is one call at the last doubled budget; the budgets' sizing (ruling 9 of 4 December) has to bound it.

**Tests,** section 16 of `tests/test_search_driver.cpp`, two cases:

| Case | What it holds |
| --- | --- |
| `driver_a_search_told_not_to_starts_no_new_generation_and_its_owner_does` | Very Small and Small, both nets, a shared table. With the option off the generation stays 0 through a run, the owner's `new_search()` makes it 1, a second run leaves it at 1, and no entry carries a later generation; both runs' values are the reference's. The same search with the option on advances the generation at its run, as before |
| `driver_the_stop_predicate_bounds_the_roots_detector_retries` | Very Small, a generator budget of one node and a detector budget of one node, one iteration at depth 2. Not stopped, the root asks its detector until the witness comes (more than three times, or the case fails as exercising nothing). Told to stop after j polls, for j from 0 to 5 and below that count: the detector was asked j + 1 times, the search says it was stopped, and it carries no turn, no claim, no mate score and one node. A predicate that always answers no changes no counter and no turn. A node limit of 1 still lets the root ask every time and return its witness, and only then stops |

**Faults planted,** each alone in `src/search.cpp` on the tree as committed, `fractal-tests` rebuilt, the driver's 34 cases and the base's run, the file restored and its SHA-256 checked after each (a scratch script outside the tree):

| Fault | Caught by |
| --- | --- |
| The option ignored: `run()` starts a new generation whatever it says | `driver_a_search_told_not_to_starts_no_new_generation_and_its_owner_does` (21 failures) |
| The option read backwards: a new generation only when it is off | The same case (25), and `driver_each_run_advances_the_tables_generation_and_replaces_the_last_runs_deeper_entries` (150) |
| The poll before a retry removed | `driver_the_stop_predicate_bounds_the_roots_detector_retries` (22 failures) |
| The poll kept, the search not marked as cut short | The same case (4) |
| The node limit polled there with the predicate | The same case (2): with a node limit of 1 the root no longer found its turn |

No other case of the two suites fails on the fifth fault: that a node limit reached at the root still lets the root ask again is held by this case's last part alone.

**Pins and checksums.** None moved. CI's two lines print 10077710911993804378 (`--driver plain`) and 1885327506247645378 (the full driver), "findings: 0". Both inventories were recorded again by their commands for the two cases: `test_search_driver.cpp` 32 to 34 in `fractal-tests.tsv`, and 32 to 34 left out in `fractal-tests-thread.tsv` (the suite starts no thread; ruling 37).

**Checks,** by the session on the tree as committed, under Apple clang 15.0.0 (clang-1500.1.0.2.5) on the MacBook Air:

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, warnings as errors |
| The copied suite | "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_search_driver.cpp 34 0 0", "total 294 0 0"; "inventory: 17 suites as recorded (fractal-tests.tsv)" |
| The thread job's line, without the sanitiser | "test_search_driver.cpp 0 0 34", "total 245 0 49"; "left out test_search_driver.cpp: 34 tests", "left out test_tt.cpp: 15 tests"; "inventory: 17 suites as recorded (fractal-tests-thread.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "194 files of this repository"; "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "4 search sources, 0 findings" |
| `python -m unittest discover -s tools/tests` | "Ran 35 tests", "OK" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-searchcheck`, CI's two lines | `--driver plain` 10077710911993804378, the full driver 1885327506247645378; "findings: 0" each |
| `fractal-notation --records build/t0db --games 733` | "differences: 0" |

- **Not run:** the nightly tier; `fractal-legality --verify` (no copied code changed); g++, MSYS2 and the sanitisers, which CI runs; the `long_` cases (no long case was added or changed).
- The session ran the same list on the correction above before committing it (`591c19f`), with the same lines but "total 292 0 0" and "total 245 0 47", and planted the correction's first fault again itself: the three base cases and both driver cases failed, and passed again on the restored file.

## The root's retries as an option

Made on 5 December 2026 by the session, on a delegate's decision of the same day (the fifth of this part; "Delegate decisions", below), on the MacBook Air under Apple clang 15.0.0 (clang-1500.1.0.2.5), Release, warnings as errors. `SearchOptions::root_detector_retries`, 0 to 40, replaces the constant of ruling 2 of the base. At the default, 40, the search is the one before, node for node: no pin moved and both of CI's checksums are unchanged.

**Why.** The review of the 5DUCI piece played the engine against itself through the text and reached two positions where the root finds no turn: its generator yields nothing within its budget, and the detector does not answer. The session put both to the rules engine's detector with a scratch program outside the tree (`t5d::detect_mate`, the hypercuboid detector, budgets of 100,000 x 4^k nodes; seconds are this machine's, for scale):

| Position | Timelines | Boards | Playable by the mover | In check | The detector |
| --- | ---: | ---: | ---: | --- | --- |
| The Small set-up after 39 turns of self-play at 300 nodes | 107 | 517 | 103 | yes | undecided at every budget up to 409,600,000 nodes (325 s for that call) |
| t0database record 0381 after 40 turns, then 18 turns of self-play | 89 | 430 | 74 | yes | undecided up to 409,600,000 nodes (280 s) |

Whether either is a checkmate is not known. Under ruling 2 the root asks again with both budgets doubled, up to 40 times, and a node limit does not bound that (ruling 40, above): the fortieth doubling is about 10^17 nodes, so at such a root `go nodes 300` and `go depth 1` do not answer (the review stopped them after ten minutes), and neither would a self-play game on the node clock. A watchdog on the wall clock would make a game depend on the machine, against ND7 ("a game depends only on its seed and settings"). Both positions lie past ND13's cap of 400 boards, but the cap bounds nothing inside it.

**What it does.** With r retries the root asks its detector at most r + 1 times. Where the retries run out the root has found no turn and proved none absent: it takes the unproven evaluation, as any node whose detector stopped does; the outcome carries no turn and is not marked stopped, and the engine object ends such a `go` with no turn and the reason. Nothing below the root reads the option. It is in the table's tag with the four budgets, since it changes what a root stores, and it is no 5DUCI option [NE2]: self-play sets it through the engine object (4, the delegate's value: five calls, 3,100,000 nodes between them, where the detector needed 1,394 at most on any t0database turn start, MEASUREMENTS entry 19). Where no root's last call stops, a game is the default engine's, turn for turn.

**Tests,** section 17 of `tests/test_search_driver.cpp`, three cases, and one more field in the table suite's tag case:

| Case | What it holds |
| --- | --- |
| `driver_the_roots_retries_are_an_option_and_running_out_of_them_finds_no_turn` | The root of section 16's case, which asks 5 times before its witness comes. For every r from 0 to 40: with fewer retries than it takes (4 values), the detector is asked exactly r + 1 times, and the outcome has no turn, no claim, no mate score, one node, and is not marked stopped; with enough (37 values), every counter and the turn equal the default's |
| `driver_the_roots_retries_change_nothing_where_no_root_asks_again_and_nothing_below_the_root` | Very Small and Small, both nets, depth 3, no detector call at all: 0 and 4 retries give the default's counters, result and turn. And with budgets of one node everywhere, for 0, 1, 4 and 40 retries: the detector's calls are never more than the root's r + 1 and one for each node below it that asked |
| `driver_the_roots_retries_are_range_checked_and_in_the_tables_tag` | -1, 41 and 1,000 are refused and 0, 1 and 40 accepted; the default is 40, under `plain()` too; a table bound by a search of 40 retries refuses a search of 4, and the other way |
| `tt_a_table_is_shared_only_by_searches_of_one_net_and_one_set_of_value_shaping_options` (`tests/test_tt.cpp`, one field more) | A tag that differs in this field alone is refused, as for each of the other six |

**Faults planted,** each alone in `src/search.cpp` on the tree as committed, `fractal-tests` rebuilt, the driver's 37 cases, the table's and the base's run, the file restored and its SHA-256 checked after each (a scratch script outside the tree):

| Fault | Caught by |
| --- | --- |
| The option ignored: the root always has 40 retries | The first case (20 failures) and the second (2) |
| Off by one: r + 1 retries | The first case (8) and the second (2) |
| The retries applied below the root too | The first (20) and the second (1), section 16's stop-predicate case (6), and two cases of the base: `search_budget_both_budgets_too_small_give_the_static_evaluation_unproven` (7) and `search_budget_a_generator_stopped_by_positions_held_acts_as_one_stopped_by_nodes` (3) |
| The range not checked | The third case (3) |
| The field left out of the tag | The third case (4) |

**Pins and checksums.** None moved. CI's two lines print 10077710911993804378 (`--driver plain`) and 1885327506247645378 (the full driver), "findings: 0". Both inventories were recorded again by their commands for the three cases: `test_search_driver.cpp` 34 to 37 in `fractal-tests.tsv`, and 34 to 37 left out in `fractal-tests-thread.tsv` (the suite starts no thread; ruling 37).

**Checks,** by the session on the tree as committed, under Apple clang 15.0.0 (clang-1500.1.0.2.5) on the MacBook Air:

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, warnings as errors |
| The copied suite | "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_search_driver.cpp 37 0 0", "test_tt.cpp 15 0 0", "total 336 0 0"; "inventory: 20 suites as recorded (fractal-tests.tsv)" |
| The thread job's line, without the sanitiser | "total 284 0 52"; "left out test_search_driver.cpp: 37 tests", "left out test_tt.cpp: 15 tests"; "inventory: 20 suites as recorded (fractal-tests-thread.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "202 files of this repository"; "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "8 search sources, 0 findings" |
| `python -m unittest discover -s tools/tests` | "Ran 35 tests", "OK" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-searchcheck`, CI's two lines | `--driver plain` 10077710911993804378, the full driver 1885327506247645378; "findings: 0" each |
| `fractal-notation --records build/t0db --games 733` | "differences: 0" |

- **Not run:** the nightly tier; `fractal-legality --verify` (no copied code changed); g++, MSYS2 and the sanitisers, which CI runs; the `long_` cases (none added or changed).
- The engine object's and Lazy SMP's cases are in that run of the suite and pass: the engine builds its searches with the default, 40. Its setter for self-play comes with step 10's tool.

## Review

Three independent reviews read this piece on 4 and 5 December 2026, each in a copy of the tree on the MacBook Air, under Apple clang 15.0.0 (clang-1500.1.0.2.5), Release, warnings as errors: one of soundness; one of the checks and portability; one of the tests, with faults planted afresh. None changed a file in the repository. Every finding was accepted, and each is closed below or in the rulings, but one: a per-case timeout (T12).

- **Soundness.** It read `plain()` against the base line by line, then the mate re-basing, the table cut, the proof rules with the hint and PVS, the store and the driver, and ran three things in its copy. An unpack fuzz: 325,120 words built on every real timeline and square of 89 states, half of them real moves' words with one bit flipped; no throw, and each of the 2,716 moves returned was a move of `generate_moves` that matched its word. NM15 with tiny tables: 1,312 runs with tables of 1, 2, 3 and 17 entries, both nets, the limit on and off, aspiration from depth 2 with delta 3; no failure, `hints_unmatched` 0, 551,783 claims held, 4,174 cuts, none deeper, 10,020 hints replayed, and with the limit off every root equal to the reference, exact and proven. Persistent tables under node limits: 7,200 runs over the four sweep cases with tables of 1, 5 and 4,096 entries, kept across depth 1, then depth d, then deeper on one `Search`; every outcome's turn legal, no outcome cut short EXACT or UPPER, none proving a loss, and 15,046 proven mate claims at nodes held against the reference at the depth each mate needs. It found one nit (S1): at a candidate-limited node the bound's stop can leave a replayed hint's copy unpulled and count a skip, which weakens a result and never makes one false. The code stays; the header comment now says so, and ruling 32 gives the alternative.
- **Checks and portability.** It re-ran every check of the table below and both CI lines (identical counters and checksums), re-ran two of the long runs on the current binary (identical apart from timings), traced every t0database figure of this report to the saved runs, compiled the new files with `-Wall -Wextra -Wpedantic -Wshadow-all -Wconversion -Wsign-conversion` and more (no warning from the new code), checked each `std::` name against its file's own includes, and checked the rules of the tree. It found seven things. Most rulings gave no alternative (C1): each now gives one. `tests/test_search_base.cpp` said the shared test code was moved "unchanged" (C2): it now says what changed, and so does `tests/search_reference.hpp`. Two choices were missing from the rulings: the fallback's depth 0 (C3, ruling 33) and `clear()` on a shared table (C4, now in ruling 7). A suite time traced to no saved run (C5), and "node limits of 1 to 150" stood for five limits (C6): both corrected. The thread-sanitiser job may near its 60-minute cap (C7): no change here; its first CI run shows the time.
- **Tests, with faults planted afresh.** It replanted 13 of the builder's faults, each alone, the 63 `search_`, `driver_` and `tt_` cases run each time: all 13 were caught as the fault table says, or by more cases. It planted 23 of its own (its list M01 to M23): 11 were caught, and 12 were caught by no case or by a pin alone (M13). Each of the 12 now fails a case added for it (the faults table, 43 to 54). It ran the default suite twice and both CI lines twice: the suite's output byte for byte the same, and the same checksums. A tool-only fault (deepening ends after iteration 1 on roots of 50 boards or more) passes the 63 cases and the plain CI line, and the full-driver line prints "findings: 28" and exits 1: the full-driver line is the check on it. It asked for one more comparison in the tool (T11: depth, interrupted flag, source of the turn and iteration reports, now made), and for a per-case timeout (T12: not done here). A fault that makes the search never end (the hint's child searched at its parent's depth) ran eight cases for more than 12 minutes before it was killed: the runner has no per-case timeout, so such a fault shows as a CI job timeout.

## Checks

On the code as in this report, rerun on 5 December 2026 after the reviews' changes, on a MacBook Air (Apple M4, 10 cores, 16 GB, macOS 15.6.1), Apple clang 15.0.0 (clang-1500.1.0.2.5), `build/engine`, Release, warnings as errors.

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, warnings as errors; only the linker's note "ignoring duplicate libraries: 'libt5d_core.a'" |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_search_base.cpp 24 0 0", "test_search_driver.cpp 30 0 0", "test_tt.cpp 15 0 0"; "total 280 0 0"; the inventory reported "test_search_driver.cpp: recorded 24 passed, 0 skipped; this run 30 passed, 0 skipped", the six cases added after the reviews, and was recorded again once by `--write-inventory` ("16 suites, 280 passed, 0 skipped"); against the file as recorded before this work, the diff is the two added lines, `test_search_driver.cpp 30` and `test_tt.cpp 15` |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "190 files of this repository"; "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "4 search sources, 0 findings"; its tests "Ran 5 tests", "OK" |
| `python -m unittest discover -s tools/tests` | "Ran 35 tests", "OK": the 10 of `--skip-suite` among them. Seven faults planted in the option, each alone, each fails a test: the left-out tests run all the same; no check before the run; an unknown suite passed over; the copied suite's skip list written into; the option allowed without an inventory, and with `--long`; a left-out suite counted as passed |
| The thread job's line, here, without the sanitiser | Recording: "total 235 0 45 (280 selected"; "left out test_search_driver.cpp: 30 tests (--skip-suite)"; "left out test_tt.cpp: 15 tests (--skip-suite)"; "inventory written: tools/inventory/fractal-tests-thread.tsv (16 suites, 235 passed, 45 skipped)". Then checked: "inventory: 16 suites as recorded (fractal-tests-thread.tsv)". With one `--skip-suite` dropped: "INVENTORY test_search_driver.cpp: recorded 0 passed, 30 skipped; this run 30 passed, 0 skipped" and "nothing was run" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-searchcheck`, CI's line, `--driver plain` | "findings: 0"; checksum 10077710911993804378 |
| `fractal-searchcheck`, CI's line, the full driver | "findings: 0"; checksum 1885327506247645378 |
| `fractal-searchcheck`, the long runs above | "findings: 0" each; the checksums in the tables |
| The base's six pins, under `plain()` | Unchanged |

- **Not run:** the nightly tier; `fractal-legality --verify` (no copied code changed).
- **Not built here:** g++ 13.3, clang 18.1 and MSYS2's g++ 16.2, which CI builds with; the x86 kernel paths (AVX2, AVX-512), so the determinism case compared the scalar and NEON paths only; the sanitisers; Windows. CI builds and runs the new files on all of them. Nothing in the tree was changed for this machine's compiler.
- **No pin moved.** The base's six pins, the copied suite, the legality pins and entry 19's checksums are as they were. The driver's six pins are new, and the reviews' changes moved none of them. Both CI lines print the checksums they printed before those changes (10077710911993804378 and 1885327506247645378), with every counter the same: the checksum covers each position's value, bound, proven bit and node count, the three additions add no counter, and an empty stop predicate is never polled.

## CI

GitHub Actions on `phase-1c-search`, read from the runs' logs by the session. A push cancels the run before it (the workflow's own rule), so some runs show only the jobs that had finished.

| Commit | Run | What it showed |
| --- | --- | --- |
| `5a62d58` (the driver and the notation) | 47431339293 | The four g++ jobs did not build: `-Werror=sign-conversion` on `count += condition ? 1 : 0;` at four lines of `tests/test_search_driver.cpp`. Apple clang and CI's clang accept the form. All eleven such lines were rewritten (`a86fa9e`) |
| `a86fa9e` | 47432378422 | Seven jobs passed: linux gcc 13.3, linux clang 18, Windows MSYS2 g++ 16.2, arm64, the gate's commit tier, the copy check, address and undefined behaviour (29 min 39 s). The full driver's checksum 1885327506247645378, "findings: 0", on the AVX-512 path (gcc, clang, MSYS2) and on NEON (arm64): the number Apple clang prints here. The thread job ran the whole suite under the workflow as pushed: its step passed in 56 min 23 s with no report, and the job was then cancelled at its cap of 60 minutes |
| `591c19f` (the proof-typing correction) | 47460919944 | Six jobs passed (linux gcc and clang, Windows, arm64, the gate, the copy check) before the next push cancelled the two sanitiser jobs |
| `908f864` (the two additions for the engine) | 47462581580 | Five jobs passed (linux gcc and clang, arm64, the gate, the copy check) before the next push cancelled Windows and the two sanitiser jobs |
| `3b407c1` (the engine object; this report's code is unchanged in it) | 47463683570 | Seven jobs passed, address and undefined behaviour among them (30 min 20 s; 333 cases on the widest path and 333 on the scalar path). The full driver's checksum 1885327506247645378 on linux gcc and clang (AVX-512), Windows (AVX2 on that runner) and arm64 (NEON). The thread job ran the whole suite again: "total 333 0 0 (333 selected, 3452.0 s)", no ThreadSanitizer report, two seconds before its cap cancelled the job |
| `a076a97` (the root's retries as an option) | 47474733250 | Five jobs passed (linux gcc and clang, arm64, the gate, the copy check) before the next push cancelled Windows and the two sanitiser jobs |
| `a38bf25` (the 5DUCI loop; it contains the retries option) | 47475686175 | Seven jobs passed, address and undefined behaviour among them (30 min 40 s; 378 cases on the widest path and 378 on the scalar path). "total 378 0 0" and "test_search_driver.cpp 37 0 0" in the four build jobs. The full driver's checksum 1885327506247645378 on linux gcc, linux clang, Windows and arm64. The thread job ran the whole suite a third time: "total 378 0 0 (378 selected, 3164.5 s)", no ThreadSanitizer report, and was cancelled at its cap before the copied suite's step |
| `ec8ae40` (the workflow's own commit, pushed alone: its code is `a38bf25`'s) | 47517225206 | **All eight jobs passed, the first run on this branch to end "success".** The `--driver plain` line printed 10077710911993804378 and the full driver 1885327506247645378, "findings: 0" each, on linux gcc (AVX2 on that runner), linux clang and Windows (AVX-512) and arm64 (NEON). `fractal-notation --games 733` printed "differences: 0" on all four. The thread job ran its `--skip-suite` line: "total 326 0 52 (378 selected, 1653.1 s)", "left out test_search_driver.cpp: 37 tests (--skip-suite)", "left out test_tt.cpp: 15 tests (--skip-suite)", "inventory: 21 suites as recorded (fractal-tests-thread.tsv)", no ThreadSanitizer report, then the copied suite ("total 366 0 3", 687.7 s). That job took 41 min 36 s of its 60. Address and undefined behaviour took 31 min 7 s (378 cases in 399.2 s on the widest path and in 1,069.5 s on the scalar path) |
| `ad0b6b4` (the self-play tool; `G1c-selfplay.md`) | 47561316263 | The four g++ jobs did not build: `-Werror=shadow` at two names of `tests/test_selfplay.cpp`, a lambda's parameter and a local of it named as two locals of the enclosing case are. Apple clang and CI's clang accept that. Every other object of the build compiled under g++ 13.3. The jobs that built passed: linux clang ("total 408 0 0", "the slice checksum is 7618870708595925310, as pinned"), the gate, the copy check, and address and undefined behaviour (37 min 39 s). The two names were renamed (`2b19719`) |
| `2b19719` | 47565483440 | **All eight jobs passed.** "total 408 0 0" and "inventory: 22 suites as recorded (fractal-tests.tsv)" in the four build jobs. **The self-play slice's new step printed "the slice checksum is 7618870708595925310, as pinned (selfplay-slice.txt)" on all four:** linux gcc and linux clang (AVX-512), Windows (AVX2 on that runner) and arm64 (NEON), the number Apple clang prints here. The `--driver plain` line 10077710911993804378, the full driver 1885327506247645378, the bench's signature 5910712389654120484 on the widest and the scalar path, and "differences: 0", on all four. The thread job: "total 356 0 52 (408 selected, 1906.2 s)", "inventory: 22 suites as recorded (fractal-tests-thread.tsv)", `test_selfplay.cpp` among the 356, no ThreadSanitizer report, then the copied suite (689.4 s); 45 min 59 s of its 60. Address and undefined behaviour took 38 min 34 s: 408 cases in 541.8 s on the widest path and 1,248.7 s on the scalar path. **That job's runner had no AVX-512 in this run and the one before** (its widest path was AVX2) and was slower throughout (the copied suite 174.8 s there, against 134 s in `a3e28e0`'s run, 47521191515, which took 30 min 35 s with 397.6 s and 1,057.5 s). So the 8 minutes are the runner's more than the piece's: here the 28 new cases are a twentieth of the suite under those sanitisers |

- **So the correction and the two additions have passed on all four compilers and both sanitisers,** in `3b407c1`'s run, which contains them, **and the retries option** in `a38bf25`'s.
- **The workflow's side ran in CI on 5 December 2026** (`ec8ae40`, the table's last row). The `--driver plain` line, the `fractal-notation` step and the thread job's `--skip-suite` line with its inventory were in a commit that changes `.github/workflows/ci.yml`, which the session's GitHub token could not push until the owner gave it the `workflow` scope that day. The commit was then pushed alone, with no change to the code, and its run was left to finish before anything else was pushed. Until then the thread job ran every suite and ended at its cap: three times it finished Fractal's suite inside the cap (by 2 s the second time) and never reached the copied suite's step. Each of the three lines printed in CI what the "Checks" tables say it printed here.
- **What is owed to CI,** one list for part c's reports, which point here: nothing for a commit up to `2b19719`. A later piece's push adds its lines here until its run has shown them. The self-play piece's three lines (the slice's checksum on each of the four build targets, the thread-sanitiser job with `test_selfplay.cpp` among its suites, the address and undefined-behaviour job's time) were shown by run 47565483440, the table's last row.
- **The two sanitiser jobs' room.** Both are capped at 60 minutes. On the runner of the last two runs the address and undefined-behaviour job took 38 min 34 s and the thread job 45 min 59 s, before quiescence and the pruning heuristics add their suites and make every engine search deeper. The third delegate's rule splits the address and undefined-behaviour job by kernel path once a green run passes 45 minutes.

## Delegate decisions

The owner's instruction of 4 December 2026 ("continue with using a fable agent to answer questions you would normally ask me and when updating the spec doc") puts to a delegated agent each question the session would have asked him. Two delegates were consulted that day, before this piece was built. Each decision is the owner's to confirm or reverse. Neither delegate changed a file for this piece.

**A question for the owner first.** Pull request 8 (part a) was merged by Silicon-Spider at 2026-12-04T08:39:12Z. The second delegate decided that the merge gives no ruling: a ruling is his words recorded in `docs/gates/`, five of G1a's rulings choose among options, which a merge cannot, and he has merged before with rulings open (pull requests 1, 2 and 7). So no G1a or G1b ruling is taken as given, and the question is put here: **did merging pull request 8 give G1a's rulings as recommended and confirm its delegate decisions? And G1b's?** G1a's ruling 7 now holds G1c's close.

1. **Part c may be built, tested and committed on the session's MacBook Air** (Apple M4, 16 GB, macOS, Apple clang 15.0.0), which is not the project's desktop. Decided by the first delegate, on nine conditions:
    - a result counts when CI has passed on its pushed commit in all eight jobs, and the report gives the run's id;
    - the code is written for NE6's toolchains: nothing a compiler here refuses is met with a flag, a build-file branch or an `#ifdef` for this machine;
    - counts (nodes, checksums, pins) stand once CI has reproduced them;
    - bytes and seconds measured here do not: the margin under the 2 GiB ceiling and the time a full budget takes are confirmed on the desktop before G1c closes;
    - timings from here are labelled with the machine, compared with nothing in `docs/MEASUREMENTS.md` entries 1 to 19, and carry no target and no verdict;
    - NN12's verdict and NM6's split of record are the desktop's; the share measured here is recorded as the NEON target's reading;
    - G1c does not close from this machine: its closing report waits for the desktop (the `AGENTS.md` list under g++ 16.2.0 with the AVX-512 path, the nightly tier, NN12, nodes a second of record, the sizing's bytes and time);
    - nothing of this machine goes into the tree;
    - each report says where each check ran and names the compiler.
   Its reasons: the desktop is the default and the rule only for training (NE7, NL4); the tree was sound here on `a5aba8f` before any change, with the search check's checksum the desktop's; what this machine cannot give is what the conditions fence off; and the work is commits on a branch that CI holds on every target.
2. **Part b's pull request was opened:** pull request 9, `phase-1b-net` into `main`, on 4 December, left open for the owner. Decided by the second delegate: the record's own condition was met when pull request 8 merged. No agent merges it.
3. **Nothing in part c changes** for the merge: ruling 11's fences rest on the rulings being open, and they are.
4. **The thread-sanitiser job leaves out the two new single-thread suites, and its cap stays at 60 minutes** (ruling 37). Decided by a third delegate on 5 December, who built and ran nothing. The question: with `test_search_driver.cpp` and `test_tt.cpp` the job was estimated at about 70 minutes. It rejected raising the cap (both suites run on one thread, so the sanitiser has no race to find in them, and every push would wait over an hour and longer with each piece), running only the suites that start threads (that takes out suites that run there today, and pre-empts ruling 3 of `G1b-sanitisers-symmetries.md`, which is open and the owner's), and a second thread job (the next piece would put it over again). It set a standing rule for the later pieces:
    - a new suite may be left out the same way only if it starts no thread, which the session checks and says in that piece's report;
    - each such piece adds a `--skip-suite`, records the thread inventory again by the command, and gives the reason;
    - a suite that starts a thread, the Lazy SMP suite above all, is never left out (NM17);
    - nothing that runs under the thread sanitiser today is taken out without the owner;
    - if the Lazy SMP suite would take the job past the cap, a delegate is asked again;
    - the address and undefined-behaviour job is never thinned and its cap never raised: when a green run passes 45 minutes it is split by kernel path into two parallel jobs, every step still run.
   On whether this weakens a check in `AGENTS.md`'s sense, the delegate found it does not, though it sits near the list's "skip list" item and so goes to the owner as a ruling: no case that ever ran under the thread sanitiser stops running there, no failing test is made to pass, every case stays in the main inventory and runs in the Linux, Windows and ARM jobs and twice under address and undefined behaviour, and the omission is recorded by the tool's own command in a file of its own and fails closed, since a suite not named runs there.
5. **How often the root asks its detector again is a field of `SearchOptions`, 40 by default, and self-play sets 4** (ruling 41; "The root's retries as an option"). Decided by a fifth delegate on 5 December, who built and ran nothing, on the session's two measurements (the detector undecided at 409,600,000 nodes on two positions; sixteen self-play games through the text). It decided three more things for step 10's self-play, recorded with that step's report: ND13's cap is its row's, 200 turns or 400 boards, whichever a game reaches first; a game in which the engine finds no turn and proves none absent ends "undecided", counted apart, and NM16's clause is not met by a run that has one; and the settings of NM16's 1,000 games. On this one it rejected: the cap alone as protection (it bounds nothing inside it); the detector's nodes counted against the node limit (it changes what a node limit is: ruling 18 of the base, ruling 40 here); a larger detector budget with no retries (it changes every node below the root); a 5DUCI option (NE2 is Committed); and changing the default to 4, which reverses a ruling of the owner's. Its conditions for the field, all met here: the default moves nothing (no pin, neither checksum); the field is range-checked and in the table's tag beside the budgets; it is tested and fault-planted as the two additions were (at most r + 1 calls; a root whose retries ran out ends with no turn, unproven and not marked stopped; nothing below the root changes for any r; the field ignored, off by one, and applied below the root each planted and caught); and no 5DUCI command reaches it.

The third delegate also noted, for the owner: a third suite starts threads, `test_inline_vector.cpp`, besides the two the job's comment names; the base search's suite alone took Fractal's step under the thread sanitiser from 9 to 14 minutes (runs on `c39bcdd`, `839bcb4`, `22710a2`) to 23.6 (`a5aba8f`, `0a420dc`); runner speed varies by about a quarter either way, so the 70 minutes is an estimate; and branch protection on `main` requires three jobs only, `linux (gcc)`, `linux (clang)` and `windows (msys2 ucrt64)`, where spec §3.6 says "the CI jobs as required checks", which only he can change.

The first delegate also noted, for the owner: Apple clang is in no CI job, and a macOS job would change §11's list of CI compilers, so it is his to decide; and §5.4 still says the 2 GiB ceiling is "never the limit in deterministic mode" where G1c's ruling 2 puts the root's turn ahead of that rule, with no sentence asked for.

The fifth delegate also noted, for the owner: base ruling 2 cannot keep NT5's promise at the two positions ("The root always plays a legal turn" fails there under every budget tried, 4,096 times the detector's own); under ruling 2 a one-thread game on the node clock is unbounded at such a root too, and Phase 2's self-play and Phase 3's node-clock matches run so; and sizing cannot bound the detector call in flight when a hard limit passes, since with doubling that call's budget is as large as all the calls before it together (its arithmetic, not a measurement): only a bound on the retries or an interruptible detector, which is copied code, closes that. Whether forty stands for play is his, with base ruling 2, and the delegate asks that he rule it before Phase 2.

## Rulings needed

Rulings 1 to 15 are the choices the design made, each listed as the design asked. Rulings 16 to 31 are choices made in the building. Rulings 32 to 36 come from the reviews and from the three additions the next pieces need. Ruling 38 comes from the correction to the base's proof typing made after them, rulings 39 and 40 from the two additions for the engine, and ruling 41 from the root's retries made an option.

1. **PROVEN reads "to at least its depth",** which follows from ruling 3 of the base ("a hit returns the stored bit unchanged") once a hit may be deeper than asked. The alternative keeps the proven bit of a deeper hit only for a mate score. No deeper cut happened in any search from a cleared table, so the restatement changed no claim the tests saw; with a table kept across searches (16 deeper cuts in the case built for them) the claims held at the entry's depth. **Recommended:** confirm.
2. **The table trusts the 64-bit key for a cut.** A false hit needs two positions with one key in one slot, about 5 x 10^-20 a probe, and it could carry a mate. The alternative is a second, independent check on entries that hold a mate score. Where exactness is free the key is not trusted alone: the hint is recognised by position. **Recommended:** confirm, and look again when Lazy SMP multiplies the probes.
3. **No probe and no store at depth 0** until quiescence exists, though §6.1 puts the probe before depth 0. The alternative probes and stores at depth 0 too, which gains nothing while a leaf is one evaluation through the evaluator's own cache. **Recommended:** accept until that piece.
4. **A replayed hint is searched whether or not it is a candidate.** The alternative replays only candidates. It happened 39 and 63 times in the two depth-2 t0database runs with the limit on, and 50 times in the tempting roots. **Recommended:** confirm.
5. **The entry:** five words, one entry a slot, the slot by remainder, a deeper entry of this search kept against all but EXACT, a fail-low node's turn not displacing a stored one, verdicts at depth 255. The alternative is two-entry buckets, or depth-preferred replacement that keeps a deeper entry across searches too. **Recommended:** confirm; replacement is owed its measurement when the memory piece sizes the table.
6. **`table_entries` is the search's own count** (262,144 by default) until the memory piece; how `Hash` divides between the table and the rest is a ruling owed there (G1b.md ruling 11). The alternative sizes the table from `Hash` now, before that division is decided. **Recommended:** accept for now.
7. **The table persists across runs of one `Search`** and is cleared only by `clear()`. `Search::clear()` on a shared table empties it for every search that shares it, then binds it again to the caller's tag (a test holds this; fault 41 is its absence). The alternative clears the table at every `run()`; for a shared table, one cleared only by its owner, the threads piece's pool, with `clear()` on a search that merely shares it refused. **Recommended:** confirm, and settle the shared case in the threads piece. `fractal-searchcheck` clears the table before each position by default, so that each search is independent.
8. **Aspiration's starting values:** delta 50, from depth 4, four widenings of a side, the failed side alone widened; a mate score or an inexact value opens the whole line. Not one aspiration window opened on t0database at depth 2, so they are untested on real positions. The alternative is other values chosen now by a measurement, such as a narrower delta or aspiration from depth 2. **Recommended:** accept as starting values, to be tuned at G3.
9. **An interrupted iteration's turn is taken** when its root holds a best above that search's alpha. The alternative keeps the last complete iteration's turn always. 6,926 and 15,863 of the depth-2 t0database outcomes came from an interrupted iteration. **Recommended:** confirm.
10. **A null-window fail high whose re-search was cut short is taken as a lower bound.** The alternative discards it. **Recommended:** confirm.
11. **Deepening ends at a proven win or loss.** A proven mate holds of the game, so a deeper iteration adds no proof. The alternative keeps deepening to the depth asked, which could find a shorter mate only where the proven one is not already the shortest within the depth searched. **Recommended:** confirm.
12. **`plain()`, `deepen` and `pvs` are test seams** that keep the base's search and its pins. The alternative is a separate reference search kept in `tests/` only, with the switches removed from `SearchOptions`. **Recommended:** confirm.
13. **`hint_replay` is NT3's switch.** The alternative has no switch, the hint always replayed, and NT3's arms built as two binaries. **Recommended:** confirm; G3 decides NT3.
14. **A table is shared only among searches of one net and one set of value-shaping options:** the candidate limit, the four budgets and the evaluator's relation scope (the first builder added the scope, which changes the evaluation). The net's identity is a 64-bit hash of its parameters. The alternative is a table that checks the tag at every probe, or no sharing at all until the threads piece. **Recommended:** confirm, with the scope.
15. **What the packing keeps:** the source timeline and square, the destination timeline, half-turn and square, the promotion and the branching flag; the rest is read from the position again. A turn whose moves do not all pack, or that has more than three, is stored without its whole bit. Every move of every t0database turn start packed (1,879,263). The alternative also keeps the source half-turn or the piece, so that a word names its move without the position. **Recommended:** confirm.
16. **The node limit refuses a later root.** The base never refuses the root. With deepening, an iteration's root or an aspiration re-search could be entered after the limit was reached, one node past it; the driver refuses such a root as it refuses any node below one, and the outcome is then the last complete iteration's. The first root is always entered, so `plain()` is unchanged. The alternative lets every root in and allows one node over the limit. **Recommended:** confirm.
17. **A widened side is centred on the last complete value,** its delta doubled each time; the alternative widens from the failed value. **Recommended:** accept; tune at G3 with ruling 8.
18. **A root that found no legal turn ends the deepening** (a verdict, or the static evaluation when the detector stopped too), as the design's "a root with no legal turn" reads. The alternative deepens on, each iteration giving the same verdict or asking the detector again. **Recommended:** confirm.
19. **A verdict's entry is recognised** as one at depth 255 holding no turn, when deeper cuts are counted. The root of a search to depth 255 also stores at 255, but with a turn. The alternative is a bit of the entry's own for a verdict. **Recommended:** accept.
20. **A table cut leaves the node's line empty,** so a principal line ends at a cut. Cuts happen only at nodes that are not PV nodes, so the line of an exact root is whole, and every proven mate's line on t0database replayed whole to a checkmate. The alternative extends the line past a cut from the table's hints, unproven past the cut. **Recommended:** accept.
21. **The hint's candidate test reads its moves on the turn start** (a quiet move from an optional board), since a replayed hint has no sum. The alternative scores the hint's moves through the scorer and reads the sum, as for a turn pulled. **Recommended:** confirm.
22. **The band's hint is matched by packing:** an option move is hinted when it packs to a held word. Within one state packing is one to one, so this is the same as matching the move. The alternative unpacks the held words and compares moves. **Recommended:** confirm.
23. **A root record whose replay fails goes to the band and is counted as failed;** it cannot fail on the same root, and none did. The alternative drops the record and takes the table's hint. **Recommended:** accept.
24. **`hints_unmatched` is counted only where the generator ended exhausted;** a cut-off or a candidate stop may end the pulling before the copy is yielded. The alternative counts it wherever the pulling ended, which would count those nodes though nothing went wrong there. **Recommended:** confirm.
25. **`hint_band_nodes` counts nodes whose generator was built with a band;** a band at a node that then built none is not counted. The alternative counts every node given a band. **Recommended:** accept.
26. **The `iterations` counter stays 0 under `plain()`,** though its outcome holds one iteration report, so that every counter of the driver is 0 there. The alternative counts plain's one iteration. **Recommended:** accept.
27. **The node report carries what a node stored and what the table did with it, and whether a re-search was cut short;** the tests need both, and neither is a counter. The alternative is counters alone, with the tests reading the table after the search. **Recommended:** accept.
28. **`fractal-searchcheck` holds the base's "no upper or exact bound after a stop" to an outcome taken from a search cut short,** since the driver returns the last complete iteration's exact result when a later one is stopped. With `--fresh off` nothing is searched twice. The alternative holds the rule to every stopped search, which a stopped search returning a complete iteration's exact result would break. **Recommended:** confirm.
29. **CI runs both lines in the Linux, Windows and ARM jobs,** and compares the full driver's checksum across jobs by eye, as the base's. The alternative is a checksum pinned in the workflow, which each job compares. **Recommended:** confirm.
30. **The tests search with a table of 4,096 entries** so that thousands of searches stay quick; the pins use the default. A smaller table only replaces more often, which no claim rests on. The alternative is the default size, at more time a search. **Recommended:** accept.
31. **Faults 15 and 16 are harmless** (above). The alternative keeps them listed as uncaught with no ruling, or for fault 16 a position built to tell the two orders apart. **Recommended:** accept.
32. **A replayed hint's copy may be left unpulled at a candidate-limited node** (search.hpp, "The hint"). The stop on the generator's bound is tested before each pull, so when every turn left is no candidate the node stops before the generator's copy of a hint that is no candidate is pulled, and counts a skip though it searched every distinct successor. The result is then LOWER or NONE where EXACT or UPPER held: weaker, never false. Found by the soundness review from the code; no test was built for it. The alternative applies the bound's stop only once the hint has been matched, or when none was replayed; the same skip then happens on the next pull, after the match. **Recommended:** accept, as the header comment now says.
33. **The fallback outcome's depth is 0:** when no iteration completed and no interrupted search can be used, the result is no iteration's, and `fractal-searchcheck` recognises the fallback by `depth == 0`. The alternative reports the depth of the iteration that was cut short, with a flag that marks the fallback for the tool to test. **Recommended:** confirm.
34. **The stop predicate** (`SearchSeams::should_stop`, a `std::function<bool()>`, empty by default) is polled where the node limit is tested, after it: at the entry of every node below the root, before the node is counted, and before each later root search. True stops the search by the node limit's own code, and `SearchOutcome::stopped` covers both; nothing records which stopped it, since no test or tool needs to tell them apart. With no argument the identity with the node limit is still exact: the calls that answered false are the nodes entered less the first root, so a predicate that answers true once it has answered false n - 1 times stops where a node limit of n does, and a test holds the two equal in every field, counter and table word. The alternative gives the predicate the node count (`bool(std::uint64_t)`), or keeps a flag or counter of what stopped the search. **Recommended:** confirm; the time piece and the protocol will use it.
35. **`Search::set_node_limit`** replaces the node limit for later runs, the engine setting it for each `go`. A `Search` is used by one thread, so it is never called during a run; the node limit shapes no value, so the table's tag is unchanged. The alternative passes the node limit to `run()`. **Recommended:** accept.
36. **`IterationReport::line`** holds a complete iteration's principal variation, the root's turn first, and is empty for an iteration cut short; the protocol's `info` lines read it. The alternative also gives the interrupted iteration's line, marked as such, which the outcome already carries when it is taken. **Recommended:** accept.
37. **The thread-sanitiser job leaves out the single-thread search suites added after the base** (`test_search_driver.cpp` and `test_tt.cpp`, 45 cases), by `run_tests.py --skip-suite`, held to `tools/inventory/fractal-tests-thread.tsv`, which records each as 0 passed and all skipped. **Decided by a delegate** on 5 December 2026, for the owner to confirm or reverse. With them the job was estimated at about 70 minutes against its cap of 60. Both run on one thread, where that sanitiser has no race to find, and both run under address and undefined behaviour on both kernel paths. Nothing that ran under the thread sanitiser was taken out and the cap is unchanged. A later suite is left out only if it starts no thread; the Lazy SMP suite never is (NM17; `G1b.md` rulings 11 and 12). The alternatives: (a) raise the cap and run everything, over an hour a push and more with each piece; (b) run there only the suites that start threads (`test_pool.cpp`, `test_legality.cpp`, `test_inline_vector.cpp`, later Lazy SMP) and the copied suite, which takes out the evaluation suites and the base search that run there today and belongs with ruling 3 of `G1b-sanitisers-symmetries.md`; (c) two thread jobs. The address and undefined-behaviour job is unchanged; past 45 minutes it is split by kernel path, nothing left out. **Recommended:** confirm, and rule on (b) with G1b's ruling 3.

38. **A node keeps the proven half of an exact mate claim** ("A correction to the base's proof typing", above). Where the window types a node's bound EXACT and the exact claim is not proven, a mating score whose best turn is proven worth at least it is kept as LOWER and proven, and a mated score of a node that skipped nothing, every turn of which is proven worth at most its value, as UPPER and proven; every other unproven mate score is still clamped to ±32,000 with no bound. It is ruling 21 of the base applied at the node that found the mate, claims nothing the header's rules did not already prove, applies in every mode, `plain()` included, and moved no pin and no checksum CI holds. The alternative leaves the base as it was: such a win is reported one iteration later, at a depth where every sibling of the mating turn happens to be proven at most, or not at all when the node limit or the clock stops the search first, and the protocol prints no mate meanwhile; the driver's early end does not fire. **Recommended:** confirm.
39. **The table's generation may be its owner's** ("Two additions for the engine", above). `SearchOptions::new_generation`, on by default, says whether `run()` starts a new generation of its table; the engine turns it off for the threads of one search and starts the generation itself, once, before any thread runs. The alternatives: an atomic generation in the table, which removes the race and still moves the generation once a thread a search; or the engine's first answer, threads entering `run()` one at a time, which delayed the hard limit's first test by every helper's start. **Recommended:** accept.
40. **The stop predicate is polled before each of the root's detector retries, and the node limit is not.** It closes, for the retries, the item ruling 2 of the base left owed ("In timed play the hard limit bounds the root's asking again"); a search stopped there ends cut short with no turn, and the protocol then answers as it does for any search that found none. A detector call already running is not interrupted. The alternatives: poll the node limit there too, which would let a node-limited search return no turn where one exists and change node-limited results; or pass the detector a stop of its own, which is a change to copied code. **Recommended:** accept, and bound the running call by the budgets' sizing (ruling 9 of 4 December).
41. **How often the root asks its detector again is a field of `SearchOptions`, 40 by default, and self-play sets 4** ("The root's retries as an option", above). **Decided by a delegate** on 5 December 2026, for the owner to confirm or reverse. `root_detector_retries` (0 to 40) replaces the constant; at the default the search is the one before, node for node, and no pin moved; it is in the table's tag with the four budgets, and no 5DUCI option [NE2]. Under ruling 2 of the base a node limit does not bound the retries, the fortieth doubling is about 10^17 nodes, and two positions were found where the detector is undecided at 409,600,000 (`go nodes 300` had not answered after ten minutes); a wall-clock watchdog would break ND7. With 4 the root has five calls, 3,100,000 nodes between them, where the detector needed 1,394 at most on any t0database turn start. Where no root's fifth call stops, a game is the default engine's turn for turn; how many roots asked again and how many ran out in NM16's games comes with step 10's report. The alternatives: (a) the cap alone, which bounds nothing inside it; (b) the detector's nodes counted against the node limit, which changes what a node limit is (ruling 18 of the base, ruling 40 here); (c) a larger detector budget and no retries, which changes every node below the root. **Recommended:** confirm the field and the tool's value; and rule before Phase 2 whether forty stands for play, since under it `go nodes`, `go depth` and a one-thread game on the node clock do not answer at such a root.

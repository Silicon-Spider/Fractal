# G1c: the same search in less time (the relation scan, the evaluation and the allocator)

Built on 1 January 2027 on the branch `phase-1c-safe-speedups`, cut from `phase-1c-search` at `9d73e3c`. It is part A and the first two rows of part E of [ideas-2026-12-31-ray-scan.md](ideas-2026-12-31-ray-scan.md), called "the note" below.

## Result

- **Three changes, and every search is the same search.** Same turn, line, value, bound, node count and evaluations in every comparison; the bench still counts 117,359 nodes, and no pin moved.
- **A 300-node search takes about half the time:** 0.48 of its cycles [0.47, 0.50] on human positions under 50 boards, 0.54 [0.49, 0.61] from 50 to 99. Forty self-play games, most of whose time goes to the turn generator in a few wide ones, take 0.75 of the time.
- **Evaluation's share of a search:** 39.5% under 50 boards, where it was 69.6%, by `fractal-evalshare` with searches of 300 nodes and the bootstrap net. NN12 allows half. The sample has too few wider positions to say anything for them.
- **No copied file changed.** The one new file in a copied directory is Fractal's own.
- **Three existing tests were pointed at the reference source,** with every expected number kept (below). This needs the owner's word.

## What was asked, and how it was read

On 1 January 2027 the owner was shown what the note's ideas gain and asked what to build first. The answer was "Safe speed-ups first: the fast line scan, allocator and evaluation changes; every search stays identical". It was read as a yes to ruling 1 of the note (build part A now, as the dedicated scan of §3.3 item 4), and to the allocator and the evaluation changes of its part E ahead of part B. Nothing else of the note is built: not the turn search, nothing carried between positions, and not part E's other rows.

## The three changes

**1. The relation scan** (`engine/include/t5d/relation_scan.hpp`, `src/relation_rows.hpp`). It reads every capture, and every guard of a piece on a head board, from the boards' bit sets: all the parallel lines of a board go one step at a time, as one word. No move is generated and no passed multiverse is built.

- `relation_facts()`, over the unchanged move generator, stays as the reference. `EvaluatorOptions::scan = false` chooses it, and it still serves rules the scan doesn't read for.
- `Evaluator::last_facts()` then lists the same inputs in another order, without the guards of past boards. Its two readers, both in quiescence, depend on neither.
- The evaluator finds a fact's row in a table of 74 KB in place of two lookups in one of 442 KB. Making the table checks every row against the old one.

**2. The evaluation** (`src/evaluator.cpp`, `src/features.cpp`).

- The 16 placement components of a board come from a table of the 432 placements. The first evaluation makes it, and the first after a `clear()`, because a net may be edited until then.
- Sums that no cap can act on, those of up to 64 boards, aren't tested for it, and past boards are summed in 16 bits. The compiler makes vector code of that at -O2.
- A head's role and both views' placements come from one reading of the state. A board's parent is looked for only when the board isn't in the cache. Boards about to be read are fetched ahead.
- With counting on, each clip is counted as before.

**3. The allocator** (`include/fractal/small_blocks.hpp`, `src/small_blocks.cpp`). The programs `fractal` and `fractal-selfplay` bring their own operator new and delete: small blocks from lists that each thread keeps for itself. No library links it, because some tests replace operator new themselves. `-DFRACTAL_SMALL_BLOCKS=OFF` leaves it out.

## Checks

| Check | Result |
| --- | --- |
| The scan against the reference, both scopes | Equal: 95,247 facts on the random games, 3.6 million on 20,000 made-up multiverses, and 230,256 placings of one attacker and one victim, every kind, every board |
| Evaluations with the scan against without | 13,872 equal to the last counter, 730 of them with rows cut to the bound |
| Evaluations against `eval.hpp`'s reference on 1 to 130 timelines | Equal on both sides of the 64-board mark |
| Faults put in on purpose | 14 of 14 noticed by the new tests |
| Self-play games against the branch before | 58 of 58 `data` lines equal |
| Timed searches against the branch before | 158 of 158 equal in every count |
| `fractal-evalshare`'s checksum over its searches | 6249662740059953052 before and after |
| `t5d-tests` | 366 passed, 0 failed, 3 skipped as before |
| `fractal-tests` | 566 passed, 0 failed; the inventory recorded again for the new tests |
| `fractal-blocktests` and the checked build | 16 of 16 each |
| `check_provenance.py`, `check_docs.py`, `check_search_calls.py`, `copy_check.py` | 0 failing; 0 problems; 0 findings; nothing unwaived |
| `harness.py verify` and `gate --tier commit`, in a clean copy | every part ok; passed, no finding against the engine |

**The three edited tests.** Each asks for something that only the reference source gives, so each now makes its evaluators with `scan = false`. No expected number changed.

- `evaluator_with_no_relations_never_calls_movegen` and `evaluator_with_attacks_alone_asks_for_no_defence_record` count what an evaluation asks of the move generator. The scan asks it nothing. A new test holds that, and that other rules still go to the reference.
- `quiescence_the_evaluators_last_facts_are_relation_facts_under_each_scope` holds `last_facts()` to the reference's exact list, order included. A new test beside it holds the scan's list to the same inputs, none missing, none extra and none twice.

**`graft/`.** In the worktree, the harness's boundary check reports 142 problems, all in `graft/`, an index that a tool of the owner's keeps there and that isn't committed. The rows above for the harness come from a clean copy without that folder.

**What CI's first run found** (pull request 20, commit `b75ba05`), all three mended in the commit after it. None was in what the code does.

- **Linux's gcc** refused two loops of the scan that copied a pair a step, where a warning is an error. They read it in place now.
- **Clang before 19** doesn't declare the sized form of operator delete, which the allocator's test calls. The test declares it itself there.
- **The divided sanitiser jobs** had no place for the two new suites. `test_relation_scan.cpp` and `test_evaluator_parts.cpp` run beside `test_evaluator.cpp` and `test_relations.cpp`: in the scalar pass's first half, and in the thread job for the suites that start no thread. The four halves' inventories are recorded again by `--write-inventory` with the jobs' own options. The two suites take about 3 seconds in a plain build.

**Its second run** (`5aaae60`) stopped the address sanitiser at a fault of the base branch's own, which fails there too (run 53069480338): a test of `test_search_neutral.cpp` gave a scorer ordering values that were gone before it read them. The mend is the one of `399d42f` on `phase-1c-mate-check`, the test file alone, so the two branches merge alike.

**The base merged in** (`dbce987`, later the same day: the self-play review of pull request 15 and the mate check of 19). No engine file was in conflict. The bench signature is the same, and 41 self-play games (3 to 963 by 24) are the new base's line for line, in 0.60 of its time. The scalar pass has three parts there, and the two new suites run in the first. The six inventories are recorded again on the merge. The measurement is entry 42; its figures are those taken on `9d73e3c`.

## What this doesn't show

- **Strength.** The search is the same, so at equal nodes it plays the same. What the time is worth on the clock wasn't played.
- **Other machines.** Built and timed with g++ 16.2 on Windows, on the AVX-512 path. Clang, Linux, macOS and the sanitisers are CI's to run; the allocator's POSIX branch has only run against a stand-in.
- **The machine was busy** with other sessions' work. Cycles of the same searches, taken in turn in one batch, hold up under that; seconds are for scale.
- **Memory.** The allocator never gives memory back, so a program that plays game after game keeps growing, more and more slowly: in the note's measurement about twice the system allocator's use after 300 self-play games in one process (162 MiB against 83). The engine plays one game at a time.

## Rulings needed

1. **The three tests pointed at the reference source.** **Recommended:** accept. They test the reference, and keep every number.
2. **The scan on by default.** **Recommended:** yes. NI3 foresees it, and the reference stays one option away.
3. **The allocator on by default in the two programs.** **Recommended:** yes, with the memory note above. (b) On for `fractal` alone, if long self-play runs need the memory.
4. **Link-time optimisation stays off** for Windows builds while g++'s fault with `thread_local` stands (the note, part E). Nothing here keeps such an object across files, but nothing checks for it either. **Recommended:** yes.

# G1c: a mate check at the root

Built on 1 January 2027 on the branch `phase-1c-mate-check`, cut from `phase-1c-turn-order` at `c0886b4`. It is change 2 of the proposal `search-changes-2026-12-31.md`, which the owner ruled yes to on 1 January 2027 (`search-changes-2026-12-31-rulings.md`, ruling 2 (a)). Both files came into `phase-1c-search` with pull request 16 after this branch was cut, so they are named here and not linked. `docs/SPEC.md` and `docs/DECISIONS.md` are unchanged; the words that would change are listed at the end.

## Result

- **It is built and on by default.** Before its first iteration the root tries every single move for mate, those that travel first. A mate that it proves is the engine's turn.
- **NM16's mates in one: 475 of 475 found at depth one,** where the search before found 463. No false mate in all 15,371 start positions. Each of the 516 mates that the search claims was confirmed by a turn generator run to its end, without the detector that the check asks. The clause holds wherever the count can decide. At the other 509 positions it is unchecked, as before (ruling 2).
- **NM16's self-play: 860 verdicts, 139 at the cap, 1 undecided, 0 faults** in the 1,000 games, where it was 857, 141 and 2. So the clause is not met, by one game: 556, where the detector finds a legal turn when it is given more nodes.
- **It costs about 0.06 ms a search** at self-play's turn starts, which is 0.06% of the time of the 300-node search beside it.
- **With the switch off, every pin of the base branch came out unchanged.** With it on, four moved, each recorded once by its own command. The bench's signature is not one of them.
- **G1c has not passed.** NM16's second clause and NN12 are still open.

## What it does

The full contract is in `include/fractal/search.hpp`, "The root's mate check". In short:

1. **The moves.** Every move of the root in the move generator's order: first those that travel, then those within their own board.
2. **Each is played on a copy.** If it leaves a board that must be played, or a royal that can be taken, it is no legal turn by itself and is dropped.
3. **If the opponent is then in check,** the depth-first detector is asked whether there is a legal answer. Only a detector that ran to its end and found none proves the mate.
4. **The first mate proven is the answer:** a proven win at distance 1, with a lower bound, because no other turn was searched. It carries one finished iteration of depth 1. No node is entered, every counter is 0, and the table is given nothing.
5. **With no mate proven** the search is the one it was, node for node.

| Limit | Value | Why |
| --- | ---: | --- |
| Detector nodes a move | 10,000 | As ruled |
| Positions held a move | 100,000 | As ruled |
| The whole check: one for each move played, plus what the detector spent | 100,000 | Set here, below |

**The whole limit.** The check was run alone, with no whole limit, at all 15,371 start positions and at 1,902 turn starts of 40 self-play games of up to 266 boards.

| What it spent | Most |
| --- | ---: |
| On any of the twelve mates that the search missed | 5,791 |
| Where it ran to its end with no mate: start positions | 19,091 |
| The same: self-play | 7,102 |
| On a mate, the dearest but one | 29,411 |
| On the dearest mate (t0db-0557 turn 35, where the detector gives up on 21 moves first) | 210,458 |

100,000 is what one generator of the search may spend. It is 17 times what the twelve need, and five times what any check spent that found no mate. It loses one mate of 454, which the search finds itself at depth one. What it guards against is a position with many checks: one start position has 104 single moves that give check (t0db-0703 turn 40), and at 10,000 nodes each they could cost over a million. At the one start position that reaches the limit the check takes 0.32 s, and the search after it takes 6 s at depth one.

## The traps

- **The switch** is `SearchOptions::root_mate_check`: on by default, off in `plain()` and under `--heuristics off`. Neither it nor its three numbers are in the table's tag. The engine turns it off for its helper threads, which then share the main thread's table.
- **No counter** of the search holds any of its work, so no digest and no checksum does. What it did is in `SearchOutcome::mate_check` and in the engine's end record.
- **The node cap that threads share.** A poll of the stop predicate takes one node from it, and the check looks before every move, so it would have used up a small cap before the search began. It asks through a seam of its own, `SearchSeams::told_to_stop`, which the engine answers from the stop flag and the clock alone. Where a caller sets only the stop predicate, that is asked.
- **Told to stop,** the check ends and the first root is entered as always, so there is still a legal turn.
- **With several threads** the helpers search while the main thread checks. That costs the main thread nothing that could be measured of a cap they share: over 250 gos of 300 nodes on four threads it had 28.1% of the nodes with the check on and 28.2% with it off.

## NM16

**Mates in one, at depth one.** `fractal-searchcheck --mates start`, whole, on this search:

```
examined: 15371
with a mate in one (the enumeration's witness): 475
found at depth one: 475
missed: 0
false mates: 0 (where no legal turn mates: 0; whose turn does not replay or mate: 0)
no mate in one, none claimed: 14387
undecided: 509 (the enumeration's budget: 508; a detector's budget: 1; the search's turn: 0; of them, the search's mate confirmed by replay and detector: 41)
the search's mates judged again by a turn generator run to its end, without the detector: 516 confirmed, 0 refuted, 0 not finished within the enumeration's budget
checksum over (class, existence, turns, detector calls, the search's claim) of every position in order: 16208580811598138994
findings: 0
```

The search claims 516 mates, 453 of them from the check, and each is confirmed by the second judge. Against entry 30's search it gains 15 and loses 0: 12 that it missed of the 475, and 3 at positions that the enumeration can't decide, where 41 claims are confirmed and 38 were. The enumeration's verdict and turn count are the same as then at 15,371 of the 15,371 positions.

**Self-play.** The same 1,000 games from the same starts as entries 29 and 30 of [MEASUREMENTS.md](../MEASUREMENTS.md); the run is entry 31.

860 of the 1,000 games end in a verdict, where 857 did; 139 at the cap, where 141 did; and 1 undecided, where 2 did. 823 end in mate, where 816 did. No game had a fault. **So the clause is not met, by 1 game of 1,000:** game 556, which was undecided before too. Game 484, the other one then, now ends: mate.

**The count needed a second judge.** It took a mate from the same detector that the check now asks. Each claimed mate is therefore judged again: a turn generator with every option scored 0, run to its end on the mated position, must yield no turn, and the opponent must be in check. If it yields one, the claim is a false mate and a finding. The checksum is defined as before. **`--jobs N`** is new too: it examines N positions side by side and prints what one job prints, so the whole count no longer takes one core four hours.

## What it costs

The least of five runs at each position, with the limits as built, while other sessions used the machine.

| Turn starts | Count | Median | 99% | Most | Mean |
| --- | ---: | ---: | ---: | ---: | ---: |
| Start positions, no mate by one move | 14,917 | 0.06 ms | 0.6 ms | 38 ms | 0.10 ms |
| Start positions, a mate found | 453 | 0.09 ms | 25 ms | 96 ms | 1.1 ms |
| The start position that reaches the limit | 1 | | | 321 ms | |
| 40 self-play games, no mate by one move | 1,881 | 0.03 ms | 0.6 ms | 3.2 ms | 0.06 ms |

A search of 300 nodes at those self-play positions took 40 ms at the median and 102 ms on average. Where the check finds the mate, that search isn't made. At the twelve positions that the search used to miss, it took between 0.9 s and 65 s at depth one and found nothing.

**Strength.** This search against itself with the check off, 300 nodes a turn, the engine's own budgets, the bootstrap net, 400 t0database starts each played with both colours: won 374, lost 231, drawn 195, which is +63 Elo (50 to 76). On scratch copies the gain was about 35 Elo (27 to 43) at the same size, with 300 detector nodes a move and no limit on the whole. Both sides play the same moves until the check finds a mate, so such a match shows the size of the gain and is no test under §12.3. The check's own time isn't counted in nodes, which favours it by the 0.06% above.

## Pins

| Pin | Before | Now | Recorded by |
| --- | --- | --- | --- |
| The search check's default line, three times in `.github/workflows/ci.yml` | 17574165252261498463 | 6994372316480493989 | the line itself, "findings: 0"; the check answers 15 of its 467 positions |
| The self-play slice | 16585615163827489940 | 2019992003260430466 | `tools/check_selfplay.py --record` |
| The short run | 4888703055693764955 | 11258292509947259773 | the same run |
| The five test inventories | 546 cases | 564 cases | `tools/run_tests.py --write-inventory`, each with its CI job's options |

**Unmoved:** the bench's signature, 10568871550704628884, since no bench position has a mate by one move; the other three lines of the search check; and every pin of the rules engine. No copied file changed.

**Before the default went on,** with the switch off: the bench on both kernel paths, the search check's four lines, both self-play pins, the mates sample at stride 150 and all but two of the 546 cases came out as on the base branch. Those two turn every switch on by name (below).

## Tests

**A suite of its own,** `tests/test_search_mate_check.cpp`, 12 cases, written from the rulebook. It starts no thread. The main ones:

- a mate on one board, with the whole answer held field by field;
- a move that stalemates, which is no mate;
- a check that runs from timeline −1 to a king on +1, answered only by a knight's quiet move on timeline 0 between them: all nine legal answers hold that move. Without the knight the same move mates, and the check finds it;
- a move that leaves another board unplayed, and a pinned rook's mate: both dropped;
- 880 turn starts of random games on small boards against generators alone: 101 have a mate by one move, and the check's answer is the first of them each time. It claims none at the other 779;
- 200 searches equal node for node to the search with the check off, where it proves no mate;
- NM15's second half with the check on: no claimed mate that plain minimax refutes;
- both budgets, the whole one to the node; what a detector must say to be believed; told to stop between two moves.

**The engine's side:** one case in `tests/test_engine.cpp` (the clock, the stop flag, the end record) and two in `tests/test_threads.cpp` (the shared cap; only the main thread runs it). Three more hold the mates mode's second judge, its `--jobs`, and the default search at four mates.

**27 planted faults,** one at a time in private copies, were each caught by at least one case.

**Changed on purpose.** Each read the root's own search at a mate in one, which the check now answers:

| Case | Change |
| --- | --- |
| Five cases of `tests/test_mates_in_one.cpp`, and the others that share their options | Run with the check off |
| `mates_the_program_fails_on_a_planted_miss_...` | The program has no such switch. It expects "never searched" at the mate by one move, and holds the searched child at a mate of two moves |
| `mates_the_programs_search_is_the_default_search_...` | 34 options printed, not 30 |
| `protocol_mate_scores` | Holds `score mate 1 lowerbound nodes 0` from the check, and `score mate 1` from the search with the check off |
| `evalshare_the_exit_status` | With the heuristics off: the check leaves one of its two positions no evaluation to time |
| Two cases of the heuristics' suite that turn every switch on | The check stays off: it enters no node for them to hold |
| `mates_the_program_prints_counts_...` | Compares the program with the whole default search, the check on |
| The lists of switches: `heuristics_options_...`, `evalshare_heuristics_and_switches_...`, `tools/tests/test_searchcheck_expect.py` | The new switch added |

## Checks

All on this desktop (Ryzen 9 9900X, Windows 11, MSYS2 ucrt64 g++ 16.2.0, Release, warnings as errors), 1 January 2027, beside other sessions' work.

| Command | What it printed |
| --- | --- |
| `cmake --build build/engine` | No warning |
| `tools/run_tests.py`, the copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| `tools/run_tests.py`, Fractal's suite, in the run that recorded its inventory | "total 564 0 0" |
| `tools/check_inventory_split.py`, both of CI's lines | "28 suites and 564 cases of fractal-tests.tsv, each in exactly one half or named as left out", twice |
| `tools/check_provenance.py` | "provenance: 221 copied files; 171 unchanged, 50 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "20 search sources, 0 findings" |
| `tools/check_bench.py`, on the widest path and with `FRACTAL_SIMD=scalar` | "the signature is 10568871550704628884, as pinned", twice |
| `tools/check_selfplay.py`, and with `--short` | "the slice checksum is 2019992003260430466, as pinned"; "the short run's slice checksum is 11258292509947259773, as pinned" |
| `fractal-searchcheck`, CI's four lines | "checksum as expected" and "findings: 0" at each |
| `fractal-searchcheck --mates start`, the whole count, and every 150th position | above; "findings: 0"; "checksum as expected: 9202268563021181403" |
| The tools' own tests | "Ran 193 tests in 48.847s"; "OK" |
| `oracles/harness.py verify` | Exit 0 |
| `oracles/harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED" |

**Not run:** the long cases; `fractal-legality --verify` and the nightly tier, since no copied file changed; anything under a sanitiser; and CI.

## What this does not show

- **Strength under §12.3.** The runner of NM7 does not exist, and no match was played on this code.
- **A mate by a turn of two or more moves** is the search's to find, as before. So is one that needs more than 10,000 detector nodes.
- **Mates below the root.** The check is at the root alone.
- **NN12's workload changes a little:** at a position with a mate by one move there is now no evaluation to time. Not measured.
- **The budgets' sizing** (entry 28) is owed on the finished search, as the turn-order report says.

## What the spec says now

For the owner's next revision, with the turn-order report's rows. The first three touch committed decisions.

| Where | What it would say |
| --- | --- |
| §1 and §5.2 [NF13] | The search never plays part of a turn to find out whether it is legal. The root's mate check may play a single move to see whether it is a turn by itself |
| §5.4 [NT5] | The root may also play the turn that its mate check proved |
| §6's table and §6.3 [NA6] | A detector that terminates having found no legal turn gives a verdict under §5.4 or in the root's mate check |
| §6's table [NA7], §6.1 before step 1, §6.4 | The mate check, its three limits and its look at the clock; on the list that G3 ablates |

## The sanitiser jobs, estimated

Ruling 46 of [G1c-driver.md](G1c-driver.md) asks for pairs measured under the same sanitiser before a push. This machine has none, so that is still owed. As in the turn-order report, each job's suites were run before and after the change in the sample that a sanitiser build takes: Release, processor time, two pairs at the same time each, the larger growth given. CI has since run the base commit twice, and passed, so its own job times stand beside the older projection.

| Job | Growth here | Slower of CI's two runs of the base | Times the growth | On the slowest runner on record | Mark |
| --- | ---: | ---: | ---: | ---: | ---: |
| Address and undefined behaviour, widest path | 1.020 | 2,128 s | 2,171 s | 2,344 s | 2,700 s |
| Scalar path, first half, where the new suite is | 1.006 | 1,993 s | 2,005 s | 2,550 s | 2,700 s |
| Scalar path, second half | 1.000 | 2,337 s | 2,337 s | 2,652 s | 2,700 s |
| Thread, the suites that start threads | 1.070 | 891 s | 953 s | 1,307 s | 2,400 s |
| Thread, the other suites | 1.003 | 1,216 s | 1,220 s | 1,941 s | 2,400 s |

The last figures multiply the turn-order report's growth and this one into its formulas. CI's runs are 53055004680 (`c0886b4`) and 53058336916 (`2a4c0c1`, the same code).

**Timing cases.** In those runs a few cases that count nodes against a clock or a cap failed once, on the new tree and on the base. At 60 runs each on the busy machine, `threads_node_clock` failed 29 times on the new tree and 25 on the base, and the three others once or never on either. The turn-order report saw the same on its base.

## Rulings needed

1. **The whole check's limit, 100,000.** The other limits were ruled.
    - (a) As built. The most it can cost is about a third of a second here, at one start position in 15,371.
    - (b) 30,000. On the start positions it finds the same mates and costs at most about a third as much. The dearest mate but one needs 29,411, so wider positions than the start games' have no margin.
    - At any limit from 5,791 up, NM16's count stays at 475 found, because the search finds at depth one what the check then misses. At 5,791 itself the check would miss 21 mates and not one.
    - **Recommended:** (a).
2. **NM16's first clause.** It is met at every position that the count can decide. Three things to know: ruling 3 of [G1c-mates.md](G1c-mates.md), how it is read at the undecided ones, is still open; no CI target has printed the count, and that report let its counts stand only once CI has reproduced them; and it rests on the second judge (4). **Recommended:** record the clause as met, with the undecided count beside it, once CI has printed the line of ruling 3 below.
3. **The line for CI.** Ruling 6 of `G1c-mates.md`, a delegate's that is still to be confirmed, holds it back until it passes. Here it does: 4 of 4 mates in its 103 positions, exit 0, and the whole set has been run. It is in the workflow on this branch, with the checksum 9202268563021181403, in a commit of its own that changes nothing else. It has not run in CI yet. **Recommended:** keep it.
4. **The mates mode's second judge and `--jobs`.** They change the tool that counts NM16's mates, not its checksum's definition. Where the judge doesn't finish, the mate still counts on the detector's word and is printed as unfinished; none was. **Recommended:** accept.
5. **The spec's words** above, in the next revision. **Recommended:** yes.

## How to merge

- **Into `phase-1c-search`.** Its base, pull request 14, has been merged there. A trial merge with that branch at `2a4c0c1` has no conflict.
- **Before a push:** the sanitiser jobs' projection (above).
- **Two other open branches change the same places.** A trial merge with `phase-1c-travel-fix` (`be67866`) conflicts in 19 files, and one with `1c-Self-Play-Adjustment` (`5a00bfb`, pull request 15) in 8: the options and their header, the tools' and the tests' lists of switches, `ci.yml`, the next number in `MEASUREMENTS.md`, and the inventories. The travel fix changes the default search too, so after that merge both self-play pins, the search check's default line, the mates line and NM16's two counts are taken again.
- Change 3, the rule for loops in self-play, is no part of this. A branch for it exists, `phase-1c-loop-rule`.

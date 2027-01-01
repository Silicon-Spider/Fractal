# G1c: a mate check at the root

Built on 1 January 2027 on the branch `phase-1c-mate-check`, cut from `phase-1c-turn-order` at `c0886b4`. It is change 2 of the proposal `search-changes-2026-12-31.md`, which the owner ruled yes to on 1 January 2027 (`search-changes-2026-12-31-rulings.md`, ruling 2 (a)). Both files are on the branch `phase-1c-search-proposal` and not on this one. `docs/SPEC.md` and `docs/DECISIONS.md` are unchanged; the words that would change are listed at the end.

## Result

- **It is built and on by default.** Before its first iteration the root tries every single move for mate, those that travel first. A mate that it proves is the engine's turn.
- **NM16's mates in one: 475 of 475 found at depth one,** where the search before found 463. No false mate in all 15,371 start positions. Each of the 516 mates that the search claims was confirmed by a turn generator run to its end, without the detector that the check asks. The clause holds wherever the count can decide. At the other 509 positions it is unchecked, as before (ruling 2).
- **NM16's self-play: 860 verdicts, 139 at the cap, 1 undecided, 0 faults** in the 1,000 games, where it was 857, 141 and 2. So the clause is not met, by 1 game.
- **It costs about a tenth of a millisecond a search** at self-play's turn starts, where a search takes tens of milliseconds.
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

100,000 is what one generator of the search may spend. It is 17 times what the twelve need and five times what any finished check spent. It loses one mate of 454, which the search finds itself. Without a limit, a position with 81 checking moves could cost 810,000.

## The traps

- **The switch** is `SearchOptions::root_mate_check`: on by default, off in `plain()` and under `--heuristics off`. Neither it nor its three numbers are in the table's tag. The engine turns it off for its helper threads, which then share the main thread's table.
- **No counter** of the search holds any of its work, so no digest and no checksum does. What it did is in `SearchOutcome::mate_check` and in the engine's end record.
- **The node cap that threads share.** A poll of the stop predicate takes one node from it, and the check looks before every move, so it would have used up a small cap before the search began. It asks through a seam of its own, `SearchSeams::told_to_stop`, which the engine answers from the stop flag and the clock alone. Where a caller sets only the stop predicate, that is asked.
- **Told to stop,** the check ends and the first root is entered as always, so there is still a legal turn.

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

Measured on this desktop while other sessions used it, so the times are on the high side.

| Turn starts with no mate by one move | Median | 99% | Most | Mean |
| --- | ---: | ---: | ---: | ---: |
| 14,917 start positions | 0.07 ms | 6.6 ms | 72 ms | 0.36 ms |
| 1,881 of 40 self-play games | 0.06 ms | 0.6 ms | 10 ms | 0.09 ms |

Where there is a mate it saves the whole search: at the twelve positions above, the search took between 0.9 s and 65 s at depth one and did not find it.

**Strength was not measured again.** On scratch copies the check gained about 35 Elo (27 to 43) at 300 nodes a turn with the bootstrap net, on top of the new order. At equal nodes its time is free, which favours it slightly.

## Pins

| Pin | Before | Now | Recorded by |
| --- | --- | --- | --- |
| The search check's default line, three times in `.github/workflows/ci.yml` | 17574165252261498463 | 6994372316480493989 | the line itself, "findings: 0"; the check answers 15 of its 467 positions |
| The self-play slice | 16585615163827489940 | 8786805536016560375 | `tools/check_selfplay.py --record` |
| The short run | 4888703055693764955 | 8786805536016560375 | the same run |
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
| Two rows of the heuristics' suite that turn every switch on | The check stays off: it enters no node for them to hold |

## Checks

All on this desktop (Ryzen 9 9900X, Windows 11, MSYS2 ucrt64 g++ 16.2.0, Release, warnings as errors), 1 January 2027, beside other sessions' work.

| Command | What it printed |
| --- | --- |
| `cmake --build build/engine` | No warning |
| `tools/run_tests.py`, the copied suite | "total                        366     0     3   (369 selected, 58.8 s)"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| `tools/run_tests.py`, Fractal's suite, in the run that recorded its inventory | "total 564 0 0" |
| `tools/check_inventory_split.py`, both of CI's lines | "fractal-tests-scalar-first.tsv: 24 suites, 484 cases: test_capi_game.cpp test_engine.cpp test_eval.cpp test_evaluator.cpp test_features.cpp test_kernels.cpp test_legality.cpp test_mates_in_one.cpp test_net_file.cpp test_notation.cpp test_pool.cpp test_protocol.cpp test_relations.cpp test_search_base.cpp test_search_driver.cpp test_search_mate_check.cpp test_search_quiescence.cpp test_selfplay.cpp test_small_words.cpp test_symmetry.cpp test_threads.cpp test_timeman.cpp test_tt.cpp test_turn_state.cpp", twice |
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
| `oracles/harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED: this tier gates nothing - only a tier that runs every oracle search over the whole corpus gates a ruleset, or fails an engine that came through none; this one fails an engine on a finding against it, a record it read on the last green run and now declines, or reading none (H47)" |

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

## Rulings needed

1. **The whole check's limit, 100,000.** The other limits were ruled. **Recommended:** as built. It changes no result above unless it falls below 5,791.
2. **NM16's first clause.** It is met at every position that the count can decide. Ruling 3 of [G1c-mates.md](G1c-mates.md), how it is read at the undecided ones, is still open. **Recommended:** record the clause as met, with the undecided count beside it.
3. **The line for CI** that ruling 6 of `G1c-mates.md` holds back "goes in when it passes". It passes: 4 of 4 mates in its 103 positions, exit 0, and the whole set has been run. It is in the workflow with the checksum 9202268563021181403, in a commit of its own that changes nothing else. **Recommended:** keep it.
4. **The mates mode's second judge and `--jobs`.** They change the tool that counts NM16's mates, not its checksum's definition. **Recommended:** accept.
5. **The spec's words** above, in the next revision. **Recommended:** yes.

## How to merge

- The branch is on top of `phase-1c-turn-order` (pull request 14 into `phase-1c-search`) and goes in after it.
- **Before a push:** the sanitiser jobs projected (ruling 46 of [G1c-driver.md](G1c-driver.md)). The new suite runs in the scalar path's first half, which the turn-order report puts at 2,536 s of its 2,700 s mark, so it needs that projection.
- **`phase-1c-travel-and-checks` and `phase-1c-travel-fix`,** another session's, touch the same places: `SearchOptions`, the tools' lists of switches, the test lists and the next number in `MEASUREMENTS.md`. Each overlap is small, and every pin above is recorded again after such a merge if the default search changes.
- Change 3, the rule for loops in self-play, comes next and is not begun.

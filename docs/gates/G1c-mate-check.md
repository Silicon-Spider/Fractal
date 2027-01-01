# G1c: a mate check at the root

Built on 1 January 2027 on the branch `phase-1c-mate-check`. The branch was cut from `phase-1c-turn-order` at `c0886b4` and brought up to `phase-1c-search` at `9d73e3c` the same day, which has the travel fix as well. This is change 2 of [search-changes-2026-12-31.md](search-changes-2026-12-31.md), which the owner ruled yes to on 1 January 2027 ([search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md), ruling 2 (a)). `docs/SPEC.md` and `docs/DECISIONS.md` are not changed here; the words that would change are listed at the end.

## Result

- **It is built and on by default.** Before its first iteration the root tries every single move for mate, those that travel first. A mate that it proves is the engine's turn.
- **NM16's mates in one: 475 of 475 found at depth one,** where the search before found 463. There is no false mate in all 15,371 start positions. So the clause holds wherever the count can decide. At the other 509 positions it is unchecked, as before (ruling 2).
- **NM16's self-play, before the turn finder came in: 859 verdicts, 139 at the cap, 2 undecided, no fault** in the 1,000 games, where it was 854, 144 and 2. So the clause was not met by the check alone, by two games. **With the turn finder it is met (the next section).** The two: game 252, where the detector decides nothing within 102,400,000 nodes either; game 604, where the detector finds a legal turn when it is given more nodes.
- **It costs about 0.06 ms a search** at self-play's turn starts, 0.06% of the time of the 300-node search beside it, and gains +41 Elo there (31 to 52) with the bootstrap net.
- **With the switch off, every pin of the base comes out unchanged.** With it on, four moved, each recorded by its own command. The bench's signature is not one of them.
- **G1c has not passed.** NN12 is still open, and so are rulings on how NM16's first clause is read (ruling 2).

## With the turn finder (merged later on 1 January 2027)

`phase-1c-search` has since taken in the turn finder and the new self-play tool (pull request 15, [G1c-selfplay-review.md](G1c-selfplay-review.md)), and this branch was brought up to it at `c60bdf2`. The figures in the rest of this report are of the search without the finder, but where they say otherwise.

- **NM16's self-play clause is met: none of the 1,000 games ends undecided.** 861 end in a verdict and 139 at the cap, with no fault ([MEASUREMENTS.md](../MEASUREMENTS.md) entry 41). Games 252 and 604 both end in mate.
- **NM16's mates in one:** still 475 of 475, by the whole count made again, with the same checksum.
- **The two changes don't meet.** The check runs before the search and the finder inside it, where a detector has stopped. Every pin recorded here stands with both in: the bench's signature, both self-play checksums, and the search check's lines with the mates line.
- **What the merge changed in the tests:** the self-play tool's list of search options holds the check's switch and its three numbers. Two cases of `tests/test_selfplay.cpp` followed games that the check now ends sooner. One plays with the check off, and the other looks for a game in place of naming one.
- **CI has three scalar-path sanitiser jobs now.** The check's suite stays in the first. By the base's projections ([G1c-selfplay-review.md](G1c-selfplay-review.md), "The sanitiser jobs") and this report's growths, all stay under their marks:

  | Job | Projection | Mark |
  | --- | ---: | ---: |
  | Address and undefined behaviour, widest path | 601 + 1,900 x 1.014 = 2,528 s | 2,700 s |
  | Scalar path, first half | 1,537 + 59, the check's share of the half as it was, = 1,596 s | 2,700 s |
  | Scalar path, third part | about 1,650 s, nothing added | 2,700 s |
  | Scalar path, second half | 2,652 s, nothing added | 2,700 s |
  | Thread, the suites that start threads | 171 + 1,692 x 1.058 = 1,962 s | 2,400 s |
  | Thread, the other suites | 1,946 s, nothing added | 2,400 s |

## What it does

The full contract is in `include/fractal/search.hpp`, "The root's mate check". In short:

1. **The moves.** Every move of the root in the move generator's order: first those that travel, then those within their own board.
2. **Each is played on a copy.** If it leaves a board that must be played, or a royal that can be taken, it is no legal turn by itself and is dropped.
3. **If the opponent is then in check,** the depth-first detector is asked whether there is a legal answer. Only a detector that ran to its end and found none proves the mate. One that stops, or throws, proves nothing, and the next move is tried.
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

100,000 is what one generator of the search may spend. It is 17 times what the twelve need, and five times what any check spent that found no mate. It loses one mate of 454, which the search finds itself at depth one. What it guards against is a position with many checks: one start position has 104 single moves that give check (t0db-0703 turn 40), and at 10,000 nodes each they could cost over a million.

## The traps

- **The switch** is `SearchOptions::root_mate_check`: on by default, off in `plain()` and under `--heuristics off`. Neither it nor its three numbers are in the table's tag. The engine turns it off for its helper threads, which then share the main thread's table.
- **No counter** of the search holds any of its work, so no digest and no checksum does. What it did is in `SearchOutcome::mate_check` and in the engine's end record.
- **The node cap that threads share.** A poll of the stop predicate takes one node from it, and the check looks before every move, so it would have used up a small cap before the search began. It asks through a seam of its own, `SearchSeams::told_to_stop`, which the engine answers from the stop flag and the wall clock alone. So the check also goes on where the helpers have used up the cap meanwhile. Over 250 gos of 300 nodes on four threads the main thread had 28.1% of the nodes with the check on and 28.2% with it off.
- **Told to stop,** the check ends and the first root is entered as always. A detector call, once made, isn't interrupted: at the dearest start position one takes about 32 ms.

## NM16

| | First built, on `c0886b4` | Now, with the travel fix |
| --- | ---: | ---: |
| Mates in one found at depth one, of 475: before the check | 463 | 463 |
| With the check | 475 | 475 |
| Mates that the search claims, each confirmed | 516 | 516 |
| 1,000 games, verdicts, at the cap, undecided: before the check | 857, 141, 2 | 854, 144, 2 |
| With the check | 860, 139, 1 | 859, 139, 2 |

**Mates in one.** `fractal-searchcheck --mates start --jobs 8`, whole, on the search as it is now:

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

453 of the claims are the check's and the rest the search's. The enumeration's verdict and its count of turns are those of entry 30 at all 15,371 positions.

**Self-play.** The same 1,000 games from the same starts as entries 29 to 31 of [MEASUREMENTS.md](../MEASUREMENTS.md); the run is entry 40. 859 end in a verdict, where 854 did without the check; 139 at the cap, where 144 did; and 2 undecided, where 2 did. 809 end in mate, where 799 did, and 50 in stalemate, where 55 did. No game had a fault. **So the clause is not met, by two games: game 252, where the detector decides nothing within 102,400,000 nodes either; game 604, where the detector finds a legal turn when it is given more nodes.** The check doesn't reach the cause, a root where the turn generator and the detector both stop. Before the travel fix came in, the same count with the check had left one game undecided in place of two.

**The count needed a second judge.** It took a mate from the same detector that the check now asks. Each claimed mate is now judged again by a turn generator with every option scored 0, run to its end on the mated position: it must yield no turn, and the opponent must be in check. That generator is the detector's own search in another order, so a fault in how the detector judges could be in both. So the rules engine's naive detector, which plays the moves one after another and shares no search with them, is asked too. It finished on 379 of the 516 mates and agreed on every one. The checksum is defined as before.

**`--jobs N`** is new as well: N positions are examined side by side, and it prints what one job prints. The whole count took 36 minutes on the busy desktop, where one core took four hours.

## What it costs

The least of five runs at each position, on the search first built on, while other sessions used the machine.

| Turn starts | Count | Median | 99% | Most | Mean |
| --- | ---: | ---: | ---: | ---: | ---: |
| Start positions, no mate by one move | 14,917 | 0.06 ms | 0.6 ms | 38 ms | 0.10 ms |
| Start positions, a mate found | 453 | 0.09 ms | 25 ms | 96 ms | 1.1 ms |
| The start position that reaches the limit | 1 | | | 321 ms | |
| 40 self-play games, no mate by one move | 1,881 | 0.03 ms | 0.6 ms | 3.2 ms | 0.06 ms |

A search of 300 nodes at those self-play positions took 40 ms at the median and 102 ms on average. Where the check finds the mate, that search isn't made.

**Strength.** This search against itself with the check off, 300 nodes a turn, the engine's own budgets and the bootstrap net, from 400 t0database turn starts each played with both colours:

| Search | Won | Lost | Drawn | Elo (95%) |
| --- | ---: | ---: | ---: | ---: |
| First built on | 374 | 231 | 195 | +63 (50 to 76) |
| Now | 353 | 259 | 188 | +41 (31 to 52) |

Both sides play the same moves until the check finds a mate, so this shows the size of the gain and is no test under §12.3. The scratch form, with 300 detector nodes a move, had shown about 35.

## Pins

| Pin | `phase-1c-search` at `9d73e3c` | Now | Recorded by |
| --- | --- | --- | --- |
| The search check's default line, three times in `.github/workflows/ci.yml` | 4119154859968500184 | 12397974703925346263 | the line itself, "findings: 0" |
| The self-play slice | 16925465164101564386 | 428742246481572561 | `tools/check_selfplay.py --record` |
| The short run | 15247912593132882981 | 1319265085602171662 | the same run |
| The five test inventories | 556 cases | 577 cases | `tools/run_tests.py --write-inventory`, each with its CI job's options |

**Unmoved:** the bench's signature, 8050456387791927434, since no bench position has a mate by one move; the other three lines of the search check; the mates line at every 150th position, before and after the travel fix; and every pin of the rules engine. No copied file changed.

**With the switch off,** in a private build that differs in that one default, the bench, the search check's default line and both self-play pins come out as `phase-1c-search` has them. The same was shown on the first base before the default went on, with all but two of its 546 cases: those two turn every switch on by name (below).

## Tests

**A suite of its own,** `tests/test_search_mate_check.cpp`, 14 cases, written from the rulebook. It starts no thread. The main ones:

- a mate on one board, with the whole answer held field by field;
- a move that stalemates, which is no mate;
- a check that runs from timeline −1 to a king on +1, answered only by a knight's quiet move on timeline 0 between them: all nine legal answers hold that move. Without the knight the same move mates, and the check finds it;
- a move that leaves another board unplayed, and a pinned rook's mate: both dropped. A mate by a move onto an inactive timeline: found;
- 880 turn starts of random games on small boards against generators alone: 101 have a mate by one move, and the check's answer is the first of them each time. It claims none at the other 779;
- where it proves no mate, the search equal node for node to the one with the check off: 200 searches, and 77 more with one search kept through a game, its history compared too;
- NM15's second half with the check on: no claimed mate that plain minimax refutes;
- both budgets, the whole one to the node; what a detector must say to be believed, one that throws among them; told to stop between two moves.

**The engine's side:** one case in `tests/test_engine.cpp` (the clock, the stop flag, the end record) and three in `tests/test_threads.cpp` (the shared cap, twice; only the main thread runs it). Three more hold the mates mode: the default search at four mates, the second judge, and `--jobs`.

**36 planted faults,** one at a time in private copies, were each caught by at least one case.

**Changed on purpose.** Each read the root's own search at a mate in one, which the check now answers, or listed every switch:

| Case | Change |
| --- | --- |
| Five cases of `tests/test_mates_in_one.cpp`, and the others that share their options | Run with the check off |
| `mates_the_program_fails_on_a_planted_miss_...` | The program has no such switch. It expects "never searched" at the mate by one move, and holds the searched child at a mate of two moves |
| `mates_the_program_prints_counts_...` | Compares the program with the whole default search, the check on |
| `protocol_mate_scores` | Holds `score mate 1 lowerbound nodes 0` from the check, and `score mate 1` from the search with the check off |
| `evalshare_the_exit_status` | With the heuristics off: the check leaves one of its two positions no evaluation to time |
| Two cases of the heuristics' suite that turn every switch on | The check stays off: it enters no node for them to hold |
| `mates_the_programs_search_is_the_default_search_...`, `heuristics_options_...`, `evalshare_heuristics_and_switches_...`, `tools/tests/test_searchcheck_expect.py` | The new switch and its numbers added to the list |

## Reviews

Two agents that had not seen it built checked it, one by trying to break the code and the tests, one by holding every figure in these papers to the raw files.

**The code.** About 16,000 starts of random games under 12 rule sets, against a walk of the state machine of the reviewer's own: no false mate, no missed mate, and no search changed. 1,387 more with one search kept through recorded games: none changed. It found three faults in how the check ended, all mended, each with a case:

- a detector that threw lost the engine its turn. Now that move is left undecided and the search goes on;
- helpers that used up a shared node cap ended the main thread's check. At 300 nodes on eight threads that lost 194 of 454 mates. Now only the stop flag and the clock end it;
- two comments promised a legal turn whatever happens. A root whose generator yields nothing may still need its detector's retries, and the check may have used some of the clock that bounds them.

It also showed that the second judge shares its search with the detector, which is why the naive one is asked now; and thirteen of its own planted faults got past the tests. Seven of those are caught now, and one is what the check is meant to do since the second mend above. The other five change no answer: a detector call given 0 nodes, helpers that read the clock for themselves, history cleared after the mate, a colder evaluator cache, and a table in the counting tool that isn't always cleared.

**The figures.** About 150 confirmed. A dozen sentences of this report said more than the files do, or had gone stale; all are mended.

**Not checked by anyone:** races, by a thread sanitiser. This machine has none.

## The sanitiser jobs, estimated

Ruling 46 of [G1c-driver.md](G1c-driver.md) asks for pairs measured under the same sanitiser before a push, so that is still owed. As in the turn-order report, each job's suites were run before and after the change in the sample that a sanitiser build takes: Release, processor time, two pairs at the same time each, the larger growth given. Before is `phase-1c-search` at `9d73e3c`.

| Job | Growth here | The slowest of CI's runs that passed on 1 January | Times the growth | Mark |
| --- | ---: | ---: | ---: | ---: |
| Address and undefined behaviour, widest path | 1.014 | 2,128 s | 2,158 s | 2,700 s |
| Scalar path, first half, where the new suite is | 1.026 | 1,993 s | 2,045 s | 2,700 s |
| Scalar path, second half | 1.000 | 2,337 s | 2,337 s | 2,700 s |
| Thread, the suites that start threads | 1.058 | 891 s | 943 s | 2,400 s |
| Thread, the other suites | 0.992 | 1,333 s | 1,322 s | 2,400 s |

On the slowest runner on record, by the travel-fix report's figures, the two scalar jobs come to 2,639 s and 2,643 s.

The runs are 53055004680 and 53058336916, both of `c0886b4`'s code, and 53069480338 of `9d73e3c`. In the last the first two jobs failed (below), so their times here don't have the travel fix's suite in them.

**What failed those two jobs is mended here.** CI's run of `9d73e3c` stopped at `tests/test_search_neutral.cpp`, line 446, which came with the travel fix: it gave the scorer `ordering_values(net1())`, a temporary, and the scorer keeps a reference to it. AddressSanitizer reported a use after its scope had ended. It was a fault of the test and not of the search, which keeps its ordering values itself. At the owner's word the test now gives the values a name. This machine can't run AddressSanitizer, so the mend was shown another way: with a scorer that refuses a temporary when it is compiled, the old line is refused and every source that makes a scorer compiles. Both new suites and their neighbours, 79 cases in a sanitiser build's sample, also pass with undefined-behaviour traps and the library's own assertions on, which is all that this compiler has. CI has still to show it, and how long the two jobs take with both new suites in them.

**Timing cases.** A few cases that count nodes against a clock or a cap fail now and then on this busy machine, on the base as with the check. At 60 runs each, `threads_node_clock` failed 29 times with it and 25 without, and three others once or never on either.

## Checks

All on this desktop (Ryzen 9 9900X, Windows 11, MSYS2 ucrt64 g++ 16.2.0, Release, warnings as errors), 1 January 2027, on the merged tree, beside other sessions' work.

| Command | What it printed |
| --- | --- |
| `cmake --build build/engine` | No warning |
| `tools/run_tests.py`, the copied suite | "total 366 0 3"; "inventory: 29 suites as recorded" |
| `tools/run_tests.py`, Fractal's suite, in the run that recorded its inventory | "total 577 0 0" |
| `tools/check_inventory_split.py`, both of CI's lines | "29 suites and 577 cases of fractal-tests.tsv, each in exactly one half or named as left out", twice |
| `tools/check_provenance.py` | "221 copied files; 171 unchanged, 50 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "20 search sources, 0 findings" |
| `tools/check_bench.py`, on the widest path and with `FRACTAL_SIMD=scalar` | "the signature is 8050456387791927434, as pinned", twice |
| `tools/check_selfplay.py`, and with `--short` | "the slice checksum is 428742246481572561, as pinned"; "the short run's slice checksum is 1319265085602171662, as pinned" |
| `fractal-searchcheck`, CI's four lines | "checksum as expected" and "findings: 0" at each |
| `fractal-searchcheck --mates start`, the whole count, and every 150th position | above; "findings: 0"; "checksum as expected: 9202268563021181403" |
| The tools' own tests | "Ran 193 tests"; "OK" |
| `oracles/harness.py verify` | Exit 0 |
| `oracles/harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED" |

**Not run:** the long cases; `fractal-legality --verify` and the nightly tier, since no copied file changed here; anything under the address or the thread sanitiser; and CI.

## What this does not show

- **Strength under §12.3,** with a trained net, at longer searches or on the clock.
- **A mate by a turn of two or more moves** is the search's to find, as before. So is one that needs more than 10,000 detector nodes.
- **Mates below the root.** The check is at the root alone.
- **NN12's workload changes a little:** at a position with a mate by one move there is now no evaluation to time. Not measured.
- **The budgets' sizing** (entry 28) is owed on the finished search, as the turn-order and travel-fix reports say.

## What the spec says now

For the owner's next revision, with the rows of the turn-order and travel-fix reports. The first three touch committed decisions.

| Where | What it would say |
| --- | --- |
| §1 and §5.2 [NF13] | The search never plays part of a turn to find out whether it is legal. The root's mate check may play a single move to see whether it is a turn by itself |
| §5.4 [NT5] | The root may also play the turn that its mate check proved |
| §6's table and §6.3 [NA6] | A detector that terminates having found no legal turn gives a verdict under §5.4 or in the root's mate check |
| §6's table [NA7], §6.1 before step 1, §6.4 | The mate check, its three limits and its look at the clock; on the list that G3 ablates |

## Rulings needed

1. **The whole check's limit, 100,000.** The other limits were ruled.
    - (a) As built. The most it cost here is about a third of a second, at one start position in 15,371.
    - (b) 30,000. On the start positions it finds the same mates and costs at most about a third as much. But the dearest mate but one needs 29,411, so wider positions than the start games' would have no margin.
    - At any limit from 5,791 up, NM16's count stays at 475, because the search finds at depth one what the check then misses. At 5,791 itself the check would miss 21 mates and not one.
    - **Recommended:** (a).
2. **NM16's first clause.** It is met at every position that the count can decide. Three things to know. Ruling 3 of [G1c-mates.md](G1c-mates.md), how it is read at the undecided ones, is still open. No CI target has printed the count, and that report let its counts stand only once CI has reproduced them. And it rests on the second judge (4). **Recommended:** record the clause as met, with the undecided count beside it, once CI has printed the line of ruling 3 below.
3. **The line for CI.** Ruling 6 of `G1c-mates.md`, a delegate's that is still to be confirmed, holds it back until it passes. Here it does: 4 of 4 mates in its 103 positions, exit 0, and the whole set has been run. It is in the workflow on this branch, with the checksum 9202268563021181403. It has not run in CI yet. **Recommended:** keep it.
4. **The mates mode's second judge and `--jobs`.** They change the tool that counts NM16's mates, not its checksum's definition. Where the judge doesn't finish, the mate still counts on the detector's word and is printed as unfinished; none was. **Recommended:** accept.
5. **The spec's words** above, in the next revision. **Recommended:** yes.

## How to merge

- **Into `phase-1c-search`.** The branch holds that branch as of `9d73e3c` (pull requests 14, 16, 17 and 18), so it goes in without a conflict while nothing newer does.
- **The merge was made here,** in a commit of its own. All 19 conflicts were two additions to the same list, and both sides were kept. The pins and NM16's two counts were then taken again on the combined search, as the travel fix's report asks. The work before the merge ends at `60e3cf9`.
- **Before a push:** the sanitiser jobs' projection (above). `phase-1c-search` itself still has the test that fails two of them: this branch brings the mend.
- **Pull request 15,** `1c-Self-Play-Adjustment`, was merged first, and this branch was brought up to it in a merge of its own (`a521f86`).
- Change 3, the rule for loops in self-play, is no part of this. A branch for it exists, `phase-1c-loop-rule`.

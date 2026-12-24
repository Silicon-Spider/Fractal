# G1c: step 10, a part report

Step 10 of spec §14.2 reads "NM15 and NM16, determinism on every CI target [NE4], and the evaluation's share of search time [NN12]". This report says where each of those stands on `phase-1c-search` and where its evidence is. **It is a part report, not G1c's closing report: G1c has not passed and does not close from the machine this was built on** (the first delegate's decision of 4 December 2026; [G1c-driver.md](G1c-driver.md), "Delegate decisions").

- **NM16's first clause is not met.** The default search, which has the eight pruning devices on since 24 December 2026, finds 462 at depth one and misses 13 of the 475 start-set positions where the enumeration shows a mate in one. With every switch off, the default until then, it finds 465 and misses 10: seven known mates in one are lost with the devices and none gained over the 503 known on either, past the tenth delegate's line of six. No false mate on either. Every count is the MacBook Air's under Apple clang.
- **NM16's self-play clause is not met.** In a reading of 251 of its games, 6 end undecided with every switch off and 8 with all eight on. Game 600 of the pinned slice ends undecided; since 24 December the pin names it, and the check's line says "NM16 NOT MET" at every run. The 1,000 games are not run.
- **The eight devices are on by default since 24 December 2026, by Fergus's ruling** ([G1c-rulings-2026-12-24.md](G1c-rulings-2026-12-24.md)). He ruled road (i) of ruling 1 of [G1c-heuristics.md](G1c-heuristics.md), with the refused recording and the seven lost mates named in the question. The last commit is on the branch as verified (`f9e17d5`). The pin tool was changed first so that a pin holds its games' ends and names an undecided game by number (ruling 18 (a) of [G1c-selfplay.md](G1c-selfplay.md)), and both self-play pins were then recorded once. Until that day the devices were in behind switches with every switch off and the commit was kept out.
- **NN12 has readings only.** On the MacBook Air's NEON path with test net 1, over 467 record positions, the share reads 64.5% to 64.8% at depth 1 with every switch off and 64.0% to 64.1% with all eight on (three runs each), and 69.0% to 70.1% and 69.8% to 70.1% at depth 2 under a limit of 100,000 nodes a search (`docs/MEASUREMENTS.md`, entry 27). **Every reading is above one half.** Neither figure is a verdict: the verdict is the desktop's, on the finished search and on the workload Fergus rules ([G1c-evalshare.md](G1c-evalshare.md), ruling 1). The finished search is the all-on search, by his ruling of 24 December; the workload he left open that day (ruling 4 below).
- **What waits for the desktop:** NN12's verdict; `AGENTS.md`'s list under g++ with the AVX-512 path, and the nightly tier; nodes a second of record; the sizing's bytes and time. **What no longer waits for Fergus:** the last commit, and the search for NM16's 1,000 games and the sizing of the generator's budgets, which he named on 24 December as the all-on search; both runs are the session's to make next. **What waits for Fergus:** the cure of NM16's two clauses, rulings 4 and 5 below, which he left open, and the other rulings of part c's reports ("What waits", "Rulings needed").

Everything else step 10 names held on every CI target with every switch off: NM15 in the suites, NM16's `bench` clause and its Lazy SMP clause, and NE4 by the pins (run 51191853150 of `7831656`, NN12's tool, the last push of code before the ruling; all twelve jobs passed). With the eight on, every figure that moves was printed on this laptop alone when this was written: the push that carries this text is the first to run them on CI's targets, and its runs are recorded with the next push ("NE4 on every CI target").

**The machine and the compilers.** Every count and time here that is not CI's is the session's MacBook Air (Apple M4, 10 cores, 16 GB, fanless, macOS) under Apple clang 15.0.0 with libc++, Release, the NEON path. CI's four build targets are linux g++ and clang on x86-64, Windows MSYS2 ucrt64 (g++ 16.2.0) and linux arm64 (g++).

## Step 10, clause by clause

| Clause | What holds it | Where it stands |
| --- | --- | --- |
| NM15, first half: with pruning, reductions, the null move and the candidate limit off, the search's value equals plain minimax over the generator's turns | `tests/test_search_base.cpp`, `test_search_driver.cpp`, `test_search_quiescence.cpp` and `test_search_heuristics.cpp` (136 cases), against a reference written apart in the tests | Holds: every case passes on CI's four targets and under the address and undefined-behaviour sanitisers on both kernel paths, and the base's suite under ThreadSanitizer too (run 51191853150) |
| NM15, second half: with them on, no proven mate that the plain search refutes | The same suites: every proven claim of every node checked against the reference, the candidate limit on, quiescence on, each pruning device alone and all eight together | Holds in the suites, whose cases set the switches themselves, each device alone and all eight, at the defaults' numbers and far from them. The engine's defaults are on since 24 December 2026 |
| NM16: every mate in one in the start games is found at depth one | `fractal-searchcheck --mates` ([G1c-mates.md](G1c-mates.md)) | **Not met:** 462 found, 13 missed of 475 on the default search, the eight on; 465 and 10 with every switch off. This laptop's counts alone: CI runs no line of the mode |
| NM16: 1,000 self-play games end in a verdict or the cap with no illegal turn | `fractal-selfplay` ([G1c-selfplay.md](G1c-selfplay.md)) | **Not met, and not run:** 6 of 251 games end undecided with every switch off, 8 of 251 with all eight on; no fault in either. Game 600 of the slice ends undecided and the pin names it |
| NM16: the `bench` node count is equal on every CI target | `tools/check_bench.py` against `tools/inventory/bench-signature.txt` | Held with every switch off: 15630643317106850130 "as pinned" on the four targets, on the default kernel path and on the scalar path. With the eight on the signature is 10783869319108338455, here on NEON and on the scalar path; CI's targets run it first on this push |
| NM16: a Lazy SMP run returns a legal turn | `tests/test_threads.cpp`, `threads_lazy_smp_returns_legal_turns` and fifteen more | Held on the four targets and under ThreadSanitizer with every switch off. With the eight on, the suite's 16 cases pass here; CI's targets run them first on this push |
| NE4: determinism on every CI target | The pins: `bench`, the search check's four lines, the self-play short run, and the slice in its own workflow | Held for every pin with every switch off, the slice's four jobs on the pull request among them (run 51357014623). With the eight on, four pins move and are recorded; CI's targets run them first on this push |
| NN12: evaluation takes at most half of search time | `fractal-evalshare` ([G1c-evalshare.md](G1c-evalshare.md)); `docs/MEASUREMENTS.md`, entry 27 | **Readings only,** on this laptop's NEON path; no verdict |

## NM15

The clause is held by the search's four suites, each against a reference search written apart from the engine in the tests (`tests/search_reference.hpp`), on tiny multiverses.

- **The base** ([G1c-base-search.md](G1c-base-search.md)). With the candidate limit off the search's value equals plain minimax on all 366 comparisons: 82 positions at depths 1 to 3, with the bootstrap net and a test net. With the limit on, the same comparisons give 31 proven mates and none is refuted.
- **The driver** ([G1c-driver.md](G1c-driver.md): iterative deepening, aspiration, the table). The 366 comparisons in four variants of the driver, 1,464 searches, all equal plain minimax with the limit off; with it on, 732 comparisons give 64 proven mates and none is refuted.
- **Quiescence** ([G1c-quiescence.md](G1c-quiescence.md)). With the candidate limit and the evasion cap off, 264 roots at depth 1 equal the reference, and every proven claim of the 58,922 nodes visited is true of it. With every default on, 7,386 proven claims are true of it and none is false.
- **The pruning devices** ([G1c-heuristics.md](G1c-heuristics.md)). With the limit and the cap off and every other switch off, history on or off, the root's value is the reference's, exact and proven (the report's NM15 (a)); with each device on alone and all eight on together, every proven claim of every node of the suite's searches is true of the reference at the depth it is of (its NM15 (b), `check_h_nodes`).

**What the clause does not reach.** It is a clause about tiny multiverses, and it is held there. On the record games the search check finds nothing at CI's parameters ("findings: 0"), which is a check of the search's own invariants and not a comparison with a reference. The seven mates in one lost with the devices on are not NM15's: no claim there is false, the search claims less ([G1c-mates.md](G1c-mates.md), "The kept tree, all eight on").

## NM16

**Mates in one at depth one: not met.** The whole of it is [G1c-mates.md](G1c-mates.md); its first lines are this report's. The cause of the ten misses is the order in which the root's turn generator yields turns under its budgets; the cause of the seven lost with the devices on was measured on 21 December and is the scorer's layout once killers or history are on ([G1c-heuristics.md](G1c-heuristics.md), ruling 23). Nothing of the search was changed for either. On 24 December 2026 Fergus ruled the eight on with the seven named, and the clause recorded as not met at 13 of 475 on the default search ([G1c-rulings-2026-12-24.md](G1c-rulings-2026-12-24.md)); which of ruling 7's alternatives cures it is still to choose, after the sizing's figures. Rulings 3 and 6 of that report are a delegate's decisions, for Fergus to confirm or reverse.

**The 1,000 self-play games: not met, and not run.** The tool, its pinned slice of forty games and its short run are in ([G1c-selfplay.md](G1c-selfplay.md)). Until 24 December 2026 a change of the default search whose slice held an undecided end was not recorded (the fifth delegate's condition 12), and the rule kept the eight devices off twice. Fergus's ruling of that day gives the pin another form: it holds how its games ended and names each undecided game by number, a run that reproduces them with no fault passes, and its line says "NM16 NOT MET" each time. The slice's pin names game 600 (that report, "24 December 2026"). The reading of 251 games in both configurations is `docs/MEASUREMENTS.md`, entry 25: with every switch off 172 games end in a verdict, 73 at the cap and 6 undecided; with all eight on 172, 71 and 8. No game had a fault. The 1,000 games are run on the all-on search, which Fergus named as the finished one on 24 December; they are not run yet.

**The `bench` signature: held with every switch off, and recorded again with the eight on.** `fractal bench` printed 15630643317106850130, "as pinned", on each of CI's four build targets, once on the runner's best kernel path and once with `FRACTAL_SIMD=scalar` (run 51191853150), and here on NEON and scalar. With the eight on it prints 10783869319108338455 here on both paths, the pin since `f9e17d5`; CI's targets run it first on this push. The signature is a hash of the whole trace and not the total of the nodes ([G1c-protocol.md](G1c-protocol.md), ruling 23).

**A Lazy SMP run returns a legal turn: holds.** `threads_lazy_smp_returns_legal_turns` plays 2, 4 and 8 threads on four positions under `nodes 300` and `depth 1`, 24 legal turns ([G1c-engine.md](G1c-engine.md)). The suite's 16 cases pass on the four build targets and under ThreadSanitizer, in the job of the suites that start threads (147 cases with the engine's, the protocol's and the self-play tool's; no report in run 51191853150). CI's run of `630cfc5` failed one of those cases once, by a race in the case's own gate and not in the engine; it is mended in the test ([G1c-heuristics.md](G1c-heuristics.md), "Carried onto `phase-1c-search`").

## NE4 on every CI target

Every figure of the second column was printed by each of the four build jobs of run 51191853150 and by this laptop, with every switch off by default. The third column is the tree with the eight on by default, `f9e17d5` and after: this laptop's figures (Apple clang 15.0.0, the NEON path, 24 December 2026), each a pin where the row has one. No CI target had printed them when this was written. The push that carries this text runs them on the four targets, and what those print is recorded with the next push.

| What | On every target, every switch off | The eight on, this laptop |
| --- | --- | --- |
| `bench`, on the best path and on the scalar path | 15630643317106850130 | 10783869319108338455 |
| The search check, `--driver plain` | 10077710911993804378 | the same |
| The search check, `--quiescence 0 --heuristics off` | 1885327506247645378 | the same |
| The search check, `--heuristics off` | 15845254965699778106 | the same |
| The search check, its defaults | 15845254965699778106 | 3953747515176712902 |
| The self-play short run (the slice's forty games to 60 boards) | 15889321310518509463 | 4379147599067268971: 18 verdicts, 22 at the cap |
| The slice (the forty games to the rule's own cap) | 6520802781558933272 | 3231556643579234487: 29 verdicts, 10 at the cap, game 600 undecided |
| NN12's tool, CI's smoke line (printed, not pinned) | 16048113960377990449 | 12852652534692549118 |

- **The slice itself** runs on the four targets in the workflow `selfplay-slice`, on a push that records the pins or changes their tool and on every pull request into `main`. With every switch off (6520802781558933272) its four jobs ran when the pin was recorded, at `8e093da` on 6 December 2026 (run 47649682608), and again on this part's pull request on 23 December (run 51357014623: four jobs, each "the slice checksum is 6520802781558933272, as pinned"; the Windows job took 112 minutes where 6 December's took 46). The pin was recorded again on 24 December with the eight on ([G1c-selfplay.md](G1c-selfplay.md), "24 December 2026"), and the push that carries it starts the workflow twice, as a push of the pins and for the pull request.
- **What no CI target has run:** the mates-in-one mode (ruling 6 of [G1c-mates.md](G1c-mates.md)), and, until the runs of the push that carries this text, every figure of the tree with the eight devices on. Those are this laptop's alone.
- **In the engine object,** one thread under `nodes`, and under `Nodestime` with clocks given, reads no clock: two engines whose clock seam throws when read give the same records byte for byte ([G1c-engine.md](G1c-engine.md)).

## NN12

The tool is `fractal-evalshare` ([G1c-evalshare.md](G1c-evalshare.md)): a builder's work checked by three independent verifiers over two rounds, 19 cases, a smoke line in CI's four build jobs, pushed as `7831656`. It measures the search it is given, adds no seam to the search or the evaluator, and moved no pin. Evaluation time is the sum of the evaluator's own four phase timers.

**The readings** (`docs/MEASUREMENTS.md`, entry 27; 23 and 24 December 2026). The same command in both configurations, three runs of each, one at a time, on the pushed tree's build: the MacBook Air, Apple clang 15.0.0, the NEON path, test net 1, every 50th turn start of each of Phase 0's buckets over the record games (467 positions), with the owner's programs running beside them. Over all the positions a workload finishes, a run's figure the median of its passes:

| Workload | Configuration | Positions | Run 1 | Run 2 | Run 3 | Lowest and highest pass |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| (a) depth 1, no node limit, three passes a run | every switch off | 467 | 64.5% | 64.6% | 64.8% | 64.4% to 65.5% |
| (a) | all eight on | 467 | 64.0% | 64.0% | 64.1% | 63.9% to 64.1% |
| (b) depth 2, 100,000 nodes a search, one pass a run | every switch off | 400 of 467 | 70.1% | 69.4% | 69.0% | 69.0% to 70.1% |
| (b) | all eight on | 422 of 467 | 69.8% | 69.8% | 70.1% | 69.8% to 70.1% |

- **Every reading is above one half,** in each bucket, run and pass (54.5% to 76.1%). The two configurations fall on the same side of it, so the case the twelfth delegate set aside for Fergus, the two on different sides, does not arise.
- **Neither is NN12's measurement, and nothing here says the clause is met or not met.** The verdict is the desktop's, on the search Fergus names as finished and the workload he rules (the first delegate's conditions; the twelfth's decision 1.8). These are the NEON target's readings on a machine that was not quiet.
- **Nothing was changed to move the share:** no file of the search, the net, a budget or a default (the twelfth delegate's condition 47).
- **If the desktop reads as this machine does, NN12's bound does not hold as §8.5 words it,** in either configuration and on either workload. What follows then is Fergus's: the register holds NN12 as committed and retrofittable, and §8.5 names the attack channel as the risk. Nothing is proposed here.

**Ruling 1's recommendation, reconsidered as it asked.** The tool's report recommended (a) as the measurement of record with (b) beside it, "reconsidered if the two readings differ by more than their passes' spread". They do: (b) reads 4.8 and 5.8 points above (a), where runs and passes are within 1.1 points. So the workload moves the figure by about five points here. It does not move the side of one half. (a) is still what §8.5's words describe, a fixed depth with no position left out; (b) is nearer the trees a game searches, but it leaves out 67 or 45 of the widest positions, a different set in each configuration, and with them all or half of the bucket from 100 to 199 boards. The recommendation stands for that reason, with (b)'s figure always given beside it; the choice is his.

## CI's run of the tool's push

Run 51191853150 (`7831656`, 22 December 2026, 22:56 to 23:34 UTC): all twelve jobs passed at the first attempt. Each sanitiser job is given beside the projection made before the push ([G1c-driver.md](G1c-driver.md), "The push of NN12's tool, projected on these bases"; the eleventh delegate's condition 5).

| Job | Projected | Took | Its step | Runner |
| --- | ---: | ---: | ---: | --- |
| Address and undefined behaviour, widest path | 2,331 s | 1,625 s | 1,174.8 s | AMD EPYC 9V74; AVX-512 |
| Scalar path, first half | 2,563 s | 2,034 s | 1,776.4 s | AMD EPYC 7763; no AVX-512 |
| Scalar path, second half | 2,688 s | 1,783 s | 1,604.4 s | Intel Xeon 6973P-C; AVX-512 |
| Thread, the suites that start threads | 1,202 s | 938 s | 772.0 s | AMD EPYC 7763; no AVX-512 |
| Thread, the other suites | 1,841 s | 1,188 s | 1,049.4 s | AMD EPYC 9V74; AVX-512 |
| Thread, the copied suite | not projected: the push leaves it as it was | 1,059 s | 966.2 s | Intel Xeon Platinum 8573C |

- No step's rate is above its reference, so no base is restated upward (the eleventh delegate's decision 1.11 (d)). The job of the suites that start threads took 166 s beside its step, 10 s more than the 156 s its base allows, which is its allowance from here on. The rows are in [G1c-driver.md](G1c-driver.md), "CI".
- **The copied suite under ThreadSanitizer took 966.2 s, the longest on record, against its step limit of 1,200 s.** This push changes nothing in that job; its runner was the model that is the slowest on record for the scalar path's second half (908 s for this step on the same model in run 50489898802). The limit is Fergus's alone (the eleventh delegate's note; ruling 5 below).
- The workflow `selfplay-slice` did not start on this push, which changes none of its four paths.

## What waits

**For the desktop** (the first delegate's conditions): NN12's verdict and NM6's split of record; `AGENTS.md`'s list under g++ with the AVX-512 path; the nightly tier; nodes a second of record; the sizing's bytes and time, with the margin under the 2 GiB ceiling. G1c's closing report waits for these.

**For Fergus:**

- **The last commit no longer waits:** he ruled it in on 24 December 2026 ([G1c-rulings-2026-12-24.md](G1c-rulings-2026-12-24.md)), and it is on the branch as `f9e17d5`.
- **NM16's 1,000 games and the sizing of the generator's budgets no longer wait for a search to be named:** it is the all-on search, and both are the session's to run. **The budgets' values,** and the cure of each of NM16's two clauses, are his after those figures (ruling 7 of [G1c-mates.md](G1c-mates.md); ruling 2 of [G1c-selfplay.md](G1c-selfplay.md)).
- **NN12's workload** (ruling 1 of [G1c-evalshare.md](G1c-evalshare.md)) and that report's seven other rulings.
- **The rulings of part c's reports.** He gave the base's 25 on 4 December 2026 ([G1c-rulings-2026-12-04.md](G1c-rulings-2026-12-04.md)). Open: the driver's 46, quiescence's 44, the engine's 29, the notation reader's 30, the protocol's 40, the heuristics' 32, the self-play tool's 18, the mates mode's 13 and NN12's tool's 8, with every delegate decision in them, each "for Fergus to confirm or reverse".

## Checks

- **Since 24 December 2026 the tree's code is not `7831656`'s:** the pin tool's two commits, the last commit of the pruning heuristics and the pins. The checks of `AGENTS.md`'s list on that tree, the pins, the two mates lines, the compilers and the sanitiser measurement are in [G1c-heuristics.md](G1c-heuristics.md), "For the tenth commit", the part of 24 December. The two lines below are of this report as first pushed.
- **The code of this report's tree was `7831656`'s:** the push that carries this report changes documents alone. The checks of `AGENTS.md`'s list on that code, the pins, the slice, the two mates lines, the four compilers and the sanitiser measurement are in [G1c-evalshare.md](G1c-evalshare.md), "Carried onto `phase-1c-search`", and CI's run of it is above.
- **After this report's text:** the documents check "0 problem(s)"; provenance "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; the copy check "0 match(es) to settle, 3 waived"; the search-call check "20 search sources, 0 findings"; `harness.py verify` "ok" for each of its 8 parts. The build, the suites, the gate and the pins were not run again: no source, test, tool, inventory or workflow file differs from `7831656`.

## Rulings needed

1. **Step 10 is reported in part, and the pull request of part c is opened with two clauses of NM16 not met.** **Decided by a delegate** (the twelfth, 21 December 2026; its condition 48), for Fergus to confirm or reverse. The pull request says so in its first lines. The session does not merge it, and by the second delegate's reading a merge gives no ruling: the rulings are his words, recorded in `docs/gates/`. **Recommended:** confirm, and say with the merge, if he merges, which rulings he gives.
2. **NM16's first clause.** **Ruled in part on 24 December 2026** ([G1c-rulings-2026-12-24.md](G1c-rulings-2026-12-24.md)): the eight devices go on as verified, with the seven lost mates named, and the clause is recorded as not met at 13 of 475. Its cure is not ruled. As asked: Ruling 7 of [G1c-mates.md](G1c-mates.md): it is not met, and nothing of the search changes for it before he rules. With it, rulings 1 and 23 of [G1c-heuristics.md](G1c-heuristics.md): whether the eight devices go on with seven known mates in one lost. **Recommended:** as those reports recommend; nothing is added here.
3. **NM16's self-play clause.** **Ruled in part on 24 December 2026** ([G1c-rulings-2026-12-24.md](G1c-rulings-2026-12-24.md)): ruling 18's alternative (a), the pin holding its undecided games by number and saying "NM16 NOT MET", and the all-on search named as the finished one for the 1,000 games. NM16's words, or a third end in ND13 (ruling 2 of that report), are not ruled. As asked: Ruling 18 of [G1c-selfplay.md](G1c-selfplay.md): neither search meets the clause over 251 games, and the 1,000 are run on the search he names as finished. **Recommended:** as that report recommends.
4. **NN12.** **Left open by his word on 24 December 2026** ("Leave both open"). Ruling 1 of [G1c-evalshare.md](G1c-evalshare.md), the workload, with the readings of entry 27 in view; and whether the desktop's measurement waits for the finished search or is made in both configurations now. The alternatives for the second: (a) the desktop's measurement waits for the finished search, as the delegates read it; (b) it is made in both configurations when the desktop is next used, with the commands of entry 27, which gives the verdict for whichever of the two he names and takes NN12 out of what waits on the last commit. **Recommended:** (b), since the two configurations read within a point of each other here and the measurement decides nothing about the last commit; a search that is neither of the two would be measured again. On the workload, (a) of record with (b) beside it, as that report recommends and as reconsidered above.
5. **The copied suite's step under ThreadSanitizer took 966.2 s of its 1,200 s in run 51191853150.** **Left open by his word on 24 December 2026** ("Leave both open"); it took 687.1 s and 788.1 s in the two runs since (51350337538 and 51357014612). Nothing of part c changes that job. The alternatives: (a) leave the limit, and treat a cancelled step as the runner's draw, run again once; (b) raise the step's limit within the job's cap of 60 minutes. **Recommended:** (b) at his word, since a step cancelled at its limit gives no evidence and the job ended 2,541 s under its cap; nothing is changed without it.

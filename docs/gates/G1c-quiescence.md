# G1c: quiescence

The third piece of step 8 of spec §14.2: the value at the horizon, the capture search with its scorer and exchange test, evasions in check, check status from the evaluation's royal flags, and the table at the horizon (§6.2 [NA5], and the parts of §6.1 steps 1, 2, 3 and 10 that quiescence needs). It was built on the driver ([G1c-driver.md](G1c-driver.md)), on `phase-1c-search` at `908f864`, and carried onto `a38bf25` (the engine object, 5DUCI and bench: "On the engine's base", below), under the conditions of `docs/gates/G1b.md` ruling 11 and of the delegate decision of 4 December that part c may be built and tested on the session's MacBook Air (Apple M4) rather than the desktop. Every figure below was measured on that machine under Apple clang 15.0.0. The builders' sections are as they wrote them, corrected where the reviews found them wrong; "The reviews", "On the engine's base", the fault table and rulings 42 and 43 are the fixing round's; "The suite under the sanitisers" and ruling 41, a delegate's decision, are the sanitiser sample's follow-up.

**Result.** Quiescence is built and on by default (`quiescence_turns` 2). With `quiescence_turns` 0 the search is the driver's, node for node; with it on, the search equals plain minimax with Q at its horizon where it must, and reported no false claim and no false mate anywhere it was tried.

- **No search pin moved.** The driver's, the base's and the table's suites keep every expected value: where they take the search's default options they now set `quiescence_turns = 0` (in `driver_options` and at the driver's pins, the one place that builds its options by hand). `fractal-searchcheck` on CI's parameters prints 10077710911993804378 with `--driver plain` and 1885327506247645378 with `--quiescence 0`, the two checksums CI prints today (it compares neither: "The reviews", finding 2 of the checks review).
- **One pin moved on purpose: the bench's.** The engine builds its searches from the search's defaults, so `fractal bench` now searches with quiescence: its signature was recorded again by its own command ("Pins").
- **The new default's checksum** on CI's parameters (`--depth 2 --nodes 1000 --stride 50 --net test:1`, the default `--quiescence 2`) is 15845254965699778106, "findings: 0".
- **NM15 with Q at the horizon.** With the candidate limit and the evasion cap off, 264 roots at depth 1 (quiescence 0 and 2, the capture cap 0 and 8) equal the reference, exact and proven, with no deeper cut; every proven claim of every node visited (58,922) is true of it. With every default on, 7,386 proven claims are true of it and none is false.
- **Faults.** The builders' 48, the three reviews' 61 and 13 of the fixing round's were planted again on the final sources, each alone: see "Faults planted" for what each caught and the few left, each with its reason.

## On the engine's base

**The merge.** The builders' two commits were made in their own worktree on `908f864`. The session carried them onto `a38bf25`, the branch's pushed head, which holds the engine object, 5DUCI, bench and the option `SearchOptions::root_detector_retries`. The only conflicts were in `include/fractal/tt.hpp` (the tag's comment) and `src/search.cpp` (`check_options`), each resolved by keeping both sides. The merged tree was then built and run before anything was changed:

- **The search did not change.** `fractal-searchcheck` on CI's parameters printed 10077710911993804378 with `--driver plain`, 1885327506247645378 with `--quiescence 0` and 15845254965699778106 by default, "findings: 0" each, the three numbers of the builders' tree.
- **The table's and the driver's suites** passed whole (53 cases). The tag case of `tests/test_tt.cpp` set only seven fields in turn, the retries among them: it now sets all eleven, the four quiescence options and the exchange test's switch included. Sections 16 and 17 of the driver's suite (the root's retries) pass with its helper's `quiescence_turns = 0`.
- **The engine's, the protocol's, the threads' and the time manager's suites,** with quiescence on by default (the engine builds its searches from `SearchOptions`' defaults), passed but for one case, and that one by the depth bound alone (below). No case was a fact about the old search's tree, and quiescence was not switched off in the engine for any case.

**The depth bound.** `Search::run` refuses a depth above kMaxPly - `quiescence_turns`, 253 by default. Before this round the engine asked kMaxPly (255) for every go with no depth limit, and clamped `go depth N` to 1 to kMaxPly: every such go would have ended Failed. The callers:

| Caller | Asked with no depth limit | Asked for `go depth 255` | Now |
| --- | --- | --- | --- |
| `src/engine.cpp` (`Engine::go`) | kMaxPly | 255 | `Search::max_depth()` in both cases: the engine clamps to it |
| `src/protocol.cpp`, `go` | nothing (no depth in the limits) | 255 (its own clamp, 0 to kMaxPly, a syntax rule) | Unchanged: the engine clamps |
| `src/protocol.cpp`, `bench` | nothing | refused above kMaxPly (a syntax rule) | Unchanged: `bench depth 255` searches to 253 through the engine |
| `src/bench.cpp` | asks no depth | | Unchanged |
| `fractal-searchcheck` | its `--depth`, 2 by default | `--depth 255` accepted, then refused by `run` | Refuses a `--depth` above `max_depth()` with a message, exit 2 |

The search gained one accessor, `Search::max_depth()` (kMaxPly - `quiescence_turns`), which `run` itself uses, and the engine clamps a go's depth to it and deepens to it when no depth is given (`include/fractal/engine.hpp`, "The time", says so). No caller computes the number. `engine_a_depth_above_the_searchs_greatest_searches_to_it` holds it: under the default quiescence and with the search-options seam setting 0 and 4 turns, a go of depth max + 1, kMaxPly and 1,000 ends with a turn and is the Search's own outcome at `max_depth()` under the same node limit. Without the clamp each of those gos ends Failed.

**The cases rewritten.** One:

| Case | Before | After | Why |
| --- | --- | --- | --- |
| `engine_nodes_is_the_searchs_node_limit` | its reference Search ran `s.run(p.turn_start, fractal::kMaxPly)` | `s.run(p.turn_start, s.max_depth())` | The case compares a go with no depth limit with a Search to the depth such a go deepens to, which is now the search's greatest depth. The run threw "the depth must be 1 to 253 turns". Every expected value is as before |

**ThreadSanitizer.** The engine's, the threads', the protocol's and the time manager's cases (`engine_`, `threads_`, `protocol_`, `timeman_`: 89 cases) under `FRACTAL_SANITIZE=thread`, RelWithDebInfo, Apple clang 15.0.0, with helper threads running q-nodes and sharing the table at q-roots: "t5d-tests: 89 passed, 0 failed, 89 run", 0 reports (198 s).

## Pins

- **The bench's pin moved, on purpose.** The engine builds its searches from `SearchOptions`' defaults, which now have quiescence 2, so `fractal bench` searches with quiescence. The old signature was 5910712389654120484, the new one 15630643317106850130. It was recorded by its own command, `python3.12 tools/check_bench.py --exe build/engine/fractal --record`, and then checked on the widest path (neon here) and with `FRACTAL_SIMD=scalar`: "the signature is 15630643317106850130, as pinned" both times.
- **The quiescence suite's pins are new** (`quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two`, the tests review's finding 1): the search's defaults with a cache of 256 entries, test net 1, depth 2, on the four positions the driver pins that are not of the base's mate set, the mate in one, and the six funnels. It pins the value, the bound, the line, the nodes, the q-nodes and the depth. **It is recorded again by one command:** `build/engine/fractal-tests quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two | grep '  pin:'`, whose eleven lines, written in the table's own syntax, are copied into the case, with the reason in the gate report. Never by hand from anything else.
- **On the merged tree (with `000a563`) the two pins that move with the default search were recorded again by their commands.** The bench: `python3.12 tools/check_bench.py --exe build/engine/fractal --record`, 15630643317106850130, as before the merge. The self-play slice: `python3.12 tools/check_selfplay.py --exe build/engine/fractal-selfplay --records <t0db> --record`, old 7618870708595925310, new 6520802781558933272; the tool records only a slice with no undecided end and no fault, so every game ended in a verdict or the cap. It took 2,248 s wall and 2,178 s user here (Release, one thread), against 65 to 82 s before quiescence (`G1c-selfplay.md`). What is measured of the cause is in "What quiescence costs in self-play" below: on t0database's every 50th turn start at depth 2 and 1,000 nodes the search built 96,432 generators where it built 8,463; why the slice's three dear games cost what they do is not profiled.
- **On the tree merged with `7e60a2a`,** `python3.12 tools/check_selfplay.py --exe build/engine/fractal-selfplay --records <t0db> --record` wrote both pins: the slice's unchanged at 6520802781558933272, and the short run's, old 18182643913587755519 (beside 7618870708595925310), new 15889321310518509463 (the number the measurement run at 60 boards printed, the eighth delegate's condition 8), beside 6520802781558933272; 2,596 s wall, 2,560 s user. The check after it: "the slice checksum is 6520802781558933272, as pinned", 2,050 s wall; `--short` "as pinned", 14.2 s. The bench's `--record` on that tree wrote 15630643317106850130 again, unchanged.
- **No other pin or checksum was recorded.** The inventories are the session's to record (below).

## The reviews

Three reviews read the builders' work: soundness, the checks with portability and the report, and the tests. Each finding, what changed, and what was left:

| Review, finding | What it found | What changed | Where |
| --- | --- | --- | --- |
| Soundness 1 | The budget rule at q-nodes had no case: a stopped generator read as exhausted passed every default case | The reviewer's probe adopted, over NM15's positions: generator budgets of 1 node and 2 positions, the same with the detector starved, every third generator throwing; every rule and proven claim held by `check_q_nodes`; q-nodes stopped, failed and sent to the detector each counted and required | `quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector` |
| Soundness 2 | A table kept across searches makes a root's proven value one of "at least its depth" | No code change, as the reviewer advised: ruling 14 says it, and that comparisons of roots require `table_cuts_deeper` 0 | Ruling 14 |
| Checks 1 | The suite under address and undefined sanitisers took 4,840 s, past CI's job's 60 minutes | A delegate's decision: the sweeps take a sample in a sanitiser build only, every kind still asserted there | "The suite under the sanitisers", ruling 41 |
| Checks 2 | CI prints the searchcheck checksums and compares nothing | `--expect CHECKSUM`; CI's lines for it are in "For the session". The report now says "prints" | `fractal-searchcheck`, ruling 43 |
| Checks 3 | No case held the q-root's stored best turn | `check_q_nodes`: a depth-0 store whose result a searched turn decided holds that turn, packed, as the table holds a turn (its first three moves, marked whole when that is all of it), replaying to a child searched with the node's best; a stand-pat result or the fallback stores none | `check_q_nodes` |
| Checks 4 | 5 of the 24 "no capture turn" starts are the exchange test's, not the designated move's | Check 6 split three ways; the report and ruling 20 give 5, 6 and at most 13 | "The horizon in numbers", ruling 20 |
| Checks 5 | No case held quiescence equal across kernel paths or from a cleared table | A case of the reviewer's shape, shorter: every tenth position, quiescence 2 and 4, no limit and 37 | `quiescence_is_deterministic_from_a_cleared_table_and_on_every_kernel_path` |
| Checks 6 | Two case names said "is the driver", and ruling 37 gave the wrong reason | Renamed for what they hold; ruling 37's reason is the search's verdict stores | Tests table, ruling 37 |
| Checks 7 | Portability: nothing shown refused; `-Wmaybe-uninitialized` on optionals is a risk only CI can show | Nothing (the new code follows the build notes' rules) | |
| Tests 1 | No pin with quiescence on | 11 pins | "Pins" |
| Tests 2 | The detector at a q-node in check was reached but its result held by nothing (R31, R32) | A q-root in check whose generator stopped: the detector, its witness and the result; a mated q-root whose detector decides, its proof read as mated with the check status held | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| Tests 3 | An aborted q-root could store (R28) | `check_q_nodes`: no store from a node that ended Aborted or Refused, at every node, the main search's included | `check_q_nodes` |
| Tests 4 | No search met a promotion with no capture (R34) | A funnel q-root with a pawn on b7 and nothing to take, under the full scope and under NONE | `quiescence_no_capture_...` |
| Tests 5 | R27 (no stored turn), R19 (defences onto history boards), R14 (the last among equal kinds) | R27: Checks 3. R14: hand-made ordering values with a kind equal to the queen. R19: see below | `check_q_nodes`; two new cases |
| Tests 6 | Check status under ATTACKS ALONE never searched (R10) | A third pass of the check-status case under that scope: 18,183 calls spared, each not a check | `quiescence_check_status_...` |
| Tests 7 | Counters nothing checks (R37 to R40) | `check_q_counters` reconciles q_nodes, q_roots, leaves, stand_pats, checks_spared, q_no_capture and both caps with the reports in seven cases; `q_exchange_refusals` held on a built position where a promoting capture is refused; every field of `SearchCounters` named once under its own name | `check_q_counters`; `quiescence_counters_...` |
| Tests 8 | `take`'s "a later equal turn's proof" branch held by no case (R43); weak closing checks | A case where the root's result is proven only through that branch; the refused counts counted only when the refusal threw; `rooted > 0`; the no-capture case meets 20 q-nodes, not 2 | `quiescence_take_...`; options, tag, depth bound, determinism and no-capture cases |

**R19 cannot fail a case, and why.** `defended_squares` leaves out defences onto history boards (ruling 21). The tests review planted a fault that reads them too, and asked for a position where that changes a verdict. None exists: every move keeps its board's colour (it travels by whole turns), so a defender's defences stand on boards of the defender's colour and the mover's captures on boards of the mover's, and no defence of the opponent's can name a capture's victim on any board, head or history. Ruling 21's exclusion is therefore one no verdict can see. The new case `quiescence_the_exchange_test_no_defence_fact_ever_names_a_victim_on_a_history_board` holds the reason itself on 380 positions (40,637 such defences, each on its defender's boards; 2,771 captures, each onto the mover's), and the branching capture qualifying beside a defence of Black's onto a history board. If a later rule ever let a move change colour, that case fails.

**What was left.** R46 (searchcheck's "facts and move list differ" finding deleted) stays uncaught: no t0database turn start differs, so no CI line can see the finding go, and a position that makes them differ would be a bug in `relation_facts` that its own suite holds. The soundness review's FS (a q-root stores depth 0 over a deeper verdict entry) loses an entry and makes no false claim; the reviewer said no test was needed for soundness. Both are in the fault table.

**The verification.** An independent verifier read `920b48e` and replanted every fault the reviews had left missed, with 18 of its own (V01 to V18). Its verdict: sound, the merge exact, every figure it reran equal, but not finished. What it found, and what now holds each fault (each replanted alone on this tree, built with warnings as errors and run against the case named, the file restored byte for byte):

| Id | Fault | Now |
| --- | --- | --- |
| V01 | the engine clamps a go's depth one below the search's greatest | caught: `engine_go_depth_at_its_edges`. The clamp is now `fractal::go_depth(asked, deepest)` (`include/fractal/engine.hpp`, `src/engine.cpp`), a pure function `Engine::go` uses for the clamp and for the default, held at no depth, -5, 0, 1, 2, the greatest less one, the greatest, one above, kMaxPly and 1,000, for the greatest depths of quiescence 0, 2 and 8. A fault at the call site (a `deepest` one too low) would not be seen: the gos of the engine's depth case stop at a node limit far short of it |
| V02 | a go with no depth limit deepens to one below the greatest | caught: `engine_go_depth_at_its_edges` |
| V03 | the clamp lets depth 0 through | caught by `protocol_negative_depth` (the verifier's run); `go_depth` holds 0 to 1 too |
| V04 | `--expect`: a matching checksum overrides findings | caught: `quiescence_searchcheck_exit_status_and_its_expect`. The tool's exit status is `fractal_searchcheck::exit_status(findings, expected, checksum)` in the new `tools/bench/searchcheck_rules.hpp`, which the suite includes |
| V05 | `--expect` refuses 2^64 - 1 | caught: the same case. The tool reads the value through `fractal_searchcheck::read_expect`, which the case calls |
| V06 | check 6: the exchange-test-off scorer built with the test on | caught: `quiescence_searchcheck_check_six_its_three_reasons`, on a built position whose one capture the test refuses |
| V07 | check 6: every position counted as the designated move's | caught: the same case |
| V08 | the capture band's end read from the bound with `<=` | not caught, and nearly equivalent. A capture turn sums at least C + key, and its key (victim slot x 12 + attacker slot) is 0 only for a promotion that captures nothing by a piece whose kind holds the greatest of 12 distinct ordering values. Only under a net that ranks the pawn or the brawn above every other kind could a turn sum exactly C; there the fault would leave that turn unsearched, a wrong Q and a wrong value. No net the suite uses ranks them so. A random test net that ranks the pawn or the brawn highest could reach it; no such net was searched for. |
| V09 | the unproven fallback stored as a verdict | caught by the budget-rule case (the verifier's run) |
| V10 | a LOWER table entry cuts only above beta | caught by the table case, since the second verification: under each later child's key of the hanging-piece root a LOWER entry of depth 1 worth exactly the null window's beta is planted, and each of those 19 q-roots must end as a table cut of that value. The entry's depth does not matter: the q-root's probe has no depth test, so an entry of depth 0 cuts as well (the third verification's finding 3). The case is not vacuous: an UPPER entry, or one worth beta - 1, fails it. (The first round's reason, "it costs nodes only, never a value", was wrong: without the cut the q-root searches, and the value it returns can differ in its fail-soft part, so a parent's bound and even the root's value can change; every claim stays sound.) |
| V11 | a depth-1 entry overwritten by a depth-0 store | caught: `quiescence_table_the_q_root_stores_and_probes_and_its_entries`. `check_q_nodes` now fails a depth-0 store at a node whose probe found an entry of depth 1 or more (ruling 15), and the table case's planted depth-1 entries reach it |
| V12 | `q_in_check` not counted | caught: the table case. `check_q_counters` now holds `q_in_check`, `stand_pat_cutoffs`, `q_capture_turns` and `q_evasions` (the witness's included) to the node reports |
| V13 | the witness's evasion left out of `q_evasions` | caught: the budget-rule case |
| V14 | `stand_pat_cutoffs` not counted | caught: the table case |
| V15 | the witness path's `skipped` removed | equivalent, by reading, as the verifier said: the path is reached only after the in-check q-node's generator ended Stopped, Failed or Unfit, and each of those ends has set `skipped` already (`src/search.cpp`, the line before the detector) |
| V16 | check 6: legality read from the pseudo-legal move list | caught: `quiescence_searchcheck_check_six_its_three_reasons`, on a built position whose one capture is by a pinned knight |
| V17 | one node more in the search | caught by the pin case (the verifier's run) |
| V18 | `q_exchange_refusals` never counted | caught by the counters case itself, which now holds a position where a capture that is no promotion is refused (its expected count 1) |

- **Check 6's third reason** (a legal capture and no capture turn) has no built position: the case finds the positions among the suite's lists that the function gives it (3 of the 23 with no capture turn), holds each to the definition apart from the function (a capture among `t5d::legal_moves`, and no capture turn first with the exchange test off either), and requires at least one.
- **Portability.** Beside `kFields` the counters case asserts that `SearchCounters` is trivially copyable, standard-layout, a whole number of `std::uint64_t` and aligned as one, so a field of another width fails to compile there or breaks the count of names.
- **Its finding 8** (`protocol_mate_scores` compares a wall-clock field) is fixed on the self-play branch and arrives with it; `tests/test_protocol.cpp` is not edited here.
- **Its finding 1** (the address and undefined job's time) is the session's projection ("The suite under the sanitisers").

**The second verification.** A second independent verifier read `54f0d8e` and the merge `4dcaf1c`. Its verdict: nothing it found weakens a check that existed at `920b48e`, nothing can make the search state a false claim, and the merge is exact (for every file but three, the changed lines of `git diff 000a563 4dcaf1c` equal those of `git diff a38bf25 54f0d8e`; the three differ for reasons each accounted for). Its blocker was `selfplay_program_combine` under ThreadSanitizer, 318.7 s with the runner's limit lifted, closed by the self-play suite's cheaper runs ("What quiescence costs in self-play"). What else it found, and what now holds each of its faults (each replanted alone on this tree, the file restored byte for byte):

| Id | Fault | Now |
| --- | --- | --- |
| M01 | the engine's call passes the greatest depth less one to `go_depth` | caught: `engine_go_depth_at_its_edges`. The end record gains `depth_asked`, the depth every thread's search was given; eight gos under a node limit of 120 require it to be `max_depth()` for no depth asked and for max + 1, max, kMaxPly and 1,000, and the depth asked below the bound. A field of the end record was chosen over a seam: it changes nothing a go does, and every go already returns the record |
| M02 | NE4's call without its stride (one position) | caught under address and undefined: the NE4 case requires its sample to be at least `floor_of(10, 3)` positions |
| M04 | `FRACTAL_FULL_SAMPLE` read in the helper block's `#else` | caught in Release: the source scan requires exactly one read of the environment, between the block's `#if defined` and its `#else` |
| M09 | a helper searches one ply deeper | caught: the end record gains `thread_q_nodes`, each thread's q-nodes beside `thread_nodes`, and the threads case requires, on each of its 8 gos, every thread that searched to have q-nodes = nodes - 1 at depth 1, `depth_asked` 1, and the helpers' q-nodes over the 8 gos above 0. (Its plant was re-anchored: the helper's call now keeps its outcome in a variable.) |
| M21 | the tool passes 0 findings to its exit status | held by reading. The findings line the tool prints, the `--expect` line and the exit status now come from one function of `tools/bench/searchcheck_rules.hpp`, `closing(findings, expected, checksum)`, given the count once and tested on three cases; the call itself is held by reading, since no t0database record produces a finding |
| M22 | a kind's assertion guarded by `if (!kSanitiserBuild)` | caught in Release: the scan now fails on the definition, `kSanitiserBuild` or `every_position()` anywhere but the helper's block and the helper's own case, the two places named in the scan |
| M23 | the long lists' stride raised to 32 | caught in Release: the helper's case requires `kSanitiserStride` at most 16, `kSanitiserNe4Stride` at most 3 and `kSanitiserLimitStride` at most 6, the seventh delegate's conditions 7 to 9, decisions and not settings |
| M06, M07 | the table's extra 82, the budget rule's extra 93 | not needed at stride 16, and kept: at stride 16 the table case reaches a verdict store (3) and the budget rule the detector under settings 0 and 1 (3 and 3) without them, by the verifier's reach probe. At stride 10, where they were added, each is needed (the sample's counts above). The two that are needed at 16 are NM15 (a)'s 95 (S02) and the capped-evasion case's 82 (M05, caught) |
| V10 | a LOWER entry cuts only above beta | caught (above) |

- **Its other figures, its own:** the full sample under address and undefined on `4dcaf1c`, widest path, "34 passed", no report, 3,161 s wall, 2,940 user s, 42,208 x 10^9 instructions, peak 1.76 GB, every printed count equal to the Release run's (the sixth delegate's condition 10, on the merged tree; the leak check not run, since this platform refuses it); the Release suite "total 444 0 0" twice in a row and as two copies at once.
- **Its reach probe** (q-nodes by end, address and undefined, the committed sample): NM15 (a) 702 q-nodes, 4 mated (all through extra 95), 177 checks spared, 54 asked; NM15 (b) 16 caps; capped evasion 1 guard (only through extra 82), 152 at the cap; the table 3 verdict stores; determinism 100,504 q-nodes, 8 aborted, 35 refused; the budget rule stopped 8 and 6, failed 44, to the detector 3, 3 and 14, 17 witnesses; NE4 7,526 q-nodes on 2 paths. **No case, thinned or whole, reaches the Unfit end at a q-node,** in any build: by the layout's arithmetic (search.hpp, "Option scores") a position is unfit only past some 130,000 playable boards, and no position of the suite has more than a few hundred boards; none is cheap to build. It is a kind the suite does not reach ("What the tests do not hold").
- **A count to read with care:** `fractal-tests quiescence_` runs 34 cases, not the suite's 33, because the filter also matches `threads_quiescence_q_nodes_on_gos_of_two_and_four_threads`. The suite's own figures above were taken each case alone over `--list | grep "^quiescence_"` (33), or in one process over that list.

**The third verification.** Two independent verifiers read `8d8167e`, one the tests and their faults, the other the engine's change, the merge, the pins and the report. **Their verdicts:** the code is done. Nothing they found weakens a check that existed at `4dcaf1c`, nothing can make the search state a false claim, every assertion of the two combine cases is still made, the engine's change and the merge are sound (the merge's diffs equal its two sides' byte for byte), and the pins are what their commands wrote. All 43 self-play rows and M01, M02, M04, M09, M22, M23 and V10 failed their cases again; M21 stayed held by reading. Their findings, and what closed each:

| Finding | What closed it |
| --- | --- |
| The scan's allowed region had no end check: renaming the heading that ends the helper's case let it run to the end of the file, and a kind guarded by `kSanitiserBuild` far below then passed (X08, X08m, X08r) | The scan now counts the case's two markers and requires each exactly once, as it does the block's, and holds the count of allowed lines to 23, so a new use must be added there on purpose. X08, X08m and X08r each fail `quiescence_the_sanitiser_sample_by_index_stride_and_extras` in Release ("CHECK_EQ(case_closed, ...) failed: 0 vs 1", with M22 also "inside ... 24 vs 23") |
| `selfplay_ranges_combine` is a little narrower: game 39 carries no non-zero fourth stack count | Not changed; held by `selfplay_data_line_every_field` ("What the tests do not hold") |
| The V10 plant's "depth 1" does not matter | The V10 row says so |
| The main node's LOWER cut changed to `>` is failed by no case | The driver piece's test gap, recorded under "What the tests do not hold" |
| "Pins" did not record the short pin's move; "Checks" was the previous round's; the V08 row had a fourth cell; the pre-estimate's bases and the projection's run ids; game 38's turns | Corrected in this report |
| MEASUREMENTS entry 21: the bench's 24 positions, the trees, and one run where the first delegate's condition 5 asks for three | Corrected in the entry |

Their own faults, each planted alone with the file restored byte for byte:

| Id | Fault | What it showed |
| --- | --- | --- |
| X01 | the cap_turns run made with `--cap-boards` | caught by `selfplay_program_combine` |
| X02, X02b | the hash run also differs nodes; the cross_check_nodes run also differs commit | caught by the combine case: only the first difference is named, so "alone" is held |
| X03 | the recheck-on run given `--no-recheck` | caught by the combine case |
| X04, X04b | every refused game refused as a set-up game; budgets drawn with no refusal for games 22 and above | caught by the combine case |
| X05e, X05c | a helper's q-nodes recorded as 0; helpers never search | caught by the threads case (the second through the helpers' q-nodes above 0) |
| X05t, X15 | the test's helper sum taken over every thread, or the helper check removed, each with helpers never searching | MISSED, as expected: each removes the line that sees it |
| X06e | the main thread's q-nodes pushed as its nodes | caught by the threads case |
| X06t | the identity held for the main thread only, with M09 | MISSED, as expected: the per-helper identity is what catches M09 |
| X07 | `depth_asked` taken from the limits, not from `go_depth` | caught by `engine_go_depth_at_its_edges` |
| X08, X08m, X08r | the scan's allowed region to the end of the file | MISSED at `8d8167e`; caught now (above) |
| X09, X09b | the V10 plant an UPPER entry, or one worth beta - 1 | caught by the table case |
| X09c | the V10 plant at depth 0 | passes, correctly: the probe has no depth test |
| X10, X11 | `closing`: a matching `--expect` overrides findings; the findings line from another count | caught by `quiescence_searchcheck_exit` |
| X12, X13 | the limit stride 7; NE4's stride 4 | caught by the helper's case |
| X14 | `parse_data` drops the fourth stack count | passes `selfplay_ranges_combine`; caught by `selfplay_data_line_every_field` |
| X16 | NE4's floor of 10 in a sanitiser build | caught under address and undefined |
| X16w | NE4's floor of 1, with M02 | MISSED, as expected |
| X17 | the main thread searches one ply less, `depth_asked` unchanged | caught by `engine_root_detector_record` |
| V10m | the main node's LOWER cut `>` | MISSED by every `search_` and `quiescence_` case (above) |
| P1 | the main thread's q-nodes pushed twice | caught by the threads case |
| P2 | a helper's q-nodes read from the next helper's slot | caught by the threads case, on its 4-thread gos |
| P3 | `depth_asked` left 0 | caught by `engine_go_depth_at_its_edges` and the threads case |
| P4 | `depth_asked` the depth reached | caught by `engine_go_depth_at_its_edges` |
| P5 | a helper stores its nodes as its q-nodes | caught by the threads case |
| P6 | a helper's q-nodes never written | caught by the threads case |

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/search.hpp`, `src/search.cpp` | The first builder's quiescence scorer, exchange test, options and tag (part 1); the q-node (`Search::qnode`), `flag_covers_check`, the table at the q-root, the depth bound in `run()`, `take` and `read_generator` as helpers both kinds of node call, 15 new counters, six new `NodeEnd` values and six new `NodeReport` fields; the header comment's THE HORIZON, with "Results", THE SEARCH, THE TABLE and `SearchSeams::in_check` restated |
| `include/fractal/evaluator.hpp` | `Evaluator::last_facts()` (part 1) |
| `include/fractal/tt.hpp` | The four quiescence options in `TableTag` (part 1) |
| `tests/search_reference.hpp` | Added only: part 1's own reading of a capture turn; `QReference`, plain minimax with its own Q at its horizon, with `qreference()` and `drop_qreferences()` |
| `tests/test_search_quiescence.cpp` | 33 cases and 2 long ones: part 1's 9, part 2's 13 and 2 long, the fixing round's 8 ("The reviews"), the sanitiser sample's own case ("The suite under the sanitisers"), and the verification's 2 ("The verification") |
| `tests/test_search_driver.cpp` | `quiescence_turns = 0` in `driver_options` and at the pins, and its header comment says so. No expected value changed |
| `tools/bench/fractal_searchcheck.cpp` | `--quiescence N`; the quiescence options in its header; check 6 (the facts against the move list, and the designated move's cost, split three ways); `--expect CHECKSUM`; a `--depth` above the search's greatest depth refused |
| `include/fractal/engine.hpp`, `src/engine.cpp` | The fixing round: a go's depth clamped to `Search::max_depth()`, and a go with no depth limit deepening to it |
| `tests/test_engine.cpp`, `tests/test_tt.cpp` | The fixing round: the clamp's case, the node-limit case's depth from `max_depth()`; the tag case sets each of the tag's eleven fields in turn |
| `tools/tests/test_searchcheck_expect.py` | The fixing round: `--expect` and the depth refusal, held on the built tool |
| `tools/bench/searchcheck_rules.hpp` | The verification: `fractal-searchcheck`'s reading of a number, `--expect`'s value, its exit status and check 6's three reasons, as functions the suite calls |
| `include/fractal/engine.hpp`, `src/engine.cpp` (again) | The verification: `go_depth`, the depth a go searches to, pure, used by `Engine::go` |
| `tests/test_engine.cpp` (again) | The verification: `engine_go_depth_at_its_edges`, appended |
| `tools/inventory/bench-signature.txt` | The bench's pin, recorded again by its own command ("Pins") |
| `CMakeLists.txt` | The new suite (part 1) and its comment; beside `FRACTAL_SANITIZE`, a comment that the suite's sweeps take a sample in a sanitised build and that `FRACTAL_FULL_SAMPLE=1` runs the full one (no build logic changed) |
| `tests/test_threads.cpp` | The sanitiser sample's follow-up: `threads_quiescence_q_nodes_on_gos_of_two_and_four_threads`, the q-nodes a go searches with 2 and 4 threads ("The suite under the sanitisers") |

The q-node, as built (search.hpp, "The horizon", says it in full):

- **A node of depth 0 is the q-root** when `quiescence_turns` q0 > 0: a q-node with q0 turns left. A q-node polls the node limit and the stop predicate and is counted as any node; at q = 0 it returns the static evaluation, exact and proven, asking no check status.
- **The table at the q-root only** (below), then the evaluation (score, royal flags, facts), then **check status**: `flag_covers_check(s, scope)` = scope not NONE and the default rules; where it holds and the mover's flag reads false, the call is spared; else `in_check` is asked.
- **Not in check:** stand pat (best = e, both proof bits set); a cut-off at e >= beta; no capture by the facts (under scope NONE by the move list): no generator; else the capture turns under the quiescence scorer, each searched with q - 1 and (-beta, -max(alpha, best)), while the generator's `bound()` and the turn pulled are at C or more and fewer than `quiescence_captures` have been searched. The cap is not a skip; a stopped or failed generator, or a layout that does not fit, is one whether or not a turn was yielded. No verdict, no detector.
- **In check:** no stand pat; the evasions under the role Below, no hint band, over the full set, each with q - 1. At `quiescence_evasions` the node pulls once more: a turn then is a skip and is not searched; nothing from an exhausted generator means every evasion was searched. The cap does not apply while the best is a mated score. With no turn: exhausted is mated (check status already held); stopped, failed or unfit asks the detector under its budget, whose terminated proof is mated, whose witness is searched with q - 1, and failing both the static evaluation unproven.
- **The result** is typed by `node_result`, as at any node; `take` is the same helper `Search::node` calls; the line runs through q-nodes.
- **No hint, no hint band and no null window** in quiescence. The q-root takes the window its parent gives, which may be a null window.

## How it was made

- **The design is the session's** (`design-piece3-quiescence.md`, after two reviews, with its addendum of 5 December). Two delegated builders built it: the first the facts accessor, the scorer, the exchange test, the options and the tag (commit `7579d61`), the second the rest, from the design, the addendum and the first builder's handover.
- **It was written from spec §6.2 and from what is in this repository.** No other engine was opened, nothing under `oracles/third_party`, and nothing from the ideas pass of 1 December was used.
- **No copied file changed.** The search still calls no per-move exact legality and no unbudgeted verdict function: `tools/check_search_calls.py` reads the four search sources, and every line of the q-node is in two of them.
- **No ordering value is added to a score.** They order captures and decide the exchange test.

## The horizon in numbers

On t0database, `fractal-searchcheck`, this machine, Apple clang 15.0.0, the candidate limit on, test net 1, every 50th turn start (467 positions), depth 2. For scale only.

| Counter (summed over the 467 searches) | 1,000 nodes, quiescence 0 | 1,000 nodes, quiescence 2 | 10,000 nodes, quiescence 0 | 10,000 nodes, quiescence 2 |
| --- | ---: | ---: | ---: | ---: |
| Nodes | 409,745 | 431,093 | 2,000,647 | 2,803,211 |
| q-nodes (q-roots) | 0 | 427,428 (134,722) | 0 | 2,781,802 (1,185,343) |
| Leaves (q = 0, or depth 0 with quiescence off) | 401,249 | 209,745 | 1,975,905 | 1,204,444 |
| Generators built | 8,463 | 96,432 | 24,706 | 486,748 |
| q-nodes in check | 0 | 23,484 | 0 | 130,234 |
| Stand-pats / stand-pat cut-offs | 0 / 0 | 188,079 / 116,363 | 0 / 0 | 1,313,196 / 968,900 |
| No capture (no generator) | 0 | 1,918 | 0 | 6,197 |
| Capture turns / evasions searched | 0 / 0 | 241,231 / 51,287 | 0 / 0 | 1,314,135 / 282,261 |
| Capture caps / evasion caps (a skip) / extra pulls | 0 / 0 / 0 | 14,605 / 7,614 / 7,681 | 0 / 0 / 0 | 93,001 / 42,488 / 42,697 |
| Captures the exchange test refused | 0 | 44,412 | 0 | 303,096 |
| Checks spared by the flag / asked at q-nodes | 0 / 0 | 153,972 / 57,591 | 0 / 0 | 1,005,693 / 437,737 |
| Mated verdicts | 86 | 1,369 | 226 | 4,135 |
| Deeper cuts / q-root stores withheld | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Proven: loss at 0, loss further off, win at 1, win further off | 18, 0, 5, 0 | 18, 2, 13, 1 | 18, 0, 8, 0 | 18, 3, 13, 1 |
| Findings | 0 | 0 | 0 | 0 |
| Checksum | 1885327506247645378 | 15845254965699778106 | 12745119419806748315 | 18106820130194537353 |
| Wall time of the run (this machine, noisy: not a measurement) | 17.2 s | 23.5 s | 121.8 s | 207.1 s |

Check 6 (quiescence on; the same at both node limits, since it does not depend on the search):

| Turn starts (467) | The move list: a capture | The move list: no capture |
| --- | ---: | ---: |
| The facts: a capture | 423 | 0 |
| The facts: no capture | 0 | 44 |

Of the 423 with a capture by the facts, 382 yield a capture turn first, 24 yield no capture turn, and 17 have no legal turn at all. Of the 24, check 6 now splits the count (the checks review's finding 4): in 5 the generator made with the exchange test off as well yields a capture turn first, so the exchange test refused every capture; in 6 no capture is a legal move (`t5d::legal_moves`); and in 13 some capture is a legal move and still no turn holds one.

- **Most nodes are q-nodes.** Q-nodes are 99.2% of the nodes at both node limits (427,428 of 431,093; 2,781,802 of 2,803,211): at depth 2 nearly every main node is a parent of q-roots, and each q-root may search up to eight capture turns below it.
- **The flag spares most checks.** Of the q-nodes with turns left that reached their check status, the flag spared the call at 72.8% (153,972 of 211,563) at 1,000 nodes and 69.7% (1,005,693 of 1,443,430) at 10,000. `checks_asked` exceeds `q_checks_asked` by the main search's 18 verdicts.
- **The designated move's cost.** Of the 406 turn starts that have a capture by the facts and a legal turn, 24 (5.9%) have no capture turn under the quiescence scorer, and a q-node at such a position stands pat. Only 13 of them (3.2%) are left once the exchange test (5) and captures that are no legal move (6) are taken out, and 13 is an **upper bound** on what the designated quiet move costs: a legal capture whose every action needs another board's move that is not designated is counted there too.
- **The facts and the move list agree** on whether the mover has a capture at every turn start of both runs (the four cells in the table): no finding.
- **Proven mates.** Under the same node limits quiescence proves more: 13 wins at distance 1 against 5 (1,000 nodes) and 8 (10,000 nodes) with quiescence off, and one win and two or three losses further off. Every proven mate's line replays whole to a checkmate (check 3), through q-nodes. The proven losses at distance 0 are the 18 checkmated turn starts, in every run.

## NM15 with Q at the horizon

The reference is `QReference` (`tests/search_reference.hpp`): plain minimax, no window, no table, with Q at its horizon computed by its own code - its own facts (`relation_facts` directly), its own "no capture" rule, `t5d::in_check` itself for check status, and in check every legal turn. With the capture cap 0 it reads the capture turns as every successor some legal action reaches whose moves pass its own test of a capture turn (part 1's `ref_turn_bands`), every legal action enumerated under a neutral scorer, so the search's scorer, bands and pulling rule are held to a definition that shares no code with them. **With the cap at 8 it takes the first eight turns of the search's own quiescence scorer and generator: that half checks the search against the same ordering**, and holds only that the search pulls, caps and searches them as Q says. The reference's tree is capped by a budget of expansions and evaluations per comparison (`QReference::limit`); a comparison past it is passed over and counted, never failed.

| Case | Searches | What held |
| --- | ---: | --- |
| (a) limit and evasion cap off, depth 1, quiescence 0 (cap 8) and 2 (caps 0 and 8), test net 1 | 264 compared, 27 passed over | Every root equal to the reference, exact and proven; no deeper cut; quiescence 0 also equal to the old reference; 58,922 proven claims true, 0 false |
| (b) every default on, depth 1, quiescence 2 | 97 | 7,386 proven claims true, 0 false (20,525 past the cap); 803 caps reached |
| (c) quiescence off | 183 | Equal to the old reference; quiescence's other three options change nothing; no q-node, every q counter 0 |
| `long_` (a): both nets, depths 1 and 2, quiescence 0, 2 and 4 | 1,213 compared, 577 passed over | Every root equal to the reference, exact and proven; no deeper cut; 190,218 proven claims true, 0 false (2 past the cap) |
| `long_` (b): depths 1 and 2, quiescence 2 and 4 | 358 | 49,897 proven claims true, 0 false (160,510 past the cap); 13,308 caps reached |

- **The positions:** the driver's 82 (`positions()`), part 1's eight built positions, a capture only on an optional board, and six FUNNELS: a root of Black's whose only legal turn is a6-a5 (Black's king boxed in by White's rook g1 and bishop d3), so that a search of depth 1 reaches exactly one q-root of White's, with the full window - more than eight capture turns, a promotion and three captures, eight evasions, exactly four, a capture that mates, a quiet mate.
- **Every node report** of every search in the new suite passes `check_q_nodes`: the proof rules (with the evasion cap among the ends that skip and the q-node's other ends never a skip), no hint and no candidate limit at a q-node, no probe or store below the q-root, no check status at q = 0, a stand-pat equal to a fresh evaluation and only out of check, no verdict or detector out of check, a q-root's stored evaluation equal to a fresh one, and **"no flag, no check"**: wherever the flag spared the call, `t5d::in_check` says the mover is not in check.

## Mates through quiescence

- **A mate in one at depth 1.** The mate in one of the base (Qb7) is proven at depth 1 with quiescence 2: the child is a q-root in check with no turn, mated, its verdict stored at depth 255. With quiescence off, depth 1 sees no mate (688) and depth 2 does (32,255).
- **A capture that mates.** In the funnel where White's queen h6 takes h7 with mate, the q-root proves a win at distance 1 from it and the root (Black) a loss at distance 2 - with the exchange test off. With it on, under the bootstrap net, Black's king defends h7 and the queen is dearer than the pawn, so the capture is refused and Q sees no mate (-1,800): the exchange test's price, and the design's.
- **A quiet mate Q does not see.** In the funnel where White mates with Rb8 and has no capture, depth 1 reports 395 (Q stands pat) and depth 2 a loss at distance 2. This is section 1's "Q leaves out the attacker's quiet turns". A position with a quiet mate in one beside a capture line that mates later (which needs quiescence 4) was not built; the bound section 1 states is held instead by every proven mate claim in the suite, each true of the reference's Q tree.
- **No mate from a capped evasion node.** Over the suite's positions at quiescence 4 (so that an evasion can be mated inside Q) and the evasion cap 1, 2 and 4: 59 q-nodes in check went past the cap while their best was mated (the guard), and of the 4,018 that stopped at the cap with a turn left, none reported a mated score.

## Tests

`tests/test_search_quiescence.cpp`, 33 cases and 2 long ones. It starts no thread (`std::thread`, `std::async` and `std::jthread` do not occur in it). The numbers are the design's section 7.

| Case | Test | What it compared |
| --- | --- | --- |
| part 1's nine | 3, 4, 7.11, 12, the tag | See part 1 (the first builder's report, in the session's notes) |
| `quiescence_nm15_limit_and_evasion_cap_off_the_root_equals_the_reference` | 1 (a) | Above |
| `quiescence_nm15_every_default_on_every_proven_claim_is_true` | 1 (b) | Above |
| `quiescence_nm15_off_is_the_old_reference_and_the_other_options_shape_nothing` | 1 (c) | Above. Renamed (the checks review's finding 6): that quiescence 0 is the driver node for node is held by the driver's pins and by `fractal-searchcheck --quiescence 0`, not here |
| `quiescence_mates_a_mate_in_one_found_at_depth_one_and_the_mated_q_root` | 2 | Above |
| `quiescence_mates_a_capture_turn_that_mates_and_a_quiet_mate_quiescence_does_not_see` | 2 | Above |
| `quiescence_mates_a_mated_score_is_never_reported_from_a_capped_evasion_node` | 2 | Above |
| `quiescence_no_capture_no_generator_from_the_facts_and_under_scope_none_from_the_moves` | 5 | Kings alone, the White king on d4, depth 2: 20 q-nodes ended "no capture" (at least 8 a scope), none built a generator, and `generators_built` equals the main nodes that yielded a turn, under the full scope and under NONE; where the opponent has a capture, generators are built; a promotion and no capture: Q is the evaluation on the reference, and in the search a funnel's q-root with a pawn on b7 and nothing to take stands pat with no generator under both scopes |
| `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` | 6 | 94 searches under the default rules and scope: 18,235 checks spared, each not a check, 3,534 asked; 94 under ATTACKS ALONE and the default rules: 18,183 spared, each not a check, 3,553 asked; 103 under the four promotion pieces or scope NONE: 21,932 asked, none spared; `q_checks_asked`, `checks_spared` and `checks_asked` against the node reports and the logged calls of `in_check` |
| `quiescence_caps_eight_capture_turns_part_of_q_and_four_evasions_a_skip` | 7 | Nine capture turns: eight searched at the cap, not a skip, nine with it off; a promotion and three captures: four searched; eight evasions: four searched, the fifth pulled, a skip (LOWER or NONE), all eight with the cap off; exactly four: four searched, the extra pull finds none, no skip |
| `quiescence_table_the_q_root_stores_and_probes_and_its_entries` | 8 | 22,942 q-root stores at depth 0 with the static evaluation and 105 mated verdicts at depth 255, none below a q-root; planted under every child's key of a root: a depth-1 entry cuts 19 q-roots as deeper cuts of claim depth 1 (claims true); a stalemate's form the same; a mated verdict's cuts as a verdict, no deeper cut; a depth-3 entry of bound NONE cuts nothing and 22 q-roots withhold their store, the entry kept |
| `quiescence_depth_bound_kmaxply_less_the_quiescence_turns` | 9 | `Search::max_depth()` is kMaxPly - q; `run` refuses kMaxPly - q + 1 for q = 0 to 8 (9 refusals, each counted only when it threw) and accepts kMaxPly - q; a mate at ply kMaxPly keeps its form through the table |
| `quiescence_determinism_and_a_sweep_of_node_limits` | 10 | Six positions twice, the same outcome and counters; 221 searches under node limits, every outcome a legal turn, every proven root claim (158, now required to be more than 0) true of the reference at the depth it is from, every node's rules held |
| `quiescence_switches_off_has_no_q_node_plain_has_none_and_on_changes_the_search` | 11 | Quiescence off has no q-node; `plain()` has quiescence 0; on, 61 of 82 searches differ from the driver's. Renamed, as (c) |
| `quiescence_the_exchange_test_no_defence_fact_ever_names_a_victim_on_a_history_board` | 4 | Ruling 21 (the fixing round): over 380 positions, 40,637 defence facts onto history boards, each on a board of its defender's colour, and 2,771 captures, each onto a board of the mover's; the branching capture's victim undefended and qualifying, with a defence of Black's onto a history board beside it |
| `quiescence_scorer_among_equal_promotion_kinds_the_first_in_the_engines_order_takes_the_band` | 3 | Hand-made ordering values with the rook, the bishop or the knight equal to the queen, both the dearest: the first of the two in `generate_moves`' order takes the band (6 groups of four) |
| `quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector` | The reviews, A | 291 searches: 161 q-nodes stopped, 724 failed, 359 in check sent to the detector (307 witnesses searched); 6,166 proven claims true of the reference |
| `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` | The reviews, B | A q-root in check whose generator stopped: the detector asked, its witness searched, the result LOWER 747; a mated q-root whose detector decides: mated at ply 1, EXACT and proven, a verdict's entry stored, the root a win in 1 |
| `quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once` | The reviews, C | `q_exchange_refusals` equal to the reference's count where a promoting capture is refused and not counted; 65 counters named once each, quiescence's 16 by their own fields |
| `quiescence_take_a_later_equal_turns_proof_supports_the_lower_bound` | The reviews, G | The root's first child LOWER 420 proven (a skip), 19 later children cut EXACT 420 proven: the root EXACT -420 proven only through them |
| `quiescence_is_deterministic_from_a_cleared_table_and_on_every_kernel_path` | The reviews, H | NE4: every tenth position of NM15's, quiescence 2 and 4, no limit and 37: the same from a cleared table and on scalar and neon, every counter and the table's contents hash |
| `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` | The reviews, F | 11 pins with quiescence on ("Pins") |
| `quiescence_the_sanitiser_sample_by_index_stride_and_extras` | The sample | `sample_indices` against 19 sets of indices written by hand (the stride from the first element, the last index on the stride, the extras once each and in order, every index when full, five refusals); `sampled()` equal to it in this build, every position outside a sanitiser build; `floor_of`; and the suite's own source naming `FRACTAL_SANITIZED`, or reading the environment, only in the helper's block |
| `quiescence_searchcheck_exit_status_and_its_expect` | The verification | The tool's exit status: a finding is 1 whatever `--expect` says, a differing checksum is 1, clean is 0; `--expect` reads 0 and 2^64 - 1 and refuses 4 texts |
| `quiescence_searchcheck_check_six_its_three_reasons` | The verification | Check 6's three reasons: a built position whose one capture the exchange test refuses, one whose one capture is by a pinned knight, and the suite's positions given the third, each held to the definition |
| `long_quiescence_nm15_both_nets_and_every_variant` | 1 (a) | Above |
| `long_quiescence_nm15_every_default_on_at_depth_two` | 1 (b) | Above |

- **What each long case holds:** `long_quiescence_nm15_both_nets_and_every_variant` runs NM15 (a) on both nets, at depths 1 and 2 (depth 2 where the full-width tree is within 4,000 nodes), quiescence 0, 2 and 4, the capture cap 0 and 8: 2,269 s here, 659 MB at its peak, at the builders' tree, and on the merged tree of the sanitiser follow-up 991 s wall, 976 s user, 784 MB, with the same counts (1,213 roots equal, 577 passed over, 190,218 claims held, 2 past the cap); it holds every claim from ply 0. `long_quiescence_nm15_every_default_on_at_depth_two` runs NM15 (b) at depths 1 and 2, quiescence 2 and 4: 783 s, 316 MB, and on the merged tree 810 s wall, 748 s user, 327 MB, with the same counts (358 searches, 49,897 claims true, 160,510 past the cap, 13,308 caps reached); it holds every claim from ply 0, a search passing the cap three times holding no more (ruling 38).
- **What the new suite costs here:** the builders measured 272 s and 627 MB at its peak for the 22 default cases together (the design's memory limit is about 1 GB a process). The figures of this tree are in "The suite under the sanitisers". The reference's memo and its evaluations are each held to 20,000 states, and emptied past that; every case drops its references at its end.
- **Test 9's "a mate at the deepest q-ply"** is held only as the mate score's form at ply kMaxPly: no search here reaches a q-node 255 turns down.

## Faults planted

Every fault of the round before was planted again on the final sources, each alone, and so were 13 of the fixing round's: the first builder's 19, the second builder's 29, the soundness review's 6, the tests review's 47 (its two reach probes left out) and the checks review's 8. For each, `fractal-tests` (or `fractal-searchcheck`) was rebuilt, the cases of its scope run cheapest first until one failed, and the file restored byte for byte. A fault the quiescence suite missed was run against the driver's, the base's, the table's, the engine's and the protocol's suites too; a fault in `fractal-searchcheck` against CI's three lines with `--expect`, or against `tools/tests/test_searchcheck_expect.py`; a fault in the engine against its depth cases first. The `git diff` hash and the status were the same before and after each run (`f94916f7...` for the run of 122, `d6928257...` for the two run again after the table case gained a check). Two of the builders' anchors moved with the depth bound into `Search::max_depth()` and were planted there (marked). The scripts are `qfix/faults/run.py` and `load.py` in the session's notes, which read the earlier scripts' lists as data.

**Result: 120 of 122 caught.** The sanitiser sample's follow-up planted 10 more on its own code, each alone, on its final rule, each file restored byte for byte (S01 to S10 below): all 10 caught. The verifier's faults are in "The verification". Left: **R19**, which no position can make visible ("The reviews": every move keeps its board's colour, so a defence fact onto a history board never names a capture's victim; a case now holds that reason), and **R46**, searchcheck's "facts and move list differ" finding deleted, which no t0database turn start can show (they agree at every one). FS was missed in the first run and caught after the table case gained a check that verdict entries are never replaced by a depth-0 store; M11's first planting did not build (an unused constant under `-Werror`) and was planted again in a form that builds. The table case's new check only adds a check, so every fault the first run caught stays caught.

| Id | From | Fault | Verdict | First case that failed |
| --- | --- | --- | --- | --- |
| B1-01 | Builder 1 | exchange test reversed | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-02 | Builder 1 | exchange test blind to defences | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-03 | Builder 1 | en passant's victim square taken as the destination | caught | `quiescence_the_exchange_test_on_built_positions` |
| B1-04 | Builder 1 | defences of the mover's colour read | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-05 | Builder 1 | designated move the last instead of the first | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-06 | Builder 1 | designated move read from the rank | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-07 | Builder 1 | a designated jump's J6 twin designated | caught | `quiescence_scorer_every_option_in_its_band_on_every_playable_board` |
| B1-08 | Builder 1 | leaving a mandatory board scored 0 | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-09 | Builder 1 | a non-qualifying capture left in the capture band | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-10 | Builder 1 | every promotion kind in the band | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-11 | Builder 1 | the worst promotion kind taken as the best | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-12 | Builder 1 | a quiet move on an optional board scored 0 | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B1-13 | Builder 1 | an arrival scored as a departure | caught | `quiescence_scorer_the_three_shapes` |
| B1-14 | Builder 1 | the exchange test left out of the tag | caught | `quiescence_a_shared_table_refuses_a_search_with_other_quiescence_options` |
| B1-15 | Builder 1 | the evasion cap left out of the tag | caught | `quiescence_a_shared_table_refuses_a_search_with_other_quiescence_options` |
| B1-16 | Builder 1 | quiescence on under plain() | caught | `quiescence_options_their_defaults_plain_off_and_the_values_refused` |
| B1-17 | Builder 1 | a quiescence depth above kMaxQuiescence accepted | caught | `quiescence_options_their_defaults_plain_off_and_the_values_refused` |
| B1-18 | Builder 1 | the main scorer made with the quiescence role | caught | `quiescence_scorer_is_made_from_the_moves_and_the_main_scorer_is_not_one` |
| B1-19 | Builder 1 | the evaluator's facts not shown | caught | `quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once` |
| B2-01 | Builder 2 | stand-pat in check | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-02 | Builder 2 | no stand-pat out of check | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-03 | Builder 2 | the stand-pat lost when no capture turn is searched | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-04 | Builder 2 | the cap of evasions not a skip | caught | `quiescence_caps_eight_capture_turns_part_of_q_and_four_evasions_a_skip` |
| B2-05 | Builder 2 | the capture cap a skip | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B2-06 | Builder 2 | the guard off | caught | `quiescence_mates_a_mated_score_is_never_reported_from_a_capped_evasion_node` |
| B2-07 | Builder 2 | in_check never asked when the flag reads true | caught | `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` |
| B2-08 | Builder 2 | the flag trusted under non-default rules | caught | `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` |
| B2-09 | Builder 2 | the other colour's flag read | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-10 | Builder 2 | a q-node at q = 0 asking check | caught | `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` |
| B2-11 | Builder 2 | inner q-nodes storing | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-12 | Builder 2 | the q-root storing depth 1 | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-13 | Builder 2 | the q-root storing over a deeper entry | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| B2-14 | Builder 2 | a stalemate's entry cutting a q-root as a verdict | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| B2-15 | Builder 2 | quiescence_turns left out of the tag | caught | `quiescence_a_shared_table_refuses_a_search_with_other_quiescence_options` |
| B2-16 | Builder 2 | a hint replayed in quiescence (the q-root replays the table's turn) | caught | `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` |
| B2-17 | Builder 2 | the detector asked at a node not in check | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-18 | Builder 2 | the depth bound off by one | caught (re-anchored to `max_depth()`) | `quiescence_depth_bound_kmaxply_less_the_quiescence_turns` |
| B2-19 | Builder 2 | no capture, no generator off (the test always says capture) | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-20 | Builder 2 | passed facts read as the mover's captures | caught | `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` |
| B2-21 | Builder 2 | the opponent's facts read as the mover's captures | caught | `quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once` |
| B2-22 | Builder 2 | the q-root not probing | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B2-23 | Builder 2 | the extra pull at the evasion cap left out (the cap always a skip) | caught | `quiescence_caps_eight_capture_turns_part_of_q_and_four_evasions_a_skip` |
| B2-24 | Builder 2 | a null window inside quiescence | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B2-25 | Builder 2 | a turn below the capture band searched | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| B2-26 | Builder 2 | a mated q-root's verdict not stored | caught | `quiescence_mates_a_mate_in_one_found_at_depth_one_and_the_mated_q_root` |
| B2-27 | Builder 2 | q - 2 for a child | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| B2-28 | Builder 2 | the evasions under the candidate limit (mandatory boards only) | caught | `quiescence_nm15_limit_and_evasion_cap_off_the_root_equals_the_reference` |
| B2-29 | Builder 2 | the exchange test's switch ignored at the q-node | caught | `quiescence_mates_a_capture_turn_that_mates_and_a_quiet_mate_quiescence_does_not_see` |
| FB | Soundness review | a stopped generator at a q-node not a skip | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| FC | Soundness review | q-root's table value re-based at ply 0 | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| FD | Soundness review | the unproven fallback in check claimed exact and proven | caught | `quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector` |
| FQ | Soundness review | a generator that throws at a q-node not a skip | caught | `quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector` |
| FS | Soundness review | a q-root stores depth 0 over a deeper entry when that entry is a verdict's | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| FT | Soundness review | a q-node in check mated when its generator stopped with no turn | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| R01 | Tests review | stand pat compared with alpha, not beta | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| R02 | Tests review | the child's window edges swapped | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R03 | Tests review | the child's beta one too low (-a - 1) | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R04 | Tests review | the capture cap counted before the turn is searched (7 searched) | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R05 | Tests review | the capture cap off by one the other way (9 searched) | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R06 | Tests review | the evasion cap off by one (5 searched before the extra pull) | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R07 | Tests review | the extra pull's turn searched before the skip | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R08 | Tests review | the extra pull not counted | caught | `quiescence_caps_eight_capture_turns_part_of_q_and_four_evasions_a_skip` |
| R09 | Tests review | White's flag read whatever the mover (wrong only with Black to move) | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| R10 | Tests review | flag_covers_check false under ATTACKS ALONE (spares fewer calls) | caught | `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` |
| R11 | Tests review | the q-node's defended set built for the mover | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R12 | Tests review | the victim looked up at the departure's coordinates | caught | `quiescence_the_exchange_test_on_built_positions` |
| R13 | Tests review | a promoting twin compared whole for the best kind | caught | `quiescence_scorer_every_option_in_its_band_on_every_playable_board` |
| R14 | Tests review | the best promotion kind: the last among equals | caught | `quiescence_scorer_among_equal_promotion_kinds_the_first_in_the_engines_order_takes_the_band` |
| R15 | Tests review | the designated move may be a capture | caught | `quiescence_scorer_every_option_in_its_band_on_every_playable_board` |
| R16 | Tests review | a designated move on optional boards too | caught | `quiescence_scorer_every_option_in_its_band_on_every_playable_board` |
| R17 | Tests review | leaving an optional board in the optional band, a mandatory one 0 | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R18 | Tests review | the exchange test strict (equal values refused) | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R19 | Tests review | defences onto history boards read | MISSED | none |
| R20 | Tests review | under ATTACKS ALONE nothing taken as defended | caught | `quiescence_the_exchange_test_on_built_positions` |
| R21 | Tests review | the q-root given quiescence_turns - 1 | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| R22 | Tests review | the store withheld only over a usable deeper entry | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| R23 | Tests review | a table cut at a PV q-root | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| R24 | Tests review | the q-root's probe re-based at ply + 1 | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| R25 | Tests review | a stalemate entry's cut not counted as deeper | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| R26 | Tests review | the q-root stores its result as the static evaluation | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| R27 | Tests review | the q-root stores no best turn | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| R28 | Tests review | the q-root stores when aborted | caught | `quiescence_determinism_and_a_sweep_of_node_limits` |
| R29 | Tests review | a mated result of a q-root in check stored as a verdict | caught | `quiescence_mates_a_mated_score_is_never_reported_from_a_capped_evasion_node` |
| R30 | Tests review | mated at ply + 1 at an exhausted q-node | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R31 | Tests review | the detector's stalemate verdict at a q-node in check not read as mated | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| R32 | Tests review | the detector's witness not searched at a q-node | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| R33 | Tests review | a generator stopped by its budget not a skip at a q-node | caught | `quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector` |
| R34 | Tests review | under scope NONE a promotion read as a capture | caught | `quiescence_no_capture_no_generator_from_the_facts_and_under_scope_none_from_the_moves` |
| R35 | Tests review | the stand-pat's lower support dropped | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| R36 | Tests review | q_checks_asked not counted | caught | `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` |
| R37 | Tests review | leaves not counted at q = 0 | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| R38 | Tests review | exchange refusals counting promoting captures | caught | `quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once` |
| R39 | Tests review | q_roots counted at every q-node | caught | `quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once` |
| R40 | Tests review | q_evasion_caps left out of named_counters | caught | `quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once` |
| R41 | Tests review | the depth bound kMaxPly - kMaxQuiescence | caught (re-anchored to `max_depth()`) | `quiescence_depth_bound_kmaxply_less_the_quiescence_turns` |
| R42 | Tests review | the tag's capture cap filled from the evasion cap | caught | `quiescence_a_shared_table_refuses_a_search_with_other_quiescence_options` |
| R43 | Tests review | take: a later equal turn's proof not counted (shared with the main search) | caught | `quiescence_take_a_later_equal_turns_proof_supports_the_lower_bound` |
| R44 | Tests review | read_generator: the most nodes not kept (shared) | caught | a case of the base suite (`search_`) |
| R45 | Tests review | searchcheck: --quiescence read but not applied | caught | CI line q0 (exit 1) |
| R46 | Tests review | searchcheck: facts and moves differing is no finding | MISSED | none |
| R47 | Tests review | searchcheck: passed facts read as the mover's captures | caught | CI line default (exit 1) |
| C-1 | Checks review | q-root stores no best turn | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| C-2 | Checks review | stalemate entry's claim depth 0 | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| C-3 | Checks review | exchange test strict (victim > attacker) | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| C-4 | Checks review | evasion cap one late | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| C-5 | Checks review | q-root stores the result as its static evaluation | caught | `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` |
| C-6 | Checks review | q-root cuts at a PV node | caught | `quiescence_table_the_q_root_stores_and_probes_and_its_entries` |
| C-7 | Checks review | q-node reads the mover's defences | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| C-8 | Checks review | withheld store when the probe found an entry of depth 0 | caught | `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` |
| M01 | This round | the engine's clamp removed: a go's depth clamped to kMaxPly, as before | caught | `engine_a_depth_above_the_searchs_greatest_searches_to_it` |
| M02 | This round | the engine with no depth limit deepens to kMaxPly | caught | `engine_one_end_record_a_go` |
| M03 | This round | Search::max_depth ignores quiescence | caught | `engine_a_depth_above_the_searchs_greatest_searches_to_it` |
| M04 | This round | the engine clamps one past the search's greatest depth | caught | `engine_a_depth_above_the_searchs_greatest_searches_to_it` |
| M05 | This round | --expect: a differing checksum leaves the status 0 | caught | `tools/tests/test_searchcheck_expect.py` |
| M06 | This round | --expect: a malformed value read leniently | caught | `tools/tests/test_searchcheck_expect.py` |
| M07 | This round | --expect: only the expected number printed | caught | `tools/tests/test_searchcheck_expect.py` |
| M08 | This round | --expect read but never compared | caught | `tools/tests/test_searchcheck_expect.py` |
| M09 | This round | searchcheck's depth refusal removed | caught | `tools/tests/test_searchcheck_expect.py` |
| M10 | This round | the thinning helper thins in a Release build (the build taken as a sanitiser's) | caught | `quiescence_switches_off_has_no_q_node_plain_has_none_and_on_changes_the_search` |
| M11 | This round | the thinning helper's stride applied whatever the build | caught | `quiescence_switches_off_has_no_q_node_plain_has_none_and_on_changes_the_search` |
| M12 | This round | a main-search node stores when the node limit cut it short | caught | `quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector` |
| M13 | This round | a q-root stores its best turn only when it is in check | caught | `quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once` |
| S01 | The sample's follow-up | a kind's assertion (a mated q-node, NM15 (a)) compiled out of a sanitiser build | caught, in Release | `quiescence_the_sanitiser_sample_by_index_stride_and_extras` (the definition named outside the helper's block) |
| S02 | The sample's follow-up | NM15 (a)'s extra index 95 dropped | caught, under address and undefined, stride 10 | `quiescence_nm15_limit_and_evasion_cap_off_the_root_equals_the_reference` (no mated q-node) |
| S03 | The sample's follow-up | the full-sample switch read in a Release build (a build without the definition thins unless it is set) | caught, in Release | `quiescence_the_sanitiser_sample_by_index_stride_and_extras` |
| S04 | The sample's follow-up | the stride applied from the second element | caught, in Release | `quiescence_the_sanitiser_sample_by_index_stride_and_extras` |
| S05 | The sample's follow-up | `sample_indices` off by one at the list's end | caught, in Release | `quiescence_the_sanitiser_sample_by_index_stride_and_extras` |
| S06 | The sample's follow-up | the Lazy SMP case's searches with quiescence off on every thread (its q-node count then counts none) | caught, in Release | `threads_quiescence_q_nodes_on_gos_of_two_and_four_threads` |
| S07 | The sample's follow-up | `floor_of` reversed (the sample's floor where every position is taken) | caught, in Release | `quiescence_the_sanitiser_sample_by_index_stride_and_extras` |
| S08 | The sample's follow-up | an extra index past the list's end accepted when every position is taken | caught, in Release | `quiescence_the_sanitiser_sample_by_index_stride_and_extras` |
| S09 | The sample's follow-up | the determinism sweep's node limits sampled outside a sanitiser build (round the helper) | caught, in Release | `quiescence_determinism_and_a_sweep_of_node_limits` (its Release floor) |
| S10 | The sample's follow-up | one of the determinism sweep's six positions dropped | caught, in Release | `quiescence_determinism_and_a_sweep_of_node_limits` (`CHECK_EQ(twice, 6)`) |

## What quiescence costs in self-play (a finding)

The eighth delegate's condition 18: quiescence merges as the default search, and what it costs in Fractal's own games is written here as a finding. When this section was written the cause was not profiled; the profile of condition 17 has since been made by the session, and what it counted is the last part of this section (`docs/MEASUREMENTS.md`, entry 22). Every figure is from the MacBook Air (Apple M4), Apple clang 15.0.0, Release, one thread; seconds are for scale only.

- **The slice** (NM16's forty games with g mod 25 == 0, at ND13's cap of 200 turns or 400 boards) took 2,248 s at this piece's recording, 1,977 s at its check and 2,731 s in the session's run, against 65 to 82 s before quiescence: 24 to 42 times as long.
- **Three games carry 93% of it** (the session's run): game 725 1,638.5 s, game 900 546.7 s, game 300 363.1 s; then game 875 52.9 s, game 100 37.6 s, game 975 24.3 s, and the other 34 games 68 s together. Each game's seconds, with and without quiescence, are in `docs/MEASUREMENTS.md`, entry 21.
- **The same forty games under a lower board cap** (the session's runs; each capped record is the opening part of the same game's record at the full cap): 60 boards 26.6 s, 100 boards 171.4 s, 150 boards 224.2 s, 200 boards 350.5 s. Before quiescence (the main tree at `7e60a2a`, this session, load average 5 to 6) the same caps took 6.6, 11.8, 17.2 and 37.3 s, and the full cap 118.1 s.
- **The bench:** `fractal bench` took 5.05 user s for 120,000 nodes before and 6.33 for 117,377 after: 28% more a node.
- **Game 38 at 20 nodes a turn** took 0.008 s before (16 turns, 34 boards, 9 timelines) and 3.0 s after (20 turns, 91 boards, 27 timelines).
- **The generators,** on every 50th t0database turn start at depth 2 and 1,000 nodes ("The horizon in numbers"): 96,432 built where 8,463 were, the run 23.5 s for 17.2 s.
- **The cost does not follow width** (the delegate's fact 3): seven of the thirteen slice games that end with 70 timelines or more took 3 to 15 s each; game 300 spent about 117 s in two searches (its engine turns 3 and 4) at fewer than 100 boards and at most 32 timelines; game 725 took 20 s to 216 boards and 1,638 s to its end at 321.
- **The slice's ends** were 27 verdicts and 13 at the cap before quiescence and are 30 and 10 now, with no undecided end either time. That does not show that undecided ends became rarer (fact 6). **Since (8 December 2026):** outside the slice, game 46 ends undecided with this search (T 16, 80 boards, 20 timelines; the recheck under 102,400,000 detector nodes found that a turn exists), the one such end in the 73 games finished among games 1 to 99 (`G1c-selfplay.md`, "8 December 2026" and ruling 18).
- **Nothing of the search, the budgets or the options was changed** to make a run cheaper. What changed are two of the self-play suite's cases, which played game 38 at 20 nodes a dozen times where any cheap game holds what they hold (below).

**The suites' cost with quiescence the default.** Each case alone, before (the main tree at `7e60a2a`, before quiescence) and after (this tree), Release and, for the cases the two thread jobs run, ThreadSanitizer (RelWithDebInfo), wall seconds, load average 6 to 11 (the Release runs at the start, 11.3, then 6 to 8; the ThreadSanitizer runs 5.5 to 7). Every case outside the quiescence suite whose time grew more than three times and by more than two seconds:

| Case | Release before, s | Release after, first | Release after, mended | TSan before, s | TSan after, mended |
| --- | ---: | ---: | ---: | ---: | ---: |
| `selfplay_program_combine` | 1.76 | 8.87 (39.6 with game 38) | 3.07 | 15.46 | 12.85 |
| `selfplay_ranges_combine` | 0.15 | 3.67 | 0.28 | 2.74 | 2.29 |
| `selfplay_start_verdicts_cross_checked` | 0.35 | 0.67 | 0.67 | 3.23 | 16.55 |

("After, first" is the tree before these mends, with the combine case's setting runs on game 23, which takes 8.6 s under test net 1; its first figure with game 38 is the session's.) No other case grew more than three times and by more than two seconds, in either build; none failed. Of the 411 cases in Release and 359 under ThreadSanitizer, the dearest outside the quiescence suite is `search_honest_bounds_at_every_node`, 147.6 s under ThreadSanitizer (169.6 before), and the new `threads_quiescence_q_nodes_on_gos_of_two_and_four_threads` takes 76.7 s wall, 157.2 user s, under it. **`selfplay_start_verdicts_cross_checked` is not mended:** it exists to hold game 23's starts and draws (the budgets it checks are counted by hand from game 23's stream, and the fault it plants is kept as game 23), so its game is not the test's free choice. Its seamed games, whose first starts a seam refuses, are dearer with quiescence; which of its runs carries the 13 s is not profiled. It is at 16.6 s, a twentieth of the runner's limit.

`selfplay_program_combine` and `selfplay_ranges_combine` grew because they played game 38 at 20 nodes, which quiescence made dear; neither exists to hold game 38. Their runs now:

| Case | Run | Was | Now | Why it still holds what it held |
| --- | --- | --- | --- | --- |
| `selfplay_program_combine` | the nodes key's run (file c) | game 38 at 21 nodes | game 22 at 21 nodes | only the nodes setting differs from file a (games 6..7); "nodes is '20' ... '21'" refused, and the nodes key differed and named |
| `selfplay_program_combine` | the retries key's run (file d) | game 38, retries 2 | game 22, retries 2 | the same; table 3's columns read from file d's retries (call-3, no call-4) |
| `selfplay_program_combine` | the seed's run (file e) | game 38, seed 7 | unchanged | Q3 and Q4 need game 38's seed-7 stream, which refuses an opening start; at seed 7 game 38 ends in 0.02 s |
| `selfplay_program_combine` | the commit, net, cap_turns, cap_boards, hash and cross_check_nodes keys' runs (`at22`) | game 38 with each flag | game 22 with each flag | game 22 (Very Small - Open) ends in a few turns under every flag here, test net 1 included (0.007 s; game 23 took 8.6 s under test net 1, game 38 2.4 s under the bootstrap); each key still the only one that differs, each refused and named |
| `selfplay_program_combine` | the recheck key's run | game 38, recheck on | game 22, recheck on | the same |
| `selfplay_ranges_combine` | the five games | 6, 7, 22, 23, 38 | 6, 7, 22, 23, 39 | any five games hold the case: one engine against two ranges read back out of order, the same checksum and tables; game 39 ends in 0.01 s |

Every assertion of both cases is kept. Every fault of `docs/gates/G1c-selfplay.md`'s table whose row names `selfplay_program_combine` (F15, S24, M3, N4 to N9, N13, N15, N18, N19, V7, V8, R1 to R7, O3, O4, O5, O5b, O7, B1 to B3, B5 to B8, Q1 to Q4 and Y4: 39) was planted again, each alone, and each fails that case; those naming `selfplay_ranges_combine` (F10, F16, F26, S24) each fail it. Each file was restored byte for byte (SHA-256 before and after). `selfplay_program_combine` took 3.07 s wall, 2.46 user s, in Release, alone (load average 8.6), and 14.73 s wall, 13.08 user s, under ThreadSanitizer (load 6.0); and the self-play suite in one process 95.5 s wall, 89.4 user s, under ThreadSanitizer (28 cases passed, load average 6.0), and 9.4 s wall, 8.5 user s, in Release.

**The profile** (the eighth delegate's condition 17; `docs/MEASUREMENTS.md`, entry 22). Made by the session on this piece's tree (`4dcaf1c`) with a scratch program outside the tree, which changes no file and reads the search's counters, reports and seams. Two independent agents checked it: the program's positions and its attribution of each generator and detector call to a kind of node (by a replay of its own and exact reruns), then every number and sentence of its write-up. It counts, and proposes nothing (condition 19).

- **What was searched.** 33 positions of five games: game 300's engine turns 3 and 4, game 725's 23 to 29, game 900's 18 to 21, game 38's sixteen at its 19 nodes, and game 0's last four as a wide game that is cheap. Each at its game's node limit, with quiescence 2 and 0, fresh, and with quiescence 2 through the game's own engine path: 99 searches, each reconciled with the search's own counters on 21 checks.
- **The work is generator nodes at q-nodes.** With quiescence 2 the 33 fresh searches spent 105,318,650 generator nodes, 98.2% of them at q-nodes and 82.6% at q-nodes in check. With quiescence 0 the same positions spent 1,913,921, of which 1,754,331 at the root. Detector nodes were 35,091,960 against 16,538.
- **Every generator its node budget stopped had yielded no turn:** 974 with quiescence 2, none after a turn, none holding a position. None was stopped by positions or by memory.
- **Five searches hold 86.4% of the generator and detector nodes** and 2,615.4 of the 2,636.6 s: game 725's turns 25, 27 and 24, game 300's turn 4 and game 900's turn 21.
- **Game 300's turn 4** (94 boards, 32 timelines): 180 of 181 generators at q-nodes in check stopped with no turn, after 100,831 nodes each on average, 18,149,605 in all. The detector, called next at each, found a turn every time, in 856.6 nodes a call on average, 154,193 in all.
- **Game 725's turn 25** (266 boards, 64 timelines): 296 of 298 such generators stopped with no turn, and all 296 detector calls were then stopped at their own 100,000 nodes without an answer, 29,600,000 nodes: 296 unproven evaluations, in 1,803.5 s.
- **Game 900's turn 21** (386 boards, 93 timelines): the work is at q-nodes not in check. 250 capture generators spent 14,871,013 nodes; 124 of them were stopped having yielded no turn, and no detector is asked at such a node.
- **Game 0's four wide searches** (220 to 374 boards) had no q-node in check, and one of their 115 capture generators stopped.
- **What the counts do not establish:** why a generator yields no turn within its budget at those nodes; what the detector would cost at any other point than after the generator stopped; what a generator node costs in time (seconds a million generator and detector nodes ran from 0.62 to 32.16 across the searches of a second or more); and anything about positions other than these 33, which were chosen for their cost.
- **Not in it:** the last search of a game that ended in mate (it submits nothing, so it is no engine turn), which is part of game 725's 1,638.5 s; game 300's turns after its fourth; any time by kind of node. The same searches are measured again on the heuristics piece's tree (condition 17).

## What the tests do not hold

- **The Unfit end at a q-node** (a layout that cannot be held exactly): no position of the suite comes near the some 130,000 playable boards it needs. The rule it follows (a skip, the stand-pat as the bound out of check, the detector in check) is held by reading.
- **V08** (the capture band's end read with `<=`): only a net ranking the pawn or the brawn above every other kind could reach it, and none was searched for.
- **The searchcheck tool's call of `closing`** with the run's own findings count: held by reading, since no t0database record produces a finding.
- **R19 and R46** of the first round: see "The reviews".
- **`selfplay_ranges_combine` is a little narrower** since its fifth game became 39: game 39 carries no non-zero fourth stack count, so dropping that field when a line is read (X14) passes the case; `selfplay_data_line_every_field` holds it.
- **The main node's LOWER table cut** (in `src/search.cpp`, the driver's code, not this piece's) changed from `>=` to `>` is failed by no case of `search_` or `quiescence_` (V10m). It costs nodes and states no false claim. It is the driver piece's test gap, found here.

## What it costs

- **The designated quiet move is only pseudo-legal.** Where it cannot be played, the position has no capture turn whatever captures it has. On t0database, 24 of the 406 turn starts with a capture and a legal turn (5.9%) have no capture turn: 5 because the exchange test refuses every capture, 6 because no capture is a legal move, and at most 13 (3.2%) because of the designated move.
- **The exchange test can hide a mate** (the funnel above): a capture of a defended cheaper piece that mates is refused, and Q does not see the mate.
- **A mate found through quiescence is a bound on the game's distance,** not the distance: the driver still stops deepening at it.

## The suite under the sanitisers

**The measurement that forced a sample.** The checks review ran the 22 default cases of this suite, as they stood at `2c4b61d`, under address and undefined-behaviour sanitisers (RelWithDebInfo, Apple clang 15.0.0, the MacBook Air M4, a machine other agents and its owner were using): 4,840 s wall, 3,377 s user, no report (the session's notes, `q/checks/asan-q.log`). CI's address and undefined job runs Fractal's suite twice, on the widest kernel path and on the scalar path, inside a 60-minute cap that only the owner or a delegate may change (the sixth delegate's condition 14). The full sample on both paths was estimated at between about 1 and 7 hours a push. The decision is ruling 41, a delegate's.

**What is thinned, and how.** In a build under CMake's `FRACTAL_SANITIZE`, which defines `FRACTAL_SANITIZED`, the suite's sweeps take a sample, and every other build takes everything (rulings 41 and its addition, two delegates' decisions):

- **The long lists.** 9 sweeps over a list of positions take every 16th position of the list (`kSanitiserStride`), from the first, and the few positions named by index beside the call.
- **The determinism sweep** takes all six of its positions and both unlimited searches of each in every build, and in a sanitiser build one in 6 of the node limits the other builds take (`kSanitiserLimitStride`), from the first: 38 of 221.
- **NE4** takes one in 3 of its ten positions (`kSanitiserNe4Stride`), from the first: positions 0, 3, 6 and 9, each under its four settings on every kernel path.

As `tests/test_search_quiescence.cpp` holds it:

- **One helper.** Every thinned sweep goes through `sampled()`, so that `grep -n "sampled(" tests/test_search_quiescence.cpp` lists them all: its two overloads (positions and node limits), the sample's own case, and the 11 sweeps. Both call `sample_indices(length, stride, extras, full)`, a pure function, which the case `quiescence_the_sanitiser_sample_by_index_stride_and_extras` holds to 26 sets of indices written by hand in every build, the short lists' strides among them. The same case prints the three constants and the build's kind in one line ("the sample: stride 16 over the long lists, one in 6 of the determinism sweep's node limits, one in 3 of NE4's positions; a sanitiser build"), for CI's log.
- **Only under the definition.** The only code that can make a sweep thin sits inside `#if defined(FRACTAL_SANITIZED)`. No environment variable, option or file thins a build without it, and a sweep that thinned there would fail its case. The helper's own case reads the suite's source and fails if the definition, `kSanitiserBuild` or `every_position()` appears anywhere but in two places it names, the helper's block and the case itself, and unless the environment is read exactly once, between the block's `#if defined` and its `#else`: a kind's assertion compiled out of a sanitiser build, or guarded by the build's kind, fails it in every build. The same case requires the three constants within the delegates' decisions (stride at most 16, NE4 one position in at most 3, the node limits one in at most 6).
- **Every build has the same cases,** the same names and the same count: no case is compiled out or returns early.
- **Only lists thin,** by index, with a fixed stride from the first element. Nothing depends on time, the machine or a random draw. Cases on built positions, each made to reach one path, run whole, and the determinism sweep keeps all six of its built positions (`CHECK_EQ(twice, 6)` in every build).
- **The kinds.** Every assertion that a kind of node was reached is asserted unchanged in every build, a proven root claim under a node limit and a q-node of NE4's among them. Where the stride missed a kind, the position that reaches it was added to the sample by its index, named in a comment with that kind. The extras take part only in a sanitiser build's sample, where they are printed ("and by its index 95: funnel: a capture that mates"). At stride 10, where they were added, all four are needed; at stride 16 two are (NM15 (a)'s 95 for a mated q-node, the capped-evasion case's 82 for the guard), and the table's 82 and the budget rule's 93 are kept, since they cost nothing and the stride may be lowered (the second verification). NE4 holds compared = 4 x its sample x the paths, and a sample of at least 3 of its 10 positions, in every build.
- **The floors.** A floor on the size of what a sweep counted is `floor_of(Release figure, sample figure)`: the Release figure wherever everything is taken, and in a sanitiser build's sample a stated number, measured and set a little below what the sample gives: for the long lists below the least of strides 10, 16 and 32, and for the determinism sweep's searches under node limits 28, below the 31 of one limit in 8.
- **The constants.** `kSanitiserStride` is 16, the sixth delegate's number, which the seventh confirmed. The short lists' two constants are the seventh delegate's setting 2 (below); a setting is a change of those two lines.

**How the short lists came to this.** The fixing round's stride reached one position of each short list (the verifier's finding 7). This follow-up first took both lists whole in every build. Whole, under address and undefined behaviour, the determinism sweep took 1,389 s user on the widest path and 3,390 s on the scalar path, and NE4 702 s and 775 s: 2,091 of the suite's 2,386 user seconds on the widest path and 4,165 of 4,770 on the scalar path, on this machine under a load average of 25 to 45. The seventh delegate found that no stride over the long lists could make room for that, and decided the rule above.

**The thinned cases.** M is what every other build takes, N what a sanitiser build takes at the committed constants.

| Case | M | N in a sanitiser build | Extras, and the kind each is there for | Kinds asserted in every build | Sample floors (Release floors) |
| --- | ---: | ---: | --- | --- | --- |
| `quiescence_scorer_sums_read_back_and_its_capture_turns_are_the_references` | 98 positions | 7 | none | a position compared; a position with a capture turn | compared > 6 (50); with a capture turn > 4 (10) |
| `quiescence_nm15_limit_and_evasion_cap_off_the_root_equals_the_reference` | 97 positions | 8 | 95, "funnel: a capture that mates": a mated q-node | a root compared; a mated q-node; a check spared; a check asked | roots >= 12 (250); q-nodes > 400 (10,000) |
| `quiescence_nm15_every_default_on_every_proven_claim_is_true` | 97 positions | 7 | none | a proven claim; a cap reached | claims > 250 (1,000) |
| `quiescence_nm15_off_is_the_old_reference_and_the_other_options_shape_nothing` | 82 positions | 6 | none | a search compared | searches > 5 (100) |
| `quiescence_mates_a_mated_score_is_never_reported_from_a_capped_evasion_node` | 97 positions | 8 | 82, "a hanging piece": a q-node in check past the cap while mated (the guard) | a search; the guard; a q-node stopped at the cap | none |
| `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` | 97 positions | 7 | none | a check spared under the defaults and under ATTACKS ALONE; asked under the defaults; asked where the flag does not cover; none spared there | spared > 300 under the defaults and under ATTACKS ALONE, asked > 300 where the flag does not cover (100 each) |
| `quiescence_table_the_q_root_stores_and_probes_and_its_entries` | 97 positions | 8 | 82, "a hanging piece": a mated verdict stored | a q-root store; a mated verdict stored (the planted entries run whole) | q-root stores > 400 (100) |
| `quiescence_determinism_and_a_sweep_of_node_limits` | 6 positions, 221 node limits | 6 positions, 38 node limits | none | all six positions searched twice; a proven root claim under a node limit | searches under node limits > 28 (150) |
| `quiescence_switches_off_has_no_q_node_plain_has_none_and_on_changes_the_search` | 82 positions | 6 | none | a search that quiescence changed | none |
| `quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector` | 97 positions | 8 | 93, "funnel: eight evasions": a q-node in check sent to the detector under settings 0 and 1 | q-nodes stopped under settings 0 and 1, failed under 2, sent to the detector under each of 0, 1 and 2; a proven claim | none |
| `quiescence_is_deterministic_from_a_cleared_table_and_on_every_kernel_path` | 10 positions | 4 (0, 3, 6, 9) | none | a search compared; a q-node | searches compared = 4 x the sample x the paths in every build |

**The long lists at strides 10, 16 and 32.** The sample's counts from the runs under address and undefined behaviour on the widest path (every case passed at each), with the extras above: every kind is reached at all three, so the stride changes in its one line.

| Count (the kind or floor it holds) | Stride 10 | Stride 16 | Stride 32 | Every position (Release) |
| --- | ---: | ---: | ---: | ---: |
| The scorer's capture turns: positions compared (> 6; 50) | 20 | 14 | 8 | 196 |
| The scorer's capture turns: positions with a capture turn (a kind; > 4; 10) | 10 | 10 | 6 | 114 |
| NM15 (a): roots compared (>= 12; 250) | 30 | 22 | 13 | 264 |
| NM15 (a): q-nodes (> 400; 10,000) | 5,121 | 702 | 480 | 39,616 |
| NM15 (a): mated q-nodes, checks spared, checks asked (kinds) | 4, 421, 68 | 4, 177, 54 | 4, 119, 38 | 142, 9,335, 862 |
| NM15 (b): proven claims (> 250; 1,000) | 706 | 342 | 281 | 7,386 |
| NM15 (b): caps reached (a kind) | 72 | 16 | 13 | 803 |
| NM15 (c): searches (> 5; 100) | 20 | 14 | 6 | 183 |
| Capped evasion nodes: the guard, stopped at the cap (kinds) | 1, 1,226 | 1, 152 | 1, 128 | 59, 4,018 |
| Check status: spared under the defaults and under ATTACKS ALONE (> 300 each; 100) | 426, 428 | 356, 356 | 327, 329 | 18,235, 18,183 |
| Check status: asked where the flag does not cover (> 300; 100), spared there (0) | 589, 0 | 396, 0 | 367, 0 | 21,932, 0 |
| Check status: asked under the defaults (a kind) | 109 | 61 | 54 | 3,534 |
| The table: q-root stores (> 400; 100), mated verdicts stored (a kind) | 1,236, 1 | 553, 3 | 496, 3 | 22,942, 105 |
| The switches: searches quiescence changed (a kind) | 7 | 5 | 3 | 61 |
| The budget rule: stopped under settings 0 and 1, failed under 2 (kinds) | 11, 11, 113 | 8, 6, 44 | 5, 4, 35 | 83, 78, 724 |
| The budget rule: to the detector under settings 0, 1 and 2 (kinds) | 1, 1, 16 | 3, 3, 14 | 2, 2, 10 | 14, 14, 331 |

**The suite's cost at setting 1.** Under address and undefined behaviour (RelWithDebInfo, Apple clang 15.0.0, the MacBook Air, CI's runtime options but the leak check, below), each case alone under `/usr/bin/time -l`, at stride 16 and the seventh delegate's setting 1 (one node limit in 4; NE4's positions 0, 2, 4, 6 and 8): user seconds and instructions retired. The Release column is each case alone in `build/engine` on this tree before the short lists' rule changed, where a Release build does the same searches (it takes everything either way). The load average moved between about 5 and 100 over these runs, so user seconds are high in places, instructions less so.

| Case | Release wall / user, s | A+U widest user, s | A+U widest instructions, 10^9 | A+U scalar user, s | A+U scalar instructions, 10^9 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `quiescence_the_sanitiser_sample_by_index_stride_and_extras` | 0.02 / 0.00 | 0.02 | 0 | 0.02 | 0 |
| `quiescence_options_their_defaults_plain_off_and_the_values_refused` | 0.07 / 0.06 | 0.19 | 2 | 0.19 | 2 |
| `quiescence_a_shared_table_refuses_a_search_with_other_quiescence_options` | 1.26 / 1.24 | 1.36 | 6 | 1.39 | 6 |
| `quiescence_the_evaluators_last_facts_are_relation_facts_under_each_scope` | 0.27 / 0.26 | 1.70 | 12 | 4.61 | 40 |
| `quiescence_scorer_every_option_in_its_band_on_every_playable_board` | 0.17 / 0.15 | 0.89 | 6 | 0.85 | 6 |
| `quiescence_scorer_sums_read_back_and_its_capture_turns_are_the_references` | 1.92 / 1.72 | 2.58 | 16 | 2.48 | 16 |
| `quiescence_scorer_the_three_shapes` | 0.08 / 0.07 | 0.27 | 2 | 0.26 | 2 |
| `quiescence_scorer_one_promotion_kind_in_the_band_and_the_designated_move_first` | 0.08 / 0.07 | 0.24 | 2 | 0.25 | 2 |
| `quiescence_scorer_is_made_from_the_moves_and_the_main_scorer_is_not_one` | 0.09 / 0.07 | 0.24 | 2 | 0.24 | 2 |
| `quiescence_the_exchange_test_on_built_positions` | 0.08 / 0.07 | 0.25 | 2 | 0.24 | 2 |
| `quiescence_the_exchange_test_no_defence_fact_ever_names_a_victim_on_a_history_board` | 0.11 / 0.10 | 0.51 | 4 | 0.49 | 4 |
| `quiescence_scorer_among_equal_promotion_kinds_the_first_in_the_engines_order_takes_the_band` | 0.08 / 0.07 | 0.24 | 2 | 0.25 | 2 |
| `quiescence_nm15_limit_and_evasion_cap_off_the_root_equals_the_reference` | 169.76 / 161.48 | 25.36 | 130 | 41.51 | 265 |
| `quiescence_nm15_every_default_on_every_proven_claim_is_true` | 61.70 / 60.52 | 31.34 | 152 | 67.34 | 400 |
| `quiescence_nm15_off_is_the_old_reference_and_the_other_options_shape_nothing` | 11.47 / 10.47 | 4.85 | 29 | 11.26 | 64 |
| `quiescence_mates_a_mate_in_one_found_at_depth_one_and_the_mated_q_root` | 0.11 / 0.08 | 0.37 | 3 | 0.48 | 4 |
| `quiescence_mates_a_capture_turn_that_mates_and_a_quiet_mate_quiescence_does_not_see` | 0.10 / 0.09 | 0.43 | 4 | 0.49 | 4 |
| `quiescence_mates_a_mated_score_is_never_reported_from_a_capped_evasion_node` | 47.65 / 44.28 | 3.22 | 16 | 6.79 | 42 |
| `quiescence_no_capture_no_generator_from_the_facts_and_under_scope_none_from_the_moves` | 0.11 / 0.08 | 0.39 | 3 | 0.59 | 5 |
| `quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover` | 8.55 / 7.57 | 1.07 | 6 | 2.48 | 18 |
| `quiescence_caps_eight_capture_turns_part_of_q_and_four_evasions_a_skip` | 0.11 / 0.09 | 0.40 | 3 | 0.48 | 4 |
| `quiescence_table_the_q_root_stores_and_probes_and_its_entries` | 7.49 / 6.72 | 2.84 | 15 | 4.77 | 28 |
| `quiescence_depth_bound_kmaxply_less_the_quiescence_turns` | 0.10 / 0.08 | 0.41 | 3 | 0.65 | 5 |
| `quiescence_determinism_and_a_sweep_of_node_limits` | 351.39 / 320.25 | 560.58 | 4,699 | 1318.16 | 8,482 |
| `quiescence_switches_off_has_no_q_node_plain_has_none_and_on_changes_the_search` | 2.61 / 2.52 | 0.42 | 6 | 1.17 | 10 |
| `quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector` | 61.83 / 60.76 | 18.17 | 150 | 61.22 | 395 |
| `quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict` | 0.08 / 0.07 | 0.31 | 3 | 0.40 | 3 |
| `quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once` | 0.08 / 0.07 | 0.34 | 4 | 0.42 | 4 |
| `quiescence_take_a_later_equal_turns_proof_supports_the_lower_bound` | 0.15 / 0.14 | 0.43 | 3 | 0.60 | 4 |
| `quiescence_is_deterministic_from_a_cleared_table_and_on_every_kernel_path` | 140.82 / 122.12 | 954.61 | 7,778 | 1217.07 | 7,965 |
| `quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two` | 0.15 / 0.13 | 0.71 | 6 | 1.37 | 11 |
| `quiescence_searchcheck_exit_status_and_its_expect` | 0.01 / 0.00 | 0.01 | 0 | 0.01 | 0 |
| `quiescence_searchcheck_check_six_its_three_reasons` | 1.11 / 1.05 | 8.88 | 63 | 8.47 | 63 |
| **All 33 cases** | **870 / 802** | **1624** | **13,134** | **2757** | **17,862** |

**The two short lists at the three settings,** each case alone, the same build and options:

| Case, setting | Widest user, s | Widest instructions, 10^9 | Scalar user, s | Scalar instructions, 10^9 |
| --- | ---: | ---: | ---: | ---: |
| the determinism sweep, setting 1 (one limit in 4; positions 0, 2, 4, 6, 8) | 561 | 4,699 | 1318 | 8,482 |
| the determinism sweep, setting 2 (one in 6; 0, 3, 6, 9) | 444 | 3,320 | 594 | 5,719 |
| the determinism sweep, setting 3 (one in 8; 0, 4, 8) | 400 | 2,966 | 330 | 5,114 |
| NE4, setting 1 (one limit in 4; positions 0, 2, 4, 6, 8) | 955 | 7,778 | 1217 | 7,965 |
| NE4, setting 2 (one in 6; 0, 3, 6, 9) | 12 | 131 | 29 | 204 |
| NE4, setting 3 (one in 8; 0, 4, 8) | 16 | 215 | 21 | 314 |

Position 2 of NE4's ten is far the dearest: positions 0, 3, 6 and 9, and 0, 4 and 8, take seconds, and positions 0, 2, 4, 6 and 8 most of a quarter of an hour.

**The pre-estimate and the setting taken** (the seventh delegate's condition 9). For a path, r = 1 + added / base, with base the whole suite's user seconds on that path before the piece (the session's runs on the self-play tree: 1,350 s on the widest path, 2,706 s on the scalar path, 408 cases) and added this suite's cases each alone at the setting; the other suites' after-less-before is the session's, measured on the merged tree. The jobs, by "The bases for the next piece" in `G1c-driver.md`, "CI", as they stood at `000a563`: widest-path job 524 + 722 x r, scalar-path job 283 + 1,450 x r.

| Setting | This suite, widest user s | r widest | Widest job, s | This suite, scalar user s | r scalar | Scalar job, s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1,624 | 2.20 | 2,114 | 2,757 | 2.02 | 3,210 |
| 2 | 565 | 1.42 | 1,548 | 845 | 1.31 | 2,186 |
| 3 | 525 | 1.39 | 1,527 | 572 | 1.21 | 2,040 |

Setting 1 puts the scalar-path job past 2,400 s and setting 2 under it, so setting 2 is committed: `kSanitiserLimitStride` 6 and `kSanitiserNe4Stride` 3. At it the suite took about 565 user seconds on the widest path and 845 on the scalar path (setting 1's other 31 cases with setting 2's two, each alone, under load); run whole in one process on a quiet machine (load average about 5) it took 237 user seconds on the widest path and 426 on the scalar path, 3,983 and 7,216 x 10^9 instructions. The pre-estimate sizes the sample and decides no push.

**The full-sample switch.** In a sanitiser build the environment variable `FRACTAL_FULL_SAMPLE=1` makes every sweep take every position and every node limit and hold the Release floors, and each thinned sweep then prints "m of m positions (a sanitiser build, the full sample)" or "m of m node limits (a sanitiser build, the full sample)". It can only enlarge the sample. It is read in one function inside the `#if defined(FRACTAL_SANITIZED)` block, so a build without the definition never reads it. It is documented in the suite's header comment, in the helper's comment, and beside `FRACTAL_SANITIZE` in `CMakeLists.txt` (a comment, with no change to the build's logic). A run-time switch was chosen over a configure-time one: the same sanitiser build then runs both the per-push sample and the full one, with no second build directory.

**The projection** (the seventh delegate's conditions 10 to 12), job by job, against "The bases for the next piece" in `G1c-driver.md`, "CI" as merged: the widest-path job 529 + 722 x r_w, the scalar-path job 283 + 1,450 x r_s, Fractal's thread job over the suites that start threads 129 + 408 x T, and over the other suites 135 + 1,266 x T. By run id (the seventh delegate's condition 22): each P is run 47570189586's; the thread halves' E and P are from runs 47585757057 and 47615540410; the widest-path job's E, 529, from run 47615540410. r_w and r_s are the larger of the user-seconds and the instructions ratios of Fractal's whole suite under address and undefined behaviour after the piece to before it, each in one process; T the larger of the user and wall ratios of each thread job's line under ThreadSanitizer. The session's first quiet pair, on `4dcaf1c` before the self-play suite's runs were made cheaper, gave r_w 1.928 and r_s 1.513, T 1.269 for the other suites and none for the threads half, whose line stopped at `selfplay_program_combine` (the runner's 300 s limit). The figures that decide were measured again on the final tree (`8d8167e`), on a quiet machine (load average 1.5 to 4.0), the tree before the piece and then the tree after it ("At the merge", below, has every run): r_w 1.492 and r_s 1.413, each the larger of the user-seconds ratio and the instructions-retired ratio, so the widest-path job 529 + 722 x 1.492 = 1,606 s and the scalar-path job 283 + 1,450 x 1.413 = 2,332 s; T 2.152 for the suites that start threads and 0.909 for the other suites, taken as 1, so the thread jobs 129 + 408 x 2.152 = 1,007 s and 135 + 1,266 = 1,401 s. All four are under their mark, so the piece is pushed. Each mark is 2,400 s; an address and undefined job may go to 2,700 s with the next suite's room stated.

**The full sample under address and undefined behaviour.** On this tree before the short lists' rule changed, where the switch makes the same searches as now (every position and every node limit, whatever the constants), under address and undefined behaviour (RelWithDebInfo, Apple clang 15.0.0, the widest path, neon), with `FRACTAL_FULL_SAMPLE=1`, each case alone: the 31 cases run there took 3,139 s wall and 2,598 s user, and the two short lists' runs taken whole, which are their full sample, 2,352 s and 2,091 s; 5,492 s wall and 4,689 s user in all. Every case exited 0, and there was no sanitiser report. Each thinned case printed "M of M positions (a sanitiser build, the full sample)", and every count each case printed equals the Release run's, line for line (the sample's own case differs only in naming the build). NM15 (a) held 1.12 GB at its peak, the only case above 1 GB. The runtime options were CI's but one: this platform refuses the leak check ("AddressSanitizer: detect_leaks is not supported on this platform"), so `detect_leaks=1` was left out; every other option of CI's `ASAN_OPTIONS` and `UBSAN_OPTIONS` ran as written there.

**What is owed.** The full sample under address and undefined behaviour on the merged code, before the push (the sixth delegate's condition 10: the session's). At G1c's close on the desktop, beside the first delegate's condition 7: the undefined-behaviour trap build, as G1b ran it, with `FRACTAL_FULL_SAMPLE=1`, on the default, AVX2 and scalar paths (condition 13). Each sanitiser job's seconds and pass beside its projection, with the run id and the runner, after the push (the seventh delegate's conditions 13 and 23).

**The Lazy SMP suite reaches quiescence with 2 or more threads.** The engine builds every thread's `Search` from `search_options()` (`src/engine.cpp`, `Engine::build`), which takes `SearchOptions`' defaults, `quiescence_turns` 2, and no case of `tests/test_threads.cpp` sets the search-options seam. So every Lazy SMP case searches with quiescence on. The end record carries each thread's nodes but no q-node count, so the new case `threads_quiescence_q_nodes_on_gos_of_two_and_four_threads` counts them by an identity it first holds on one thread: in a search of depth 1 every node but the root is a q-node (a node of depth 0 is the q-root), and a lone `Search` under the engine's options gives q-nodes = nodes - 1 on each of the four positions. In 8 gos of depth 1 with 2 and 4 threads (the count varies from run to run, as Lazy SMP does), the ThreadSanitizer run on the final tree searched 68,634 q-nodes, 45,756 of them on the 16 helpers that searched, with no report. A Release run searched 57,452, 37,902 of them on 13 helpers. The case requires q-nodes on every go and holds the identity on every position. A count from the threads themselves would need the end record to carry the threads' counters, an engine change this follow-up does not make.

**NM17.** Every case of Fractal's suite runs under address and undefined behaviour on both kernel paths, and 11 cases sweep a sample of their positions or node limits there.

## Checks

On `8d8167e`, the tree merged with `7e60a2a`, 6 December 2026, on the MacBook Air (Apple M4, 10 cores, 16 GB, macOS), Apple clang 15.0.0, `build/engine`, Release, warnings as errors, unless a row says otherwise. The last rows are of the commit after it, which changes only the source scan of the helper's case and this report.

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, warnings as errors; only the linker's note "ignoring duplicate libraries: 'libt5d_core.a'" |
| The copied suite, with its inventory | "total 366 0 3 (369 selected, 16.2 s)"; "inventory: 29 suites as recorded (t5d-tests.tsv)", exit 0 |
| Fractal's suite, with its inventory | "total 444 0 0 (444 selected, 365.9 s)", 366 s wall, 362 s user, load average 2.2; "INVENTORY test_engine.cpp: recorded 22 passed, 0 skipped; this run 24 passed, 0 skipped"; "INVENTORY test_search_quiescence.cpp: recorded absent; this run 33 passed, 0 skipped"; "INVENTORY test_threads.cpp: recorded 14 passed, 0 skipped; this run 15 passed, 0 skipped"; exit 1, by those three suites alone (the session records the inventory). Every other suite as recorded, the self-play suite's 28 cases among them |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "223 files of this repository"; "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "15 search sources, 0 findings" |
| The shadow check on every source added or changed | "sources checked: 6; shadow warnings: 0" (the two headers are compiled in them) |
| `python3.12 -m unittest discover -s tools/tests` | "Ran 131 tests", "OK" (the thread inventories' division test passes on the tree as it stands, the quiescence suite in neither of its inventories nor in the whole one yet) |
| `tools/check_bench.py`, the widest path and `FRACTAL_SIMD=scalar` | "the signature is 15630643317106850130, as pinned" both times, after `--record` ("Pins") |
| `tools/check_selfplay.py` | "the slice checksum is 6520802781558933272, as pinned", 2,050 s wall, 2,040 s user, load average 5.1 to 1.7, after `--record` ("Pins") |
| `tools/check_selfplay.py --short` | "the short run's slice checksum is 15889321310518509463, as pinned", 14.2 s wall, 14.1 s user |
| `fractal-searchcheck`, CI's parameters, `--driver plain --expect 10077710911993804378` | "findings: 0"; "checksum as expected: 10077710911993804378"; exit 0 |
| `fractal-searchcheck`, CI's parameters, `--quiescence 0 --expect 1885327506247645378` | "findings: 0"; "checksum as expected: 1885327506247645378"; exit 0 |
| `fractal-searchcheck`, CI's parameters, `--expect 15845254965699778106` | "findings: 0"; "checksum as expected: 15845254965699778106"; exit 0 |
| ThreadSanitizer, RelWithDebInfo, `TSAN_OPTIONS=halt_on_error=1:second_deadlock_stack=1`: the two thread jobs' lines as `7e60a2a`'s workflow words them, each with `--skip-suite test_search_quiescence.cpp` and a scratch inventory written | The suites that start threads: "total 145 0 299 (444 selected, 205.8 s)", 206 s wall, 278 s user, load average 3.9 to 4.2. The others: "total 214 0 230 (444 selected, 566.2 s)", 566 s wall, 558 s user, load average 4.2 to 2.3. 0 reports in either |
| ThreadSanitizer, the self-play suite in one process | "t5d-tests: 28 passed, 0 failed, 28 run", 95.5 s wall, 89.4 s user, load average 6.0 |
| Address and undefined sanitisers, RelWithDebInfo, the committed sample: Fractal's whole program in one process, the widest path and `FRACTAL_SIMD=scalar` | "t5d-tests: 444 passed, 0 failed, 444 run" on each; 0 reports; 660 s wall, 655 s user and 14,596 x 10^9 instructions on the widest path, 1,327 s, 1,348 s and 29,621 x 10^9 on scalar; load average 1.7 to 4.0 |
| The next commit: `cmake --build build/engine`; `fractal-tests quiescence_` | Built; "t5d-tests: 34 passed, 0 failed, 34 run" (the suite's 33 and the threads case), 304 s wall, load average 1.9 to 3.7; the helper's case: "23 lines name the definition, the build's kind or the full sample, all in the helper and this case; one read of the environment" |
| The next commit: Fractal's whole program through `run_tests.py`, no inventory | "total 444 0 0 (444 selected, 395.5 s)", 391 s user, exit 0, load average 3.7 to 3.9 |
| The next commit: the three searchcheck lines above, `check_bench.py` on both paths, `unittest discover`, `check_docs.py` | the same three checksums "as expected", exit 0; "15630643317106850130, as pinned" both times; "Ran 131 tests", "OK"; "0 problem(s)" |
| The next commit: the helper's case under address and undefined | "a sanitiser build"; "t5d-tests: 1 passed, 0 failed, 1 run" |

On the earlier tree, `4dcaf1c`, the sample's studies ran under address and undefined, the committed sample and setting 1 each case alone, strides 16 and 32, and `FRACTAL_FULL_SAMPLE=1` each case alone: every case passed with 0 reports ("The suite under the sanitisers").

- **Not run:** `oracles/harness.py verify` and `gate --tier commit`, which cannot run in a worktree: the oracles are not checked out there, and every problem they print is that (the session runs them at the merge); the nightly tier; `fractal-legality --verify` (no copied code changed). The two long cases ran once on this tree ("Tests").
- **Not built here:** g++ 13.3, clang 18.1 and MSYS2's g++ 16.2, which CI builds with. The new code follows the build notes' rules (every standard header included, `if (c) ++n;`, no mixed-sign arithmetic); CI will be the first to compile it.
- **Inventories, case counts on the merged tree for the session to record:** `test_capi_game.cpp` 11, `test_engine.cpp` 24 (was 22), `test_eval.cpp` 24, `test_evaluator.cpp` 26, `test_features.cpp` 21, `test_inline_vector.cpp` 12, `test_kernels.cpp` 13, `test_legality.cpp` 11, `test_net_file.cpp` 41, `test_notation.cpp` 7, `test_pool.cpp` 17, `test_protocol.cpp` 38, `test_relations.cpp` 18, `test_search_base.cpp` 27, `test_search_driver.cpp` 37, `test_search_quiescence.cpp` 33 (new), `test_selfplay.cpp` 28, `test_small_words.cpp` 1, `test_symmetry.cpp` 14, `test_threads.cpp` 15 (was 14), `test_timeman.cpp` 9, `test_tt.cpp` 15, `test_turn_state.cpp` 2: 444 in all. The thread jobs' two lines with `--skip-suite test_search_quiescence.cpp` added wrote, into scratch files, 145 passed (the suites that start threads) and 214 passed (the others); the quiescence suite starts no thread (`std::thread`, `std::async` and `std::jthread` occur neither in it nor in `tests/search_reference.hpp`).

**For the session** (each item was done at the merge: "At the merge", below). This piece is merged with `7e60a2a` in its worktree; the workflow files there are `7e60a2a`'s, whole, and the session writes the piece's lines on top of them. Line numbers are of `7e60a2a`'s `.github/workflows/ci.yml`.

- **The searchcheck lines,** in each of the three build jobs: lines 91, 205 and 296 gain `--expect 10077710911993804378` (`--driver plain`); lines 93, 207 and 298, which run the default search and so now quiescence, become `build/engine/fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --stride 50 --net test:1 --quiescence 0 --expect 1885327506247645378`; beside each, a new line `build/engine/fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --stride 50 --net test:1 --expect 15845254965699778106`.
- **The unit test of `--expect`,** beside lines 84 and 198: `$PY -m unittest tools/tests/test_searchcheck_expect.py`. The tools job's `discover` (line 693) runs it too, skipped where nothing is built.
- **The two thread-sanitiser jobs over Fractal's suites** (lines 563 and 615) each gain `--skip-suite test_search_quiescence.cpp` (the suite starts no thread), and the inventory split's step (line 80) gains `--neither test_search_quiescence.cpp`; the three inventories are recorded again by their commands.
- **The two address and undefined jobs' kernel-paths steps** (lines 406 and 473) each also name `quiescence_the_sanitiser_sample_by_index_stride_and_extras` (the seventh delegate's condition 20), which prints the sample's three constants and the build's kind in one line. Their header comments gain the sentence that the sweeps of the search suites take a sample in a sanitiser build (the sixth delegate's condition 12).
- **The short run's step** (lines 119, 233 and 324) holds the short pin recorded with the slice on this tree ("Pins"); `selfplay-slice.yml` holds the slice's.
- **The inventories** are the session's to record by their commands: `fractal-tests.tsv`, `fractal-tests-thread-threads.tsv` and `fractal-tests-thread-rest.tsv` (counts under "Checks").

## At the merge

By the session, on 6 and 7 December 2026. The piece's commits in its worktree were carried onto `phase-1c-search` on top of `7e60a2a`: `94e3de3` and `6cf2ca1` (the two builders), `920b48e` (the three reviews closed, on the engine's base), `54f0d8e` (the sixth delegate's conditions and the first verification's findings), `4dcaf1c` and `0f7fac7` (merges of the branch's head as it moved), `af6bfe0` (the self-play suite's cheaper runs, the second verification's findings, the cost as a finding) and `8d8167e` (the pins), and `471cf01` (the third verification's findings). Twenty of the 22 files are the worktree's, byte for byte (each file's blob hash compared with `471cf01`'s). The two that differ are this report, where the session filled in the figures that were its to measure, "Delegate decisions", the profile's paragraph and this section, and `docs/MEASUREMENTS.md`, to which the session added the profile's entry 22.

- **The workflow file's lines** are the session's, written on `7e60a2a`'s file as the piece's list asks: the three search-check lines in each build-job definition, each with its `--expect` (10077710911993804378 for `--driver plain`, 1885327506247645378 for `--quiescence 0`, 15845254965699778106 for the default search), and the tool's `--expect` unit test run against the built tool; both thread-sanitiser lines over Fractal's suites gain `--skip-suite test_search_quiescence.cpp` and the split check's step `--neither test_search_quiescence.cpp`; each address and undefined-behaviour job's kernel-paths step also runs `quiescence_the_sanitiser_sample_by_index_stride_and_extras`; the comments say so. The file was parsed as YAML.
- **The three inventories were recorded again by their commands:** `tools/inventory/fractal-tests.tsv` from 22 suites and 408 cases to 23 and 444 (`test_search_quiescence.cpp` 33, `test_engine.cpp` 22 to 24, `test_threads.cpp` 14 to 15); `fractal-tests-thread-threads.tsv` from 142 run to 145; `fractal-tests-thread-rest.tsv` 214 run, as before. The split check: "23 suites and 444 cases of fractal-tests.tsv, each in exactly one half or named as left out (444 cases held)". The new suite starts no thread (no `std::thread`, `std::async` or `std::jthread` in it, and it builds no engine), so both thread jobs leave it out under ruling 37 of `G1c-driver.md`.
- **The pins that moved,** each recorded by its own command on the piece's tree, because the engine builds its searches from `SearchOptions`' defaults, which now hold quiescence of two turns:

  | Pin | Before | With this piece |
  | --- | --- | --- |
  | The bench's signature (`tools/inventory/bench-signature.txt`) | 5910712389654120484 | 15630643317106850130 |
  | NM16's slice (`tools/inventory/selfplay-slice.txt`) | 7618870708595925310 | 6520802781558933272 |
  | The short run (`tools/inventory/selfplay-slice-short.txt`) | 18182643913587755519 | 15889321310518509463 |
  | The search check, the default search (the workflow's `--expect`) | 1885327506247645378 | 15845254965699778106 |

  The search check's old default line is now the `--quiescence 0` line and keeps 1885327506247645378; `--driver plain` keeps 10077710911993804378. The slice's new value is this machine's until the workflow `selfplay-slice` has printed it on all four targets (the eighth delegate's condition 13).
- **The engine object and the protocol** are reported where they live: `G1c-engine.md` and `G1c-protocol.md`, "At the merge" ("Changed since, with the quiescence piece"); the self-play cases that were given cheaper games in `G1c-selfplay.md`.

**The measurements that decide the push** (the seventh delegate's conditions 10, 16 and 17). MacBook Air (Apple M4), Apple clang 15.0.0, RelWithDebInfo, a quiet machine (load average 1.5 to 4.0). The tree before the piece is the main tree at `7e60a2a`; the tree after it is the piece's final tree, `8d8167e`. The before-runs ran from 20:33 to 21:09 on 6 December and the after-runs from 21:28 to 22:11, each whole suite in one process. Seconds are for scale; the ratio that decides is the larger of the two.

| Run | Cases | Wall s | User s | Instructions retired | Reports |
| --- | ---: | ---: | ---: | ---: | ---: |
| Address and undefined behaviour, before, widest path | 408 | 458.41 | 438.50 | 9,789,227,913,679 | 0 |
| The same, scalar path | 408 | 963.42 | 951.64 | 20,970,027,588,889 | 0 |
| After, widest path | 444 | 577.81 | 582.43 | 14,607,103,599,150 | 0 |
| After, scalar path | 444 | 1,237.29 | 1,260.37 | 29,633,068,970,843 | 0 |
| ThreadSanitizer, before, the suites that start threads ("total 142 0 266") | 142 | 108.21 | 108.43 | | 0 |
| The same, the other suites ("total 214 0 194") | 214 | 626.54 | 614.71 | | 0 |
| After, the suites that start threads ("total 145 0 299") | 145 | 178.88 | 233.37 | | 0 |
| After, the other suites ("total 214 0 230") | 214 | 567.24 | 558.82 | | 0 |

| CI job | Its base | The growth measured | Projected | Mark |
| --- | --- | --- | ---: | ---: |
| Address and undefined behaviour, widest path | 529 + 722 x r | r 1.492 (user seconds 1.328, instructions 1.492) | 1,606 s | 2,400 s |
| Address and undefined behaviour, scalar path | 283 + 1,450 x r | r 1.413 (1.324, 1.413) | 2,332 s | 2,400 s |
| Thread, the suites that start threads | 129 + 408 x T | T 2.152 (wall 1.653, user 2.152) | 1,007 s | 2,400 s |
| Thread, the other suites | 135 + 1,266 x T | T 0.909, taken as 1 | 1,401 s | 2,400 s |

A first pair, made on `4dcaf1c` before the self-play case was mended, gave r 1.928 and 1.513, and the thread job's line over the suites that start threads stopped at the runner's limit for one case; it is what found that case. The scalar-path job leaves 68 s under its mark and 368 s under 2,700 s: that is the room the next search suite has on the scalar path before a job must be divided (ruling 44 of `G1c-driver.md`).

**The full sample under address and undefined behaviour on the merged tree** (the sixth delegate's condition 10), by the session, in the main tree with the piece carried in, widest path, `FRACTAL_FULL_SAMPLE=1 fractal-tests quiescence_`: 34 cases passed (the suite's 33 and the Lazy SMP suite's new case, which the filter also matches), in 2,575 s wall and 2,527.55 user s, 41,986,144,117,366 instructions retired, 1.77 GB at most, with no sanitiser report (no report file). Every line each case prints equals the Release run's on the same tree (443.6 s for the 34 in one process), but for two: the sample's own line, which names the build, and the Lazy SMP case's q-node count, which varies with the threads' timing (66,729 against 65,947). The sanitiser build printed 18 lines more, each sweep's "N of N" under the switch. The run was made on the tree as carried from `8d8167e`; the last commit changed the source scan of the sample's own case and no search. The leak check was not run: this platform refuses `detect_leaks`, and CI's sampled run keeps it.

**The third verification,** of the last fix round (`0f7fac7`, `af6bfe0`, `8d8167e`), by two independent agents in copies of their own, is reported in "The reviews", above. Both found the code done: nothing weakens a check that existed before the round and nothing can make the search state a false claim; the two end-record fields follow `thread_nodes`' rule on every path (written by one helper before its join, read after every join); the merge loses and doubles nothing; the pins and the three search-check checksums are as recorded. Their findings, a gap in the sample's source scan and stale or wrong text in this report and in entry 21, were closed in `471cf01`. They planted 60 faults between them besides the replants: every one the round's new code exists to catch fails a case.

**Checks on the merged tree,** MacBook Air, Apple clang 15.0.0, Release, warnings as errors, with other agents' work beside them:

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, warnings as errors |
| The copied suite | "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "total 444 0 0 (444 selected, 368.2 s)"; "inventory: 23 suites as recorded (fractal-tests.tsv)" |
| The two thread jobs' lines, without the sanitiser | "total 145 0 299 (444 selected, 22.1 s)", "inventory: 23 suites as recorded (fractal-tests-thread-threads.tsv)"; "total 214 0 230 (444 selected, 31.4 s)", "inventory: 23 suites as recorded (fractal-tests-thread-rest.tsv)" |
| The split check, as the workflow words it | "left out of both: 3 suites, 85 cases: test_search_driver.cpp test_search_quiescence.cpp test_tt.cpp"; "23 suites and 444 cases of fractal-tests.tsv, each in exactly one half or named as left out (444 cases held)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "223 files of this repository"; "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "15 search sources, 0 findings" |
| `python3.12 -m unittest discover -s tools/tests` | "Ran 131 tests", "OK" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-searchcheck`, the workflow's three lines | `--driver plain`, `--quiescence 0` and the default: "checksum as expected: 10077710911993804378", "checksum as expected: 1885327506247645378", "checksum as expected: 15845254965699778106"; "findings: 0" each |
| `fractal-notation --records build/t0db --games 733` | "differences: 0" |
| `tools/check_bench.py --exe build/engine/fractal`, and with `FRACTAL_SIMD=scalar` | "the signature is 15630643317106850130, as pinned (bench-signature.txt)", both |
| `tools/check_selfplay.py`, the slice (the eighth delegate's condition 12) | "the slice checksum is 6520802781558933272, as pinned (selfplay-slice.txt)", 2,509 s |
| `tools/check_selfplay.py --short`, CI's step | "the short run's slice checksum is 15889321310518509463, as pinned (selfplay-slice-short.txt, beside the slice's 6520802781558933272 in selfplay-slice.txt)", 13 s |
| The scripted session, as CI's step runs it | `5duciok`; a `bestmove`; `bench nodes 50 --expect 1` differs, exit status 1 |

- **Not run here:** the nightly tier; `fractal-legality --verify` (no copied code changed); g++, MSYS2 and clang 18, which CI builds with.

**CI on the merged commit** (a table of the branch's runs, and of each sanitiser job's steps and runner, is in `G1c-driver.md`, "CI").

- **`8e093da`, `ci` run 47649682645: the g++ jobs did not build.** g++ 13.3 (linux, arm64, the two thread jobs over Fractal's suites) and MSYS2's g++ 16.2 refused one line of this piece's suite, `std::memcpy(&c, values.data(), sizeof c)` in the case that names every counter once, under `-Werror=class-memaccess`: `SearchCounters` is trivially copyable (asserted beside the call), and its member initialisers make it a non-trivial class for that warning. Apple clang 15 and CI's clang 18 accept the typed pointer, so no build here showed it. It was the one diagnostic of the three g++ versions: `src/search.cpp`, `src/engine.cpp` and the other test files had compiled. The destination is now cast to `void*` (`9083146`); the case prints what it printed.
- **The same run's clang jobs passed,** and gave the first times of the two address and undefined-behaviour jobs with this piece in them: the widest path 17 min 0 s (the 444 cases in 616.8 s, a runner with AVX-512) and the scalar path 34 min 11 s (1,840.3 s, on the EPYC 7763 without AVX-512 that is the slow runner of the driver report's table), each with no report and each printing "the sample: stride 16 over the long lists, one in 6 of the determinism sweep's node limits, one in 3 of NE4's positions; a sanitiser build". Projected: 1,606 s and 2,332 s. In CI: 1,020 s and 2,051 s.
- **`9083146`, `ci` run 47652963055: all eleven jobs passed.** The first build of this piece by g++.
  - **NE4 on every target:** the three search-check lines printed "checksum as expected" with 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0`) and 15845254965699778106 (the default search), "findings: 0" each, on linux gcc 13.3 and linux clang 18 (AVX-512), Windows MSYS2 g++ 16.2 and arm64 (NEON). The bench's signature, 15630643317106850130, printed "as pinned" on the widest and the scalar path on all four, and the short run 15889321310518509463 "as pinned" on all four. They are the numbers Apple clang prints here.
  - **The suite:** "test_search_quiescence.cpp 33 0 0", "total 444 0 0" and "inventory: 23 suites as recorded (fractal-tests.tsv)" in the four build jobs, the 444 cases in 585 s (linux gcc) to 785 s (Windows). The build jobs took 15 to 26 minutes whole, where they took 8 to 17.
  - **Address and undefined behaviour:** the widest path 17 min 16 s (614.6 s) and the scalar path 27 min 18 s (1,479.3 s), the 444 cases in each, the sample's line in both logs, no report.
  - **The thread sanitiser:** the suites that start threads "total 145 0 299 (444 selected, 550.8 s)", 11 min 17 s, this piece's Lazy SMP case among them; the other suites "total 214 0 230 (444 selected, 735.2 s)", 13 min 55 s; no report. Projected: 1,007 s and 1,401 s. In CI: 677 s and 835 s.
- **`selfplay-slice`, run 47649682608, on `8e093da`: all four jobs passed,** started by the push because it recorded the pins. Each printed "the slice checksum is 6520802781558933272, as pinned (selfplay-slice.txt)": linux gcc in 2,340 s and linux clang in 2,384 s (AMD EPYC 9V45), Windows in 2,706 s (the same processor) and arm64 in 3,968 s (Neoverse-N2). So the slice's new value stands (the eighth delegate's condition 13): four CI compilers and Apple clang print it. No job came near the delegate's mark of 150 minutes for asking again.

## Delegate decisions

The owner's instruction of 4 December 2026 ("continue with using a fable agent to answer questions you would normally ask me and when updating the spec doc") puts to a delegated agent each question the session would have asked him. `G1c-driver.md`, "Delegate decisions", holds the list, items 1 to 7, and `G1c-selfplay.md` the fifth's and the eighth's records. Three delegates decided things for this piece. None changed a file, built anything or ran a program of the project, and each decision is the owner's to confirm or reverse.

1. **The sixth delegate, 5 December: in a sanitiser build the suite's sweeps take a fixed sample of their lists, and every other build takes them whole** (ruling 41; its conditions in brief are item 6 of `G1c-driver.md`'s list). The question was the suite's cost under address and undefined behaviour: 4,840 s for its 22 default cases here, where CI runs Fractal's suite on two kernel paths inside 60 minutes. "The suite under the sanitisers", above, goes through its conditions one by one.
2. **The seventh delegate, 6 December: the stride stays 16, the two short-list sweeps take a sample but never one position, and each CI sanitiser job is projected by itself** (the sentence added to ruling 41; item 7 of `G1c-driver.md`'s list and its rulings 42 to 44). For this piece: the determinism sweep keeps its six positions and takes one node limit in 6; the kernel-path comparison takes 4 of its 10 positions; the projection above decided the push.
3. **The eighth delegate, 6 December: quiescence merges as the default search now, with its cost in Fractal's own games written as a finding** (ruling 44; `G1c-selfplay.md`, rulings 16 and 17 and its record there). For this piece: the cost goes into this report as a finding whose cause is not asserted beyond what is measured; the measuring half of the budgets' sizing is brought forward, as a profile of named searches on this piece's tree before the pruning heuristics merge (above; `docs/MEASUREMENTS.md`, entry 22), the same searches to be measured again on that piece's tree; nothing of the search, the budgets or the options changes on the profile's strength without a written proposal in a gate report; and both self-play pins are recorded by one command.

What each delegate noted for the owner beyond its questions is in `G1c-driver.md` and `G1c-selfplay.md`, "Delegate decisions". Three of those notes bear on this piece: a node limit no longer bounds a search's time (twenty nodes a turn took 3.0 s in game 38); the cost does not follow the multiverse's width, so a bootstrap revisit that removes hundred-timeline games would not remove it; and the budgets' sizing that step 10 owes (spec 5.4; ruling 9 of the base) is where a counted ceiling on a search's work at one node would be decided, which is his.

## Rulings needed

Rulings 1 to 20 are the design's (its section 8, last bullet), each as built. Rulings 21 to 30 are the first builder's decisions, 31 to 40 the second builder's, 42 and 43 the fixing round's; ruling 41 is a delegate's decision, which replaces the fixing round's, and ruling 44 the eighth delegate's.

1. **Q as the horizon's value, and what PROVEN then means.** Built: Q(s) is a function of the position, the net and the options that shape it; PROVEN at a node of depth d is a claim about the minimax tree that takes every legal turn to depth d with Q at its horizon, and at a q-node about Q with its turns left. The alternative keeps the static evaluation as the horizon's value and treats quiescence as a heuristic whose results are never proven. **Recommended:** confirm.
2. **A mate through quiescence is a bound on the game's distance,** and the driver still ends deepening at a proven win or loss. The alternative goes on deepening for a shorter mate. **Recommended:** confirm; the distance is exact with quiescence off.
3. **The capture cap is part of Q, the evasion cap a skip.** Built as 2.4 of the design: the first `quiescence_captures` capture turns in the generator's order define Q, and reaching the cap is not a skip; in check Q is over every legal turn, and the cap of four makes the node skip (one extra pull tells whether a turn was left). The alternative makes both caps skips (no proven value from a capped node) or both part of Q (which the mate guard makes depend on values). **Recommended:** confirm.
4. **"No capture, no generator" reads captures alone,** so a promotion without a capture gives Q = e (6.2's wording). The alternative counts promotions too. **Recommended:** confirm.
5. **The designated quiet move from the position alone:** the first quiet move of the board in `generate_moves`' order, never from the quiet rank, against 6.2's "best-ordered" (the two agree while every rank is 0). What it costs where that move is illegal is measured above. The alternative is a quiet sub-band ranked by the move's index. **Recommended:** confirm, and revisit when killers and history rank quiet moves.
6. **Leaving a mandatory board is in the optional band.** The alternative scores it 0, which would let a capture that rewinds the present leave every other mandatory board inside the capture band. **Recommended:** confirm.
7. **One promotion kind in the capture band:** the best kind by ordering value, the first among equals; the others in the optional band. The alternative puts every kind in the band, which lets one pawn fill the cap. **Recommended:** confirm.
8. **A promotion keeps its band whatever the exchange test says.** The alternative applies the test to promoting captures too. **Recommended:** confirm.
9. **Every victim is defended where no defence was read** (scopes ATTACKS ALONE and NONE): a capture there qualifies only by value. The alternative treats every victim as undefended. **Recommended:** confirm.
10. **A victim on a history board is never defended,** so a capture that branches always qualifies; a J6 twin is looked up at the head's coordinates. The alternative takes a branching capture as defended. **Recommended:** confirm.
11. **The candidate limit does not apply to evasions.** 6.2 says "up to four evasions from the full candidate set", which reads either as the full set or as §5.5's candidate set with its widening. Built: the full set. **Recommended:** confirm.
12. **No hint and no null window in quiescence.** A turn from the table would make Q depend on the table. The alternative replays the table's turn first at the q-root. **Recommended:** confirm.
13. **The table at the q-root only.** Inner q-nodes compute Q with fewer turns left and neither probe nor store. The alternative stores every q-node under its q. **Recommended:** confirm.
14. **Verdict entries at the q-root:** a mated verdict's entry cuts as a verdict; a stalemate's only as a deeper cut of depth 1. **Recommended:** confirm.
    A table kept across searches (the engine's, between `go` commands) makes a root's proven value one of "at least its depth": a q-root cut by a deeper entry puts V(s, 1) where Q(s) would be, and the claim depth of that cut is not carried up into the parent's report. So a comparison of a root's proven value with the reference at the root's own depth requires `table_cuts_deeper` to be 0, as NM15 (a) requires. The soundness review saw this in 13 of about 2,800 runs that kept their table, every cut claim true at its claim depth.
15. **The withheld store:** a q-root whose probe found an entry of its key of depth 1 or more stores no depth-0 result. The alternative changes the table's replacement rule so that a depth-0 EXACT store never replaces a deeper entry. **Recommended:** confirm.
16. **The tag holds the four quiescence options.** **Recommended:** confirm.
17. **The q-root evaluates even when its entry holds an evaluation,** since it needs the facts and the flag (§6.1 step 3 reads "from the TT entry if it has one"). The alternative stores the flag in the entry. **Recommended:** confirm; the evaluator's cache makes the second evaluation cheap.
18. **The depth bound:** `run` refuses a depth above kMaxPly - `quiescence_turns`. **Recommended:** confirm.
19. **`flag_covers_check`:** the flag spares a call to `in_check` only when relations were read and the rules are the defaults (spec §7.3; G1b.md ruling 11). **Recommended:** confirm.
20. **What the designated move costs** (rulings 5 and 6 together): On t0database, 24 of the 406 turn starts with a capture and a legal turn (5.9%) have no capture turn. Check 6 splits them: in 5 the exchange test refuses every capture, in 6 no capture is a legal move, and in 13 a capture is legal and no turn holds one. So the designated move costs at most 13 of 406 (3.2%), an upper bound. **Recommended:** accept for v1, measure again at G3 with arm NX1.
21. **Defences onto history boards are not read** by `defended_squares` (only input defences). Alternative: read every defence fact. **Recommended:** confirm (it is what makes ruling 10 hold).
22. **The defended set is built for one colour,** the mover's opponent. Alternative: both colours at once. **Recommended:** confirm.
23. **A promoting jump's J6 twin counts as the jump** for the best-kind test. Alternative: compare promotions whole, which puts every promoting twin in the optional band. **Recommended:** confirm.
24. **"One promotion kind" is counted per move,** so `b8` and `bxa8` each have one kind in the band. Alternative: one kind per pawn. **Recommended:** confirm.
25. **Leaving a mandatory board ranks 0** in the optional band (score -O). **Recommended:** confirm.
26. **The main scorer's constructor refuses the role Quiescence.** Alternative: accept it with an empty move list. **Recommended:** confirm.
27. **"Mandatory" in the scorer means "not optional",** as in the main scorer. **Recommended:** confirm.
28. **`Search::evaluate` returns a struct** (`StaticEvaluation`) at every call site. **Recommended:** confirm.
29. **The four options are `int`,** refused when negative, the turns above 8. Alternative: unsigned types. **Recommended:** confirm.
30. **`TableTag`'s new fields default to 0, 0, 0, true,** so a tag built by hand means "quiescence off". **Recommended:** confirm.
31. **The q-root's mated verdict is stored even over a deeper entry;** only depth-0 results are withheld. A verdict at depth 255 is never the shallower entry. Alternative: withhold every store when a deeper entry was found. **Recommended:** confirm.
32. **The unproven fallback at a q-root in check reuses the evaluation it already made** rather than evaluating again as `Search::node` does; so the counter `evaluations` counts one evaluation there, not two. **Recommended:** confirm.
33. **A q-node's capture cap is tested before `bound()`,** so a node that searched exactly `quiescence_captures` capture turns ends "capture cap" even when none was left. Neither is a skip; only the counter `q_capture_caps` reads the difference. Alternative: test `bound()` first. **Recommended:** confirm.
34. **`q_exchange_refusals` counts the non-promoting captures of each scorer built** whose exchange test fails (promoting captures keep their band, ruling 8). **Recommended:** confirm.
35. **`checks_asked` counts every call of `in_check`,** the q-nodes' included; `q_checks_asked` is their share and `checks_spared` the calls spared. **Recommended:** confirm.
36. **A q-node in check whose layout does not fit** goes to the detector, as a node does; one not in check takes the stand-pat as a skip (LOWER or NONE). **Recommended:** confirm.
37. **A stalemate's entry is told by its form** (EXACT at depth 255 with no turn, value 0 after re-basing is not a mated score). No search stores a non-verdict entry at depth 255, because the search stores depth kMaxPly only at its verdicts (`src/search.cpp`, the verdict stores of `Search::node` and the q-root's verdict store); the depth bound is not the reason. **Recommended:** confirm.
38. **In the tests the reference's tree is capped** (`QReference::limit`, 20,000 expansions and evaluations a comparison; memo and evaluations each held to 20,000 states), and a search whose claims passed the cap three times holds no more of them (counted as passed over). So (b) held 7,386 claims and passed over 20,525. Alternative: a larger cap in the default cases, at minutes of run time; the long cases go further. **Recommended:** accept for the default suite.
39. **Test 2's "quiet mate in one beside a capture line that mates later"** was built as two funnels (a capture that mates, and a quiet mate Q does not see), not as one position with both; the bound is held by every proven mate claim of the suite against the reference. **Recommended:** accept, or ask for the position (quiescence 4).
40. **Test 9's mate "at the deepest q-ply"** is held as the score's form at ply kMaxPly only. **Recommended:** accept.
41. **In a sanitiser build the sweeps of `tests/test_search_quiescence.cpp` take every 16th position, and every other build takes them all.** **Decided by a delegate** on 5 December 2026, for the owner to confirm or reverse. The 22 default cases took 4,840 s under address and undefined behaviour on the MacBook Air (Apple clang 15.0.0, `2c4b61d`, no report), where CI's job runs the suite on two kernel paths inside 60 minutes; the full sample on both paths was estimated at between 1 and 7 hours a push. Under CMake's `FRACTAL_SANITIZE` 9 cases take every 16th position of their long lists through one helper (between 6 of 82 and 8 of 97 positions: "The suite under the sanitisers"), print "N of M positions (a sanitiser build)", and keep every assertion that a kind of node was reached, four of them through a position added to the sample by its index; a build without the definition that thins fails. Every kind is reached at strides 10, 16 and 32. The four Release jobs run every position on every push. The full sample ran under address and undefined behaviour on this piece's tree (5,492 s wall, 4,689 s user, on the widest path, no report; on the merged code the second verifier ran it at `4dcaf1c`, 34 cases, 3,161 s wall, 2,940 s user, no report, every count the Release run's, and the session on the final tree, 34 cases, 2,575 s wall, 2,528 s user, no report, every count the Release run's) and runs under the desktop's undefined-behaviour traps on the scalar path at G1c's close. No existing case is thinned, no suite is left out of the job and its cap is unchanged; the two jobs' times on the push's run are in "At the merge", below. This amends the third delegate's "never thinned" for the sweeps of new suites only. The alternatives: (a) the full sample there, which fails at the timeout and stops the existing suites' scalar pass and the cross-check on every push; (b) the heavy cases as `long_` cases, which no CI job runs and no inventory holds; (c) hold the piece for the owner. **Recommended:** confirm, and rule on a hand-started job that runs the full sample under address and undefined behaviour.
    **Added to it: in a sanitiser build the determinism sweep keeps its six positions and takes every 6th of its node limits, and NE4 takes 4 of its 10 positions.** **Decided by a delegate** on 6 December 2026, for the owner to confirm or reverse. The follow-up first took both lists whole in every build, since at the stride each reached one position (the verifier's finding 7). Whole, the two cases cost 2,091 of the suite's 2,386 user seconds under address and undefined behaviour on the widest path and 4,165 of 4,770 on the scalar path (Apple clang 15.0.0, the MacBook Air), where Fractal's whole suite before this piece took about 1,350 and 2,480: the scalar-path job was projected at about 62 minutes against its cap of 60, and the stride does not reach them. Now 38 of 221 searches under node limits run on all six positions and NE4 compares 4 x 4 x the paths; each keeps its kinds (a proven root claim under a node limit; a q-node). Every other build takes every position and every limit, and so does a sanitiser build under `FRACTAL_FULL_SAMPLE=1`. Setting 2 of the delegate's three was taken by its pre-estimate (setting 1 put the scalar-path job at about 3,210 s, setting 2 at about 2,186 s). The alternatives: (a) both whole in every build, with the scalar-path job divided by suite; (b) the stride over their positions, one position each; (c) whole on the widest path and sampled on the scalar path, by a second switch that can only enlarge. **Recommended:** confirm.
42. **The engine clamps a go's depth to the search's greatest depth.** Built: `Search::max_depth()` (kMaxPly - `quiescence_turns`), the one place the number is computed; `Engine::go` clamps `depth` to it and deepens to it when no depth is given; the protocol keeps its syntax ranges (0 to kMaxPly for `go`, 1 to kMaxPly for `bench`), and `fractal-searchcheck` refuses a deeper `--depth`. The alternative refuses a `go depth N` above it with an error, which UCI-style front ends do not expect. **Recommended:** confirm.
43. **`fractal-searchcheck --expect CHECKSUM`.** Built: a differing checksum prints both numbers and exits 1, findings still decide the status too, a malformed value exits 2; held by `tools/tests/test_searchcheck_expect.py`, which runs the built tool and is skipped where none is built. The alternative is a `grep` in CI's workflow. **Recommended:** confirm, and have CI's lines pass `--expect` and run that unit test after the build.
44. **Quiescence is merged as the default search with what it costs in Fractal's own games written as a finding, and the cause is measured before the heuristics merge.** **Decided by a delegate** on 6 December 2026, for the owner to confirm or reverse. It is §6.2's search, at two turns. `fractal bench` took 5.05 user s for 120,000 nodes before and 6.33 for 117,377 after, 28% more a node. On every 50th t0database turn start at depth 2 and 1,000 nodes the search built 96,432 generators where it built 8,463, and the run took 23.5 s for 17.2 s. In self-play the slice took 24 to 42 times as long (1,977 to 2,731 s for 65 to 82 s), and game 38 at 20 nodes a turn took 3.0 s where it took 0.008 s. The cost follows no simple measure of width: seven of the thirteen slice games that end with 70 timelines or more took 3 to 15 s each, and game 300 spent about 117 s in two searches at fewer than 100 boards and at most 32 timelines. The slice's ends were 27 verdicts and 13 at the cap before and are 30 and 10 now, with no undecided end either time. The cause, as far as the profile of the eighth delegate's condition 17 shows it (`docs/MEASUREMENTS.md`, entry 22; "What quiescence costs in self-play", above): at the 33 positions profiled, 98.2% of 105,318,650 generator nodes were spent at q-nodes and 82.6% at q-nodes in check, where the same positions spent 1,913,921 without quiescence, and every one of the 974 generators its node budget stopped had yielded no turn. Why those generators yield no turn within their budget is not established. Nothing of the search, the budgets or the options was changed to make a run cheaper. The alternatives: (a) hold the merge until the budgets are sized, which holds the heuristics and sizes the budgets from trees without quiescence; (b) a smaller budget for a q-node's generator now, the sizing made without its measurements; (c) quiescence off by default until then, which is not §6.2's search. **Recommended:** confirm, and read the profile before ruling on the sizing of base ruling 9.

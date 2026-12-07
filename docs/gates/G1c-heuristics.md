# G1c: the heuristics

The fourth piece of step 8 of spec §14.2: killers and history (§5.3 [NT4]), and §6.1 steps 3, 4, 6 and 8 [NA3, NA4] (reverse futility, the null move, internal iterative reduction, late-move caps, late-move reductions, board-rank pruning), held honest by the rules of §6.3. It is built on quiescence ([G1c-quiescence.md](G1c-quiescence.md)), on `phase-1c-search` at `9083146`, in nine commits of one switch each after a first commit that lays their ground (the design's section 9), under the conditions of `docs/gates/G1b.md` ruling 11, of the fourth delegate's decision on the starting values, and of the delegate decision of 4 December that part c may be built and tested on the session's MacBook Air (Apple M4) rather than the desktop. Every figure below was measured on that machine under Apple clang 15.0.0 unless it says otherwise. The design is the session's, after the three reviews of "The design review"; five builders build it, one after another, each extending this report.

**Result.** To be written when the last switch is on.

## What was read

- **No other engine,** for this piece: no source, document or page of one was opened, by the session or by a builder (the fourth delegate's condition 1).
- **The starting values** of every number the spec does not give (reverse futility's depth and margin, the reductions, history's bound, a killer's size) are the session's own, decided by the fourth delegate: they were not taken from the ideas note of 1 December (`docs/gates/ideas-2026-12-01.md`), which no builder of this piece opened (its condition 2).
- **In this repository:** `docs/SPEC.md` §5.3, §5.5, §6, §6.1, §6.3, §6.4 and §12.1; `include/fractal/search.hpp`, `src/search.cpp` and `include/fractal/tt.hpp`; the driver's and quiescence's reports; `tests/search_reference.hpp` and `tests/test_search_quiescence.cpp`; the copied engine's public headers, read only.

## The design review

Three independent reviews read the design's second draft on 5 December 2026, each through one lens: **soundness** (can a heuristic make the search state a false claim), **the spec and the code** (does the draft say what the spec says, and can it be built on the code as it stands), and **integration and tests** (the delegate's conditions, the tests, and what sits around the search). No reviewer opened another engine or the ideas note. Their findings are folded into the final design; where the final text differs from the second draft, the reason is one of theirs. The two that mattered most:

- **Section 1's SHALLOWER RESULT** (soundness F1; the spec and the code F1). The second draft kept the proven bit of a result found at less depth than needed "when its value is a mate score", on the reading that a mate claim holds of the game at any depth. Both reviews showed it false with `quiescence_turns` of 4 or more (arm NX1's setting): Q leaves out the attacker's quiet turns, so a reduced tree can see a mate through capture, the only evasion, capture and no evasion three plies past its q-root, while the full-depth tree sees a quiet mate in one. A reduced child's EXACT mate, taken as proven, then makes its parent's EXACT or UPPER claim false at the parent's depth; the soundness review gave the same counterexample through an IIR node. With 3 turns or fewer it cannot happen. **What changed:** a shallower result keeps its proven bit only in the half that proves a win or a loss for its own mover (`proves_win` as LOWER, `proves_loss` as UPPER), which holds at every deeper depth; the distance halves of a mate claim are not proven; one function does the typing (`as_shallower`), used in exactly two places (the parent's take of a reduced child of less depth, and a node that reduced itself); NM15 (b) runs with quiescence 0, 2 and 4; and built position (h) holds the counterexample, failing if `as_shallower` is replaced by "proven if a mate score".
- **Section 3's QUIESCENCE** (soundness F2; the spec and the code F2; integration and tests F1). The second draft let killers and history rank quiet moves "where Q is not defined by them", but the quiescence scorer takes its band constants from the same number of quiet levels L and its optional band from the same quiet rank. C = n x L + 1 decides the order of capture turns with different numbers of captures, and Q is the first `quiescence_captures` of them in that order, with ties broken by the generator's queue, which reads every option's score: Q would have become a function of `history_max`, of history's contents and of the switches. A proven depth-0 entry stored under one history could then be false under another, and threads sharing a table keep different histories. **What changed:** under `ScoreRole::Quiescence` the layout keeps L = 1 and every quiet rank 0, whatever the switches and `history_max`; only the main scorer takes L = 2 x `history_max` + 3; and tests hold the quiescence scorer's scores equal with every switch on and off, and Q's values and proven claims at q-roots not in check equal with history full of noise and empty.

The rest, and what each changed (the final design's sections):

| Review | Finding | What changed |
| --- | --- | --- |
| Soundness | F3: a re-search after a reduction that the node limit cuts short (the obvious build is unsound) | §6 "CUT SHORT": where the result before it was a shallower one, nothing of the turn is taken and the node is cut short as by a first search cut short |
| Soundness | F4: the "restored" report could not be built as written | §6 "THE DEPTH A CHILD'S RESULT IS OF": one member, written as the callee's last act on every return, read by the parent at once |
| Soundness | F5: the argument that the mate guard keeps every proof was false | §1 "THE MATE GUARD": the guard keeps every claim true, not every proof; a lost proof is never a false one |
| Soundness | F6: a restored child whose worth lands inside the window | §6 "FULL": searched again with (-beta, -a), as PVS does |
| Soundness | F7: theorem (ii)'s wording against IIR | §1: "searched, to the depth its claim is of or to a proven win for the reply" |
| Soundness | F8: caps with the candidate limit off | §6: a turn that captures and also plays a quiet move on an optional board sums below every candidate and is left by the cap's stop, a skip |
| Soundness | F9: building the passed position | §4 "THE PASSED POSITION": `t5d::passed_multiverse`, `set_to_move`, `GameState(multiverse, rules)`, public functions only; a constructor that throws means no null move (counted); default rules only |
| Soundness | F10: the check status a verdict reads | §2: a verdict reuses an `in_check` status and asks `in_check` where the royal flag spared it |
| Soundness | F11: "the same proven claims" with killers and history has no meaning | §3: the same root value, EXACT and proven (NM15 (a)), and every proven claim true (NM15 (b)) |
| Soundness | F12: what the engine gets | §11: the report says what the engine's searches get |
| The spec and the code | F3: L when only one of history and killers is on | §3: L = 2 x `history_max` + 3 whenever either is on, the killer ranks reserved from the history commit, so that "killers off" later is the history commit's search |
| The spec and the code | F4: the decided numbers were constants | §8: every number a field of `SearchOptions` with a named default, range-checked, in the tag |
| The spec and the code | F5: the cap's pass-over cannot be read from `bound()` alone | §6: the node reads `layout.read(bound())` before each pull past the cap |
| The spec and the code | F6: the null move's piece condition read on boards of the present only | §4: any active board (rulebook R2), in the present or not |
| The spec and the code | F7: a jump counted as one board for rank pruning | §6: the number of sub-moves, a jump ranked on the board it leaves, a ruling with its alternative |
| The spec and the code | F8: a reduced child cut by the table before step 3, and a reduced child of depth 0 | §6: the child learns its check status before any table cut; the reduced depth is at least 1 |
| The spec and the code | F9: what is taken when the node limit cuts an LMR re-search | §6 "CUT SHORT" |
| The spec and the code | F10: the mate guard does not reach the children's reverse futility and null move | §1: no reverse futility and no null move where alpha or beta is a mate score; the text says which proofs may be lost |
| The spec and the code | F11: the order-independence test could not be built | §3's tests restated as NM15 (a) and (b) |
| The spec and the code | F12: which rules read d - 1 at an IIR node | §5: steps 1 to 4 read d; from step 6 on, d - 1 in every rule |
| The spec and the code | F13: counters and other gaps two builders would fill differently | §7: every counter, end and report field named |
| The spec and the code | F14: the bench's pin and the engine's other threads | §9's pins that move with a default; §3: `Search::clear_heuristics()` on every search of the engine at `new_game` |
| The spec and the code | F15, F16: the tag; a reduced child cut by a deep enough entry | §7: a nested struct by name; §6 "FULL" counts a deep enough entry's cut as full depth |
| Integration and tests | F2: where history lives and who clears it | §3 "LIFE": `clear()` resets history and killers before its "no table" return; the engine object's one edit |
| Integration and tests | F3: the pins that move with a default | §9 |
| Integration and tests | F4: the numbers were constants | §8 |
| Integration and tests | F5: the table dump could not be built; which claims are held at what depth | §10 "HOW": the hook sees every node; a result held at its result depth, each stored entry at its stored depth |
| Integration and tests | F6: at the reference's depths the defaults reach almost nothing | §10: the sweep sets the numbers far from their defaults and requires each device to fire |
| Integration and tests | F7: the built positions, one by one | §10 (a) to (j), each with its net and the node where its branch must fire |
| Integration and tests | F8: LMR's edges | §6: r = 0 is no reduction, the reduced depth is at least 1, one less at a PV node |
| Integration and tests | F9: L and the commit order | §3 and §9 |
| Integration and tests | F10: the null search must not go through the node's tally | §4 "THE NULL SEARCH IS NOT A TURN" |
| Integration and tests | F11: no counter, end or report field named | §7 |
| Integration and tests | F12: which cut-offs record killers | §3 "KILLERS": exactly where history is updated |
| Integration and tests | F13: the suite's cost, CI and the thread job | §10 "THE SUITE'S COST"; the thread jobs' `--skip-suite` |
| Integration and tests | F14: the fault list | §10 "FAULTS": at least 50, the list widened |
| Integration and tests | F15: the measurement could not tell a broken heuristic from a working one | §9: root-turn agreement, the mean absolute difference of exact root values, proven wins and losses both ways, each device's counters |
| Integration and tests | F16, F17: a tag digest; the report's sentences on condition 2 and the copy check | §7: no digest; §11 |

## The machinery

The first commit (the design's section 9, item 1) lays the ground every switch stands on, and turns nothing on: every switch of the piece is off, and the search is the quiescence piece's, node for node.

| File | What it holds |
| --- | --- |
| `include/fractal/search.hpp`, `src/search.cpp` | The eight switches and the 24 numbers of the design's section 8 as fields of `SearchOptions`, every switch off, `plain()` and `set_heuristics(bool)` setting them all; `kHeuristicRanges` and their range checks in `check_options()`; `as_shallower` and the take rule (`taken_result`), through which every take of a child's result now goes; the result's depth, written as each return's last act; the static evaluation and check status at a node of depth 1 or more (6.1 step 3), made only when a switch that is on, or a parent's request to restore, needs them; a reduced child's restore of its depth if in check, before any table cut; 22 counters, two `NodeEnd` values (`ReverseFutility`, `NullCut`) and eight `NodeReport` fields; the header comment's THE DEPTH A CLAIM IS OF and THE HEURISTICS |
| `include/fractal/tt.hpp` | `TableTag::HeuristicsTag`: every switch and number by name, a defaulted `==` |
| `tools/bench/fractal_searchcheck.cpp` | `--heuristics on|off` (off: `set_heuristics(false)`), printed with the settings and in the JSON |
| `tests/test_search_heuristics.cpp` | The new suite (below): 7 cases and 1 long one |
| `tests/sanitiser_sample.hpp` | The sanitiser sample's helper, moved out of the quiescence suite in a commit of its own before this one ("The sanitiser sample's helper") |
| `.github/workflows/ci.yml` | The search check's two full-driver lines gain `--heuristics off` and keep their checksums; a fourth line runs the defaults with its own `--expect`; both thread-sanitiser lines gain `--skip-suite test_search_heuristics.cpp`, and the split check `--neither test_search_heuristics.cpp` |
| `CMakeLists.txt` | The new suite, and the comments on it and on the sample |

**As built:**

- **The options.** Every number is an `int` (`rfp_margin` a `Value`, which is one) with the design's default; `late_move_cap` is a `std::array<int, 4>`. `check_options()` holds each to its row of `kHeuristicRanges`, the design's ranges, whether its switch is on or off, and throws `std::invalid_argument` naming it. No range was widened or narrowed: the largest product a later rule forms (a cap times the PV factor, 10^9; (`rank_base` + d) times 64 sub-moves; `rfp_margin` times a depth of 255, about 8.2 x 10^6; history's h x b, at most 2^28) fits an `int`.
- **The tag.** `Search::tag()` copies every switch and number into `TableTag::heuristics`. A table bound under one set refuses a search under any other.
- **Section 1.** `as_shallower(r)`: `proves_win(r)` as (v, LOWER, proven); `proves_loss(r)` as (v, UPPER, proven); anything else not proven with its bound kept, and a mate score among those replaced by the clamp of its sign with bound NONE (the header's rule that an unproven score is never a mate). `taken_result(r, result_depth, needed)`: r when `result_depth >= needed`, else `as_shallower(r)`. `Search::take` takes the child's result through it, given the depth the callee left and the depth the node searched the child for; every caller (the replayed hint, each generated turn and its PVS re-search, the witness, and the q-node's children) reads the depth at once after its call. With every switch off no child's result is of less depth than needed: the rule takes every result as it is.
- **The result's depth.** `node()` and `qnode()` each end every return in one lambda, which calls the hook and then, as its last act, writes `result_depth_` from the report's `result_depth`: the depth asked; the restored depth at a child that restored; the entry's depth at a table cut (a q-root's at a table cut: its claim depth, as the quiescence piece defined it). The report's `searched_depth` is the same, but one less at a node that reduces itself (from the IIR commit on).
- **Section 2.** `NodeAsk` carries what a parent asks beyond depth and window: the unreduced depth to restore if in check, and whether a null move reached the node. After the probe, a node asked to restore evaluates and asks its check status before any table cut; in check, it is a node of the unreduced depth from there on (`lmr_restored`). After the table, a node evaluates (`inner_evaluations`, `NodeReport::evaluated`) when `inner_evaluation_wanted` holds: not the root, not a PV node, no mate score in its window, and reverse futility (depth up to `rfp_depth`) or the null move (from `null_min_depth`, not at a null move's child) on. Its check status is asked only through `check_status()`, when a rule reads it, by the quiescence piece's rule (the mover's royal flag where `flag_covers_check` holds, else `in_check`), counted in `inner_checks_asked` (and `checks_asked`, which counts every call of `in_check`) or `inner_checks_spared`. A verdict reuses a status `in_check` gave and asks `in_check` where the flag spared it; the unproven fallback and the root's value when cut short reuse the evaluation; the node's entry carries it. With every switch off and no reduction, nothing here runs: no node of depth 1 or more evaluates, and the quiescence piece's counters are unchanged.
- **The counters and reports.** `SearchCounters` gains, after the quiescence piece's: `rfp_cuts`; `null_tries`, `null_cuts`, `null_refused`, `mate_threats`; `iir_nodes`; `lmr_reductions`, `lmr_reductions_deep`, `lmr_researches`, `lmr_restored`; `caps_reached`, `cap_skips`, `caps_withheld_by_guard`; `rank_skips`, `rank_withheld`; `quiet_cutoffs`, `quiet_cutoffs_over_killer_size`; `killer_hits`; `first_turn_cutoffs`; `inner_evaluations`, `inner_checks_asked`, `inner_checks_spared`, each in `named_counters`. `first_turn_cutoffs` counts in every search from this commit (a cut-off by a main node's first turn searched, the replayed hint's included), so that the share can be measured with killers and history off; the rest count only where their device runs. `NodeReport` gains `searched_depth`, `result_depth`, `iir`, `asked_reduced`, `restored`, `null_child`, `mate_threat` and `evaluated`; what the node stored was already `NodeReport::stored` (depth, bound, proven, value, static evaluation).

**What did not move.** `fractal-searchcheck` on CI's parameters prints 10077710911993804378 with `--driver plain`, 1885327506247645378 with `--quiescence 0 --heuristics off` and 15845254965699778106 with `--heuristics off` and with the defaults, "findings: 0" each, the numbers before this commit. The bench's signature is 15630643317106850130 and the self-play short run's slice checksum 15889321310518509463, as pinned; the quiescence suite's pins pass unchanged.

### The suite

`tests/test_search_heuristics.cpp`. It starts no thread: `std::thread`, `std::async` and `std::jthread` occur neither in it nor in `tests/search_reference.hpp` or `tests/sanitiser_sample.hpp`, and it builds no engine. Built so that the later commits add devices, configurations and positions without rewriting it:

- **`check_h_nodes`**, every node report of a search held to the proof rules (as `check_nodes` and the quiescence suite's `check_q_nodes`); to the heuristics' depth rules (a q-node searched and returns at depth 0, or its entry's at a table cut; a node of the main search at the depth asked, one less searched at a node that reduced itself, more at a child that restored, which must have been asked and be in check; a table cut at its entry's depth, never shallower than the node); to the two new ends (no store, an unproven LOWER bound, no mate score, no turn searched, never at a q-node, the root or a PV node); to step 3 (evaluated only where a switch that is on, or a request to restore, reads it, never at the root; a check status only where evaluated, and `t5d::in_check`'s); to what it stored (the depth it searched, a verdict's kMaxPly apart; the static evaluation exactly when it evaluated at step 3, and the evaluation); and every proven claim to the reference with Q at its horizon: the returned result at its `result_depth`, and every proven entry it stored, re-based at its ply as a probe re-bases it, at the stored depth. A claim's reference is capped at 5,000 expansions; after three claims of one search are too big the rest are counted as passed over. `HTally` counts what was held by kind (claims, stored claims, step-3 evaluations, each new end, reductions asked and restored, null children, mate threats, and the nodes of the main search cut off by the first turn they searched, which the sweep holds equal to the summed counter `first_turn_cutoffs`).
- **The sweep's configurations** are rows of `sweep_configs()`: a name, the quiescence turns, the candidate limit, whether it runs only in the long case, a function that sets the options, the devices that must fire (each a name and a counter, summed over the positions, required above 0) and the least number of claims held. This commit's rows have every switch off; each later commit adds its device's rows (on alone and all on, with the numbers far from their defaults: the design's section 10). The positions are `h_positions()`: `positions()` and the mate in one beside optional boards; later commits append theirs at the end.

| Case | What it holds |
| --- | --- |
| `heuristics_options_every_switch_off_and_every_number_its_default_and_range` | Every switch off by default (this commit's defaults, a table later commits update) and in `plain()`; `set_heuristics` sets each; every number's default and range written out from the design's section 8, the header's table equal to it, each end accepted and each value past it refused (48 and 48), a negative margin among them |
| `heuristics_the_tag_holds_every_switch_and_every_number_by_name` | Each of the 32 switches, numbers and cap elements changed alone: accepted alone, changing only the heuristics' part of the tag, a tag of its own, and refused by a table bound under the defaults; each of the 32 fields of `HeuristicsTag` changed alone refuses the bind |
| `heuristics_as_shallower_and_the_take_rule_over_every_kind_of_result` | 184 results (23 values: ordinary, the clamps and inside them, 0, mate scores of both signs at plies 0, 1, 2, 3, 7, 254, 255; four bounds; proven or not), each against the design's words restated, never an unproven mate, never proven with no bound, never proven from unproven, the same typed twice; the take rule at result depths 0 to 4 for needs 0 to 4, and at kMaxPly; hand-written cases (an EXACT mate kept as its win half, the distance halves cleared, a stalemate's 0 unproven) |
| `heuristics_every_switch_off_is_the_quiescence_pieces_search_node_for_node` | Below |
| `heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores` | The sweep at depth 1, quiescence 2 with the limit on and quiescence 0 with it off: 166 searches, 18,533 + 27,663 nodes, 25,101 claims and 3,671 stored claims held, none false |
| `long_heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores_to_depth_two` | The same at depths 1 and 2 (2 where the full-width tree stays within 4,000 nodes), with quiescence 4 too, every position |
| `heuristics_a_table_cut_from_a_deeper_entry_is_of_the_entrys_depth` | One Search, its table kept, searches "Very Small"'s start and the mate in one to depth 3 and then to depth 2, under quiescence 0 and 2: every node of the second search held by `check_h_nodes`, and at least one node of the main search cut by an entry deeper than itself, which reports the entry's depth as searched and as its result's (4 searches, 317 nodes, 3 such cuts, 312 claims) |
| `heuristics_a_cleared_search_is_a_new_one_counter_for_counter_with_and_without_a_table` | On four positions, under the defaults and under every switch on, with a table of 4,096 entries and with none: a Search that ran the four positions and one more search and was cleared gives the outcome, every counter and the table's contents hash of a new Search, and the same again when cleared once more (16 comparisons) |

**Every switch off, node for node.** On each of `positions()`' 82, at depth 2 (1 where the full-width tree to depth 2 passes 4,000 nodes), test net 1, the defaults with a cache of 256 and a table of 4,096, with every switch off under quiescence 2 and under 0, the case takes a digest of the outcome (result, turn, line, where the turn came from, depth, the flags, every iteration's report) and of every counter of the quiescence piece's search by name and value (`named_counters` up to `q_stores_withheld`, its last), and requires the heuristics' counters after it to be 0 but `first_turn_cutoffs`, which it holds equal, search by search, to the nodes of the main search whose reports show a cut-off by the first turn searched (the searches run through the node hook, which observes and changes nothing). The 164 digests are recorded in the case. **They were shown equal to the quiescence piece's search** before they were recorded: the same digest function, compiled into the suite of a checkout of `9083146` built here, printed the same 164 numbers, position by position (`cmp` of the two lists: identical). A switch off must leave the search as it was, so these never move.

## The sanitiser sample's helper

The commit before the machinery ("tests: the sanitiser sample's helper in a header of its own") moves the sample's helper out of `tests/test_search_quiescence.cpp`, where the quiescence piece wrote it, into `tests/sanitiser_sample.hpp`, so that both search suites thin their sweeps through one helper (the sixth delegate's conditions 1 to 7, the seventh's 8 and 15): `kSanitiserBuild`, the full-sample switch read once from `FRACTAL_FULL_SAMPLE` under `FRACTAL_SANITIZED`, the three strides, `every_position()`, `sample_indices()`, `floor_of()`, `sampled_by()` and both `sampled()` overloads. What a header needs was added (each function inline, in `fractal_search_test`); nothing it does changed.

- **The helper's own case stays one case,** `quiescence_the_sanitiser_sample_by_index_stride_and_extras`, by its name, so CI's kernel-paths step still runs it. Its source scan now reads the header and every suite that sweeps through it (this commit: the quiescence suite; the machinery's adds `tests/test_search_heuristics.cpp`): the block's markers once each, in the header; the case's markers once each; the environment read exactly once, in the header block's `#if`; and the lines that name the definition, `kSanitiserBuild` or `every_position()` counted where they may be (15 in the header's block, 8 in the case, 0 elsewhere in each suite, 23 in all, the number it printed before). Its printed lines are unchanged.
- **The quiescence suite printed what it printed.** The 34 cases that `fractal-tests quiescence_` runs (the suite's 33 and the threads case its prefix matches) were run on `9083146` and on the commit, in Release and under address and undefined behaviour (RelWithDebInfo, the widest path): every line equal, but the threads case's q-node counts, which depend on which thread got there first. The inventory's count for the suite did not move.

## History

To be written by its commit.

## Killers

To be written by its commit.

## Reverse futility

To be written by its commit.

## Internal iterative reduction

To be written by its commit.

## Late-move caps

To be written by its commit.

## Late-move reductions

To be written by its commit.

## Board-rank pruning

To be written by its commit.

## The null move

To be written by its commit.

## The suite under the sanitisers

The suite follows the sixth delegate's conditions 1 to 12 and the seventh's 8 and 15 from its first commit (condition 11 asks for this section; it grows with the suite):

- **One helper.** Its sweeps over lists of positions go through `sampled()` of `tests/sanitiser_sample.hpp`, the quiescence suite's helper (its own commit, above), at the stride of 16, not raised. Every other build takes every position. The suite names neither the definition `FRACTAL_SANITIZED`, nor `getenv`, `kSanitiserBuild` or `every_position()`: the helper's case reads its source and allows it 0 such lines.
- **What is thinned.** In the machinery's commit two cases sweep a list: "every switch off, node for node" (6 of `positions()`' 82 in a sanitiser build) and the honesty sweep (6 of `h_positions()`' 83). Each element is one or two searches a configuration, not a sweep of its own, so the short-list rule does not apply. The other five cases run whole. Every assertion that a kind was reached holds in every build; the claims' floor is the Release figure (2,000 a configuration) where everything is taken and 200 in the sample, which held 340 and 310.
- **The thread jobs** leave the suite out (it starts no thread; ruling 37's rule): both lines gain `--skip-suite test_search_heuristics.cpp`, the split check `--neither test_search_heuristics.cpp`.

**Its cost, the machinery's commit** (address and undefined behaviour, RelWithDebInfo, Apple clang 15, the MacBook Air; each case alone under `/usr/bin/time -l`; load averages near 20 throughout, the machine shared, so the seconds are for scale only and the instructions retired are the figure to compare):

| Case | Widest path: user s | x 10^9 instructions | `FRACTAL_SIMD=scalar`: user s | x 10^9 instructions |
| --- | ---: | ---: | ---: | ---: |
| options | 0.08 | 2.7 | 0.14 | 1.6 |
| the tag | 2.23 | 22.1 | 3.77 | 22.2 |
| as_shallower and the take rule | 0.00 | 0.2 | 0.01 | 0.3 |
| every switch off, node for node (6 of 82) | 0.72 | 14.2 | 2.57 | 23.7 |
| the honesty sweep (6 of 83) | 4.40 | 44.5 | 12.08 | 114.2 |
| a cleared Search | 1.73 | 22.0 | 10.01 | 90.9 |
| a table cut from a deeper entry | 0.70 | 12.6 | 2.40 | 33.2 |
| **The suite** | **9.86** | **118.3** | **30.98** | **286.1** |

Against the guide of the common brief (about 75 user seconds on the widest path and 150 on the scalar path, about 1,900 and 3,500 x 10^9 instructions), the machinery's suite takes about a sixteenth on the widest path and a twelfth on the scalar one, in instructions (the last case was measured apart, at load averages above 70). The later commits add their devices' configurations and built positions to it.

## Faults planted

Each fault was planted alone in the builders' worktree, the suite built (Release unless marked A: address and undefined behaviour, RelWithDebInfo), the named cases run, and every file restored byte for byte (a SHA-256 of every source before and after, compared). The design's section 10 asks for at least 50 over the piece; most of its list belongs to the devices' commits. These are the helper's and the machinery's.

**The helper's** (the quiescence piece's second and third verifications' faults on the helper and its scan, `docs/gates/G1c-quiescence.md`, planted again after the move, and three on the scan's new reach), every one caught:

| Fault | What was planted | Caught by |
| --- | --- | --- |
| S01 | A kind's assertion (a mated q-node, NM15 (a)) compiled out of a sanitiser build | `quiescence_the_sanitiser_sample_by_index_stride_and_extras` |
| S02 (A) | NM15 (a)'s extra index 95 dropped | `quiescence_nm15_limit_and_evasion_cap_off_the_root_equals_the_reference` (its mated q-node, under address and undefined behaviour) |
| S03 | The full-sample switch read in a build without the definition | the helper's case |
| S04 | The stride applied from the second element | the helper's case |
| S05 | `sample_indices` off by one at the list's end | the helper's case |
| S06 | The Lazy SMP case's searches with quiescence off on every thread | `threads_quiescence_q_nodes_on_gos_of_two_and_four_threads` |
| S07 | `floor_of` reversed | the helper's case |
| S08 | An extra index past the list's end accepted when every position is taken | the helper's case |
| S09 | The determinism sweep's node limits thinned outside a sanitiser build, round the helper | `quiescence_determinism_and_a_sweep_of_node_limits` |
| S10 | One of the determinism sweep's six positions dropped | `quiescence_determinism_and_a_sweep_of_node_limits` |
| M04 | `FRACTAL_FULL_SAMPLE` read in a Release build inside the block, a 0 thinning | the helper's case |
| M22 | A kind's assertion guarded by `kSanitiserBuild` outside the helper's block | the helper's case |
| M23 | The long lists' stride raised to 32 | the helper's case |
| X08 | The scan's end-of-case marker never met (the allowed region to the file's end), alone | the helper's case |
| X08m | The same, with M22 | the helper's case |
| X08r | The heading after the case renamed (no scan code touched), with M22 | the helper's case |
| H01 | The heuristics suite guards an assertion by `kSanitiserBuild` | the helper's case |
| H02 | The heuristics suite reads `every_position()` itself | the helper's case |
| H03 | The helper block's begin marker written again in the heuristics suite | the helper's case |

The helper's first run in the machinery's commit failed on its own: the heuristics suite's heading "The options and the tag" begins as the quiescence suite's end-of-case marker does, so the scan met two case ends. The scan now counts the case's markers in the quiescence suite only, where the case is.

**The machinery's:**

| Fault | What was planted | Caught by |
| --- | --- | --- |
| C01 | `as_shallower`: proven whenever the value is a mate score (the second draft's rule) | `heuristics_as_shallower_and_the_take_rule_over_every_kind_of_result` |
| C02 | `as_shallower`: the win half keeps its bound (an EXACT mate stays EXACT) | the same |
| C03 | `as_shallower`: the loss half dropped | the same |
| C04 | `as_shallower`: a stalemate's EXACT 0 kept proven | the same |
| C05 | `as_shallower`: an unproven mate score not cleared to the clamp | the same |
| C06 | The take rule with > for >= | the same |
| C08 | The tag: a number left out (`null_divisor`) | `heuristics_the_tag_holds_every_switch_and_every_number_by_name` |
| C09 | The tag: a switch left out (`iir`) | the same |
| C10 | The tag: `late_move_cap[3]` left out | the same |
| C11 | A range check missing (a negative `rfp_margin` accepted) | `heuristics_options_every_switch_off_and_every_number_its_default_and_range` |
| C12 | A range widened (`null_min_pieces` to 65) | the same |
| C13 | `set_heuristics` leaves `iir` as it was | the same |
| C15 | Every node of depth 1 or more evaluates at step 3 | `heuristics_every_switch_off_is_the_quiescence_pieces_search_node_for_node` |
| C16 | Step 3 wanted for reverse futility with its switch off | the same |
| C17 | A verdict's call of `in_check` not counted | the same |
| C18 | `first_turn_cutoffs` counted at every cut-off | the same |
| C21 | A table cut reports the node's depth as its result's | `heuristics_a_table_cut_from_a_deeper_entry_is_of_the_entrys_depth` (added for it: the sweep at depth 1 met no cut from a deeper entry) |
| C24 | A table cut reports the node's depth as the depth it searched at | the same |

**Missed, and why** (no case of this commit can see them; each is named for the commit whose case will):

- **C07, the take rule bypassed** (`take` uses the child's result as it is) and **C20, a restored node reporting the reduced depth**: with every switch off no child's result is of less depth than needed and no child is asked to restore, so the search is the same with or without them. Built positions (e) to (i) of the design's section 10, with the IIR and LMR commits, must fail on them.
- **C14, `plain()` leaving the heuristics as they are**: every switch is off by default, so `plain()` is the same search. The options case checks `plain()` switch by switch and fails on it from the first commit that turns a default on.
- **C19, a node's entry carrying no static evaluation**: no node evaluates at step 3 with every switch off. `check_h_nodes` requires the evaluation in exactly the entries of nodes that evaluated, and fails on it from the reverse-futility commit's sweep.
- **C22, the q-node leaving `result_depth_` as it was**: equivalent, not only in this commit. Every user of a q-node's result needs depth 0, and the member never holds less than 0, so a stale value is never less than what is needed. The q-node writes it all the same, so that the rule "the callee's last act on every return" has no exception.

## Checks

Each commit is checked in the builders' worktree, a detached checkout of `phase-1c-search` (Apple clang 15.0.0, Release, `-DFRACTAL_WERROR=ON`, the MacBook Air). `oracles/harness.py verify` and `gate --tier commit` cannot run in a worktree (the oracles' builds exist only in the main tree); the session runs them there. `python3.12 S/shadow_check.py` (clang's `-Wshadow-all`, syntax only, over every source a commit adds or changes) printed "shadow warnings: 0" after each commit.

**On `9083146`, untouched** (7 December 2026), what "nothing changed" looks like: `t5d-tests` "inventory: 29 suites as recorded (t5d-tests.tsv)"; Fractal's suites "total 444 0 0", "inventory: 23 suites as recorded (fractal-tests.tsv)"; "provenance: 221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "223 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 131 tests", "OK"; the search check 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0`) and 15845254965699778106 (the default), "findings: 0" each; `check_bench` "the signature is 15630643317106850130, as pinned"; `check_selfplay --short` "the short run's slice checksum is 15889321310518509463, as pinned".

**The helper's commit** (`tests: the sanitiser sample's helper in a header of its own`): the same lines, but `copy_check` "224 files of this repository" (the header), "0 match(es) to settle, 3 waived". Fractal's suites "total 444 0 0", the inventory as recorded (the quiescence suite's 33 cases).

**The machinery's commit:**

- `t5d-tests`: "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 451 0 0 (451 selected)", the inventory recorded on purpose by its own command (`--write-inventory`) for the new suite: "24 suites, 451 passed, 0 skipped", the new suite's 7 cases its one new row. The two thread inventories, recorded by CI's two lines with `--write-inventory`: "24 suites, 145 passed, 306 skipped" and "24 suites, 214 passed, 237 skipped", the new suite's row "0 7" in each. The split check as CI words it: "24 suites and 451 cases of fractal-tests.tsv, each in exactly one half or named as left out (451 cases held)", the suites left out of both now four.
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings" (no search source added); the tools' tests "Ran 131 tests", "OK".
- The long case, `--long`'s one of the suite: passed, 459 searches, 290.8 user seconds, 240 MB at most, load averages near 20.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults: every switch is off), "findings: 0" each. The workflow file parses as YAML (`ruby -ryaml`).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned". The slice itself (`--record`) was not recorded again: no default moved.

## Pins

No pin moved in the machinery's commit, or in the helper's: see "The machinery", "What did not move".

## Rulings needed

To be written as the switches go on; each ruling with what was built, the alternative and a recommendation.

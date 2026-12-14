# G1c: the heuristics

The fourth piece of step 8 of spec §14.2: killers and history (§5.3 [NT4]), and §6.1 steps 3, 4, 6 and 8 [NA3, NA4] (reverse futility, the null move, internal iterative reduction, late-move caps, late-move reductions, board-rank pruning), held honest by the rules of §6.3. It is built on quiescence ([G1c-quiescence.md](G1c-quiescence.md)), on `phase-1c-search` at `9083146`, in eight commits of one switch each after a first commit that lays their ground (the design's section 9), every switch committed OFF by default, and a tenth commit, of the session's arranging, that turns all eight on together and records the pins once (the ninth delegate's decision of 8 December 2026; "Delegate decisions"), under the conditions of `docs/gates/G1b.md` ruling 11, of the fourth delegate's decision on the starting values, and of the delegate decision of 4 December that part c may be built and tested on the session's MacBook Air (Apple M4) rather than the desktop. Every figure below was measured on that machine under Apple clang 15.0.0 unless it says otherwise. The design is the session's, after the three reviews of "The design review"; five builders build it, one after another, each extending this report.

**Result.** As the builders leave it (the tenth commit, which turns the eight on and records the pins, is the session's): the eight devices are built, each behind its own switch of `SearchOptions`, every switch off by default, every number a range-checked field in the table's tag; with every switch off the search is the quiescence piece's, node for node, and no pin moved in any commit (the bench's signature 15630643317106850130, the search check's four lines and the self-play short run, "as pinned" at every commit). With all eight on, the search check finds nothing at CI's parameters and at 10,000 nodes, every proven claim of every node of the suite's searches is true of the reference at the depth it is of (`check_h_nodes`, over each device alone, all eight together, the numbers far from their defaults and at them), and the fault table over the piece, planted again on the final tree, holds 285 faults: 274 caught by a case that is not a pin, 10 missed and argued (five equivalent, three that change no search the suite makes, two caught by chain digests alone: ruling 20), and one whose code is gone (the first review's simulated reduction, superseded by the reductions themselves). Two reviews were closed in the closing's two commits before it ("The reviews"). The suite is past the common brief's guide under the sanitisers ("The suite under the sanitisers", ruling 15), and the session divides CI's scalar-path job before the merge.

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

**What it is** (§5.3 [NT4]): "one table per thread, indexed by colour, piece kind, destination square and whether the move leaves its board. When a quiet turn cuts off, each of its sub-moves gains depth², and each sub-move of the quiet turns tried before it loses as much. Gravity keeps values bounded: new = old + b − old × |b| / H." The second commit of the piece (the design's section 9, item 2) builds it behind its switch, `SearchOptions::history`, **off by default**, with the engine object's one edit. Every device of the piece is committed with its switch off; one last commit turns all eight on together and records the pins once (the ninth delegate's decision of 8 December 2026, "Delegate decisions" and ruling 1). This section corrects the one the history work first had, which was written for history on by default (see "With history on by default: figures, not pins", below).

**As built** (the design's section 3; `include/fractal/search.hpp`, "KILLERS AND HISTORY"):

- **The table.** `HistoryTable`: 3,072 `int16_t` cells, [2 colours][12 piece kinds][64 squares][2], one a `Search` and so one a thread (`Search::history_`). `HistoryTable::index(mover, m)` reads the mover's colour, `Move::piece`'s kind (the piece as it stood: a promoting pawn is a pawn), `Move::to_square` and `Move::jump()`; nothing else of the move. `HistoryTable::updated(h, delta, history_max)` is h + delta − h × |delta| / history_max in `int32_t`, with C++'s division, which truncates toward zero.
- **The update.** At a node of the main search where a turn the generator yielded reaches beta and is QUIET (none of its sub-moves captures or promotes, read from its moves), `Search::quiet_cutoff` takes b = min(d × d, history_max), d the depth the node searches at, and updates each sub-move of the cutting turn by +b, then each sub-move of every quiet turn searched at the node before it, in the order searched, by −b. The node keeps those earlier quiet turns (only with history on), the replayed hint among them when it is quiet. A cut by the replayed hint, a table cut, the detector's witness and every q-node update nothing. Where a sub-move of the cutting turn is also a sub-move of an earlier quiet turn, its cell takes the bonus first and the malus after (the design does not say which comes first; the alternative is the other order).
- **The quiet rank.** `QuietOrder` (L, history_max and the table) is given to the main scorer (roles Root and Below; a q-node in check uses it too) by `Search::quiet_order()`. With history or killers on, L = 2 × history_max + 3 (`quiet_levels`); a quiet move ranks history_max + h, h its cell's value for the turn start's mover (the killer ranks, 2 × history_max + 1 and + 2, are reserved for the next commit; nothing takes them in this one). With both off L = 1 and every rank 0, the quiescence piece's scorer. The quiescence scorer has no order at all: its constructor takes none, its layout keeps L = 1 (`kQuietLevels`) and its `quiet_rank` is 0 under `ScoreRole::Quiescence` whatever it is given. The scorer refuses an order whose L is neither 1 nor 2 × history_max + 3, or that reads history within one level (a rank past L − 1 would leave its band and a sum would no longer read back).
- **Life.** `Search::clear()` empties history before its "no table" return, then the table; `Search::clear_heuristics()` empties history alone. History is kept across runs and iterations of one `Search`, as the table is.
- **The engine object's one edit** (`src/engine.cpp`, `Engine::new_game`): every search of the engine is given `clear_heuristics()` beside its evaluator's clear, after the first search's `clear()` empties the shared table. Nothing else of the engine object or the protocol changed (`include/fractal/engine.hpp`'s comment on `new_game`, "the next search is a fresh engine's", stays true and was not edited).
- **Reports and counters.** `NodeReport::quiet_cut` (the cutting turn, when history was updated) and `quiet_before` (the turns lowered); `quiet_cutoffs` and `quiet_cutoffs_over_killer_size` count where history is updated.
- **Threads** (from the code): `Search::history_` is a member of each `Search`; the engine builds one `Search` a thread (`Engine::build`), each with its own `HistoryTable`, evaluator, scratch and counters, and shares only the transposition table (`table_`, a `shared_ptr` given to every `Search`). No history cell is read or written by another thread: nothing of this commit is shared.
- **What the engine gets:** `Engine::search_options()` starts from `SearchOptions{}`, so history is OFF for 5DUCI's searches, every Lazy SMP thread, the bench and self-play until the piece's last commit. The cases that hold history at the engine's level set it through the existing test seam `EngineSeams::search_options` (the threads case directly, the self-play case through the tool's `Seams::engine`); no setter, 5DUCI option or flag of `fractal` or `fractal-selfplay` was added.
- **`fractal-searchcheck --switches NAMES`** (the one flag the amendment allows): sets the named switches of the heuristics on (a comma-separated list of `SearchOptions`' field names: `history`, `killers`, `reverse_futility`, `null_move`, `iir`, `late_move_caps`, `lmr`, `rank_pruning`), after `--heuristics` and `--driver plain`, every other switch left as they left it; an unknown, repeated or empty name is refused (exit 2). The settings' line names the switches it set ("heuristics the search's own, on by --switches history: history on, ..."), and the JSON a `"switches"` list. `--heuristics on` and `off` keep their meaning, and CI's lines in `.github/workflows/ci.yml` are as `f05be36` left them. Its tests are two new cases of `tools/tests/test_searchcheck_expect.py` (the switches set, after `--heuristics off` and after `--driver plain`, the line without the flag; six malformed lists refused).

**The layout's limit.** With L = 32,771 the bands hold sums exactly up to 4,095 playable boards (`BandLayout::make(4095, 32771)` fits, 4,096 does not); with L = 1 it was 131,019. A position beyond the limit builds no scorer that fits: its node counts `layouts_unfit` and goes to the detector, the budget rule's path for an unfit layout (the quiescence and base suites hold that path). No position of 4,096 playable boards was built to search: the limit is held at the layout, which is where the search reads it. The widest position the spec names has 66 playable boards.

**The tests** (`tests/test_search_heuristics.cpp`, 8 new default cases and 1 long one; `tests/test_threads.cpp` and `tests/test_selfplay.cpp`, 1 new case each; the design's section 10). Every case that holds history sets its switch itself (in `SearchOptions`, or through `EngineSeams::search_options` at the engine's level): none rests on a default.

| Case | What it holds |
| --- | --- |
| `heuristics_history_arithmetic_every_value_and_every_bonus_within_its_bound` | The update at every h in −H .. H and every bonus and malus: for H = 1, 2, 3, 4, 5, 7, 8, 16, 31, 100, 255 and 1,000 every b in 1 .. H, and at the default 16,384 every b = min(d², 16,384) for d = 1 .. 255 (128 values): 12,697,368 results, each the rule's (written out again in 64 bits, the quotient truncated toward zero), within −H .. H, never below h after a bonus nor above it after a malus; 13 hand-worked results (truncation toward zero on both signs among them) |
| `heuristics_history_index_the_colour_the_kind_as_it_stood_the_destination_square_and_the_jump` | Every one of the 3,072 cells reached once, at ((colour × 12 + kind) × 64 + square) × 2 + jump; 24,576 variants that differ only in what the index does not read (the source square, a promotion's kind with its flag, a captured piece, the branching flag, the timelines and half-turns beyond whether the move leaves its board, the piece's own colour and unmoved flag), each at the same cell; a promoting pawn at the pawn's cell; a move with no destination square has no cell |
| `heuristics_the_layouts_limit_with_killers_or_history_on` | L = 32,771 at the default bound, 5 at 1, 1 with both off; the largest number of playable boards a layout holds, by `BandLayout::make` and by the formula worked again, for five values of L (131,019 at L = 1, 4,095 at L = 32,771); the scorer refuses an order whose L is neither 1 nor 2 × H + 3, and one that reads history within one level |
| `heuristics_quiet_ranks_every_option_in_its_band_sums_read_back_and_turns_in_order` | On the sweep's 83 positions (6 in a sanitiser build), history full of noise at H = 16,384 and 1, the main scorer as the root's and below it: every option of every playable board in its band (a capture or promotion C + key, a quiet move 1 + rank or −O + rank, its rank H + h); the generator's first 64 turns each the sum of its sub-moves' scores, read back exactly, in non-increasing order |
| `heuristics_history_updated_where_a_generated_quiet_turn_cuts_off_and_nowhere_else` | One `Search` with history on alone, quiescence 2, depth 3, over seven positions in turn (H = 16,384 and 1, a table and none): its table held at every node to a model the hook keeps from the reports by the rule (b from the depth the node searched at); no q-node updates it; neither the bonus nor the malus touches a turn that captures or promotes; a quiet replayed hint is the first turn lowered; history kept across the runs, emptied by `clear()` with a table and without; with history off nothing is written |
| `heuristics_nm15_a_history_on_and_off_the_root_equals_the_reference` | NM15 (a): the candidate limit and the evasion cap off, every other switch off, history off, on, and on in one `Search` whose history earlier searches filled; the root's value the reference's, EXACT and proven, at depth 2, on eleven positions (4 in a sanitiser build); every node's claim held; every q-root not in check that the fresh search and the full-history one both reached with one window returned the same result |
| `heuristics_history_every_node_held_at_depth_two` | NM15 (b) at depth 2, where history acts: history on alone with the limit on and quiescence 2, and with the limit off, quiescence 0 and H = 1; every node held by `check_h_nodes` |
| `heuristics_history_alone_is_the_history_commits_search_node_for_node` | The chain digest (below) |
| `long_heuristics_nm15_a_history_on_and_off_on_every_position` | NM15 (a) as above on all 83 positions |
| `threads_a_new_game_clears_every_threads_history_and_killers` | Below |
| `selfplay_game_alone_equals_game_in_run_with_history_and_killers_on` | Below |

The honesty sweep's long case gains two rows: history on alone with quiescence 2, and with quiescence 0, the limit off and H = 1, each required to reach a quiet cut-off. The options case holds history's default OFF (with every other switch's), and the tag case reads it back from the tag.

**Each switch off reproduces the piece before it, node for node; the chain digest.** `heuristics_every_switch_off_is_the_quiescence_pieces_search_node_for_node` passes unchanged: with every switch off the 164 digests are the quiescence piece's. `heuristics_history_alone_is_the_history_commits_search_node_for_node` is this commit's chain digest: the digest of the outcome and of every counter by name of the search with history set on (and every other switch off), on each of `positions()`' 82 under quiescence 2 and 0 (6 in a sanitiser build), recorded from this commit. The next commit's search with killers off must reproduce it, and each later commit's chain digest has its device and every earlier one on.

**Determinism.** `heuristics_a_cleared_search_is_a_new_one_counter_for_counter_with_and_without_a_table` runs with every switch off, with history set on alone, and with every switch on: a `Search` that ran other searches and was cleared gives the outcome, every counter and the table's contents hash of a new one, with a table and without (24 comparisons).

**A game does not depend on the game before it, with history on.** `selfplay_game_alone_equals_game_in_run_with_history_and_killers_on` is the self-play case of the amendment's item B.4 (the fifth delegate's condition 7, met through the seams until the last commit): through the tool's `Seams` (`engine.search_options` setting history and killers on; killers are reserved ranks in this commit), games 7, 23 and 39 of Very Small at 400 nodes are played each alone in a new engine, in two orders through one engine's `new_game`, and game 7 again after them: all 7 records equal to the game alone. It is not vacuous: 2 of the 3 games' records differ from the same game with every switch off (at 40 nodes none did, so the case plays 400). A game is compared by its record and by every search's end record (result, depth, line and every counter, through the tool's end-record seam), since a history carried into the next game can leave the turns chosen as they were and change the searches (fault K07s, below); the searches made 11 quiet cut-offs in the three games alone, and none with every switch off. The suite's own `selfplay_game_alone_equals_game_in_run` and `selfplay_game_streams_independent` pass as before, by the defaults (every switch off).

**The engine's new game, on every thread.** `threads_a_new_game_clears_every_threads_history_and_killers` (the case the design asks for with the engine's edit) sets history and killers on for every thread's `Search` through `EngineSeams::search_options`, and makes a helper's search deterministic: with 2 threads and a go of depth 4 under a movetime the fake clock never reaches, the clock holds the main thread, at its first read after the helper was started, until the helper's search has ended, so the helper searches alone. After gos on Very Small and on Focused - Just Pawns and a new game, a go on Focused - Just Pawns gives the records (every info and end record and both threads' counts) a new engine's first go gives. It shows helpers searching with history on: the helper searched 929 nodes in the first go, and 694 after the new game, as a new engine's helper did. With the engine's edit taken out (fault K17) the helper keeps its history and searches 707 nodes where a new engine's helper searches 694, and the case fails.

**Faults planted for history** (each alone in the builders' worktree on the committed form, every switch off by default, Release, the named cases run, every file restored byte for byte, its SHA-256 compared), every one caught by a case that is not a pin:

| Fault | What was planted | Caught by |
| --- | --- | --- |
| K01 | The malus given to captures (every turn searched before the cut-off lowered) | `heuristics_history_updated_where_a_generated_quiet_turn_cuts_off_and_nowhere_else` |
| K02 | Gravity's sign (h + delta + h × \|delta\| / H) | `heuristics_history_arithmetic_every_value_and_every_bonus_within_its_bound` |
| K03 | History updated in quiescence (a quiet evasion that cuts off), reported | the history model case |
| K04 | The same, not reported | the history model case |
| K05 | Indexed by the promoted kind | `heuristics_history_index_the_colour_the_kind_as_it_stood_the_destination_square_and_the_jump` |
| K06 | Indexed by the source square | the index case |
| K07 | `clear()` leaving history | `heuristics_a_cleared_search_is_a_new_one_counter_for_counter_with_and_without_a_table` |
| K07s | `clear()` leaving history and the new game's `clear_heuristics()` taken out, run against the self-play case alone (one thread: the first search's `clear()` is what clears it there) | `selfplay_game_alone_equals_game_in_run_with_history_and_killers_on` (4 of 7 games' traces equal to the game alone). First planted, the case compared records only and MISSED it: the turns chosen stayed the same while the searches' counters did not; the case now compares every search's end record too |
| K08 | `clear()` clearing history only behind the table test | the cleared-search case (its searches without a table) |
| K09 | The quiescence scorer taking the new L | `quiescence_scorer_the_three_shapes` |
| K10 | The quiescence scorer taking a quiet rank (given the order, the role test dropped) | `heuristics_nm15_a_history_on_and_off_the_root_equals_the_reference` |
| K11 | b from the depth, not its square | the history model case |
| K12 | History updated by the replayed hint's cut-off | the history model case |
| K13 | History updated with its switch off | `heuristics_every_switch_off_is_the_quiescence_pieces_search_node_for_node` |
| K14 | A quiet rank of h alone (history_max not added) | `heuristics_quiet_ranks_every_option_in_its_band_sums_read_back_and_turns_in_order` |
| K15 | History read under the opponent's colour | the bands case |
| K16 | A quiet replayed hint not lowered before a quiet cut-off | the history model case |
| K17 | The engine's new game clearing the first search's history only | `threads_a_new_game_clears_every_threads_history_and_killers` (the helper searched 707 nodes after the new game, a new engine's helper 694) |
| K18 | L left at 1 with history on | NM15 (a)'s history case (the scorer refuses an order that reads history within one level, so every search with history on fails) |
| K19 | **The default left on** (`history = true`) | `heuristics_options_every_switch_off_and_every_number_its_default_and_range` |
| K21 | `history_max` left out of the tag | `heuristics_the_tag_holds_every_switch_and_every_number_by_name` |
| K22 | `--switches killers` setting history | `tools/tests/test_searchcheck_expect.py`, `test_switches_set_the_named_switches_on` |
| K23 | `--switches` applied before `--heuristics off` (which then turns them off again) | the same |
| K24 | A name repeated in `--switches` accepted | `test_switches_with_a_name_that_is_no_switch_refused` |

Builder 2's K01 to K21 were planted again on this form (every switch off by default), but K20: **`plain()` leaving history on** (the machinery's C14) cannot be seen while every default is off, since `plain()` is then the same search with or without `set_heuristics(false)`; it is left for the last commit, which turns the defaults on (with the earlier fault "history's default left off", whose form is now K19's opposite).

**The search check with history on.** `fractal-searchcheck --switches history` on CI's parameters (`--records <t0db> --depth 2 --nodes 1000 --stride 50 --net test:1`) printed "findings: 0", checksum **974511772856051999** (a figure, not a pin: the number the default line printed when history was on by default, so the flag sets the same search); at 10,000 nodes (the same records, depth and stride) "findings: 0", checksum **13870111675222487268** (467 positions, 2,768,708 nodes, 185.7 s at load averages near 7; Apple clang 15.0.0, Release).

**Figures for scale** (the design's section 9 and the amendment's item B.7; nothing was tuned from them). The bench's 24 positions, the bootstrap net, the search's defaults (a table of 2^18 entries, quiescence 2) with every switch off but, in one arm, history; one thread; Apple clang 15.0.0, Release, the MacBook Air, load averages near 7 to 18 (seconds for scale only). Each position is searched three times an arm: to depth 4 and to depth 6, each capped at 200,000 nodes (the design's 10^7 was not affordable for two arms here; a search the cap stopped is "not complete"), and to the bench's depth under its 5,000 nodes. The four counts are the search's own counters (`generators_built`, `generators_stopped_by_nodes`, `detector_calls`, `detector_stopped_by_nodes`), summed over the three searches of every position. (The program is the builder's, outside the tree; the node counts are the ones builder 2 measured with history on by default, node for node.)

| | History on | History off |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 14 | 14 |
| Nodes to depth 4, the 14 complete in both | 73,621 | 71,726 |
| Thread CPU seconds for them | 2.03 | 1.92 |
| Positions complete at depth 6 (of 24) | 12 | 12 |
| Nodes to depth 6, the 12 complete in both | 596,858 | 614,520 |
| Thread CPU seconds for them | 35.98 | 32.90 |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 80 | 81 |
| First-turn cut-off share at depth 4 (main nodes cut off by their first turn searched / main nodes cut off), every position | 29,394 / 34,990 = 0.840 | 31,628 / 38,032 = 0.832 |
| Quiet cut-offs that updated history at depth 4 (of them, with more than 4 sub-moves) | 11,314 (0) | - |
| Same root turn at depth 4, of the 14 complete in both | 14 | |
| Mean absolute difference of exact root values at depth 4 (13 roots) | 0.0 | |
| Proven wins or losses at depth 4 | 1 (the same position) | 1 |
| `generators_built` | 1,041,944 | 1,107,220 |
| `generators_stopped_by_nodes` | **366** | 260 |
| `detector_calls` | 293 | 206 |
| `detector_stopped_by_nodes` | 13 | 19 |

**For the owner: with history on, generators stopped by their node budget rise** (260 to 366 summed over the 24 positions), and the detector calls with them (206 to 293); detector calls stopped by their budget fall (19 to 13). The rise is almost all one position, Misc - Timeline Battleground (110 to 206 stopped generators, each followed by a detector call, none of which its node budget stopped), whose searches to depth 4 and 6 both arms leave at the 200,000-node cap, so the two arms there are trees of one size, not one tree; Misc - Timeline Formations (0 to 10), Standard - Two Timelines from t0database game 344 (20 to 26), Misc - Timeline Strategos (1 to 6) and Standard - Turn Zero (0 to 1) rise too, and Very Small - Open (40 to 33, its stopped detector calls 16 to 13) and Misc - Timeline Tactician (5 to 0, 3 to 0) fall. Nothing was tuned and no default was decided by it.

At depth 4 history changes little here: on the six set-up starts of 8 x 8 boards the root's tree is decided by the bootstrap net's equal values (0 at each root), and on the tiny set-ups it moves the node count by a few percent either way (Focused - Just Pawns 694 for 748, Misc - Timeline Strategos 35,875 for 30,890); at depth 6 Focused - Just Pawns and Brawns take about half the nodes (19,872 for 37,256; 10,822 for 23,232) and Standard - Turn Zero 21% more (142,577 for 117,347).

**With history on by default: figures, not pins.** Before the ninth delegate's decision the history work was built with history on by default, and its pins were recorded in the worktree and not committed. What history alone then gave stands here as figures, none of them a pin: the bench's signature **3054941862574728927** (`check_bench.py --record`, the same on the NEON and the scalar paths; no CI target printed it); the search check's default line on CI's parameters **974511772856051999** ("findings: 0"); and the self-play slice **6440511451888719879**, "nm16: 40 of 1000 games: 29 verdicts, 10 at the cap, 1 undecided, 0 faults: NOT MET" (`check_selfplay.py --record`, 4,320 s wall and 2,859 s user at load averages from 15 to 250, the machine shared), which `--record` refused, writing neither pin. The undecided end is game 600 (set-up Small, 333 nodes a turn). Played alone (`fractal-selfplay --games 600..600`, 95 s) it ends after 34 engine turns at T 35, 287 boards and 71 timelines: its last root's generator yielded no turn, its detector was asked five times (the first call and its four retries, each with the budgets doubled) and each call was stopped by its budget, and the recheck under 102,400,000 nodes "stopped too, by its budget". (The tool's "roots asked 2 again 1" counts the game's root searches that asked the detector, not the calls: table 3 of the run gives "call-1 1" and "never 1", so the last root's retries ran out. The first version of this section said the root "asked its detector twice"; that was wrong.) Under the quiescence piece's defaults the slice ended 30 verdicts and 10 at the cap. The session then found that the quiescence engine, taken along the history engine's 34 turns of game 600, also finds no turn at the last position, so that end belongs to the position; and that the branch's own default search has an undecided end outside its slice (game 46). The delegate's decision and its comparison are for the session to write at the merge ("Delegate decisions").

## The first review closed

The first rolling review read the machinery's commit (`f05be36`) through the lens of the proof typing's soundness. It found no false claim the code can make, and five findings on how strongly the tests hold a later device that is typed wrongly (F1 to F5). Amendment 1's item B.8 asks for them to be closed in one commit before killers, so that every later device is held by them from its first commit. This commit closes them; it changes no search (the two new report fields are reports only), and no pin moved.

- **F1: the default honesty sweep could not see any device** (it ran at depth 1, where the root is the main search's one node and every device of sections 4 to 6 skips the root; a simulated mistyped reduction passed it). **Built:** each row of `sweep_configs()` names the depth the default case searches it to. The every-switch-off rows stay at depth 1 over the sweep's 83 positions; each device's rows, and a new row with **every switch on and every number far from its default** (`all_on_far`: history_max 1, killer_moves 1, rfp_depth kMaxPly with margin 0, null_min_depth 1 with null_base 0, iir_min_depth 2, the reductions' numbers at their least, every cap 1, rank_after and rank_base 0), run in the DEFAULT case at depths 1 and 2 over `deep_positions()`, eleven positions small enough at depth 2 (4 of 11 in a sanitiser build, the short-list rule). Each row has a floor on the claims of the main search's nodes (q < 0), counted apart from the q-nodes', printed beside the root's. History's two rows moved from the long case into the default one; `heuristics_history_every_node_held_at_depth_two`, which searched the same two configurations on the same eleven positions to the same depths, is now the sweep's own rows and was removed (the same searches, held by the same checks and more). The long case runs every row at depth 2 over every position. A new default case, `heuristics_every_switch_on_every_node_held_at_depth_three`, searches every switch on, with the numbers far from their defaults and at their defaults (the design's "the defaults are run as well, at depth 3"), to depth 3 on six positions (3 in a sanitiser build), every node held and the main search's claims from ply 2 held to the reference: at depth 3 a PV node below the root has a window with no mate score, which no search to depth 2 has, so step 3's rules are held where they bite (R13b below). "Small, seed 505, turn 3" is left out of it: its claims cost the reference about 16 s a search, the other positions under 3 s each.
- **F2: "three too big, then skip the rest" dropped claims of the main search.** **Built:** the shortcut now applies to q-node claims only; a claim of the main search is always tried, each bounded by the reference's cap of 5,000 expansions. `HTally` counts `q_too_big` apart. The first run with it: the every-switch-off row with quiescence 2 at depth 1 held 118 claims of the main search (the roots' results and entries), with 20,631 of its q-nodes' claims passed over.
- **F3: nothing checked the typing itself.** **Built:** `NodeReport::shallower_taken`, the number of children whose results the take rule typed by `as_shallower` (a result taken whose depth was less than the depth the node searched it for), counted in `Search::take` beside the rule (`Search::Tally::shallower`) and written to the report on every return of `node()` and `qnode()`. `check_h_nodes` finds each node's children in the post-order of the reports (the reports at ply + 1 since the last report at its ply or above, the null move's child apart), takes consecutive reports of one position as one turn searched again (the last taken; the first when the re-search was cut short; none when the node was cut short in that turn), and requires the turns so taken to equal the turns the node searched and the results of less depth than `searched_depth − 1` to equal `shallower_taken`. A q-node never types one. An IIR node's returned result must be `as_shallower` of what it stored, re-based at its ply, and proven only as a win or a loss.
- **F4: the step-3 check was too loose.** **Built:** a node that evaluated at step 3 and was not asked to restore must be no PV node, have no mate score in its window, and have reverse futility on with its depth at most `rfp_depth`, or the null move on with its depth at least `null_min_depth` and not a null move's child.
- **F5: a restore to the wrong depth passed.** **Built:** `NodeReport::restore_depth`, the depth the parent asked the node to restore if in check (−1 when not asked); `asked_reduced` must equal "restore_depth > depth", a q-node is never asked, and a restored node's result must be of exactly that depth.

**The review's faults, planted again** (each alone on this commit's tree, Release, every default case of the suite run, every file restored byte for byte and its SHA-256 compared):

| Fault | What was planted | What failed |
| --- | --- | --- |
| SIMW | The review's simulated device, behind no switch: every turn after the first at a node of depth 2 or more searched at depth − 2, with no re-search, its result taken as of depth − 1 (whole) | **`heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores`, the DEFAULT honesty case** (false claims at the roots of its depth-2 rows: 38 false results and 33 false stored entries over the suite), with the table-cut case, history's model, NM15 (a) and the two digests |
| SIMWh | The same behind the history switch, as a real device would be | **The default honesty case** (history's rows at depth 2: the root's exact 885 against the reference's −438, and the count of F3: "0 results typed as shallower, its children's reports show 6"), with history's model, NM15 (a) and history's chain digest; the every-switch-off digest passed, as it must |
| SIMC | The same reduction typed by the take rule (sound) | No claim false anywhere (0 false results, 0 false stored entries); only the digests and the counts of what fired, which a reduction behind no switch changes |
| R06 (the machinery's C07) | `take()` ignores `taken_result` | MISSED: equivalent (no child's result is of less depth than needed); see below |
| R13b | Step 3 evaluates at PV nodes and with beta a mate score | **`heuristics_every_switch_on_every_node_held_at_depth_three`** ("evaluated at step 3 at a PV node", "with a mate score in its window"). A search to depth 2 cannot show it: every PV node below its root has −infinity for alpha, which the mate guard reads as a mate score; the case was added for it |
| R14b (the machinery's C19) | A node's entry without its step-3 evaluation | **The default honesty case** (the every-switch-on row: "a stored static evaluation where the node made none, or none where it did"); the machinery could not see it, since no node evaluated with every switch off |
| R15 | `result_depth_` set to kMaxPly on every return of `node()` | MISSED: equivalent; see below |
| R17 (the machinery's C20) | A restored node keeps the reduced result depth | MISSED: unreachable (no node is asked to restore); see below |
| R18 | `r_depth` not updated after PVS's re-search | MISSED: equivalent (both searches of full depth); see below |
| T01 | The count of typed results not kept | MISSED: equivalent; see below |
| T02 | Every result taken counted as typed | `heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores` ("a q-node typed a child's result as shallower"), the table-cut case, NM15 (a) |
| T03 | The restore depth not reported | MISSED: unreachable; see below |

**What waits for a later commit.** R06 (the take rule bypassed; the machinery's C07), R15 (the result's depth left at kMaxPly), R17 (a restored node keeping the reduced depth; the machinery's C20), R18 (the PVS re-search's depth not taken), T01 (the typed count not kept) and T03 (the restore depth not reported) change nothing until some child's result is of less depth than its parent needs or some child is asked to restore, and no device of the piece does either before **late-move reductions (commit 7 of the design's section 9)**: an IIR node's result is of the depth asked (typed by the node itself), reverse futility and the null move return unproven cuts at the depth asked. They were planted again with a sound simulated reduction (SIMR: behind the history switch, every later turn at a node of depth 3 or more searched at depth − 2 and asked to restore depth − 1 if in check, typed by the take rule), which shows the checks above catch each once such a child exists: with SIMR alone the suite holds every claim (0 false) and fails only on what SIMR's searches leave out (no replayed hint is lowered in history's model, no PV node below the root has a finite window at depth 3: SIMR searches its reduced turns with the full window); with **R15** or **T01** beside it, the depth-three case fails on F3's count at the roots ("0 results typed as shallower, its children's reports show 5"); with **R17**, on F5 ("a restored node whose result is of 1, not the 2 asked"); with **T03**, on F5's other half ("asked to restore, and the depth asked, disagree"). With **R06** beside it nothing fails beyond SIMR's own: its reduced results are taken at the root, whose claims the depth-three case does not hold (the reference's tree there is depth 3), and the take rule's typing is held only by the reference. So the LMR commit's rows must hold claims at the nodes where reductions are taken, the root among them, at a depth where they fire (its built positions (g) and (h) do: the design's section 10). The builder of commit 7 plants R06, R15, R17, R18, T01 and T03 again on the real reductions and names the case that fails each; R18 is reached there only if the reduction's re-search goes through PVS's lines (`r = second; r_depth = second_depth;`), else it is equivalent (both searches of full depth).

## Killers

**What it is** (§5.3 [NT4]): killer moves, "the last two quiet turns that caused a beta cut-off at this ply", a quiet move's rank above history's. The third commit of the piece (the design's section 9, item 3) builds them behind `SearchOptions::killers`, **off by default** until the piece's last commit turns all eight devices on together (the ninth delegate's decision). Builder 2 had written the killers' code and tests and not compiled them (`S/h4/b2/full/`, `killers-tests.cpp`); they were read against the design's section 3 and used, with the changes below.

**As built** (the design's section 3; `include/fractal/search.hpp`, "KILLERS AND HISTORY"):

- **The slots.** `KillerSlots`: per ply, `first` (the most recent) and `second`, each a `Killer` of up to `kMaxKillerMoves` (8) sub-moves held by value (`t5d::Move`) and a count. `record(turn, keep)` keeps the turn's first `keep` sub-moves in the turn's order (`killer_moves`, 4 by default, 1 to 8); a killer equal to the first (the same sub-moves held, in order) changes nothing, else the first becomes the second; an empty turn records nothing. `rank_of(m)`: 2 when `m` equals (Move's ==) a held sub-move of the first, 1 of the second, else 0.
- **Where they are recorded:** exactly where history is updated (`Search::quiet_cutoff`): a quiet turn the generator yielded reached beta at a node of the main search; never by the replayed hint, a table cut, the detector's witness or a q-node. `quiet_cutoff` now runs when history or killers is on: history's update only with history on, the record only with killers on, at the node's ply.
- **The quiet rank.** The main scorer's `QuietOrder` carries the node's ply's slots (with killers on) and a pointer to the node's report's `killer_hits`; a quiet move of the turn start's mover on a mandatory or optional board ranks 2 × history_max + 2 when it is a sub-move of the first killer, 2 × history_max + 1 of the second, else history_max + h (h 0 with history off), with L = 2 × history_max + 3 whenever either switch is on (so "killers off" is the history commit's search, node for node: the chain digest below). The scorer refuses an order that reads killers within one level. A q-node in check orders its evasions under the main scorer, so by its ply's killers too, and records none. The quiescence scorer reads neither.
- **Life.** `run()` clears every ply's killers at its start (they are of one search's tree, a ruling of the design's; history is kept); `clear()` and `clear_heuristics()` clear them with history (the engine's new game on every thread: the one edit's comment names both).
- **Reports and counters.** `NodeReport::killer_hits`, the options the node's scorer ranked as killer sub-moves, summed into `SearchCounters::killer_hits` on every return; `quiet_cut` is set where history is updated or a killer recorded.
- **What threads share and what each keeps** (from the code): each `Search` owns its `HistoryTable` (`history_`) and its `std::vector<KillerSlots>` of kMaxPly + 1 plies (`killers_`); the engine builds one `Search` a thread (`Engine::build`) and gives every one the same `shared_ptr` to the transposition table, which is all they share. Nothing of this piece is shared: no thread reads or writes another's history or killers, and the order a helper searches in is its own. `threads_a_new_game_clears_every_threads_history_and_killers`, with history and killers set on through the engine's seam, shows helpers searching with them on: the helper, searching alone at depth 4, searched 929 nodes in its first go and 684 after the new game, as a new engine's helper did (694 before killers were built).
- **What the engine gets:** killers are off for 5DUCI, every Lazy SMP thread, the bench and self-play until the last commit.

**Changes to builder 2's unapplied version:** its default flips (killers and history on) were not made; the sweep's rows were written in the review commit's form (each with its depth and a floor on the main search's claims), and the depth-two case's killer arms became the default sweep's rows; the by-hand case reads Standard's start, since Small's has fewer than the ten quiet moves it takes; a chain-digest case was added; the bands case's check of the killer count was left out (how many times a scorer ranks an option is the generator's business; the model case holds the count against the reports).

**The tests** (the design's section 10; `tests/test_search_heuristics.cpp`: 3 new default cases, 3 widened, 2 new rows of the default sweep and 1 of the long one). Every case sets the killers' switch itself.

| Case | What it holds |
| --- | --- |
| `heuristics_killers_the_last_two_distinct_quiet_turns_each_its_first_killer_moves_sub_moves` | `KillerSlots` by hand on Standard's 20 quiet first moves: recorded; the same turn again changes nothing; a new one moves the first to the second; a turn of five sub-moves keeps its first four in its order, and one with the same four and another fifth is the same killer; `keep` 1 and 8; a sub-move held by both ranks as the first's; an empty turn records nothing; `clear()` |
| `heuristics_killers_recorded_where_history_is_updated_at_their_ply_and_cleared_at_each_run` | One `Search` with killers on (history on and off; `killer_moves` 4, 1 and 8), quiescence 2, depth 3, over seven positions in turn (3 in a sanitiser build): its killers held to a model the hook keeps from the reports by the rule, at every node its own ply's (the only ones a node may change) and every ply's at each run's end (a generated quiet turn's cut-off at a node of the main search, recorded at its ply; emptied at each run's start); no q-node records one; a node whose scorer ranked a killer sub-move holds a quiet move equal to one of its own ply's killers; `SearchCounters::killer_hits` the reports' sum; `clear()` empties every ply's; a `Search` that ran other searches, not cleared, history off and no table, gives a new one's search (cleared at run); with killers off none is recorded or ranked. It recorded 106 to 110 killers a configuration and ranked 359 to 395 options as killer sub-moves (2,262 over the case's last part). `killer_moves` 1, 4 and 8 gave the same counts: every quiet turn that cut off in these positions has one sub-move (one playable board a side); the by-hand case holds what `keep` does with more |
| `heuristics_history_and_killers_are_the_killers_commits_search_node_for_node` | The chain digest: history and killers set on, every other switch off, on `positions()`' 82 under quiescence 2 and 0 (6 in a sanitiser build), recorded from this commit (twice, the same 164 numbers); 683 killer sub-moves ranked. `heuristics_history_alone_is_the_history_commits_search_node_for_node` reproduces history's digests with killers off, and `heuristics_every_switch_off_is_the_quiescence_pieces_search_node_for_node` the quiescence piece's with every switch off |
| `heuristics_quiet_ranks_every_option_in_its_band_sums_read_back_and_turns_in_order` (widened) | Six arms a position (history, history and killers, killers alone; the root's role and below), killers made from the position's own quiet moves: every option in its band, a killer sub-move at 2 × H + 2 or + 1, every sum read back, the turns in order: 16,908 options, 2,208 of them killer sub-moves, 455 distinct quiet ranks, the four kinds of rank (2H + 2, 2H + 1, H and, at H = 1, 4) each met |
| `heuristics_nm15_a_history_on_and_off_the_root_equals_the_reference` (widened) | NM15 (a) with killers and history both off, each on alone, both on, and both on in a `Search` whose history earlier searches filled: 85 roots equal to the reference, EXACT and proven (4 passed over), 226 killer sub-moves ranked, 493 q-roots not in check equal with history full and empty |
| The honesty sweep's default case (widened) | Two rows at depth 2 over the eleven positions: killers on alone with `killer_moves` 1 (75 killer sub-moves ranked) and history with killers at `killer_moves` 8 and H = 1 (quiescence 0, the limit off); each must make a quiet cut-off and rank a killer sub-move, with its floors on claims. The every-switch-on row now has killers working in it. The long case gains history with killers at the defaults under quiescence 4 |
| `selfplay_game_alone_equals_game_in_run_with_history_and_killers_on`, `threads_a_new_game_clears_every_threads_history_and_killers` | Unchanged; with killers built they hold them too (the selfplay case's records and end records equal, 2 of 3 games' records differing from every switch off; the threads case's helper 929 and 684 nodes) |

**A game does not depend on the game before it with history and killers on** (the amendment's item B.4): the self-play case passes on this commit with both on through the tool's seams. Killers cannot carry from one game to the next whatever the engine does (every `run()` empties them); history can, and the case catches it (fault K07s of the History section).

**Faults planted for killers** (each alone, Release, every default case of the suite run and the threads case for KL17, every file restored byte for byte), every one caught by a case that is not a pin:

| Fault | What was planted | Caught by |
| --- | --- | --- |
| KL01 | Killers not cleared at `run()` | `heuristics_killers_recorded_where_history_is_updated_at_their_ply_and_cleared_at_each_run` |
| KL02a | A killer read from another ply: the parent's (ply − 1, the opponent's) | the killers' model case, the honesty sweep (its killer rows never rank a killer sub-move), NM15 (a), the chain digest |
| KL02b | A killer read from another ply: two below (ply + 2, the same side's) | the same four |
| KL02c | A killer recorded at another ply (ply + 1) | the same four |
| KL03 | A killer recorded at a q-node (a quiet evasion that cuts off) | the killers' model case ("the search's killers ... are not the model's"), the chain digest |
| KL04 | A killer recorded by the replayed hint's cut-off | the same two |
| KL05 | A killer recorded from a table cut (the entry's whole turn unpacked) | the killers' model case |
| KL06 | The killers' switch left out of the tag | `heuristics_the_tag_holds_every_switch_and_every_number_by_name` |
| KL07 | `killer_moves` left out of the tag | the tag case |
| KL08 | **The default left on** (`killers = true`) | `heuristics_options_every_switch_off_and_every_number_its_default_and_range` (and the tag case, which reads the defaults back) |
| KL09 | The first and second killers' ranks swapped | the bands case, the chain digest |
| KL10 | A new killer equal to the first moves it to the second | the by-hand case, the chain digest |
| KL11 | `killer_moves` ignored (every sub-move held) | the by-hand case |
| KL12b | The switch not read (killers recorded and ranked with it off, history on) | `heuristics_history_alone_is_the_history_commits_search_node_for_node` |
| KL13 | `quiet_cutoff` run only with history on (no killer recorded with history off) | the honesty sweep (killers alone never fired), the killers' model case |
| KL14 | The reports' killer sub-moves not summed into the counter | the killers' model case, the honesty sweep, NM15 (a), the chain digest |
| KL15 | `clear()` (and the new game) leaving the killers | the killers' model case ("clear() left a killer") |
| KL16 | The quiescence scorer reading the killers and history (the role test dropped, the order given) | the honesty sweep (false claims at q-nodes: "lower 904 against 732"), the depth-three case, NM15 (a), both chain digests |
| KL17 | The engine's new game leaving every helper's killers and history | `threads_a_new_game_clears_every_threads_history_and_killers` (the helper searched 640 nodes after the new game, a new engine's 684) |

One fault was argued equivalent rather than caught: **KL12, killers ranked with their switch off** (history on): with the switch off nothing records a killer, and every `run()` empties them, so the slots it reads are empty and the search is the same; KL12b, the switch not read at all, is the fault that matters, and it is caught. The design's list for killers (not cleared at run; from another ply; at a q-node; from a table cut; a switch or a number left out of the tag; the default left on) is KL01 to KL08. KL05 and KL11 were first written so that they matched two places or did not build, and were planted again as above.

**For the tenth commit** (faults only a tree with the defaults on can show; not planted here): the history commit's K20 and the machinery's C14, `plain()` leaving history (or any switch) on, and the same for killers; history's default left off and the killers' default left off (the inverses of K19 and KL08); and the threads, self-play and determinism cases run by the defaults instead of the seams (the ninth delegate's condition 12).

**The search check with history and killers on.** `fractal-searchcheck --switches history,killers` on CI's parameters printed "findings: 0", checksum **12445899661269530605**; at 10,000 nodes "findings: 0", checksum **799350130823785506** (467 positions, 2,764,652 nodes, 392.2 s at load averages 10 to 26; Apple clang 15.0.0, Release). Figures, not pins.

**Figures for scale** (the design's section 9, the amendment's item B.7: killers on against off, WITH HISTORY ON in both arms, every other switch off; the same method, positions and program as history's; nothing tuned; load averages 10 to 46, the machine shared):

| | History and killers | History alone |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 14 | 14 |
| Nodes to depth 4, the 14 complete in both | 77,117 | 73,621 |
| Positions complete at depth 6 (of 24) | 12 | 12 |
| Nodes to depth 6, the 12 complete in both | 539,125 | 596,858 |
| Thread CPU seconds to depth 6 for them | 49.31 | 58.05 |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 80 | 80 |
| **First-turn cut-off share at depth 4**, every position | **27,504 / 32,543 = 0.845** | **29,394 / 34,990 = 0.840** |
| Quiet cut-offs at depth 4 (with more than `killer_moves` = 4 sub-moves) | 9,985 (0) | 11,314 (0) |
| Killer sub-moves ranked at depth 4 | 29,934 | - |
| Same root turn at depth 4, of the 14 complete in both | 13 | |
| Mean absolute difference of exact root values at depth 4 (13 roots) | 0.0 | |
| Proven wins or losses at depth 4 | 1 (the same position) | 1 |
| `generators_built` | 1,015,431 | 1,041,944 |
| `generators_stopped_by_nodes` | **444** | 366 |
| `detector_calls` | 355 | 293 |
| `detector_stopped_by_nodes` | **15** | 13 |

(With every switch off, the history section's table gives the first-turn share at 31,628 / 38,032 = 0.832.) No cutting quiet turn had more than four sub-moves: the bench's positions with more than one playable board a side are the large ones the 200,000-node cap stops.

**For the owner: with killers on (history on in both arms), generators stopped by their node budget rise** (366 to 444) and so do detector calls (293 to 355) and detector calls stopped by their budget (13 to 15). The rise is three positions whose searches to depth 6 both arms leave at the 200,000-node cap, so they compare trees of one size, not one tree: Misc - Timeline Strategos (6 to 58 stopped generators, 0 to 43 detector calls, 0 to 2 of them stopped), Misc - Timeline Tactician (0 to 23, 0 to 19) and Misc - Timeline Formations (10 to 14); Standard - Turn Zero falls (1 to 0). Nothing was tuned and no default was decided by it. At depth 6 killers take 10% fewer nodes over the 12 positions complete in both (Focused - Just Pawns 12,716 for 19,872, Standard - Turn Zero 106,609 for 142,577; Focused - Just Brawns 11,801 for 10,822), and at depth 4 5% more (Misc - Timeline Strategos 39,990 for 35,875); one root turn of 14 differs at depth 4.

## Reverse futility

**What it is** (§6.1 step 4 [NA3]): before any generator is built, a node whose static evaluation less a margin a turn of depth already reaches beta returns without searching. The fourth commit of the piece (the design's section 9, item 4) builds it behind `SearchOptions::reverse_futility`, **off by default** until the piece's last commit turns all eight devices on together (the ninth delegate's decision). Its numbers are the fourth delegate's: `rfp_depth` 4 (0 to kMaxPly, 0: never) and `rfp_margin` 120 score units (0 to kScoreClamp), each range-checked and in the table's tag since the machinery's commit.

**As built** (the design's sections 1, 2 and 4; `include/fractal/search.hpp`, "REVERSE FUTILITY"):

- **Where it applies** (`reverse_futility_applies`): the switch on; not the root; not a PV node; a depth of 1 to `rfp_depth`; and neither alpha nor beta a mate score (the design's extension of the mate guard to the two cuts: the window's both edges). A node that is no PV node has a null window, so alpha's test differs from beta's only at the window (−kMateLeast, −kScoreClamp); the unit case holds that window by name.
- **Its place in the node:** after the probe (a table cut comes first) and after step 3's evaluation, before the hint. The depth read is the depth asked, or the restored one at a child that restored (no child restores before late-move reductions exist).
- **The test** (`reverse_futility_value`): v = e − `rfp_margin` × d, e the step-3 evaluation. When v ≥ beta the node asks its check status (the quiescence piece's rule: the mover's royal flag where `flag_covers_check` holds, else `in_check`; counted in `inner_checks_asked` or `inner_checks_spared`), and only then; not in check, it returns (v, LOWER, not proven), searches no turn, stores nothing, marks itself skipped and counts `rfp_cuts` (`NodeEnd::ReverseFutility`). In check it goes on as any node. `rfp_margin` ≥ 0 and e ≤ kScoreClamp keep v in beta .. kScoreClamp: never a mate score. At the ranges' ends (−kScoreClamp − kScoreClamp × kMaxPly) v stays within an `int`.
- **Soundness** (the design's section 1, AN UNPROVEN CUT): the result is unproven, so it clears its parent's `upper_ok`; a proof through such a node is lost, never falsified. Nothing is stored, so no later probe cuts on it.
- **A check status the royal flag spared** never reaches a verdict under this device: a node whose status is asked and found not in check cuts at once. (The review's R19, a verdict trusting a spared status, stays unreachable until the null move, which asks the status and may go on.)

**The search check with history, killers and reverse futility on** (`--switches history,killers,reverse_futility`): on CI's parameters "findings: 0", checksum **5337023107824995531**; at 10,000 nodes "findings: 0", checksum **10257201554611999217 (467 positions, 2,695,149 nodes; its 10,355.8 s of wall time include about two and a half hours in which the session paused every run while the battery charged)**. Figures, not pins.

**Figures for scale** (the design's section 9, the amendment's item B.7: reverse futility on against off, WITH HISTORY AND KILLERS ON in both arms, every other switch off; the bench's 24 positions on the bootstrap net, each searched to depth 4 and to depth 6 under a cap of 200,000 nodes and under the bench's limit of 5,000 nodes; the history section's method and program, extended with the device's counters, `S/h4/b3/meas/`; thread CPU seconds; Apple clang 15.0.0, Release; load averages 8 to 46, the machine shared; nothing tuned):

| | History, killers and reverse futility | History and killers |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 14 | 14 |
| Nodes to depth 4, the 14 complete in both | 38,599 | 77,117 |
| Thread CPU seconds to depth 4 for them | 2.54 | 4.49 |
| Positions complete at depth 6 (of 24) | 12 | 12 |
| Nodes to depth 6, the 12 complete in both | 522,565 | 539,125 |
| Thread CPU seconds to depth 6 for them | 147.89 | 56.70 |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 82 | 80 |
| `rfp_cuts` (every search of the three) | 38,174 | 0 |
| Step-3 evaluations (`inner_evaluations`), over all nodes | 187,621 over 5,078,541 | 0 over 5,133,619 |
| First-turn cut-off share at depth 4, every position | 13,642 / 18,284 = 0.746 | 27,504 / 32,543 = 0.845 |
| Same root turn at depth 4, of the 14 complete in both | 12 | |
| Mean absolute difference of exact root values at depth 4 (13 roots) | 41.6 | |
| Proven wins or losses at depth 4 | 1 | 1 |
| `generators_built` | 977,918 | 1,015,431 |
| `generators_stopped_by_nodes` | 417 | 444 |
| `detector_calls` | 335 | 355 |
| `detector_stopped_by_nodes` | **118** | 15 |

(The arm with history and killers reproduces the killers section's figures exactly, as it must: the same search.) Reverse futility halves the nodes to depth 4 and takes 3% fewer to depth 6; the first-turn share falls because a node that reverse futility cuts is no longer a node that cuts on its first turn.

**For the owner: with reverse futility on (history and killers on in both arms), detector calls stopped by their node budget rise from 15 to 118**, and the rise is one position: Very Small - Open, complete to depth 6 in both arms, where stopped generators go from 33 to 243, detector calls from 31 to 239 and stopped detector calls from 13 to 118; its search to depth 6 takes 121.1 thread CPU seconds against 30.0 (the whole rise of the depth-6 time, 147.9 against 56.7), for 33,713 nodes against 31,817. Reverse futility's cuts change which nodes are reached and in what windows, and this tree reaches more positions whose generator spends its budget with no turn found; elsewhere the stopped generators fall (Misc - Timeline Battleground 206 to 20, Strategos 58 to 14, Tactician 23 to 0, all three at the 200,000-node cap in both arms, so trees of one size, not one tree). It is the quiescence piece's cost finding (`docs/MEASUREMENTS.md`, entries 21 and 22) met at other nodes, not a new kind of node; reverse futility proves nothing, so no claim rests on it. Nothing was tuned and no default was decided by it. Same root turn at 12 of 14, with a mean difference of 41.6 at the exact roots: reported, not tuned.

**The tests** (`tests/test_search_heuristics.cpp`, 3 new default cases; the honesty sweep gains 4 rows, 3 of them in the default case; `check_h_nodes` gains reverse futility's rules). No case's hold rests on a default: each sets the switch in `SearchOptions`.

| Case | What it holds |
| --- | --- |
| `heuristics_reverse_futility_where_it_applies_and_the_value_it_returns` | `reverse_futility_applies` over 26 conditions: the depths 0 to 6 at the default `rfp_depth`, the root, a PV node, the switch off, `rfp_depth` 0 (never) and kMaxPly (every depth), and seven windows at the clamp's and the mate scores' edges, alpha's mated score with beta none by name; `reverse_futility_value` at the defaults and the ranges' ends |
| `heuristics_reverse_futility_at_the_defenders_node_loses_a_mate_in_two_and_no_claim_is_false` | The design's (a), on the bootstrap net, quiescence 0, deepening off, depth 4: a mate in two (Nf4-d5, Nd5-c7) against a defender a rook, a bishop and four pawns ahead, its mate proved by the reference first. Off: the root proves the mate (32253, LOWER, proven). At the defaults: the root still proves it (272 cuts elsewhere; at the defender's node Black's evaluation less 3 × 120 is below the window the first turn set), and 13 check statuses are asked and found in check, so the in-check branch is reached. With `rfp_margin` 0: the defender's node after Nf4-d5 (ply 1, depth 3, no PV node) ends in reverse futility, the proof is lost, the root returns −900 not proven. Every node of the three searches held by `check_h_nodes` (1,409 claims and 619 stored claims) |
| `heuristics_history_killers_and_reverse_futility_are_the_reverse_futility_commits_search_node_for_node` | The chain digest (the amendment's item B.6): history, killers and reverse futility on at their defaults, every other switch off, on the 82 positions under quiescence 2 and 0, recorded from this commit (16 cuts in all). The earlier digests (`kSwitchesOff`, `kHistoryAlone`, `kHistoryKillers`) are reproduced with reverse futility off, unchanged |
| The honesty sweep (default case) | Three rows to depth 2 over `deep_positions()`: reverse futility on alone far from its defaults (`rfp_depth` kMaxPly, `rfp_margin` 0) under quiescence 2 (22 cuts; 2,501 claims and 786 stored claims held, 156 of the main search's nodes) and quiescence 0 with the limit off (4 cuts; 1,446 and 227, 1,673 of the main search's), and at its defaults under quiescence 2 (14 cuts; 2,517 and 802, 172); each must cut, with floors of 1,000 claims and 100 (800 at quiescence 0) of the main search's. The every-switch-on row now must also cut (`rfp_cuts` among its devices). A long-only row runs the far numbers under quiescence 4 |
| `check_h_nodes` | At every `ReverseFutility` end: the switch on, a depth of 1 to `rfp_depth`, no mate score in the window, a step-3 evaluation, a check status asked and not in check, the value the reference's evaluation less `rfp_margin` × d, and at or above beta (with the machinery's: no store, an unproven LOWER bound, no mate score, no turn searched, not a q-node, the root or a PV node). At every node not asked to restore that asked its check status: reverse futility's value test (or the null move's, e ≥ beta) passed there, so the status is asked only where it is read. `HTally::read_in_check` counts the statuses found in check |

**Faults** (each planted alone in the builder's own worktree `S/wt-b3`, the suite built, the cases of this commit run in order until one failed, every file restored byte for byte, checked by SHA-256; `S/h4/b3/plant.py`, results `S/h4/b3/faults/c4*.json`). 20 planted, 20 caught:

| Fault | What was planted | Caught by |
| --- | --- | --- |
| RF01 | Reverse futility returning proven | the mate in two (`check_h_nodes`: "an unproven cut that is not an unproven LOWER bound") |
| RF02 | Reverse futility at a PV node | `heuristics_reverse_futility_where_it_applies_and_the_value_it_returns` ("a PV node: applies") |
| RF03 | Reverse futility in check (no check status asked) | the mate in two (`check_h_nodes`) |
| RF03b | The check status asked and not read | the mate in two (`check_h_nodes`: a cut whose status is in check) |
| RF04 | Reverse futility with beta a mate score | the conditions case ("beta a mating score: applies") |
| RF05 | Reverse futility with ALPHA a mate score | the conditions case ("alpha a mated score, beta none: applies") |
| RF06 | A reverse-futility cut stored in the table | the mate in two (`check_h_nodes`: "an unproven cut stored an entry") |
| RF07 | The range check of `rfp_margin` missing (a negative margin accepted) | `heuristics_options_every_switch_off_and_every_number_its_default_and_range` |
| RF08 | **The default left on** (`reverse_futility = true`) | the options case |
| RF09 | The margin not multiplied by the depth | the conditions case |
| RF10 | Reverse futility one depth past `rfp_depth` | the conditions case |
| RF11 | Reverse futility at the root | the conditions case ("the root: applies") |
| RF12 | The switch not read | the conditions case |
| RF13 | The check status asked before the value test | the mate in two (`check_h_nodes`: "a check status asked where no value test of 6.1 step 4 passed") |
| RF14 | `reverse_futility` left out of the tag | the tag case |
| RF15 | `rfp_margin` left out of the tag | the tag case |
| RF16 | The cut returning beta instead of its value | the mate in two (`check_h_nodes`: the value is not e − margin × d) |
| RF17 | The cut taken one margin early (e − margin × (d − 1)) | the mate in two (`check_h_nodes`) |
| C19 | An entry stored without the step-3 evaluation (the machinery's C19, the review's R14b) | the mate in two (`check_h_nodes`: "a stored static evaluation where the node made none, or none where it did") |
| R13b | Step 3 evaluating at PV nodes and with a mate score in the window (the review's R13b) | the mate in two (`check_h_nodes`: "evaluated at step 3 at a PV node") |

The first attempt at RF02, RF04, RF05, RF11 and R13b left a parameter unused and did not build under `-Werror`; each was planted again with the parameter cast to `void`, as listed. The review's R13b, missed while no switch made a node evaluate at a PV node's depth, is caught from this commit on; C19 (R14b), caught from the review's commit on by the every-switch-on row, is caught here by the built position too. The review's R19 (a verdict trusting a spared check status) stays unreachable: a node whose status this device asks and finds not in check cuts at once, so it reaches no verdict; the null move's commit makes it reachable.

**For the tenth commit** (faults only a tree with the default on can show; not planted here): reverse futility's default left off (the inverse of RF08), and `plain()` leaving it on (C14 for this switch).

## Internal iterative reduction

**What it is** (§6.1 step 6 [NA3]): a node of depth 4 or more with no hint searches one turn shallower. The fifth commit of the piece (the design's section 9, item 5) builds it behind `SearchOptions::iir`, **off by default** until the piece's last commit turns all eight devices on together (the ninth delegate's decision). Its number is the spec's: `iir_min_depth` 4 (2 to kMaxPly, so that a child's depth d − 2 is never negative), range-checked and in the table's tag since the machinery's commit.

**As built** (the design's sections 1 and 5; `include/fractal/search.hpp`, "INTERNAL ITERATIVE REDUCTION"):

- **Where it applies** (`internal_iterative_reduction_applies`): the switch on; not the root (a ruling of the design's: moot while deepening gives the root a record, and with deepening off the root is exempt by this rule); a depth of `iir_min_depth` or more; and no table turn at all: none replayed whole and none given to the band (a replay that failed goes to the band and so counts as a hint).
- **Its place in the node:** after the hint is decided and before the generator. The probe's depth test and reverse futility read the depth asked (d). From the generator on the node is a node of depth d − 1 in every rule: its children get d − 2, history's b reads d − 1, the cut-off and every later rule read d − 1, and it stores at depth d − 1 with the proof as found (`NodeReport::searched_depth` and `claim_depth` d − 1, `iir` set, `iir_nodes` counted). A node searched reduced by its parent with no hint reduces again: the two add.
- **What it returns:** as_shallower of its result, in the node's one return path (`done`), whatever the end: a proven win as a proven LOWER bound, a proven loss (a mated verdict among them) as a proven UPPER bound, everything else unproven (a stalemate's 0 too: weaker, never false). Its result's depth (`result_depth`) is the d it was asked for, so the parent takes it as it is: the typing is made once, at the node (the design's section 1: "a node that reduced ITSELF ... RETURNS as_shallower of it").
- **Soundness:** the entry is true of the depth it is stored at (a full search to d − 1 by the proof rules). The returned result keeps only the halves that hold at every greater depth (the header comment's proof).

**The search check with history, killers, reverse futility and IIR on** (`--switches history,killers,reverse_futility,iir`): on CI's parameters "findings: 0", checksum **5337023107824995531**, the same as without IIR: at depth 2 no node below the root has depth 4, so nothing reduces (the default `iir_min_depth` is 4); at 10,000 nodes "findings: 0", **10257201554611999217**, again the same; and at depth 5 and 10,000 nodes "findings: 0", **12270707674112734234**, the same checksum as with IIR off (the 467 positions, 4,378,936 nodes either way): under the driver every node of depth 4 or more is a child of the root, and each has a hint from the iteration before, so `fractal-searchcheck`, which has no flag for deepening, does not reach the device; the suite's searches with deepening off do. Figures, not pins.

**Figures for scale** (IIR on against off, WITH HISTORY, KILLERS AND REVERSE FUTILITY ON in both arms, every other switch off; the method, positions and program of reverse futility's figures, `S/h4/b3/meas/c5.tsv`; thread CPU seconds; Apple clang 15.0.0, Release; load averages 9 to 32, the machine shared; nothing tuned):

| | With IIR | Without |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 14 | 14 |
| Nodes to depth 4, the 14 complete in both | 38,599 | 38,599 |
| Positions complete at depth 6 (of 24) | 12 | 12 |
| Nodes to depth 6, the 12 complete in both | 464,709 | 522,565 |
| Thread CPU seconds to depth 6 for them | 177.36 | 169.29 |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 82 | 82 |
| `iir_nodes` (every search of the three) | 40 | 0 |
| `rfp_cuts` | 37,247 | 38,174 |
| Same root turn at depth 4, of the 14 complete in both | 14 | |
| Mean absolute difference of exact root values at depth 4 (13 roots) | 0.0 | |
| Proven wins or losses at depth 4 | 1 | 1 |
| `generators_built` | 945,857 | 977,918 |
| `generators_stopped_by_nodes` | **419** | 417 |
| `detector_calls` | 337 | 335 |
| `detector_stopped_by_nodes` | **120** | 118 |

(The arm without IIR reproduces reverse futility's arm exactly in every count; only its CPU seconds differ, 169.29 here against 147.89 there, the machine's load.) At depth 4 nothing reduces (no node below the root has depth 4 with no hint while deepening gives each a hint from the iteration before); at depth 6, 40 nodes reduce over the 24 positions and the 12 complete take 11% fewer nodes, the Standard set-ups most (Turn Zero 101,858 to 80,509).

**For the owner: with IIR on (history, killers and reverse futility on in both arms), generators stopped by their node budget rise by 2 (417 to 419), and so do detector calls (335 to 337) and stopped detector calls (118 to 120)**, all at Very Small - Open (243 to 245, 239 to 241, 118 to 120), complete to depth 6 in both arms, where one node reduces and the tree to depth 6 grows from 33,713 to 34,857 nodes. Nothing was tuned and no default was decided by it.

**The tests** (`tests/test_search_heuristics.cpp`, 3 new default cases; the honesty sweep gains rows of depth 3, 3 of them in the default case and 1 long; `check_h_nodes` gains the rule's where and wherever). No case's hold rests on a default: each sets the switch in `SearchOptions`.

| Case | What it holds |
| --- | --- |
| `heuristics_internal_iterative_reduction_where_it_applies` | `internal_iterative_reduction_applies` over 18 conditions: the depths 0 to 6 at the default `iir_min_depth`, the root, a node with a hint, a node at ply 7 of depth kMaxPly, the switch off, the depths 0 to 3 at `iir_min_depth` 2 and a hint there, `iir_min_depth` kMaxPly and one less; and `iir_min_depth` 1 refused by the constructor |
| `heuristics_internal_iterative_reduction_stores_at_one_less_as_found_and_returns_as_shallower` | The design's (i), test net 1, deepening off: with `iir_min_depth` 2, depth 3 on the mate in one (quiescence 2 and 0), Very Small's start (quiescence 2) and "tempting: mated candidates" (quiescence 0), every node at ply 1 reduces; at the default `iir_min_depth` 4, a root of depth 5 on the mate in one (quiescence 2), the nodes at ply 1 reduce (29 IIR nodes); and two searches with deepening on and `hint_replay` off (Very Small's start, quiescence 2; "tempting: mated candidates", quiescence 0), where every node at ply 1 has a hint for the band from the iteration before and none reduces (18 such nodes of depth 2 or more, asserted above 0). Each IIR node is searched at one less than its depth, its entry stored there proven as found, and its result is as_shallower of that entry (`check_h_nodes`); 105 IIR nodes, 104 entries proven, 97 proofs typed away (an entry proven, a result not), 7 proven halves kept (a mated verdict returned as a proven UPPER bound), every claim and stored claim of the seven searches held to the reference (3,191 and 2,365) |
| `heuristics_history_killers_reverse_futility_and_iir_are_the_iir_commits_search_node_for_node` | The chain digest: history, killers and reverse futility at their defaults and IIR with `iir_min_depth` 2, every other switch off, on the 82 positions under quiescence 2 and 0, at depth 3 where `h_depths()` reaches 2 and at depth 1 elsewhere (a node below the root reaches depth 2 only below a root of depth 3; where the tree to depth 2 is past `kTreeCap`, depth 2 cost the most and reduces nothing); 45 IIR nodes in all (deepening gives most nodes a hint from the iteration before). Recorded from this commit; the earlier digests (`kSwitchesOff`, `kHistoryAlone`, `kHistoryKillers`, `kHistoryKillersRfp`) are reproduced with IIR off, unchanged |
| The honesty sweep (default case) | Rows of depth 3 with deepening off over `depth_three_sweep_positions()` (the hand-built checkmate, then `deep_positions()`): IIR on alone with `iir_min_depth` 2 under quiescence 2 (340 IIR nodes; 2,931 claims and 1,152 stored claims held, 286 of the main search's nodes) and quiescence 0 with the limit off (340; 5,152 and 433, 5,585 of the main search's); and every switch on, far from the defaults (195 reverse-futility cuts, 145 IIR nodes; 2,374 and 724, 213). Floors of 1,000 claims and 100 of the main search's (2,000 and 2,000 at quiescence 0). A long-only row runs IIR alone under quiescence 4 |
| `check_h_nodes` | IIR only where it applies (its switch on, not the root, no hint of any kind, the depth asked at least `iir_min_depth`), and at every node of the main search where it applies (no table cut, no reverse-futility or null cut, no refusal); never at a node that searched nothing of its own. With the machinery's: searched at the result's depth less one, stored there, the result as_shallower of the entry |

**Why the depth-3 rows hold the hand-built checkmate.** At depth 3 under quiescence 2 the reference's cap of 5,000 expansions a claim (`kHRefCap`) passes over every proven root claim of `deep_positions()`, the mates in one included (a probe on this commit's tree: 0 root claims held, 1 to 145 root claims too big a position), and the sweep requires each row to hold a root claim. The checkmate's root verdict is the root claim such a row holds (2 under quiescence 2, 4 under 0); it is the list's first element, so that a sanitiser build's sample keeps it. The alternative is a larger cap for root claims, which would cost every row more.

**Faults** (each planted alone in `S/wt-b3`, as reverse futility's; results `S/h4/b3/faults/c5*.json`). 15 planted, 15 caught:

| Fault | What was planted | Caught by |
| --- | --- | --- |
| IR01 | **An IIR node returning proven** (its result as found, not typed by as_shallower) | `heuristics_internal_iterative_reduction_stores_at_one_less_as_found_and_returns_as_shallower` (`check_h_nodes`: "an IIR node returned a proven result that is no win or loss") |
| IR02 | **An IIR entry stored at d**, the depth it was asked for | the (i) case ("stored at depth 2, searched at 1") |
| IR03 | **IIR at the root** | `heuristics_internal_iterative_reduction_where_it_applies` ("the root: applies") |
| IR04 | **IIR with a band hint present** (only a replayed hint counted) | the (i) case's searches with hints to the band ("IIR at a node with a hint"); first MISSED, before those searches were added (below) |
| IR05 | The range check of `iir_min_depth` missing | the options case |
| IR06 | **The default left on** (`iir = true`) | the options case |
| IR07 | Marked as reduced and not reduced | the (i) case ("searched at 2, not 1") |
| IR07b | Searched at d, reported and stored at d − 1 (the children not reduced) | the (i) case (a false stored claim at its depth 1: "exact −32253 against 430") |
| IR08 | The result's depth left at d − 1 | the (i) case ("IIR below iir_min_depth") |
| IR09 | The switch not read | the conditions case |
| IR10 | IIR only from one above `iir_min_depth` | the conditions case |
| IR11 | `iir` left out of the tag | the tag case |
| IR12 | `iir_min_depth` left out of the tag | the tag case |
| IR13 | as_shallower applied at every node | `heuristics_every_switch_off_is_the_quiescence_pieces_search_node_for_node` |
| IR14 | `iir_nodes` not counted | the chain digest (its counters) |

IR04 was first missed: no search of the suite met a node below the root, of depth 2 or more, whose hint went to the band, since with `hint_replay` on a hint goes to the band only when its replay fails or its entry is not whole. The (i) case gained two searches with deepening on and `hint_replay` off, where every node at ply 1 has a hint for the band (18 such nodes, asserted above 0), and `check_h_nodes` then fails on the fault.

**Left for later commits** (nothing of this commit can show them): the review's R06 (take bypassing `taken_result`), R15 (`result_depth_` = kMaxPly on every return), R17, R18, T01 and T03 stay equivalent: an IIR node types its own result and reports the depth it was asked for, so its parent never takes a result of less depth than it needs, and every `taken_result` call still takes its result whole. The design's (h), the reduced tree's EXACT mate not taken as proven EXACT, is left whole to the late-move reductions' builder: its IIR half needs a position, under quiescence 4, where a capture line mates later than a quiet mate in one beside it and the node that sees it is an IIR node; with the typing made at the node (as_shallower of everything it returns), such a node returns a mate's EXACT claim as LOWER whatever its line, so the case's teeth are the planted replacement "proven if a mate score" in as_shallower itself, which the machinery's as_shallower case already holds value by value.

**For the tenth commit** (not planted here): IIR's default left off (the inverse of IR06), and `plain()` leaving it on (C14 for this switch).


## The reviews

**The review of commits 2 and 3 (history and killers) and of the first review's closing** read `4d517dc`, `bc2c32a` and `199ca5a` through the lens of history, killers, sharing between threads and the first review's closing, in a copy of its own, Release, Apple clang 15.0.0. It found no false proven claim and no pin moved (the bench's signature, the four search-check lines and the short run, each "as pinned" or "checksum as expected"). The session's power governor paused its runs at a battery of 6% (8 December 2026, 14:38), so it planted 5 of its 40 prepared faults (P01 to P05, each caught) and handed back the rest unrun. Its five findings, and what closed each, in one commit (`heuristics: the review of commits 2 and 3 (history and killers) and the first review's closing closed`):

- **H1: with the evasion cap on, Q's VALUE can depend on history and killers, against the header comment's "Q is a function of the position".** A q-root not in check searches its captures; a capture that gives check leads to a q-node in check, which orders its evasions under the main scorer (by killers and history) and searches the first `quiescence_evasions` of them. **Built:** the header comment says so now: the capture choice is history-free; under the evasion cap an in-check q-node's evasions are not, so a value may differ while a claim may not (the cap is a skip, so such a node returns LOWER or NONE), and with the cap off Q's value is a function of the position. NM15 (a)'s case compares the q-roots a second time with the cap at its default (4): a new Search and one whose history 2-ply searches of the model's positions filled, both with history and killers on; every node of both searches is held by `check_h_nodes`, a q-root proven EXACT in both must have one value, and the q-roots whose values or proven bits differ are counted. The first run (Release, load 14 to 22): 547 q-roots compared on the eleven positions, 0 values and 0 proven bits differing. So the dependence H1 argues is real in the code and was not met on these positions; the probe the review queued (QPROBE) is this comparison, and nothing differed.
- **H2: no case made a cut-off by a quiet turn of more than one sub-move.** Every position of `positions()` plays one board a turn at depth 2 (a probe on 8 December 2026: `quiet_cutoffs_over_killer_size` 0 at every position, quiescence 0 and 2, killer_moves 1). **Built:** `heuristics_killers_a_cut_off_by_a_turn_of_more_sub_moves_than_killer_moves_keeps_its_first`: killers on alone, killer_moves 1, depth 2, on `wide_position(2, 0, 5)` and `wide_position(2, 0, 6)` (White plays two mandatory boards a turn), quiescence 0 and 2: 27 of 43 quiet cut-offs were by a turn of two sub-moves, and at each of those 27 nodes the killer its ply holds, read in the node's own hook as it ends, holds exactly the turn's first sub-move. It asserts the count above 0 and equal to the nodes seen.
- **H3: each quiet cut-off copied its turn and every earlier quiet turn into the node's report, with no hook to read them.** **Built:** `Search::quiet_cutoff` fills `NodeReport::quiet_cut` and `quiet_before` only when `SearchSeams::on_node` is set; the list of quiet turns searched, which the malus needs, is kept as before. Reports only: no counter, value or pin moves.
- **H4: the design's "test what the search does at 4,096" playable boards is not built.** The History section holds the limit at `BandLayout::make` (`heuristics_the_layouts_limit_with_killers_or_history_on`: 4,095 fit with killers or history on and the default `history_max`, 4,096 do not) and no search of a position of 4,096 playable boards was made. It is a departure, listed under "Rulings needed" with its alternative.
- **H5 (not of these commits): `threads_quiescence_q_nodes_on_gos_of_two_and_four_threads`, a case of the quiescence piece, hit the runner's 300 s limit under ThreadSanitizer** in the review's copy (RelWithDebInfo, load 20 to 57), after the earlier thread cases; it passed alone. It is the quiescence piece's case and CI's thread job runs it; it is left to the session, which reads CI's timings.

**The faults the review found that no case failed, planted again** (each alone on this commit's tree, Release, every file restored byte for byte and its SHA-256 compared):

| Fault | What was planted | Caught by |
| --- | --- | --- |
| P31 | `quiet_cutoffs_over_killer_size` never incremented (H2) | `heuristics_killers_a_cut_off_by_a_turn_of_more_sub_moves_than_killer_moves_keeps_its_first` ("over > 0") |
| P31b | The over-size count taken at `>=` (a turn of exactly killer_moves sub-moves counted) | the same ("held == over": 27 against 43) |
| K21 | A killer of a turn of more sub-moves keeps every sub-move (killer_moves not read) | the same ("does not hold exactly its first") |
| K22 | A killer keeps the turn's last sub-move, not its first | the same |

**Its checks** (Release, Apple clang 15.0.0, load 4 to 25 with the session's other runs and a pause by the power governor from 22:32 to 22:40): Fractal's suites "total 471 0 0" (24 suites; the heuristics suite 25 default cases and 2 long), the three inventories recorded again by their own commands (`fractal-tests.tsv` 471 passed; thread-threads 147 passed, 324 skipped; thread-rest 214 passed, 257 skipped; the split check "471 cases held"); t5d-tests "29 suites as recorded"; provenance "221 copied files ... 0 failing"; check_docs "0 problem(s)"; copy_check "0 match(es) to settle, 3 waived"; check_search_calls "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", OK; shadow_check "shadow warnings: 0"; the workflow file parses and equals `f05be36`'s. The pins, each unchanged: the search check 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off` and the defaults), "findings: 0" and "checksum as expected" each; the bench 15630643317106850130 "as pinned"; the short run 15889321310518509463 "as pinned".

QPROBE (H1) is the new comparison and found no difference; no fault of the review's was left uncaught. The review's 35 faults it did not run (P06 to P30, P32, P18b, SIMW, SIMC, R06, R13b, R14b, R15, R18, P19, P20) were not run again here: P31's is the one its findings name as expected missed; R06, R15, R17 and R18 are planted with late-move reductions (that section), where they can first be caught.

**The review of commits 4 and 5 (reverse futility and IIR)** read `afa1ecb` and `96cefbe` in a copy of its own (Release, Ninja, `-DFRACTAL_WERROR=ON`, Apple clang 15.0.0), against the design's sections 1, 4 and 5 and spec 6.1 steps 4 and 6. It found no false proven claim, and none of its 15 planted faults let one through: every fault that could make a claim false was caught by a case that is not a pin. No pin moved (the bench's signature, the four search-check lines and the short run, each "as pinned" or "checksum as expected"; the workflow file and the pins' files equal `f05be36`'s at every commit), and both defaults are off, held so by the options case; every case that tests the two devices sets its switch itself. Its five findings, none about soundness, and what closed each, in one commit (`heuristics: the review of commits 4 and 5 (reverse futility and IIR) closed`), which changes only the suite and this report:

- **Finding 1: the IIR case's "proof typed away" was met by stalemate verdicts,** so an IIR node that stored `as_shallower` of its result instead of the result as found (its fault X04) passed every case: a verdict's entry is at kMaxPly and a stalemate's 0 is typed away by `as_shallower` whether the node stored it whole or not. **Closed:** `iir_kinds` counts proven entries and proofs typed away only of entries stored at one less than the node's depth, never of a verdict's. The case now prints 93 proven entries and 92 proofs typed away of that kind (Release, 9 December 2026), and X04 fails it ("CHECK(kinds.typed_away > 0)").
- **Finding 2: nothing tested that history's b at an IIR node reads the depth the node searches at, d - 1** (fault X07, `depth + 1` there, passed everything). **Closed:** `heuristics_history_updated_where_a_generated_quiet_turn_cuts_off_and_nowhere_else` searches the model's seven positions once more with internal iterative reduction on, `iir_min_depth` 2 and deepening off, at depth 3, so that every node at ply 1 reduces itself; the model, which reads each report's searched depth, holds the table at every node. It prints "35 quiet cut-offs updated history (23 at IIR nodes)" and requires the second count above 0. X07 fails it ("the search's history is not the model's", at plies 1 and 2).
- **Finding 3: `check_h_nodes` held reverse futility only where it fired, not wherever it should** (faults X10, `cut > beta`, and X13, the cut tested against alpha, were caught only by the IIR chain digest, a recorded hash). **Closed:** at every node of the main search that was entered and not cut by the table, `check_h_nodes` computes whether reverse futility applies (`reverse_futility_applies` at the depth the node reads, the result's), whether its value from the reference's evaluation reaches beta, and whether the mover is not in check (`t5d::in_check`); where all three hold and the node did not end in reverse futility, it fails ("no reverse futility where it applies"). X10 now fails the mate-in-two case, a case that is not a pin, at a node of depth 1 at ply 3. X13 differs from the rule only at a node where e - margin x d is exactly beta - 1, which no search of the suite reached; the mate-in-two case gained THE EDGE: over `deep_positions()` (test net 1, quiescence 2, deepening off, depth 2, every switch off), the second turn the root searches reaches its child, a node of depth 1, with the null window (-a - 1, -a), where a is the first turn's worth, which reverse futility cannot change (the first child is a PV node and its children are q-roots); searched again with reverse futility on at `rfp_margin` = e - beta + 1 (`rfp_depth` 1), the same node has the same window and its value e - margin is beta - 1: it must not cut. Two of the twelve positions qualify (a margin of 0 to kScoreClamp, the child not in check), and X13 fails there ("reverse futility below beta", `rfp_margin` 918 on "an optional board for each side").
- **Finding 4: no case reached an IIR node's unproven fallback,** so its store depth was untested (fault X08, stored at d, passed everything). **Closed:** the IIR case searches the start of Very Small to depth 3 with IIR on, `iir_min_depth` 2 and deepening off, under quiescence 2 and 0, with the test seams `unproven_at` (`tests/search_reference.hpp`: every node at ply 1 has its generator throw and its detector stop; no natural position stops a generator at a chosen node). Each such node, an IIR node of depth 2 searching at 1, returns its static evaluation unproven and stores it at depth 1: `check_h_nodes` holds the store at the searched depth, and the case requires the fallbacks counted above 0 (18) and every one stored at one less. X08 fails it ("stored at depth 2, searched at 1").
- **Finding 5: the `rep.skipped = true` at a reverse-futility end was held by nothing** (fault X11 deleted it; only the report changes, the returned claim is the same unproven LOWER bound). **Closed:** `check_h_nodes` fails an unproven cut (reverse futility, and the null move's cut, built after) whose report is not marked as a skip. X11 fails the mate-in-two case.

The review's notes, not defects: built position (a) cuts at the defender's node only with `rfp_margin` 0 (the builder's stated departure; `at_defender` is asserted, so the case fails if the cut moves); the IIR half of the design's (h) has no built position (ruling 6 below); the every-switch-on case at depth three never reaches IIR (deepening gives each node at ply 1 a hint), while the sweep's deepening-off rows of depth 3 assert `iir_nodes` and `rfp_cuts` fired.

**The review's faults no case failed, planted again** on this commit's tree (each alone in the builders' copy `S/wt-b5`, Release, Apple clang 15.0.0; every file restored byte for byte, its SHA-256 compared; the review's other ten, X01 to X03, X05, X06, X09, X12, X14 and X16, were caught by the review itself):

| Fault | What was planted | Caught by |
| --- | --- | --- |
| X04 | An IIR node stores `as_shallower` of its result, not the result as found | `heuristics_internal_iterative_reduction_stores_at_one_less_as_found_and_returns_as_shallower` ("typed_away > 0") |
| X07 | History's b at an IIR node reads d, not d - 1 | `heuristics_history_updated_where_a_generated_quiet_turn_cuts_off_and_nowhere_else` |
| X08 | An IIR node's unproven fallback stored at d | `heuristics_internal_iterative_reduction_stores_at_one_less_as_found_and_returns_as_shallower` ("stored at depth 2, searched at 1") |
| X10 | Reverse futility strict (`cut > beta`) | `heuristics_reverse_futility_at_the_defenders_node_loses_a_mate_in_two_and_no_claim_is_false` ("no reverse futility where it applies") |
| X11 | Reverse futility's report not marked skipped | the same ("an unproven cut not marked as a skip") |
| X13 | Reverse futility tested against alpha | the same, by its new edge ("reverse futility below beta"): first caught only by the chain digests of the IIR and caps commits, a recorded hash; the case now searches each of `deep_positions()` with the margin that puts the second root turn's child, a node of depth 1 with the null window, at e - margin = beta - 1, and requires no cut there (2 of the 12 positions qualify: margin in range, the child not in check) |

**The second review of commits 4 and 5 (reverse futility and IIR)** read the code of the two devices at `142dfb9`, the null move's commit (the code of `96cefbe` was reviewed before, and `git diff 96cefbe 142dfb9` changes none of its lines of reverse futility, IIR, `as_shallower` or `inner_evaluation_wanted`), with what the later devices added around it, in a copy of its own (Release, Ninja, `-DFRACTAL_WERROR=ON`, Apple clang 15.0.0). It found no false proven claim: none of its planted faults let one through, and a deeper sweep of its own (reverse futility far from its defaults and IIR from depth 2, with history and killers, deepening off, depth 3, every position of `h_positions()` whose tree to depth 2 fits `kTreeCap`, quiescence 2 and 0: 142 searches, 170,777 claims and 5,156 stored claims held) found none false. No pin moved (the bench's signature, the four search-check lines and the short run, each "as pinned" or "checksum as expected"; the pins' files and the workflow equal `f05be36`'s at every commit), and the search check with history, killers, reverse futility and IIR on at 10,000 nodes printed "findings: 0". Its six findings, none about soundness, and what closed each, in one commit (`heuristics: the review of commits 4 and 5 (reverse futility and IIR) closed`, the second of that name), which changes the suite, this report and two reports of `NodeReport` (`rank_weighed` and `cap_stop_reading`, filled only when a hook reads the reports: no counter, value or pin moves):

- **Finding 1: `check_h_nodes`' rule "IIR wherever it applies" failed falsely at a node cut short in its null search,** which returns before the hint and before IIR (shown by the review: the null move's node-limit loop with IIR on failed unplanted). **Closed:** `check_h_nodes` marks such a node from its null child's report (`cut_in_null`) and asks neither IIR nor a late-move cap of it. The null move's built case runs its node-limit loop again with IIR on (`iir_min_depth` 2): 1 node cut short in its null search with IIR on, and the case requires one. The rule as it was (F1 below) fails it.
- **Finding 2: that every later rule of an IIR node reads d - 1 was held only for history's b** (its faults Y06, the cap read at d; Y07, the rank bar at d; Y08, the reductions at d; Y09, a reduced child asked to restore d - 1; all missed: every IIR row searched at depth 1, where the caps of 1 or 8 equal the cap at depth 2 and no reduction runs). **Closed:** a new case, `heuristics_internal_iterative_reduction_every_later_rule_reads_one_less_and_node_limits_cut_it_short`: (1) the starts of Focused - Just Pawns and Very Small at depth 5 with IIR at its default and the reductions (`lmr_after` 1, `lmr_pv_less` 0), deepening off, quiescence 0: 2 IIR nodes reduce a turn, each held turn by turn at the depth they search at; (2) `deep_positions()` at depth 3 with IIR from depth 2 and the caps at their defaults, and again with every cap different (1, 2, 3, 4): 380 IIR nodes with a cap in each; `check_h_nodes` now holds the cap of the searched depth at EVERY node that went past step 4, a cap of 0 included (it held it before only where a cap was set or reached); (3) `wide_position(2, 0, 5)` at depth 3, quiescence 0, the limit off, IIR from depth 2 and board-rank pruning with `rank_after` 0 and `rank_base` 0: 97 turns weighed by rank at IIR nodes, 49 of them skipped below the bar of the depth asked; the node now reports every turn the rank rule weighed (its ranks' sum, its sub-moves, the turns searched and the best then, skipped or kept), and `check_h_nodes` holds each: skipped exactly when its sum reaches (`rank_base` + d) x its sub-moves at the depth searched and neither the mate guard nor the mate threat holds, kept by them when they hold, and the weighed turns are the node's skips and keepings. Y06, Y07, Y08 and Y09 fail it (below).
- **Finding 3: no case ran reverse futility or IIR under a node limit** (Y10, an IIR node cut short returning its result untyped, missed). **Closed:** part (4) of the new case: `deep_positions()` where `h_depths` reaches 2 (every `kSanitiserNe4Stride`-th in a sanitiser build), depth 3, quiescence 2 and 0, node limits 20 to 1,280, with history, killers, reverse futility at depth 1 with a margin of 0 (at every depth, its test is the null move's and it comes first: `all_eight_far`'s reason), IIR from depth 2 and the null move from depth 1 (`null_base` 0): 154 searches, 33 IIR nodes cut short (23 after a turn searched), 14 nodes cut short in their null search, every outcome a legal turn; the case requires each count above 0.
- **Finding 4: the alpha half of the mate guard (reverse futility's, and step 3's) was reached by no search** (Y01, the alpha clamped at reverse futility's call; Y14a, step 3's guard without its alpha half; both missed: only the unit case held it). **Closed:** THE ALPHA EDGE, a built position in `heuristics_reverse_futility_at_the_defenders_node_loses_a_mate_in_two_and_no_claim_is_false`: one board, White to move at half-turn 2, White's king c6 and queen b1, Black's king a8 and a pawn on b2; the root's first turn is the one capture, Qb1xb2, after which Black's one turn, Ka8-a7, lets Qb2-b7 mate. A test seam makes that node's generator throw at its second pull, so the node, its best mated and a turn skipped, returns -kScoreClamp unproven, and the root's later turns are searched with the null window (-kMateLeast, -kScoreClamp), the one window where alpha is a mate score and beta is not. With reverse futility far from its defaults (every depth, a margin of 0), 8 nodes at ply 1 are searched with that window, none evaluates at step 3 or cuts (test net 1, quiescence 2, depth 3, deepening off); the case requires them reached. Y01 and Y14a fail it.
- **Finding 5: "a table cut comes first" was held only by a recorded hash** (Y03, no table cut while reverse futility is on, failed only the IIR chain digest). **Closed:** `heuristics_a_table_cut_from_a_deeper_entry_is_of_the_entrys_depth` runs its searches again with reverse futility far from its defaults: 3 nodes cut by an entry deeper than the node, required above 0. Y03 fails it with a false claim.
- **Finding 6: three design-form rules failed no case:** Y11, no IIR at a node the null move reached; Y12, no reverse futility at such a node; Y17, IIR at a node whose hint failed to replay. **Closed:** the null move's built case searches (c)'s position at depth 5 with IIR from depth 2 (20 null children reduce themselves), and an optional board for each side on test net 1 at depth 3 with the null move from depth 1 and reverse futility at depth 1 alone with a margin of 0 (13 null children cut by reverse futility: the evaluation of the passed position, the opponent to move, reaches the null window's beta there; the review had found none, and a probe of 192 searches found 80 such cuts, all at that position and `wide_position(2, 0, 5)`); `check_h_nodes` holds reverse futility and IIR wherever they apply, at such children too, and the case requires both counts above 0. Part (5) of the new case plants in the table, at every child of the start of Very Small, a whole turn that cannot replay there (a White move where Black is to move): 9 nodes at ply 1 whose hint failed went to the band, and with IIR from depth 2 none reduced itself; the case requires such nodes. Y11, Y12 and Y17 fail it.

**The review's faults no case failed, planted again** on this commit's tree (each alone in the builders' copy `S/wt-b5`, Release, Apple clang 15.0.0, the named case run; every file restored byte for byte, its SHA-256 compared; 14 December 2026, load averages 6 to 21 with the session's and another review's runs beside them). D04 and D17 are the review of commits 6 to 8's faults of the same rules, planted here because this commit closes them:

| Fault | What was planted | Caught by |
| --- | --- | --- |
| Y01 | Reverse futility's mate guard on alpha lost at the call site (alpha clamped to -kScoreClamp before the rule reads it) | `heuristics_reverse_futility_at_the_defenders_node_loses_a_mate_in_two_and_no_claim_is_false` (the alpha edge: "evaluated at step 3 with a mate score in its window") |
| Y14a | Step 3's guard without its alpha half | the same |
| Y03 | No table cut while reverse futility is on | `heuristics_a_table_cut_from_a_deeper_entry_is_of_the_entrys_depth` ("a false claim at the depth of its result: upper -1015 against 575") |
| Y06 | The late-move cap at an IIR node read at d, not d - 1 | `heuristics_internal_iterative_reduction_every_later_rule_reads_one_less_and_node_limits_cut_it_short` ("a late-move cap of 128 where the rules give 80") |
| Y07 | Board rank's bar at an IIR node read at d | the same ("a turn weighed by rank (sum 4, bar 3, 36 searched, best -40) kept") |
| Y08 | Late-move reductions at an IIR node read d | the same ("9 turns reduced, its children's reports show 0") |
| Y09 | A reduced child of an IIR node asked to restore d - 1, not d - 2 | the same ("a turn reduced to 1 asked to restore 3, the rules give 1 and 2") |
| Y10 | An IIR node cut short returns its result untyped | the same, under node limits ("an IIR node returned a proven result that is no win or loss") |
| Y17 | IIR at a node whose hint failed to replay | the same, by the failed hints ("IIR at a node with a hint") |
| Y11 | No IIR at a node the null move reached | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("no IIR at a node of depth 2 with no hint", at ply 2) |
| Y12 | No reverse futility at a node the null move reached | the same ("no reverse futility where it applies", at a null child at ply 2) |
| D04 | The cap of the depth asked at an IIR node (the review of commits 6 to 8) | the new case ("a late-move cap of 128 where the rules give 80") |
| D17 | Rank's bar of the depth asked at an IIR node (the review of commits 6 to 8) | the new case ("a turn weighed by rank ... kept") |
| F1 | Finding 1 replanted in the suite: `check_h_nodes` asks IIR of a node cut short in its null search | the null move's built case, which then fails unplanted ("no IIR at a node of depth 4 with no hint", a node aborted in its null search) |

The review's other faults (Y02, Y04, Y05, Y13, Y14v, Y15, Y16, and the first review's X04, X07, X08, X10, X11, X13 replanted) were caught by the review itself. The 38 default cases of the suite as they stood passed under the new rules of `check_h_nodes` before the new parts were added (768.4 user s, 5,112 x 10^9 instructions, load averages 6 to 21). The new case costs 9.3 user s and 65.1 x 10^9 instructions in Release, 93 MB at most.

**The review of commits 6, 7 and 8 (late-move caps, late-move reductions, board-rank pruning) and of the second review's closing** read `e136608`, `ae55735`, `b3ce664` and `6c6cf54` in copies of its own (Release, Apple clang 15.0.0), against the design's section 6 and spec 6.1 step 8. It found no false proven claim in the code: a shallower result enters a node only through `take()` (typed by `taken_result`) and an IIR node's `done()` (typed), a table cut carries its entry's depth, and a cap or rank skip always sets `skipped`; it found no second counterexample of the design's (h) family through the caps, rank pruning, the restore, table cuts or PVS's search again. No pin moved (the four search-check lines, the bench and the short run, as pinned; the workflow and the pins' files equal `f05be36`'s). Its eleven findings, and what closed each, in one commit (`heuristics: the review of commits 6 to 8 (caps, reductions, rank pruning) closed`), which changes the suite, this report, one report of `NodeReport` (`cap_stop_reading`, filled only when a hook reads the reports) and `OptionScorer::rank` (finding 8: a search change with rank pruning on, its switch off by default; no pin and no chain digest moved):

- **Finding 1: the design's (h) is not held where the search uses `as_shallower` (its D01, a shallower proven mate kept whole at `take()`, failed no case), and no search took a shallower proven result.** **Closed in part, and argued:** the design's (g) is built: `reduced_win_position()` (one board, the first of its timeline, White to move: king g1, pawns f2, g2 and h2, rook f1, knight h1 against king f6 and rook b7; found by a probe of 1,930 random boards), searched from the root at depth 3 with `lmr_after` 1 and `lmr_pv_less` 0, quiescence 2: a late quiet turn of White's, searched reduced, lets Black mate at once, and Black's node of the reduced depth 1, not in check, proves the mate (a mating score, LOWER, proven), which the root takes as its win half; the reductions' built case requires it (1 such child). D01 cannot be caught there: `as_shallower` leaves a proven LOWER win as it is. D01 differs from the rule only at a reduced child whose result is a proven EXACT mate, or a proven mate score in its distance half, of less depth than needed. A reduced child is searched with the null window, so its result is EXACT only as a verdict or a table cut on an EXACT entry; a checkmated child is in check and restores the unreduced depth, so its verdict is taken at full depth and never typed (a probe of 2,847 random boards: in each of the 110 where the root's last turn mates, the reduced mating child restored to depth 2); a stalemate's 0 is no mate score; and the result is taken shallower only where its worth does not pass alpha, so only at a node whose alpha already holds that mate. What remains is a child not in check that cuts on an EXACT proven mate entry of less than the unreduced depth at such a node: the design's (h), whose position is not built (ruling 6). D01, planted again on the final tree, is in the fault table below.
- **Finding 2: `long_heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores_to_depth_two` failed unplanted at `b3ce664`:** its row of board-rank pruning under quiescence 4 ran with the candidate limit on, where no turn of two sub-moves meets the rule ("rank_skips never fired"). **Closed:** the row runs with the limit off, as the two default rank rows do; the long case is run once on the final tree ("The suite under the sanitisers" and "Checks").
- **Finding 3: a full-depth search again cut short was taken and the node went on, and no case failed (D10).** **Closed:** `check_h_nodes` fails a node one of whose children was cut short (refused or aborted) before its last turn's reports. The reductions' built case gains A SEARCH AGAIN CUT SHORT: on tempting: mated candidates and Focused - Just Pawns' start at depth 4 (`lmr_after` 1, `lmr_pv_less` 0), the stop predicate (the test seam) is set the moment the k-th reduced child returns a shallower result, k = 1 to 12, so that where its parent searches the turn again at full depth that search is refused at its first node: 11 such searches again cut short, every node held, every outcome a legal turn; the case requires them. D10 fails it.
- **Finding 4: a late-move cap at an IIR node read at the depth asked failed no case (D04).** **Closed** by the second review of commits 4 and 5's closing: `check_h_nodes` holds the cap of the searched depth at every node past step 4, and its new case searches IIR nodes with the caps at their defaults and at 1, 2, 3, 4. D04 fails it.
- **Finding 5: rank pruning's bar at an IIR node read at the depth asked (D17), and its mate guard dropped (D16, RK05 again), failed no case.** **Closed:** D17 by the same closing (every turn the rank rule weighed is held, and IIR nodes weigh turns). For the guard, ruling 8's alternative is built: the rank case searches the start of Misc - Timeline Strategos at depth 5 on the bootstrap net with board-rank pruning (`rank_after` 0, `rank_base` 0) and history, killers, reverse futility, IIR, the caps and the reductions on at their defaults (37,894 nodes; at depth 4, and with the other devices off at depth 4, no turn met the bar under a mated best): one turn weighed past its bar at a node whose best was mated, and so kept; every node is held to `check_h_nodes`' rules (no claim to the reference) and the case requires that turn. D16 fails it ("a turn weighed by rank (sum 19, bar 4, 1 searched, best -32251) skipped").
- **Finding 6: the cap's stop not reading a quiet move on an optional board failed no case (D08).** **Closed:** `check_h_nodes` fails a node with no band hint that, past its cap and with its best not mated, takes a turn that captures and plays a quiet move on an optional board (the design: such turns sum below every candidate and the stop leaves them). The caps case searches Very Small, seed 501, turn 3 at depth 3 with every cap 1, quiescence 0 and the limit off (a probe of 14 December 2026): a node with no band hint stops where the bound reads a capture and a quiet move on an optional board; the case requires such a stop. D08 fails it.
- **Finding 7: four rules were held only by a recorded digest:** D09 (a restored child cutting on an entry of the reduced depth), D11 (a FULL reduced result inside the window not searched again with (-beta, -a)), D12 (the reduced search with (-beta, -a)) and D18 (`rank()` counting killer hits). **Closed:** `check_h_nodes` fails a restored node's table cut from an entry shallower than the depth it restored (D09 fails the default honesty sweep), a reduced turn searched with a window other than (-a - 1, -a) (D12), and a reduced turn whose full-depth null-window result lies strictly inside a window wider than one with no search again with (-beta, -a) after it (D11; both fail the reductions' built case). The rank unit case fails a call of `rank()` that moves the killer-hit counter (D18, planted again on the fixed `rank()` as a live score that counts, fails it).
- **Finding 8: `rank()` scored a sub-move with the live history, not the score the generator was given** (sound, since a skip is a skip, but not the design's "options that scored strictly higher under the node's scorer": the move's own old entry could count as higher once history moved in the node's subtree). **Built:** the scorer keeps each move's recorded score on the board it leaves (`OptionScorer::move_scores_`, written by the generator's calls when it records) and `rank()` compares the record against that score (a sub-move the record lacks, which the generator never yields, is scored as before). The header comment says so. The rank unit case changes history after the generator was built and ranks every sub-move again: 422 ranked again, 260 of them with a live score moved, every rank as before; F8 (the live score read again) fails it. With rank pruning off by default no pin moves; the rank commit's chain digest and the null move's (both with history and rank pruning on) are reproduced unchanged (the full run of "Checks"), so no decision of the digests' searches had met the drift.
- **Finding 9: the second review's 35 prepared faults (P06 to P30, P32, P18b, SIMW, SIMC, R06, R13b, R14b, R15, R18, P19, P20) were never planted.** **Closed:** their definitions survive in the scratchpad (`S/rvH-b-tools/plants.json`); each is planted on the final tree in the fault table below, with its anchor brought to the final code where the code moved.
- **Finding 10: CP01 (a pass-over not a skip) stays missed.** **Argued, as the caps' commit argued it:** a pass-over is followed in every search of the suite by the cap's stop (a skip) or a cut-off, and its harmful shape (a pass-over, then the generator exhausted, at a node claiming EXACT or UPPER) needs a capped node whose bound reads a capture that is no legal turn (the review's construction: a pinned piece's capture), which no position built here holds. `check_h_nodes` would fail the claim if a search reached it ("exact after a skipped turn" does not, since the fault clears the flag; the claim's check against the reference does when the unsearched turn is better). It is in the fault table, missed and argued.
- **Finding 11: the suite's cost past "about 300 s" and the sanitisers unmeasured.** Measured on the final tree: "The suite under the sanitisers" and ruling 15.

**The review's faults no case failed, planted again** on this commit's tree (each alone in the builders' copy `S/wt-b5`, Release, Apple clang 15.0.0, the named case run; every file restored byte for byte, its SHA-256 compared; 14 December 2026). D04 and D17 are caught by the second review of commits 4 and 5's closing (above):

| Fault | What was planted | Caught by |
| --- | --- | --- |
| D08 | The stop ignores a quiet move on an optional board | `heuristics_late_move_caps_the_guard_the_defaults_a_band_and_no_candidate_limit` ("a turn that captures and plays a quiet move on an optional board taken past the late-move cap") |
| D09 | A restored child cuts on an entry of the reduced depth | `heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores` ("a restored node cut by an entry shallower than the depth it restored") |
| D10 | The full-depth search again after a shallower fail-high: its cut-short result taken, the loop gone on | `heuristics_late_move_reductions_restored_searched_again_typed_and_cut_short` ("a turn whose search was cut short, and a later turn searched after it") |
| D11 | A FULL reduced result inside the window not searched again with the full window | the same ("a reduced turn's full-depth result inside the window not searched again with (-beta, -a)") |
| D12 | The reduced search with the window (-beta, -a) | the same ("a turn reduced with the window (-32257, -32253), not (-a - 1, -a)") |
| D16 | Board-rank pruning's mate guard dropped (RK05) | `heuristics_board_rank_pruning_skips_withheld_by_the_guard_and_the_threat_and_at_its_defaults` ("a turn weighed by rank (sum 19, bar 4, 1 searched, best -32251) skipped") |
| D18v | `rank()` scores a sub-move live and counts its killer hit (D18 on the fixed `rank()`) | `heuristics_board_rank_a_sub_moves_rank_is_the_options_of_its_board_scored_strictly_higher` ("rank() counted a killer hit") |
| F8 | `rank()` reads the live score, not the recorded one (finding 8 replanted) | the same ("a rank moved with history after the generator was built: 12, 1 before") |
| CP12 | The stop not reading a hinted sub-move left (an earlier builder's fault, missed on the null move's tree when planted again) | `heuristics_late_move_caps_the_guard_the_defaults_a_band_and_no_candidate_limit` (the stop's reading: "the late-move cap stopped where its bound read a hinted sub-move ...") |

CP12 was caught at the caps' commit by the band part's count of pass-overs; on the null move's tree, planted again, it was missed (that part's pass-overs fell from 6 to 1 under it, not to 0). The cap's stop now reports what the bound read (`NodeReport::cap_stop_reading`), and `check_h_nodes` holds every stop to the design's rule.

## Late-move caps

**Its switch is off by default** (`SearchOptions::late_move_caps`), and the piece's last commit turns it on with the other seven (the ninth delegate's decision). No pin moved in its commit.

**What it does, in the spec's words** (§6.1 step 8): "late-move caps (20 / 32 / 44 / 56 quiet turns at d = 1 / 2 / 3 / 4, × 4 at PV nodes; none from d = 5)". §6.3: "While a node's best score is a mated score, nothing is skipped".

**How the code does it** (`src/search.cpp`, `Search::node`; the header comment's "Late turns" and "Late-move caps"):

- **The cap of a node** is `late_move_cap_of(options, ply, pv, d)`: `late_move_cap[d − 1]` at d = 1 to 4, `late_move_cap_pv_factor` times that at a PV node, 0 (none) at the root (5.5: "At the root: every legal turn", the design's ruling), from d = 5 and with the switch off. The d read is the depth the node searches at (one less at an IIR node, the restored one at a child that restored). It is computed after the hint, so that a node the hint cut off has none to reach.
- **The quiet turns counted** are those the node took into its tally, the replayed hint among them when it is quiet (`NodeReport::quiet_searched`); a turn is QUIET when none of its sub-moves captures or promotes, read from its moves.
- **At the cap**, the mate guard not holding (a turn searched and the best no mated score), the node reads `layout.read(bound())` before each pull when `bound()` is an exact integer: while it shows a hinted sub-move may be left, or a capture with no quiet move on an optional board, the node pulls, searches a turn that is not quiet and PASSES OVER a quiet one (a skip, `cap_skips`); otherwise it STOPS (`NodeEnd::LateMoveCap`, a skip, counted once in `cap_skips`). Where the guard holds the quiet turn is searched (`caps_withheld_by_guard`). The header comment proves that the stop leaves no turn but quiet ones and quiet-on-optional ones (WHAT A SUM TELLS: a sum with no hinted sub-move and no capture bounds every turn left). Capped implies skipped, so the node returns LOWER or NONE and never proves a loss.
- **What a depth-1 search does with the caps on (NM16's mates in one at depth one).** At depth 1 the root is the one node of the main search, and the root is exempt: the caps change nothing at depth 1, node for node, whatever their numbers. So a quiet mating turn at the root is searched however late the generator orders it, and a depth-1 search finds every mate in one it found before. Below the root, a node of depth 1 in a deeper search can pass a quiet mate in one over once its cap is reached; that is a skip (the node returns LOWER or NONE, so its parent proves nothing from it), never a false claim. `heuristics_late_move_caps_a_depth_one_search_is_unchanged` holds the first statement on the honesty sweep's 83 positions (every cap 1, quiescence 2 and 0: 166 searches equal, outcome and every counter, 7 proven wins among them). This is the finding NM16 asked for: the caps cannot cost a depth-one search its mate in one.
- **The report** (`NodeReport`): `quiet_searched`, `cap`, `cap_reached`, `cap_skips`, `caps_withheld`, and `turns`, the turns the node took into its tally in order (filled only when a hook reads the reports), which `check_h_nodes` reads to count the quiet turns itself.

**Figures for scale** (the caps on against off, WITH HISTORY, KILLERS, REVERSE FUTILITY AND IIR ON in both arms, every other switch off; the bench's 24 positions, the bootstrap net, to depth 4 and 6 under a cap of 200,000 nodes and to the bench's limit of 5,000 nodes; builder 3's program extended with the late turns' counters, `S/h4/b4/meas/`; thread CPU seconds; Apple clang 15.0.0, Release; nothing tuned):

| | With the caps | Without |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 15 | 14 |
| Nodes to depth 4, the 14 complete in both | 31,834 | 38,599 |
| Positions complete at depth 6 (of 24) | 12 | 12 |
| Nodes to depth 6, the 12 complete in both | 405,706 | 464,709 |
| Thread CPU seconds to depth 6 for them | 171.19 | 174.59 |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 85 | 82 |
| `caps_reached` (every search of the three) | 14,669 | 0 |
| `cap_skips` | 1,175,970 | 0 |
| `caps_withheld_by_guard` | 589 | 0 |
| Same root turn at depth 4, of the 14 complete in both | 13 | |
| Mean absolute difference of exact root values at depth 4 (13 roots) | 15.8 | |
| Proven wins or losses at depth 4 | 1 | 1 |
| First-turn cut-off share (nodes of the main search, depth-4 searches) | 0.880 | 0.746 |
| `generators_built` | 1,089,565 | 945,857 |
| `generators_stopped_by_nodes` | **652** | 419 |
| `detector_calls` | **519** | 337 |
| `detector_stopped_by_nodes` | 117 | 120 |

(Load averages 11 to 23 at the run's ends, the machine shared with the session's runs; the arm without the caps reproduces IIR's arm exactly in every count.) The 1,175,970 cap skips are mostly the stops' one each and the passed-over turns of the wide positions' capped trees; one root turn of the 14 changed (Misc - Timeline Strategos at depth 4 reads 607 against 401). Misc - Timeline Formations completes depth 4 with the caps (11,247 nodes) and does not without them.

**For the owner: with the caps on (history, killers, reverse futility and IIR on in both arms), generators stopped by their node budget rise from 419 to 652 and detector calls from 337 to 519** (stopped detector calls fall, 120 to 117). The rise is at Misc - Timeline Strategos (14 to 204 stopped generators) and Misc - Timeline Formations (16 to 72), both left at the cap of 200,000 nodes at depth 6 in both arms: with the caps the same node budget reaches more of those trees' nodes, and more of them hold generators that their budget stops. Nothing is tuned for it.

**The tests** (`tests/test_search_heuristics.cpp`; no case's hold rests on a default: each sets the switch in `SearchOptions`):

| Case | What it holds |
| --- | --- |
| `heuristics_late_move_caps_where_they_apply_and_how_many` | `late_move_cap_of` over 34 conditions: depths 0 to 6 at a node, at a PV node (× 4), at the root and at the root as a PV node; the switch off; each of the four numbers and the factor at their ends (1, 1,000,000, 1,000) |
| `heuristics_late_move_caps_a_depth_one_search_is_unchanged` | See above (NM16) |
| `heuristics_late_move_caps_the_guard_the_defaults_a_band_and_no_candidate_limit` | The design's (b), and the stop and pass-over with a band hint and with the candidate limit off; every node held by `check_h_nodes` (every cap 1, deepening off, depth 3 on the mate in one and the mate in one beside optional boards under quiescence 2 and 0: 176 nodes capped, caps at depths 1 and 2, the guard at work at 2 nodes, each of which then proved its loss; the default caps on `wide_position(3, 1, 5)` at depth 2: 29 nodes capped at depth 1, 29 stops; every cap 1 with deepening on, the limit off, hints to the band and replayed, on the two tempting positions: 158 capped, 31 with a band hint, 6 that passed a turn over, 156 stops, 4 that searched a capture past the cap, 2 of them with no band hint; 1,604 claims held) |
| `heuristics_history_killers_reverse_futility_iir_and_caps_are_the_caps_commits_search_node_for_node` | The chain digest: history, killers, reverse futility, IIR (`iir_min_depth` 2) and the caps at their defaults on the 82 positions under quiescence 2 and 0 at IIR's chain depths: 57 quiet turns the caps left. The four earlier digests (every switch off, history alone, history and killers, with reverse futility, with IIR) reproduced with the caps off |
| The honesty sweep (default case) | Two rows to depth 2 over `deep_positions()`: every cap 1 under quiescence 2 (19 cap skips; 2,369 claims and 783 stored claims held, 184 of the main search) and under quiescence 0 with the limit off (42 cap skips; 1,208 claims and 214 stored, 1,422 of the main search); a long row under quiescence 4; the every-switch-on row now also requires `cap_skips` above 0 |
| `check_h_nodes` | At every node of the main search: the turns reported taken equal the turns searched; the quiet turns counted equal the quiet turns among them (the suite's own test of quiet); a cap, wherever one is reported, equal to the design's (written out again: `cap_here`); no more quiet turns searched than the cap and the turns the guard kept; a cap reached only at the cap; a turn the cap left only at a node that skipped; a stop counted; no cap at a q-node or a node not entered; `LateMoveCap` among the ends that must skip |

The design's (b) asked for a built position where the defender's escape is a quiet turn ordered after its first. The probe over the honesty sweep's depth-three positions found the guard at work at two nodes of "a mate in one beside optional boards" under quiescence 2, each with every turn mated: there the guard kept the cap from every quiet turn past the first, the node searched them all and PROVED ITS LOSS, true of the reference; no node in those positions escaped (a best then no mated score). The case requires the guard's work and the proven loss it keeps, and a node the cap skipped a turn of never proving a loss; it prints the escapes. A departure, with its alternative under "Rulings needed".

**Faults planted** (each alone, Release, the named cases run, every file restored byte for byte and its SHA-256 compared):

| Fault | What was planted | Caught by |
| --- | --- | --- |
| CP01 | A pass-over at the cap not a skip (`skipped` not set) | MISSED: equivalent on every search of the suite; see below |
| CP02 | The cap's stop not a skip | `heuristics_late_move_caps_the_guard_the_defaults_a_band_and_no_candidate_limit` (check_h_nodes: "pulling ended early without a skipped turn") |
| CP03 | The cap applied under the mate guard | the same ("guard.withheld > 0") |
| CP04 | A cap at the root | `heuristics_late_move_caps_where_they_apply_and_how_many` ("depth 1 at the root: 20, not 0") |
| CP05 | The cap counting captures (every turn counted as quiet) | the guard case (check_h_nodes: "1 quiet turns counted, 0 taken") |
| CP06 | The PV factor not applied | the where case ("depth 1 at a PV node: 20, not 80") |
| CP07 | A cap at depth 5 | the where case ("depth 5: 56, not 0") |
| CP08 | The caps' default left on | `heuristics_options_every_switch_off_and_every_number_its_default_and_range` |
| CP09 | `late_move_caps` left out of the tag | `heuristics_the_tag_holds_every_switch_and_every_number_by_name` |
| CP10 | `late_move_cap`'s numbers left out of the tag | the tag case ("late_move_cap[0]: the tag does not hold it") |
| CP11 | The range check of `late_move_cap` missing | the options case |
| CP12 | The stop not reading a hinted sub-move left | the guard case ("band.passed_over > 0") |
| CP13 | The stop not reading a capture left | the guard case ("band.captures_unhinted > 0"), after the case gained the count of captures searched past the cap; first MISSED (a stop that leaves captures unsearched is still a skip: weaker, never false) |
| CP14 | The replayed hint not counted among the quiet turns | the guard case ("4 quiet turns counted, 5 taken") |
| CP15 | The switch not read | the where case ("the switch off: 20, not 0") |
| CP16 | A pass-over counted as a quiet turn searched | the guard case ("2 quiet turns counted, 1 taken") |

**CP01, argued.** A pass-over happens only while the generator's bound shows a hinted sub-move or a capture left; in every search of the suite each node that passed a quiet turn over went on to the cap's stop, which sets the skip itself, or to a cut-off, which returns a LOWER bound whatever the skip says (the full default suite ran with the fault planted and no case failed, and `check_h_nodes` fails any node whose cap left a turn without a skip). A node that passes a quiet turn over and then finds its generator exhausted would need every turn after the passed one to be a capture or a hinted turn, which the order of sums (captures and hinted turns before quiet ones) makes possible only under a loose bound. No such node was met. The alternative, a built position with that shape, is left open.

**Its checks** (Release, Apple clang 15.0.0, load 7 to 23): Fractal's suites "total 475 0 0" (24 suites; the heuristics suite 29 default cases and 2 long; the three inventories recorded again by their own commands: 475 passed; thread-threads 147 passed, 328 skipped; thread-rest 214 passed, 261 skipped; the split check "475 cases held"); t5d-tests "29 suites as recorded"; provenance "0 failing"; check_docs "0 problem(s)"; copy_check "0 match(es) to settle, 3 waived"; check_search_calls "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", OK; shadow_check "shadow warnings: 0"; the workflow file parses and equals `f05be36`'s. The pins, each unchanged: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off` and the defaults), "findings: 0" and "checksum as expected" each; the bench 15630643317106850130 "as pinned"; the short run 15889321310518509463 "as pinned". With `--switches history,killers,reverse_futility,iir,late_move_caps`: 3953747515176712902 on CI's parameters and 7471038124175391987 at 10,000 nodes, "findings: 0" each (figures, not pins).

## Late-move reductions

**Its switch is off by default** (`SearchOptions::lmr`), and the piece's last commit turns it on with the other seven (the ninth delegate's decision). No pin moved in its commit.

**What it does, in the spec's words** (§6.1 step 8): late-move reductions, with the design's numbers (section 8, the fourth delegate's starting values): `lmr_min_depth` 3, `lmr_after` 4, `lmr_r` 1; at `lmr_deep_depth` 6 after `lmr_deep_after` 12 turns, `lmr_deep_r` 2; `lmr_pv_less` 1 less at a PV node.

**How the code does it** (`late_move_reduction()`, `Search::node`; the header comment's "Late-move reductions" and "The mate threat"):

- **Which turn**: a quiet turn that is not the node's first, at a node of depth d ≥ `lmr_min_depth` (the root and PV nodes included), once `lmr_after` turns have been searched there (the replayed hint among them), PVS on, not under the mate guard and not where the mate threat is set. r = `lmr_r`, or `lmr_deep_r` at d ≥ `lmr_deep_depth` once `lmr_deep_after` turns are searched; `lmr_pv_less` less at a PV node, never below 0. The reduced depth max(d − 1 − r, 1); where that is not below d − 1 (r = 0 among them) the turn is not reduced.
- **How**: the null window (−a − 1, −a), the child asked (`NodeAsk`) to restore d − 1 if in check, which it learns after the probe and before any table cut (built by the machinery's commit; first exercised here: 21 children restored in the built case). The child's result depth is read at once: of d − 1 or more (restored, or a deep enough entry), it is a full-depth null-window result and PVS's rule follows; shallower and above alpha, the turn is searched again at d − 1 with the null window (`lmr_researches`), then as PVS does; shallower and at most alpha, the take rule types it by `as_shallower`.
- **Cut short**: when the node limit or the stop predicate cuts the reduced search or its search again at d − 1 short, nothing of the turn is taken and the node is cut short as by a first search cut short; when PVS's (−beta, −a) search is cut short after a full-depth null-window result, that result is taken as before. `check_h_nodes`' grouping of a node's children takes the report before the last one in that case (the one before PVS's cut-short search), which for PVS alone is the first, as before.
- **The mate threat** is read here and by board-rank pruning; the null move's commit sets it. Until then a test sets it through `SearchSeams::mate_threat` (called once at each node below the root that searches, after reverse futility and before the hint, with the state, ply and depth). FOR THE NULL MOVE'S BUILDER: set `rep.mate_threat = true` where the null child proves a win for the opponent, at the same place, keeping the seam's `||`; `late_move_reduction()` and the rank rule read `rep.mate_threat` and nothing else.
- **At the defaults a PV node reduces nothing below `lmr_deep_depth`**: r = 1 less `lmr_pv_less` 1 is 0. So the root and the principal line are never reduced until d ≥ 6 with 12 turns searched (r = 2 − 1). That is what the starting values say; nothing is tuned. The sweep's rows and the chain digest set `lmr_pv_less` 0 so that a root of depth 3, a PV node, reduces.
- **A count the caps' commit missed**: the turn a node takes when PVS's search again is cut short was not counted among its quiet turns searched (it is the node's last turn; nothing read the count after it). The reductions' node-limit searches showed it ("1 quiet turns counted, 2 taken"); it is counted from this commit on. No search, count or claim changed.

**Figures for scale** (the reductions on against off, WITH HISTORY, KILLERS, REVERSE FUTILITY, IIR AND THE LATE-MOVE CAPS ON in both arms, every number at its default; the bench's 24 positions, as for the caps; thread CPU seconds; Apple clang 15.0.0, Release; nothing tuned):

(Added in board-rank pruning's commit: the measurement ran beside this commit's checks.)

| | With the reductions | Without |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 15 | 15 |
| Nodes to depth 4, the 15 complete in both | 43,910 | 43,081 |
| Positions complete at depth 6 (of 24) | 13 | 12 |
| Nodes to depth 6, the 12 complete in both | 157,859 | 405,706 |
| Thread CPU seconds to depth 6 for them | 150.98 | 170.72 |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 88 | 85 |
| `lmr_reductions` (every search of the three) | 16,954 | 0 |
| `lmr_reductions_deep` | 135 | 0 |
| `lmr_researches` (searched again after a shallower result above alpha: 6.5% of the reductions) | 1,109 | 0 |
| `lmr_restored` (children in check: 0.4%) | 76 | 0 |
| Same root turn at depth 4, of the 15 complete in both | 15 | |
| Mean absolute difference of exact root values at depth 4 (14 roots) | 0.0 | |
| Proven wins or losses at depth 4 | 1 | 1 |
| `generators_built` | 992,205 | 1,089,565 |
| `generators_stopped_by_nodes` | 534 | 652 |
| `detector_calls` | 390 | 519 |
| `detector_stopped_by_nodes` | 117 | 117 |

(Load averages 11 to 26 at the run's ends; the run was paused by hand (SIGSTOP) for about an hour so that no more than two long runs went at once, which thread CPU seconds do not count; the arm without the reductions reproduces the caps' arm exactly in every count.) At depth 4 the reductions change little (a reduction needs a node of depth 3 that is no PV node, so a root of depth 4 or more); at depth 6 they cut the nodes of the 12 positions complete in both by 61%, with the same root turns at depth 4. Stopped generators and detector calls fall (Misc - Timeline Strategos 204 to 78 stopped generators); nothing rises, so nothing is reported for the owner under amendment 1's item B.7.

**The tests** (no case's hold rests on a default):

| Case | What it holds |
| --- | --- |
| `heuristics_late_move_reductions_where_they_apply_and_how_deep` | `late_move_reduction` over 31 conditions: depths 1 to 8 after 4 and after 12 turns at the defaults (the deeper reduction from depth 6), `lmr_after`'s and `lmr_deep_after`'s edges, a PV node (r 1 less 1 is no reduction; the deeper reduction less 1), the first turn, a capture, the guard, the threat, the switch, PVS off, and far from the defaults (r 8 to the floor of 1, the deeper reduction from depth 3 after 2, r 0); `lmr_min_depth` 2 refused |
| `heuristics_late_move_reductions_restored_searched_again_typed_and_cut_short` | The design's (e) and (f) and the CUT SHORT rule, deepening off: `lmr_after` 1 and `lmr_pv_less` 0 on the mates in one (depth 3, quiescence 2 and 0), the tempting root and Focused - Just Pawns' start (depth 4): 238 reductions, 21 children restored in check, 22 turns searched again at full depth, 195 results typed by `as_shallower`; the defaults on Just Pawns at depth 4: 11 reductions; `lmr_after` 1 under node limits of 40 to 1,280 nodes: 111 reductions, 3 nodes cut short in a reduced turn; the mate threat set through the seam at every node below the root (depth 4): 57 reductions below the root without it, 0 with it at 421 nodes; 4,008 claims held |
| `heuristics_history_killers_reverse_futility_iir_caps_and_reductions_are_the_reductions_commits_search_node_for_node` | The chain digest: every device built so far on, the reductions at their defaults but `lmr_pv_less` 0, on the 82 positions under quiescence 2 and 0: 541 turns reduced. The caps' digest and every earlier one reproduced with the reductions off |
| The honesty sweep (default case) | Two rows to depth 3 over the depth-three positions: r 1 (`lmr_pv_less` 0) under quiescence 2 (214 reductions, 209 deep, 11 searched again; 3,192 claims and 935 stored claims held, 392 of the main search; 193 results typed as shallower) and r 8 under quiescence 0 (213 reductions; 32,609 claims and 733 stored, 33,342 of the main search); a long row under quiescence 4; the every-switch-on row of depth 3 now also requires reductions (299; `all_on_far` sets `lmr_pv_less` 0). A row under quiescence 0 with the limit off was tried and dropped: the reference's trees reached 337,845 nodes |
| `check_h_nodes` | Each reduced turn, turn by turn from the node's children's reports: the switch and PVS on, not the first turn, after `lmr_after` turns, not under the guard (the best of the turns taken before it, typed by the take rule, not mated), not under the threat, at a depth of `lmr_min_depth` or more, to the depth the rules give and asked to restore d − 1, its moves quiet (the suite's own test), and searched again at d − 1 when its shallower result passed alpha; the reductions counted equal the children asked to restore; no reduction at a q-node, a table cut or a node not entered |

The design's (g), a reduced child that proves a win at the reduced depth (its half kept as a proven LOWER bound): no search probed met one. In the positions built so far a mate below the root needs a defender that cannot leave its board for the past, and every board after a timeline's first lets a piece travel to an earlier one; the probe's back-rank positions (a rook leaving the last rank, the mate a capture) gave none. The count is printed with the loss half (0 and 0). The design's (h) (quiescence 4, a capture line beside a quiet mate in one, through a reduction and through an IIR node) is not built, for the same reason; `heuristics_as_shallower_and_the_take_rule_over_every_kind_of_result` holds `as_shallower` to the design's words and catches "proven if a mate score" (LR02). The design's (j) (the deep reduction at its defaults from a root of depth 6) is not built: Very Small's start at depth 4 with deepening off alone took 7,437 nodes under the reductions' defaults; the deep reduction far from its defaults fires in the sweep (209 deep reductions at depth 3). All three are under "Rulings needed".

**Faults planted** (each alone, Release, the named cases run, every file restored byte for byte and its SHA-256 compared):

(Added in board-rank pruning's commit: the faults ran beside this commit's checks; LR05b and LR12b ran on board-rank pruning's tree, whose reductions are this commit's.)

| Fault | What was planted | Caught by |
| --- | --- | --- |
| LR01 | A reduced result taken as proven (its depth read as the unreduced one) | `heuristics_late_move_reductions_restored_searched_again_typed_and_cut_short` (check_h_nodes, the first review's F3: "0 results typed as shallower, its children's reports show 24") |
| LR02 | A reduced EXACT mate taken as proven EXACT (`as_shallower` keeps a proven mate whole: the design's (h) fault) | `heuristics_as_shallower_and_the_take_rule_over_every_kind_of_result` |
| LR03 | The first turn reduced (the test `searched == 0` dropped) | MISSED: equivalent. `lmr_after` is 1 or more (its range), so no turn is reduced before one has been searched, and the guard ("no turn searched") holds there too |
| LR04 | A capture reduced | `heuristics_late_move_reductions_where_they_apply_and_how_deep` ("a turn that is not quiet: 3, not -1") |
| LR05 | A reduction under the mate guard (in `late_move_reduction`) | the where case ("the mate guard") |
| LR05b | The mate guard not passed at the node (best mated read as no guard) | the built case (check_h_nodes, the guard recomputed from the children: "a turn reduced under the mate guard" at the tempting root, depth 4) |
| LR06 | Not searched again after a shallower result passed alpha | the reductions' built case (check_h_nodes: "a reduced turn whose shallower result passed alpha not searched again at full depth") |
| LR07 | A child in check left reduced (no request to restore) | the built case ("27 turns reduced, its children's reports show 0") |
| LR08 | A restored child reporting the reduced depth (the first review's R17) | the built case ("a restored node whose result is not of more than the reduced depth") |
| LR09 | The result-depth member left stale: kMaxPly on every return of `node()` (R15) | the built case ("0 results typed as shallower, its children's reports show 24") |
| LR10 | The reduced result taken when its search again is cut short | the built case, under node limits ("5 quiet turns counted, 6 taken") |
| LR11 | A reduced child of depth 0 | the where case ("r 8 at depth 3 after one turn: depth 1: 0, not 1") |
| LR12 | The mate threat ignored by reductions (in `late_move_reduction`) | the where case ("the mate threat") |
| LR12b | The mate threat not passed at the node | the built case, through the seam (check_h_nodes: "a turn reduced where the mate threat is set") |
| LR13 | The reductions' default left on | `heuristics_options_every_switch_off_and_every_number_its_default_and_range` |
| LR14 | `take()` ignores `taken_result` (R06) | `heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores`, the DEFAULT honesty case: "a false claim at the depth of its result: exact 502 against 662" at a root of depth 3 |
| LR15 | `r_depth` not updated after PVS's search again (R18) | MISSED: equivalent. PVS's search again is at d − 1, the depth needed, and every node returns a result of at least the depth asked; the result before it was a full-depth one too, so the take rule takes either whole |
| LR16 | `lmr` left out of the tag | `heuristics_the_tag_holds_every_switch_and_every_number_by_name` |
| LR17 | `lmr_r` left out of the tag | the tag case |
| LR18 | A PV node's reduction not lessened | the where case ("a PV node: r 1 less 1 is 0, not reduced: 3, not -1") |
| LR19 | The deeper reduction never taken | the where case ("depth 6, 12 searched: 4, not 3 deep") |
| LR20 | The switch not read | the where case ("the switch off") |

The first review's rows left for this commit (handover 2b): R06 (LR14), R15 (LR09), R17 (LR08) caught; R18 (LR15) equivalent, argued; T01 and T03 were not planted again (the count of typed results and the restore depth: LR01, LR09 and LR08 fail on the same checks).

**Its checks** (Release, Apple clang 15.0.0, load 9 to 25): Fractal's suites "total 478 0 0" (24 suites; the heuristics suite 32 default cases and 2 long; the three inventories recorded again by their own commands: 478 passed; thread-threads 147 passed, 331 skipped; thread-rest 214 passed, 264 skipped; the split check "478 cases held"); t5d-tests "29 suites as recorded"; provenance "0 failing"; check_docs "0 problem(s)"; copy_check "0 match(es) to settle, 3 waived"; check_search_calls "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", OK; shadow_check "shadow warnings: 0"; the workflow file parses and equals `f05be36`'s. The pins, each unchanged, as in the caps' commit (10077710911993804378, 1885327506247645378, 15845254965699778106 twice, "findings: 0" and "checksum as expected"; the bench 15630643317106850130 and the short run 15889321310518509463 "as pinned"). With `--switches history,killers,reverse_futility,iir,late_move_caps,lmr`: 3953747515176712902 on CI's parameters and 7471038124175391987 at 10,000 nodes, "findings: 0", the caps' figures exactly: the search check searches to depth 2, where no node has the depth 3 a reduction needs (figures, not pins).

## Board-rank pruning

**Its switch is off by default** (`SearchOptions::rank_pruning`), and the piece's last commit turns it on with the other seven (the ninth delegate's decision). No pin moved in its commit.

**What it does, in the spec's words** (§6.1 step 8): board-rank pruning after 12 turns, a turn skipped when the ranks of its moves sum to (6 + d) × boards or more; the design's reading (section 6): at a node that is no PV node and not the root, after `rank_after` (12) turns searched there, not under the mate guard or the mate threat, a quiet turn of `rank_min_moves` (2) or more sub-moves is skipped (a skip) when the sum of its sub-moves' ranks is at least (`rank_base` (6) + d) × its sub-moves.

**How the code does it** (`Search::node`, `OptionScorer::record_scores`, `::rank`, `::recorded`; the header comment's "Board-rank pruning"):

- **The rank**: a sub-move's rank is the number of options on the board it leaves that scored strictly higher under the node's scorer, leaving the board and the arrivals on it among the options; a jump is one sub-move, ranked on the board it leaves (the design's ruling). At a node where the rule may apply (the switch on, not the root, no PV node) the scorer is told to record: each score the generator asks of it (`leave`, `move`) is kept by the board of its axis, sorted on the first rank asked, and a rank is one binary search (`std::upper_bound`); the sub-move's own score is the one the generator was given on the board it leaves (ruling 19), which the scorer keeps sorted by a key of the move, every member `Move`'s `==` compares, so that it too is found by one binary search (`std::lower_bound`; the last reviews, E1's F5); a sub-move the record does not hold is scored by `move_score`, with no killer hit counted.
- **What was found in the copied generator** (engine/src/hypercuboid.cpp, read only, `start_best_first` and the constructor of `TurnGenerator`): the generator builds its axes first (`build()`); if its budget stops it there, it returns before asking any score and queues nothing, so it yields no turn. Otherwise it asks the scorer for every value of every axis once, in one loop with no budget test inside it, and only then queues its first box. So a scorer's record holds every option of every playable board or none. The design's case "a scorer whose generator stopped during its construction recorded an incomplete set" cannot occur; the node still skips nothing by rank when the record is empty (`recorded()`), which is the one state a stop leaves, and the generator then yields no turn to skip. A scorer that throws (the seams' failing generator) destroys the generator before any turn.
- **The skip**: before a pulled turn is searched (after the hint's copy, the candidate tests and the cap), when the node has searched `rank_after` turns or more, the turn is quiet with `rank_min_moves` sub-moves or more and its ranks sum to the bar: it is skipped (`rank_skips`), unless no turn has been searched, the best is a mated score, or the mate threat is set (`rank_withheld`; the turn is searched).
- **The report**: `rank_skips`, `rank_withheld`, and, for a hook, the skipped turns' moves and rank sums.

**Figures for scale** (rank pruning on against off, WITH EVERY EARLIER DEVICE ON in both arms (history, killers, reverse futility, IIR, the caps, the reductions), every number at its default; the bench's 24 positions, as before; thread CPU seconds; Apple clang 15.0.0, Release; nothing tuned):

| | With rank pruning | Without |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 15 | 15 |
| Nodes to depth 4, the 15 complete in both | 44,132 | 43,910 |
| Positions complete at depth 6 (of 24) | 13 | 13 |
| Nodes to depth 6, the 13 complete in both | 243,975 | 244,452 |
| Thread CPU seconds to depth 6 for them | 163.54 | 165.83 |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 88 | 88 |
| `rank_skips` (every search of the three) | 17,659 | 0 |
| `rank_withheld` (all at Misc - Timeline Strategos: the mate guard) | 2,310 | 0 |
| Same root turn at depth 4, of the 15 complete in both | 15 | |
| Mean absolute difference of exact root values at depth 4 (14 roots) | 0.0 | |
| Proven wins or losses at depth 4 | 1 | 1 |
| `generators_built` | 998,456 | 992,205 |
| `generators_stopped_by_nodes` | 462 | 534 |
| `detector_calls` | 322 | 390 |
| `detector_stopped_by_nodes` | 117 | 117 |

(Load averages 13 to 27 at the run's ends; the arm without rank pruning reproduces the reductions' arm exactly in every count.) At the defaults the rule meets few turns: a quiet turn of two sub-moves or more after 12 turns, at a node that is no PV node; its skips fall mostly in the wide positions (Misc - Timeline Strategos's stopped generators fall from 78 to 8). Misc - Timeline Formations' stopped generators rise by one (86 to 87), at the cap of 200,000 nodes in both arms; stopped detector calls do not rise. Reported for the owner under amendment 1's item B.7: one more stopped generator, at one position, nothing tuned.

**The tests**:

| Case | What it holds |
| --- | --- |
| `heuristics_board_rank_a_sub_moves_rank_is_the_options_of_its_board_scored_strictly_higher` | On five positions of one to four boards, the main scorer with no order and with history and killers: given to a generator through a scorer of the test's own that records every score asked, each sub-move of the first 60 turns ranked as the count of its board's options scored strictly higher (372 turns, 851 sub-moves ranked, 494 of them above 0); a scorer no generator asked records nothing and ranks 0; a generator of budget 1 on `wide_position(3, 1, 5)` asked no score |
| `heuristics_board_rank_pruning_skips_withheld_by_the_guard_and_the_threat_and_at_its_defaults` | Every switch off but rank pruning, on two wide positions and the two positions with optional boards: `rank_after` 0 and `rank_base` 0 at depth 2 under quiescence 2 and 0 (the limit off); the defaults at depth 3; the mate threat through the seam: 464 turns skipped by rank far from the defaults (none kept by the guard: no node of these searches met the rule with its best mated or before its first turn); 6,749 at the defaults on `wide_position(2, 0, 5)` at depth 3; with the threat set, none skipped and 56 kept; 9,274 claims held. Quiescence 2 with the limit off on these positions cost 628 user seconds in Release and was dropped from the case (the sweep holds it) |
| `heuristics_every_device_but_the_null_move_is_the_rank_commits_search_node_for_node` | The chain digest: every device but the null move on (rank pruning at its defaults) on the 82 positions under quiescence 2 and 0: 572 turns met the rank rule. Every earlier digest reproduced with rank pruning off |
| The honesty sweep (default case) | Two rows to depth 2 with `rank_after` 0 and `rank_base` 0: quiescence 2 and 0, each with the candidate limit off (with it on no turn of two sub-moves met the rule), over the sweep's depth-2 positions with "wide_position(2, 0, 5)" appended to `h_positions()` and `deep_positions()` (index 11, added by name to a sanitiser build's sample; not to the depth-three list): 56 skips each; 3,242 claims and 1,177 stored claims held under quiescence 2 (228 of the main search), 1,646 and 237 under quiescence 0 (1,883); a long row under quiescence 4 |
| `check_h_nodes` | Each turn skipped by rank: the switch on, not at a q-node, the root or a PV node, the node skipped, no mate threat, at least `rank_after` turns (and one) searched, the turns and sums reported, each turn quiet (the suite's own test), of `rank_min_moves` sub-moves or more, its sum at least (`rank_base` + d) × its sub-moves |

**Faults planted** (each alone, Release, every file restored byte for byte and its SHA-256 compared):

| Fault | What was planted | Caught by |
| --- | --- | --- |
| RK01 | Board-rank pruning at a PV node | `heuristics_board_rank_pruning_skips_withheld_by_the_guard_and_the_threat_and_at_its_defaults` (check_h_nodes: "board-rank pruning at a q-node, the root or a PV node") |
| RK02 | A one-move turn skipped (`rank_min_moves` not read) | the pruning case ("a turn of 1 sub-moves skipped by rank") |
| RK03 | Ranks counted from below | `heuristics_board_rank_a_sub_moves_rank_is_the_options_of_its_board_scored_strictly_higher` ("a sub-move ranked 7, 0 options of its board scored higher") |
| RK04 | The mate threat ignored by board-rank pruning | the pruning case, through the seam ("a turn skipped by rank where the mate threat is set") |
| RK05 | Board-rank pruning under the mate guard | MISSED: no node of the suite's searches meets the rule with its best mated or before its first turn (the pruning case prints 0 kept by the guard), so the fault changes none of them. The bench's positions do meet it: 2,310 turns kept by the guard, all at Misc - Timeline Strategos (figures above), whose search to depth 4 takes 6,757 nodes. The alternative, a case on that position, is the first thing to build next |
| RK06 | Board-rank pruning at the root (`ply > 0` dropped) | MISSED: equivalent in the suite. The rule also requires a node that is no PV node, and the root's window is wider than one in every search but one whose aspiration window has width one or less (an `aspiration_delta` of 0), which no case sets |
| RK07 | `rank_after` not read | `heuristics_every_device_but_the_null_move_is_the_rank_commits_search_node_for_node` (the chain digest) |
| RK08 | The bar without the depth (`rank_base` x sub-moves) | the pruning case ("a turn skipped by rank whose ranks sum to 0, below 2") |
| RK09 | Board-rank pruning's default left on | `heuristics_options_every_switch_off_and_every_number_its_default_and_range` |
| RK10 | `rank_pruning` left out of the tag | `heuristics_the_tag_holds_every_switch_and_every_number_by_name` |
| RK11 | `rank_base` left out of the tag | the tag case |
| RK12 | A turn skipped by rank not a skip | the pruning case ("a turn skipped by rank at a node that did not skip") |
| RK13 | A capture skipped by rank (quiet not read) | the pruning case ("a turn skipped by rank that is not quiet") |
| RK14 | The switch not read | `heuristics_history_killers_reverse_futility_and_iir_are_the_iir_commits_search_node_for_node` (an earlier chain digest, with rank pruning off) |
| RK15 | A sub-move ranked on the board it arrives on | the rank case ("a sub-move ranked 0, 1 options of its board scored higher") |

**Its checks** (Release, Apple clang 15.0.0, load 10 to 27): Fractal's suites "total 481 0 0" (24 suites; the heuristics suite 35 default cases and 2 long; the three inventories recorded again by their own commands: 481 passed; thread-threads 147 passed, 334 skipped; thread-rest 214 passed, 267 skipped; the split check "481 cases held"); t5d-tests "29 suites as recorded"; provenance "0 failing"; check_docs "0 problem(s)"; copy_check "0 match(es) to settle, 3 waived"; check_search_calls "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", OK; shadow_check "shadow warnings: 0"; the workflow file parses and equals `f05be36`'s. The pins, each unchanged, as before. With `--switches history,killers,reverse_futility,iir,late_move_caps,lmr,rank_pruning`: 3953747515176712902 on CI's parameters (no turn of two sub-moves meets the rule at depth 2 there) and 13763012780783584041 at 10,000 nodes, "findings: 0" each (figures, not pins). After the checks, the rank case was made cheaper (its quiescence-2 searches dropped, 628 to 34 user seconds) and run alone: it passed; no case was added or removed by that, so the inventories stand.

## The null move

**Its switch is off by default** (`SearchOptions::null_move`), and the piece's last commit turns it on with the other seven (the ninth delegate's decision). No pin moved in its commit.

**What it does, in the spec's words** (§6.1 step 4): "null move, at d ≥ 3 with eval ≥ beta and never twice in a row. The null position is the one the check test builds: every active board in the present advanced unchanged, the opponent to move. It is searched to depth d − 1 − R with R = 2 + d/4, and skipped when no active board holds two non-pawn pieces of the mover's. A mated reply sets the node's mate-threat flag: no reductions and no board-rank skips there." The design's section 4 adds the rules that keep it honest; its numbers are fields (`null_min_depth` 3, `null_base` 2, `null_divisor` 4, `null_min_pieces` 2).

**How the code does it** (`null_move_applies()`, `null_move_depth()`, `null_move_pieces()`, `null_move_position_allowed()`, `null_move_position()`, `Search::node`; the header comment's "The null move" and "The mate threat"):

- **Where**: at a node of depth d ≥ `null_min_depth` that is not the root nor a PV node, whose window holds no mate score (the mate guard's extension), that was not itself reached by a null move (`NodeAsk::null_child`, handed down one level only), after reverse futility and before the hint. It reads the step-3 evaluation e; when e ≥ beta, the rules are the defaults and the piece condition holds, the mover's check status is asked (only then; the royal flag spares the call where it covers check) and the node goes on only when not in check. The rules and the pieces are read before the check status, which is the dearer.
- **The piece condition**: some ACTIVE board (rulebook R2: "An active board is a playable board on an active timeline", the latest board of an active timeline, in the present or not, whoever is to move on it) holds at least `null_min_pieces` pieces of the mover's that are neither a Pawn nor a Brawn; royals count (a ruling: rulings, below). Boards are not summed: one board must hold them.
- **The passed position** is the check test's: `t5d::passed_multiverse(s)` (every active board in the present advanced by an unchanged copy), its side to move set to the opponent (`Multiverse::set_to_move`), built into a state by `GameState(multiverse, s.rules())`. Public functions of the copied engine only; no copied file changed. If the constructor throws, the node makes no null move (`null_refused`; no search of the suite met one).
- **The null search**: the passed position as a child at ply + 1, to depth max(d − 1 − R, 0) with R = `null_base` + d / `null_divisor` (integer division; depth 0 is a q-root, or a leaf with quiescence off), with the window (−beta, −beta + 1) and the child told it was reached by a null move. A q-root so reached reports `null_child` too (`qnode`'s new argument); it searches as any q-root. Its result never enters the node's tally or `take()`, its line is discarded, it is not among the turns searched, and no verdict is read from it.
- **The cut**: with w = −value, when w ≥ beta the node returns (beta if w is a mate score, else w; LOWER; not proven) with an empty line, stores nothing, marks itself skipped and counts `null_cuts` (`NodeEnd::NullCut`, an unproven cut). Since beta is no mate score and a value that is no mate score lies within the clamp, the cut's value lies in beta .. kScoreClamp. Its claim is weaker than any: the parent's `upper_ok` is cleared by an unproven child, so a proof through it is lost, never falsified.
- **The mate threat**: otherwise, when the null child's result proves a win for the opponent (`proves_win`: passing gets the mover mated), the node sets `NodeReport::mate_threat` and counts `mate_threats`; late-move reductions and board-rank pruning read it (built by their commits; the test seam `SearchSeams::mate_threat` stays). Caps are not affected (6.1 step 4 names the two).
- **Cut short**: if the node limit or the stop predicate cuts the null search short, the node is cut short as by any child (`NodeEnd::Aborted`, nothing searched, nothing stored, its result no claim).
- **The table**: the null child's subtree stores as any search does; its entries are keyed by positions that hold a passed board (equal to its predecessor), which no legal turn makes, so only another null search probes them, and they are true of those positions (`check_h_nodes` holds every proven entry of them to the reference too).
- **The d read** is the depth asked (the restored one at a reduced child that restored), before internal iterative reduction, which comes after the hint.
- **What `tools/check_search_calls.py` reads of it**: nothing; `passed_multiverse` and `GameState`'s constructor are none of the names it refuses, and the null position is never returned, played or put in a line (the null child's line is a local that is discarded). It printed "15 search sources, 0 findings".
- **The report**: `NodeReport::null_tried`, `null_refused` (new), `null_child`, `mate_threat`; the counters `null_tries`, `null_cuts`, `null_refused`, `mate_threats` (named by the machinery's commit).

**Figures for scale** — (the null move on against off, WITH EVERY OTHER DEVICE ON in both arms (history, killers, reverse futility, IIR, the caps, the reductions, rank pruning), every number at its default; the bench's 24 positions, as for the earlier devices: a search to depth 4 and one to depth 6 under a cap of 200,000 nodes, and one under the bench's limit of 5,000 nodes; thread CPU seconds; Apple clang 15.0.0, Release, the MacBook Air; load averages 38 at the start and 20 at the end, other runs beside it; nothing tuned):

| | With the null move | Without |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 16 | 15 |
| Nodes to depth 4, the 15 complete in both | 30,860 | 44,132 |
| Thread CPU seconds to depth 4 for them | 4.57 | 5.33 |
| Positions complete at depth 6 (of 24) | 13 | 13 |
| Nodes to depth 6, the 13 complete in both | 150,042 | 243,975 |
| Thread CPU seconds to depth 6 for them (nodes a second) | 23.92 (6,274) | 165.28 (1,476) |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 98 | 88 |
| `null_tries` (every search of the three) | 4,893 | 0 |
| `null_cuts` (the cut rate: 96.0%) | 4,698 | 0 |
| `mate_threats` | 15 | 0 |
| `null_refused` | 0 | 0 |
| Same root turn at depth 4, of the 15 complete in both | 13 | |
| Mean absolute difference of exact root values at depth 4 (14 roots) | 40.5 | |
| Proven wins or losses at depth 4 | 1 | 1 |
| Inner evaluations a node (step 3) | 0.032 | 0.072 |
| Reverse-futility returns | 48,270 | 122,884 |
| Reductions made; searched again; restored in check | 11,881; 1,109; 42 | 16,520; 1,109; 57 |
| Cap skips; caps withheld by the guard | 1,351,670; 5 | 1,354,729; 2,302 |
| Rank skips; withheld | 18,066; 13 | 17,659; 2,310 |
| `generators_built` | 924,752 | 998,456 |
| `generators_stopped_by_nodes` | 245 | 462 |
| `detector_calls` | 106 | 322 |
| `detector_stopped_by_nodes` | 11 | 117 |

(The arm without the null move reproduces board-rank pruning's arm exactly in every count it shares with it.) The null move cuts at 96% of the nodes where it searches, so the trees to depth 6 shrink by two fifths and the bench's limit reaches ten more depths. Stopped generators and stopped detector calls fall (462 to 245, 117 to 11). FOR the owner (the design's section 9: "a device whose saving comes with a fall in root-turn agreement ... is reported"): the root's turn at depth 4 differs at 2 of the 15 positions complete in both, and the exact root values differ by 40.5 on average over 14; the null move's saving comes with a fall in root-turn agreement. The thread CPU seconds to depth 6 fell by more than the nodes did (165 to 24): seconds here are for scale only (other runs shared the machine; the arm without the null move ran first, at load averages near 38). Nothing was tuned.

**The tests**:

| Case | What it holds |
| --- | --- |
| `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` | `null_move_applies` over every condition and its edges (the switch, the root, a PV node, a null child, depths about `null_min_depth` 3 and 1 and kMaxPly, the windows at the clamp's edges: 36 conditions); `null_move_depth` at the defaults and with `null_base` 0 and 8, `null_divisor` 1 and `null_base` kMaxPly; the piece condition on built boards (a king and a knight: two, the royal counted; pawns and brawns not counted; the opponent's not counted; three pieces on an inactive timeline's board not counted; two on an active board not in the present, Black to move there, counted; boards not summed; `null_min_pieces` 0); the rules (refused under `turn_zero_reachable` off); and the passed position of each of the 82 positions: the opponent to move, equal to the check test's multiverse so built, another key, one board more for each passed timeline |
| `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` | The design's (c) and (d) on the bootstrap net, quiescence 2, deepening off, `null_min_depth` 1, `null_base` 0, every node held by `check_h_nodes`. (c), "passing gets mated": a first board, White K b1, R d1, N d4, P b2 against Black K h8, P g7, h7, a3, Q h4; depth 5 with the reductions (`lmr_after` 1) and rank pruning (`rank_after` 0, `rank_base` 0) on. At the node after Nd4-e6 (ply 1, depth 4, no PV node; the root's first turn is the capture b2xa3) the null search proves White's mate, the threat is set, the node searches a quiet turn after a first turn that is no mated score, which the rules reduce without the threat, and reduces none; with the null move off the same node reduces exactly that one. (d), "the zugzwang": a first board, White K f7, B h2, P a5, c6, g5, h6 against Black K h8, N a8, P g6, h7: every Black turn loses the knight, passing loses the g6 pawn. At the node after Bh2-g3 (ply 1, depth 1, no PV node; window (−251, −250)) the null move cuts (−250, LOWER, not proven) while the reference's full-width value there is −650, below beta, and with the null move off the node returns −650. Then the same board under `turn_zero_reachable` off: no null search. Then (c)'s position under node limits 40 to 2,560: 3 nodes cut short in their null search, each claiming and storing nothing, every outcome with a legal turn. Then a null cut worth a mate (a first board, Black to move: White K f4, Q b6, N f2, P h4 against Black K d5, N d6; depth 3): a White node below the root whose null search finds Black mated cuts and returns beta, no mate score. In all: 38,758 nodes held, 1,275 null searches, 55 proving a win for the opponent, 1 cut worth a mate score |
| `heuristics_all_eight_devices_are_the_null_move_commits_search_node_for_node` | The chain digest of all eight devices on (`chain_options(turns, 8)`: `iir_min_depth` 2, and the null move far from its defaults, `null_min_depth` 1 and `null_base` 0, so that it reaches the nodes of depth 2 at ply 1; every other number at its default), the 82 positions under quiescence 2 and 0: 106 null searches, 44 cuts. The rank commit's digest (`kHistoryKillersRfpIirCapsLmrRank`) is reproduced with the null move off, and every earlier digest with its switches |
| The honesty sweep (default case) | Two rows of the null move alone far from its defaults: `null_base` 0 under quiescence 2 to depth 2 (22 null searches, 22 cuts; 2,658 claims and 908 stored claims, 166 of the main search's nodes, 258 passed over as too big) and `null_base` 8 under quiescence 0 with the limit off to depth 3 (574 null searches, 303 cuts; 198,024 claims and 710 stored claims, 198,734 of the main search's, 96 passed over); and the row of ALL EIGHT ON (`all_eight_far`) under quiescence 0 with the limit off to depth 3, in which every one of the eight devices fired (quiet cut-offs 139, killer hits 245, reverse-futility cuts 228, null searches 3, IIR nodes 62, cap skips 26, reductions 299, rank skips 65; 1,846 claims and 236 stored claims, 2,082 of the main search's). Long rows: `null_base` 0 and 8 under quiescence 2 to depth 3, `null_base` 0 under quiescence 0 with the limit off to depth 3 and under quiescence 4 to depth 2, and all eight on under quiescence 2 and 4 |
| `check_h_nodes` | Every null search ONLY where it applies (the switch on, not a q-node, the root, a PV node or a null child, at `null_min_depth` or more, no mate score in the window, the check status "not in check", the evaluation at beta or above, the default rules, the piece condition counted square by square by the suite's own count, made or refused but not both, refused only where the passed position cannot be built) and WHEREVER it applies (a node of the main search entered, not cut by the table or by reverse futility, whose conditions all hold, must have made one); its child (exactly one report at ply + 1 marked `null_child`, none at a node that made none; its depth max(d − 1 − R, 0); its window (−beta, −beta + 1); its position the passed position, built again by the suite); the cut exactly where the child's worth reaches beta, its value that worth (beta for a mate score); the mate threat wherever the child proves a win for the opponent, and with the null move on nowhere else; a node cut short in its null search claims and stores nothing; a q-node marked a null child only as the q-root of one; the check status asked only where the null move's tests passed, the rules and the pieces among them |

The all-eight row's numbers: with every number as `all_on_far` sets it (reverse futility at every depth with a margin of 0, every late-move cap 1), no every-switch-on row searched a single null child, and none skipped a turn by rank (a probe of 9 December 2026). Reverse futility's test at a margin of 0 is the null move's (e − 0 × d ≥ beta), and it comes first, so it cut every node the null move could reach; a cap of 1 stops a node before any quiet turn of two sub-moves meets the rank rule. `all_eight_far` keeps `all_on_far` but for reverse futility at depth 1 alone (`rfp_depth` 1, far below 4) and every cap 8 (far below 20 to 56), and deepening off: then all eight fire under quiescence 0 with the limit off. Under quiescence 2, with the limit on or off, no turn of two sub-moves met the rank rule in these positions at caps of 4, 6 or 8 (the probe), so those rows (long ones) require the other seven. `all_on_far` and the rows and cases that use it are unchanged.

**Faults planted** (each alone in the builders' copy `S/wt-b5`, on this commit's tree, Release, Apple clang 15.0.0; every file restored byte for byte, its SHA-256 compared; the named cases run in order until one failed):

| Fault | What was planted | Caught by |
| --- | --- | --- |
| N01 | the null move twice in a row (null_move_applies ignores the null child) | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("a node a null move reached: yes") |
| N01b | the null move twice in a row (the node passes no null-child flag to the rule) | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("evaluated at step 3 where no switch that is on reads it") |
| N02 | the null move in check (no check status asked) | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("a null move at a node whose check status is not 'not in check'") |
| N02b | the null move in check (the check status asked and not read) | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("a null move at a node whose check status is not 'not in check'") |
| N03 | the null move under rules other than the defaults (the rules not read by the rule) | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("the same under other rules: refused: yes") |
| N03b | the null move under rules other than the defaults (the node reads the pieces alone) | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("a null move under rules other than the defaults") |
| N04 | the null move with no piece condition (the node reads the rules alone) | `heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores` ("a null move where no active board holds null_min_pieces pieces of the mover's not pawns") |
| N04b | the piece condition counting pawns | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("a king, a pawn and a brawn: pawns and brawns not counted: yes") |
| N04c | the piece condition counting an inactive timeline's board | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("three pieces on an inactive timeline's board only: not counted: yes") |
| N05 | the null move at a depth below null_min_depth | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("depth 2 at the default null_min_depth: yes") |
| N06 | the null cut proven | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("an unproven cut that is not an unproven LOWER bound") |
| N07 | the null search's verdict read (a proven EXACT result returned whole) | `heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores` ("exact after a skipped turn") |
| N08 | the null search's result taken into the tally (counted as a turn searched: a verdict suppressed) | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("1 turns reported taken, the node searched 2") |
| N09 | a null cut stored in the table | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("an unproven cut stored an entry") |
| N10 | a null cut returning an unclamped mate score | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("an unproven mate score"). First MISSED: no case then made a null cut whose worth was a mate score; the case gained "a null cut worth a mate" (a probe of random first-board positions found it), and N10 was planted again and caught |
| N11 | the mate threat never set | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("a null search proving a win for the opponent, and no mate threat") |
| N12 | the null move's default left on | `heuristics_options_every_switch_off_and_every_number_its_default_and_range` ("CHECK_EQ(d.*s.field, default_on.at(s.name)) failed: true vs false") |
| N13 | R without its depth term (null_divisor not read) | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("CHECK_EQ(null_move_depth(o, 4), 0) failed: 1 vs 0") |
| N14 | the null move at a PV node | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("a PV node: yes") |
| N15 | the null move at the root | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("the root: yes") (first planted without `(void)ply`, it did not build under warnings as errors) |
| N16 | the null move with beta a mate score | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("beta a mating score: yes") |
| N17 | the null child not told it was reached by a null move | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("0 null children reported") |
| N18 | the passed position's side to move left as the node's | `heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position` ("REQUIRE(got.has_value()) failed") |
| N19 | a null search cut short read as finished | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("CHECK(all.null_cut_short > 0) failed") |
| N20 | a q-root reached by the null move not reported as its child | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("0 null children reported") |
| N21 | the null search made to the node's depth less one (R not read) | `heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang` ("a null search to depth 3, the rules give 2") |

All 26 caught by a case that is not a pin. N22 (the threat set on any mate score of the child) was written and dropped unplanted: a mate score not proven is cleared to the clamp everywhere, and a mated child's worth is a mating score that cuts, so it is equivalent to the rule as built. N19 (a null search cut short read as finished) is caught because such a node then goes on as if the null search had ended (its worth read from a refused child, its later children refused), so the node-limit part of the built case finds no node ended in its null search with nothing searched.

**Its checks**: under "Checks", the null move's commit.

## The whole piece, measured: all eight on against all off

**For scale, nothing tuned** (the design's section 9's list, and the fourth delegate's figures): every switch on against every switch off, every number at its default; the bench's 24 positions, a search to depth 4 and one to depth 6 under a cap of 200,000 nodes, and one under the bench's limit of 5,000 nodes; thread CPU seconds; Apple clang 15.0.0, Release, the MacBook Air, 9 December 2026, load averages 20 at the start and 10 at the end. The arm with all eight on is the null move's arm above, count for count; the arm with all off is the quiescence piece's search, the history commit's "history off" arm count for count.

| | All eight on | All off |
| --- | ---: | ---: |
| Positions complete at depth 4 (of 24) | 16 | 14 |
| Nodes to depth 4, the 14 complete in both | 19,613 | 71,726 |
| Thread CPU seconds to depth 4 for them | 1.20 | 4.02 |
| Positions complete at depth 6 (of 24) | 13 | 12 |
| Nodes to depth 6, the 12 complete in both | 63,695 | 614,520 |
| Thread CPU seconds to depth 6 for them (nodes a second) | 11.08 (5,749) | 67.20 (9,145) |
| Depths completed under the bench's limit of 5,000 nodes, summed over 24 | 98 | 81 |
| Same root turn at depth 4, of the 14 complete in both | 12 | |
| Mean absolute difference of exact root values at depth 4 (13 roots) | 69.4 | |
| Proven wins or losses at depth 4 | 1 | 1 |
| First-turn cut-off share at the main search's cut-offs (depth 4) | 0.739 (16,006 of 21,659) | 0.832 (31,628 of 38,032) |
| Killer hits (depth 4) | 24,058 | 0 |
| Inner evaluations a node (step 3) | 0.032 | 0 |
| **Reverse-futility returns** (every search of the three) | 48,270 | 0 |
| **Reductions made; searched again after a shallower result above alpha; restored in check** | 11,881; 1,109 (9.3%); 42 (0.35%) | 0 |
| Deep reductions | 230 | 0 |
| IIR nodes | 25 | 0 |
| Null searches; cuts (96.0%); mate threats; refused | 4,893; 4,698; 15; 0 | 0 |
| Caps reached; cap skips; caps withheld by the guard | 5,765; 1,351,670; 5 | 0 |
| Rank skips; withheld by the guard or the threat | 18,066; 13 | 0 |
| **Cutting quiet turns with more than `killer_moves` (4) sub-moves** (depth 4) | 197 of 5,668 (3.5%) | (none counted: history and killers off) |
| `generators_built` | 924,752 | 1,107,220 |
| `generators_stopped_by_nodes` | 245 | 260 |
| `detector_calls` | 106 | 206 |
| `detector_stopped_by_nodes` | 11 | 19 |

The eight together cut the nodes to depth 6 by nine tenths where both arms complete, and the bench's node limit reaches 17 more depths over the 24 positions; stopped generators and stopped detector calls fall (260 to 245, 19 to 11). FOR the owner: the saving comes with a fall in root-turn agreement: at depth 4 the root's turn differs at 2 of the 14 positions complete in both arms, and the exact root values differ by 69.4 on average over 13 (the null move alone accounts for 2 of 15 and 40.5, above). The first-turn cut-off share falls with all eight on (0.739 against 0.832): with the pruning devices on, the nodes left to cut are the harder ones, and history and killers alone raised it (0.840 against 0.832, the history commit). Nodes a second fall (9,145 to 5,749) because the nodes left are dearer (fewer leaves and cut nodes, more generators a node); seconds here are for scale only. Nothing is tuned and no default is decided by these figures (the ninth delegate's decision: all eight go on together in the tenth commit).

**Measured again on the final tree** (15 December 2026, 02:10 to 02:20, load averages 3 to 4, the final fault run beside it): after the review of commits 6 to 8 changed `rank()` to read the recorded score, the null move's measurement (all eight on against the seven others) was run again with the same program on the final tree's libraries. Every count of every position in both arms equals the first run's (1,920 cells; the CPU seconds apart, which are for scale only), so every figure of this section and of the null move's stands for the final tree.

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

**Its cost, the history commit** (the same build and method, each case alone, the committed sample; load averages 6 to 24, the machine shared; seconds for scale only):

| Case | Widest path: user s | x 10^9 instructions | `FRACTAL_SIMD=scalar`: user s | x 10^9 instructions |
| --- | ---: | ---: | ---: | ---: |
| options | 0.14 | 1.6 | 0.13 | 1.6 |
| the tag | 3.58 | 22.1 | 3.43 | 22.1 |
| as_shallower and the take rule | 0.00 | 0.2 | 0.00 | 0.2 |
| every switch off, node for node (6 of 82) | 1.00 | 14.2 | 1.70 | 23.5 |
| the honesty sweep (6 of 83) | 3.09 | 44.4 | 8.04 | 113.6 |
| a table cut from a deeper entry | 0.78 | 11.2 | 2.49 | 32.9 |
| a cleared Search (24 comparisons) | 2.27 | 31.4 | 10.16 | 134.0 |
| history's arithmetic | 0.31 | 4.8 | 0.32 | 4.9 |
| history's index | 0.01 | 0.3 | 0.01 | 0.3 |
| the layout's limit | 0.15 | 1.7 | 0.14 | 1.7 |
| quiet ranks and bands (6 of 83) | 0.15 | 1.8 | 0.15 | 1.8 |
| history's model | 17.98 | 220.7 | 41.38 | 561.4 |
| NM15 (a) with history (4 of 11) | 51.64 | 711.6 | 122.20 | 1,645.4 |
| history at depth two (4 of 11) | 4.64 | 64.0 | 12.58 | 161.1 |
| history alone, node for node (6 of 82) | 0.99 | 14.2 | 1.89 | 23.7 |
| **The suite** | **86.73** | **1,144.2** | **204.62** | **2,728.2** |

The layout's case failed under address sanitising at first ("stack-use-after-scope": a check read the layout of a temporary scorer after it died); its scorers are now named, and it passes. In instructions the suite is within the common brief's guide (about 1,900 and 3,500 x 10^9), at three fifths and four fifths of it; in seconds, at these loads, past it (86.7 against about 75 on the widest path, 204.6 against about 150 on the scalar one). NM15 (a) with history is three fifths of it. The two engine-level cases added outside the suite: `selfplay_game_alone_equals_game_in_run_with_history_and_killers_on` 8.24 user s and 136.3 x 10^9 instructions on the widest path, 18.25 and 292.2 on the scalar one; `threads_a_new_game_clears_every_threads_history_and_killers` 0.63 and 8.1, 1.47 and 20.0.

**Its cost, the review's commit** (the same build and method; load averages 6 to 14, the machine shared):

| Case | Widest path: user s | x 10^9 instructions | `FRACTAL_SIMD=scalar`: user s | x 10^9 instructions |
| --- | ---: | ---: | ---: | ---: |
| options | 0.14 | 1.6 | 0.14 | 1.6 |
| the tag | 3.68 | 22.1 | 3.72 | 22.1 |
| as_shallower and the take rule | 0.01 | 0.2 | 0.00 | 0.2 |
| every switch off, node for node (6 of 82) | 1.11 | 14.2 | 1.84 | 23.5 |
| the honesty sweep (6 of 83 at depth 1; 4 of 11 at depth 2, three rows) | 12.88 | 165.8 | 33.65 | 422.3 |
| every switch on at depth three (4 of 5) | 2.47 | 41.1 | 6.94 | 127.4 |
| a table cut from a deeper entry | 0.89 | 11.2 | 2.13 | 32.9 |
| a cleared Search (24 comparisons) | 2.51 | 31.4 | 8.80 | 133.9 |
| history's arithmetic | 0.34 | 4.8 | 0.27 | 4.8 |
| history's index | 0.01 | 0.3 | 0.01 | 0.3 |
| the layout's limit | 0.13 | 1.6 | 0.11 | 1.6 |
| quiet ranks and bands (6 of 83) | 0.15 | 1.8 | 0.13 | 1.8 |
| history's model | 17.10 | 220.3 | 49.49 | 562.3 |
| NM15 (a) with history (4 of 11) | 53.57 | 710.6 | 124.03 | 1,644.4 |
| history alone, node for node (6 of 82) | 1.15 | 14.2 | 1.60 | 23.6 |
| **The suite** | **96.14** | **1,241.2** | **232.86** | **3,002.7** |

The honesty sweep grew by history's two rows and the every-switch-on row at depth 2, which the removed case "history at depth two" (4.64 and 12.58 user s) had partly held. The depth-three case was first run on six positions, three in the sample: it then cost 25.13 and 59.93 user s, almost all of it "Focused - Just Brawns, seed 511, turn 2", and its sample held no PV node with a finite window, a kind the case asserts; its positions were chosen again (five, four in the sample, both kinds held in it). In instructions the suite is within the guide on both paths (about two thirds and six sevenths of it); in seconds past it on the scalar path (232.9 against about 150).

**Its cost, the killers commit** (the same build and method; load averages 17 to 126, the machine shared by other runs, so the seconds are larger than the instructions say):

| Case | Widest path: user s | x 10^9 instructions | `FRACTAL_SIMD=scalar`: user s | x 10^9 instructions |
| --- | ---: | ---: | ---: | ---: |
| options | 0.19 | 1.7 | 0.22 | 1.7 |
| the tag | 5.26 | 22.2 | 5.38 | 22.2 |
| as_shallower and the take rule | 0.01 | 0.3 | 0.01 | 0.3 |
| every switch off, node for node (6 of 82) | 1.73 | 14.2 | 2.58 | 23.5 |
| the honesty sweep (6 of 83 at depth 1; 4 of 11 at depth 2, five rows) | 27.42 | 229.0 | 67.15 | 584.2 |
| every switch on at depth three (4 of 5) | 4.77 | 41.1 | 14.45 | 127.5 |
| a table cut from a deeper entry | 1.28 | 11.2 | 3.59 | 32.9 |
| a cleared Search (24 comparisons) | 4.29 | 31.8 | 14.72 | 134.3 |
| history's arithmetic | 0.58 | 4.9 | 0.47 | 4.9 |
| history's index | 0.02 | 0.3 | 0.02 | 0.3 |
| the layout's limit | 0.19 | 1.6 | 0.19 | 1.6 |
| quiet ranks and bands (6 of 83, six arms) | 0.24 | 2.0 | 0.23 | 2.0 |
| history's model | 26.33 | 220.9 | 65.79 | 562.5 |
| NM15 (a) with killers and history (4 of 11, five arms) | 81.50 | 715.1 | 197.41 | 1,660.1 |
| history alone, node for node (6 of 82) | 1.61 | 14.2 | 3.09 | 25.1 |
| killers by hand | 0.01 | 0.2 | 0.01 | 0.3 |
| the killers' model (3 of 7) | 5.55 | 42.7 | 19.28 | 158.2 |
| history and killers, node for node (6 of 82) | 1.75 | 14.3 | 3.38 | 24.9 |
| **The suite** | **162.73** | **1,367.7** | **397.97** | **3,366.5** |

The killers' model case first compared every ply's killers at every node and took every position in a sanitiser build: 101.77 and 286.51 user s, 821.1 and 2,123.3 x 10^9 instructions, which put the suite past the guide (2,146 and 5,332 x 10^9). It now compares the node's own ply at each node and every ply at each run's end (a killer recorded at another ply is then caught at the run's end: KL02c, KL05), and its seven positions are a short list of seven searches an element, of which a sanitiser build takes every kSanitiserNe4Stride-th (3), the short-list rule; it was timed again alone (the line above). In instructions the suite is within the guide on both paths (seven tenths and a little under it); NM15 (a) is half of it. In seconds, at loads past 20, it is past the guide (162.7 against about 75 on the widest path, 398.0 against about 150 on the scalar one); its instructions are a better measure here, and the session's projection of CI's job should be made from them.

**Its cost, the IIR commit** (the reverse-futility and IIR commits measured together on the IIR commit's tree, in `S/wt-b3`: address and undefined behaviour, RelWithDebInfo, `-DFRACTAL_WERROR=ON`, Apple clang 15.0.0; each case alone, `/usr/bin/time -l`, the committed sample; load averages 15 to 109, the machine shared, so the seconds are larger than the instructions say; `S/h4/b3/asan-c5/`, the sweep's row from `S/h4/b3/asan-c5b/` after the fix below):

| Case | Widest path: user s | x 10^9 instructions | `FRACTAL_SIMD=scalar`: user s | x 10^9 instructions |
| --- | ---: | ---: | ---: | ---: |
| options | 0.21 | 1.9 | 0.21 | 1.7 |
| the tag | 5.59 | 22.3 | 5.59 | 22.3 |
| as_shallower and the take rule | 0.01 | 0.3 | 0.01 | 0.2 |
| every switch off, node for node (6 of 82) | 1.80 | 14.2 | 3.13 | 23.6 |
| the honesty sweep (6 of 83 at depth 1; 5 of 11 at depth 2, eight rows; 4 of 12 at depth 3, three rows) | 117.37 | 581.8 | 215.87 | 1,442.1 |
| every switch on at depth three (4 of 5) | 5.78 | 37.8 | 15.86 | 116.5 |
| a table cut from a deeper entry | 1.67 | 11.2 | 4.37 | 33.0 |
| a cleared Search (24 comparisons) | 5.10 | 31.8 | 17.52 | 134.6 |
| history's arithmetic | 0.57 | 4.9 | 0.57 | 4.9 |
| history's index | 0.02 | 0.3 | 0.02 | 0.3 |
| the layout's limit | 0.19 | 1.6 | 0.19 | 1.6 |
| quiet ranks and bands | 0.25 | 2.0 | 0.26 | 2.0 |
| history's model | 34.38 | 221.1 | 75.84 | 563.8 |
| NM15 (a) with killers and history (4 of 11, five arms) | 101.93 | 715.6 | 216.08 | 1,660.4 |
| history alone, node for node (6 of 82) | 1.95 | 14.3 | 3.35 | 23.8 |
| killers by hand | 0.01 | 0.2 | 0.01 | 0.3 |
| the killers' model (3 of 7) | 5.74 | 41.4 | 20.90 | 158.4 |
| history and killers, node for node (6 of 82) | 1.96 | 14.2 | 2.93 | 23.7 |
| **reverse futility's conditions** | 0.01 | 0.2 | 0.01 | 0.2 |
| **the mate in two** (three searches, whole) | 25.23 | 170.4 | 80.99 | 634.0 |
| **history, killers and reverse futility, node for node** (6 of 82) | 1.97 | 14.3 | 3.18 | 24.1 |
| **IIR's conditions** | 0.19 | 1.6 | 0.19 | 1.6 |
| **IIR's entry and result** (seven searches, whole) | 55.02 | 393.4 | 100.15 | 764.7 |
| **history, killers, reverse futility and IIR, node for node** (6 of 82) | 7.36 | 47.7 | 13.00 | 103.5 |
| **The suite** | **374.31** | **2,344.5** | **780.23** | **5,741.3** |

**The suite is past the guide on both paths** (1,900 and 3,500 x 10^9 instructions; the killers commit's 1,367.7 and 3,366.5). The new cases are on built positions and run whole in every build (the brief's section 5): the mate in two (three searches to depth 4 on the bootstrap net, every node held to the reference) and IIR's entry and result (seven searches) are 1,398.7 x 10^9 instructions of the scalar path's rise, and the sweep's three rows of depth 3 most of the rest. Nothing was thinned further to fit (the brief: the session divides the scalar-path job by suite before the merge, ruling 44 of `G1c-driver.md`). Every "at least one of this kind" assertion holds in the sanitiser build: each device's row fired in the sample.

**A kind the stride missed.** The first sanitiser run failed the sweep: "reverse futility on alone, rfp_depth kMaxPly, rfp_margin 0, quiescence 0, limit off: rfp_cuts never fired". Over `deep_positions()` that row cuts at one position only, "a mate in one beside optional boards" (index 10; 4 cuts), and the stride takes 0, 3, 6 and 9. That position is added to the depth-2 sample by name (the brief's section 5), which makes it 5 of 11; the row then fired on both paths.

**After the caps, the reductions and rank pruning (builder 4, 9 December 2026): NOT MEASURED under the sanitisers.** The machine's load (11 to 35, the session's runs beside these) and the battery's pause on 8 December left no room for the address and undefined behaviour build. What is known, Release, Apple clang 15.0.0, each case alone at loads of 7 to 30: the late-move caps' cases 0.06 s, about 1 s and 8.1 user s (32.3 x 10^9 instructions for the third); the caps' chain digest 72.5 user s (490.2 x 10^9); the reductions' where case 0.06 s (0.4 x 10^9), their built case 66.2 user s (331.0 x 10^9), their chain digest 69.3 user s (490.0 x 10^9); rank pruning's built case 34.0 user s (168.6 x 10^9); and the honesty sweep's default case, with every row of these commits, 316.8 user s (1,705.2 x 10^9) against builder 3's whole default heuristics suite of 327.4 user s. The three chain digests take `sampled()`'s stride under a sanitiser (6 of 82 positions); the built cases run whole. **The default heuristics cases are now past "about 300 s" in Release**; the session measures them under the sanitisers before the push and divides the scalar-path job if needed (ruling 44 of `G1c-driver.md`), as the brief allows. Nothing was thinned for it.

**Its cost, the final tree** (the closing: the two reviews' commits and the closing's sample, every device's cases; `S/wt-b5a` at the second review's commit with the closing's suite, address and undefined behaviour, RelWithDebInfo, `-DFRACTAL_WERROR=ON`, Apple clang 15.0.0, the MacBook Air; each default case alone under `/usr/bin/time -l`, with `ASAN_OPTIONS=halt_on_error=1:detect_stack_use_after_return=1` and `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`; the widest path, then `FRACTAL_SIMD=scalar`, then the full-sample switch `FRACTAL_FULL_SAMPLE=1` on the widest path; 15 December 2026, 00:16 to 01:42, load averages 3 to 6 with the final fault run beside it; seconds for scale only). Every case passed on every path (exit 0, "0 failed"); the largest resident set was 1,628 MB (the full sample). The cases are ordered by their instructions on the scalar path; a thinned case names its sample:

| Case | Widest path: user s | x 10^9 instructions | `FRACTAL_SIMD=scalar`: user s | x 10^9 instructions | Full sample (widest): user s | x 10^9 instructions |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| the reductions' case | 283.42 | 5,918.4 | 718.72 | 14,467.9 | 282.19 | 5,926.3 |
| the honesty sweep (5 of 12 positions; 6 of 12 positions; 6 of 84 positions) | 246.29 | 5,101.1 | 728.52 | 14,418.7 | 748.96 | 15,473.9 |
| the null move's case | 85.05 | 1,842.2 | 244.23 | 5,030.0 | 84.02 | 1,842.0 |
| rank pruning's case | 81.01 | 1,755.7 | 223.26 | 4,634.9 | 79.63 | 1,755.6 |
| the mate in two | 80.03 | 1,726.9 | 217.07 | 4,465.1 | 82.47 | 1,727.3 |
| NM15 (a) (4 of 12 positions) | 31.56 | 721.9 | 90.38 | 1,679.3 | 46.83 | 999.3 |
| IIR's entry | 17.64 | 391.0 | 36.14 | 760.5 | 18.39 | 391.4 |
| history's model | 10.54 | 230.1 | 28.30 | 588.7 | 12.12 | 230.3 |
| IIR's later rules (4 of 11 positions) | 8.44 | 116.3 | 16.92 | 355.6 | 22.04 | 485.5 |
| the killers' model (3 of 7 positions) | 1.93 | 41.4 | 7.64 | 157.9 | 38.70 | 809.2 |
| a cleared Search | 1.48 | 31.7 | 6.54 | 134.2 | 1.56 | 31.7 |
| depth three (4 of 5 positions) | 1.76 | 36.7 | 5.35 | 110.7 | 1.98 | 40.4 |
| digest: IIR (6 of 82 positions) | 2.18 | 47.5 | 4.90 | 103.2 | 164.84 | 3,621.6 |
| digest: caps (6 of 82 positions) | 2.19 | 47.3 | 4.95 | 102.8 | 155.32 | 3,601.4 |
| the caps' case | 1.42 | 30.8 | 4.21 | 88.0 | 1.35 | 30.8 |
| digest: all eight (6 of 82 positions) | 1.91 | 41.5 | 4.09 | 87.8 | 104.12 | 2,142.1 |
| digest: reductions (6 of 82 positions) | 2.02 | 41.5 | 4.08 | 87.8 | 94.15 | 2,141.2 |
| digest: rank (6 of 82 positions) | 1.87 | 41.5 | 4.10 | 87.8 | 94.15 | 2,142.7 |
| a deeper table cut | 0.61 | 12.3 | 1.83 | 37.8 | 0.63 | 12.3 |
| digest: reverse futility (6 of 82 positions) | 0.64 | 14.2 | 1.16 | 24.0 | 13.81 | 291.0 |
| digest: history (6 of 82 positions) | 0.67 | 14.2 | 1.15 | 23.7 | 14.04 | 290.4 |
| digest: killers (6 of 82 positions) | 0.67 | 14.2 | 1.11 | 23.6 | 13.66 | 290.1 |
| every switch off (6 of 82 positions) | 0.64 | 14.2 | 2.48 | 23.6 | 13.58 | 293.9 |
| the tag | 2.35 | 22.1 | 3.74 | 22.1 | 2.28 | 22.1 |
| a long killer | 0.28 | 5.9 | 0.81 | 16.8 | 0.28 | 6.3 |
| the caps at depth 1 (7 of 84 positions) | 0.30 | 6.2 | 0.72 | 14.2 | 9.79 | 221.6 |
| history's arithmetic | 0.22 | 4.8 | 0.19 | 4.9 | 0.22 | 4.8 |
| the bands (6 of 84 positions) | 0.11 | 2.0 | 0.11 | 2.0 | 0.46 | 8.4 |
| the options | 0.09 | 1.7 | 0.09 | 1.7 | 0.09 | 1.7 |
| the rank | 0.10 | 1.7 | 0.09 | 1.7 | 0.09 | 1.7 |
| IIR's conditions | 0.09 | 1.6 | 0.10 | 1.6 | 0.09 | 1.6 |
| the reductions' conditions | 0.09 | 1.6 | 0.09 | 1.6 | 0.09 | 1.6 |
| the layout's limit | 0.09 | 1.6 | 0.08 | 1.6 | 0.09 | 1.6 |
| the sample's helper (2 of 9 node limits; 5 of 35 positions) | 0.01 | 0.6 | 0.01 | 0.6 | 0.01 | 0.6 |
| the null move's conditions | 0.01 | 0.3 | 0.01 | 0.3 | 0.01 | 0.3 |
| history's index | 0.00 | 0.3 | 0.00 | 0.3 | 0.01 | 0.3 |
| as_shallower | 0.00 | 0.2 | 0.01 | 0.2 | 0.00 | 0.2 |
| reverse futility's conditions | 0.00 | 0.2 | 0.00 | 0.2 | 0.00 | 0.6 |
| the caps' conditions | 0.00 | 0.2 | 0.00 | 0.2 | 0.00 | 0.3 |
| killers by hand | 0.00 | 0.2 | 0.00 | 0.2 | 0.00 | 0.6 |
| **The suite and the helper's case** | **867.71** | **18,283.7** | **2,363.18** | **47,563.8** | **2,102.05** | **44,844.6** |

After this run the closing gave the honesty sweep a count of every call of the `in_check` seam and the depth-three case a count of the reports' killer hits (C17 and P18b, "Faults planted"); both cases were run again under both paths and passed, at 5,103.2 and 14,418.7 x 10^9 instructions (the sweep) and 36.7 and 110.7 (the depth-three case), as before.

**The suite is far past the common brief's guide on both paths** (1,900 and 3,500 x 10^9 instructions at the committed sample): 18,283.7 x 10^9 on the widest path and 47,563.8 x 10^9 on the scalar one, 867.7 and 2,363.2 user seconds. Every assertion that a kind was reached holds in the sample (each case passed), and nothing was thinned to bring it down (the brief: the session divides the scalar-path job by suite before the merge, ruling 44 of `G1c-driver.md`; ruling 15). Where the cost comes from: the honesty sweep (5,101.1 on the widest path; at the IIR commit it was 992.5 at its own sample) holds every node of its rows to `check_h_nodes`, and its two rows of the late-move reductions at depth three take position 10 of `depth_three_sweep_positions()`, an optional board for each side, by name in a sanitiser build (16,693 and 30,631 nodes against 1,640 and 695 without it): the stride's sample met no search again of a reduced turn and fell below the r 8 row's floors (the earlier builder 5's run of 9 December, which failed "lmr_researches never fired"; the kind is added by name, as the brief requires); the reductions' built case (5,918.4) holds 24 searches at depth 4 for the review of commits 6 to 8's searches again cut short, besides its seven built searches; the null move's case (1,842.2) holds (c)'s position at depth 5 under seven node limits twice (IIR off and on) and its two searches for the second review of commits 4 and 5; rank pruning's case (1,755.7) holds Misc - Timeline Strategos at depth 5. The rules `check_h_nodes` gained in the two reviews' closings are held at every node of every case. The alternatives, not taken: those three parts sampled by a named constant in a sanitiser build (the review's faults they catch were caught in Release and are caught at any sample that keeps one firing element), or moved to `long_` cases, which would leave D10, Y11 and Y12, D16 to the long run.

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

- **C07, the take rule bypassed** (`take` uses the child's result as it is) and **C20, a restored node reporting the reduced depth**: with every switch off no child's result is of less depth than needed and no child is asked to restore, so the search is the same with or without them. Built positions (e) to (i) of the design's section 10, with the IIR and LMR commits, must fail on them. (They are the first review's R06 and R17: "The first review closed" shows C20 caught, and C07 not yet, beside a simulated reduction, and names the LMR commit, the seventh, for both.)
- **C14, `plain()` leaving the heuristics as they are**: every switch is off by default, so `plain()` is the same search. The options case checks `plain()` switch by switch and fails on it from the last commit, which turns the defaults on (every device is committed with its switch off: the ninth delegate's decision; corrected in the history commit, which first said "the first commit that turns a default on").
- **C19, a node's entry carrying no static evaluation**: no node evaluates at step 3 with every switch off. `check_h_nodes` requires the evaluation in exactly the entries of nodes that evaluated. (Caught from the review's commit on, by the default honesty case's every-switch-on row, as R14b: "The first review closed".)
- **C22, the q-node leaving `result_depth_` as it was**: equivalent, not only in this commit. Every user of a q-node's result needs depth 0, and the member never holds less than 0, so a stale value is never less than what is needed. The q-node writes it all the same, so that the rule "the callee's last act on every return" has no exception.

**The whole table, planted again on the final tree** (the closing; the design's section 10 asks for at least 50 over the piece, each planted alone, each caught by a case that is not a pin, each file restored byte for byte). Every fault of the earlier builders' tables (the helper's, the machinery's, history's, the first review's closing, the killers', reverse futility's, IIR's, the second review's closing, the caps', the reductions', rank pruning's and the null move's), the first review of commits 4 and 5's six, the faults of the two reviews this builder closed (those no case failed, and those each review caught itself), and the 33 faults the review of commits 2 and 3 prepared and never ran (the review of commits 6 to 8, finding 9): 285 in all. Each was planted alone in the builders' copy `S/wt-b5`, which held the final tree's sources (the second review's commit with the closing's suite, whose changes are of a sanitiser build's sample alone), built in Release with warnings as errors (Apple clang 15.0.0), its named cases run in order and, when none failed, every default case of the suite; every file was restored byte for byte, its SHA-256 compared (14 and 15 December 2026, load averages 2 to 8 with the sanitiser run, the long cases and the measurement beside it). KL11 is planted with `(void)keep` (as first planted it did not build under warnings as errors); RK15 is anchored on `rank()` as it now reads the recorded score; IR13, IR14, RK07, RK14, C17, P18b and P25, which a recorded digest caught first, were planted again with every chain digest's case left out, and the row gives what then failed (C17, a verdict's call of `in_check` not counted, failed none until the closing made the honesty sweep count every call of the `in_check` seam against `checks_asked`); K13, C15, C16, C18 and P32 fail a direct assertion of `heuristics_every_switch_off_is_the_quiescence_pieces_search_node_for_node` (a counter that must be 0, or equal to the reports', with every switch off), not its digest. The review of commits 2 and 3's prepared faults were written against `199ca5a`: P10, P11, P12, P15 and P26 are anchored again on the final code (the same changes), P28 is KL11 and is planted as KL11 is, and SIMC, the first review's simulated reduction, has no anchor since the reductions' commit (it is superseded by the real reductions and their faults: LR01 to LR20).

274 caught by a case that is not a pin, 10 missed (each argued below and in ruling 20), 1 neither (SIMC, whose code is gone: above).

| Table | Planted | Caught |
| --- | ---: | ---: |
| earlier | 177 | 170 |
| null | 26 | 26 |
| review 4-5 (first) | 6 | 6 |
| review 4-5 (second) | 14 | 14 |
| review 6-8 | 9 | 8 |
| review 6-8 (caught by it) | 13 | 13 |
| review 4-5 (second, caught by it) | 7 | 7 |
| review 2-3 (unrun) | 33 | 30 |

**Missed, and why** (none can make a claim false in any search the suite makes; ruling 20): LR03 (the first turn reduced: `lmr_after` is 1 or more, so no turn is reduced before one is searched, and the guard holds there too: equivalent); LR15 and R18 (`r_depth` not updated after PVS's search again: that search is at d - 1, the depth needed, and the result before it was a full-depth one, so the take rule takes either whole: equivalent); KL12 (killers read with their switch off: recorded only with it on and cleared at every run, so empty with it off: equivalent); K10 (the quiescence scorer's role test dropped: the scorer made for a q-node takes no quiet order, so its quiet rank is 0 either way: equivalent); RK06 (rank pruning at the root: the root is a PV node in every search of the suite); CP01 (a cap's pass-over not marked a skip: every pass-over of the suite's searches is followed by the cap's stop, itself a skip, or by a cut-off); D01 (a shallower proven mate kept whole at `take()`: only the design's (h), ruling 6); and two the review of commits 2 and 3 prepared, which only the chain digests of the killers' and IIR's commits catch: P18b (a q-node's killer hits not summed into the counter) and P25 (a q-node in check ordering its evasions with no quiet order). Each changes no claim (a counter, and the order of evasions whose cap is a skip); no search of a case that is not a pin reaches a q-node in check that scores a killer sub-move (a q-node's ply holds killers only where main nodes of that ply cut off, which needs a reduction or a null move beside killers and quiescence, as the long all-eight rows have), and the depth-three case's new count of the reports' killer hits against the counter met none at q-nodes. 


| Fault | Table | What was planted | Caught by |
| --- | --- | --- | --- |
| S01 | earlier | a kind's assertion (a mated q-node, NM15 (a)) compiled out of a sanitiser build | the sample's helper |
| S03 | earlier | the full-sample switch read in a build without the definition (it thins unless set) | the sample's helper |
| S04 | earlier | the stride applied from the second element | the sample's helper |
| S05 | earlier | sample_indices off by one at the list's end | the sample's helper |
| S06 | earlier | the Lazy SMP case's searches with quiescence off on every thread | `threads_quiescence_q_nodes_on_gos_of_two_and_four_threads` |
| S07 | earlier | floor_of reversed | the sample's helper |
| S08 | earlier | an extra index past the list's end accepted when every position is taken | the sample's helper |
| S09 | earlier | the determinism sweep's node limits sampled outside a sanitiser build (round the helper) | `quiescence_determinism_and_a_sweep_of_node_limits` |
| S10 | earlier | one of the determinism sweep's six positions dropped | `quiescence_determinism_and_a_sweep_of_node_limits` |
| M04 | earlier | FRACTAL_FULL_SAMPLE read in a Release build (inside the block), a 0 thins | the sample's helper |
| M22 | earlier | a kind's assertion guarded by kSanitiserBuild outside the helper's block | the sample's helper |
| M23 | earlier | the long lists' stride raised to 32 | the sample's helper |
| X08 | earlier | scan: the case's end marker never met (allow-list to the end of the file), alone | the sample's helper |
| X08m | earlier | scan: the case's end marker never met, with M22 | the sample's helper |
| X08r | earlier | the section after the case renamed (no scan code touched), with M22 | the sample's helper |
| H01 | earlier | the heuristics suite names the build's kind (a kind guarded by it) | the sample's helper |
| H02 | earlier | the heuristics suite reads the full-sample switch itself | the sample's helper |
| H03 | earlier | the block's begin marker also written in the heuristics suite | the sample's helper |
| SIMW | earlier | a simulated reduction of every later turn at a node of depth >= 2, its result taken whole (the review's SIMW), behind no switch | the honesty sweep |
| SIMWh | earlier | the same behind the history switch | the honesty sweep |
| R06 | earlier | take() ignores taken_result (C07) | the honesty sweep |
| R13b | earlier | step 3 evaluates at PV nodes and with a mate score in the window (the review's R13b) | depth three |
| R14b | earlier | a node's entry without its step-3 evaluation (C19) | the honesty sweep |
| R15 | earlier | result_depth_ = kMaxPly on every return of node() | the reductions' case |
| R17 | earlier | a restored node keeps the reduced result depth (C20) | the reductions' case |
| R18 | earlier | r_depth not updated after PVS's re-search | MISSED |
| T01 | earlier | the count of typed results not kept (take) | the honesty sweep |
| T02 | earlier | the count of typed results counted for every result | the honesty sweep |
| T03 | earlier | the restore depth not reported | the reductions' case |
| KL01 | earlier | killers not cleared at run() | the killers' model |
| KL02a | earlier | a killer read from another ply (the parent's, ply - 1) | the killers' model |
| KL02b | earlier | a killer read from another ply (two below, the same side's) | the killers' model |
| KL02c | earlier | a killer recorded at another ply (ply + 1) | the killers' model |
| KL03 | earlier | a killer recorded at a q-node (a quiet evasion that cuts off) | the killers' model |
| KL04 | earlier | a killer recorded by the replayed hint's cut-off | the killers' model |
| KL05 | earlier | a killer recorded from a table cut (the entry's turn, unpacked) | the killers' model |
| KL06 | earlier | the killers switch left out of the tag | the tag |
| KL07 | earlier | killer_moves left out of the tag | the tag |
| KL08 | earlier | the killers' default left on | the options |
| KL09 | earlier | the first and second killers' ranks swapped | the bands |
| KL10 | earlier | a new killer equal to the first moves it to the second | killers by hand |
| KL11 | earlier | killer_moves ignored (every sub-move held) (with (void)keep: the first plant did not build) | killers by hand |
| KL12 | earlier | killers read with their switch off (history on) | MISSED |
| KL13 | earlier | killers recorded with their switch off and read with it on: recorded only with history | the killers' model |
| KL14 | earlier | the killer hits not summed into the counter | the killers' model |
| KL15 | earlier | clear() leaving the killers (clear_heuristics clears history alone) | the killers' model |
| KL16 | earlier | the quiescence scorer reading the killers (the role test dropped, the order given) | the honesty sweep |
| KL17 | earlier | the engine's new game leaving the helpers' killers and history | the threads case |
| RF01 | earlier | reverse futility returning proven | the mate in two |
| RF02 | earlier | reverse futility at a PV node | reverse futility's conditions |
| RF03 | earlier | reverse futility in check (no check status asked) | the mate in two |
| RF03b | earlier | reverse futility in check (the check status asked and not read) | the mate in two |
| RF04 | earlier | reverse futility with beta a mate score | reverse futility's conditions |
| RF05 | earlier | reverse futility with alpha a mate score | reverse futility's conditions |
| RF06 | earlier | a reverse-futility cut stored in the table | the mate in two |
| RF07 | earlier | the range check of rfp_margin missing (a negative margin accepted) | the options |
| RF08 | earlier | reverse futility's default left on | the options |
| RF09 | earlier | the margin not multiplied by the depth | reverse futility's conditions |
| RF10 | earlier | reverse futility one depth past rfp_depth | reverse futility's conditions |
| RF11 | earlier | reverse futility at the root | reverse futility's conditions |
| RF12 | earlier | the switch not read | reverse futility's conditions |
| RF13 | earlier | the check status asked before the value test | the mate in two |
| RF14 | earlier | reverse_futility left out of the tag | the tag |
| RF15 | earlier | rfp_margin left out of the tag | the tag |
| RF16 | earlier | the cut returns beta instead of its value | the mate in two |
| RF17 | earlier | the cut taken one margin early (e - margin x (d - 1)) | the mate in two |
| C19 | earlier | an entry stored without the step-3 evaluation (the review's C19, R14b) | the mate in two |
| IR01 | earlier | an IIR node returning its result as found (proven, not typed by as_shallower) | IIR's entry |
| IR02 | earlier | an IIR node's entry stored at d, the depth it was asked for | IIR's entry |
| IR03 | earlier | IIR at the root | IIR's conditions |
| IR04 | earlier | IIR with a band hint present (only a replayed hint counted) | IIR's entry |
| IR05 | earlier | the range check of iir_min_depth missing (iir_min_depth 1 accepted) | the options |
| IR06 | earlier | IIR's default left on | the options |
| IR07 | earlier | marked as reduced and not reduced (the depth not lowered) | IIR's entry |
| IR07b | earlier | searched at d and reported and stored at d - 1 (the children not reduced) | IIR's entry |
| IR08 | earlier | an IIR node's result depth left at d - 1 | IIR's entry |
| IR09 | earlier | the switch not read | IIR's conditions |
| IR10 | earlier | IIR one depth above iir_min_depth only | IIR's conditions |
| IR11 | earlier | iir left out of the tag | the tag |
| IR12 | earlier | iir_min_depth left out of the tag | the tag |
| IR13 | earlier | as_shallower applied at every node (planted again with the chain digests left out) | the honesty sweep |
| IR14 | earlier | IIR's count not kept (planted again with the chain digests left out) | the honesty sweep |
| P31 | earlier | quiet_cutoffs_over_killer_size never incremented (the review's P31, H2) | a long killer |
| P31b | earlier | the over-size count read at >= (a turn of exactly killer_moves sub-moves counted) | a long killer |
| K21 | earlier | a killer of a multi-sub-move turn keeps every sub-move (killer_moves ignored) | a long killer |
| K22 | earlier | a killer keeps the turn's last sub-move, not its first | `exit 1 in test_switches_set_the_named_switches_on` |
| CP01 | earlier | a cap's pass-over not a skip | MISSED |
| CP02 | earlier | the cap's stop not a skip | the caps' case |
| CP03 | earlier | the cap applied under the mate guard | the caps' case |
| CP04 | earlier | the cap at the root | the caps at depth 1 |
| CP05 | earlier | the cap counting captures (every turn counted as quiet) | the caps' case |
| CP06 | earlier | the PV factor not applied | the caps' case |
| CP07 | earlier | a cap at depth 5 (late_move_cap[3] read) | the caps' conditions |
| CP08 | earlier | the caps' default left on | the options |
| CP09 | earlier | late_move_caps left out of the tag | the tag |
| CP10 | earlier | late_move_cap's numbers left out of the tag | the tag |
| CP11 | earlier | the range check of late_move_cap missing | the options |
| CP12 | earlier | the stop not reading a hinted sub-move left | the caps' case |
| CP13 | earlier | the stop not reading a capture left | the caps' case |
| CP14 | earlier | the replayed hint not counted among the quiet turns | the caps' case |
| CP15 | earlier | the switch not read | the caps' conditions |
| CP16 | earlier | a pass-over counted as searched (the quiet count raised) | the caps' case |
| LR01 | earlier | a reduced result taken as proven (its depth read as the unreduced one) | the reductions' case |
| LR02 | earlier | a reduced EXACT mate taken as proven EXACT (as_shallower keeps a proven mate whole) | as_shallower |
| LR03 | earlier | the first turn reduced | MISSED |
| LR04 | earlier | a capture reduced | the reductions' conditions |
| LR05 | earlier | a reduction under the mate guard | the reductions' conditions |
| LR06 | earlier | not searched again after a shallower result passed alpha | the reductions' case |
| LR07 | earlier | a child in check left reduced (no request to restore) | the reductions' case |
| LR08 | earlier | a restored child reporting the reduced depth (R17) | the reductions' case |
| LR09 | earlier | the result-depth member left stale: kMaxPly on every return of node() (R15) | the reductions' case |
| LR10 | earlier | the reduced result taken when its search again is cut short | the reductions' case |
| LR11 | earlier | a reduced child of depth 0 | the reductions' conditions |
| LR12 | earlier | the mate threat ignored by reductions | the reductions' conditions |
| LR13 | earlier | the reductions' default left on | the options |
| LR14 | earlier | take() ignores taken_result (R06) | the honesty sweep |
| LR15 | earlier | r_depth not updated after PVS's search again (R18) | MISSED |
| LR16 | earlier | lmr left out of the tag | the tag |
| LR17 | earlier | lmr_r left out of the tag | the tag |
| LR18 | earlier | a PV node's reduction not lessened | the reductions' conditions |
| LR19 | earlier | the deeper reduction never taken | the reductions' conditions |
| LR20 | earlier | the switch not read | the reductions' conditions |
| LR12b | earlier | the mate threat ignored by reductions at the node (the call passes none) | the reductions' case |
| LR05b | earlier | the mate guard ignored by reductions at the node (the call passes none) | the reductions' case |
| RK01 | earlier | board-rank pruning at a PV node | rank pruning's case |
| RK02 | earlier | board-rank pruning of a one-move turn (rank_min_moves not read) | rank pruning's case |
| RK03 | earlier | ranks counted from below | the rank |
| RK04 | earlier | the mate threat ignored by board-rank pruning | rank pruning's case |
| RK05 | earlier | board-rank pruning under the mate guard | rank pruning's case |
| RK06 | earlier | board-rank pruning at the root | MISSED |
| RK07 | earlier | rank_after not read (planted again with the chain digests left out) | rank pruning's case |
| RK08 | earlier | the bar without the depth | rank pruning's case |
| RK09 | earlier | board-rank pruning's default left on | the options |
| RK10 | earlier | rank_pruning left out of the tag | the tag |
| RK11 | earlier | rank_base left out of the tag | the tag |
| RK12 | earlier | a turn skipped by rank not a skip | rank pruning's case |
| RK13 | earlier | a capture skipped by rank (quiet not read) | rank pruning's case |
| RK14 | earlier | the switch not read (planted again with the chain digests left out) | the honesty sweep |
| RK15 | earlier | a sub-move ranked on the board it arrives on (anchored on the rank that reads the recorded score) | the rank |
| K01 | earlier | the malus given to captures (every turn searched before the cut-off lowered) | history's model |
| K02 | earlier | gravity's sign (h + delta + h x |delta| / H) | history's arithmetic |
| K05 | earlier | history indexed by the promoted kind | history's index |
| K06 | earlier | history indexed by the source square | history's index |
| K07 | earlier | clear() (and the new game) leaving history | a cleared Search |
| K08 | earlier | clear() clearing history only behind the table test | a cleared Search |
| K10 | earlier | the quiescence scorer taking a quiet rank (the role test dropped) | MISSED |
| K11 | earlier | b from the depth, not its square | history's model |
| K12 | earlier | history updated by the replayed hint's cut-off | history's model |
| K13 | earlier | history updated with its switch off (quiet_cutoff run and history written whatever the switches) | every switch off |
| K14 | earlier | a quiet rank of h alone (history_max not added) | the bands |
| K15 | earlier | history read under the opponent's colour | the bands |
| K16 | earlier | a quiet replayed hint not lowered before a quiet cut-off | history's model |
| K17 | earlier | the engine's new game clearing the first search's history only | the threads case |
| K18 | earlier | L left at 1 with history on | NM15 (a) |
| K19 | earlier | history's default left on | the options |
| HK21 | earlier | history_max left out of the tag | the tag |
| C01 | earlier | as_shallower: proven whenever the value is a mate score (the second draft's rule) | as_shallower |
| C02 | earlier | as_shallower: the win half keeps its bound (an EXACT mate stays EXACT) | as_shallower |
| C03 | earlier | as_shallower: the loss half dropped | as_shallower |
| C04 | earlier | as_shallower: a stalemate's EXACT 0 kept proven | as_shallower |
| C05 | earlier | as_shallower: an unproven mate score not cleared to the clamp | as_shallower |
| C06 | earlier | the take rule with > for >= | as_shallower |
| C08 | earlier | the tag: a number left out (null_divisor) | the tag |
| C09 | earlier | the tag: a switch left out (iir) | the tag |
| C10 | earlier | the tag: late_move_cap[3] left out | the tag |
| C12 | earlier | a range widened (null_min_pieces to 65) | the options |
| C13 | earlier | set_heuristics leaves iir as it was | the options |
| C15 | earlier | every node of depth 1 or more evaluates at step 3 | every switch off |
| C16 | earlier | step 3 wanted for reverse futility with its switch off | every switch off |
| C17 | earlier | a verdict's call of in_check not counted (planted again with the chain digests left out) | the honesty sweep |
| C18 | earlier | first_turn_cutoffs counted at every cut-off | every switch off |
| C21 | earlier | a table cut reports the node's depth as its result's | a deeper table cut |
| C24 | earlier | a table cut reports the node's depth as the depth it searched at | a deeper table cut |
| K03 | earlier | history updated in quiescence (a quiet evasion that cuts off), reported | history's model |
| K04 | earlier | history updated in quiescence (a quiet evasion that cuts off), not reported | history's model |
| K09 | earlier | the quiescence scorer taking the new L (the history commit's levels) | the q-scorer's shapes |
| K07s | earlier | clear() leaving history and the new game's clear_heuristics() taken out (the self-play case alone) | the self-play case |
| N01 | null | the null move twice in a row (null_move_applies ignores the null child) | the null move's conditions |
| N01b | null | the null move twice in a row (the node passes no null-child flag to the rule) | the null move's case |
| N02 | null | the null move in check (no check status asked) | the null move's case |
| N02b | null | the null move in check (the check status asked and not read) | the null move's case |
| N03 | null | the null move under rules other than the defaults (the rules not read by the rule) | the null move's conditions |
| N03b | null | the null move under rules other than the defaults (the node reads the pieces alone) | the null move's case |
| N04 | null | the null move with no piece condition (the node reads the rules alone) | the null move's case |
| N04b | null | the piece condition counting pawns | the null move's conditions |
| N04c | null | the piece condition counting an inactive timeline's board | the null move's conditions |
| N05 | null | the null move at a depth below null_min_depth | the null move's conditions |
| N06 | null | the null cut proven | the null move's case |
| N07 | null | the null search's verdict read (a proven EXACT result returned whole) | the null move's case |
| N08 | null | the null search's result taken into the tally (counted as a turn searched: a verdict suppressed) | the null move's case |
| N09 | null | a null cut stored in the table | the null move's case |
| N10 | null | a null cut returning an unclamped mate score | the null move's case |
| N11 | null | the mate threat never set | the null move's case |
| N12 | null | the null move's default left on | the options |
| N13 | null | R without its depth term (null_divisor not read) | the null move's conditions |
| N14 | null | the null move at a PV node | the null move's conditions |
| N15 | null | the null move at the root | the null move's conditions |
| N16 | null | the null move with beta a mate score | the null move's conditions |
| N17 | null | the null child not told it was reached by a null move | the null move's case |
| N18 | null | the passed position's side to move left as the node's | the null move's conditions |
| N19 | null | a null search cut short read as finished | the null move's case |
| N20 | null | a q-root reached by the null move not reported as its child | the null move's case |
| N21 | null | the null search made to the node's depth less one (R not read) | the null move's case |
| X04 | review 4-5 (first) | IIR stores the typed result (as_shallower), not the result as found | IIR's entry |
| X07 | review 4-5 (first) | history's b at an IIR node reads d, not d - 1 | history's model |
| X08i | review 4-5 (first) | an IIR node's unproven fallback stored at d | IIR's entry |
| X10 | review 4-5 (first) | reverse futility strict (cut > beta) | the mate in two |
| X11 | review 4-5 (first) | reverse futility not marked skipped in its report | the mate in two |
| X13 | review 4-5 (first) | reverse futility tested against alpha | the mate in two |
| Y01 | review 4-5 (second) | reverse futility's mate guard on alpha lost at the call site (alpha clamped to -kScoreClamp before the rule reads it) | the mate in two |
| Y14a | review 4-5 (second) | step 3's guard without its alpha half (a node whose alpha is mated evaluates for reverse futility or the null move) | the mate in two |
| Y03 | review 4-5 (second) | no table cut while reverse futility is on (reverse futility ahead of the probe's cut) | a deeper table cut |
| Y06 | review 4-5 (second) | the late-move cap at an IIR node read at d, not d - 1 | IIR's later rules |
| Y07 | review 4-5 (second) | board rank's bar at an IIR node read at d, not d - 1 | IIR's later rules |
| Y08 | review 4-5 (second) | late-move reductions at an IIR node read d, not d - 1 | IIR's later rules |
| Y09 | review 4-5 (second) | a reduced child of an IIR node asked to restore d - 1 (the unreduced node's), not d - 2 | IIR's later rules |
| Y10 | review 4-5 (second) | an IIR node cut short returns its result untyped | IIR's later rules |
| Y17 | review 4-5 (second) | IIR at a node whose hint failed to replay (its band not counted as a hint) | IIR's later rules |
| Y11 | review 4-5 (second) | no IIR at a node the null move reached | the null move's case |
| Y12 | review 4-5 (second) | no reverse futility at a node the null move reached | the null move's case |
| D04 | review 4-5 (second) | the late-move cap of the depth asked, not the IIR node searched depth (review D) | IIR's later rules |
| D17 | review 4-5 (second) | rank bar reads the depth asked, not the IIR node searched depth (review D) | IIR's later rules |
| F1 | review 4-5 (second) | (the review finding 1 replanted) check_h_nodes asks IIR of a node cut short in its null search | the null move's case |
| D08 | review 6-8 | the stop ignores a quiet move on an optional board (pulls on whenever a capture may be left) | the caps' case |
| D09 | review 6-8 | a restored child cuts on an entry of the reduced depth (table test reads the depth asked) | the honesty sweep |
| D10 | review 6-8 | the full-depth search again after a shallower fail-high: its cut-short result taken | the reductions' case |
| D11 | review 6-8 | a FULL reduced result (restored / deep entry) inside the window not searched again with the full window | the reductions' case |
| D12 | review 6-8 | the reduced search with the window (-beta, -a), not the null window | the reductions' case |
| D16 | review 6-8 | board-rank pruning's mate guard dropped (RK05 again) | rank pruning's case |
| D18v | review 6-8 | rank() scores a sub-move live and counts its killer hit (D18 on the fixed rank) | the rank |
| F8 | review 6-8 | rank() reads the live score, not the recorded one (finding 8 replanted) | the rank |
| D01 | review 6-8 | (h) at the take: a shallower proven mate kept whole (as_shallower bypassed for mate scores at the call; counted as typed) | MISSED |
| D02 | review 6-8 (caught by it) | (h) at an IIR node: a proven mate returned whole, not as_shallower | the honesty sweep |
| D03 | review 6-8 (caught by it) | cap at the root (call site passes ply 1 for the root) | the caps at depth 1 |
| D05 | review 6-8 (caught by it) | mate guard dropped at the pass-over only | the caps' case |
| D06 | review 6-8 (caught by it) | mate guard dropped at the cap's stop only | the caps' case |
| D07 | review 6-8 (caught by it) | pass-over decided on turns of any kind (captures counted toward the cap) | the caps' case |
| D13 | review 6-8 (caught by it) | a shallower result searched again only when it reaches beta (not when in (a, beta)) | the reductions' case |
| D14 | review 6-8 (caught by it) | the reductions' mate guard reads only the first turn (a mated best ignored) | the reductions' case |
| D15 | review 6-8 (caught by it) | a child asked to restore restores whether or not in check | the reductions' case |
| D19 | review 6-8 (caught by it) | an arrival's score recorded on the board the jump leaves | the rank |
| D20 | review 6-8 (caught by it) | the full-depth search again's result depth not read (r_depth left reduced) | the reductions' case |
| D21 | review 6-8 (caught by it) | late_move_caps default on | the options |
| D22 | review 6-8 (caught by it) | lmr default on | the options |
| D23 | review 6-8 (caught by it) | rank_pruning default on | the options |
| Y02 | review 4-5 (second, caught by it) | a reverse-futility cut reported as an ordinary cut-off (its end mislabelled) | depth three |
| Y04 | review 4-5 (second, caught by it) | no IIR at a child that restored its depth (the two reductions do not add) | the honesty sweep |
| Y05 | review 4-5 (second, caught by it) | IIR's depth test reads the depth asked (the reduced one), not the restored one | the honesty sweep |
| Y13 | review 4-5 (second, caught by it) | a reverse-futility cut returned without done() (no report; result_depth_ left from a deeper call) | depth three |
| Y14v | review 4-5 (second, caught by it) | step 3 evaluates for reverse futility or the null move with a mate score in the window (both halves of the guard left out of inner_evaluation_wanted) | the mate in two |
| Y15 | review 4-5 (second, caught by it) | an IIR node returns a LOWER bound untyped (a proven non-mate lower bound of d - 1 claimed at d) | IIR's entry |
| Y16 | review 4-5 (second, caught by it) | an IIR node reports its result of d - 1 (and still types it), so its parent types it again | IIR's entry |
| P01 | review 2-3 (unrun) | Engine::new_game no longer clears history and killers | the threads case |
| P02 | review 2-3 (unrun) | new_game clears the first search's heuristics only (helpers keep theirs) | the threads case |
| P03 | review 2-3 (unrun) | clear() resets history and killers only behind the table test | a cleared Search |
| P04 | review 2-3 (unrun) | run() does not clear the killers | the killers' model |
| P05 | review 2-3 (unrun) | killer recorded at ply + 1 | the killers' model |
| P06 | review 2-3 (unrun) | scorer reads the killers of ply - 1 | the killers' model |
| P07 | review 2-3 (unrun) | a new killer equal to the second changes nothing (no swap) | killers by hand |
| P08 | review 2-3 (unrun) | the second killer ranks as the first | the bands |
| P09 | review 2-3 (unrun) | history bonus b = min(d, H), not d x d | history's model |
| P10 | review 2-3 (unrun) | history malus given to captures searched before the cut (anchored on the final code) | history's model |
| P11 | review 2-3 (unrun) | a quiet replayed hint not lowered (anchored on the final code) | history's model |
| P12 | review 2-3 (unrun) | history and killers updated by a capture cut-off (anchored on the final code) | history's model |
| P13 | review 2-3 (unrun) | history and killers updated at a q-node in check | history's model |
| P14 | review 2-3 (unrun) | history indexed by the source square | history's index |
| P15 | review 2-3 (unrun) | history indexed by the promoted kind (anchored on the final code) | history's index |
| P16 | review 2-3 (unrun) | history update floors instead of truncating | history's arithmetic |
| P17 | review 2-3 (unrun) | gravity sign wrong on the malus | history's arithmetic |
| P18 | review 2-3 (unrun) | killer hits of a node not summed into the counter | the killers' model |
| P18b | review 2-3 (unrun) | killer hits of a q-node (in check) not summed (planted again with the chain digests left out) | MISSED |
| P19 | review 2-3 (unrun) | history default left on | the self-play case |
| P20 | review 2-3 (unrun) | killers default left on | the self-play case |
| P21 | review 2-3 (unrun) | L = 2H + 2 (the first killer rank leaves its band) | the layout's limit |
| P22 | review 2-3 (unrun) | run() clears history too | history's model |
| P23 | review 2-3 (unrun) | the scorer reads the opponent's history | the bands |
| P24 | review 2-3 (unrun) | clear_heuristics leaves the killers | the killers' model |
| P25 | review 2-3 (unrun) | q-node in check loses the quiet order (planted again with the chain digests left out) | MISSED |
| P26 | review 2-3 (unrun) | killers recorded by a replayed hint's cut (anchored on the final code) | history's model |
| P27 | review 2-3 (unrun) | new killer goes to the second slot, the first kept | the bands |
| P28 | review 2-3 (unrun) | killer keeps every sub-move (keep ignored) (with (void)keep, as KL11) | killers by hand |
| P29 | review 2-3 (unrun) | history read with no effect on the rank (device removed, updates kept) | the bands |
| P30 | review 2-3 (unrun) | killers read with no effect on the rank (device removed, records kept) | the bands |
| SIMC | review 2-3 (unrun) | the same simulated reduction typed by the take rule | ANCHOR 0 |
| P32 | review 2-3 (unrun) | quiet_cutoffs counted with both switches off too (counter moved above the switch test) | every switch off |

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

**The history commit:**

- `t5d-tests`: "total 366 0 3", "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 461 0 0 (461 selected, 679.6 s)" at load averages near 7, the inventory recorded on purpose by its own command (`--write-inventory`) for the cases added: "24 suites, 461 passed, 0 skipped" (the heuristics suite's 15 default cases, the threads suite's 16, the self-play suite's 29). The two thread inventories, recorded by CI's two lines with `--write-inventory`: "24 suites, 147 passed, 314 skipped" and "24 suites, 214 passed, 247 skipped". The split check as CI words it: "24 suites and 461 cases of fractal-tests.tsv, each in exactly one half or named as left out (461 cases held)".
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", "OK" (the two new cases of `--switches`). `shadow_check` "shadow warnings: 0" over the nine sources changed. The workflow file parses as YAML, and it and `tools/inventory/bench-signature.txt` are `f05be36`'s byte for byte.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each; with `--switches history` 974511772856051999 and at 10,000 nodes 13870111675222487268, "findings: 0" each (figures).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".

**The review's commit:**

- `t5d-tests`: "total 366 0 3", "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 461 0 0 (461 selected, 873.3 s)" at load averages 9 to 17, "inventory: 24 suites as recorded (fractal-tests.tsv)": the heuristics suite still has 15 default cases (one removed as the sweep's own rows, one added), so no inventory changed and none was recorded again.
- `check_provenance`, `check_docs`, `copy_check` ("225 files of this repository", "0 match(es) to settle, 3 waived"), `check_search_calls` ("15 search sources, 0 findings"), the tools' tests ("Ran 133 tests", "OK") and `shadow_check` ("shadow warnings: 0") as for history.
- The long cases (`--long long_heuristics_`, Release): both passed, 918 searches in the sweep's long case (six rows to depth 2 over the 83 positions: the every-switch-off row with quiescence 2 held 1,060 claims of the main search's nodes, 272 of the roots', where the three-strikes rule had passed most of them over) and NM15 (a) with history on every position (321 roots equal to the reference, 46 passed over), 498.9 user s and 241 MB at most, load averages 7 to 14.
- The search check: the four lines and `--switches history` (974511772856051999; 13870111675222487268 at 10,000 nodes) as for history, "findings: 0" each; `check_bench` and `check_selfplay --short` "as pinned".

**The killers commit:**

- `t5d-tests`: "total 366 0 3", "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 464 0 0 (464 selected, 2038.5 s)" at load averages 17 to 37, the inventory recorded on purpose by its own command for the three cases added: "24 suites, 464 passed, 0 skipped" (the heuristics suite's 18 default cases). The two thread inventories, recorded by CI's two lines with `--write-inventory`: "24 suites, 147 passed, 317 skipped" and "24 suites, 214 passed, 250 skipped" (the heuristics suite's row in each). The split check: "24 suites and 464 cases of fractal-tests.tsv, each in exactly one half or named as left out (464 cases held)". (The killers' model case was made cheaper after that run, for the sanitisers, with no case added or removed; it and every fault that it catches were run and planted again on the committed form.)
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", "OK"; `shadow_check` "shadow warnings: 0" (search.hpp, search.cpp, engine.cpp, the suite). The workflow file and `tools/inventory/bench-signature.txt` are `f05be36`'s.
- The long cases (`--long long_heuristics_`, Release): both passed: the sweep's long case 1,377 searches (nine rows to depth 2 over the 83 positions, history and killers under quiescence 4 among them), NM15 (a) with killers and history on every position (535 roots equal to the reference, 46 passed over, 450 killer sub-moves ranked); 1,195.0 user s and 206 MB at most, load averages 9 to 35.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each; `--switches history,killers` 12445899661269530605, and 799350130823785506 at 10,000 nodes, "findings: 0" each (figures).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".

**The reverse-futility commit:**

- `t5d-tests`: "total 366 0 3", "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 467 0 0 (467 selected, 10958.9 s)" (the wall time holds about two and a half hours in which the session paused every run while the battery charged; load averages 8 to 70 otherwise), the inventory recorded on purpose by its own command for the three cases added: "24 suites, 467 passed, 0 skipped" (the heuristics suite's 21 default cases). The two thread inventories, recorded by CI's two lines with `--write-inventory`: "24 suites, 147 passed, 320 skipped" and "24 suites, 214 passed, 253 skipped". The split check as CI words it: "24 suites and 467 cases of fractal-tests.tsv, each in exactly one half or named as left out (467 cases held)".
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", "OK"; `shadow_check` "shadow warnings: 0" (search.hpp, search.cpp, the suite). The workflow file parses as YAML, and it and `tools/inventory/bench-signature.txt` are `f05be36`'s.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each; `--switches history,killers,reverse_futility` 5337023107824995531, and 10257201554611999217 at 10,000 nodes, "findings: 0" each (figures).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".
- The long cases were not run for this commit; they are run on the IIR commit's tree, which holds this one's rows.

**The IIR commit:**

- `t5d-tests`: "total 366 0 3", "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 470 0 0 (470 selected, 2169.1 s)" at load averages 16 to 90, the inventory recorded on purpose by its own command for the three cases added: "24 suites, 470 passed, 0 skipped" (the heuristics suite's 24 default cases). The two thread inventories, recorded by CI's two lines with `--write-inventory`: "24 suites, 147 passed, 323 skipped" and "24 suites, 214 passed, 256 skipped". The split check: "24 suites and 470 cases of fractal-tests.tsv, each in exactly one half or named as left out (470 cases held)". (The sanitiser sample's extra index, added after, changes no case.) The heuristics suite's 24 default cases alone: 327.4 user s, 1,858.3 x 10^9 instructions, 166 MB at most, load averages near 12: a little past the design's "about 300 s"; its two dearest are the honesty sweep (158.4 user s) and the IIR chain digest (69.0).
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", "OK"; `shadow_check` "shadow warnings: 0" (search.hpp, search.cpp, the suite). The workflow file parses as YAML, and it and `tools/inventory/bench-signature.txt` are `f05be36`'s.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each; `--switches history,killers,reverse_futility,iir` 5337023107824995531, and 10257201554611999217 at 10,000 nodes, "findings: 0" each (figures; the same as without IIR, which nothing at depth 2 reaches).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".
- The long cases (`--long long_heuristics_`, Release, on this commit's tree, so reverse futility's rows too): both passed: the sweep's long case 2,037 searches (every row of depth 1 or 2 to depth 2 over the 83 positions, reverse futility's three rows and its quiescence-4 row among them; the three rows of depth 3 over the 12 positions of `depth_three_sweep_positions()`, IIR under quiescence 4 among them), NM15 (a) with killers and history on every position (535 roots equal to the reference, 46 passed over); 2,358.7 user s and 217 MB at most, load averages 10 to 21. Reverse futility far from its defaults under quiescence 2 held 19,396 claims and 6,626 stored claims (1,018 of the main search's nodes, 272 of the roots'), under quiescence 0 with the limit off 31,904 and 952 (32,856, 438), under quiescence 4 22,917 and 4,384 (536, 162); IIR alone under quiescence 4 held 1,705 claims and 859 stored claims (216, 2). The first run failed on that last row's floor alone, which was first written as 2,000 claims before the row had run (1,705 held, no claim false): its floors are now the other depth-3 rows' (1,000 and 100), set from the first run, and the second run passed.

**The review's commit for reverse futility and IIR** (`heuristics: the review of commits 4 and 5 (reverse futility and IIR) closed`, `3abbe20`; Release, Apple clang 15.0.0, 9 December 2026, load averages 8 to 48):

- `t5d-tests`: "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 481 0 0 (481 selected, 2534.0 s)", "inventory: 24 suites as recorded (fractal-tests.tsv)": no case was added or removed (the edge, the IIR case's fallback and history's IIR run are parts of existing cases), so no inventory was recorded again.
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "0 match(es) to settle, 3 waived" (the three waivers as before); `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", "OK"; `shadow_check` "shadow warnings: 0" (search.cpp, search.hpp, the suite, fractal_searchcheck.cpp). The workflow file parses, and it and `tools/inventory/bench-signature.txt` are `f05be36`'s.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each; with `--switches history,killers,reverse_futility,iir,late_move_caps,lmr,rank_pruning` 3953747515176712902, and 13763012780783584041 at 10,000 nodes, "findings: 0" each (figures, as for rank pruning's commit: the suite alone changed).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".

**The null move's commit** (Release, Apple clang 15.0.0, 9 December 2026, load averages 8 to 113 with other runs beside it):

- `t5d-tests`: "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 484 0 0 (484 selected, 4290.9 s)", the inventory recorded on purpose by its own command (`--write-inventory`) for the three cases added: "24 suites, 484 passed, 0 skipped" (the heuristics suite's 38 default cases; after that run the built case gained its last part, "a null cut worth a mate", for the fault N10, and was run alone: it passed, no case added). The two thread inventories, recorded by CI's two lines with `--write-inventory`: "24 suites, 147 passed, 337 skipped" and "24 suites, 214 passed, 270 skipped". The split check as CI words it: "24 suites and 484 cases of fractal-tests.tsv, each in exactly one half or named as left out (484 cases held)".
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings" (no search source added: the null move is in `src/search.cpp`); the tools' tests "Ran 133 tests", "OK"; `shadow_check` "shadow warnings: 0" (search.hpp, search.cpp, the suite, fractal_searchcheck.cpp). The workflow file parses as YAML, and it and `tools/inventory/bench-signature.txt` are `f05be36`'s.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each. With ALL EIGHT ON (`--switches history,killers,reverse_futility,iir,late_move_caps,lmr,rank_pruning,null_move`): 3953747515176712902 on CI's parameters, and 13763012780783584041 at 10,000 nodes (467 positions, 2,686,601 nodes), "findings: 0" each (figures, not pins). They equal the seven's: the search check searches to depth 2, where no node below the root has the null move's `null_min_depth` of 3, so at its defaults the null move searches nothing there (the suite's rows and digest reach it with `null_min_depth` 1).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".

**The second review's commit for reverse futility and IIR** (`heuristics: the review of commits 4 and 5 (reverse futility and IIR) closed`, the second of that name; Release, Apple clang 15.0.0, 14 December 2026, load averages 5 to 21 with another review's runs beside it):

- `t5d-tests`: "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 485 0 0 (485 selected, 1104.9 s)", the inventory recorded on purpose by its own command (`--write-inventory`) for the case added: "24 suites, 485 passed, 0 skipped" (the heuristics suite's 39 default cases). The two thread inventories, recorded by CI's two lines with `--write-inventory`: "24 suites, 147 passed, 338 skipped" and "24 suites, 214 passed, 271 skipped". The split check as CI words it: "24 suites and 485 cases of fractal-tests.tsv, each in exactly one half or named as left out (485 cases held)".
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", "OK"; `shadow_check` "shadow warnings: 0" (search.hpp, search.cpp, the suite, fractal_searchcheck.cpp). The workflow file parses as YAML, and it and `tools/inventory/bench-signature.txt` are `f05be36`'s; the self-play pins' files, `tests/test_legality.cpp` and `engine/tests/test_detectors.cpp` are `9083146`'s.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each; with all eight on (`--switches history,killers,reverse_futility,iir,late_move_caps,lmr,rank_pruning,null_move`) 3953747515176712902, and 13763012780783584041 at 10,000 nodes (467 positions, 2,686,601 nodes), "findings: 0" each (figures, as at the null move's commit: the search's code changed only in two reports a hook reads).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".

**The review's commit for the caps, the reductions and rank pruning** (`heuristics: the review of commits 6 to 8 (caps, reductions, rank pruning) closed`; Release, Apple clang 15.0.0, 14 and 15 December 2026, load averages 3 to 8 with the final fault run beside it):

- `t5d-tests`: "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 485 0 0 (485 selected, 1078.6 s)", "inventory: 24 suites as recorded (fractal-tests.tsv)": no case was added or removed (the parts added are of existing cases), so no inventory was recorded again. Every chain digest is reproduced, the rank commit's and the null move's among them (history and rank pruning on, with `rank()` reading the recorded score).
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", "OK"; `shadow_check` "shadow warnings: 0" (search.hpp, search.cpp, the suite, fractal_searchcheck.cpp). The workflow file parses as YAML, and it and `tools/inventory/bench-signature.txt` are `f05be36`'s; the self-play pins' files, `tests/test_legality.cpp` and `engine/tests/test_detectors.cpp` are `9083146`'s.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each; with all eight on 3953747515176712902, and 13763012780783584041 at 10,000 nodes (467 positions, 2,686,601 nodes), "findings: 0" each (figures: the same as before `rank()` read the recorded score).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".

**The closing** (`heuristics: the closing of the piece`; Release, Apple clang 15.0.0, 15 December 2026, load averages 2 to 4 with the final fault run beside it; the final tree: the review of commits 6 to 8's commit with the closing's suite, whose changes are of a sanitiser build's sample alone, and this report):

- `t5d-tests`: "inventory: 29 suites as recorded (t5d-tests.tsv)".
- Fractal's suites: "total 485 0 0 (485 selected, 774.9 s)", "inventory: 24 suites as recorded (fractal-tests.tsv)": no case added or removed (the final tree, after the closing's last change to the suite; the run before it, 820.4 s, also passed). The heuristics suite's 39 default cases alone (each in one run, 02:39 to 02:46, load averages 3 to 4): 393.3 user s, 5,844 x 10^9 instructions, 992 MB at most: past the design's "about 300 s" (the IIR commit's 24 cases took 327.4) and within its 1 GB; the reviews' closings added the rules of `check_h_nodes` at every node and the parts that close their findings.
- `check_provenance` "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing"; `check_docs` "0 problem(s)"; `copy_check` "225 files of this repository", "0 match(es) to settle, 3 waived"; `check_search_calls` "15 search sources, 0 findings"; the tools' tests "Ran 133 tests", "OK"; `shadow_check` "shadow warnings: 0" (search.hpp, search.cpp, the suite, fractal_searchcheck.cpp). The workflow file parses as YAML, and it and `tools/inventory/bench-signature.txt` are `f05be36`'s; the self-play pins' files, `tests/test_legality.cpp` and `engine/tests/test_detectors.cpp` are `9083146`'s.
- The search check on CI's parameters: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults), "findings: 0" and "checksum as expected" each; with all eight on 3953747515176712902, and 13763012780783584041 at 10,000 nodes (467 positions, 2,686,601 nodes), "findings: 0" each (figures).
- `check_bench`: "the signature is 15630643317106850130, as pinned"; `check_selfplay --short`: "the short run's slice checksum is 15889321310518509463, as pinned".
- The long cases (`--long long_heuristics_`, Release, the final tree; 15 December 2026, 01:42 to 02:10, load averages 3 to 4): both passed. The sweep's long case made 3,423 searches (every row to depth 2 over the 84 positions and every row of depth 3 over the 12 of `depth_three_sweep_positions()`; the rank row under quiescence 4, now with the limit off, skipped 1,381 turns and held 23,255 claims and 4,754 stored claims); NM15 (a) on every position found 545 roots equal to the reference, exact and proven (46 passed over), 127,771 claims held. 1,637.4 user s, 26,601 x 10^9 instructions, 1,471 MB at most.
- The sanitisers: every default case under address and undefined behaviour on the widest path, the scalar path and with the full sample passed ("The suite under the sanitisers", the final tree).
- `oracles/harness.py verify` and `gate --tier commit` were not run: they cannot run in a worktree (the session runs them on the main tree).

## Pins

**No pin moved** in the helper's commit, the machinery's, history's, the review's, the killers', reverse futility's, IIR's, the second review's, the late-move caps', late-move reductions', board-rank pruning's, the third review's (of reverse futility and IIR), the null move's, the second review of reverse futility and IIR's, the review of the caps, the reductions and rank pruning's or the closing, and none moves in any of the nine commits of the builders (the ninth delegate's condition 2: every switch is committed off; the tenth commit, which turns all eight on, records them once). Each commit printed: the bench's signature 15630643317106850130 "as pinned"; the search check on CI's parameters 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`), 15845254965699778106 (`--heuristics off`) and 15845254965699778106 (the defaults: the same search until the last commit), "findings: 0" and "checksum as expected" each; the self-play short run 15889321310518509463 "as pinned". Nobody ran `check_bench.py --record` or `check_selfplay.py --record` after the decision; the slice itself is the session's, on the ninth commit's tree.

**Figures, not pins.** What history alone gave when it was on by default (the bench's signature 3054941862574728927; the default line 974511772856051999; the refused slice 6440511451888719879, 29 verdicts, 10 at the cap, 1 undecided) is in the History section, "With history on by default: figures, not pins". `tools/inventory/bench-signature.txt` and `.github/workflows/ci.yml` were restored from `f05be36` by `git checkout`, not typed. The driver's pins and the quiescence piece's pins take `set_heuristics(false)` (each the earlier piece's search, as the quiescence piece set `quiescence_turns = 0` at the driver's pins); none of their numbers changed.

## What the engine gets from the eight on

The engine object builds every search from `SearchOptions`' defaults (`Engine::search_options()`), so whatever the defaults are reaches 5DUCI's `go`, `fractal bench`, `fractal-selfplay` and every thread of Lazy SMP alike; no 5DUCI option, setter or flag of `fractal` or `fractal-selfplay` sets a switch (the ninth delegate's condition 36), and none was added. With every switch off by default, as this piece leaves the tree, the engine searches as the quiescence piece did, node for node (every pin as pinned). When the tenth commit turns the eight on:

- **5DUCI**: each `go` searches with all eight; history is kept across the `go`s of a game on each thread and emptied by `ucinewgame`'s new game on every thread (`Engine::new_game`, the history commit's one edit); killers are emptied at each search. The protocol's text does not change; `info` lines report iterations as before.
- **Time management** reads complete iterations only (the driver's rule, unchanged): the devices change how many nodes an iteration takes and so how deep a timed search gets (the null move alone took the bench's positions ten depths further under its 5,000-node limit, all eight seventeen: "The whole piece, measured"), never what an iteration reports.
- **The bench** (`fractal bench`): its signature moves (a pin of the tenth commit). The tree offers no way to run `fractal bench` with the switches on before then without a new flag, which the delegate forbids; the measurement of this report runs the bench's 24 positions under the bench's own node limit through the search's API instead (the rows "depths completed under the bench's limit").
- **Self-play** (`fractal-selfplay`): both self-play pins move; the slice is recorded once by the tenth commit's `--record`, under the ninth delegate's conditions 11 to 23.
- **The search check** (`fractal-searchcheck`): CI's default line's `--expect` moves; the `--driver plain` and `--heuristics off` lines do not. With all eight on through `--switches` it printed 3953747515176712902 on CI's parameters and 13763012780783584041 at 10,000 nodes, "findings: 0" each (figures).

## For the tenth commit

What must change when the defaults go on (the ninth delegate's conditions 11 to 19), found by this builder in the tree as it stands:

- **The options case** (`heuristics_options_every_switch_off_and_every_number_its_default_and_range`): its `default_on` map says off for all eight; it must say on for all eight. `plain()` keeps every switch off (its check stays). The tag case reads the defaults back through `Search::tag()`; it needs no change but its printed defaults.
- **The cases that set switches**: every case of the heuristics suite sets the switches it tests itself (`set_heuristics(false)` and then its own, or `all_on_far`, `all_eight_far`, `chain_options`): none rests on a default (the amendment's item B.4). `h_options()` leaves the switches at the defaults by design ("a case sets them"); every case that uses it sets them. The chain digests (`kSwitchesOff`, `kHistoryAlone`, `kHistoryKillers`, ..., `kAllEight`) are recorded with switches set explicitly, so they do not move; `kAllEight` holds all eight at the numbers the case sets (`null_min_depth` 1, `null_base` 0, `iir_min_depth` 2), not at every default.
- **Engine-level cases that must pass by the defaults** (condition 12): `threads_a_new_game_clears_every_threads_history_and_killers`, `selfplay_game_alone_equals_game_in_run` and `selfplay_game_streams_independent`; today the first sets history and killers through `EngineSeams::search_options`, and the case `selfplay_game_alone_equals_game_in_run_with_history_and_killers_on` through the tool's seams.
- **The pins** (condition 13): the bench's signature (the same on the NEON and scalar paths); the three default lines' `--expect` in `.github/workflows/ci.yml`, with "findings: 0" there and at 10,000 nodes; both self-play pins by one `--record`. The `--driver plain` line and both `--heuristics off` lines do not move. The other suites' pinned digests are of searches that set the switches off (`set_heuristics(false)`) or the plain driver, and do not move; the tenth commit's run of the whole suite shows any that does.
- **The faults kept for it** (only a default-on tree can show them; not planted here): each device's default left OFF (the inverses of K19, KL08, RF08, IR06, CP08, LR13, RK09 and N12, and of the review of commits 6 to 8's D21, D22 and D23, which are CP08, LR13 and RK09 again); `plain()` leaving a switch on (C14, and K20 for history; the same for each of the other seven); the engine-level cases above passing only because a seam sets the switches (each with its seam taken out); the determinism case (`heuristics_a_cleared_search_is_a_new_one_counter_for_counter_with_and_without_a_table`) by the defaults.
- **The report**: "Result", "Pins" (old to new, with reasons), ruling 1 and the delegate's item, and each device's "switch off by default" line.

## Delegate decisions

(The session writes the ninth delegate's item here at the merge, with the comparison's tables.)

## Rulings needed

Each ruling with what was built, the alternative and a recommendation. Ruling 1's place is the session's (the ninth delegate's decision of 8 December 2026).

1. (Ruling 1's place: the session writes it at the merge, from the ninth delegate's decision of 8 December 2026.)
2. **An IIR node types every result it returns, a verdict's among them.** As built: a node that reduced itself returns as_shallower of whatever it found, so a mated verdict found there is returned as a proven UPPER bound (the loss half, still proven) and a stalemate's 0 as unproven, though both hold at every depth; its entry stores the verdict as found (EXACT, proven, at kMaxPly), so a later probe still reads it whole. The alternative returns a verdict as found, since a node with no legal turn has none at any depth; it is one more case in the one place the typing is made. **Recommended:** confirm: the design's section 1 has the reduced node return as_shallower of its result without exception, the loss is only a stalemate's proof through the reduced node and the distance half of a mate, and the entry keeps both.
3. **Reverse futility's mate guard reads both edges of the window.** As built: no cut when alpha or beta is a mate score (the design's extension of 6.3's guard to the two cuts). A node that is no PV node has a null window, so alpha's test differs from beta's only at the window (−kMateLeast, −kScoreClamp), where the parent's best is exactly kScoreClamp. The alternative reads beta alone, as the cut's test does. **Recommended:** confirm: it keeps the guard one rule for every device, and it costs one comparison.
4. **The search at 4,096 playable boards is held at the layout, not searched (the review of commits 2 and 3, H4).** As built: `heuristics_the_layouts_limit_with_killers_or_history_on` holds that with killers or history on and the default `history_max` a position of 4,095 playable boards has a layout and one of 4,096 has none; a position past the limit builds no generator and goes to the detector (header comment, "The budget rule"), as any unfit layout does with every switch off. No search of a position of 4,096 playable boards was made: no built position has that many, and the tiny set-ups' reach no more than a few dozen. The alternative is a case that builds such a position (`wide_position` with 4,096 boards) and searches it to depth 1 with killers or history on, asserting the end Unfit at the root and the detector's answer. **Recommended:** accept, and build that case with the sizing of the budgets, where positions of that width are first measured.
5. **The caps' guard case holds a kept proof, not an escape (the design's (b)).** As built: the probe over the honesty sweep's depth-three positions met the guard at two nodes, each of whose turns were all mated, so the case requires the guard to keep the cap from them and the node to prove its loss (true of the reference), and prints the escapes it finds (none). The alternative is a built position where the defender's escape is a quiet turn ordered after a quiet turn into mate, which on a timeline's first board needs the mate below the root and so a defender that cannot leave its board for the past. **Recommended:** accept; the escape is a case for the null move's built positions, which need such mates too.
6. **The reductions' built positions (h) and (j) are not built; (g) is.** As built: (e), (f) and the CUT SHORT rule are built and required, and (g), a reduced child's proven win at the reduced depth taken as its LOWER half, is built by the review of commits 6 to 8's closing (`reduced_win_position()`); (h) and (j) are not built ("Late-move reductions"). `as_shallower`'s own case catches the fault (h) names inside the function; at its call (`take()`, the review's D01) it is argued: a reduced child's EXACT proven mate below the unreduced depth arises only from a table cut on such an entry at a child not in check, a checkmated child restoring its depth ("The reviews"). The alternative is (h)'s position, quiescence 4 with a capture line that mates later than a quiet mate in one, reached through a reduction whose child cuts on the longer mate's EXACT entry. **Recommended:** accept for G1, and build (h) with the 1,000 games' positions, where such entries can be found rather than composed.
7. **At the defaults, a PV node reduces nothing below depth 6.** As built: r = `lmr_r` 1 less `lmr_pv_less` 1 is 0, so the root and every PV node search every turn at full depth until the deeper reduction (d >= 6, 12 turns). The design's words give that; nothing is tuned. The alternative is `lmr_pv_less` 0 or `lmr_r` 2, which is a starting value for G3's ablations, not G1's. **Recommended:** accept, and name it for G3.
8. **Board-rank pruning's root fault is argued, not caught (RK06); its guard fault (RK05) is caught.** As built: the rank case searches Misc - Timeline Strategos at depth 5 with the devices before rank pruning at their defaults, where a turn weighed past its bar under a mated best is kept, and `check_h_nodes` holds every weighed turn (the review of commits 6 to 8's closing: RK05, as D16, fails it); the root is a PV node in every search the suite makes, so RK06 (rank pruning at the root) changes none. The alternative for RK06 is a search whose aspiration window has width one or less (an `aspiration_delta` of 0), which no case sets. **Recommended:** accept RK06 as equivalent.
9. **The result's depth and `as_shallower`: one member and one function type every result of less depth than its user needs.** As built: every return of a node and a q-node leaves, as its last act, the depth its result holds at (`result_depth_`, `NodeReport::result_depth`): the depth asked, the restored depth of a reduced child that restored, the entry's depth at a table cut, the depth asked at an IIR node; the caller reads it at once, and the take rule (`taken_result`) takes a child's result whole when that depth reaches the depth it searched the child for, and `as_shallower` of it when less, so that only a proven win as LOWER and a proven loss as UPPER keep their proof; an IIR node returns `as_shallower` of what it stored. Those two places are the only typing; `check_h_nodes` holds every node's result at its result depth and every stored proof at its stored depth against the reference, and the review of the machinery (F3 to F5) and of commits 4 and 5 hold the counts and depths. The alternative is a depth carried in `SearchResult` itself, which every caller would then read; or no typing, every result of a reduced search taken unproven. **Recommended:** confirm; the member adds no field to the result that the table, the driver or the protocol reads, and the halves kept are the ones that hold deeper (the header comment's proof).
10. **Every number of the heuristics is a field of `SearchOptions` with the fourth delegate's starting value, range-checked and in the table's tag.** As built: 21 rows of `kHeuristicRanges` (`late_move_cap`'s four elements one row), each default the spec's where it gives one (the caps 20, 32, 44, 56 and their PV factor 4; the rank rule's 12, 6 and 2; the null move's 3, 2 and 4 and its two pieces; IIR's 4) and the delegate's elsewhere (`history_max` 16,384, `killer_moves` 4, `rfp_depth` 4, `rfp_margin` 120, the reductions' 3, 4, 6, 12, 1, 2, 1); `check_options()` refuses a value past its range, and `TableTag::HeuristicsTag` holds every one, so that a table is never shared between searches whose numbers differ. Nothing was tuned: no measurement of this piece moved a number. The alternative is constants, which the delegate's condition 3 refuses, or fields outside the tag. **Recommended:** confirm, and leave every value to G3's ablations (spec 12.3).
11. **Reductions apply at PV nodes and at the root (the first turn never reduced), `lmr_pv_less` 1 less there.** As built: the design's section 6; at the defaults r = 1 − 1 = 0 at a PV node below `lmr_deep_depth`, so the root and the principal line reduce nothing until d ≥ 6 with 12 turns searched (ruling 7). The alternative keeps the root unreduced at every depth, or reduces PV nodes by the full `lmr_r`. **Recommended:** confirm the rule as written; the starting value is G3's to move.
12. **The null move's piece condition reads one active board, and royals count.** As built: `null_move_pieces` counts, on each active board (rulebook R2: the latest board of an active timeline, in the present or not, whoever is to move there), the mover's pieces that are neither a Pawn nor a Brawn, kings and royal queens among them; one board must hold `null_min_pieces` (2); boards are not summed. So a king and one knight on one board allow it, a king and pawns do not. The alternative does not count royals (a king and two pieces needed: the classical zugzwang guard of "no pieces but pawns and the king"), or sums every active board, or reads the boards in the present only. The design's (d) shows what the guard is for: its zugzwang has a king and a knight, which the condition as built lets through, and the null move's cut there is an unproven LOWER bound whose full-width value is 400 lower. **Recommended:** the owner's choice; as built the spec's words ("two non-pawn pieces") are read with the king a piece. If the alternative is taken, it is one line of `null_move_pieces` and the unit case's three expectations.
13. **A killer holds the first `killer_moves` (4) sub-moves of its turn.** As built: a turn of more sub-moves keeps its first four, in the turn's order; an option on any board is a killer sub-move when it equals a held one. FIGURES (all eight on, the bench's 24 positions to depth 4, the measurement below): 197 of the 5,668 quiet turns that cut off in the searches to depth 4 had more than four sub-moves (3.5%); with history and killers alone on, 2 of 24,018 (the rank commit's arm). The alternative holds every sub-move (an array of the turn's size), or `killer_moves` sub-moves chosen by the boards in the present. **Recommended:** confirm the starting value and measure the share again on the 1,000 games, where turns of many timelines are met.
14. **History is kept across the searches of a game and cleared at a new game.** As built: one table a `Search` (one a thread), kept across `run()` and across iterations, emptied by `clear()` and by the engine's new game on every thread's search (`Search::clear_heuristics`); killers are cleared at each `run()`. NE4 holds as for the table: the same search from a cleared Search gives the same counters (the cleared-search case). The alternative halves history at each `run()` (an age), or clears it at each `go`. **Recommended:** confirm for G1; an age is a G3 question, and it would move the self-play pins.
15. **The sanitiser sample, and the suite past the common brief's guide.** As built: the heuristics suite's sweeps take `sampled()`'s stride of 16 over the long lists and every `kSanitiserNe4Stride`-th element of the short lists of sweeps (the depth-2 and depth-3 position lists, the chain digests over `positions()`), with the positions a device fires at alone added by name (index 10 and 11 at depth 2, index 1 at depth 3), and the full-sample switch `FRACTAL_FULL_SAMPLE` taking every element; built positions run whole. Measured at the final tree under address and undefined behaviour (each case alone, 15 December 2026, load averages 3 to 6): 867.7 user s and 18,283.7 x 10^9 instructions on the widest path, 2,363.2 and 47,563.8 x 10^9 with `FRACTAL_SIMD=scalar`, 2,102.1 and 44,844.6 x 10^9 with the full sample on the widest path; every case passed on every path ("The suite under the sanitisers", the final tree). That is past the guide of about 1,900 and 3,500 x 10^9 instructions on the two paths, as the IIR commit's was. The alternative is a larger stride (the brief forbids raising it) or fewer built positions under the sanitisers (forbidden: built cases run whole). **Recommended:** the session divides the scalar-path job by suite before the merge (ruling 44 of `G1c-driver.md`, allowed once), as the brief foresees, with the heuristics suite a job of its own on each path; if one job cannot hold it, the three dearest parts added by the reviews' closings (the searches again cut short, the null move's node limits with IIR, Strategos at depth 5) can be sampled by a named constant in a sanitiser build without losing a kind.
16. **What the measurements show that the owner should see (nothing tuned from any of them).** The null move's saving comes with a fall in root-turn agreement: on against off with the seven others on, the root's turn at depth 4 differs at 2 of 15 positions and exact root values by 40.5 on average, while the nodes to depth 6 fall by two fifths ("The null move"); all eight together against none, 2 of 14 and 69.4, the nodes to depth 6 by nine tenths ("The whole piece, measured"). No device's re-search share is near 1: reductions searched again after a shallower result above alpha are 9.3% of those made with all eight on (6.5% in the reductions' own measurement). Stopped generators rose under three devices measured alone (history 260 to 366, killers 366 to 444, the caps 419 to 652, all at positions both arms leave at the cap of 200,000 nodes; reverse futility 33 to 243 and stopped detector calls 15 to 118 at Very Small - Open; rank pruning by one at Misc - Timeline Formations) and fell under the reductions and the null move; with all eight on against none, stopped generators fall (260 to 245) and stopped detector calls fall (19 to 11). **Recommended:** keep the root-turn agreement and the stopped counts among the figures the tenth commit and G3's ablations report; nothing to decide at G1.
17. **The all-eight row's numbers are not `all_on_far`'s.** As built: `all_eight_far` sets reverse futility at depth 1 alone and every late-move cap 8 (deepening off), because with `all_on_far`'s numbers reverse futility (every depth, a margin of 0) cut every node the null move could reach, and caps of 1 stopped every node before the rank rule, so that in every every-switch-on row neither the null move nor rank pruning fired (a probe of 9 December 2026). With `all_eight_far` all eight fire in one search (quiescence 0, the limit off, depth 3); under quiescence 2 and 4 rank pruning does not, and those rows require the other seven. The alternative keeps `all_on_far` and asserts the devices that fire in it, which leaves the null move and rank pruning unseen together with the rest. **Recommended:** accept; `all_on_far` and its rows are unchanged beside it.
18. **The design's (c) holds its node's rules, not its claims.** As built: the mate-threat search (depth 5 on the bootstrap net) is held by every rule of `check_h_nodes` but its claims are not held to the reference: from ply 4 they took 232 user seconds and 1,541 x 10^9 instructions in Release, against 1.5 s without, which the sanitiser jobs could not carry. The null move's claims are held by the sweep's rows (198,024 claims in the quiescence-0 row alone) and by (d). The alternative holds them in a `long_` case. **Recommended:** accept, and add the long case if a later change touches the threat.
19. **A sub-move's rank reads the score the generator was given, not a live one (the review of commits 6 to 8, finding 8).** As built since that review's closing: the scorer keeps each move's score as it gave it on the board the move leaves, and `rank()` counts the recorded options of that board scored strictly higher than that recorded score; before, it scored the sub-move again with the live history, which quiet cut-offs in the node's subtree (the same mover two plies down) change after the generator was built, so that a move's own old entry could count as higher. Both are sound (a skip is a skip); the change moved no pin and no chain digest (the rank commit's and the null move's digests, both with history and rank pruning on, are reproduced unchanged), so no decision of those searches had met the drift. The alternative keeps the live score, which the design's words ("the options ... that scored strictly higher under the node's scorer", one binary search a rank) do not describe. **Recommended:** confirm.
20. **Ten planted faults of the final table are not caught by a case that is not a pin: five are equivalent, three change no search the suite makes, two are caught by chain digests alone.** As built (the fault table on the final tree, "Faults planted"): LR03 (the first turn reduced: `lmr_after` is 1 or more, so no turn is reduced before one has been searched, and the guard holds there too), LR15 and R18 (`r_depth` not updated after PVS's search again: that search is at d - 1, the depth needed, so the take rule takes either result whole), KL12 (killers read with their switch off: they are recorded only with it on and cleared at each run, so with it off they are empty) and K10 (the quiescence scorer's role test dropped: the scorer made for a q-node takes no quiet order, so its quiet rank is 0 either way) are equivalent; RK06 (rank pruning at the root: the root is a PV node in every search but one whose aspiration window has width one or less), CP01 (a cap's pass-over not marked a skip: every pass-over in the suite is followed by the cap's stop or a cut-off) and D01 (a shallower proven mate kept whole at `take()`: only the design's (h), ruling 6) change no search the suite makes; P18b (a q-node's killer hits not summed into the counter) and P25 (a q-node in check ordering its evasions with no quiet order) change no claim and are caught by the killers' and IIR's chain digests alone, since no search of a case that is not a pin reaches a q-node in check that scores a killer sub-move. The alternative is a case for each of the five not equivalent: a search with an `aspiration_delta` of 0, a capped node whose bound reads a capture that is no legal turn, (h)'s position, and a search with killers, quiescence and reductions whose q-nodes in check at a shallow ply score killer sub-moves (the long all-eight rows' kind) with the reports' killer hits held to the counter. **Recommended:** accept the five as equivalent; build the q-node search for P18b and P25 with the tenth commit, whose defaults put killers, quiescence and the reductions in every search; keep the other three for the 1,000 games' positions.

# G1c: the evaluation's share of search time (NN12's tool)

**This piece is the tool that measures NN12, with its tests and this report. It is not the measurement.** The measurement of record is the desktop's, on the finished search; the readings below are the session's laptop's, for scale only, and nothing here says NN12 is met or not met.

- **The machine and the compiler.** Every figure here is the session's MacBook Air (Apple M4, 10 cores, 16 GB, macOS) under Apple clang 15.0.0 with libc++, Release (`-O2 -DNDEBUG`), warnings as errors, the NEON kernel path, unless its line says otherwise. The machine was shared with other agents' builds and runs throughout; each time is given with the load average beside it.
- **The workload needs a ruling.** Spec §8.5 asks for "a fixed-depth, one-thread search over Phase 0's human-position buckets". A plain fixed depth with no limit runs here at depth 1. At depth 2 some positions do not finish in any time a run can spend: 6 of the 48 positions of every 500th turn start of each bucket pass 200,000 nodes, and one of them passes 100,000 nodes at depth 1 before its second iteration starts ("The workload"). Ruling 1 asks which workload is of record.
- **Evaluation time is the evaluator's own four timers,** read through `Search::evaluator()`. No seam was added to the search or the evaluator, and nothing of the search, the net, a budget or a default changed. No flag or setter was added to `fractal` or `fractal-selfplay`.
- **No pin moved.** The bench's signature, the search check's four lines and the self-play short run print what they printed ("Checks").

Step 10 of spec §14.2, its last piece: "Then measure the evaluation's share of search time [NN12]." It was built on `phase-1c-search` at `630cfc5` (the whole search: quiescence, and the eight pruning heuristics behind switches that are all off by default), in a worktree, on 21 December 2026. Its commits: `1afe9ea` (the tool, its library and its suite), `cb0e285` (CI's smoke line; the refusal case holds each refusal), `bb91639` (a planted count the case let past, closed), `719d2d7` (the linux-arm step moved clear of the kept-out commit's hunk), and the commit that holds this report.

## What it is

| File | What it holds |
| --- | --- |
| `tools/bench/evalshare.hpp`, `tools/bench/evalshare.cpp` | New. The library `fractal_evalshare`: the positions and their buckets, the search's options from the command line, one search of one position timed or untimed, the figures and the refusals (`summarise`), the exit status (`closing`) and the program (`run_program`). The header comment defines every term this report uses |
| `tools/bench/fractal_evalshare.cpp` | New. The program `fractal-evalshare`: hands the command line to `run_program` |
| `tests/test_evalshare.cpp` | New. 11 cases; it starts no thread (`std::thread`, `std::async` and `std::jthread` do not occur in it; the library's one use of `<thread>` is `std::thread::hardware_concurrency`, to choose the processor to pin), writes only into a directory of its own (`tests/own_dir.hpp`) and depends on no timing |
| `CMakeLists.txt` | The library and the program; `fractal-tests` links the library and builds the suite; the program among the MinGW static links; the suite named in the comment of the suites |
| `tools/check_search_calls.py` | The three new sources among the search's sources: the tool runs the search, so it is held to the search's rule (no per-move exact legality, no unbudgeted verdict function) |
| `.github/workflows/ci.yml` | One smoke line in each of the three build-job definitions ("CI") |

**A program of its own, not a mode of the search check.** The search check carries one search through every position with its evaluator's cache warm, sets the cache to 16,384 entries and a node limit for its checks, and asks the detector and the move generator of every position: each is work inside or beside the time this tool measures, and each is a setting the tool must not make. A mode would share the search check's reading of the command line and none of its run. The library follows `fractal_mates` (`tools/bench/mates_in_one.*`): the program is one call, and the suite links the library (ruling 6).

## The tool, as built

The header comment of `tools/bench/evalshare.hpp` holds the definitions in full. In brief:

- **The positions** are fractal-evalcost's and fractal-legality's: every distinct turn start of the records that replay to their end in parse mode, in record order, keyed by Zobrist key and colour to move, in the buckets under 50, 50 to 99, 100 to 199 and 200 boards and over. `--stride N` keeps the 1st, (N+1)-th, ... of each bucket, as fractal-evalcost's does. A position is named by its record's file and its place among that record's turn starts ("t0db-0348.5dpgn turn start 30").
- **The search** is `SearchOptions`' defaults as the tree has them, then `--heuristics off`, then each switch `--switches` names set on (the search check's own forms), then `--path` and `--nodes` if given. Nothing else is set. The tool names no default and depends on none: the suite holds its options to `SearchOptions{}` field by field and node for node.
- **One search** is a new `Search` (an empty table, an empty evaluator cache, history and killers clear), the evaluator's timers set on or off, and one `Search::run` to the depth on the calling thread. Its search time is the steady clock around `run()` alone; making the `Search` is outside it.
- **Each pass** searches every position twice, timed and untimed, in an order that alternates by position and pass. One untimed search of the first position comes before the first pass and is discarded: the first search of a process meets memory the later ones find ready.
- **The same search every pass.** Every run of a position is held to the first pass's timed run in its result, its outcome's depth and stopped flag, the evaluator's count of evaluations and every `SearchCounters` counter. A difference is a REFUSAL; so are a timed run that evaluated and read no evaluation time, an untimed run that read some, a run whose evaluation time exceeds its search time, and a run whose evaluator counted other evaluations than the search did. Any refusal makes the exit status 1, through one closing function. The checksum (FNV-1a over value, bound, proven, nodes, evaluations and stopped, position by position) is printed to compare runs by; it is not a pin, and no `--expect` exists.
- **Cut short:** a position whose search the node limit stopped is counted apart, named with its boards and nodes, and kept out of every figure.
- **Printed:** the build's flags; the records, the stride and the positions taken; the net, the kernel path, the depth, the node limit and the heuristics' settings; every field of the options the search holds; the passes and whether the thread was pinned; the steady clock's read here; then per bucket and over all: positions, cut short, nodes, evaluations, evaluations a node, the median pass's search seconds timed and untimed and evaluation seconds, the share with its lowest and highest pass, the clock's cost with its lowest and highest, the share less the clock, and five clock reads an evaluation in seconds; the positions cut short; the checksum; the refusals. `--json FILE` writes the same.
- **The thread** is pinned as fractal-evalcost pins it (logical processor 2 on Windows and Linux, the priority raised on Windows); macOS has no pinning call, and the header says so.

## The workload

Stated so that another machine runs it, as the tool runs it now:

```
fractal-evalshare --records build/t0db --depth D --stride S --passes 3 --net test:1 [--nodes N]
```

over the relabelled records (`docs/MEASUREMENTS.md`, entry 10: 733 records, 23,308 distinct turn starts), the default search of the tree measured, one thread, a test net, three passes. What D, S and N are is ruling 1. The figures that decide it, from this machine:

| Run | Positions | Searched whole | Cut short | Nodes, whole | Search s a pass, timed, whole | The run's wall time | Load average, before and after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Depth 1, every 500th, 1 pass, no limit | 48 | 48 | 0 | 340,067 | 116.5 | 233.5 s | 4.31; not read |
| Depth 2, every 500th, 1 pass, 200,000 nodes | 48 | 42 | 6 | 309,794 | 30.4 | 576.7 s | 4.37; 3.51 |
| Depth 1, every 1,000th, 3 passes, no limit, every switch off | 25 | 25 | 0 | 270,086 | 114.4 | 788.6 s | 11.10; 6.10 |
| Depth 2, every 1,000th, 3 passes, 100,000 nodes, every switch off | 25 | 20 | 5 | 84,733 | 9.0 | 564.9 s | 6.93; 11.10 |

- **Depth 1 runs with no limit.** One position dominates it: the under-50 bucket of every 1,000th turn start holds 245,467 of its 270,086 nodes and 112 of its 114 seconds a pass, and t0db-0348.5dpgn turn start 30 (45 boards) is the position the depth-2 runs stop at depth 1. At depth 1 the root takes every legal turn and each child is a q-root (spec §5.5, §6.2), so a wide root is searched whole.
- **Depth 2 does not run with no limit.** At every 500th turn start, 6 positions of 48 pass 200,000 nodes (t0db-0017 turn start 30, t0db-0252 turn start 28, t0db-0348 turn start 30 at depth 1, t0db-0537 turn start 35, t0db-0572 turn start 28, t0db-0132 turn start 71, 32 to 100 boards); a search here runs at about 100 µs a node, so each takes minutes, and how far past 200,000 nodes they go is not known. The positions a limit stops are the widest, so leaving them out leans the sample toward narrow positions.
- **The first two runs were made before the discarded first search was added** (the counts do not depend on it). The run's wall time includes the untimed searches, the cut-short searches and reading the records (about 3 s).
- **On the desktop,** spec §11's machine, depth 1 at every 50th turn start (467 positions) is about 18 times the every-1,000th run here: of the order of four hours here for three passes, both ways; the desktop's figure is its own.

## What evaluation time is

The sum of the evaluator's four timers (`EvaluatorTimes`: facts, records, leaving rows, pooling and the head), set on with `Evaluator::set_timing` before the run. The timers mark the steady clock at the start of `Evaluator::evaluate`, after its check that the net is validated, and at the end of each of its four phases, the last just before it returns. So it holds, at every static evaluation the search asks for, spec §8.5's list of the work per evaluation:

- **the relation facts,** read afresh through movegen (the passed multiverses built, movegen on each head for both colours);
- **the board records:** each from the content cache, or built from the lineage parent's record or from scratch on a miss, with the cache's lookups, confirmations and evictions; a head's on-board relation part where it is computed;
- **the rows leaving each board;**
- **placement, pooling, the head,** the material term and the score.

It does not hold the call into `Evaluator::evaluate` and the copy of its result out, the validation check, `Search::evaluate`'s counting, or what the search does with the evaluation afterwards (a q-node's defended squares built from the facts, the check status read from the royal flags); nor the turn generator and its scorer, the detector, `in_check`, the table, the hint's replay or a node's bookkeeping (ruling 2).

**The other way,** a clock around each call of `Evaluator::evaluate`, needs a seam in `Search::evaluate` (`src/search.cpp`), which is the search's code: it was not added. It would also count the call, the copy of the result and the validation check, and cost two clock reads an evaluation where the timers cost five.

## The instrument's cost

- **Five steady-clock reads an evaluation,** inside the searches measured. The tool times the read once a run: 21.5 to 33.7 ns here across the runs above, so about 0.1 to 0.2 µs an evaluation. Over a run's evaluations that is the last column: 0.045 s of 114.4 s a pass at depth 1 (0.04%) and 0.010 s of 9.0 s at depth 2 (0.1%).
- **The measured cost,** (timed - untimed) / untimed search time per pass, is below the noise of this machine: its median ran from -14.6% to +3.9% over all, and its passes from -21.8% to +116.2%, where the five reads come to 0.04% to 0.1%. A negative cost means the untimed passes ran slower; the share less the clock then reads above the share.
- **How it is printed:** the share as measured (evaluation time over timed search time), the clock's measured cost beside it, and the share less the clock, (evaluation time - (timed - untimed)) / untimed, the reading were the whole measured cost inside the evaluation's intervals. The instrument leans high, by at most the clock's cost, which here is the 0.04% to 0.1% the reads come to (ruling 3).

## The tool's output here, for scale

Every 1,000th turn start of each bucket (25 positions: 20 under 50 boards, 4 at 50 to 99, 1 at 100 to 199), three passes, test net 1, the default search but for the switches named. **Every switch off** is `--heuristics off`. **All eight on** is `--switches history,killers,reverse_futility,null_move,iir,late_move_caps,lmr,rank_pruning`: on this tree `--heuristics on` keeps the search's own switches, which are all off, so it is the same search as every switch off. The two runs of each depth ran at once, each on one thread; the share columns are the median pass with the lowest and highest. These are readings for scale, not the measurement.

| Run | Load average, before; after | Bucket | Whole | Cut short | Nodes | Evaluations a node | Search s, timed | Evaluation s | Share (lowest-highest) | Clock's cost | Share less the clock | Checksum |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: | --- |
| Depth 1, every switch off | 11.10; 6.10 | under 50 | 20 | 0 | 245,467 | 1.000 | 112.450 | 70.514 | 62.7% (62.4-64.0) | -14.9% | 69.3% | 13138540483161407371 |
| | | 50-99 | 4 | 0 | 900 | 0.996 | 0.071 | 0.057 | 79.0% (77.0-80.3) | 22.5% | 75.5% | |
| | | 100-199 | 1 | 0 | 23,719 | 1.000 | 1.712 | 1.334 | 77.3% (76.5-78.3) | 3.6% | 76.7% | |
| | | all | 25 | 0 | 270,086 | 1.000 | 114.355 | 71.972 | 62.9% (62.5-64.2) | -14.6% | 69.4% | |
| Depth 1, all eight on | 11.10; 6.10 | under 50 | 20 | 0 | 245,467 | 1.000 | 113.920 | 71.433 | 62.7% (61.8-63.8) | -14.7% | 69.1% | 9243960779288300235 |
| | | 50-99 | 4 | 0 | 900 | 0.996 | 0.070 | 0.055 | 78.9% (78.1-78.9) | -8.7% | 80.8% | |
| | | 100-199 | 1 | 0 | 23,715 | 1.000 | 1.661 | 1.294 | 77.7% (70.9-77.9) | 4.3% | 76.9% | |
| | | all | 25 | 0 | 270,082 | 1.000 | 115.995 | 72.909 | 62.9% (61.9-64.1) | -14.4% | 69.3% | |
| Depth 2, 100,000 nodes, every switch off | 6.93; 11.10 | under 50 | 16 | 4 | 74,678 | 0.927 | 7.956 | 6.250 | 78.6% (77.1-80.2) | 19.1% | 74.5% | 13287694037105003496 |
| | | 50-99 | 4 | 0 | 10,055 | 0.950 | 1.028 | 0.781 | 75.9% (75.7-75.9) | 1.6% | 75.5% | |
| | | 100-199 | 0 | 1 | - | - | - | - | - | - | - | |
| | | all | 20 | 5 | 84,733 | 0.930 | 9.010 | 7.048 | 78.2% (76.9-79.6) | 3.9% | 77.4% | |
| Depth 2, 100,000 nodes, all eight on | 6.93; 4.49 | under 50 | 18 | 2 | 96,291 | 0.953 | 9.447 | 7.204 | 76.3% (72.8-76.3) | -5.5% | 75.7% | 3499970432783566934 |
| | | 50-99 | 4 | 0 | 8,937 | 0.977 | 0.933 | 0.698 | 75.3% (74.8-75.8) | -2.2% | 75.4% | |
| | | 100-199 | 1 | 0 | 47,489 | 1.000 | 3.258 | 2.489 | 76.4% (75.4-76.8) | -1.3% | 76.7% | |
| | | all | 23 | 2 | 152,717 | 0.969 | 13.735 | 10.431 | 75.9% (73.8-76.4) | -4.6% | 75.7% | |

- **Cut short at depth 2, every switch off:** t0db-0305 turn start 29 (32 boards), t0db-0348 turn start 30 (45, stopped at depth 1), t0db-0537 turn start 35 (42), t0db-0572 turn start 28 (42), t0db-0132 turn start 71 (100). **All eight on:** t0db-0348 turn start 30 (at depth 1) and t0db-0572 turn start 28. The two runs' whole sets differ, so their rows are not one comparison.
- **Every run printed "refusals: 0"** and exit status 0: each position's six runs were the same search.
- **Evaluations a node is about 1.** Every q-root evaluates, and nearly every node of these trees is a q-root.

## Tests

`tests/test_evalshare.cpp`, 11 cases, each isolated, each printing one line of what it compared and ending with a check that it compared something. It starts no thread. The times it compares are planted; where it searches, it compares counts, results and whether a timer read anything, never a time against a bound. Its records are two games of the standard board written into a directory of its own (Scholar's mate and a queen's gambit: 12 distinct turn starts).

| Case | What it holds |
| --- | --- |
| `evalshare_the_share_by_hand_on_planted_times` | The share, the clock's cost, the share less the clock, the seconds and evaluations a node, by hand, for two buckets and over all on three passes of planted times; an even number of passes takes the mean of the middle two |
| `evalshare_evaluation_time_is_read_and_never_above_search_time` | Real timed searches: evaluation time read where the search evaluated, never above its search time; the evaluator's count equal to the search's |
| `evalshare_timed_and_untimed_searches_are_the_same_search` | Timed and untimed, at depths 1 and 2: the same result, depth, stopped flag, nodes, evaluations and every counter; the untimed read no evaluation time |
| `evalshare_a_difference_between_passes_or_ways_is_refused` | A later pass's node count, an untimed run's value, an evaluation count, a stopped flag: each refused; the five faults a run can show on its own, each refused by name; through the program, a planted difference gives exit 1 and none gives 0 |
| `evalshare_the_buckets_edges` | 49, 50, 99, 100, 199 and 200 boards, in `bucket_of` and in the figures |
| `evalshare_the_stride_keeps_every_nth_in_record_order` | Strides 1, 2, 5, 12 and 13 against the record order; the files, the records replayed, the distinct turn starts |
| `evalshare_a_position_cut_short_is_counted_apart_and_named` | Planted: a stopped position out of the share and named; through the program at 10 nodes, 11 of 12 cut short, each named, and the whole one's nodes alone in the row over all |
| `evalshare_heuristics_and_switches_reach_the_search` | `--heuristics off` and `--switches` in the options, in order (off first, then the switches named); unknown and repeated names refused; by the nodes at depth 2 (289 with every switch off, 272 with all eight on) and by the options the program printed and the search held |
| `evalshare_the_default_is_the_searchs_default` | The tool's options equal `SearchOptions{}` field by field, as the search held them and as printed; node for node with a default `Search` |
| `evalshare_the_exit_status` | `closing`: 0 for none, 1 for any; the program: 0 clean, 1 on a refusal, 2 for no `--depth`, no `--records`, an unknown option, depth 0, a depth past the search's greatest, no such directory |
| `evalshare_the_program_prints_its_header_figures_and_a_stable_checksum` | The header's lines, the table's rows, the same checksum over two passes with the program's own net and one with the suite's, and the JSON |

**What it costs** (Apple clang 15.0.0, Release): `/usr/bin/time -l build/engine/fractal-tests evalshare_`, the 11 cases alone: 1.45 s real, 0.89 s user, 0.22 s sys, 4,226,541,007 instructions retired, 113 MB resident, at a load average of 13.19 (earlier, at 3.7: 1.35 s real, 0.83 s user, 4.19e9 instructions). The suite hands the program the test net it made once, through a seam of the tool's own (`Seams::net`): making a test net takes longer than these searches. Under address and undefined behaviour (`build/asan`, RelWithDebInfo): 11 passed, no report, 4.60 s real, 3.02 s user, at a load average of 4.54. The session measures the CI sanitiser jobs before the push.

**Inventories:** none recorded here. The new suite has 11 cases and starts no thread; the session records both inventories at the carry-over by their own command.

## Faults planted

Twenty, each alone, in `tools/bench/evalshare.cpp`: the file's bytes kept, the fault written, `fractal-tests` built in `build/engine` and the suite's 11 cases run, the bytes written back. The file's SHA-256 was `41a17b572f0417b31a420aa5c43d46544bb5f8d07513ace146c59c566723d31f` before every plant and after every restore, and the four files of the piece hashed the same before the round and after it (`evalshare.hpp` `b705abf5...`, `fractal_evalshare.cpp` `b817a898...`, `tests/test_evalshare.cpp` `c8e1c417...`). Every fault was caught by a case that is not a pin. In a first round on `cb0e285`, F20 was caught by none (the case planted an evaluator count one below the search's, which the fault still refused); `bb91639` changed the planted count, and the round below is the second, on that commit, all twenty again.

| Id | Fault | Cases that failed |
| --- | --- | --- |
| F1 | Evaluation time taken as the whole search time | share by hand; cut short |
| F2 | The share's division turned over | share by hand; cut short |
| F3 | A bucket's edge moved (50 boards in the first bucket) | buckets' edges |
| F4 | The timers left off in the timed pass | never above; the same search; refused; cut short; heuristics and switches; the default; exit status; the program's text |
| F5 | A pass's difference not refused (each run compared with the first run itself) | refused |
| F6 | The untimed runs never compared with the timed | refused |
| F7 | A cut-short position counted as whole | cut short |
| F8 | The switches not reaching the search | heuristics and switches |
| F9 | The default not the search's (the evaluator's cache set to 16,384) | heuristics and switches; the default |
| F10 | The exit status 0 on a refusal | refused; exit status |
| F11 | The stride's first position moved | stride; heuristics and switches |
| F12 | The median taken as the lowest pass | share by hand |
| F13 | The clock's cost with its sign turned | share by hand |
| F14 | `--heuristics off` applied after `--switches` | heuristics and switches |
| F15 | Evaluations a node turned over | share by hand |
| F16 | An untimed run's evaluation time not refused | refused |
| F17 | The lowest pass taken from the top | share by hand |
| F18 | Every run of the program made timed | refused; cut short; heuristics and switches; the default; exit status; the program's text |
| F19 | A cut-short position not named | cut short |
| F20 | The evaluator's count not held to the search's | refused |

The script is outside the tree (`build/g1c-work/nn12/faults.py`); its log keeps each plant's output.

## CI

One step in each of the three build-job definitions (linux, windows, linux-arm), after NM6's smoke line in the first two and at the end of linux-arm, which has no NM6 line:

```
build/engine/fractal-evalshare --records build/t0db --depth 1 --nodes 500 --stride 250 --passes 1 --no-pin
```

94 positions (every 250th of each bucket), 66 searched whole and 28 cut short, one pass; no `--expect`. Here it took 6.1, 11.5 and 7.6 s (the tool's own "run" line) at load averages of 5.03, 4.79 and 10.44, with checksum 16048113960377990449 and "refusals: 0" each time. It exits 1 if a position's timed and untimed searches differ, so it holds NE4's determinism and the timers' reading on every target, and no more. Nothing was added to a sanitiser job. The workflow parses (`ruby -ryaml`).

## Checks

In the worktree on `bb91639` (the sources of this commit; `719d2d7` changed the workflow alone, and it was parsed again after), Apple clang 15.0.0, Release, warnings as errors.

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built; only the linker's note "ignoring duplicate libraries: 'libt5d_core.a'" |
| `python3.12 tools/run_tests.py --exe build/engine/fractal-tests --tests-dir tests` (no inventory) | "total 528 0 0 (528 selected, 2881.9 s)" (passed, failed, skipped; load averages 3.36 before and 10.04 after); `test_evalshare.cpp  11  0  0`; exit 0. With `--inventory tools/inventory/fractal-tests.tsv` it would report the new suite as unrecorded: the session records it |
| `python3.12 tools/run_tests.py --exe build/engine/t5d-tests --inventory tools/inventory/t5d-tests.tsv` | "total 366 0 3 (369 selected, 62.3 s)"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| `python3.12 tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `python3.12 tools/check_docs.py` | "0 problem(s)" |
| `python3.12 tools/copy_check.py` | "233 files of this repository" against the pinned sources; "0 match(es) to settle, 3 waived" |
| `python3.12 tools/check_search_calls.py` | "20 search sources, 0 findings" |
| `python3.12 -m unittest discover -s tools/tests` | "Ran 134 tests", "OK" |
| `fractal-searchcheck --records ... --depth 2 --nodes 1000 --stride 50 --net test:1 --driver plain --expect 10077710911993804378` | "findings: 0"; "checksum as expected: 10077710911993804378"; exit 0 |
| The same, `--quiescence 0 --heuristics off --expect 1885327506247645378` | "findings: 0"; "checksum as expected: 1885327506247645378"; exit 0 |
| The same, `--heuristics off --expect 15845254965699778106` | "findings: 0"; "checksum as expected: 15845254965699778106"; exit 0 |
| The same, the defaults, `--expect 15845254965699778106` | "findings: 0"; "checksum as expected: 15845254965699778106"; exit 0 |
| `tools/check_bench.py --exe build/engine/fractal` | "the signature is 15630643317106850130, as pinned" |
| `tools/check_selfplay.py --exe build/engine/fractal-selfplay --records ... --short` | "the short run's slice checksum is 15889321310518509463, as pinned" |
| The new suite under address and undefined behaviour (`build/g1c-work/asan-build.sh`: `build/asan`, RelWithDebInfo, `FRACTAL_SANITIZE=address;undefined`) | 11 passed, 0 failed, no sanitiser report, exit 0 |
| The shadow check on the three new sources | "sources checked: 3; shadow warnings: 0" |
| The g++ 16.2 compile of the three new sources (Homebrew g++ 16, the project's flags, warnings as errors; each with the command of a sibling source of the ninja file of `build/gcc16`, its path put in the sibling's place, as the session's script does for files it holds) | `evalshare.cpp`, `fractal_evalshare.cpp`, `tests/test_evalshare.cpp`: 0 errors, 0 warnings each. `CMakeLists.txt`, `tools/check_search_calls.py` and the workflow are not compiled |
| `oracles/harness.py verify` and `gate --tier commit` | Not run: they cannot run in a worktree (the oracles' builds exist only in the main tree). No file under `oracles/`, `engine/`, `data/` or `docs/rules/` changed |

## Files a commit kept out of the branch also changes

Of the eight files the kept-out commit of the heuristics piece changes (`include/fractal/search.hpp`, `tools/bench/fractal_searchcheck.cpp`, `tests/test_search_heuristics.cpp`, `tests/test_threads.cpp`, `tests/test_selfplay.cpp`, `.github/workflows/ci.yml`, `tools/inventory/bench-signature.txt`, `docs/gates/G1c-heuristics.md`), this piece changes one: **`.github/workflows/ci.yml`**, by three steps of two lines each, added after existing steps, none changed. The kept-out commit (`a11163c`) changes the search check's fourth step, its comment and its `--expect`, in the same three jobs. The first placement of the linux-arm step, right after that step, did not merge with it; `719d2d7` moved the step to the end of the job. `git merge-tree --write-tree` of this branch's head and `a11163c` now merges `.github/workflows/ci.yml` cleanly; it reports one conflict, in `docs/gates/G1c-heuristics.md`, which this piece does not touch and which `630cfc5` and `a11163c` already conflict in.

When that commit turns the eight switches on, this tool's default becomes all eight on with no change to it: it reads `SearchOptions{}`. Its `--heuristics on` then means all eight on, and `--heuristics off` every switch off.

## What the tool does not hold

- **Seconds are not held to anything.** No case compares a time with a bound, and no CI line holds a share. The tool's checks are the refusals; its figures are readings.
- **A position's searches are held to one another, not to an outside count.** The checksum is printed and not pinned; the search check's lines pin the search.
- **The per-position times are not printed;** the JSON has the buckets. A position that dominates its bucket (t0db-0348 turn start 30 at depth 1) is seen in the nodes, not apart.

## Rulings needed

Each is this piece's decision, with what was built, the alternative and a recommendation.

1. **The workload: its depth, its set, and whether it is a plain fixed depth.** Built: `--depth` is required and has no default; `--nodes` is optional, and a position it stops is counted apart and named. Found ("The workload"): depth 1 with no limit runs (every 1,000th turn start, 25 positions: 789 s here for three passes both ways, at load averages of 6 to 11); depth 2 with no limit does not (6 of 48 positions of every 500th turn start pass 200,000 nodes, one of them at depth 1). The alternatives: (a) **depth 1, no limit**, every 50th turn start of each bucket (467 positions, the stride of the search check's lines), three passes: a plain fixed depth, about four hours here; (b) depth 2 with a stated limit of 100,000 nodes a search, the same set, the positions it stops counted apart: closer to the trees a game searches, but not a plain fixed depth, and the positions it leaves out are the widest; (c) depth 2 with no limit on a set chosen to exclude the wide positions, which states the set by its result. **Recommended:** (a) as the measurement of record, with (b) run beside it and reported, and the recommendation reconsidered if the two readings differ by more than their passes' spread.
2. **What counts as evaluation time.** Built: the evaluator's four phases, from after the validation check to just before the return of `Evaluator::evaluate` ("What evaluation time is"): the facts read through movegen, the records and the cache's work, the leaving rows, pooling and the head. The alternatives: (a) leave the facts out, as "the relation scan" (but spec §8.5 lists it in the work per evaluation, and the evaluator reads the facts at every call); (b) add what the search does with the evaluation (a q-node's defended squares, the check status from the royal flags), which is the search's work on the evaluation's output; (c) a clock around each call, which needs a seam in `src/search.cpp`. **Recommended:** confirm.
3. **How the clock's cost is treated.** Built: printed, not corrected. The share as measured, the cost measured by searching each position untimed too, the share less that cost, and five clock reads an evaluation estimated from the clock's measured read. Found: the reads come to 0.04% to 0.1% of search time here; the measured cost is noise of this machine (medians from -14.6% to +3.9%). The alternatives: (a) report the share less the clock as the figure (on a loaded machine it moves by the noise, both ways); (b) subtract the estimate of five reads an evaluation (a model of the cost, not a measurement). **Recommended:** confirm; on the desktop, quiet and pinned, the measured cost is read beside the estimate, and the share is reported as measured if the two agree within the passes' spread.
4. **Which net.** Built: `--net test:SEED`, test net 1 by default, or `bootstrap`. Spec §8.5 names a test net (§12.1, NM14): every weight non-zero, so every phase of the evaluation does its full work; the bootstrap net's zeros change the search's tree, not an evaluation's work. **Recommended:** test net 1.
5. **Positions cut short are left out of the figures.** Built: counted and named apart. The alternative counts their time in (a search the limit stopped is not the fixed-depth search). **Recommended:** confirm; under ruling 1(a) none is cut short.
6. **A program of its own,** `fractal-evalshare`, its code in `tools/bench/evalshare.*` (the library `fractal_evalshare`, linked by the program and the suite). The alternative is a mode of `fractal-searchcheck`, whose run carries one search and its warm cache through the positions and asks the detector of each. **Recommended:** confirm.
7. **A new search for every run, and one discarded search first.** Built: each run makes its own `Search`, so the table, the cache, history and killers start empty ("from a cleared table", §8.5), and one untimed search before the first pass is discarded. The alternative carries one search and clears it, which would keep its allocations warm and its evaluator's cache content across positions. **Recommended:** confirm.
8. **CI's smoke line,** depth 1, 500 nodes a search, every 250th turn start of each bucket, one pass, no `--expect`: it holds the tool's run and its refusals on every target, about 6 to 12 s here. The alternative pins its checksum, which the brief rules out (the search check's lines pin the search). **Recommended:** confirm.

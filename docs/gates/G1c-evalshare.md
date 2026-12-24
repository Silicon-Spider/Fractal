# G1c: the evaluation's share of search time (NN12's tool)

**This piece is the tool that measures NN12, with its tests and this report. It is not the measurement.** The measurement of record is the desktop's, on the finished search; the readings below are the session's laptop's, for scale only, and nothing here says NN12 is met or not met.

- **The machine and the compiler.** Every figure here is the session's MacBook Air (Apple M4, 10 cores, 16 GB, macOS) under Apple clang 15.0.0 with libc++, Release (`-O2 -DNDEBUG`), warnings as errors, the NEON kernel path, unless its line says otherwise. The machine was shared with other agents' builds and runs throughout; each time is given with the load average beside it.
- **The workload needs a ruling.** Spec §8.5 asks for "a fixed-depth, one-thread search over Phase 0's human-position buckets". A plain fixed depth with no limit runs here at depth 1. At depth 2 some positions do not finish in any time a run can spend: 6 of the 48 positions of every 500th turn start of each bucket pass 200,000 nodes, and one of them passes 100,000 nodes at depth 1 before its second iteration starts ("The workload"). Ruling 1 asks which workload is of record.
- **Evaluation time is the evaluator's own four timers,** read through `Search::evaluator()`. No seam was added to the search or the evaluator, and nothing of the search, the net, a budget or a default changed. No flag or setter was added to `fractal` or `fractal-selfplay`.
- **No pin moved.** The bench's signature, the search check's four lines and the self-play short run print what they printed ("Checks").

Step 10 of spec §14.2, its last piece: "Then measure the evaluation's share of search time [NN12]." It was built on `phase-1c-search` at `630cfc5` (the whole search: quiescence, and the eight pruning heuristics behind switches that are all off by default), in a worktree, on 21 December 2026. Its commits: `1afe9ea` (the tool, its library and its suite), `cb0e285` (CI's smoke line; the refusal case holds each refusal), `bb91639` (a planted count the case let past, closed), `719d2d7` (the linux-arm step moved clear of the kept-out commit's hunk), `f33a455` (this report), and after an independent verifier's round on `f33a455`, `eb00345` (the evaluation time's four phases, the stride in each bucket, the table's and the JSON's figures, the checksum's fields and `--path`, each held by a case) and `cbb8851` (this report's revision); and after a second verifier's round on `cbb8851`, a second fix round (`read_positions`' stride held on a record whose boards pass 50, the five clock reads an evaluation held to the header's read, the order of the runs and the discarded first search held, the clock's read held on a planted clock) and the commit that holds this report's second revision.

## What it is

| File | What it holds |
| --- | --- |
| `tools/bench/evalshare.hpp`, `tools/bench/evalshare.cpp` | New. The library `fractal_evalshare`: the positions and their buckets, the search's options from the command line, one search of one position timed or untimed, the figures and the refusals (`summarise`), the exit status (`closing`) and the program (`run_program`). The header comment defines every term this report uses |
| `tools/bench/fractal_evalshare.cpp` | New. The program `fractal-evalshare`: hands the command line to `run_program` |
| `tests/test_evalshare.cpp` | New. 19 cases; it starts no thread (`std::thread`, `std::async` and `std::jthread` do not occur in it; the library's one use of `<thread>` is `std::thread::hardware_concurrency`, to choose the processor to pin), writes only into a directory of its own (`tests/own_dir.hpp`) and depends on no timing |
| `CMakeLists.txt` | The library and the program; `fractal-tests` links the library and builds the suite; the program among the MinGW static links; the suite named in the comment of the suites |
| `tools/check_search_calls.py` | The three new sources among the search's sources: the tool runs the search, so it is held to the search's rule (no per-move exact legality, no unbudgeted verdict function) |
| `.github/workflows/ci.yml` | One smoke line in each of the three build-job definitions ("CI") |

**A program of its own, not a mode of the search check.** The search check carries one search through every position with its evaluator's cache warm, sets the cache to 16,384 entries and a node limit for its checks, and asks the detector and the move generator of every position: each is work inside or beside the time this tool measures, and each is a setting the tool must not make. A mode would share the search check's reading of the command line and none of its run. The library follows `fractal_mates` (`tools/bench/mates_in_one.*`): the program is one call, and the suite links the library (ruling 6).

## The tool, as built

The header comment of `tools/bench/evalshare.hpp` holds the definitions in full. In brief:

- **The positions** are fractal-evalcost's and fractal-legality's: every distinct turn start of the records that replay to their end in parse mode, in record order, keyed by Zobrist key and colour to move, in the buckets under 50, 50 to 99, 100 to 199 and 200 boards and over. `--stride N` keeps the 1st, (N+1)-th, ... of each bucket, as fractal-evalcost's does (`stride_by_bucket`). A position is named by its record's file and its place among that record's turn starts ("t0db-0348.5dpgn turn start 30").
- **The search** is `SearchOptions`' defaults as the tree has them, then `--heuristics off`, then each switch `--switches` names set on (the search check's own forms), then `--path` and `--nodes` if given. Nothing else is set. The tool names no default and depends on none: the suite holds its options to `SearchOptions{}` field by field and node for node.
- **One search** is a new `Search` (an empty table, an empty evaluator cache, history and killers clear), the evaluator's timers set on or off, and one `Search::run` to the depth on the calling thread. Its search time is the steady clock around `run()` alone; making the `Search` is outside it.
- **Each pass** searches every position twice, timed and untimed, in an order that alternates by position and pass (timed first where the position's index plus the pass's is even). One untimed search of the first position comes before the first pass and is discarded: the first search of a process meets memory the later ones find ready. The test seam `Seams::on_run` sees it first, as position 0, pass -1, untimed.
- **The same search every pass.** Every run of a position is held to the first pass's timed run in its result, its outcome's depth and stopped flag, the evaluator's count of evaluations and every `SearchCounters` counter. A difference is a REFUSAL; so are a timed run that evaluated and read no evaluation time, an untimed run that read some, a run whose evaluation time exceeds its search time, and a run whose evaluator counted other evaluations than the search did. Any refusal makes the exit status 1, through one closing function. The checksum (FNV-1a over value, bound, proven, nodes, evaluations and stopped, position by position) is printed to compare runs by; it is not a pin, and no `--expect` exists.
- **Cut short:** a position whose search the node limit stopped is counted apart, named with its boards and nodes, and kept out of every figure.
- **Printed:** the build's flags; the records, the stride and the positions taken; the net, the kernel path, the depth, the node limit and the heuristics' settings; every field of the options the search holds; the passes and whether the thread was pinned; the steady clock's read here; then per bucket and over all: positions, cut short, nodes, evaluations, evaluations a node, the median pass's search seconds timed and untimed and evaluation seconds, the share with its lowest and highest pass, the clock's cost with its lowest and highest, the share less the clock, and five clock reads an evaluation in seconds (5 x the clock's read as the header prints it, to a tenth of a nanosecond, x the row's evaluations; "-" for a row with no position searched whole, as its other figures); the positions cut short; the checksum; the refusals. `--json FILE` writes the same (the five reads as `five_reads_s`, null where the table prints "-").
- **The share printed is the median over the passes of each pass's ratio** (evaluation time over timed search time, both summed over the bucket's positions in that pass), not the median pass's evaluation seconds over the median pass's search seconds. The two can differ: in one bucket of a three-pass run of the second verifier's they were 0.52692 and 0.50656. The clock's cost and the share less the clock are medians of per-pass ratios in the same way.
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
- **On the desktop,** spec §11's machine, depth 1 at every 50th turn start is 467 positions, about 18 times the every-1,000th run's 25. Scaled by position count alone that would be of the order of four hours here for three passes, both ways; but that is a linear extrapolation by count and not a sound estimate, because one position held 112 of the 114 seconds of each pass of the 25-position run: the time is set by how many such wide positions the set holds, which the count does not say. The desktop's figure is its own. **Measured since** (the session, 22 December 2026; "Carried onto `phase-1c-search`"): one pass of that set, both ways, took 1,038.5 s here beside two other runs, so three passes are of the order of 50 minutes here and not four hours.

## What evaluation time is

The sum of the evaluator's four timers (`EvaluatorTimes`: facts, records, leaving rows, pooling and the head; `evaluation_ns`, the four kept in each run beside it), set on with `Evaluator::set_timing` before the run. The timers mark the steady clock at the start of `Evaluator::evaluate`, after its check that the net is validated, and at the end of each of its four phases, the last just before it returns. So it holds, at every static evaluation the search asks for, spec §8.5's list of the work per evaluation:

- **the relation facts,** read afresh through movegen (the passed multiverses built, movegen on each head for both colours);
- **the board records:** each from the content cache, or built from the lineage parent's record or from scratch on a miss, with the cache's lookups, confirmations and evictions; a head's on-board relation part where it is computed;
- **the rows leaving each board;**
- **placement, pooling, the head,** the material term and the score.

It does not hold the call into `Evaluator::evaluate` and the copy of its result out, the validation check, `Search::evaluate`'s counting, or what the search does with the evaluation afterwards (a q-node's defended squares built from the facts, the check status read from the royal flags); nor the turn generator and its scorer, the detector, `in_check`, the table, the hint's replay or a node's bookkeeping (ruling 2).

**The other way,** a clock around each call of `Evaluator::evaluate`, needs a seam in `Search::evaluate` (`src/search.cpp`), which is the search's code: it was not added. It would also count the call, the copy of the result and the validation check, and cost two clock reads an evaluation where the timers cost five.

## The instrument's cost

- **Five steady-clock reads an evaluation,** inside the searches measured. The tool times the read once a run, 100,000 reads in a tight loop, and rounds it to the tenth of a nanosecond the header prints: 21.5 to 33.7 ns here across the runs above, so about 0.1 to 0.2 µs an evaluation. Over a run's evaluations that is the last column (5 x the header's read x the row's evaluations x 1e-9 s, held so by a case), an estimate from that model and not a measurement of the search: 0.045 s of 114.4 s a pass at depth 1 (0.04%) and 0.010 s of 9.0 s at depth 2 (0.1%).
- **The measured cost,** (timed - untimed) / untimed search time per pass, is below the noise of this machine: its median ran from -14.6% to +3.9% over all, and its passes from -21.8% to +116.2%, where the estimate of five reads comes to 0.04% to 0.1%. The verifier's runs on the same machine measured it at -12.4% to +44% a bucket over one pass. A negative cost means the untimed passes ran slower; the share less the clock then reads above the share.
- **How it is printed:** the share as measured (evaluation time over timed search time), the clock's measured cost beside it, and the share less the clock, (evaluation time - (timed - untimed)) / untimed, the reading were the whole measured cost inside the evaluation's intervals. The instrument leans high, by the clock's cost. Here that cost is estimated at 0.04% to 0.1% from the five reads; it is not measured, because the measured cost on this machine is noise of about 15% either way and bounds nothing (ruling 3).

## The tool's output here, for scale

Every 1,000th turn start of each bucket (25 positions: 20 under 50 boards, 4 at 50 to 99, 1 at 100 to 199), three passes, test net 1, the default search but for the switches named. **Every switch off** is `--heuristics off`. **All eight on** is `--switches history,killers,reverse_futility,null_move,iir,late_move_caps,lmr,rank_pruning`: on this tree `--heuristics on` keeps the search's own switches, which are all off, so it is the same search as every switch off. The two runs of each depth ran at once, each on one thread; the share columns are the median pass with the lowest and highest. The share is the median over passes of each pass's ratio ("The tool, as built"). These are readings for scale, not the measurement; they were made before the clock's read was rounded to the tenth it is printed to, which changes the last column by at most 5 x 0.05 ns an evaluation and no other figure.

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

`tests/test_evalshare.cpp`, 19 cases, each isolated, each printing one line of what it compared and ending with a check that it compared something. It starts no thread. The times it compares are planted; where it searches, it compares counts, results and whether a timer read anything, never a time against a bound. Its records are two games of the standard board written into a directory of its own (Scholar's mate and a queen's gambit: 12 distinct turn starts), and, for one case, one game of thirty turns on one timeline written into another directory of its own: each side's knight goes out and back (`1. Nf3 / Nf6`, `2. Ng1 / Ng8`, ...), written here from the rulebook and the notation's form, taken from no other implementation's tests. Every move adds a board, so its 61 turn starts climb from 2 boards (the turn-zero board and the first) to 62 with no time travel: 48 under 50 boards and 13 from 50.

| Case | What it holds |
| --- | --- |
| `evalshare_the_share_by_hand_on_planted_times` | The share, the clock's cost, the share less the clock, the seconds and evaluations a node, by hand, for two buckets and over all on three passes of planted times; an even number of passes takes the mean of the middle two |
| `evalshare_evaluation_time_is_read_and_never_above_search_time` | Real timed searches: evaluation time read where the search evaluated, never above its search time; the evaluator's count equal to the search's |
| `evalshare_evaluation_time_is_the_sum_of_the_four_phases` | `evaluation_ns` on planted phases of 1, 10, 100 and 1,000 ns (1,111); on real timed searches, each run's evaluation time equal to its four phases summed by hand, every phase above 0 over the runs, and an untimed run's phases all 0 |
| `evalshare_timed_and_untimed_searches_are_the_same_search` | Timed and untimed, at depths 1 and 2: the same result, depth, stopped flag, nodes, evaluations and every counter; the untimed read no evaluation time |
| `evalshare_a_difference_between_passes_or_ways_is_refused` | A later pass's node count, an untimed run's value, an evaluation count, a stopped flag: each refused; the five faults a run can show on its own, each refused by name; through the program, a planted difference gives exit 1 and none gives 0 |
| `evalshare_the_buckets_edges` | 49, 50, 99, 100, 199 and 200 boards, in `bucket_of` and in the figures |
| `evalshare_the_stride_keeps_every_nth_in_record_order` | Strides 1, 2, 5, 12 and 13 of `read_positions` against the record order (these records' positions are all under 50 boards, one bucket); the files, the records replayed, the distinct turn starts |
| `evalshare_the_stride_is_taken_in_each_bucket` | `stride_by_bucket` on ten positions planted in three buckets: strides 1, 2 and 3 keep the positions written by hand, which a stride over the whole record order or over the buckets put end to end does not; a stride of 0 refused |
| `evalshare_a_position_cut_short_is_counted_apart_and_named` | Planted: a stopped position out of the share and named; through the program at 10 nodes, 11 of 12 cut short, each named, and the whole one's nodes alone in the row over all; every run planted stopped, the row over all prints 0 whole, 1 cut short and "-" in every figure from evaluations a node to the five reads |
| `evalshare_heuristics_and_switches_reach_the_search` | `--heuristics off` and `--switches` in the options, in order (off first, then the switches named); unknown and repeated names refused; by the nodes at depth 2 (289 with every switch off, 272 with all eight on) and by the options the program printed and the search held |
| `evalshare_path_reaches_the_searchs_evaluator` | `--path scalar` in the options, in the options the search held, in the printed options and as the evaluator's path in the header; without it, no path set and "the search's own" |
| `evalshare_the_default_is_the_searchs_default` | The tool's options equal `SearchOptions{}` field by field, as the search held them and as printed; node for node with a default `Search` |
| `evalshare_the_exit_status` | `closing`: 0 for none, 1 for any; the program: 0 clean, 1 on a refusal, 2 for no `--depth`, no `--records`, an unknown option, depth 0, a depth past the search's greatest, no such directory |
| `evalshare_the_program_prints_its_header_figures_and_a_stable_checksum` | The header's lines, the table's rows, the same checksum over two passes with the program's own net and one with the suite's, and the JSON |
| `evalshare_the_checksum_reads_each_of_its_six_fields` | Planted: the value, the bound, the proven bit, the nodes, the evaluations and the stopped flag, each changed alone, each changes the checksum; the times and an untimed run do not |
| `evalshare_the_table_and_the_json_show_summarises_figures` | The program's runs with planted times (through `Seams::on_run`), collected and given to `summarise`: the table's search, untimed and evaluation seconds, share, clock's cost and share less the clock cells, and the JSON's figures, of the bucket under 50 and over all, equal `summarise`'s; the share over all 45.0% by hand, and the three percentages different from one another. With evaluations planted large (over 3.3e9), each row's five reads cell equals 5 x the header's clock read x the row's evaluations x 1e-9 to the three places printed, and is at least 1 s; the JSON's `clock_read_ns` equals the header's read and its `five_reads_s` the same figure |
| `evalshare_read_positions_strides_each_bucket_of_a_long_record` | The knights' record: 1 file, 61 distinct turn starts, boards climbing by one a turn start from 2; `read_positions` at strides 2, 5 and 7 equal to `stride_by_bucket` of the record order (recovered from the positions' names), position by position, which a stride over the whole record order is not at strides 5 and 7; at stride 5 the turn starts 0, 5, ..., 45, 48, 53, 58, written by hand |
| `evalshare_the_runs_alternate_and_a_first_search_is_discarded` | The runs through `Seams::on_run`, two positions and two passes: the discarded search first (position 0, pass -1, untimed, its nodes position 0's), then timed and untimed in the order written by hand; each run made the way it was said to be; a change planted into the discarded search refuses nothing and moves no checksum |
| `evalshare_the_clock_read_is_the_time_over_the_reads` | `clock_read_ns_of` (the form of `clock_read_ns` that takes its clock) on a planted clock moving 7 ns a read: 1,000 reads give 7.007 ns with 1,002 reads made, one read 14 ns with 3, none 0 with none |

**What it costs** (Apple clang 15.0.0, Release): `/usr/bin/time -l build/engine/fractal-tests evalshare_`, the 19 cases alone, three runs on the second fix round's sources: 1.89, 1.53 and 1.64 s real, 1.05 to 1.06 s user, 0.30 to 0.31 s sys, 5,258,961,927, 5,270,521,477 and 5,279,381,128 instructions retired, 100 to 121 MB resident, at load averages of 5.41, 5.41 and 5.46. The three cases of the second fix round and its additions to two others add about 0.51e9 instructions over the 16 cases' 4,758,063,579 (1.46 s real, 0.94 s user, 0.21 s sys, 128 MB resident, at a load average of 4.71); a first draft of them, at 5,944,421,457 instructions and 2.28 s, was cut (the runs' order from three positions to two and its second run to one pass, the all-stopped run to one position). The instruction count is the steadier figure: the seconds move with the machine's load (the 11 cases of `f33a455` took 1.45 s at a load of 13.19 and the verifier's run of them 1.87 s at 14.59, for 4,226,541,007 and 4,271,897,369 instructions). The five cases added by the first fix round added about 0.53e9 instructions, 12.6% over the 11. The suite hands the program the test net it made once, through a seam of the tool's own (`Seams::net`): making a test net takes longer than these searches. Under address and undefined behaviour (`build/asan`, RelWithDebInfo): 19 passed, no report, 7.28 s real, 3.82 s user, 1.60 s sys, at a load average of 5.30. The session measures the CI sanitiser jobs before the push.

**Inventories and the sanitiser splits:** none recorded here, and no skip list edited. The new suite has 19 cases and starts no thread. `test_evalshare.cpp` is named in no `--skip-suite` list of `.github/workflows/ci.yml`, so as committed it runs in both scalar-path halves (the steps at lines 559 and 619) and both thread-sanitiser halves (708 and 760), and `tools/check_inventory_split.py` (the steps at lines 80 and 85) fails until the carry-over acts: "a new suite named in neither skip list runs in both until it is given to one". The carry-over has to give the suite to one scalar-path half (a `--skip-suite test_evalshare.cpp` in the other); and, by the pattern of ruling 37 of `docs/gates/G1c-driver.md` (the single-thread search suites left out of the thread-sanitiser job), leave it out of both thread halves and add `--neither test_evalshare.cpp` to the step at line 85. Then it records five inventories by their own command: `fractal-tests.tsv`, `fractal-tests-scalar-first.tsv`, `fractal-tests-scalar-second.tsv`, `fractal-tests-thread-threads.tsv` and `fractal-tests-thread-rest.tsv`. Those are skip lists and inventories, which this piece does not edit.

## Faults planted

In the first fix round, thirty-two, each alone, in `tools/bench/evalshare.cpp`: the file's bytes kept, the fault written, `fractal-tests` built in `build/engine` and the suite's 16 cases run, the bytes written back. The round was made on the sources of `eb00345` (the fix round's commit). The four files of the piece hashed the same before the round and after it (`evalshare.cpp` `6a96946dba76843adfc709934585bdd1987358f38ad341b9c631e4c5e3d4c419`, `evalshare.hpp` `63f45517...`, `fractal_evalshare.cpp` `b817a898...`, `tests/test_evalshare.cpp` `6372c191...`). Thirty-one were caught by a case that is not a pin; V13 by none, and it cannot be (below). They were not planted again on the second fix round's sources (below), whose changes are to the five reads, the discarded search, the clock's read and the cases.

F1 to F20 are the builder's first round, planted again on the changed file (F11 now in `stride_by_bucket`). V1 to V13 are the verifier's faults on `f33a455` that no case caught, with a second form of some of them. In the first rounds, on `cb0e285`, F20 was caught by none (the case planted an evaluator count one below the search's, which the fault still refused); `bb91639` changed the planted count. On `f33a455`, V1, V6, V7, V10, V11, V12 and V13 were caught by none; `eb00345` added the cases that catch the first six.

| Id | Fault | Cases that failed |
| --- | --- | --- |
| F1 | Evaluation time taken as the whole search time | share by hand; cut short; the table and the JSON |
| F2 | The share's division turned over | share by hand; cut short; the table and the JSON |
| F3 | A bucket's edge moved (50 boards in the first bucket) | buckets' edges |
| F4 | The timers left off in the timed pass | never above; the four phases; the same search; refused; cut short; heuristics and switches; the path; the default; exit status; the program's text |
| F5 | A pass's difference not refused (each run compared with the first run itself) | refused |
| F6 | The untimed runs never compared with the timed | refused |
| F7 | A cut-short position counted as whole | cut short |
| F8 | The switches not reaching the search | heuristics and switches |
| F9 | The default not the search's (the evaluator's cache set to 16,384) | heuristics and switches; the default |
| F10 | The exit status 0 on a refusal | refused; exit status |
| F11 | The stride's first position moved | stride; the stride in each bucket; heuristics and switches |
| F12 | The median taken as the lowest pass | share by hand |
| F13 | The clock's cost with its sign turned | share by hand; the table and the JSON |
| F14 | `--heuristics off` applied after `--switches` | heuristics and switches |
| F15 | Evaluations a node turned over | share by hand |
| F16 | An untimed run's evaluation time not refused | refused |
| F17 | The lowest pass taken from the top | share by hand |
| F18 | Every run of the program made timed | refused; cut short; heuristics and switches; the path; the default; exit status; the program's text; the table and the JSON |
| F19 | A cut-short position not named | cut short |
| F20 | The evaluator's count not held to the search's | refused |
| V1 | The head left out of `evaluation_ns` | the four phases |
| V1b | The head left out of a run's evaluation time, summed in `search_once` by hand | the four phases |
| V6 | The stride taken over the buckets put end to end | the stride in each bucket |
| V6b | The stride taken over the whole record order | the stride in each bucket |
| V7 | The evaluations left out of the checksum | the checksum's six fields |
| V7b | The bound left out of the checksum | the checksum's six fields |
| V10 | `--path` not reaching the search's evaluator | the path |
| V11 | The table's Share column printing the share less the clock | the table and the JSON |
| V11b | The table's clock's cost column printing the share | the table and the JSON |
| V12 | The JSON's `share` writing the clock's cost | the table and the JSON |
| V12b | The JSON's `eval_s` writing the search seconds | the table and the JSON |
| V13 | Positions keyed by Zobrist key alone, without the colour to move | none |

- **V13 cannot be caught.** `GameState::zobrist()` starts from `Multiverse::zobrist()`, which keys the colour to move itself (`key_.key(to_move_, ...)`). So two turn starts with one key and different colours to move need a 64-bit collision, and dropping the colour from the pair changes no output. The pair is kept, as fractal-evalcost keys it.
- **Not held by a case:** the search time leaving out the making of the `Search` (the verifier's V3). Only a time shows it, and no case depends on a time.
- **Corrected:** the first revision of this report left `read_positions`' call into `stride_by_bucket` held on one bucket only, saying that a record with 50 boards "would take a long game of time travel". That was false: boards pile up on one timeline with no time travel, one a move. The second fix round added the knights' record and the case that holds `read_positions` to `stride_by_bucket` over two buckets ("Tests").
- **`switch_named` repeats the search check's list of the eight switches.** A ninth switch would be added in both places; the code is left as it is, because the search check's list belongs to `fractal_searchcheck.cpp`, which the kept-out commit changes, and sharing it would change that file.

The script is outside the tree (`build/g1c-work/nn12/faults4.py`); its log keeps each plant's output.

**The second fix round's faults.** Eighteen more, each alone, on the second fix round's sources (`evalshare.cpp` `ebb735a3...`, `evalshare.hpp` `fd1a4ced...`, `fractal_evalshare.cpp` `b817a898...`, `tests/test_evalshare.cpp` `3f1568ad...`, the same before the round and after it), in the same way (`build/g1c-work/nn12/faults5.py`). W5, W9, W10, W11 and W14 are the second verifier's faults that no case of `cbb8851` caught; W5, W10 and W14 are planted in the changed code's place for them (the five reads now in `five_reads_s`, the discarded search now a block that hands its run to the seam, the clock's read now in `clock_read_ns_of`). N1 to N12 are aimed at the code this round changed. Seventeen were caught by a case that is not a pin; W14b by none.

| Id | Fault | Cases that failed |
| --- | --- | --- |
| W5 | The five reads scaled by 1e-6, not 1e-9 | the table and the JSON |
| W9 | The two ways not alternated: timed always first | the runs' order |
| W10 | The discarded first search left out | the runs' order |
| W11 | `read_positions` striding over the whole record order, not through `stride_by_bucket` | the long record's stride |
| W14 | The clock's read multiplied by 5, in `clock_read_ns_of` | the clock's read |
| W14b | The clock's read multiplied by 5, in `clock_read_ns` around `clock_read_ns_of` of the steady clock | none |
| N1 | The five reads printed for a row with no position searched whole | cut short |
| N2 | Four reads an evaluation, not five | the table and the JSON |
| N3 | The clock's read not rounded to the tenth the header prints | the table and the JSON |
| N4 | The JSON's five reads without the five | the table and the JSON |
| N5 | The discarded search handed to the seam as pass 0 | the runs' order |
| N6 | The alternation turned over | the runs' order |
| N7 | The discarded search made timed | the runs' order |
| N8 | The discarded search of the last position, not the first | the runs' order |
| N9 | The clock's read loop one read short | the clock's read |
| N10 | The clock's read time divided by one read more | the clock's read |
| N11 | A position's boards read one short | the long record's stride |
| N12 | The five reads taken over the nodes, not the evaluations | the table and the JSON |

- **W14b cannot be caught by a case that does not time anything.** It multiplies the steady clock's real read by 5 where the steady clock is read: the header prints the read so multiplied, and the five reads follow from the header's read, so the table is consistent with itself; only the clock's real cost would show it, and that is a time. `clock_read_ns` is one line over `clock_read_ns_of`, which the clock case holds on a planted clock. The verifier's W14 was planted at the line that `clock_read_ns_of` now holds, and is caught there. The fix the verifier asked for (the five reads held to the header's read) catches W5, N2, N3, N4 and N12, and could not have caught W14 as planted, for the same reason as W14b; the clock case was added for it.

## CI

One step in each of the three build-job definitions (linux, windows, linux-arm), after NM6's smoke line in the first two and at the end of linux-arm, which has no NM6 line:

```
build/engine/fractal-evalshare --records build/t0db --depth 1 --nodes 500 --stride 250 --passes 1 --no-pin
```

94 positions (every 250th of each bucket), 66 searched whole and 28 cut short, one pass; no `--expect`. Here it took 6.1, 11.5 and 7.6 s (the tool's own "run" line) at load averages of 5.03, 4.79 and 10.44, with checksum 16048113960377990449 and "refusals: 0" each time. (The line searches with `SearchOptions`' defaults and has no `--expect`. Since 24 December 2026 the defaults have the eight pruning devices on, and the line prints checksum 12852652534692549118 here, "refusals: 0", "run: 3.2 s": [G1c-step10.md](G1c-step10.md), "NE4 on every CI target".) It exits 1 if a position's timed and untimed searches differ, so it holds NE4's determinism and the timers' reading on every target, and no more. Nothing was added to a sanitiser job. The workflow parses (`ruby -ryaml`).

## Checks

In the worktree on `eb00345` (the sources of the first fix round; the workflow is `719d2d7`'s, parsed again), Apple clang 15.0.0, Release, warnings as errors. The second fix round ran again, on its own sources, the build, its 19 cases, CI's smoke line, the cases under address and undefined behaviour, the shadow check, the g++ 16 compile, `check_docs`, `copy_check`, `check_search_calls`, the tools' unit tests and the YAML parse; the rows below say which figures are that round's. The whole suite, `t5d-tests`, `check_provenance`, the search check's lines, `check_bench` and `check_selfplay` are the first fix round's, and the session runs them on the carried tree.

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built; only the linker's note "ignoring duplicate libraries: 'libt5d_core.a'" |
| `python3.12 tools/run_tests.py --exe build/engine/fractal-tests --tests-dir tests` (no inventory) | "total 533 0 0 (533 selected, 2691.9 s)" (passed, failed, skipped; load averages 3.28 before and 6.92 after); `test_evalshare.cpp  16  0  0`; exit 0. An earlier run of the same commit was paused for 55 minutes by the session's power governor (the battery at 12%) and failed `protocol_run_main_go` on `tools/run_tests.py`'s 300 s limit, the cases after it unreported; this is the run made after the resume. With `--inventory tools/inventory/fractal-tests.tsv` it would report the new suite as unrecorded: the session records it |
| `python3.12 tools/run_tests.py --exe build/engine/t5d-tests --inventory tools/inventory/t5d-tests.tsv` | "total 366 0 3 (369 selected, 93.9 s)"; "inventory: 29 suites as recorded (t5d-tests.tsv)"; exit 0 |
| `python3.12 tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `python3.12 tools/check_docs.py` | "0 problem(s)" (both rounds, and after each revision of this report) |
| `python3.12 tools/copy_check.py` | "0 match(es) to settle, 3 waived; 0 run(s) of tokens shared by two or more engines and 27 inside copied text left as it was, not reported" (both rounds) |
| `python3.12 tools/check_search_calls.py` | "check_search_calls: 20 search sources, 0 findings" (both rounds) |
| `python3.12 -m unittest discover -s tools/tests` | "Ran 134 tests", "OK" (both rounds) |
| `build/engine/fractal-tests evalshare_`, the second fix round | "t5d-tests: 19 passed, 0 failed, 19 run" |
| `fractal-searchcheck --records ... --depth 2 --nodes 1000 --stride 50 --net test:1 --driver plain --expect 10077710911993804378` | "findings: 0"; "checksum as expected: 10077710911993804378"; exit 0 |
| The same, `--quiescence 0 --heuristics off --expect 1885327506247645378` | "findings: 0"; "checksum as expected: 1885327506247645378"; exit 0 |
| The same, `--heuristics off --expect 15845254965699778106` | "findings: 0"; "checksum as expected: 15845254965699778106"; exit 0 |
| The same, the defaults, `--expect 15845254965699778106` | "findings: 0"; "checksum as expected: 15845254965699778106"; exit 0 |
| `tools/check_bench.py --exe build/engine/fractal` | "the signature is 15630643317106850130, as pinned" |
| `tools/check_selfplay.py --exe build/engine/fractal-selfplay --records ... --short` | "the short run's slice checksum is 15889321310518509463, as pinned" |
| CI's smoke line, three times | "checksum ... 16048113960377990449" (as on `f33a455`: the fix round changed no result), "refusals: 0", "run: 6.2 s", "6.1 s", "6.2 s" at load averages of 5.38, 5.43 and 5.37; exit 0. On the second fix round's sources, once: the same checksum, "refusals: 0", "run: 6.6 s" at a load average of 3.74; exit 0; its 100-199 row, one position cut short and none whole, prints "-" in the five reads and its JSON `five_reads_s` null |
| The workflow as YAML (`ruby -ryaml`) | Parses; exit 0 |
| The new suite under address and undefined behaviour (`build/g1c-work/asan-build.sh`: `build/asan`, RelWithDebInfo, `FRACTAL_SANITIZE=address;undefined`) | "16 passed, 0 failed, 16 run", no sanitiser report, exit 0; 6.60 s real, 3.46 s user at a load average of 4.30. The second fix round: "19 passed, 0 failed, 19 run", no sanitiser report, exit 0; 7.28 s real, 3.82 s user at a load average of 5.30 |
| The shadow check on the three new sources | "sources checked: 3; shadow warnings: 0" (both rounds) |
| The g++ 16.2 compile of the three new sources (Homebrew g++ 16, the project's flags, warnings as errors; each with the command of a sibling source of the ninja file of `build/gcc16`, its path put in the sibling's place, as the session's script does for files it holds) | `evalshare.cpp`, `fractal_evalshare.cpp`, `tests/test_evalshare.cpp`: 0 errors, 0 warnings each (both rounds; `evalshare.hpp`, changed in the second, compiled in all three). `CMakeLists.txt`, `tools/check_search_calls.py` and the workflow are not compiled |
| `oracles/harness.py verify` and `gate --tier commit` | Not run: they cannot run in a worktree (the oracles' builds exist only in the main tree). No file under `oracles/`, `engine/`, `data/` or `docs/rules/` changed |

## Files a commit kept out of the branch also changes

Of the eight files the kept-out commit of the heuristics piece changes (`include/fractal/search.hpp`, `tools/bench/fractal_searchcheck.cpp`, `tests/test_search_heuristics.cpp`, `tests/test_threads.cpp`, `tests/test_selfplay.cpp`, `.github/workflows/ci.yml`, `tools/inventory/bench-signature.txt`, `docs/gates/G1c-heuristics.md`), this piece changes one: **`.github/workflows/ci.yml`**, by three steps of two lines each, added after existing steps, none changed. The kept-out commit (`a11163c`) changes the search check's fourth step, its comment and its `--expect`, in the same three jobs. The first placement of the linux-arm step, right after that step, did not merge with it; `719d2d7` moved the step to the end of the job. `git merge-tree --write-tree` of this branch's head and `a11163c` now merges `.github/workflows/ci.yml` cleanly; it reports one conflict, in `docs/gates/G1c-heuristics.md`, which this piece does not touch and which `630cfc5` and `a11163c` already conflict in.

When that commit turns the eight switches on, this tool's default becomes all eight on with no change to it: it reads `SearchOptions{}`. Its `--heuristics on` then means all eight on, and `--heuristics off` every switch off.

## What the tool does not hold

- **Seconds are not held to anything.** No case compares a time with a bound, and no CI line holds a share. The tool's checks are the refusals; its figures are readings.
- **A position's searches are held to one another, not to an outside count.** The checksum is printed and not pinned; the search check's lines pin the search.
- **The per-position times are not printed;** the JSON has the buckets. A position that dominates its bucket (t0db-0348 turn start 30 at depth 1) is seen in the nodes, not apart.

## Carried onto `phase-1c-search`

The session's part, of 22 December 2026. The commits were carried one by one, each author as it was and the session's identity as committer, after the commit that mends a race in a case of `tests/test_threads.cpp` (`2fd3e53`; [G1c-heuristics.md](G1c-heuristics.md), "Carried onto `phase-1c-search`"):

| In the worktree | On the branch | What |
| --- | --- | --- |
| `1afe9ea` | `b352a92` | The tool, its library and its suite |
| `cb0e285` | `9ca5a17` | CI's smoke line in the three build jobs; the refusal case counts each refusal |
| `bb91639` | `7419e28` | The planted evaluator count three above the search's |
| `719d2d7` | `1523273` | The linux-arm job's line at the job's end |
| `f33a455` | `2c42e70` | This report |
| `eb00345` | `7dfc4ec` | The first fix round: the phases, the stride in each bucket, the printed figures |
| `cbb8851` | `a58571c` | This report's first revision |
| `677e385` | `a0a0bff` | The second fix round: the long record's stride, the five reads, the runs' order, the clock's read |
| `f3b1037` | `02f3af6` | This report's second revision |
| | `59513b4` | The session's: the suite's place in the sanitiser jobs, and the five inventories |

**The second fix round was checked by a third independent agent** before the carry (Opus, its own copy of `f3b1037`, the round's diff read before the builder's account): no finding to mend. Both of the second verifier's findings are closed: the flat stride in `read_positions` fails the long record's case, as do two variants of it (the record order reversed before the bucket stride; the second bucket's stride started one late); the five reads scaled by 1e-6, five times the clock's read in the column, four reads for five, the JSON's figure with the clock doubled, the read not rounded and the JSON's `clock_read_ns` doubled each fail the table's case, and five times the read inside `clock_read_ns_of` fails the clock's case. Of its 23 faults, each planted alone with the files' hashes the same afterwards, 20 failed a named case; two are the factor in the one line round the real clock, in two forms, which this report already says no case without a time can catch; and one, the header printing the clock's read to no decimal place, failed the table's case in two runs of three: when the read measured in that run is a whole number of nanoseconds the header is the same text, so the case cannot see it. That is the reach of the case against that one fault, not a wrong figure: the code as built passed 20 runs of 20. It ran the 19 cases together and each alone, under address and undefined behaviour, the shadow check and the g++ 16 compile of the three sources, and CI's smoke line (checksum 16048113960377990449, "refusals: 0"). Neither verifier's report is a file: the permission system refused their writes outside a worktree, and their findings are kept with the session's working files.

**The suite's place in the sanitiser jobs** (`59513b4`; what "Inventories and the sanitiser splits" above says the carry-over owed):

- **Address and undefined behaviour:** the widest-path job runs Fractal's whole suite, so it runs the new one. On the scalar path the suite goes to the second half: the first half's line names it with `--skip-suite test_evalshare.cpp`, and the second half's line, which names the first half's suites, is unchanged. The second half has the smaller base of the two (`G1c-driver.md`, the bases restated after run 50505310541).
- **ThreadSanitizer:** both halves leave it out, and the split check's step names it with `--neither test_evalshare.cpp`. It starts no thread: `grep` for `std::thread`, `std::async`, `jthread`, `pthread` and the engine object over `tests/test_evalshare.cpp` and the three sources of the tool finds one line, `std::thread::hardware_concurrency()` in `tools/bench/evalshare.cpp`, which starts none. That is the rule of ruling 37 of `G1c-driver.md` and the third delegate's condition on it ("A new suite may be left out of the thread job the same way only if it starts no thread"), as for the single-thread search suites before it; the suite runs under address and undefined behaviour on both kernel paths. The workflow's comments name it in both places.
- **The five inventories were recorded again by their own commands** (`fractal-tests.tsv`'s line and the four lines the workflow words for the halves, each with `--write-inventory`), because a suite was added: each file gains the one row of `test_evalshare.cpp` and no other row changes. The whole suite: "total 536 0 0 (536 selected, 2857.6 s)", "26 suites, 536 passed, 0 skipped"; the scalar halves "466 passed, 70 skipped" and "70 passed, 466 skipped"; the thread halves "147 passed, 389 skipped" and "214 passed, 322 skipped". Both split checks: "26 suites and 536 cases of fractal-tests.tsv, each in exactly one half or named as left out (536 cases held)"; the thread pair's names six suites and 175 cases as left out of both.

**The workload of ruling 1 (a), sized.** One pass of it was run on the carried tree's build, to learn what it costs before the readings are made: `fractal-evalshare --records build/t0db --depth 1 --stride 50 --passes 1 --heuristics off --nodes 2000000 --no-pin`, the node limit there only as a guard. It took 1,038.5 s (the tool's "run" line; 796 user s) at load averages of 5.8 before and 7.8 after, beside two runs of the suite recording the inventories. 467 positions (399 under 50 boards, 64 at 50 to 99, 4 at 100 to 199), 1,634,091 nodes, none stopped by the guard, "refusals: 0", checksum 12122052033089213740. So three passes are of the order of 50 minutes here, and the "four hours" this report first gave for it, by position count from 25 positions, was more than four times too high; "The workload" and ruling 1 are corrected. The share that one loaded pass printed, 64.0% over all (64.5%, 61.4% and 72.2% by bucket), is a figure for scale like those above and no reading. The readings in both configurations are made on the branch as pushed and go in `docs/MEASUREMENTS.md`.

**The sanitiser jobs, projected before the push** (the eleventh delegate's conditions 1 to 4; the arithmetic is in [G1c-driver.md](G1c-driver.md), "The push of NN12's tool, projected on these bases"). Before-runs on `42f42cb`'s tree and after-runs on `59513b4`, under address and undefined behaviour on both kernel paths and under ThreadSanitizer by each half's own line, 22 and 23 December 2026. Every job is at or under its mark: the widest path 2,331 s and the scalar path's halves 2,563 s and 2,688 s against 2,700 s; the thread halves 1,202 s and 1,841 s against 2,400 s. The second half, where the new suite runs, is 12 s under its mark by user seconds, which moved by 8 to 9% either way between the runs of a pair on a machine running at under half its usual speed; by instructions it grew by 0.22% (70 x 10^9, the 19 cases) and is 2,507 s. The larger ratio is the rule's, so 2,688 s is what is reported.

**The checks on the carried tree** (the main tree at `59513b4`, the head that is pushed but for the reports; Apple clang 15.0.0, Release, warnings as errors; 22 December 2026, 08:24 to 12:11, on mains power until 11:55 and on battery after; load averages 3.2 at the start and 4.6 at the end, with the slice running beside the list and the owner's own programs open). `AGENTS.md`'s list, each command's exit status 0 but the two mates lines, which exit 1 as in their runs of record:

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | "ninja: no work to do." (built before the inventories were recorded) |
| `t5d-tests` with its inventory | "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| `fractal-tests` with its inventory | "total 536 0 0 (536 selected, 2378.7 s)"; "inventory: 26 suites as recorded (fractal-tests.tsv)" |
| `tools/check_provenance.py` | "provenance: 221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "0 match(es) to settle, 3 waived; 0 run(s) of tokens shared by two or more engines and 27 inside copied text left as it was, not reported" |
| `tools/check_search_calls.py` | "check_search_calls: 20 search sources, 0 findings" |
| The tools' unit tests | "Ran 134 tests", "OK" |
| `oracles/harness.py verify` | "ok" for each of its 8 parts |
| `oracles/harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED" |
| The search check over the records, `--driver plain` and the defaults | "findings: 0" each |
| The search check's four lines with CI's parameters and `--expect` | "checksum as expected": 10077710911993804378, 1885327506247645378, 15845254965699778106 and 15845254965699778106 |
| `tools/check_bench.py`, the NEON path and `FRACTAL_SIMD=scalar` | "the signature is 15630643317106850130, as pinned (bench-signature.txt)" each |
| `tools/check_selfplay.py --short` | "the short run's slice checksum is 15889321310518509463, as pinned" |
| **The slice with no flag** (the eighth delegate's condition 12: the push changes `tools/bench/` and `CMakeLists.txt`) | "check_selfplay: the slice checksum is 6520802781558933272, as pinned (selfplay-slice.txt)"; 6,407.82 s real, 6,043 user s, beside the list's run of the suite, so not a quiet run |
| **The mates mode's two short runs** (the tenth delegate's condition 13) | "checksum as expected: 13015234281849163559" (stride 150) and "checksum as expected: 9650398769167572733" (every 25th): the last recorded counts and checksums, so the full set is not owed |
| The 19 cases; CI's smoke line | "19 passed, 0 failed, 19 run"; checksum 16048113960377990449, "refusals: 0", "run: 6.3 s" |
| Both split checks | "26 suites and 536 cases of fractal-tests.tsv, each in exactly one half or named as left out (536 cases held)" |
| Homebrew's g++ 16.2.0 on the four changed sources (`tests/test_threads.cpp` and the three new ones, as above) | 0 errors, 0 warnings each |
| The shadow check on the same four | "sources checked: 4; shadow warnings: 0" |
| After the reports' text of this push was added: the documents, provenance, copy and search-call checks and `harness.py verify` again | "0 problem(s)"; "0 failing"; "0 match(es) to settle, 3 waived"; "20 search sources, 0 findings"; "ok" for each of the 8 parts |

**Files the kept-out commit also changes, after the carry.** Two now: `.github/workflows/ci.yml` (this piece's three steps, and the session's edits to the sanitiser jobs' lines and comments) and `tests/test_threads.cpp` (the mend of the gate's race, `2fd3e53`, in the case the kept-out commit also edits). `git merge-tree --write-tree` of `59513b4` with `a11163c` merges both files with no conflict; its one conflict is still `docs/gates/G1c-heuristics.md`. The kept-out commit is not rebased before the owner rules.

## Rulings needed

Each is this piece's decision, with what was built, the alternative and a recommendation.

1. **The workload: its depth, its set, and whether it is a plain fixed depth.** Built: `--depth` is required and has no default; `--nodes` is optional, and a position it stops is counted apart and named. Found ("The workload"): depth 1 with no limit runs (every 1,000th turn start, 25 positions: 789 s here for three passes both ways, at load averages of 6 to 11); depth 2 with no limit does not (6 of 48 positions of every 500th turn start pass 200,000 nodes, one of them at depth 1). The alternatives: (a) **depth 1, no limit**, every 50th turn start of each bucket (467 positions, the stride of the search check's lines), three passes: a plain fixed depth, about 17 minutes a pass here by a run of the set made since (1,038.5 s for one pass both ways on a loaded machine; "Carried onto `phase-1c-search`"), where the first estimate, four hours for three passes by position count, was more than four times too high; (b) depth 2 with a stated limit of 100,000 nodes a search, the same set, the positions it stops counted apart: closer to the trees a game searches, but not a plain fixed depth, and the positions it leaves out are the widest; (c) depth 2 with no limit on a set chosen to exclude the wide positions, which states the set by its result. **Recommended:** (a) as the measurement of record, with (b) run beside it and reported, and the recommendation reconsidered if the two readings differ by more than their passes' spread. **The readings since** (`docs/MEASUREMENTS.md`, entry 27; [G1c-step10.md](G1c-step10.md), "NN12"): on this machine (a) reads 64.5% to 64.8% with every switch off and 64.0% to 64.1% with all eight on, and (b) 69.0% to 70.1% and 69.8% to 70.1%. They differ by more than their spread, about five points, and not in the side of one half; the recommendation was reconsidered there and stands for its reason.
2. **What counts as evaluation time.** Built: the evaluator's four phases, from after the validation check to just before the return of `Evaluator::evaluate` ("What evaluation time is"): the facts read through movegen, the records and the cache's work, the leaving rows, pooling and the head. The alternatives: (a) leave the facts out, as "the relation scan" (but spec §8.5 lists it in the work per evaluation, and the evaluator reads the facts at every call); (b) add what the search does with the evaluation (a q-node's defended squares, the check status from the royal flags), which is the search's work on the evaluation's output; (c) a clock around each call, which needs a seam in `src/search.cpp`. **Recommended:** confirm.
3. **How the clock's cost is treated.** Built: printed, not corrected. The share as measured, the cost measured by searching each position untimed too, the share less that cost, and five clock reads an evaluation estimated from the clock's measured read (rounded to the tenth of a nanosecond printed; the column held to 5 x that read x the evaluations by a case, the read itself held on a planted clock). Found: the five reads are estimated at 0.04% to 0.1% of search time here (a model: the read timed in a tight loop, times five, times the evaluations); the measured cost is noise of this machine (medians from -14.6% to +3.9%). The alternatives: (a) report the share less the clock as the figure (on a loaded machine it moves by the noise, both ways); (b) subtract the estimate of five reads an evaluation (a model of the cost, not a measurement). **Recommended:** confirm; on the desktop, quiet and pinned, the measured cost is read beside the estimate, and the share is reported as measured if the two agree within the passes' spread.
4. **Which net.** Built: `--net test:SEED`, test net 1 by default, or `bootstrap`. Spec §8.5 names a test net (§12.1, NM14): every weight non-zero, so every phase of the evaluation does its full work; the bootstrap net's zeros change the search's tree, not an evaluation's work. **Recommended:** test net 1.
5. **Positions cut short are left out of the figures.** Built: counted and named apart. The alternative counts their time in (a search the limit stopped is not the fixed-depth search). **Recommended:** confirm; under ruling 1(a) none is cut short.
6. **A program of its own,** `fractal-evalshare`, its code in `tools/bench/evalshare.*` (the library `fractal_evalshare`, linked by the program and the suite). The alternative is a mode of `fractal-searchcheck`, whose run carries one search and its warm cache through the positions and asks the detector of each. **Recommended:** confirm.
7. **A new search for every run, and one discarded search first.** Built: each run makes its own `Search`, so the table, the cache, history and killers start empty ("from a cleared table", §8.5), and one untimed search before the first pass is discarded. The alternative carries one search and clears it, which would keep its allocations warm and its evaluator's cache content across positions. **Recommended:** confirm.
8. **CI's smoke line,** depth 1, 500 nodes a search, every 250th turn start of each bucket, one pass, no `--expect`: it holds the tool's run and its refusals on every target, about 6 to 12 s here. The alternative pins its checksum, which the brief rules out (the search check's lines pin the search). **Recommended:** confirm.

# Kept replies: the switches `mainrep` (part A) and `checkrep` (part B)

31 December 2026 and 1 January 2027. Spec: entry 3 of "chosen" in `S/reuse/read/choice.json` (sibling-refutations). S is the
scratchpad. Every figure here was measured in this clone, on the search as commit 4d28250 left it (later commits only add
tools). Every ratio is cycles (or nodes) of the first set over the second, over the same searches, with a 95% interval from
resampled games, and the median search. `base+` is the base run a second time under another name: what it shows is noise.

## First: the stop rule fired on part B

The spec says to stop at any value changed in test (a): heuristics off, evasion cap off, fixed depth. **Part B changed one.**

At t0db-0677 turn 10 (14 boards), depth 1, `checkrep` gives the root -285 and the base gives -153. The two q-nodes behind it
are in check with thousands of evasions, and their generators stop on their node budget: the base's nodes are worth the best of
the first 3,558 and 3,863 turns, and the kept reply is a turn the generator never came to. With the generators' budget lifted
**both** give -285, exact and proven. So the reply found the true value and the base did not. But the value changed, the rule
is plain, and I did not redefine the test to exclude it.

    build/engine/fractal-replycheck.exe values 300000 600000 1 named t0db-0677:10      # the difference; exit status 1; 30 s

What the spec missed: a generator that stops on its budget is a cap, like the evasion cap. A kept reply it never reached can
change its node's value. This holds for part A too. With the real budget part A changed no value in any sample of (a); with the
budget cut to 300 nodes it changed 3 of 416 (no table) and 8 of 418 (table) at depth 2.

What I did about it:

- **Part B stopped there.** Its timings below were made before the difference was found. None was made after it, and no match
  was played with it. So the match asked for, `replies` against `base`, **was not played**.
- **Part A went on**, because no value changed under it, and the rule ends "the part that caused it" where it speaks of parts.
  That is my reading. If the rule was meant to stop both, disregard what is marked "after the stop".
- The equality tests were finished for both parts, since the rule itself refers to them.

## What it is worth

**Part A is a gain.** To a fixed depth it needs 22% fewer nodes at depth 2 and at depth 3, and a quarter to a third fewer
cycles; the median search gains 6% and 10%. At equal nodes it costs nothing and plays slightly better: 7 Elo [3, 11] over
1,598 games. Its own stop condition, less than 10% fewer nodes, is not met.

**Part B is a gain in the tail only, by the spec's rule.** At 300 nodes on ordinary games it saves 14% of the cycles, but
without the dearest 5% of searches 1.5% is left, with an interval that reaches 1. On the 13 wide games more is left: 15%.

### To a fixed depth, human positions (before the stop)

| Sample | Sets | Cycles | Median | Nodes | Cycles without the dearest 5% |
| --- | --- | --- | --- | --- | --- |
| depth 2, 269 positions | mainrep / base | 0.740 [0.649, 0.827] | 0.940 | 0.780 [0.713, 0.843] | 0.756 [0.663, 0.836] |
| | checkrep / base | 0.807 [0.703, 0.914] | 0.991 | 0.949 [0.869, 1.018] | 0.956 [0.861, 1.047] |
| | replies / base | 0.594 [0.499, 0.696] | 0.876 | 0.729 [0.653, 0.806] | 0.686 [0.594, 0.778] |
| | replies / mainrep | 0.803 [0.698, 0.906] | 0.988 | 0.934 [0.858, 0.996] | 0.957 [0.924, 1.002] |
| | base+ / base | 0.992 [0.970, 1.012] | 1.003 | 1.000 | 1.002 [0.989, 1.014] |
| depth 3, 82 positions | mainrep / base | 0.700 [0.613, 0.810] | 0.898 | 0.776 [0.693, 0.862] | 0.767 [0.686, 0.863] |
| | checkrep / base | 0.915 [0.793, 1.027] | 0.982 | 0.992 [0.878, 1.076] | 0.971 [0.901, 1.061] |
| | replies / base | 0.682 [0.575, 0.810] | 0.853 | 0.797 [0.687, 0.909] | 0.764 [0.666, 0.881] |
| | replies / mainrep | 0.975 [0.901, 1.069] | 0.983 | 1.027 [0.970, 1.093] | 0.928 [0.876, 0.985] |
| | base+ / base | 0.996 [0.970, 1.019] | 1.001 | 1.000 | 0.999 [0.980, 1.018] |

300 and 120 positions were searched, under a limit of 60,000 nodes; the table holds those that every set finished. At depth 2
the base finished 269, `mainrep` and `replies` those and 10 more. At depth 3 the base finished 83; `mainrep` finished 3 that the
base did not, and the base 1 that `mainrep` did not. Those left out are wider than the rest (31 with a median of 39 boards against
19, and 38 with 32 against 18). Of the ones that only one of the two finished, most speak for part A, so the table does not
flatter it as far as can be seen. Part A is slower at 77 of the 269 and at 12 of the 82.

    bash tools/reuse/human.sh OUT.csv d2/60000 3 base,mainrep,checkrep,replies,base+ 180:50 0:100000 3     # and 180:110, 180:170
    bash tools/reuse/human.sh OUT.csv d3/60000 3 base,mainrep,checkrep,replies,base+ 900:62 0:100000 3     # and :162 :262 :362 :462 :562
    py -3.12 -X utf8 tools/reuse/sum.py -f OUT.csv...
    py -3.12 -X utf8 tools/reuse/tails.py -f OUT.csv...            # without the dearest; -c nodes for the nodes

### At equal nodes, cycles

At a fixed number of nodes part A is not meant to save time: it spends the same nodes on a better order. Part B is.

| Sample | Sets | Cycles | Median | Without the dearest 5% |
| --- | --- | --- | --- | --- |
| 300 nodes, games 17:997:20 but 57 (49 games, 1,703 searches) | mainrep / base | 0.977 [0.907, 1.063] | 0.990 | 0.997 [0.983, 1.009] |
| | checkrep / base | 0.857 [0.799, 0.925] | 0.997 | 0.985 [0.960, 1.004] |
| | replies / base | 0.836 [0.781, 0.928] | 0.974 | 0.968 [0.947, 0.986] |
| | replies / checkrep | 0.975 [0.943, 1.012] | 0.987 | 0.997 [0.984, 1.012] |
| | base+ / base | 1.003 [0.995, 1.012] | 1.004 | 0.996 [0.984, 1.007] |
| 300 nodes, the 13 wide games (307 searches) | mainrep / base | 0.997 [0.983, 1.013] | 0.996 | 1.007 [0.995, 1.018] |
| | checkrep / base | 0.774 [0.693, 0.903] | 0.973 | 0.851 [0.767, 0.920] |
| | replies / base | 0.779 [0.684, 0.919] | 0.976 | 0.856 [0.767, 0.933] |
| | base+ / base | 1.000 [0.994, 1.006] | 0.999 | 1.001 [0.991, 1.013] |
| after the stop: human, under 50 boards (178) | mainrep / base | 0.984 [0.973, 0.994] | 0.987 | 0.978 [0.968, 0.988] |
| | base+ / base | 1.003 [0.994, 1.012] | 1.003 | |
| human, 50 to 99 boards (212) | mainrep / base | 1.004 [0.996, 1.012] | 0.999 | 0.997 [0.990, 1.005] |
| | base+ / base | 1.005 [0.997, 1.014] | 1.006 | |
| human, 100 to 199 boards (45) | mainrep / base | 0.985 [0.966, 1.008] | 0.998 | 0.986 [0.959, 1.011] |
| | base+ / base | 0.987 [0.977, 0.997] | 0.992 | |
| 1,000 nodes, games 17:997:60 (17 games, 677 searches) | mainrep / base | 0.990 [0.955, 1.008] | 0.969 | 0.969 [0.919, 1.019] |
| | base+ / base | 1.005 [0.999, 1.007] | 1.003 | |
| 3,000 nodes, 17 games of the 20 in 17:917:100 and 67:967:100 (564 searches) | mainrep / base | 0.947 [0.893, 1.003] | 0.892 | 0.903 [0.880, 0.978] |
| | base+ / base | 0.996 [0.990, 1.006] | 0.999 | |

Part B without the dearest 1%: 0.911 [0.866, 0.950]. The spec doesn't say how the dearest are told. The table tells them by the
base's cost, which is the harder on a gain. Told by both costs together, part B keeps 0.962 [0.924, 0.994] without 5%.

Part B on the 49 games by width: under 50 boards 0.888 [0.790, 0.969], 50 to 99 0.676 [0.452, 0.970], 100 to 199 0.827 [0.753,
0.927], 200 and more 0.895 [0.763, 0.965]; medians 0.994 to 1.001.

Part A finished one more iteration at 57 of the 677 searches at 1,000 nodes and never one fewer; at 300 nodes 7 more and 3 fewer
of 1,703; at 3,000 nodes 6 more and 3 fewer of 564. At 3,000 nodes games 17, 917 and 967 are left out: none of them was done in
10 minutes (all sets, 3 repeats). They are wide games, so that row speaks for narrower ones.

    bash tools/reuse/games.sh OUT.csv 300 3 base,mainrep,checkrep,replies,base+ GAMES 3      # GAMES: a list, or 17:997:20
    bash tools/reuse/human.sh OUT.csv 300 3 base,mainrep,base+ 90:7 0:50 3                   # and 9:4 50:100, 3:1 100:200
    bash tools/reuse/games.sh OUT.csv 1000 3 base,mainrep,base+ 17:997:60 3
    bash tools/reuse/games.sh OUT.csv 3000 3 base,mainrep,base+ 117,217,317,417,517,617,717,817,67,167,267,367,467,567,667,767,867 2
    py -3.12 -X utf8 tools/reuse/sum.py OUT.csv; py -3.12 -X utf8 tools/reuse/tails.py OUT.csv

### The match, part A against the base (after the stop)

Two games a start with the colours exchanged, equal nodes, starts as the self-play tool makes them, seed 777001. The interval is
over starts.

| Nodes | Games | Won, lost, no winner | Score of part A | Elo | Processor time a turn, A / base |
| --- | --- | --- | --- | --- | --- |
| 300 | 1,000 | 319, 302, 379 | 0.5085 [0.5020, 0.5160] | +6 [+1, +11] | 1.030 |
| 1,000 | 598 | 197, 184, 217 | 0.5109 [0.5000, 0.5217] | +8 [0, +15] | 0.886 |
| both | 1,598 | 516, 486, 596 | 0.5094 [0.5038, 0.5156] | +7 [+3, +11] | |

It is a small effect: 753 of the 799 starts were shared, 32 were taken by part A and 14 by the base. The last column compares
different positions of the same games, so it is only a check that nothing is wrong.

One start of the 300 at 1,000 nodes is missing, 705: I stopped a search of the base there after about 1,100 s of processor time,
and played alone the start did not finish in 400 s. See "The base in very wide positions" below.

    bash tools/reuse/match.sh OUT mainrep base 300 90 777001 1:500 4
    bash tools/reuse/match.sh OUT mainrep base 1000 240 777001 501:704 4                     # and 706:800
    py -3.12 -X utf8 tools/reuse/matchsum.py OUT...

## What was built

A `Search` keeps, for each ply, up to 8 different whole turns that brought a node there to beta, latest first. A node drops those
of ply + 1 when it begins its own turns, so what a node reads is what its siblings left and nothing older. A run drops all.
Only moves are kept.

- `mainrep`: a node of the main search that is not the root and no PV node, after its table hint and before its generator, plays
  up to 2 of the kept turns whole and submits them. Each is searched to full depth like any other turn and counted like one. If
  one reaches beta, no generator is built. If not, the generator's equal copy is passed over, which is not a skip.
- `checkrep`: a quiescence node in check does the same with the latest kept turn, before its scorer, `count_moves` and generator.
  A turn that no longer fits is repaired: its moves that can still be played, then for each mandatory board left (at most 3)
  one of its first 4 moves, at most 6 submissions.

No turn is left out because of a reply. The search asks nothing about a single move: a reply is legal because it was replayed
whole and passed the submission test. Memory is 9 turns a ply. `engine/` is untouched.

Where I had to choose, or left the spec's text:

- The detector's witness is kept as well when it reaches beta. It is a searched turn like the others.
- A quiet reply at a node that has already met its late-move cap is left out, unless every turn so far loses to mate. That is
  what the generator's loop does with a quiet turn.
- "Quiet ones first" in the repair means moves that stay on their board, take nothing and don't promote.
- The reset in `run()` is not needed, given the drops at each node. It is kept because the spec asks for it.

## The equality tests

All run from the clone's folder; exit status 0 when every check held. `tools/reuse/replycheck.cpp` says at its head what each
mode does. The first commands of (a) end with status 1, because proven flags differ.

**(a) Value and proven flag, heuristics off, evasion cap off.** 1,016 turn starts: 910 of 1 to 15 boards, 106 of 16 to 59.
Compared are the positions every set finished within the node limit; the three left out at depth 1 were done again with a limit of
300,000.

| Depth | Compared | Values changed: part A | part B | Proven flags changed: part A | part B |
| --- | --- | --- | --- | --- | --- |
| 1 | 1,016 (all) | 0 | 1 (0677, above) | 0 | 0 |
| 2 | 911 | 0 | 0 | 5 | 0 |
| 3 | 503 without the table, 505 with | 0 | 0 | 7 and 8 | 0 |

- **As worded, with "value and proven flag", (a) is not met by part A.** All flags but one are gained: part A proves what the
  base did not. The cause is the candidate limit. A cut by a turn whose child left turns out is not proven, a cut by another turn
  can be, and part A changes which turn cuts. With no candidate limit and no caps ("every turn", 546, 450 and 215 positions
  compared at depths 1, 2 and 3) no value and no flag differs.
- Every proven claim was tested against the full-width value: 10,375 of part A's are true, none is false, 220 could not be decided
  (base: 10,313, none, 198).
- A generator stopped on its real budget in 29 of the 85 wider positions compared at depth 2 (0 values changed by part A), and in
  21 of the 106 at depth 1. So part A could have changed a value there and did not. 0 of 29 still leaves room for up to 10% of
  such positions. In the 910 narrower ones the stops were not counted.
- With the generators' budget at 300 nodes (420 positions, depth 2, half of them with a stopped generator): part A changes 3
  values without the table and 8 with it, part B 3 and 5, both 6 and 13.

      build/engine/fractal-replycheck.exe values 20000 150000 3 human 42:1 1:16          # and 42:15, 42:29
      build/engine/fractal-replycheck.exe values 20000 60000 3 human 42:8 1:16           # and 42:22, 42:36
      build/engine/fractal-replycheck.exe values 150000 30000 2 human 300:40 16:60       # and 300:140, 300:240
      build/engine/fractal-replycheck.exe values 150000 1 2 human 300:40 16:60           # and :140, :240: the stopped generators
      build/engine/fractal-replycheck.exe values 300000 1 1 human 300:40 16:60           # and :140, :240: depth 1, none left out
      build/engine/fractal-replycheck.exe values 20000/300 1 2 human 84:3 1:30           # and 84:17, 84:31: the small budget

**(b) The evasion cap on.** Part B changes the root's value at 12 positions: 7 of 1,016 at depth 1, 2 of 1,000 at depth 2, 3 of
619 at depth 3 (2 of 634 with the table). At 11 of them the difference is gone with the cap off: the cap leaves 4 evasions, and
part B changes which 4. The twelfth is 0677, the generator's budget. Part A changes no value with the cap on. The positions:
0174:11, 0275:11, 0308:11, 0343:39, 0415:9, 0453:29, 0456:27, 0512:30, 0604:14, 0664:26, 0677:10, 0721:16. Same commands.
Where the limit was too small to say, `values 4000000 1000 2 named t0db-0456:27` and the like decided it.

**(c) Every tried reply is a turn of the shipped generator.** 0 faults. Counted once a position and turn:

| | Yielded by the shipped generator | of them by a run to its end | Not decided |
| --- | --- | --- | --- |
| main nodes | 8,215 | 8,052 | 0 |
| in check, whole | 4,409 | 2,576 | 27 |
| in check, repaired | 2,593 | 1,027 | 28 |
| together | 15,217 | 11,655 | 55 |

The first column scores the reply's own options first, so that a turn of a very wide position comes early; it is still the
shipped generator that yields it. The 55 are in wide self-play positions, where 1,000,000 generator nodes were not enough. They
were played whole and passed the submission test, but that they are in the generator's set is **not shown**.

      build/engine/fractal-replycheck.exe legal 300 4000 400000 human 40:5 1:60
      build/engine/fractal-replycheck.exe legal d2/3000 4000 400000 human 90:33 1:60
      build/engine/fractal-replycheck.exe legal 300 3000 1000000 games 7:987:98 S/runs_v6/lean_20k/part*.txt

**(d) No reply is read after a new `run()`.** 0 faults in 2,859 positions. The program keeps the lists a second time, from the
node reports alone, empty at the start of each run; the 126,542 replies searched (70,369 at main nodes, 38,413 whole and 17,760
repaired in check) are exactly those its lists give. A Search used before and cleared searches as a new one does, to every
counter. One never cleared does so too where there is no history or table (493 of 493 positions). It also accounts for every turn
the generators yielded at 109,320 nodes, 6,671 of them after a reply, and at the 103 nodes where a generator came to its end after
a reply, no copy was missing.

      build/engine/fractal-replycheck.exe carried 300 human 12:9 1:60                    # 1,412 positions
      build/engine/fractal-replycheck.exe carried w300 human 40:9 1:60                   # 424: nothing pruned
      build/engine/fractal-replycheck.exe carried wd2/60000 human 80:21 1:14             # 69
      build/engine/fractal-replycheck.exe carried d3/20000 human 400:21 1:60             # 43
      build/engine/fractal-replycheck.exe carried 300 games 7:987:20 S/runs_v6/lean_20k/part*.txt      # 911

**(e) Two runs give the same `data` lines.** 42 of 42 games under `replies`, and 42 of 42 under `mainrep`. No timing run printed
NONDET.

      REUSE=replies bash tools/reuse/lines.sh OUT1 5:989:24 2; REUSE=replies bash tools/reuse/lines.sh OUT2 5:989:24 2
      cmp OUT1/all.txt OUT2/all.txt

## With every switch off

- **The same search.** 42 of 42 `data` lines are the base's recorded ones: `bash tools/reuse/lines.sh OUT 5:989:24 2`.
- **No slower.** Cycles 1.004 [0.984, 1.024], median search 1.001 [0.995, 1.007], over 6 link orders of 566 searches each. The first
  version of the tool gave 0.999 [0.991, 1.007] and 0.998 [0.988, 1.009] over 6 others. All 12 together: 1.002 [0.993, 1.010] and
  1.000 [0.995, 1.005]. The median rules out 1%. For the cycles the upper end is 1.05%, so 1% is not quite ruled out.

      bash tools/reuse/offcost/run.sh OUTDIR ccfb453 6 5:985:70 2

  How it is measured matters. A first comparison, both searches in one program, said 1.014 with a median of 1.026, which looked
  like a cost. But the untouched search against itself, built the same way, gives 0.995 to 1.022 with medians of 1.021 to 1.034:
  the copy that comes second is slower, whatever it holds. The tool measures that and takes it away. Two separate programs
  differ by several per cent for no reason in the code, which decides nothing. On a busy machine a small sample of the tool
  misleads as well: 34 searches under 2 link orders once said 1.05 in the median, and 1.00 and 1.01 when repeated with 4.

## The suites

| Suite | Switches | Passed | Failed |
| --- | --- | --- | --- |
| fractal-tests (536) | off | 511 | 25: the base's own list, name for name |
| | replies | 485 | 51: those 25 and 26 more |
| | mainrep | 488 | 48: those 25 and 23 more |
| t5d-tests (369) | off, the untouched build | 364 | 5 |
| | replies | 364 | 5: the same five |

No test fails that a value or a legal turn depends on, but **the switches can't become a default before these tests know about
replies**. With `replies`, 18 of the 26 have one message only: "turns searched that no generator yielded", which is what a cut by
a reply is. The other eight: turns yielded that are not accounted for (the suite takes every searched turn but the hint for the
generator's); the order in which ranks weigh a turn; a turn the rules reduce that was not reduced (the spec has replies searched
to full depth); pinned node counts (250 for 284, with value, bound and line equal); and tests that wait for something to happen
on a tiny position where a reply now cuts first. `carried` holds the first of these with the replies counted in. I edited no
test.

With `mainrep` two more fail now and then, `threads_node_clock` and `threads_node_counts_are_the_sum`: 4 threads under a small
node limit, where no iteration may finish. Alone they pass 6 of 6 under every setting. It is a race the base has too: of 60 goes
at 1,000 nodes no iteration finished in 15 with the switches off, 2 with `mainrep`, 17 with `checkrep` and 18 with both; at 3,000
nodes 1, 2, 2 and 6.

`t5d-tests` was run one test at a time. The base's recorded list has four failures more, all `gate_exe_*`: those tests share a
scratch file and fail at random when run side by side, on the untouched build too. Alone each passes on both builds.

      bash tools/reuse/suite.sh build/engine/fractal-tests.exe OUTDIR 3                   # REUSE=replies in front for the switches
      bash tools/reuse/suite.sh build/engine/t5d-tests.exe OUTDIR 1

`tools/check_search_calls.py`: 20 sources, 0 findings. `tools/check_provenance.py` fails in every clone, since the harness is
not in it; none of its 103 lines is about a file I touched.

## Which answers can change, and why that is allowed

- **At a fixed number of nodes** both parts change which turns are searched, so the turn and the value can change, as with any
  other order. At 300 nodes on the 49 games: part A another turn at 84 of 1,703 searches (4.9%) and another value or bound at 37
  (2.2%); part B 45 and 54; both 123 and 86. At 1,000 nodes part A 108 and 71 of 677.
- **At a fixed depth**, as play searches: part A none of 351; part B another turn at 4 and another value or bound at 9.
- With no caps and no candidate limit: nothing, in every comparison.

It is allowed because a reply is a legal turn searched like any other. One that reaches beta is a true lower bound wherever it
stands in the order; one that doesn't is one more turn searched. Where a node leaves turns out, by the evasion cap, the candidate
limit or a stopped generator, what it is worth depends on the order already.

## For the merge

- Files: `include/fractal/search.hpp` (`NodeReport::replies`, `replies_met`, `reply_kept`; `Search::keep_reply`, `fit_reply`,
  `finish_turn`, `Replies`, `replies_`), `src/search.cpp` (`run`, `node`, `qnode` and the three functions), `CMakeLists.txt` (one
  target), `tools/reuse/`. Nothing in `engine/`.
- **Replies come before `count_moves`** in `node()` and in `qnode()`. `replay()`, `fit_reply()` and the searches of the children
  write `scratch_`. With the `list` switch the generator reads the position's list from there, so nothing may be put between
  `count_moves` and the generator, and no reply may be tried after it.
- In `node()`, `end != NodeEnd::Exhausted` before the generator now means "decided already", by the hint, a reply or an abort.
- A node cut by a reply builds no generator. So `barren_` isn't updated there and `carry` has nothing to keep from it. Whatever a
  generator hands to the next one must survive nodes without a generator.
- The generator's copy of a searched reply is recognised by its successor (`same_successor`), and is no skip. A switch that lets
  a generator leave out turns it would have yielded must not count that copy.
- At the evasion cap the extra pull that asks "is there one more?" pulls past the reply's copy.
- Part B's gain and `barren`'s come out of the same expensive generators, as may `carry`'s: they will not add up. Time them
  together before keeping all.

## The base in very wide positions

Two runs met searches of the **base** that don't end in reasonable time: game 17 of the recorded games at turn 35 (340 boards) with
3,000 nodes, and start 705 of the match with 1,000. All switches were off in both, and the untouched build does the same at game
17. It isn't a hang. At turn 35 the generators play about 14,000 moves a second, nearly all of them trying orders in which to
create timelines (measured over one minute). A generator that spends its budget of about 21,000 nodes then takes 1.5 s, and a
search of 3,000 nodes about an hour. That last figure is reckoned: I stopped mine after 5,740 s. At start 705 I only saw the
stack, which was in the same place. The games left out for it are named above. A run at 1,000 nodes or more needs a limit on
processor time inside the search: the match's own limit is only looked at between turns.

## Not shown

- Nothing here is on top of `node` and `facts`: those switches do nothing in this clone. The spec asks for part B's figure on top
  of them. It has to be measured after the merge.
- Part B, and both parts together, have no match, no timing by width on human positions, and none at 1,000 or 3,000 nodes.
- At fixed depth 31 of 300 and 38 of 120 positions are missing, mostly wider ones. The widest that was compared has 143 boards at
  depth 2 and 63 at depth 3.
- In (a), 102 positions at depth 2 and 323 at depth 3 did not finish within the limit. The one changed value was found among the
  three first left out at depth 1, so more may be found among these, for part A as well.
- The timings of `mainrep` at 3,000 nodes leave out the most expensive games.
- 55 tried replies are not shown to be in the generator's set.
- The two results of the match are of one seed. The interval at 1,000 nodes begins at zero.

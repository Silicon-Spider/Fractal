# Group `node`: what one node does twice, done once

Branch `node`, on the base `ccfb453`. `S` is the scratch folder of the brief; this clone is `S/reuse2/node`. The group was built here, then
someone else tried to break it (`S/reuse2/node-break/REPORT.md`, "the breaker" below), and then it was mended here. This is the report after
the mend. A figure is of the last build, commit `68a1a11`, unless it says otherwise. All were measured on 31 December 2026 and 1 January
2027, with other people's jobs running beside. A ratio is cycles over cycles, so below 1 is a saving. The interval is 95%, from resampling
the games. "Median" is the median position's own ratio.

## In short

- **The breaker's defect in `orders4` was real, and it is mended.** A generator that is read for long gave as few as ×0.68 of the base's
  turns for its budget. Now it gives all the base's turns, in the base's order, and none costs more of the budget. A new test holds that
  turn by turn.
- **The saving stays, and longer searches have it now too.** With the whole group on, a search of 300 nodes takes this much of the base's
  cycles: 0.798 [0.670, 0.870] (median 0.890) on 49 self-play games, 0.747 [0.645, 0.812] (median 0.830) on 13 wide games and 0.793 [0.770,
  0.814] (median 0.841) on 453 human positions. At 3,000 nodes it takes 0.752 [0.666, 0.807] (median 0.813) on the same wide games, where it
  was 0.864 [0.743, 0.962] before the mend, and 0.845 [0.744, 0.946] (median 0.959) on ten others.
- **Keep `list`, `floor`, `notest` and `orders4`** (`REUSE=node+-lent`): 0.801 [0.677, 0.874], 0.753 [0.650, 0.820] and 0.808 [0.785, 0.829]
  at 300 nodes. **Drop `lent`**: on the 49 games it saves less than the 1% the stop rule asks for.
- **One defect is left, on purpose.** Under the budget the floor can make a q-node lose all its capture turns, or win them. It is rare and
  goes both ways: 6 lost and 9 won of 45,051. To mend it would cost what the floor saves. Its section says more.
- With every switch off the build is the base: 100 of 100 games the same, and ×1.001 [0.997, 1.004] of the cycles on the 49 games. The mend
  first cost 2% there, because it moved a loop of the base. That is mended too.
- All switches are off by default. `list`, `notest` and `lent` change no answer. `floor` and `orders4` can: 12 of 2,837 searches of 300
  nodes (0.42%) gave another value or led to another position. Whether that plays better or worse was not tried.
- Every test ended with 0. The suites fail where the base's do, name by name, with the switches off and on. Of 27 faults put in on purpose
  the tests notice all but one, which costs time only.

## What the breaker found, and what became of it

| Found | Is it so? | What was done |
| --- | --- | --- |
| 1. With `orders4` a generator that is read for long gives fewer turns for its budget: ×0.68 of the base's at the root of a wide position. In searches of 3,000 nodes more generators stopped, and much of the saving was gone | Yes. I got the same counts: ×0.868 at 153 roots, ×0.684 at 47 wide ones | **Mended.** Now ×1.001 and ×1.000, and fewer turns at none. The next section |
| 2. Under the budget the floor can make a q-node lose all its capture turns, or win them | Yes. I ran the case, game 624 at 29. The base has its eight capture turns after 11,456 generator nodes and the floor's generator after 28,875. The budget is 26,149 | **Left as it is.** The `floor` test counts such nodes now. "The floor and the budget" says why |
| 3. Three comments say what doesn't hold | Yes, all three | Corrected in `turngen.hpp` and `hypercuboid.cpp`. A fourth like them stood in `src/search.cpp` |
| 4. The tests here did not notice four of 22 faults put in on purpose | Yes | The breaker's tests, which notice them, are in this clone now and in `node_check.sh`. The `floor` test also holds what is charged for a move left out |

Nothing the breaker found was untrue.

## The mend of `orders4`

**What was wrong.** `orders4` records 4 creation orders of a point and pauses, where the base records 32. To go on, the generator plays the
moves of the last order again, and the budget was charged for them each time. That is cheap for a q-node, which asks for a few turns. It is
dear for a root, which asks for all.

**What it does now** (`Hyper::cap_step` and `Hyper::charge_play`):

1. Each step of a point records as many orders as all the steps before it: 4, 4, 8, 16. From the 32nd order on it pauses where the base
   pauses. So every pause of the base is kept, and a point gets three more at most.
2. The moves played again after one of the added pauses are not charged to the budget. Those after one of the base's are, as in the base.

So no turn costs more of the budget than in the base. Whatever the budget is, the base's turns are the first turns of the new generator, in
the same order. At the end of a point both have spent the same to the very node, unless a failed placement that was kept over a pause saved
some. The new `budget` test asks all of this, turn by turn.

**What is not counted any more.** The moves played again after an added pause cost time and no budget. There are at most three such walks a
point, each the moves of one turn. In the `budget` test, which reads its generators to the end, they were 10,027,306 plays beside 428
million nodes charged (2.3%). In 100 whole games they were 177,106 of 11,879,096 plays (1.5%).

**Why this rule.** I built four and ran them side by side in one program. All over the base's, budget 20,000:

| Step | Charged for playing again | Turns at 153 roots | At 47 wide roots | Generator nodes to get 1, 32, 256 and 1,024 turns |
| --- | --- | --- | --- | --- |
| 4 (as it was) | always | ×0.868, fewer at 38 | ×0.684, fewer at 28 | 0.94, 1.09, 1.40, 1.56 |
| 4, 4, 8, 16, 32 | always | ×0.968, fewer at 31 | ×0.977, fewer at 20 | 0.94, 1.04, 1.02, 1.04 |
| 4, 4, 8, 16, 32 (the breaker's patch) | never | ×1.031, fewer at 0 | ×1.133, fewer at 0 | 0.94, 1.00, 0.93, 0.93 |
| **4, 4, 8, 16, 32 (taken)** | **where the base pauses too** | **×1.001, fewer at 0** | **×1.000, fewer at 0** | **0.94, 1.00, 0.98, 1.00** |

The breaker's patch mends the defect too. But it gives a long-read generator more turns than the base gets, and that makes other searches:
the breaker saw one at 300 nodes (game 878 at 10) take ×9.0 of the base's cycles. The rule taken leaves the budget meaning what it means in
the base. In time the two are even on the ten games of the next table: 0.990 [0.975, 1.005], the rule taken over the breaker's. On the 13
wide ones it may be dearer: 1.040 [0.999, 1.075], median 1.012. There the breaker's patch answers otherwise than the base a little more
often: 6 values and 9 turns, the rule taken 4 and 8.

With the whole budget (`PROTO_BUDGET=100000`) the turns at 51 roots are ×1.005 and at 16 wide ones ×1.000, fewer at none. They were ×0.790
and ×0.694. Game 536 at 16 gets its 3,616 root turns again. It had got 1,096, and its search had taken ×61 of the base's cycles.

    cd S/p1c; B=S/reuse2/node/build/engine/fractal-breakcheck.exe; F=S/runs_v6/lean_20k/part*.txt
    $B roots 10 base,orders4,node 13:993:20 $F
    $B roots 12 base,orders4,node 34,116,192,274,434,531,624,738,818,858,897,935,971,152,228,421,536,552,625,632,789,821,878,890,926,940 $F
    $B roots 1 base,orders4,node 536 $F                                      # turn start by turn start
    $B reads 60 4096 116,192,434,624,818,935,228,552,878,926 $F              # 70 nodes; the last column of the table

**Before and after, 3,000 nodes a search, one repeat.** Both steps in one program, in turn at every position. The base's figure stands in
brackets.

| Sample | `node` | Cycles over the base's | Median | Generators stopped | Searches that stop more | Proven | Other value, other turn | Games slower |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| ten games, 13:993:100, 327 positions | before | 0.866 [0.790, 0.939] | 0.952 | 20 (8) | 11 | 136 (138) | 3, 1 | 1 of 10 |
| | after | 0.840 [0.755, 0.921] | 0.950 | 8 (8) | 0 | 138 (138) | 0, 0 | 1 of 10 |
| the spec's 13 wide games, 307 | before | 0.864 [0.743, 0.962] | 0.824 | 162 (101) | 28 | 179 (179) | 7, 14 | 2 of 13 |
| | after | 0.754 [0.667, 0.826] | 0.817 | 124 (101) | 1 | 179 (179) | 4, 8 | 0 of 13 |
| the breaker's 8 wide games, 150 | before | 0.974 [0.863, 1.414] | 0.868 | 3,595 (2,673) | 22 | 77 (83) | 9, 5 | 3 of 8 |
| | after | 0.952 [0.658, 1.024] | 0.852 | 2,671 (2,673) | 0 | 83 (83) | 1, 3 | 1 of 8 |
| the same without game 421, 129 | before | 1.150 [0.784, 1.500] | 0.851 | 1,840 (1,009) | 19 | 69 (73) | 7, 5 | 3 of 7 |
| | after | 0.746 [0.641, 0.875] | 0.832 | 1,007 (1,009) | 0 | 73 (73) | 1, 3 | 0 of 7 |

- After over before, all in one batch: 0.970 [0.946, 0.991] on the ten games, 0.873 [0.766, 0.989] on the 13.
- One search, 421 at 25, holds 65% of the cycles of the 8 games. It read anything from 1,504 to 1,955 G for the same work, so the row with
  it says little. I left it out in the last row after I had seen that.
- The dearest searches before: ×61, ×21, ×9.7, ×8.9 and ×5.0 of the base's cycles. After: none above ×1.6, and two runs of the base alone
  differ by that much on a single search.
- The one search that still stops more is 624 at 29. That is the floor's doing.

These runs are of commit `826055f`'s engine, before the loop of the next section was held. That loop is the same in all the sets.

## A second defect, which the mend made itself

With every switch off, the first form of the mend took ×1.024 [1.006, 1.056] of the unchanged program's cycles on the 49 games. The brief
allows 1%. Most of it was in one search: 917 at 16 took ×1.15 in every run. Two in game 397 took ×1.04 and ×1.09.

I sampled where the time went. A third of that search is one loop of the base, the scan of the failed placements (`placement_fails`). Its
machine code had not changed by a byte. It had moved: other functions of the file had changed their length, and the loop now lay otherwise
across the processor's 64-byte lines. Four other ways to write the mend were just as slow. The code before the mend was not, nor was the
mend with the loop held to any of the four places I tried.

The loop now starts a line of its own (`asm(".p2align 6")`, commit `68a1a11`). The figures are under "Every switch off".

This matters for the merge. Any change in `hypercuboid.cpp` can move such a loop, so two builds can differ by 2% on the 49 games though they
do the same work. Sets timed in one program don't have that trouble. To see it search by search, and to time several builds at once:

    py -3.12 -I tools/reuse/builds_by_position.py build/ref/fractal-sets.exe build/engine/fractal-sets.exe 917,397 -r 5
    py -3.12 -I tools/reuse/builds_many.py -b old=OLD.exe -b one=ONE.exe -b two=TWO.exe -b again=OLD.exe -r 6 917,397

A thought for later: the scan walks records of 196 bytes, and most are ruled out by their first placement. A short list of first placements
should make that search a good deal faster. I did not build it: with every switch off the build has to stay the base.

## The floor and the budget

When stored causes rule out a box's best point, `pick_hit` chooses the one to split the box by. Between equals it takes the one that leaves
the fewest options. The floor takes options out of the count, so now and then the choice falls otherwise, and the generator goes another way
through the boxes. Mostly that costs a little more or a little less. Rarely it costs much more or much less, and then the budget decides.

- In game 624 at turn 29 six q-nodes, near copies of one another, get no capture turn with the floor where the base gets its eight. At 300
  nodes the root's value goes from −13,265 to −6,740, with another turn.
- How often: of 45,051 q-nodes that asked for capture turns, in 50 games and 26 wide ones, `floor` lost all of them at 6, those six, and won
  some at 9. With the whole group 6 lost them and 79 won some.
- The `floor` test counts it now. Over its 50 games: fewer capture turns at 0 q-nodes, more at 0. On game 624 alone: fewer at 6.
- With the whole budget (`PROTO_BUDGET=100000`) game 624 gives the base's −13,265 with the floor too.

I left the code as it is. To choose as the base does, the generator would have to know how many of the options left out each box still
holds. It would have to make them, and not making them is the gain. Another tie-break would move the luck to other q-nodes. With none at all
the floor loses nothing, but then the base itself runs out of budget at 23 q-nodes of game 624 where now it does at none (the breaker's
count). No rule is broken: a stopped q-node falls back on its evaluation, as in the base.

    cd S/p1c; F=S/runs_v6/lean_20k/part*.txt
    S/reuse2/node/build/engine/fractal-breakcheck.exe need base,floor,node 120000 624 $F       # PICK=0 before it: without the tie-break
    S/reuse2/node/build/check/fractal-nodecheck.exe floor 624 $F

## What was built

One switch each, all off unless `REUSE=` or `parse()` turns them on. `node` is all five. The code is in `engine/src/hypercuboid.cpp` (class
`Hyper`) and in two places of `src/search.cpp`.

- **`list`.** The search counts a node's moves before it builds the generator, and the count leaves the whole list in `scratch_`. The
  generator used to list the same moves again, board by board. Now `Search::generator_extras()` hands the list over and each board takes its
  run of it. All four places that build a generator go through that function, straight after a count: a main node and a q-node, each with
  the test seam's scorer and without; the exchange test and the scope NONE count too. A move that no board takes throws `std::logic_error`.
  The list is read while the generator is built and not kept.
- **`floor`.** A q-node that is not in check takes capture turns only: turns whose scores sum to at least C. A move that scores below 0
  there costs more than all the other boards can add, so no capture turn holds it. It is not made into an option. A plain jump stays if its
  J6 twin does. A pass always stays. The generator's end is then `NodeEnd::CaptureBandEnd`, never exhaustion, and `exhausted()` stays false:
  it says nothing about mate or stalemate. Main nodes and nodes in check never ask for it. A move left out is charged to the budget as if it
  were kept, because the budget was given a node for each move.
- **`notest`.** To judge a turn the generator plays its moves, and asked of each whether it is pseudo-legal where it is played. The list has
  answered that already, but for one question: a jump's twin needs its destination board played first (J6). Only that is asked now.
  `may_move()` is still asked.
- **`orders4`.** A step of the generator recorded up to 32 creation orders of one point before it gave a turn. Now a point's first steps
  record 4, 4, 8 and 16 (the section above). The placements that failed are kept when a point is taken up again. The test seam's setting
  (`set_realisations_per_step`) stands for the 32 and is left as it was.
- **`lent`.** The generator keeps some of its tables from one generator to the next in a pool of the thread. The 40 tables of its store of
  causes now go with them. They are taken out of the pool while in use, so two generators alive at once hold two sets, and the destructor
  gives them back when a constructor throws. A set whose words passed 1 MiB is let go.

`list`, `floor` and `notest` stand only under the default rules (`rules_ == RuleOptions{}`), and `notest` only where the creation orders are
free. Everything else takes the old path. One set-up of the self-play games has a rule off its default, "Standard - Reversed Royalty": 50 of
the 1,000 recorded games and 10 of the 49 timed ones.

`list` and `floor` are read at each node, in `generator_extras()`. The other three are read in the generator's constructor and kept as
members. Nothing is a global, and nothing in a `thread_local` but the pool's spare capacity.

## How to build and run

    export PATH=/c/msys64/ucrt64/bin:$PATH; cd S/reuse2/node
    cmake -S . -B build/engine -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe
    cmake --build build/engine -j 6
    cmake -S . -B build/check -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe \
          -DCMAKE_CXX_FLAGS=-DT5D_REUSE_CHECK
    cmake --build build/check -j 6

The second build is the checked one: it does the work a switch saves as well, compares, and stops at the first difference
(`engine/include/t5d/reuse_check.hpp`). The normal build holds none of it.

## The tests of the group

Each is one command, `bash tools/reuse/node_check.sh TEST OUTDIR 3`. All were run on the last build, and all ended with 0.

| Test | What is compared | Sample | Found |
| --- | --- | --- | --- |
| `same` | Whole self-play games under no switch, `list`, `notest`, `lent` and the three together: their `data` lines, without `ms=`, against the base's recorded ones | 100 games, 3:993:10, five times | 100 of 100 the same in each of the five |
| `checked` | With `node` on, in the checked build: every list handed over against the board listed again, move by move; every play asked J6's question and `is_pseudo_legal`; no set of tables held twice | the same 100 games, each to its end | 172,464 lists, 1,317,913 boards, 51,430,006 moves; 11,879,096 plays, 174,837 of them refused both ways; 196,712 sets lent and as many given back. No difference |
| `plays` | The same question from starts rich in the rare moves | 12,000,063 plays in 3,628 short games | Castlings 672,341, en passants 408,438, promotions 196,472, double steps 3,282,352, captures 983,438, branches 1,541,953, J6 twins 3,897,010 allowed and 1,124,704 refused. No difference |
| `floor` | At q-nodes not in check, the generator with the floor and the one without, both run to the end of the capture turns: sum, successor key, `same_position`; and what both are charged for being built | 66,930 q-nodes of 50 games, 3:993:20; both ended at 62,758 | 9,539,735 capture turns, the same sets, and the same charge at every node. No difference. The budget left the floor's generator fewer of the first eight capture turns at 0 nodes and more at 0 |
| `orders` | Generators run to their end at 32, 4 and 1 orders a step, with `orders4` and without | every 8th node of the same 50 games: 8,223 q-nodes not in check (with the floor and without), 2,186 in check, 2,672 main nodes; 7,692, 1,309 and 2,030 ended all six ways | With `orders4` 524,956, 675,159 and 307,887 turns, the same sets as at 32, in the same order. No difference |
| `budget` (new) | A generator without the switch read until its budget stops it, and beside it one with `orders4` and one with the whole group: the same turns in the same order, none for more of the budget, a pause wherever the base pauses and at most three more, and the very same nodes at the end of a point where no failed placement was kept. At 32, 10 and 5 orders a step | every 16th node of the same 50 games and every turn start as a root reads it: 4,098 q-nodes not in check (with the floor and without), 1,118 in check, 1,325 main nodes, 1,310 roots. 35,847 generators without the switch, 8,587 of them stopped by their budget | 39,914,960 turns for each of the two. The very same nodes at 26,081,162 ends of points, 1,993,616 of them after a pause of the base. No difference |
| `rules` | Each of the 28 rules off its default, one at a time: `list`, `floor` and `notest` against no switch; and what `budget` asks | 9,922 pairs of generators, 371,791 turns; for `budget` 14,883 generators, 3,440,893 turns | The same turns, and the new ways used 0 times. No difference |
| `lent` | Generators made, asked and dropped in any order, the switch turned on and off between them, each against one with tables of its own | 33,965 generators, up to 12 alive at once; 22,288 more whose constructor threw | 314,619 turns, the same; 56,479 sets lent and as many given back |
| `truth` (the breaker's) | On small random positions every legal turn is listed by brute force and summed. The generator must give those and no others under eleven sets of switches | 8,000 positions, 176,000 generators, 21,114,989 turns; 2,000 of the positions under one to four random rules | No difference |
| `detector` (the breaker's) | The mate detector shares the class: its verdict, its action, actions half made, against brute force | 3,000 positions, 1,659 mates, 6 stalemates; 153,226 actions | No difference |
| `values` (the breaker's) | The search's value, bound and proof under the eleven sets, at depth 1 to 3 without the caps | 1,500 random positions and 233 of recorded games, 560,808 nodes | No difference |
| `threads` (the breaker's) | Four threads search and drop generators at once, in the checked build | 357 answers each; 292 generators dropped by another thread than the one that made them; 12,650 sets lent and as many given back | No difference |

Where a generator stopped on its budget, `floor` and `orders` compare only the part above both bounds. That is why `orders` could not see
the first defect. `budget` can: with the step as it was it finds differences at once.

One sentence of the spec reads "the floor's generator may give no other turn". It gives none among the capture turns. After them it goes on
to turns of a lower sum, as the whole generator does. The search never reads those: it stops when `bound() < C`.

Two more of the breaker's, run again:

- The engine itself with its helper threads (`engine_threads.py`, the checked build, 4 threads, 3,000 nodes): 48 of 48 searches ended with a
  turn, and 23,938 sets of tables came back of as many taken from the pool, with `node`; 48 of 48 searches ended with a turn, and 24,986
  sets of tables came back of as many taken from the pool, with `node+-lent` (the base pools tables too).
- Does a node ask the generator once more than in the base, or stop on its budget where the base does not (`fractal-breakcheck pulls`)? At
  none of 6,301 q-nodes that read all their capture turns and 9 main nodes, of 14 games.

The test programs are `tools/reuse/node_check.cpp`, `break_check.cpp`, `node_check.sh`, `same.sh` and `faults.py`. No existing test, pin or
inventory was touched.

## Faults put in on purpose

`tools/reuse/faults.py` puts one fault at a time into a copy of this clone, builds it, and runs each test on a share of its sample. 22 are
the breaker's and five are new. The five, and the nine of the breaker's that bear on the mend, went through every test, on commit `826055f`.
The one change after it moves a loop and no more. The other 13 went through the tests the breaker had seen notice them, on the last build.

| Fault | Noticed by |
| --- | --- |
| none | nothing: every test passes |
| **on the mended step (new)** | |
| the moves played again after the added pauses are charged | `budget`, `rules` |
| none are charged (the breaker's patch) | `budget`, `rules` |
| a pause of the base is run over | `budget`, `rules` |
| 4 orders a step up to the 32nd, and not 4, 4, 8, 16 | `budget`, `rules` |
| they are charged in the walk for the general order alone | `rules` |
| **on `orders4`** | |
| one order is skipped at each pause | `orders`, `budget`, `rules`, `truth` |
| one order is given twice at each pause | `budget`, `rules`: they see it charged. The turns are the same |
| the orders after a point's first step are dropped | `orders`, `budget`, `rules`, `truth` |
| failed placements are kept for the next point | `orders`, `budget`, `rules`, `truth`, `detector`, `values` |
| **on `floor`** | |
| moves left out are not charged * | `floor`, `truth` |
| the floor is laid in check too * | `values` |
| the floor is laid at main nodes * | `values` |
| the floored end counts as a skipped turn * | `values` |
| a floored generator can call itself exhausted | `floor`, `rules`, `truth` |
| the floor cuts scores of exactly 0 too | `floor`, `truth` |
| the floor cuts every branching move | `floor`, `truth` |
| the floor cuts every jump's twin | `floor`, `truth` |
| **on `list` and `notest`** | |
| the list of another node is handed over | `checked`, `values` |
| the list handed over lacks a move | `same`, `checked`, `values` |
| `list` and `floor` work under any rules | `rules`, `truth` |
| `notest` works under any rules | `rules`, `truth`, `detector` |
| `notest` doesn't ask J6's question | `checked`, `plays`, `rules`, `truth` |
| **on `lent`** | |
| a lent set keeps its causes | `same`, `lent`, `values` |
| a lent set keeps the causes that name a place | `truth`, `detector`, `values` |
| a lent set keeps its lists | `same`, `lent`, `truth`, `values` |
| a lent set keeps its failed placements | `lent`, `truth`, at full size only |
| a set is never given back | nothing. It costs time only |

\* No test here saw these before the breaker came.

    py -3.12 -X utf8 tools/reuse/faults.py A_COPY_OF_THIS_CLONE [FAULT...]      # both builds configured in the copy

## The suites

    bash tools/reuse/suite.sh build/engine/fractal-tests.exe OUTDIR 3
    bash tools/reuse/suite.sh build/engine/t5d-tests.exe OUTDIR 1

Compared by name with the base's lists in `S/reuse2/tests`.

| Program | Switches | Failing | Against the base's list |
| --- | --- | --- | --- |
| `fractal-tests` | none | 25 of 536 | the same names |
| `fractal-tests` | `REUSE=node` | 25 of 536 | the same names |
| `fractal-tests` | `REUSE=node+-lent` | 25 of 536 | the same names |
| `fractal-tests` | `REUSE=node PROTO_BUDGET=100000` | 18 of 536 | the same names |
| `t5d-tests` | none | 5 of 369 | five of the base's nine |
| `t5d-tests` | `REUSE=node` | 5 of 369 | five of the base's nine |
| `t5d-tests` | `REUSE=node+-lent` | 5 of 369 | five of the base's nine |

The base's other four in `t5d-tests` are `gate_exe_*` tests. They share a folder and fail by chance when several run at once, so I ran one
at a time.

Three thread tests failed at times on a full machine before the mend: `threads_node_cap`, `threads_node_clock` and
`threads_node_counts_are_the_sum`. They need a helper thread to get going before the main thread has used up the nodes. The unchanged
program fails them too when the machine is full or it is held to one processor (`tools/reuse/threads_pinned.py`), as often within chance.
None of them failed in the runs above.

## Every switch off

The answers: `same` above ran the build with no switch over 100 whole games, and all 100 have the base's `data` lines. The next table's
searches were alike in both builds too, down to the generator nodes; `builds.py` stops at the first that is not.

The cost: this build against the unchanged one, which was run twice to show what the machine alone does. `build/ref` holds the unchanged
programs, built in this clone at `ccfb453` before the first change.

| Batch | Sample | This build over the unchanged | Median | The unchanged over itself |
| --- | --- | --- | --- | --- |
| a quiet hour | 49 games, 1,703 positions, 6 repeats | 1.001 [0.997, 1.004] | 0.999 | 0.997 [0.990, 1.007] |
|  | 453 human positions, 20 repeats | 1.006 [1.001, 1.010] | 1.006 | 1.006 [1.002, 1.010] |
| the last build, on a full machine | 49 games, 1,703 positions, 6 repeats | 0.996 [0.987, 1.010] | 1.002 | 1.000 [0.993, 1.005] |
|  | 453 human positions, 20 repeats | 0.999 [0.992, 1.006] | 1.002 | 1.006 [0.997, 1.015] |

The first batch timed the program I had built to choose the loop's place. Its code and data are, byte for byte, those of the last build. Its
ratios are over the first of the two unchanged runs, the second batch's over the mean of the two. On the human positions both later programs
of the first batch read 0.6% above the first, the new one no more than the unchanged one.

    py -3.12 -I tools/reuse/builds_many.py -b old=build/ref/fractal-sets.exe -b new=build/engine/fractal-sets.exe \
        -b again=build/ref/fractal-sets.exe -r 6 "$(cat build/out/games49.txt)"                       # the first batch
    py -3.12 -I tools/reuse/builds.py build/ref/fractal-sets.exe build/engine/fractal-sets.exe "$(cat build/out/games49.txt)" -r 6
    py -3.12 -I tools/reuse/builds.py build/ref/fractal-sets.exe build/engine/fractal-sets.exe \
        human/100:7/0:50 human/12:5/50:100 human/1:0/100:200 -r 20

## Timings

Every set in turn at every position in one process, three processes, the least of the repeats. No output holds a `NONDET`. Intervals come
from resampling the games 2,000 times (`tools/reuse/searches.py`).

### 300 nodes a search

49 games are 17:997:20 except 57; the wide games are the spec's 13; the human positions are every 100th, 12th and single turn start of the
three widths. 3 repeats, 12 for the human ones. `build/out/games49.txt` holds the 49 numbers with commas: `seq 17 20 997 | grep -v '^57$' |
paste -sd,`.

| Set over base | 49 games, 1,703 positions | Median | 13 wide games, 307 positions | Median | 453 human positions | Median |
| --- | --- | --- | --- | --- | --- | --- |
| `orders4` | 0.864 [0.765, 0.910] | 0.997 | 0.861 [0.770, 0.914] | 0.977 | 0.950 [0.925, 0.971] | 0.995 |
| `node` | 0.798 [0.670, 0.870] | 0.890 | 0.747 [0.645, 0.812] | 0.830 | 0.793 [0.770, 0.814] | 0.841 |
| `node+-lent` | 0.801 [0.677, 0.874] | 0.904 | 0.753 [0.650, 0.820] | 0.829 | 0.808 [0.785, 0.829] | 0.855 |
| `node+-orders4` | 0.920 [0.860, 0.961] | 0.887 | 0.879 [0.827, 0.913] | 0.870 | not run |  |
| `barren` | 0.709 [0.563, 0.999] | 1.004 | not run |  | not run |  |
| `barren+node+-lent` | 0.532 [0.425, 0.766] | 0.900 | not run |  | not run |  |
| base again | 1.001 [0.995, 1.005] | 1.003 | 1.004 [0.999, 1.011] | 1.003 | 1.004 [1.002, 1.006] | 1.004 |

    bash tools/reuse/games.sh OUT.csv 300 3 \
        base,orders4,node,node+-lent,node+-orders4,barren,barren+node+-lent,base+ "$(cat build/out/games49.txt)" 3
    bash tools/reuse/games.sh OUT.csv 300 3 base,orders4,node,node+-lent,node+-orders4,base+ \
        34,116,192,274,434,531,624,738,818,858,897,935,971 3
    bash tools/reuse/human.sh OUT.csv 300 12 base,orders4,node,node+-lent,base+ 100:7 0:50 3     # 12:5 50:100 and 1:0 100:200
    py -3.12 -I tools/reuse/searches.py OUT.csv...

- Slower than the base: `node` in none of the 49 games and none of the 13, `node+-lent` in 4 of the 49 games and none of the 13.
- On top of the short budget, `barren+node+-lent` over `barren`: 0.750 [0.688, 0.800], median 0.897. `barren` is the only other idea in this
  clone.
- `orders4` has a median near 1. It helps a few searches a great deal and most not at all. The others help most searches a little.
- Before the mend, 6 repeats: `node` 0.801 [0.681, 0.873] on the 49 games and 0.742 [0.648, 0.806] on the 13. The mend changes nothing that
  can be seen here.

### 3,000 nodes a search

One repeat.

| Sample | Set over base | Cycles | Median | Generator nodes | Generators stopped (the base) | Searches that stop more | Proven (the base) | Other value, other turn | Games slower |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 13 wide games, 307 positions, 999 G | `orders4` | 0.869 [0.791, 0.915] | 0.954 | ×0.938 | 99 (101) | 0 | 179 (179) | 0, 7 | 0 of 13 |
|  | `node` | 0.752 [0.666, 0.807] | 0.813 | ×0.920 | 124 (101) | 1 | 179 (179) | 4, 8 | 0 of 13 |
|  | `node+-lent` | 0.757 [0.674, 0.812] | 0.816 | ×0.920 | 124 (101) | 1 | 179 (179) | 4, 8 | 0 of 13 |
|  | base again | 0.994 [0.983, 1.002] | 0.999 | ×1.000 | 101 (101) | 0 | 179 (179) | 0, 0 | 7 of 13 |
| ten games, 327 positions, 196 G | `orders4` | 0.905 [0.855, 0.995] | 0.994 | ×0.968 | 8 (8) | 0 | 138 (138) | 0, 0 | 1 of 10 |
|  | `node` | 0.845 [0.744, 0.946] | 0.959 | ×0.968 | 8 (8) | 0 | 138 (138) | 0, 0 | 0 of 10 |
|  | `node+-lent` | 0.847 [0.745, 0.956] | 0.982 | ×0.968 | 8 (8) | 0 | 138 (138) | 0, 0 | 0 of 10 |
|  | base again | 1.003 [0.998, 1.009] | 1.002 | ×1.000 | 8 (8) | 0 | 138 (138) | 0, 0 | 5 of 10 |

    bash tools/reuse/games.sh OUT.csv 3000 1 base,orders4,node,node+-lent,base+ \
        34,116,192,274,434,531,624,738,818,858,897,935,971 3
    bash tools/reuse/games.sh OUT.csv 3000 1 base,orders4,node,node+-lent,base+ 13:993:100 3

### To a fixed depth

Depth 2 with at most 20,000 nodes, human positions, 6 repeats.

| Sample | `node` over base | Median | `node+-lent` over base | Median | Base again |
| --- | --- | --- | --- | --- | --- |
| under 50 boards, 80 positions | 0.799 [0.752, 0.838] | 0.847 | 0.811 [0.766, 0.853] | 0.863 | 1.003 [0.998, 1.008] |
| 50 to 99 boards, 32 positions | 0.819 [0.808, 0.832] | 0.832 | 0.833 [0.823, 0.843] | 0.842 | 1.002 [0.999, 1.006] |

    bash tools/reuse/human.sh OUT.csv d2/20000 6 base,node,node+-lent,base+ 200:9 0:50 3        # and 60:11 50:100

### The parts the mend doesn't touch

These are from before the mend, 3 repeats, 12 for the human positions. `list`, `floor`, `notest` and `lent` alone do the same work as then.

| Set over base | 49 games | Median | 13 wide games | Median | 453 human positions | Median |
| --- | --- | --- | --- | --- | --- | --- |
| `list` | 0.992 [0.971, 1.007] | 0.984 | 0.992 [0.972, 1.008] | 0.970 | 0.961 [0.952, 0.969] | 0.963 |
| `floor` | 0.977 [0.936, 1.000] | 0.990 | 0.918 [0.853, 0.956] | 0.947 | 0.925 [0.916, 0.935] | 0.938 |
| `notest` | 0.992 [0.969, 1.012] | 0.964 | 0.968 [0.955, 0.982] | 0.976 | 0.958 [0.950, 0.966] | 0.965 |
| `lent` | 1.000 [0.982, 1.024] | 0.981 | 0.983 [0.970, 0.999] | 0.988 | 0.973 [0.967, 0.979] | 0.974 |
| base again | 0.995 [0.986, 1.001] | 1.003 | 1.001 [0.992, 1.009] | 1.005 | 1.003 [0.998, 1.007] | 1.003 |

The breaker timed them on games not used here and found much the same. On 50 others: `list` 0.972, `floor` 0.970, `notest` 0.978, `lent`
0.986, each interval reaching to 1 or past it.

## The stop rule, part by part

The rule: drop a part that saves less than 1% on the 49 games, or less than the two copies of the base differ by. If all together save less
than 10%, report a negative.

| Part | Alone, 3 repeats | Alone, 6 repeats | What the group loses without it | Verdict |
| --- | --- | --- | --- | --- |
| `list` | 0.992 [0.971, 1.007] | 0.984 [0.964, 0.995] | 1.018 [1.008, 1.043] | keep, near the edge |
| `floor` | 0.977 [0.936, 1.000] | | 1.035 [1.014, 1.083] | keep |
| `notest` | 0.992 [0.969, 1.012] | 0.970 [0.954, 0.979] | 1.010 [0.989, 1.045] | keep |
| `orders4`, mended | 0.864 [0.765, 0.910] | | 1.153 [1.095, 1.315] | keep: most of the gain |
| `lent` | 1.000 [0.982, 1.024] | 0.995 [0.977, 1.008] | 1.025 [1.006, 1.038]; with 6 repeats 0.995 [0.983, 1.016]; after the mend 1.004 [1.001, 1.013] | drop |
| base twice | 0.995 [0.986, 1.001] | 0.986 [0.979, 0.999] | 0.991 [0.975, 1.011]; with 6 repeats 1.007 [0.997, 1.015] | |

The rows but that of `orders4` are from before the mend.

**All together** they save 20% on the 49 games, so the group passes.

**On the total the small parts are hard to see.** Ten of the 1,703 positions hold about half of the cycles, and one of those can read 10%
off by chance. In the first batch one position with 10% of all the cycles (game 917 at 16) read 7 to 14% dearer under every single part,
though `list`, `notest` and `lent` do no work the base doesn't do. By that batch alone those three would go. So I ran them again with twice
the repeats. I chose to do so after seeing the first figures, and both batches are in the table. The rule is applied to the second.

**`list`** saves 1.6% there, and the two copies of the base differ by 1.4%. That is a pass by a hair. Its median hardly moves (0.984 and
0.985, the base's second copy 1.003 and 1.004), it saves 4% on human positions, and it is a small change. Keep it.

**`lent`** saves 0.5% there, under the 1%. It is also the largest part: a list of 40 tables that every new table must join, and memory that
stays with the thread. The breaker measured that memory: after 269 searches the process holds 29.3 MiB with the base, 46.8 with `lent`
alone, 31.2 with `node` and 28.0 with `node+-lent`. By the rule it goes. On human positions the group takes ×1.019 [1.017, 1.022] as long
without it. If small positions matter more than the total, it is right and tested, and can stay.

## Which answers can change

`list`, `notest` and `lent`: none. No timed search did other work, and none of 100 whole games changed.

`floor` and `orders4` leave every turn and its sum as they are. Three things can move:

- `floor`: the order of turns with equal sums. A q-node takes eight captures at most, so it can take another eight. That happened at 147 of
  the 17,043 q-nodes that had more than eight.
- How far a generator gets on its budget. `floor`: either way, as above. `orders4`: a little further, never less far. A step that the budget
  cuts short gives none of its turns, and the steps are smaller now. So fewer generators end with nothing.
- `orders4`: the moves a turn is written with, where other moves reach the same position. The table, the killers and the history then hold
  other moves. In the `orders` test that was so for 1.7% of the capture turns, 1.8% in check and 0.2% at main nodes. (Before the mend 5%, 3%
  and 0.2%.)

How often a search answered otherwise than the base's:

| Sample | Nodes | Searches | `floor` | `orders4` | `node` |
| --- | --- | --- | --- | --- | --- |
| 100 games, 3:993:10 | 300 | 2,837 | value 6, turn 4 | value 5, turn 24 | value 11, turn 27 |
| 49 games | 300 | 1,703 | value 1, turn 2 | value 0, turn 4 | value 1, turn 6 |
| 13 wide games | 300 | 307 | value 4, turn 2 | value 0, turn 9 | value 4, turn 10 |
| human positions | 300 | 453 | none (before the mend) | value 0, turn 1 | value 0, turn 1 |
| 13 wide games | 3,000 | 307 | not run | value 0, turn 7 | value 4, turn 8 |
| ten games, 13:993:100 | 3,000 | 327 | not run | value 0, turn 0 | value 0, turn 0 |

"Turn" counts other moves. In the first row the position reached was compared as well: it was another one in 4, 4 and 8 cases. So with
`node` 12 of 2,837 searches (0.42%) gave another value or another position. The largest change of value there was 1,616, in game 723 at turn
36: the base's search had five generators stopped by their budget, the new one has one. In four of the 12 fewer generators stopped, in one
more (3 and not 1, game 723 at 38: the search had gone another way). For the 49 and the 13 games the column `floor` is `node+-orders4`; the
other three parts change nothing. The largest seen anywhere is 6,525, in game 624 at turn 29, and it is the floor's.

    bash tools/reuse/node_check.sh answers OUTDIR 3              # every case by name
    py -3.12 -I tools/reuse/searches.py -l FILE.csv              # every search that stops more, or answers otherwise

One changed answer changes the rest of a self-play game: with `node` on, 81 of 100 whole games are the base's.

This is allowed because nothing about legality moves. The turns are the same set, each was yielded by the generator, and no stop or floor is
read as an end of the turns. A q-node not in check gives no verdict in the base either: it falls back on its own evaluation. A search is
still deterministic: no run of a set differed from another of the same set.

## What is not shown, and what would make this wrong

- **All parts on top of the other four ideas.** Only `barren` is in this clone. The merge has to time that.
- **Strength.** No match was played. The answers that change are few and look like chance, but nothing here shows that play is no worse.
- **Longer searches than 3,000 nodes.** By the `budget` test a generator can't fall behind the base's at any length. The time was not
  measured.
- **The 49 games' total hangs on ten positions,** which hold about half of the cycles. Another sample could move the group's figure by about
  0.1 either way. The medians and the human positions are steadier.
- **One repeat at 3,000 nodes.** The counts of generators and stops are exact. The cycles of a single search are not: two runs of the base
  differ by up to ×1.6 on one.
- **The budget test's exact part** (the very same nodes at the end of a point) needs the checked build and a generator that has kept no
  failed placement so far. Elsewhere the test shows "no more", not "the same".
- **Reversed Royalty.** No move rule reads its option (`family`), so `list`, `floor` and `notest` could work there too, for 1 self-play game
  in 20. Not built: the spec asks for the old path under any rule off its default.
- **One processor.** Everything ran on a Ryzen 9 9900X. The loop that moved may behave otherwise on another.
- The first version of the `floor` test reported differences. They were faults of the test: it asked for a floor in a game of Reversed
  Royalty, where none is laid, and it dropped the first turn below C. The generator was not changed.

What would make it wrong: anything that writes `scratch_` between a node's count and its generator. The generator only notices a move from a
board that is not playable here. It does not notice a list that is too short, or one of another position with the same boards. Turns would
be lost, and with `notest` on an illegal one could be given. The checked build catches both.

## When the other four are merged in

**Files and functions touched**

- `src/search.cpp`: `Search::generator_extras` (fills `moves` and `capture_floor`), and the `pull` step of `Search::qnode` (an end that is
  neither exhausted nor stopped is `CaptureBandEnd`).
- `engine/src/hypercuboid.cpp`: the constructor's members; `start_best_first`, `build`, `add_move` (new arguments); `step_best_first` and
  `step_causes_timed` (`cap_step`); `judge` (failed placements kept); `play`, `charge_play`, `realise_general` and `listed_still`;
  `placement_fails` (the loop held to its place); `start_causes` and `build_links` (`empty_lists`); `level_jumps` and `true_score_of`
  (`leveled_`); the pool (`StoreTables`, `each_store_table`, `empty_table`, `borrow_tables`, `borrow_store`, `return_store`,
  `return_tables`); `TurnGenerator`'s constructor, `Impl::next` and `exhausted`.
- `engine/include/t5d/turngen.hpp`: comments. New: `engine/include/t5d/reuse_check.hpp`, and the tools. `CMakeLists.txt`: two programs.

**What must hold**

1. Between `count_moves(s, scratch_)` and the generator's constructor nothing may list, count, replay or search. `scratch_` is one buffer
   for the whole search. `mainrep` and `checkrep` are the danger: they play a turn first. Count again after it.
2. The generator throws at a move from a board that is not playable. It cannot see a list that is too short or of another position with the
   same boards: that could make a false mate, and with `notest` an illegal turn. Only the checked build sees it. Run `node_check.sh checked`
   on the merged tree.
3. `carry`: a failure learnt in a floored generator covers the options that were kept. An option left out may be the one that stops the
   capture. So it must not be stored as holding for every option of a board. `Hyper::floored()` says which kind it is.
4. `carry` again: a table it adds to the store must be emptied for each search. If `lent` is kept, list it in `StoreTables`.
5. A floored generator that comes to its end is not `stopped()`. `barren` counts empty stops, so it counts as before.
6. Moves left out are charged to the budget as if they were kept. If a merge stops that, a budget reaches further and answers change.
   `node_check.sh floor` holds it now.
7. Nothing may read `exhausted()` as the end of the turns under the floor. It stays false there, and `stats().exhaustive` too.
8. A play on the way back to a pause goes through `Hyper::charge_play`, not `budget_.spend()`. A merge that adds a walk, or a charge per
   step, has to keep that, or a long read falls behind the base's again. `node_check.sh budget` holds it.
9. After the merge, time every switch off against `build/ref` once more, and look at 917 and 397 search by search.

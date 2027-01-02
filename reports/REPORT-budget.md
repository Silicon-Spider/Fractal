# The short budget (`barren`, `steps`): report

Branch `budget`, built on ccfb453. The spec is entry 2 of `chosen` ("short-budget") in `S/reuse/read/choice.json`; `S` is the
brief's scratchpad. All figures were measured in this build on 31 December 2026 and 1 January 2027, on the shared desktop, at 300
nodes a turn unless another number is given.

How to read them: "cycles" are the thread's own processor cycles, the least of the repeats of each search. A ratio is one
set's sum over the other's. Intervals are 95%, by drawing whole games again. "Median search" is the median of the ratios
search by search. Every table says how many repeats it had, and section 11 has the command for each.

## In short

- **What it is.** A generator that spends its whole budget without finding one turn is the dearest thing a search does: in the
  spec's 52 games it takes about as long as 57 others. Once a side's generators have run dry twice, 93% of its later ones
  run dry as well (section 8). So they get less, until one of them finds a turn or proves there is none.
- **What was built.** The rule was in the base already. I checked it against the spec, found one departure and mended it.
  I tried 18 other forms. One earned its place, as a second switch: `steps` acts after one dry generator instead of two,
  and gives a quarter of the budget, then an eighth, a sixteenth and a thirty-second. `barren` alone is the spec's form.
  **The best form is `barren+steps`.**
- **What it is worth.** On new games made for this test, in the 29 of 500 where a generator runs out: 0.47 of the base's cycles
  [0.34, 0.66]; over all 500 games 0.84 [0.73, 0.93]. On top of this round's `node`, `facts` and `replies` it saves the same share:
  0.47 [0.32, 0.79] in the 29 and 0.82 [0.69, 0.96] over the 500. In the 52 recorded games where a generator runs out it is
  0.36 there [0.28, 0.49].
- **Where it is worth nothing.** The median search doesn't change. On human positions no generator runs dry at 300 nodes (one
  of 949 searches has one that runs out, after it gave turns), and the ratio is 1.00. A handful of games carries the whole gain.
- **What it changes.** It prunes, so it can change an answer: of the 22,889 searches in the 1,000 recorded games, 19 end with
  another turn and 28 with another value (`barren` alone: 14 and 14). On top of the other three it is 10 and 11 (4 and 4). No mate
  or stalemate was wrong and no search ended undecided. In 4,976 match games at equal nodes neither form lost ground to the base.
- **The stop rule** has four conditions and none is met: no wrong mate or stalemate, no rise in undecided roots (0 everywhere),
  55% (`barren`) and 64% (`barren+steps`) saved on top of the other three where it asks for 10%, and no match interval wholly
  below zero.

| Cycles over the base's | Searches | Repeats | `barren` | `barren+steps` | the same set twice |
| --- | --- | --- | --- | --- | --- |
| **29 new games** where a generator runs out | 564 | 3 | 0.533 [0.397, 0.717] | **0.470 [0.340, 0.658]** | 1.011 [0.980, 1.044] |
| all **500 new games** | 10,689 | 1 | 0.856 [0.758, 0.943] | **0.835 [0.734, 0.929]** | 1.001 [0.995, 1.007] |
| the spec's 52 recorded games with such generators | 1,100 | 3 | 0.462 [0.385, 0.572] | 0.347 [0.280, 0.441] | 0.999 [0.998, 1.001] |
| the 49 control games (17:997:20 except 57) | 1,703 | 3 | 0.705 [0.552, 1.002] | 0.653 [0.479, 1.002] | 1.001 [0.999, 1.004] |
| the spec's 13 wide games | 307 | 3 | 0.988 [0.963, 1.003] | 0.981 [0.945, 1.003] | 1.000 [0.998, 1.002] |
| human positions under 50 boards | 433 | 3 | 1.001 [0.996, 1.005] | 0.999 [0.994, 1.004] | 0.999 [0.994, 1.004] |
| human positions, 50 to 99 boards | 382 | 3 | 1.002 [0.999, 1.006] | 1.001 [0.996, 1.005] | 1.001 [0.998, 1.005] |
| human positions, 100 to 199 boards | 134 | 3 | 1.003 [0.996, 1.007] | 1.008 [0.998, 1.015] | 0.996 [0.985, 1.006] |
| every 4th of the 52, 3,000 nodes a turn | 301 | 1 | 0.401 [0.289, 0.608] | 0.291 [0.226, 0.431] | |
| **On top of `node+facts+replies`, over their cycles:** | | | | | |
| **the 29 new games** | 564 | 3 | 0.509 [0.359, 0.869] | **0.465 [0.323, 0.787]** | 0.991 [0.974, 1.011] |
| all **500 new games** | 10,689 | 1 | 0.833 [0.701, 0.977] | **0.815 [0.685, 0.958]** | 1.006 [0.993, 1.017] |
| the 52 | 1,100 | 3 | 0.450 [0.340, 0.601] | 0.359 [0.275, 0.492] | 0.993 [0.978, 1.013] |
| the 49 control games | 1,703 | 3 | 0.536 [0.340, 1.007] | 0.512 [0.315, 0.994] | 1.006 [0.989, 1.017] |
| the 13 wide games | 307 | 3 | 0.969 [0.928, 1.003] | 0.948 [0.902, 0.986] | 0.977 [0.959, 1.001] |

The median search is between 0.992 and 1.007 in every row. The median game is 0.93 (`barren`) and 0.81 (`barren+steps`) in the 29
new games, 0.94 and 0.77 in the 52, 0.55 and 0.26 at 3,000 nodes, and between 0.999 and 1.010 in the other rows above the line. On
top of the other three it is 0.97 and 0.97 in the 29, 0.96 and 0.92 in the 52, and between 0.982 and 0.998 in the other rows.

`steps` over `barren`: 0.751 [0.690, 0.814] in the 52 games, where I chose it; 0.882 [0.814, 0.938] in the 29 new ones, where I
didn't. The second is the fair figure. At 3,000 nodes: 0.727 [0.596, 0.860]. On top of the other three: 0.798 [0.709, 0.889] in the
52, 0.915 [0.837, 0.973] in the 29.

## 1. The rule, and the code

`Search::barren_` holds two counts, one a side. All of it is per `Search`, so several searches under different switches don't
meet.

- **Written** when a node is done with its generator, before the detector is asked: one more if the generator was stopped and had
  given no turn, otherwise 0 (`Search::read_generator`).
- **Read** when the next generator is built, below the root alone (`Search::generator_extras`). `barren`: from 2 on, an eighth.
  `barren+steps`: a quarter from 1 on, an eighth from 2, a sixteenth from 3, a thirty-second from 4.
- **Divided** last, after the cut to 20,000 plus the position's moves (`GeneratorExtras::divide`, in the generator's constructor).
- **Dropped** at the start of `run()`.
- The root's generator and every detector call keep their whole budgets.

**The one departure from the spec, mended.** A generator that threw an error left the count as it was. The spec says "in every
other case set it to 0". Both `failed` lambdas (`node`, `qnode`) do that now. It never happened in a recorded game; the check in
section 2 shows it with errors made on purpose (295 faults before, 0 after).

Changed by me: `src/search.cpp` (`generator_extras` and one line in each `failed`), `include/fractal/search.hpp` (`kBarrenSteps`),
`engine/include/t5d/reuse.hpp` (`steps`), `CMakeLists.txt` (one tool), `tools/bench/fractal_match.cpp` (starts named one by one).
The rest is new files under `tools/`.

## 2. The equality tests of the spec

`fractal-barren` checks the rule from outside. It watches a search through its seams (every generator built, every node ended,
every detector call), keeps its own copy of the two counts, works out what each generator's budget must be and compares. Then it
searches the same position without the switch and compares the results.

| Budgets | Form | Games | Searches | with a short budget | generators given one | faults |
| --- | --- | --- | --- | --- | --- | --- |
| as shipped | `barren+steps` | all 1,000 recorded | 22,889 | 94, in 40 games | 4,655 | **0** |
| as shipped | `barren` | all 1,000 recorded | 22,889 | 61, in 30 games | 3,419 | **0** |
| as shipped | `barren+steps` | the 29 new games | 564 | 27, in 20 games | 1,438 | **0** |
| as shipped | `barren` | the 29 new games | 564 | 19, in 15 games | 1,025 | **0** |
| small (200 and 2,000 nodes) | `barren+steps` | 7:997:10 | 2,615 | 127, in 32 games | 9,087 | **0** |
| small | `barren` | 7:997:10 | 2,615 | 91, in 26 games | 7,313 | **0** |
| small, every 7th generator throws | `barren+steps` | 3:993:33 | 602 | 42, in 12 games | 2,649 | **0** |
| small, every 7th generator throws | `barren` | 3:993:33 | 602 | 30, in 11 games | 2,062 | **0** |
| as shipped, merged tree (section 10) | `node+facts+replies+barren+steps` | all 1,000 recorded | 22,889 | 60, in 35 games | 2,314 | **0** |
| as shipped, merged tree | `node+facts+replies+barren` | all 1,000 recorded | 22,889 | 33, in 23 games | 1,615 | **0** |

What each part of the spec's test came to:

- **(a) Where no side runs dry twice running (once, with `steps`), nothing changes.** Every search without a short budget is the
  same as the base's in every counter, the value, the turn, the depth and every word of the table: 22,795 of 22,795 with
  `barren+steps`, 22,828 of 22,828 with `barren`. Both start from the same table each time. Of the 94 others 19 end with another
  turn and 28 with another value; of the 61 others 14 and 14.
  With the other three ideas on (the merged tree) it is 22,829 of 22,829 and 22,856 of 22,856. All the searches with a short budget
  are in the spec's 52 games there, so the other 948 are untouched, as the spec says. Of the 60 others 10 end with another turn
  and 11 with another value; of the 33 others 4 and 4.
  Whole games agree: against the base's recorded lines, `barren` gives the same `data` line in 989 of 1,000 games and
  `barren+steps` in 985. Each of the 11 and 15 others has a search with a short budget (checked at each game's own number of
  nodes). In the 500 new games it is 497 and 494, and each of the others has one too.
- **(b) Every mate and stalemate it relies on is right.** Each such verdict in a search with a short budget was asked again of the
  detector at ten times its budget. Confirmed: 421 of 421 (`barren+steps`, recorded games), 155 of 155 (`barren`), 549 of 549
  (both, new games), 400 of 400 (merged tree, with the steps) and 1,864 of 1,864 at small budgets. In the merged tree the plain
  form meets no such verdict in its 33 searches, so there is nothing to confirm there.
  The seven mates claimed at a root are claimed without the switch too. Values called proven: all 21 as shipped are met by a proven
  value of the search without the switch. At small budgets 79 of 80 are met; one stays open: game 387 after 10 turns, "at least
  -38, proven", where the search with whole budgets says "at least 247" without a proof. That agrees with it but doesn't confirm
  it.
- **(c) Undecided roots:** 0 with the switch and 0 without, in every run here, in the timings and in the matches.
- **(d) The root's generator** had its whole budget each time: 40,212 root generators checked with `barren+steps`, 7 of them
  built while the side's count was up; at small budgets 446 more of that kind.

**Would the check notice a mistake?** `barren_broken.py` breaks the rule in seventeen places, one at a time (the root not spared,
one count for both sides, the count kept from search to search, the budget divided before the cut, quiescence nodes left out, and
so on). The check caught all seventeen and found nothing in the unbroken search. One copy got through at first, because I had put
the mistake only where the four sample games never go; placed in all four constructor calls it was caught.

## 3. Timings in full

Three repeats, sets `base,barren,barren+steps,base+` in turn in one process. No run printed `NONDET`.

| Sample | Set | Budget units | Stops | Detector calls | Other turn | Other value | The same in every counter |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 52 games, 1,100 searches | base | 140.5 M | 2,393 | 1,248 | | | |
| | `barren` | 97.3 M | 3,582 | 1,859 | 18 | 19 | 1,035 |
| | `barren+steps` | 82.8 M | 4,583 | 2,521 | 25 | 35 | 1,011 |
| 49 games, 1,703 searches | base | 42.5 M | 288 | 193 | | | |
| | `barren` | 37.6 M | 374 | 193 | 1 | 1 | 1,698 |
| | `barren+steps` | 36.4 M | 474 | 218 | 2 | 3 | 1,695 |
| 13 wide games, 307 searches | base | 21.1 M | 3 | 3 | | | |
| | either form | 21.0, 20.9 M | 45 | 45 | 1 | 1 | 306 |
| 29 new games, 564 searches | base | 43.5 M | 671 | 472 | | | |
| | `barren` | 32.9 M | 1,095 | 815 | 4 | 5 | 546 |
| | `barren+steps` | 29.6 M | 1,274 | 875 | 7 | 9 | 539 |
| human positions, 949 searches | all four | 9.4 M | 1 | 0 | 0 | 0 | 949 |

Undecided roots: 0 in every row. Stops go up while the budget units go down: a node whose generator is cut short has at most one
child (the detector's turn), so the same 300 nodes reach more positions of the same kind, and their generators run dry too. In
these runs each set keeps its own table through a game, as play does, so one changed search can change later ones where no budget
was cut. That is why 25 turns differ here and 19 in section 2.

**The 52 games by width** (`barren`, `barren+steps`): under 50 boards 0.72 and 0.52, 50 to 99 boards 0.74 and 0.41, 100 to 199
boards 0.45 and 0.33, 200 and more 0.41 and 0.33. So wide boards aren't the cause: it happens at every width.

**Who carries the saving.** In the searches that went the same way as the base's, both forms are at 1.001.

- 52 games: 88 of 1,100 searches went another way (`barren+steps`). They hold 79% of the time and come down to 0.17. Most is
  saved by games 422, 926, 193, 878 and 963; without those five the ratio is 0.42. `barren`: 64 searches, 73% of the time, down
  to 0.26; most by 926, 422, 536, 632 and 193; without them 0.56.
- 49 control games: three games, 757, 917 and 397, carry all of it. Without them 1.00. That is why the interval reaches 1.00.
- 29 new games: 408, 275, 440, 434 and 64; without them 0.70 (`barren+steps`).

**On top of the other three ideas**, the spec's own yardstick. I merged this branch with `node`, `facts` and `replies` as they
stood that night, in a scratch tree (section 10), and timed the same games there (three repeats, the 500 one):

| Sample | Set | Cycles over `node+facts+replies` | Budget units | Stops | Detector calls | Other turn | Other value |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 52 games, 1,100 searches | `node+facts+replies` | 1 | 95.8 M | 1,523 | 468 | | |
| | with `barren` | 0.450 [0.340, 0.601] | 68.9 M | 1,839 | 515 | 5 | 5 |
| | with `barren+steps` | 0.359 [0.275, 0.492] | 62.6 M | 2,356 | 628 | 15 | 15 |
| 29 new games, 564 searches | `node+facts+replies` | 1 | 31.1 M | 408 | 243 | | |
| | with `barren` | 0.509 [0.359, 0.869] | 24.3 M | 502 | 323 | 1 | 1 |
| | with `barren+steps` | 0.465 [0.323, 0.787] | 23.0 M | 516 | 333 | 5 | 3 |
| 500 new games, 10,689 searches | `node+facts+replies` | 1 | 218.7 M | 409 | 243 | | |
| | with `barren` | 0.833 [0.701, 0.977] | 211.9 M | 503 | 323 | 1 | 1 |
| | with `barren+steps` | 0.815 [0.685, 0.958] | 210.5 M | 517 | 333 | 5 | 3 |
| 49 control games, 1,703 searches | `node+facts+replies` | 1 | 33.7 M | 243 | 165 | | |
| | either form | 0.536, 0.512 | 29.3, 28.6 M | 293 | 165 | 0 | 0 |
| 13 wide games, 307 searches | `node+facts+replies` | 1 | 15.9 M | 2 | 0 | | |
| | either form | 0.969, 0.948 | 15.8 M | 4 | 0 | 1 | 1 |

- Undecided roots: 0 in every row.
- Who carries it: in the 52, games 890, 193, 373, 723 and 757, about a tenth of the saving each (without them 0.47). In the 29,
  games 408, 275, 434, 440 and 194 (without them 0.90). In the 49, games 757 and 917 alone (without them and 397: 0.99).
- In the 13 wide games the same set timed twice differs by 2%, so the 3% and 5% there are hardly more than noise.
- Before that merge I had measured the 52 with the first round's program (`S/reuse/c-choose/all`, a copy whose rule spares the
  root as here), one repeat: 0.547 [0.444, 0.694] and 0.433 [0.341, 0.566]. The two builds of the other three differ in speed, and
  both leave this idea a saving of about half.

## 4. The forms tried

The 52 games, one repeat each, three batches; `barren` was in all three (0.473, 0.471, 0.464), so rows from different batches
compare to about 0.01. All of them live on the branch `budget-trials`, not here. "Dry" is a generator stopped without one turn.

| Form | Cycles over the base's | Stops | Detector calls | Other turn | Other value |
| --- | --- | --- | --- | --- | --- |
| `barren`: after 2, an eighth (the spec's) | 0.473 [0.397, 0.577] | 3,582 | 1,859 | 18 | 19 |
| after 1 instead of 2 | 0.422 [0.353, 0.515] | 4,220 | 2,347 | 26 | 39 |
| after 3 | 0.502 [0.420, 0.612] | 3,291 | 1,701 | 12 | 12 |
| a quarter | 0.604 [0.524, 0.708] | 3,149 | 1,569 | 13 | 11 |
| a sixteenth | 0.428 [0.349, 0.537] | 4,059 | 2,200 | 23 | 24 |
| a sixty-fourth | 0.394 [0.313, 0.502] | 4,419 | 2,545 | 24 | 27 |
| every eighth dry generator gets the whole budget | 0.600 [0.524, 0.695] | 2,867 | 1,518 | 17 | 15 |
| the detector's last turn tried again before it is asked | 0.477 [0.401, 0.581] | 3,575 | 528 | 21 | 20 |
| the position's moves not divided, the 20,000 alone | 0.605 [0.524, 0.705] | 3,184 | 1,642 | 13 | 12 |
| capture-only nodes counted apart | 0.482 [0.404, 0.586] | 3,606 | 1,875 | 15 | 18 |
| after 2: an eighth, 16th, 32nd, 64th | 0.405 [0.325, 0.515] | 4,182 | 2,286 | 20 | 23 |
| after 1, a sixteenth | 0.367 [0.296, 0.468] | 4,879 | 2,859 | 34 | 48 |
| after 1: a half, 4th, 8th, 16th | 0.394 [0.321, 0.494] | 4,135 | 2,213 | 22 | 27 |
| **`barren+steps`: after 1, a 4th, 8th, 16th, 32nd** | **0.359 [0.290, 0.458]** | 4,583 | 2,521 | 25 | 35 |
| the same, every 8th dry generator a quarter again | 0.380 [0.316, 0.474] | 3,873 | 2,041 | 22 | 29 |
| the same, every 4th | 0.409 [0.344, 0.502] | 3,767 | 1,980 | 22 | 27 |

Three more mixes gave 0.406 (after 2, graded, with the detector's last turn), 0.417 and 0.427 (after 2, graded, every 8th or 4th
an eighth again).

Why `steps` and not the others: it is the fastest of the forms, together with "after 1, a sixteenth", and changes fewer turns than
that one (25 against 34). Its first cut is mild, where the count says least, and its later ones are deep, where the count says
most.

- The whole budget now and then costs a quarter of the gain and saves one changed turn (17 for 18). Left out.
- The detector's last turn does save its calls (528 for 1,859), but those cost next to nothing. No gain. Left out.
- **A danger looked for and not found.** With a very short budget a side can stay "dry" because its generators can no longer find
  the turn that would clear the count. Stops do rise (2,393 to 4,583). A form that tries a longer budget now and then brings them
  down to 3,873, but costs 9% and changes about as many turns. At 3,000 nodes a turn, where a side could stay caught ten times as
  long, the picture is the same: 0.291 without and 0.342 with it, 10 and 9 other turns of 301. So it isn't in.

## 5. A smaller budget for every generator: the owner's open question

The same games, one repeat, each column one batch (the 52 games: two; the lower three rows are from the second, where
`barren+steps` was 0.353 and flat 10,000 0.716). "flat 10,000" is `PROTO_BUDGET=10000`: every generator has 10,000 nodes plus the
position's moves instead of 20,000 plus the moves. (The trials' own setting for it gives the same counters.)

| Cycles over the base's (20,000) | 52 games with stops | 49 control games | 13 wide games | human under 50 | human 50 to 99 | human 100 to 199 |
| --- | --- | --- | --- | --- | --- | --- |
| flat 10,000 | 0.743 [0.670, 0.826] | 0.769 [0.643, 0.997] | 0.989 [0.960, 1.010] | 1.015 | 1.026 | 0.995 |
| flat 5,000 | 0.540 [0.483, 0.608] | 0.684 [0.513, 0.980] | 0.999 [0.767, 1.236] | 1.007 | 1.014 | 1.004 |
| flat 2,500 | 0.489 [0.394, 0.610] | 0.660 [0.471, 0.991] | 0.835 [0.662, 1.002] | 1.019 | 1.005 | 0.989 |
| `barren+steps` | **0.359 [0.290, 0.458]** | **0.651 [0.474, 0.998]** | 0.969 [0.943, 1.006] | 1.019 | 1.007 | 0.978 |
| flat 10,000 and `barren+steps` | **0.289 [0.223, 0.381]** | 0.526 [0.326, 0.929] | 0.957 [0.900, 1.002] | 1.015 | 1.010 | 1.009 |
| flat 5,000 and `barren+steps` | 0.293 [0.200, 0.423] | 0.516 [0.315, 0.924] | | | | |
| the base twice | 1.011 [1.001, 1.021] | 0.996 [0.990, 0.999] | 0.992 [0.984, 1.001] | 1.011 | 0.994 | 1.004 |

(The human columns are noise: intervals about 0.03 wide on each side, and nothing in them changes but 6 searches at flat 2,500.)

| Counts | Stops: 52 / 49 / 13 / human | Detector calls, same order | Undecided roots | Other turns: of 1,100 / 1,703 / 307 / 949 |
| --- | --- | --- | --- | --- |
| base, 20,000 | 2,393 / 288 / 3 / 1 | 1,248 / 193 / 3 / 0 | 0 | |
| flat 10,000 | 3,286 / 386 / 18 / 1 | 1,784 / 272 / 18 / 0 | 0 | 32 / 4 / 0 / 0 |
| flat 5,000 | 4,014 / 526 / 198 / 1 | 2,276 / 309 / 189 / 0 | 0 | 53 / 5 / 2 / 0 |
| flat 2,500 | 5,267 / 884 / 420 / 19 | 3,222 / 607 / 401 / 12 | 0 | 88 / 10 / 8 / 1 |
| `barren+steps` | 4,583 / 474 / 45 / 1 | 2,521 / 218 / 45 / 0 | 0 | 25 / 2 / 1 / 0 |
| flat 10,000 and `barren+steps` | 6,082 / 639 / 63 / 1 | 3,550 / 375 / 63 / 0 | 0 | 55 / 5 / 1 / 0 |
| flat 5,000 and `barren+steps` | 7,452 / 938 | 4,542 / 536 | 0 | 78 / 7 |

What it says:

- **Where generators run out, the short budget beats every flat one**: it is faster than flat 2,500 (0.36 for 0.49) and changes
  25 turns where that changes 88, because it takes the budget away only where it is wasted.
- **In the 13 wide games a flat cut stops generators that would have finished.** Flat 5,000 stops 198 instead of 3 and saves
  nothing, as the detector pays for it. Flat 2,500 stops 420 and is faster than the short budget there (0.84, though the interval
  reaches 1.00), at the price of 8 changed turns in 307.
- **Both together save more**: with the steps on, flat 10,000 takes another fifth off the games with stops (0.289 for 0.353),
  with 55 changed turns instead of 25. Flat 5,000 adds nothing to that but changed turns. Whether the smaller budget costs
  strength isn't settled (section 6), so I don't propose it. If the owner wants a smaller flat budget, 10,000 on top of the steps
  is the one to try.
- On human positions at 300 nodes the budget doesn't matter down to 5,000: nothing there comes near it.

## 6. The other turns: are they worse?

**A judge.** Wherever the sets chose different turns in the 52 games, the position after each of them was searched by the engine
itself with 1,500 nodes, an empty table, no switch and the whole 100,000 nodes a generator (400 nodes in games 878, 918, 932 and
963, where 1,500 took too long). "Wins" is the change in the chance to win, added up.

| Set | Other turns of 1,100 | better / worse / equal | Wins, all together | per 1,000 turns, 95% |
| --- | --- | --- | --- | --- |
| `barren` | 18 | 11 / 4 / 3 | +0.13 | +0.01 to +0.29 |
| `barren+steps` | 25 | 12 / 10 / 3 | +0.11 | -0.78 to +0.82 |
| flat 10,000 | 32 | 13 / 18 / 1 | -1.51 | -3.96 to +0.44 |
| flat 5,000 | 53 | 25 / 26 / 2 | -1.53 | -4.14 to +0.81 |
| flat 2,500 | 88 | 43 / 38 / 7 | -1.85 | -5.18 to +1.53 |

The judge is the engine itself, so it shares its mistakes. It finds no harm in either form. For the flat budgets it leans the
wrong way, without being sure.

**Matches at equal nodes**, both colours from each start, no game undecided. A pair is the two games from one start.

| Match | Starts | Games | Won / lost / neither | Pairs that were the same game twice | Uneven pairs, for / against | Elo |
| --- | --- | --- | --- | --- | --- | --- |
| `barren` v base, 100 boards or more | 483 | 966 | 132 / 132 / 702 | 472 | 0 / 0 | 0, within 2.1 |
| `barren` v base, ordinary games | 500 | 1,000 | 304 / 304 / 392 | 499 | 0 / 0 | 0, within 2.1 |
| `barren+steps` v base, 100 boards or more | 483 | 966 | 132 / 134 / 700 | 468 | 0 / 2 | -0.7 [-1.7, +0.3] |
| `barren+steps` v base, ordinary games | 500 | 1,000 | 304 / 304 / 392 | 499 | 0 / 0 | 0, within 2.1 |
| `barren+steps` v base, from starts where it acts | 261 | 522 | 130 / 115 / 277 | 154 | 17 / 8 | +10 [0, +20] |
| `barren` v base, from starts where it acts | 261 | 522 | 128 / 106 / 288 | 185 | 19 / 3 | +15 [+1, +29] |
| flat 5,000 v base, 100 boards or more | 483 | 966 | 133 / 134 / 699 | 446 | 1 / 2 | -0.4 [-2.5, +1.8] |

- "Within 2.1": no pair was uneven, so an interval from their spread has no width. What holds at 95% is that fewer than 0.6% of
  pairs are uneven; if all of those went one way, that is 2.1 Elo.
- The first four matches can hardly see the change: nearly all their pairs are one game played twice. So the fifth and sixth start
  where it acts: every turn of the 52 and the 29 games where `barren+steps` and the base searched differently, up to 300 boards
  (87 starts from 41 games, twins left out), played with 200, 300 and 450 nodes. Pairs from one game are drawn together. Three
  starts with 450 nodes were cut by the clock (600 s) and left out, one and two of them.
- Both forms come out a little ahead there. That can be: a node that is cut short leaves its share of the nodes to others. But
  the starts are chosen, and the intervals begin at zero. Read it as "no loss", not as a gain.
- In the wide match of `barren+steps` both uneven pairs went against it. Two are too few to say anything, but they are not in its
  favour.
- With two and three uneven pairs the intervals of the third and the last row are too narrow as well. The bound that holds is 4.5
  Elo either way for `barren+steps` from 100 boards, and 5.6 for flat 5,000.
- Seconds a turn, `barren+steps` over base: 0.58 from wide starts, 0.74 in ordinary games, 0.33 where it acts.

## 7. Every switch off is still the base; the suites

- **The same answers:** 300 self-play games (0 to 299) with `REUSE` unset give the base's recorded `data` lines, 300 of 300. In
  the 49 control games no counter of any of the 1,703 searches differs from the unchanged build of ccfb453.
- **No slower:** 0.992 of the unchanged build's cycles [0.985, 0.996], median search 0.995 (three repeats, the two programs side
  by side). That is the layout of the code, not a gain.
- **`fractal-tests`, 536 tests:** the same 25 names fail with `REUSE=barren`, with `REUSE=barren+steps` and on the base.
- **`t5d-tests`, 369 tests:** with one process at a time, five fail in both forms, and all five are on the base's list of nine.
  The other four of that list, and once a tenth (`gate_exe_refuses_a_bad_command_line_with_status_2`), fail only when several
  processes run at once: they share one scratch file ("being used by another process"). With one process the unchanged build
  fails the same five and no other.
- So no test fails because of a switch here. The suites ran on the code as it is; since then only a comment, scripts and this
  report changed. After the last build 30 games with `REUSE` unset gave the base's lines again (30 of 30).

## 8. Why it works

An instrumented copy of the base's search wrote down every generator in the 52 games, with the count its side had when it was
built:

| Count | Generators below the root | stopped without one turn |
| --- | --- | --- |
| 0 | 74,007 | 0.4% |
| 1 | 339 | 47% |
| 2 | 155 | 65% |
| 3 | 100 | 82% |
| 4 to 7 | 255 | 86% |
| 8 to 15 | 290 | 95% |
| 16 and more | 1,189 | 99% |

So one dry generator already makes the next a coin toss, and after that the odds only get worse. That is what `steps` follows. Of
the 1,989 generators with a count of 2 or more, 939 are at quiescence nodes in check, 996 at quiescence nodes that read captures
and 54 at main nodes.

A dry generator is dear. Below the root, the 2,329 dry ones took 57 times as long on average as the 73,990 that weren't stopped.
(This log counts ticks of the clock, not the thread's own cycles, on a shared machine. So take this and the shares below as rough.)

Of the time of these searches in the base, 45% goes into dry generators with a count of 2 or more, and 13% into those with less.
With `barren` it is 10% and 12%, with `barren+steps` 1% and 8%. The detector, which answers in their place, takes 3% and 4%.

What gets lost: 135 of the 1,989 generators with a count of 2 or more found a turn with the whole budget, 35 of them within an
eighth of it. The other 100 are the pruning.

## 9. What is not shown

- **The final merge.** The figure on top of the other three comes from my scratch merge of branches that may still change. It has
  to be measured again on the real one, and the interplay with `carry` was not measured here at all.
- **It is a pruning.** "No harm found" rests on a judge that shares the engine's mistakes and on matches in which few games
  differ. The interval of the sharpest match is 20 Elo wide, and that is Elo from chosen starts, not of the engine.
- **No match at equal time was played.** The saved time sits in rare turns; what a clock would make of it is open.
- **Long searches:** 3,000 nodes a turn were timed on 13 games, with no match and no judge.
- **Several threads:** each has its own counts by construction, and the suite's tests with two and four threads pass with both
  forms. No search of several threads was measured where the rule acts.
- **The form was chosen on the 52 games.** On the new games its lead over `barren` is smaller (0.88, not 0.75). Quote that one.
- **Rare and large:** 29 of 500 new games and 52 of 1,000 recorded ones. In the 500 the best three games carry over half of the
  saving. A set of games without such a side gains nothing.
- The machine was shared. Cycles hold up well (the same set twice: 0.98 to 1.01 [0.96, 1.05] at worst, usually within 0.3%),
  seconds don't.

## 10. For the merge

- **Tried:** I merged this branch with `node` (05f4426), `facts` (a68590c) and `replies` (ac63b62) as they stood at 03:05 on 1
  January, in a scratch tree (`build/merged`, not on any branch here). Four places conflict, all simple:
  - `Search::generator_extras`: my `if` block goes where the base had its one `barren` line; the others' lines stay.
  - `CMakeLists.txt`, the tool targets and the static list, and the tool list in `tools/reuse/README.md`: both sides' lines.
  - Reports and scripts of one name. (`replies` has a `match.sh` too, so mine is now `matches.sh`.)

  The two `failed` lambdas, `reuse.hpp` and `search.hpp` merge by themselves. With every switch off the merged tree gives the
  base's lines (10 of 10 games), with `barren+steps` this branch's (10 of 10, games 420 to 429), and `fractal-barren` finds no
  fault in it with everything on (section 2). `replies` tries its turn before it builds a generator, in both kinds of node, as
  point 1 below needs.
- `carry` (5fb0b25) meets this branch in the same places only, but `facts` in six places of `hypercuboid.cpp`. I left it out.
- **What must hold:**
  1. `read_generator` runs for every node that built a generator, before the detector is asked (the turn it finds is searched
     below this node, and the generators there must see the new count), and for no other node. A node that is decided before its
     generator is built (a hint, a reply tried first) must leave the counts alone: that is what `if (gen)` does. If a reply is
     tried after the generator is built but before it is asked, `read_generator` would clear the count. Try it before.
  2. The division stays the last thing done to the budget, after `cut_budget`. Divided before, 100,000 / 8 escapes the cut and
     the "short" budget is 12,500.
  3. The root is spared (`ply > 0`), in every iteration.
  4. The counts belong to the `Search` and are cleared in `run()`.
- **With `carry`:** it needs `barren` in first (the first round's finding: without it, carrying every failure made wide games
  slower).
- **The table:** neither switch is in the transposition table's tag. An engine that changes them between searches and keeps its
  table mixes entries of both kinds. Every program here gives each set its own engine.
- **Then run again:** `barren.sh` on the 52 games, `barren_broken.py`, and the timing on top of the other switches.
- If only one form is to survive, keep `barren+steps` and drop `kBarren`: the rule is then one line.

## 11. How to repeat it

From the clone, after `cmake --build build/engine -j 6`, with `/c/msys64/ucrt64/bin` on the path. The results of these runs are
in `build/out/` (not committed).

    G52=29,33,136,182,193,233,289,373,397,401,406,410,420,422,433,453,463,473,536,539,548,585,601,624,632,705,709,712,723,757,762,763,791,804,808,821,835,840,844,868,878,890,917,918,920,926,932,947,949,963,967,973
    G49=$(seq 17 20 997 | grep -v '^57$' | paste -sd,)
    G13=34,116,192,274,434,531,624,738,818,858,897,935,971
    G29=17,46,64,67,85,90,148,151,158,194,202,210,220,246,258,268,275,293,294,338,345,385,393,404,408,419,434,436,440

**Equality (section 2)**

    bash tools/reuse/barren.sh OUT barren+steps 100000 100000 300 0:999:1 3        # 16 minutes; the same with barren
    bash tools/reuse/barren.sh OUT barren 200 2000 300 7:997:10 3                  # small budgets; THROW=7 in front: errors
    py -3.12 -X utf8 tools/reuse/barren_broken.py                                  # the seventeen broken copies: 17 minutes
    REUSE=barren bash tools/reuse/selfplay.sh DIR 0 999 3; py -3.12 -X utf8 tools/reuse/lines.py S/runs_v6/lean_20k DIR

**Timings (sections 3 and "In short")**

    bash tools/reuse/games.sh OUT.csv 300 3 base,barren,barren+steps,base+ $G52 3  # and $G49, $G13; then:
    py -3.12 -X utf8 tools/reuse/budgets.py OUT.csv                                # -b barren: against barren; -lo, -hi: by width
    py -3.12 -X utf8 tools/reuse/sum.py -g OUT.csv                                 # which games carry it
    py -3.12 -X utf8 tools/reuse/acted.py barren+steps base OUT.csv                # where it acts
    bash tools/reuse/human.sh OUT.csv 300 3 base,barren,barren+steps,base+ 37:0 0:50 3      # 5:0 50:100 and 1:0 100:200

**On top of the other three** (sections 2, 3 and 10). The scratch merge is `build/merged`, commit c2767ab of the scratch repository
`build/dbg/mt.git`. On the real merge the same two lines do, with its own scripts:

    X=node+facts+replies; bash build/merged/tools/reuse/games.sh OUT.csv 300 3 $X,$X+barren,$X+barren+steps,$X+ $G52 1    # 29 minutes; $G49, $G13, $G29
    EXE="$(pwd -W)/build/merged/build/engine/fractal-barren.exe" bash tools/reuse/barren.sh OUT $X+barren+steps 100000 100000 300 0:999:1 3   # 5 minutes

**The new games**

    REUSE= bash tools/reuse/selfplay.sh NEW 0 499 3 --seed 20270101                # and with REUSE=barren, barren+steps: lines.py
    bash tools/reuse/games.sh OUT.csv 300 3 base,barren,barren+steps,base+ $G29 3 NEW/part*.txt     # NEW as a full path

**Matches (section 6)**

    bash tools/reuse/matches.sh DIR barren+steps base 300 300 5 wide 100             # 966 games
    bash tools/reuse/matches.sh DIR barren+steps base 300 300 5 tool 20261231 0 499  # 1,000 games
    py -3.12 -X utf8 tools/reuse/acted.py -s barren+steps base OUT.csv             # the starts for fractal-match's `at`
    build/engine/fractal-match.exe barren+steps base 300 600 at GAME:TURN,... S/runs_v6/lean_20k/part*.txt
    py -3.12 -X utf8 tools/reuse/pairs.py 'DIR/p*.txt'

**Off is the base (section 7)**

    py -3.12 -X utf8 tools/reuse/off.py OUT.csv OTHER/fractal-sets.exe 3 $G49; py -3.12 -X utf8 tools/reuse/sum.py -g OUT.csv
    REUSE=barren+steps bash tools/reuse/suite.sh build/engine/fractal-tests.exe DIR 3          # t5d-tests.exe: one process

**The trials (sections 4, 5, 6 and 8)**: `git worktree add build/trials budget-trials`, build it there, and use its own
`tools/reuse/`:

    bash build/trials/tools/reuse/games.sh OUT.csv 300 1 base,barren,barren+after1,barren+by16,flat2500,flat10000 $G52 3
    bash build/trials/tools/reuse/judge.sh OUT.txt 300 1500 base,barren,flat2500 $G52 3; py -3.12 -X utf8 build/trials/tools/reuse/judge.py OUT.txt
    bash build/trials/tools/reuse/genlog/run.sh base base $G52 3
    # 3,000 nodes a turn: every 4th of the 52
    bash build/trials/tools/reuse/games.sh OUT.csv 3000 1 base,barren,barren+after1+by4+grade 29,193,397,420,463,548,632,723,791,835,878,920,949 3

There the settings are `after1`, `after3`, `by4`, `by16`, `by64`, `every8`, `probe8`, `witness`, `moves`, `kinds`, `grade`,
`flat2500` and so on, added to `barren` with a plus sign; `barren+after1+by4+grade` is this branch's `barren+steps`, counter for
counter.

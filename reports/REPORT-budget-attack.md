# The short budget (`barren`, `steps`): an attempt to break it

This is a clone of the builder's branch `budget` (94a56e0). His own report is in his clone, `S/reuse2/budget/REPORT.md`; `S` is
the brief's scratchpad. I wrote none of the code under test and changed none of it. My tools are in `tools/break/`; section 9 says
how to run them. Everything was measured on 1 January 2027 on the shared desktop, at 300 nodes a turn unless a number is given.

How to read the figures: "cycles" are the thread's own processor cycles, the least of the repeats of each search. A ratio is one
set's sum over the other's in the same run. Intervals are 95%, by drawing whole games again. "Median" is the median of the ratios
search by search. "The base twice" is the same set timed two times in the same run: it is the noise. "Hungry" is a side whose
count is up, so that its generators get a short budget. "Dry" is a generator that ran out of budget without one turn.
`barren+steps` is the form he recommends; `barren` is the spec's.

## In short

**Mend it before it goes in. The mend is small.**

- **The saving is real.** I couldn't talk it away; on my games it is larger than on his. 0.65 of the base's cycles over 1,901 new
  games [0.55, 0.76], 0.28 [0.22, 0.38] in the 125 of them where a generator runs out, 0.34 [0.25, 0.47] there on top of
  `node+facts+replies`. It sits in few games. The median search gains nothing (0.998 to 1.000), nor do human positions.
- **Fault 1: it breaks a rule of the spec and doesn't say so.** 5.4 wants a generator's budget "always larger than the position's
  move count". With `barren+steps` 79% of the short budgets are at or under it, and 70% of the dry ones never finish building the
  generator (section 1).
- **Fault 2: a hungry side stays hungry though its positions have turns.** In 40% of the dry short budgets a whole budget finds a
  turn; at 3,000 nodes a turn, in the four hungriest games, 72%. Of 63 long stretches of hunger 5 ended because a generator found
  a turn. He looked for this danger and reports it as not found (sections 2 and 3).
- **No harm to play is shown, and no gain.** The turns it changes are as good as the base's on average (76 turns, 30 better, 26
  worse). At equal time, from starts where it acts, it is -5 Elo [-20, +10]. Its worth is processor time in games at a fixed
  number of nodes, not strength (section 4).
- **No stop became a mate, a stalemate or a proven value**, the root is never cut, repeats agree, and off is the base (section 8).
  But his checker would not notice if a stop did pass for a proof (section 6).
- **The mend:** divide the 20,000 alone and add the position's moves whole. That keeps the rule and takes a good part of the
  hunger away. It costs a part of the saving: 0.39 for 0.29 in the 125 games, 0.41 for 0.33 on top of the other three, and more in
  long searches (section 5).

## 1. The first fault: the budget falls below the position's move count

`docs/SPEC.md`, 5.4: "A generator spends one budget over its life [...] always larger than the position's move count, because
construction alone spends about one node per candidate." The short budget is (20,000 + moves) / k, so the moves are divided too.
That is less than the moves alone when the position has more than

| k | 4 | 8 | 16 | 32 |
| --- | --- | --- | --- | --- |
| moves | 6,667 | 2,857 | 1,333 | 645 |

A thirty-second is reached after four dry generators, and 645 moves are nothing unusual: the short budgets of the spec's 52 games
were given to positions with 1,829 moves in the middle. Counted there, at 300 nodes a turn, by a copy of the search that writes
down each generator (`variant.py watch`):

| | `barren+steps` | `barren` |
| --- | --- | --- |
| generators given a short budget | 4,476 in 88 searches | 3,282 in 61 searches |
| of them at or under the position's move count | **3,556 (79%)** | 1,259 (38%) |
| ran dry | 4,401 (98%) | 3,227 (98%) |
| of the dry, stopped inside their own construction | 3,060 (70%) | 856 (27%) |

The spec of the idea has this fault already (an eighth, 38%). `steps` doubles it. His own script counts it: `build/dbg/genlog.py`,
run on his own logs, ends with "over 1: 770 of 1989" (the base's generators with a count of 2 or more whose moves alone are more
than the eighth) and "1260 of 3282" (`barren`'s own). The report mentions neither that nor the rule. Two comments now say what
isn't so: `include/fractal/search.hpp`, "THE BUDGET RULE" ("so always more than the move count"), and `src/search.cpp`,
`check_options` ("always larger than the position's move count"). The project changes such a rule only by a written proposal, and
the report makes none.

The form that keeps the rule is in his table (section 4 there, "the position's moves not divided"), tried with `barren` alone and
dropped because it was slower. With `steps` he didn't try it. I did: section 5.

## 2. The second fault: a hungry side isn't let out again

The rule is meant to last "until one of them finds a turn or proves there is none". A generator that can't finish its construction
can do neither. So where a side's positions have more moves than the short budget has nodes, its count only grows, until the root's
own generator (whole budget) clears it at the next iteration, or the search ends.

Beside each short budget that ran dry, my copy built a second generator for the same node with the whole budget and asked it for
one turn. (It touches nothing of the search. The searches are his, counter for counter.)

| 52 games, 300 nodes a turn | `barren+steps` | `barren` |
| --- | --- | --- |
| dry short budgets where a whole one finds a turn | **1,777 of 4,401 (40%)** | 888 of 3,227 (28%) |
| the same, in budgets at or under the move count | 1,439 of 3,556 | 333 of 1,256 |
| budgets at or under the move count that ever set the count back | **0 of 3,556** | 3 of 1,259 |
| stretches of four or more dry short budgets of one side | 63 | 55 |
| of them ended by a short budget that found a turn | **5** | 15 |
| of them ended by the root's own generator (the next iteration) | 29 | 20 |
| of them ended by the end of the search | 29 | 20 |

Examples, all with `barren+steps`:

- **Game 804 after 12 turns** (44 boards, 607 to 777 moves). The base has 1 stop in 99 generators. The short budget makes it 77 in
  156. In 76 of them in a row a whole budget finds a turn, after 1,712 nodes in the middle; they were given about 645. The value
  goes from 845 to 603 and another turn is played.
- **Game 890 after 2 turns** (32 boards). 3 stops of 101 become 98 of 202. In 95 of 97 in a row there was a turn. The value goes
  from 714 to 68, and another turn is played.
- **Game 835 after 13 turns** (95 boards). 109 in a row, a turn in 108 of them.

So the positions weren't barren. The short budget made them look so.

**What such a node tells its parent.** I searched each starved quiescence node a second time with whole budgets, same window
(`variant.py whatif`). With `barren+steps` 1,608 of 4,274 (38%) come back with another value, by 484 points in the middle, and 754
(18%) with another answer to the parent's question (below, inside or above the window). With `barren` it is 754 (24%) and 368
(12%) of 3,146. Three in four of those answers (two in three with `barren`) were too low for the side to move, as one would expect
of a side whose captures aren't found.

## 3. Long searches, and the merged tree

**3,000 nodes a turn.** The four recorded games that were hungriest at 300 nodes (804, 835, 844, 890; so not a fair sample, but
the one that shows what can happen), `barren+steps`: 7,520 short budgets in 12 of 83 searches. 7,472 (99%) are under the move
count. 7,509 ran dry, and in **5,402 of them (72%) a whole budget finds a turn**. Half of those turns come within 562 nodes after
the moves are counted, a quarter within 17: the generator was stopped on its own doorstep.

- Game 890 after 5 turns (72 boards, about 3,100 moves): 1,067 in a row, each given about 720 nodes; a turn in 1,051 of them, after
  3,059 nodes in the middle.
- Game 890 after 9 turns: 872 in a row, a turn in 870. Game 844 after 22 turns: 642 in a row, a turn in 641.
- Game 811 of seed 20270203 after 7 turns: 595 main nodes in a row, a turn in all 595, half of them within 62 nodes after the moves.

His report says of 3,000 nodes a turn, "where a side could stay caught ten times as long, the picture is the same". It rests on the
cycles of two forms and their changed turns. Neither shows whether a side is caught. The generators do.

The hunger is made by the rule itself. Game 961 of my first new set after 8 turns, at 3,000 nodes: the base has 8 stops in 624
generators, `barren+steps` has 1,380 in 2,792. The value goes from 100 to -108 and another turn is played.

**On top of `node+facts+replies`** (his merged tree, the 52 games, 300 nodes): there are fewer short budgets, 2,249 in 61 searches,
but 2,061 of them (**92%**) are under the move count, and 769 of the 2,195 dry ones (35%) lost a turn. A quicker construction
doesn't help a budget that is cut before the construction is over.

## 4. What this costs in play: no harm shown, and no gain shown either

**The turns it changes.** I took every turn `barren+steps` changed in my 125 new games with a stop (65 turns), and in the six
hungriest narrow recorded games (11 turns). The position after each side's turn was searched with 3,000 nodes, ten times as
long, no switch, an empty table.

That judge is blind in one place. I asked the rules engine alone (`matedin1.cpp`, no search, no net): is the side that chose the
turn mated at once by the detector's one reply, or by one of the generator's first 1,000? For 37 of the 152 turns it is. The judge
missed 30 of the 37. It searches the replies in the generator's order and doesn't get to the mating one, though 36 of the 37 are the
detector's one reply. (That may be of use elsewhere.) So I put the certain answers in place of the judge's:

| Turns changed by `barren+steps`, 300 nodes a turn | turns | its turn better / worse / equal | win chance, its turn less the base's |
| --- | --- | --- | --- |
| new games, seed 20270202 | 27 | 14 / 7 / 6 | +0.068 [+0.006, +0.166] |
| new games, seed 20270203 | 38 | 11 / 14 / 13 | -0.002 [-0.013, +0.011] |
| six hungriest narrow recorded games | 11 | 5 / 5 / 1 | -0.154 [-0.355, +0.066] |
| all | 76 | 30 / 26 / 20 | +0.001 [-0.059, +0.052] |

- Where one of the two turns is lost or wins for certain and the other isn't, it is 7 for the short budget and 1 against. (The
  test leans its way: a starved node looks at just the reply that the detector gives.)
- Changed turns at 3,000 nodes a turn, judged with 10,000: 18 turns in 11 games, 9 / 6 / 3, +0.017 [0.000, +0.036].
- So on average the turns aren't worse. Single ones are. Game 422 after 12 turns: its turn is worth -2,230 to the judge
  (proven), the base's 32,000, at 3,000 and at 10,000 nodes. Game 422 after 16 turns: -985 against 32,000. Game 808 of seed
  20270202 after 13 turns: its turn is answered by mate at once, the base's isn't.

His judge has the same blind spot and half my nodes. It didn't finish its first iteration in 21 of his 25 turns (15 of 18 for
`barren`). His report doesn't say so.

**Matches.** One start from each game where the two search differently, both colours, `barren+steps` against the base. A pair is
the two games from one start.

| Match | Starts | Won / lost / neither | Uneven pairs | Elo |
| --- | --- | --- | --- | --- |
| 1,000 nodes a turn, new games | 46 | 23 / 22 / 47 | 7 | +3.8 [-23.2, +30.8] |
| 3,000 nodes a turn, new and recorded | 66 | 31 / 33 / 68 | 5 | -5.3 [-19.9, +9.4] |
| **0.3 s a turn** | 67 | 32 / 34 / 68 | 9 | -5.2 [-30.3, +19.9] |
| **1 s a turn** | 67 | 37 / 39 / 58 | 10 | -5.2 [-29.2, +18.8] |
| both clocks together, by game | 134 | 69 / 73 / 126 | 19 | **-5.2 [-20.1, +9.7]** |

At equal nodes it takes 0.19 (1,000) and 0.34 (3,000) of the base's time a turn from these starts, which were chosen because the
rule acts there. So at equal time it searches far more nodes from them. That doesn't show in the results. The interval leaves room
for 10 Elo from such starts. In whole games the rule changes 171 of 36,873 searches (0.5%), so what is left there is far smaller.
What is shown is **processor time saved in games at a fixed number of nodes, such as self-play for training**. A gain in strength
isn't.

## 5. What would mend it

I built three more forms outside the engine's source (`variant.py forms`): the moves left whole (20,000 / k, then all the moves
added), every 16th generator in a row of a hungry side whole, and both. Same steps. The 125 new games with a stop, 300 nodes a
turn, one repeat:

| Form | keeps 5.4 | cycles over the base's | median search | other turns of 2,737 |
| --- | --- | --- | --- | --- |
| `barren+steps` as built | no | 0.289 [0.226, 0.386] | 0.996 | 65 |
| moves left whole | **yes** | **0.389 [0.323, 0.481]** | 0.998 | 49 |
| every 16th whole | no | 0.384 [0.315, 0.478] | 0.999 | 61 |
| both (another batch; as built 0.285 there) | **yes** | **0.434 [0.372, 0.522]** | 1.001 | 47 |

On top of `node+facts+replies`, the same games: as built 0.329 [0.245, 0.463], median 0.995, 38 other turns; **moves left whole
0.410 [0.331, 0.538]**, median 0.998, 31 other turns.

What it does to the hunger, in the spec's 52 games:

| Form | short budgets | at or under the moves | dry ones where a whole budget finds a turn | long stretches ended by a generator that found one |
| --- | --- | --- | --- | --- |
| `barren+steps` as built | 4,476 | 79% | 1,777 (40%) | 5 of 63 |
| moves left whole | 3,729 | 0 | 1,065 (30%) | 18 of 62 |
| every 16th whole | 3,318 | 74% | 895 (28%) | 62 of 97 |
| both | 3,160 | 0 | 725 (24%) | 53 of 87 |

**At 3,000 nodes a turn** the mends cost more. In the 27 games of section 8, over the form as built: moves left whole takes 1.65
[1.22, 2.46] of its cycles (median search 1.002), both 2.04 [1.38, 3.36] (median 1.005), one repeat. That is still about 0.26 and
0.32 of the base's (worked out from two runs). In the four hungriest games the moves left whole bring the short budgets from 7,520
down to 2,788, and the dry ones where a whole budget finds a turn from 5,402 (72%) to 1,244 (46%). Of the long stretches 26 of 32
end because a short budget found a turn; as built it is 4 of 15. With both mends it is 1,997 short budgets, 856 (44%) lost turns,
and 71 of 73 long stretches ended by a generator, mostly the 16th, whole one.

The form with both mends against the base at 1 s a turn, the same 67 starts: 39 / 37 / 58, +5.2 Elo [-11.0, +21.4].

I would take "moves left whole": divide the 20,000 and then add the moves, a few lines in `src/search.cpp`. It keeps the rule of
5.4 and most of the saving. By the shares above it would bring all 1,901 new games to about 0.70 of the base's cycles, where the
form as built brings them to 0.65. (Worked out, not measured: the other games don't change.) It eases the hunger and doesn't end
it. "Both" does more for that, for a little more time.

## 6. His checker: right in what it checks, silent on what matters most

`fractal-barren` finds no fault in my 125 new games either: 2,737 searches, 8,402 (`barren+steps`) and 6,151 (`barren`) generators
with a short budget, all 1,829 and 895 verdicts confirmed. His seventeen broken copies are caught when I run them. Then I made
eleven of my own (`variant.py`, `faults.py`), on his four games, both forms, his three ways:

| Broken copy | caught? |
| --- | --- |
| the counts dropped at each iteration; the root cut from the second iteration on; the count written after the detector's turn was searched; a stop taken for the end of the generator; a stopped detector taken for mate | yes |
| **a starved node's stop not noted, so that its one searched turn passes for all of them** | **no** |
| the detector cut to an eighth for a hungry side, below the root | **no** |
| the root's detector cut as well | **no** |
| the root's generator cut when the window is searched again | **no** |
| a stop by the number of positions held not counted | **no** |
| one count shared by all `Search` objects | **no** |

The first of the missed ones is the clause that keeps a stop from becoming a proof (5.4: "A generator stopped by its budget proves
nothing"). It isn't idle: broken so, 10 of 115 searches in seven games come out otherwise. It gets past his checker on his large
sample too (7:997:10, all six ways). The detector's budget is never looked at (`fractal_barren.cpp`, `watched_detector`), though
section 1 of his report says "every detector call" keeps its whole budget. (It does; I read the code.) The next four in the table
changed nothing in those seven games, and a shared count shows only when two searches run at once. So those are gaps and no more.

**The project's own suite.** I ran it with a build that ends the program at the first short budget: 9 of 536 tests ever meet one,
and two of those fail on the base anyway. So "the same 25 fail" says little about this rule. No test in `tests/` holds it.

## 7. Sentences in his report that don't hold, or say too little

1. *"With a very short budget a side can stay "dry" because its generators can no longer find the turn that would clear the count
   [...] At 3,000 nodes a turn, where a side could stay caught ten times as long, the picture is the same [...] So it isn't in."*
   Wrong. The danger is there at 300 nodes (40% of the dry ones lost a turn) and it is larger at 3,000 (72% in the four hungriest
   games). He compared cycles and changed turns, which don't show it.
2. *"So they get less, until one of them finds a turn or proves there is none."* A budget at or under the move count found a turn
   or an end in 0 of 3,556 cases (`barren+steps`).
3. *"What gets lost: 135 of the 1,989 generators with a count of 2 or more found a turn with the whole budget [...] The other 100
   are the pruning."* That counts generators of the base's search. With the rule on it is 888 (`barren`) and 1,777
   (`barren+steps`) in the same games, because the rule makes hungry generators of its own.
4. The report doesn't say that the short budget is under the position's move count, which the spec forbids, though his own script
   counts it (section 1).
5. *"Undecided roots: 0 in every row."* True, but in the timings and in the checker it can't be otherwise. Every position there is
   one where the game went on, so the same root generator had found a turn, and both programs leave out the last position of a game
   (`fractal_sets.cpp` line 193, `fractal_barren.cpp` line 284). Only his matches could have shown one. I searched the last
   positions of the 1,000 recorded games and of my 2,000 new ones. Two are undecided (games 804 and 908 of seed 20270202), in the
   base as well.
6. The judge's depth: section 4 here.
7. The samples hold twins: his 52 games are 49 different ones (536 is 632; 473, 585 and 601 are one game), his 29 are 28, his 500
   are 494. That is why his intervals are a little too narrow. Without twins: 0.479 [0.400, 0.581] and 0.358 [0.289, 0.453] in the 52.

`steps` alone does nothing and says nothing: it is read only where `barren` is on. A timing of `steps` would be a timing of the
base. A line in the parser would do.

`tools/copy_check.py` (AGENTS.md asks for it) has one more match than on the base: `tools/bench/fractal_barren.cpp:199`, the little
function that splits a list at its commas, taken over from `fractal_sets.cpp`. It is a common idiom and not a copy, but the rule
is to write it another way.

## 8. What I tried and what held

**The speed is real, and larger than he says.** Cycles over the base's, 300 nodes a turn, 95% by games:

| Sample | Games, searches, repeats | `barren` | `barren+steps` | the base twice |
| --- | --- | --- | --- | --- |
| recorded, 13:993:20 | 50, 1,527, 3 | 0.667 [0.483, 0.999], median 0.999 | 0.597 [0.397, 0.999], median 1.001 | 1.002 [0.997, 1.010] |
| the same without the spec's 52 | 42, 1,327, 3 | 1.007 [0.999, 1.014] | 1.014 [1.002, 1.023] | 1.009 [0.995, 1.021] |
| all games of two new seeds | 1,901, 36,873, 1 to 3 | 0.687 [0.594, 0.788], median 1.000 | **0.650 [0.550, 0.755]**, median 1.000 | 1.004 [0.999, 1.010] |
| those of them with a stop | 125, 2,737, 1 to 3 | 0.357 [0.286, 0.467], median 0.997 | **0.281 [0.215, 0.382]**, median 0.998 | 1.009 [0.998, 1.020] |
| the same, on top of `node+facts+replies` | 125, 2,737, 1 | 0.401 [0.305, 0.552], median 0.997 | **0.335 [0.248, 0.474]**, median 0.998 | 1.011 [1.003, 1.019] |
| twelve wide games (rule below) | 12, 604, 3 | 0.770 [0.572, 1.001], median 0.996 | 0.738 [0.506, 1.015], median 1.000 | 0.998 [0.981, 1.008] |
| human, under 50 boards (37:11) | 432 positions, 3 | 0.993 [0.976, 1.010], median 0.996 | 0.989 [0.969, 1.009], median 1.000 | 0.997 [0.977, 1.018] |
| human, 50 to 99 (5:3) | 381, 3 | 0.985 [0.959, 1.009], median 1.000 | 1.002 [0.974, 1.028], median 1.000 | 0.981 [0.956, 1.005] |
| human, 100 to 199 (2:1) | 67, 3 | 0.952 [0.919, 0.997], median 0.998 | 0.960 [0.922, 1.022], median 0.996 | 0.965 [0.910, 1.028] |
| 3,000 nodes, new games where it acts below 120 boards | 27, 474, 1 | 0.243 [0.111, 0.563], median 0.990 | 0.159 [0.070, 0.407], median 0.990 | |
| 3,000 nodes, human, 50 to 199 (9:4) | 227, 1 | | 1.004 [0.972, 1.036], median 0.997 | |

- 8 of the 50 games of 13:993:20 are among the spec's 52, which he timed as well. The human positions from 100 boards up are half of
  his own (there are only 134). The rest he hadn't used.
- The new games were made by the base (seeds 20270202 and 20270203, 1,000 each; twins left out). The 125 were found by the base's
  stops, before any switch was timed. The row of all 1,901 is put together: the 1,776 games without a stop were timed once, for the
  base, and count the same for every set, because nothing differs in a game without a stop. Two more games have stops and end
  undecided (804 and 908 of the first seed). With them it is 0.616 [0.426, 0.793] for `barren+steps`.
- The 27 games at 3,000 nodes are those of the 36 that I could time in half an hour; the nine left out are mostly dear ones.
- The wide games: the first twelve from number 100 on of seed 20270203 that reach 150 boards, twins left out. Game 118 carries the
  whole gain; without it 0.986 and 0.999.
- A few games carry it everywhere: without the five best, 0.80 and 0.77 over all 1,901. In 13:993:20 it is three games, 193, 373
  and 973, all from the spec's 52. The median search gains nothing, and human positions gain nothing.
- `steps` over `barren`: 0.788 [0.736, 0.842] in the 125, 0.834 [0.781, 0.885] on top of the others.
- It can cost: game 37 of seed 20270203 takes 1.21 of the base's cycles with `barren+steps`, game 78 of seed 20270202 1.31 with
  `barren`.

**No stop became a proof.** I read every path from a short budget to a value, a bound, the table and the root, and looked for it
in 7,000 searches (`provens.py`). No proven claim contradicts the base's, at 300 or 3,000 nodes or on the merged tree. Mates
and stalemates in the last positions of 3,000 games: the same number each way (588 and 76; 615 and 67; 607 and 67).

**The root is spared**, in each iteration and each repeated window, and so is its detector.

**A false alarm of mine.** At 3,000 nodes both forms call game 811 of seed 20270203 after 7 turns lost (-32,000, unproven), where
the base says 1,158, and a judge with 10,000 nodes said 1,997. I took that for a wrong value made by the hunger: a whole budget
finds a turn at every one of the 595 starved nodes. Then I asked the rules engine: each of the first 600 turns there is answered by
mate at once (`replies.cpp`). The short budget is right and the base and the judge are wrong. The same holds in game 56 after 19.

**The undecided game.** One match game at 1 s ended with "no legal turn found" for the side with `barren+steps` (start 973:15, 232
boards), and one for the mended form (118:10, 383 boards). I played both again and put the last position to the base
(`openend.cpp`): it finds no turn there either, nor does the detector with ten million nodes. Not the rule's doing.

**Determinism.** No `NONDET` in any timing, with up to four sets' `Search` objects used in turn in one process. With three threads
(804:12, 835:13, 844:13, 890:2; 24 searches) there was no illegal turn and no failed helper.

**Off is the base.** `REUSE` unset: 200 self-play games he didn't use (300 to 499) give the recorded lines, 200 of 200. 29 games
(11:991:35), 773 searches, 3 repeats, the two programs side by side: 0.994 [0.990, 1.004], median 1.002, no counter differs.

**The suites.** The same 25 tests of `fractal-tests` fail with either form as on the base, with the same text. `check_provenance.py`
and `check_docs.py` print what they print on the base. No test, pin or inventory was edited.

## 9. How to run it again

From this clone, after `cmake --build build/engine -j 6`, with `/c/msys64/ucrt64/bin` on the path. Results go to `build/out/` (not
committed). `T` is `py -3.12 -X utf8`; `RUN` is `T tools/break/run.py`; `NEW2` and `NEW3` are folders of new games.

**The new games, and which of them have a stop**

    REUSE= bash tools/reuse/selfplay.sh NEW2 0 999 3 --seed 20270202        # and NEW3 with --seed 20270203
    RUN scan2.csv 3 300 1 0:999:1 =engine=base -- "NEW2/part*.txt"          # a game counts if its `stops` column is not 0 anywhere
    T tools/break/twins.py -l scan2.csv                                     # the later twins, to leave out

The lists used: `g2` = 21,34,39,51,78,106,117,151,162,180,182,195,198,275,280,298,325,374,385,405,408,450,451,454,468,496,508,516,517,519,532,534,561,593,596,597,608,628,645,649,651,661,683,693,755,801,808,849,854,855,870,873,874,891,924,934,937,940,943,961,965,975,979,987.
`g3` = 23,24,32,37,49,56,101,118,176,213,275,284,289,309,330,341,385,389,408,417,421,439,440,478,487,511,533,549,555,560,563,609,619,644,677,726,732,734,744,757,789,792,811,815,825,829,847,853,855,862,873,880,899,901,912,941,945,961,968,976,995.

**Timings (section 8)**

    RUN n2.csv 3 300 3 G2 =engine=base,barren,barren+steps,base+ -- "NEW2/part*.txt"     # G3 the same with one repeat
    RUN b13.csv 3 300 3 13:993:20 =engine=base,barren,barren+steps,base+
    RUN h1.csv 1 300 3 human:37:11:0:50 =engine=base,barren,barren+steps,base+           # 5:3:50:100, 2:1:100:200
    T tools/break/stats.py --base base n2.csv                                            # --drop G,G: without these games
    T tools/break/fill.py scan2.csv n2.csv base,barren,barren+steps,base+ > all2.csv     # adds the games without a stop
    RUN l2.csv 1 3000 1 39,117,151,408,597,683,693,808,891,961,987 =engine=base,barren,barren+steps -- "NEW2/part*.txt"
    RUN l3.csv 1 3000 1 23,56,118,385,408,439,549,563,619,677,726,811,829,912,941,968 =engine=base,barren,barren+steps -- "NEW3/part*.txt"
    RUN mg2.csv 2 300 1 G2 =merged=X,X+barren,X+barren+steps,X+ -- "NEW2/part*.txt"      # X = node+facts+replies

`merged` is his merged program, copied to `build/break/merged-fractal-sets.exe`.

**The generators (sections 1 to 3)**

    T tools/break/variant.py watch fractal-sets                             # TREE=../budget/build/merged in front: the merged tree
    (cd S/p1c; BREAKLOG=w.log SHADOW=1 CLONE/build/break/watch-fractal-sets.exe games 300 1 barren+steps G52 S/runs_v6/lean_20k/part*.txt > w.csv)
    T tools/break/watched.py w.log w.csv; T tools/break/caught.py w.log w.csv; T tools/break/spare.py w.log
    T tools/break/variant.py whatif fractal-sets                            # the same way without SHADOW, then whatif.py

**Turns and matches (section 4)**

    T tools/break/tool.py longer;   T tools/break/judge.py j2.csv 2 300 3000 barren+steps base GAMES "NEW2/part*.txt"; T tools/break/judged.py j2.csv
    T tools/break/tool.py matedin1; (cd S/p1c; CLONE/build/break/matedin1.exe 300 1000 barren+steps base GAMES NEW2/part*.txt)
    T tools/break/pick.py barren+steps base 400 n2.csv                      # one start a game
    T tools/break/starts.py m.txt 2 engine barren+steps base t1 3000 GAME:TURN,... "NEW2/part*.txt"; T tools/reuse/pairs.py m.txt

**The mended forms (section 5)**

    T tools/break/variant.py forms fractal-sets,fractal-match
    RUN f2.csv 2 300 1 G2 =forms=base,barren+steps,barren+steps+carry1,barren+steps+checkrep,barren+steps+carry1+checkrep -- "NEW2/part*.txt"

There `carry1` is "moves left whole" and `checkrep` "every 16th whole": names this branch reads but doesn't use. On the merged tree
(where `checkrep` is in use): `TREE=../budget/build/merged T tools/break/variant.py wholemoves fractal-sets`, then
`=merged-wholemoves=X,X+barren+steps,X+barren+steps+carry1`. `variant.py watchforms` watches the mended forms' generators.

**The checker, the suite, the rest (sections 6 and 8)**

    T tools/break/faults.py 3; T tools/break/faults.py 3 7:997:10 skip-not-noted only
    T tools/break/variant.py trap fractal-tests                             # ends with status 77 at the first short budget
    T tools/break/tool.py last;     (cd S/p1c; CLONE/build/break/last.exe base,barren,barren+steps S/runs_v6/lean_20k/part*.txt)
    T tools/break/tool.py replies;  (cd S/p1c; CLONE/build/break/replies.exe 811:7 600 NEW3/part*.txt)
    T tools/break/tool.py openend;  (cd S/p1c; CLONE/build/break/openend.exe barren+steps base 1000 8 973:15 S/runs_v6/lean_20k/part*.txt)
    T tools/break/tool.py threads;  (cd S/p1c; CLONE/build/break/threads.exe 300 3 base,barren+steps 3 804:12,890:2,844:13,835:13 S/runs_v6/lean_20k/part*.txt)
    T tools/break/provens.py n2.csv n3.csv; T tools/break/lostroots.py l2.csv l3.csv
    T tools/reuse/off.py off.csv ../base/build/engine/fractal-sets.exe 3 11:991:35

## 10. What would make this wrong

- The counts in sections 1 to 3 come from changed copies of `src/search.cpp`. Every counter of their searches equals the shipped
  program's. If a second generator could disturb the search, the turns "lost" would be off; I found no sign of it.
- "A whole budget finds a turn" is asked node by node, in the search that the short budgets have already bent. It isn't the number
  of turns a search without the rule would have found.
- The 3,000-node generators of section 3 are from the four hungriest games. They show how bad it gets, not how often.
- The judge shares the engine's mistakes, and section 4 shows how large they are on wide boards. The rules engine's answers are
  certain where it finds a mate and say nothing where it doesn't.
- The matches start where the rule acts, one start a game. Their Elo is Elo from those starts. 67 starts can't see 10 Elo.
- The mended forms were tried on games with a stop alone, and with one repeat. I didn't look for a better one.
- Rows marked with one repeat carry more noise; the base timed twice beside them shows how much.
- The machine's load. The same searches took up to 1.6 times the cycles in the last hour's runs. Ratios within a run held (0.446 for
  0.449, 0.329 for 0.335 in the merged tree), so I compare only within a run, except where it says "worked out".
- `carry` was not tried with this rule by me either.

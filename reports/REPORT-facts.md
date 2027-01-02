# `facts`: what an evaluation can take over from the ones before it

Branch `facts`, on the common base `ccfb453`. The switches are `royal`, `own`, `lines` and `ask`; `facts` is all four. `S` is the
brief's scratchpad.

This is the second state of the work. After the first one (`7731ea2`) someone else tried to break it; their report is
`S/reuse2/facts-break/REPORT.md`. They found a wrong answer, a crash and holes in the tests. This report says what was done about
each, and all of it was checked again on the engine's code of `0dd5881`. The commits after that change only tools and this report.
Tables marked "before the mends" were timed on `7731ea2`.

A HEAD is a timeline's latest board. A RELATION is one piece attacking or defending another; an evaluation needs all of them
from every head. Ratios are processor cycles, the second named set being 1; brackets hold the 95% interval (games resampled);
the last figure is the median position's own ratio.

## In short

All four together take about 9 to 25% off a search, and no answer changes.

`lines` is the part that carries what the parallel lines gave from one evaluation to the next. On top of the other
three it takes 4 and 6% off human positions of 50 to 99 and of 100 to 199 boards, 8% off self-play and 14% off wide games. Below 50
boards it gives nothing. The other three carry almost nothing and are small changes; they give most of the gain in human positions.

| | Self-play, 49 games | 13 wide games | Human, under 50 boards | 50 to 99 | 100 to 199 |
| --- | --- | --- | --- | --- | --- |
| all four | 0.803 [0.750, 0.857], 0.959 | 0.751 [0.676, 0.799], 0.776 | 0.913 [0.894, 0.931], 0.957 | 0.859 [0.841, 0.877], 0.913 | 0.833 [0.770, 0.895], 0.879 |
| `royal`, `own` and `ask` | 0.868 [0.822, 0.929], 0.963 | 0.873 [0.835, 0.904], 0.898 | 0.916 [0.900, 0.930], 0.949 | 0.895 [0.881, 0.908], 0.920 | 0.890 [0.857, 0.925], 0.915 |
| `lines` on top of these | 0.925 [0.849, 0.963], 0.991 | 0.860 [0.791, 0.899], 0.857 | 0.997 [0.991, 1.003], 1.008 | 0.960 [0.949, 0.972], 0.990 | 0.936 [0.897, 0.973], 0.955 |
| the base again | 1.006 [0.993, 1.015], 0.986 | 1.012 [0.999, 1.022], 0.993 | 0.987 [0.982, 0.992], 0.988 | 0.993 [0.988, 0.999], 0.989 | 1.009 [0.991, 1.045], 0.993 |

The gain is not even. One self-play game of the 49 has a third of all the work there; without it all four read 0.814. The median game of
the 49 reads 0.872. Six games are slower, by up to 4%.

With every switch off it is the base: the same games line for line, and as fast (0.999 [0.991, 1.008]).

The mends took nothing from the gain that I could measure: the new code takes 1.001 [0.990, 1.011] of the cycles of the code before
them, all four switches on, on all these games and positions.

I would take all four. If the code has to stay small, leave `lines` out: it is the largest piece (485 lines, a fifth of them
comments).

## What the second pass found, and what was done

I reproduced each of the six before changing anything. All six are real. Five are mended. The other (5) is what the spec asks for,
so it stays, and the header now says it.

| | Found | Done | How it is held now |
| --- | --- | --- | --- |
| 1 | **A wrong answer.** `lines` knew one colour's pieces by a 64-bit number and never compared them. On positions built for it, 174 of 200 had a wrong evaluation, 71 searches were not the base's, and 10 gave another value or turn | Nothing in `lines` is trusted to a hash any more (next section) | `facts_twins.cpp`: two boards that a hash takes for one another, in evaluations and in searches. 0 of 1,800 evaluations wrong, 0 of 400 searches not the base's. The code before the mends fails it |
| 2 | **A crash after memory has run out once.** Of two tables that grow together, the first could grow and the second fail | The one that is asked about grows last | `facts_alloc.cpp`: each of the 169 allocations of ten evaluations fails in turn, and the next evaluations must be right. 0 left the evaluator broken; before, 3 of 119 did |
| 3 | **Holes in the tests.** Five faults that give wrong evaluations passed every run | Their hunt program is in the tree, with three modes more: `kinds`, `numbers`, and a real check of the list's `order` | `facts_faults.py` puts 114 faults into a copy, one at a time. The tests notice all but four, and those four change no answer |
| 4 | **The checking mode raised a false alarm** under rules the fast scan does not cover. Under the usual rules its comparison of the lists could not fail | It now compares the list with that of the older routine `relation_facts`, under every ruleset | `order`, and every checked evaluation of the other tests |
| 5 | **Another list under `ask`.** `evaluate(s)` and then `last_facts()` gives `relation_facts`' list there: another order, and the defences of past boards too | Left. That is what the base's header promises, and what part 4 of the spec asks. Three tests that fail on the base pass because of it. The search never asks in this way | `order` holds it to that. The header says when the two differ |
| 6 | **A comment claimed too much**: when a wrong part could come up | Written anew. It can't come up now | |

### How `lines` tells boards apart now

The second pass also handed over a patch for the first defect. It compares the pieces. I built the same thing first (`6521bfe`), and
it was not enough. What stood at the places a part had read was still known by the boards' own hashes. They left that to the owner,
with a guess of 2^32 boards of work for a false match. It takes far less. A board's hash is the XOR of one key for each piece
on its square. So two boards with one hash come out of a small elimination: two pieces to choose from on each of 33 squares are
enough, and it takes no time. With such a pair that form still gave a wrong evaluation in 40 of 180 cases, and held one in 13 of
40 searches.

So now a board gets a NUMBER, and so does each colour's set of pieces on it. A number is given once.

- A head's number goes with its entry in the evaluator's cache of boards. That cache already compares all of a board before it says
  that it knows it, so the number is as good as the board.
- A record built from its parent's takes over the number of the colour whose pieces have not changed. That is compared too, kind by
  kind.
- An older board's number comes from the last position with the same side to move. Most of its boards are the same objects. The
  timelines of that position are held until then, so nothing else can have their address.
- A part keeps the number of what stood at each place it read, up to 23 places. A part that read more is not used again. That is
  one in 200 at most (table below).

When the numbers run out, after a thousand million, all are taken back and everything kept is dropped. Two more builds of the tests
have only a thousand and a hundred to give, so that this happens all the time.

| More than 23 places read | Human <50 | 50-99 | 100-199 | Self-play, 3 games | Wide, 2 games |
| --- | --- | --- | --- | --- | --- |
| of the parts scanned | 0 | 0.01% | 0.16% | 0.22% | 0.01% |
| of the parts found | 0 | 0.02% | 0.47% | 0.14% | 0.26% |

(Counted once with a build made for it, before the limit was set.)

What the mends cost, all four switches on: the code before them (`7731ea2`) and the final code, each built in four placements, the eight
programs in turn in one batch. The brackets take the placement as the source of chance.

| Positions | The final code over the code before the mends | Each of the four |
| --- | --- | --- |
| Human, under 50 boards (165) | 1.004 [0.986, 1.023] | 1.004, 1.003, 0.991, 1.020 |
| Human, 50 to 99 (113) | 1.000 [0.989, 1.011] | 1.007, 0.991, 1.001, 1.001 |
| Human, 100 to 199 (134) | 0.995 [0.972, 1.018] | 0.975, 1.002, 0.994, 1.008 |
| Self-play, the 49 games (1,703) | 1.005 [0.974, 1.038] | 1.022, 1.018, 0.978, 1.003 |
| Wide, the 13 games (307) | 0.998 [0.987, 1.010] | 0.992, 1.007, 0.993, 1.002 |
| all five, each counted once | 1.001 [0.990, 1.011] | 1.000, 1.004, 0.992, 1.007 |

All four together read 0.776 in self-play before the mends and 0.803 now, in two batches of the full list. The mends don't explain that.
`royal+own+ask`, which they did not touch, moved in the same way, from 0.850 to 0.868. So it is one batch against another.

At first the numbers stood in the entries of the cache. That made every entry 24 bytes longer, with the switches off too, and with
every switch off it read 1.009 [1.003, 1.015] of the base (four placements). Now they stand beside the cache, and an entry is the base's
to the byte. With every switch off that reads 0.999 (below).

### The base has the same weakness in its search table

That is not of this branch, and I left it alone. But the owner should know. The search's table tells positions apart by their key
alone. The key is made of the same board hashes. So whoever can hand the engine a position can make two positions share an
entry. With the pair of boards above, in 40 searches with every switch off, 349 of 531 hits took the other position's entry. Three
of the 40 searches gave another value or turn than without a table. Chance will not do this. It is a matter of whether positions
may come from someone who wishes the engine ill.

```
build/engine/fractal-factstwins table 40 1 1000
```

## What was built

- **`royal`** (carries nothing). The search often asks for every capture of a royal piece. The old code tries every piece of
  every board. Now the squares such a capture can start from are found outwards from the enemy royals, and only the pieces
  there are asked, by the same old function. So the list has the same captures in the same order.
  (`engine/src/check.cpp`: `SetScan::capturers`, `scan_capturers`. The old scan stays as the reference, and still serves rules
  the set scan can't read.)
- **`ask`** (carries nothing). An evaluation no longer writes a list of the relations for the search. One kind of node reads that
  list; it now asks for it, with `Evaluator::facts_of(s)`. That call is handed the position again. So nothing is ever read of
  a position that may be gone. A caller of `evaluate(s)` that says nothing still gets a list, from the older routine. I looked at
  every reader of the list: in the search there is this one.
- **`own`** (carries two bits). The base already keeps, with a board's cached record, the sum of the relations inside that board.
  Now the record also says which colours' royals are attacked there. Where the record serves, the board isn't walked at all.
  Needs `ask`.
- **`lines`** (this carries what the parallel lines gave). Needs `ask`. Take one colour's pieces on a head and one side: down the
  timelines, along the head's own, or up. What their lines find there is a PART. A part is kept as the sum of its weights, with
  what stood at every place the lines read. That includes the place where a line stopped, even if no board is there. The next
  evaluation looks the part up by its pieces, their place and the side. If the places hold what they held, the part is used
  again; if not, this one side is read again. From six timelines on, what leaves a head in all is kept too, for heads that have no
  changed timeline in sight. (`src/keptlines.hpp`, `src/relscan.hpp`.)
  - It serves positions of 4 to 512 timelines. With fewer, looking up costs as much as reading.
  - There are no lists of relations in a part, and no large arrays: 128 bytes and one sum of 512 bytes each, 1,024 parts. In all
    about 0.7 MB an evaluator, 12 bytes for each board its cache can hold, 1.2 KB a timeline and 8 bytes for each board in it.
  - It holds the timelines of the last position with each side to move, no more. They are let go, and everything is dropped, when
    `Search::run()` returns, however it ends, and at `Evaluator::clear()`.
  - It differs from the spec in one way: a part is found by its pieces, not by the timeline object. The reason is under "Tried and
    not kept".
- **The checking mode**: `Evaluator::set_checking(true)` holds each evaluation against a fresh evaluator's with every switch off
  (all sums, all fields) and the list of relations against `relation_facts`. It is off by default and is then one branch an
  evaluation.
- **`reread`** is a switch for timing only: `lines` with everything read again each time. It shows what the bookkeeping costs.

## What it is worth

All sets were timed in turn on each search, 300 nodes a search, bootstrap net. Every set was timed twice in a row and the second
time counts, so that none is judged by the caches another set left. Every search had the same node count under every set, and no
run differed from its repeat.

### Human positions

| Boards | Positions | `royal+own+ask` | all four | `lines` on top of the others | `lines`, everything read again |
| --- | --- | --- | --- | --- | --- |
| <50 | 341 (340 games) | 0.916 [0.900, 0.930], 0.949 | 0.913 [0.894, 0.931], 0.957 | 0.997 [0.991, 1.003], 1.008 | 1.038 [1.033, 1.043], 1.032 |
| 50-99 | 273 (125 games) | 0.895 [0.881, 0.908], 0.920 | 0.859 [0.841, 0.877], 0.913 | 0.960 [0.949, 0.972], 0.990 | 1.052 [1.047, 1.057], 1.052 |
| 100-199 | 134 (10 games) | 0.890 [0.857, 0.925], 0.915 | 0.833 [0.770, 0.895], 0.879 | 0.936 [0.897, 0.973], 0.955 | 1.070 [1.038, 1.089], 1.076 |

### Self-play, 49 games

| Boards | Positions | `royal+own+ask` | all four | `lines` on top of the others | `lines`, everything read again |
| --- | --- | --- | --- | --- | --- |
| all | 1703 (49 games) | 0.868 [0.822, 0.929], 0.963 | 0.803 [0.750, 0.857], 0.959 | 0.925 [0.849, 0.963], 0.991 | 1.023 [1.012, 1.046], 1.035 |
| <50 | 587 (48 games) | 0.627 [0.503, 0.924], 0.947 | 0.618 [0.518, 0.871], 0.942 | 0.985 [0.918, 1.027], 0.995 | 1.029 [1.022, 1.039], 1.032 |
| 50-99 | 297 (28 games) | 0.779 [0.676, 0.927], 0.940 | 0.694 [0.632, 0.804], 0.928 | 0.891 [0.810, 0.943], 0.979 | 1.034 [1.018, 1.051], 1.047 |
| 100-199 | 447 (25 games) | 0.915 [0.883, 0.947], 0.964 | 0.853 [0.751, 0.920], 0.969 | 0.932 [0.843, 0.982], 0.994 | 1.044 [1.024, 1.063], 1.039 |
| 200+ | 372 (21 games) | 0.927 [0.867, 0.953], 0.986 | 0.851 [0.700, 0.905], 0.986 | 0.918 [0.812, 0.951], 0.989 | 1.012 [0.993, 1.053], 1.026 |

### Wide games, 13 of them

| Boards | Positions | `royal+own+ask` | all four | `lines` on top of the others | `lines`, everything read again |
| --- | --- | --- | --- | --- | --- |
| all | 307 (13 games) | 0.873 [0.835, 0.904], 0.898 | 0.751 [0.676, 0.799], 0.776 | 0.860 [0.791, 0.899], 0.857 | 1.033 [1.021, 1.050], 1.041 |
| <50 | 136 (13 games) | 0.896 [0.870, 0.917], 0.915 | 0.795 [0.754, 0.839], 0.867 | 0.888 [0.843, 0.922], 0.974 | 1.034 [1.020, 1.045], 1.036 |
| 50-99 | 57 (13 games) | 0.803 [0.669, 0.943], 0.899 | 0.675 [0.584, 0.774], 0.765 | 0.840 [0.785, 0.889], 0.837 | 1.043 [1.017, 1.070], 1.040 |
| 100-199 | 54 (13 games) | 0.857 [0.825, 0.893], 0.868 | 0.705 [0.658, 0.739], 0.654 | 0.823 [0.757, 0.867], 0.715 | 1.030 [1.015, 1.044], 1.037 |
| 200+ | 60 (13 games) | 0.886 [0.807, 0.929], 0.886 | 0.773 [0.661, 0.834], 0.653 | 0.872 [0.765, 0.914], 0.717 | 1.033 [1.017, 1.056], 1.061 |

How to get them again (from the root of the clone; about 17 minutes on a busy machine):

```
SETS=base,base+,royal+own+ask,royal+own+ask+,facts,facts+,facts+reread,facts+reread+
bash tools/reuse/human.sh OUT.csv 300 7 $SETS 47:1 0:50 1        # 7:1 50:100 and 1:0 100:200 for the other widths
bash tools/reuse/games.sh OUT.csv 300 3 $SETS 17,37,77,...,997 3     # every 20th game from 17, without 57
bash tools/reuse/games.sh OUT.csv 300 3 $SETS 34,116,192,274,434,531,624,738,818,858,897,935,971 3
py -3.12 -X utf8 tools/reuse/sum.py -p facts+:base+ -p facts+:royal+own+ask+ OUT.csv
```

The switches one by one. This is from the batch before the mends; `royal`, `own` and `ask` have not changed since.

| | Self-play, 49 games | 13 wide games | Human, under 50 | 50 to 99 | 100 to 199 |
| --- | --- | --- | --- | --- | --- |
| `royal` | 0.879 [0.829, 0.951], 0.989 | 0.921 [0.890, 0.963], 0.989 | 0.951 [0.932, 0.968], 0.984 | 0.940 [0.925, 0.953], 0.964 | 0.957 [0.936, 0.973], 0.977 |
| `own+ask` | 0.947 [0.928, 0.957], 0.965 | 0.939 [0.910, 0.959], 0.897 | 0.948 [0.941, 0.954], 0.954 | 0.947 [0.939, 0.957], 0.957 | 0.924 [0.898, 0.951], 0.929 |
| `royal+own+ask` | 0.850 [0.802, 0.910], 0.952 | 0.869 [0.836, 0.896], 0.870 | 0.895 [0.879, 0.913], 0.930 | 0.881 [0.865, 0.895], 0.911 | 0.883 [0.855, 0.917], 0.899 |
| all four | 0.776 [0.726, 0.839], 0.947 | 0.754 [0.680, 0.803], 0.746 | 0.894 [0.873, 0.913], 0.945 | 0.851 [0.835, 0.868], 0.899 | 0.824 [0.776, 0.879], 0.847 |
| `lines` on top of the others | 0.914 [0.845, 0.944], 0.986 | 0.867 [0.792, 0.912], 0.852 | 0.998 [0.991, 1.005], 1.009 | 0.966 [0.956, 0.977], 0.986 | 0.934 [0.904, 0.964], 0.947 |

What the tables say:

- **Carrying against a better scan.** `royal` and `ask` carry nothing, and `own` carries two bits with a record the base keeps
  anyway. These three save 8 to 11% in human positions and 13% in self-play and wide games. `lines` is the carrying. It adds nothing, 4%
  and 6% in the three human widths, 8% in self-play and 14% in wide games.
- **Small positions gain nothing from `lines`.** Below 50 boards it makes the median human position 1% dearer.
- **It goes by timelines more than by boards.** An evaluation of a position with 8 to 11 timelines takes about half its time,
  one with 40 or more about a quarter (table below). With fewer than four, `lines` does nothing.
- **The bookkeeping costs something.** With everything read again each time, `lines` makes a search 4, 5 and 7% dearer in the
  human widths, 2% in self-play and 3% in wide games. It pays because most parts are found: 59, 75 and 84% of them in the human
  widths, up to 94% in the wide games (counted before the mends).
- **One game weighs much.** Game 757 has a third of the cycles of the 49 games and 37% of the saving. Without it all four read
  0.814 and `lines` 0.894. The median game reads 0.872 and 0.970. Six games are slower with all four. Five of them never pass 16 boards,
  and there chance is as large as that. The sixth, 397, has 4.5% of all the cycles and is 2% slower.
- **Against the first round.** Its prototype read 0.80 alone on 50 games, and 0.957, 0.916 and 0.905 in the human widths.
- **From one turn of the game to the next** nothing is carried. Keeping the parts when a run ends would save 1 to 5% of the
  reading again (10 self-play games, 300 nodes), which is under half a percent of the time.

The base timed against itself, once more after the first time, read 0.987, 0.993 and 1.009 in the human widths, 1.006 [0.993, 1.015]
in self-play and 1.012 [0.999, 1.022] in wide games. That is the noise.

### Samples the builder had not used

The second pass timed the code before the mends on games and positions of its own choice (its section 6). All four together read
0.792 and 0.784 (two batches) on 50 other self-play games, 0.872 and 0.826 on 16 other wide games, 0.917 [0.904, 0.931] in human
positions under 50 boards and 0.820 [0.778, 0.863] from 50 to 99. So the gain is not made of the samples it was built on; in wide games
it is less there. With longer searches it does not fade: at 3,000 nodes 0.863 under 50 boards and 0.809 from 50 to 99. On top of the
group `node` the four read 0.749 in self-play, 0.792 in wide games, 0.896 and 0.776 in the two human widths.

### The same figures in four placements of the code (before the mends)

Where the compiler happens to put the code moves a build by 1 or 2%, which is as much as `lines` saves in some human positions. So
this branch was built four times with other placements (flags below). Each build was timed for itself, on smaller samples: 5
repeats in human positions, 3 in the games.

| Positions | `lines` on top: four placements together | each of the four | All four parts: four placements together | each of the four |
| --- | --- | --- | --- | --- |
| Human, under 50 boards (165) | 1.002 [0.991, 1.013], 1.010 | 1.005, 1.000, 1.012, 0.990 | 0.911 [0.889, 0.934], 0.953 | 0.922, 0.908, 0.916, 0.898 |
| Human, 50 to 99 (113) | 0.967 [0.955, 0.979], 0.986 | 0.966, 0.973, 0.969, 0.961 | 0.867 [0.849, 0.887], 0.905 | 0.867, 0.865, 0.865, 0.871 |
| Human, 100 to 199 (134) | 0.948 [0.910, 0.984], 0.960 | 0.938, 0.947, 0.941, 0.970 | 0.843 [0.793, 0.900], 0.863 | 0.838, 0.851, 0.842, 0.842 |
| Self-play, 12 games (588) | 0.826 [0.784, 0.915], 0.980 | 0.825, 0.824, 0.830, 0.824 | 0.729 [0.680, 0.835], 0.945 | 0.716, 0.723, 0.744, 0.735 |
| Wide, 3 games (54) | 0.764 [0.714, 0.823], 0.766 | 0.789, 0.767, 0.738, 0.760 | 0.652 [0.619, 0.666], 0.697 | 0.685, 0.638, 0.624, 0.660 |

The gain of `lines` is there in every placement, in human positions from 50 boards on and in the games. The games here gain more
than the full lists do, in the full batch too: there these 12 self-play games read 0.832 for `lines` and 0.730 for all four.

```
NEW/fractal-sets.exe human 300 5 base,base+,royal+own+ask,royal+own+ask+,facts,facts+ 17:1 50:100 > OUT.csv
```

### Every switch off

The tree before this work (`ccfb453`) and this one, both with every switch off, each built in eight placements of the code. The sixteen
programs ran in turn, five rounds:

| Positions | All placements | Each of the eight |
| --- | --- | --- |
| Human, under 50 boards (165) | 0.997 [0.981, 1.013] | 0.976, 0.991, 1.009, 0.981, 1.031, 0.987, 0.988, 1.012 |
| Human, 50 to 99 (113) | 0.989 [0.970, 1.008] | 0.994, 0.970, 1.007, 0.963, 0.999, 1.032, 0.977, 0.971 |
| Human, 100 to 199 (134) | 0.997 [0.984, 1.011] | 1.001, 0.989, 1.003, 0.974, 0.996, 1.023, 0.983, 1.012 |
| Self-play, 12 games (588) | 1.004 [0.983, 1.025] | 0.963, 0.986, 1.032, 0.985, 1.007, 1.002, 1.026, 1.032 |
| Wide, 3 games (54) | 1.010 [0.985, 1.035] | 1.016, 1.065, 0.995, 1.012, 0.958, 1.000, 1.010, 1.025 |
| all five, each counted once | 0.999 [0.991, 1.008] | 0.990, 1.000, 1.009, 0.983, 0.998, 1.009, 0.997, 1.010 |

It is as fast as the base. The brackets here take the placement as the source of chance (Student's t over the eight), because that is
where the chance is: one placement can read 6% apart from another. So one build of each tree says nothing about 1%.

```
# a build of each tree with each of these -DCMAKE_CXX_FLAGS: none; -falign-functions=64; "-falign-functions=64 -falign-loops=32
# -falign-jumps=16"; -ffunction-sections with -DCMAKE_EXE_LINKER_FLAGS=-Wl,--sort-section=name; -falign-functions=128;
# "-falign-functions=32 -falign-loops=64"; -ffunction-sections with -Wl,--sort-section=alignment; "-falign-functions=256
# -falign-jumps=32". The first four are those of the table before this one.
py -3.12 -X utf8 tools/reuse/builds.py OUT.csv 5 oldL0=OLD/fractal-sets.exe,newL0=NEW/fractal-sets.exe,... human 300 1 base 17:1 50:100
py -3.12 -X utf8 tools/reuse/sum.py -p newL0:oldL0 -p newL1:oldL1 ... OUT.csv
```

Run it from a folder with `data/` and `build/t0db`. The samples: `97:1 0:50`, `17:1 50:100` and `1:0 100:200`; games
17,77,117,157,197,237 and 37,97,137,177,217,257 in two processes; wide games 34,116,192 (`games 300 1 base GAMES FILES`).

## How much of a search is evaluation now (before the mends)

By the evaluator's own clock, 1,000 nodes in human positions as in the first round, 300 in the games. The first round had
41, 35 and 42% in the three human widths.

| Sample | Boards | Positions | Evaluation's share: base | `royal+own+ask` | all four | Microseconds an evaluation: base | `royal+own+ask` | all four | Parts an evaluation | read again |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| human | <50 | 165 | 40% | 38% | 36% | 9.3 | 7.8 | 7.5 | 8.9 | 40.9% |
| human | 50-99 | 113 | 39% | 36% | 32% | 11.7 | 9.5 | 8.1 | 20.8 | 24.8% |
| human | 100-199 | 134 | 42% | 39% | 33% | 11.0 | 8.7 | 6.9 | 27.4 | 15.8% |
| self-play, 7 games | <50 | 102 | 43% | 41% | 38% | 11.3 | 9.6 | 8.4 | 13.0 | 32.6% |
| self-play, 7 games | 50-99 | 62 | 48% | 43% | 34% | 19.9 | 16.0 | 10.7 | 27.4 | 20.0% |
| self-play, 7 games | 100-199 | 112 | 41% | 39% | 28% | 23.9 | 19.5 | 11.8 | 31.7 | 13.8% |
| self-play, 7 games | 200-499 | 6 | 30% | 27% | 12% | 293.4 | 231.0 | 88.8 | 393.9 | 7.6% |
| self-play, 7 others | <50 | 103 | 42% | 38% | 35% | 9.5 | 7.8 | 6.6 | 13.5 | 27.1% |
| self-play, 7 others | 50-99 | 85 | 52% | 46% | 37% | 14.3 | 11.2 | 7.7 | 28.2 | 13.8% |
| self-play, 7 others | 100-199 | 130 | 40% | 37% | 25% | 21.2 | 17.4 | 9.9 | 38.5 | 10.2% |
| self-play, 7 others | 200-499 | 205 | 36% | 35% | 21% | 18.1 | 15.0 | 7.6 | 27.8 | 9.2% |
| wide, 4 games | <50 | 33 | 49% | 46% | 36% | 27.0 | 23.9 | 15.3 | 35.4 | 29.1% |
| wide, 4 games | 50-99 | 17 | 42% | 40% | 26% | 85.2 | 72.1 | 38.0 | 119.9 | 16.5% |
| wide, 4 games | 100-199 | 19 | 31% | 30% | 16% | 174.9 | 140.5 | 61.4 | 260.1 | 9.2% |
| wide, 4 games | 200-499 | 21 | 54% | 48% | 25% | 354.0 | 258.1 | 89.3 | 496.0 | 5.9% |

An evaluation's time by how many timelines the position has, all four against the base (beside it, without `lines`):

| Timelines | 1-1 | 2-3 | 4-5 | 6-7 | 8-11 | 12-19 | 20-39 | 40-79 | 80+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| human <50 | 0.91 (0.91) | 0.80 (0.79) | 0.74 (0.74) | 0.66 (0.72) | 0.58 (0.71) | 0.51 (0.90) |  |  |  |
| human 50-99 | 0.96 (0.98) | 0.84 (0.83) | 0.68 (0.75) | 0.62 (0.74) | 0.56 (0.71) | 0.43 (0.69) | 0.35 (0.66) |  |  |
| human 100-199 |  | 0.89 (0.88) | 0.72 (0.82) | 0.54 (0.73) | 0.57 (0.71) | 0.46 (0.67) |  |  |  |
| self-play, 7 games | 0.75 (0.76) | 0.74 (0.74) | 0.75 (0.73) | 0.64 (0.74) | 0.49 (0.73) | 0.42 (0.74) | 0.32 (0.71) | 0.24 (0.74) | 0.26 (0.73) |
| self-play, 7 others | 0.88 (0.86) | 0.95 (0.95) | 0.86 (0.92) | 0.67 (0.79) | 0.50 (0.72) | 0.45 (0.71) | 0.34 (0.70) | 0.24 (0.71) | 0.23 (0.73) |
| wide, 4 games |  | 0.73 (0.72) | 0.66 (0.75) | 0.56 (0.73) | 0.45 (0.74) | 0.45 (0.71) | 0.32 (0.75) | 0.24 (0.69) | 0.21 (0.69) |

```
build/engine/fractal-factsshare.exe human 1000 3 base,royal+own+ask,facts 17:1 50:100
build/engine/fractal-factsshare.exe games 300 3 base,royal+own+ask,facts 34,116,192,274 S/runs_v6/lean_20k/part*.txt
```

## Does it change any answer?

No case was found. In the timing runs above each of the 2,758 positions gave the same turn, value and counts under every set.
The tests below all ran on the final code. `bash tools/reuse/facts_test.sh OUTDIR S/runs_v6/lean_20k/part*.txt` runs
the first ten rows in about seven minutes; each line of that script is also the command for one test alone.

| Test | Sample | Result |
| --- | --- | --- |
| Inside searches, every evaluation held against a fresh evaluator (`fractal-factscheck search`) | 584,758 evaluations: 49 games and 13 wide ones two at a time in one process, 1 to 186 timelines, both sides to move, timelines made and gone, 1,682 with an en-passant square | all equal |
| One evaluator walked over positions in an order no search has, the switches and the rules changed on the way (`walk`) | 42,000 evaluations, 20,998 of them after a null move, 1,269 with an en-passant square, 1 to 142 timelines | all equal |
| Positions made up at random, all twelve kinds of piece (`invent`) | 150,000 evaluations, 8,962 heads with more relations than the evaluator takes | all equal |
| Royal captures, capture by capture and stopped part of the way (`royal`, `invent`) | 69,826 lists from 200 games (11,058 not empty) and 300,000 from made-up positions (4.3 million captures) | all the same |
| The second pass's hunt (`fractal-factshunt`): positions made up in another way, and another reference, `fractal::evaluate`, which reads the relations from the move generator | 1,635,933 evaluations: 1,046,849 in multiverses edited at random (up to 200 timelines, 47,538 after a null move), 365,084 with one thing changed at a time, 200,000 with boards that come and go while the numbers run out, 24,000 with heads right at the bound on relations | all equal |
| The same inside searches of recorded human games | 323 searches, 93,560 evaluations; after each search the evaluator holds nothing of the position | all equal |
| The same: the list's order, royal captures, four threads at once | 20,000 positions, 8,209 of them under rules the fast scan doesn't cover; 800,000 lists (484,266 captures); 80,000 evaluations | all the same |
| Boards, and pieces, that a hash takes for one another (`fractal-factstwins`) | 1,800 evaluations and 400 searches | none wrong, and every search the base's |
| Memory that runs out (`fractal-factsalloc`) | each of 169 allocations in turn | the evaluator is right afterwards |
| Two broken copies: one doesn't count the missing place as read, one stops a turn short of the place where a latest board is read again | each run in the first three ways | caught in all six runs, after 40 to 1,653 evaluations |
| 114 faults put in, one at a time (`facts_faults.py`) | up to 13 short runs each, 8 minutes in all | 110 noticed; the other four change no answer |
| The second pass's own programs, not changed, linked with the final code and run at its size and on its samples | 40 hunts with 3,446,693 evaluations and 4,000,000 lists of royal captures; 358 longer searches of human games (1,000 and 3,000 nodes) with 403,220 evaluations; 461,332 evaluations in its 50 self-play games and 16 wide ones | all equal |
| The same: what it had found | 200 searches with boards that share a hash (71 were not the base's), its two sets of pieces with one number, each of 62 allocations failing (1 of 50 broke the evaluator) | all right now |
| Self-play games line by line (`data_lines.py`) | 75 games, with every switch off and with all four | every line the same |
| Fractal's tests, all four on | 536 | 514 pass, 22 fail; none fails that passes on the base |
| The same, every switch off | 536 | 511 pass, 25 fail: the base's 25 |
| The engine's tests, on and off, one at a time | 369 | 5 fail in both, the same five, all on the base's list |
| The project's copy check, `tools/copy_check.py --offline` | 250 files | no match in this branch's files; two in tools of the base, `fractal_sets.cpp:46` and `positions.hpp:25` |

- What could still make an answer wrong is a walk that reads a place without saying so. Most of the tests aim at that. Before the mends
  there was a second way, two boards with one 64-bit number. It is gone.
- The four faults that nobody notices are right as they are: three change where a head stands in a sum in which its place has no say, and
  one drops a condition that another one covers. They are in the list to show that somebody looked.
- The checks use a test net whose weights are all different from zero. With the bootstrap net a wrong sum would not show.
- Three tests fail on the base and pass with the switches on: `evaluator_with_attacks_alone_asks_for_no_defence_record`,
  `evaluator_with_no_relations_never_calls_movegen` and
  `quiescence_the_evaluators_last_facts_are_relation_facts_under_each_scope`. They want the list from the older function
  `relation_facts`; with `ask` on, a caller that asks for the list gets it from there.
- `threads_node_counts_are_the_sum` fails now and then, on the base too. It depends on how busy the machine is. Under one load the
  unchanged build failed it 52 times in 150, the first state of this branch 54 in 150. In the last run it passed.
- The oracle gate can't run here: this tree has no `oracles/` folder. `tools/check_provenance.py` fails here on the base already; this
  branch adds one file to its list (see the last line of this report).
- The base's list for the engine's tests has four more failures, `gate_exe_*`. Those tests share one scratch folder and shut
  each other out when several run at once.

```
py -3.12 -X utf8 tools/reuse/data_lines.py base,facts 1:1000:20 3 "S/runs_v6/lean_20k/part*.txt"
REUSE=facts bash tools/reuse/suite.sh build/engine/fractal-tests.exe OUTDIR 3
REUSE=facts bash tools/reuse/suite.sh build/engine/t5d-tests.exe OUTDIR 1
# the second pass's programs (R is S/reuse2)
bash R/facts-break/breaker/build.sh . R/facts-break/breaker/hunt.cpp hunt.exe && bash R/facts-break/breaker/hunts.sh OUT.txt ./hunt.exe 3 1 2 3 11 12
# the faults: COPY is a second clone, changed and then built there. Run the last line from a folder with data/ and build/t0db.
py -3.12 -X utf8 tools/reuse/facts_faults.py put COPY
cmake --build COPY/build/engine --target fractal-factscheck fractal-factshunt fractal-factshunt-few fractal-factshunt-fewer
py -3.12 -X utf8 tools/reuse/facts_faults.py run COPY OUT.tsv all 3 S/runs_v6/lean_20k/part*.txt
```

## The spec's stop rules

- `lines` must save 2% on top of the others in positions of 50 boards or more. In human positions it saves 4.0% [2.8, 5.1] from 50 to
  99 boards and 6.4% [2.7, 10.3] from 100 to 199. The median of those from 50 to 99 gains 1% only. In positions of 50 to 99, 100 to 199
  and more boards it saves 11, 7 and 8% in self-play and 16, 18 and 13% in wide games. Kept.
- All four must save 5% on the 49 games. They save 20% [14, 25]. Kept.
- An unequal evaluation stops the work until it is explained. The second pass found such evaluations. They are explained and mended
  (second section). From the final code none has come up, except from copies broken on purpose.

## Tried and not kept

The first three were dropped for their speed, not for a wrong answer. (The third had the defects told above, which nobody knew then.)

| Form of `lines` (on top of the others) | Human <50 | 50-99 | 100-199 | Self-play, 10 games | Wide, 4 games |
| --- | --- | --- | --- | --- | --- |
| the spec's: a slot for each side to move, found by the timeline object | 1.000 [0.993, 1.006] | 0.975 [0.966, 0.983] | 0.948 [0.915, 0.983] | 0.852 [0.798, 0.963] | 0.766 [0.723, 0.819] |
| parts found by content, no whole heads | 0.993 [0.985, 1.000] | 0.961 [0.953, 0.970] | 0.941 [0.905, 0.974] | 0.871 [0.836, 0.950] | 0.806 [0.767, 0.858] |
| the same, and whole heads from six timelines on: the form before the mends | 0.998 [0.991, 1.004] | 0.967 [0.957, 0.977] | 0.942 [0.905, 0.976] | 0.827 [0.779, 0.933] | 0.749 [0.702, 0.808] |

One batch, each form against its own build's `royal+own+ask`. The spec's form was built first. A new state is often rebuilt by
the generator, so its timelines are new objects with old contents, and comparing objects finds less.

Also tried, with figures from earlier batches:

- The mend with pieces compared and boards still known by their hashes, and the numbers inside the cache's entries: see the second
  section.
- Several sides read in one go, and the places near a head filled in only when asked for (this was built in between): 5 to 9%
  more time an evaluation when the evaluations of a search are replayed by themselves, about 1% of a whole search.
- Whole heads alone, without the table of parts: human positions 2 to 4% slower than without `lines`.
- 64 or 16 sets in the table instead of 256: up to 3% slower. 512 or 2,048: no faster.
- Serving positions of one or two timelines too: such an evaluation takes 1.00 to 1.08 of its time.
- By simulation only: comparing with the closest of the last eight evaluations, or sharing parts between the two sides to move
  by object. It found little more.

## How far to trust the figures

- The machine was busy with other people's work all along, at times fully. Every ratio compares sets that ran in turn in one
  process, and takes each set's least of 3 or 7 repeats.
- Two builds can differ by up to 3% for no better reason than where the compiler put the code: I saw 1.033 [1.021, 1.044] between
  two builds in small positions where both do nearly the same work. So a gain is read inside one build. Even so it moves with the
  placement, by up to 1.5%, and by 2.5% in the 3 wide games.
- In self-play and wide games a few dear positions carry most of the saving: the median is much nearer 1 than the total. The
  intervals resample whole games and show it.
- The human positions of 100 to 199 boards come from only 10 games.

## Not shown

- Playing strength. At a fixed number of nodes nothing changes; how much a faster search wins at a fixed time was not played.
- Several threads. Each has an evaluator and a table of its own; the tests with threads pass, but nothing was timed.
- A trained net. The timings use the bootstrap net. It reads and adds the same rows, so I expect the same times.
- Null moves inside searches: only 26 evaluations of that kind came up there. The walk tests have 68,536.
- What it is worth on top of `replies`, `carry` and `barren`. On top of `node` the second pass measured it, before the mends.
- That no walk forgets to say what it read. The tests aim at that, case by case, and every such fault that was tried is noticed. But
  that is a test, not a proof.

## Merging with the other four

Files and functions touched:

| File | What |
| --- | --- |
| `src/search.cpp` | `Search::evaluate` (says `FactList::Later` under `ask`); `Search::run` (a guard that calls `evaluator_->release()`); `Search::qnode`, step 6 (`facts` in place of `ev.facts`) |
| `engine/src/check.cpp` | `SetScan::from_board` became `capturers<bool>`; new `scan_capturers`; `for_each_royal_capture` branches to it |
| `src/evaluator.cpp`, `include/fractal/evaluator.hpp` | `evaluate_under`, `facts_of`, `release`, the checking mode, counters and clocks; `obtain` sets the numbers of the entry it fills |
| `src/relscan.hpp`, `src/keptlines.hpp` (new) | the scan a head and a side at a time; the kept parts |
| `engine/include/t5d/reuse.hpp`, `CMakeLists.txt`, `tools/reuse/` | `reread`; nine tool programs; the tests and scripts |

`multiverse.hpp` and `multiverse.cpp` are the base's again.

What must hold afterwards:

- With `ask` on, `StaticEvaluation::facts` is empty. Any new code in the search that wants the list must call
  `evaluator_->facts_of(s)`, and use it before the next evaluation.
- A timeline must not change once it is in a multiverse, nor a full block of boards that two timelines share. Both are so in the
  base. `lines` takes the same object to mean the same boards.
- Whatever fills an entry of the evaluator's cache must go through `obtain`, or set the entry's numbers as it does.
- Any new walk in `relscan.hpp` must say which places it read (`looked`). `fractal-factshunt single` finds a missing one; the random
  tests may not. Add the fault to `facts_faults.py` and see it noticed.
- `own` and `lines` do nothing without `ask`.
- Run `facts_test.sh` again after the merge. It takes the switches from `REUSE`, so other groups can be added to it.
- To go into Fractal itself, `check.cpp` is a copied file there. It needs its header line and a row in `PROVENANCE.md`. This private
  tree has neither.

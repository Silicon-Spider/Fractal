# Failures carried from one generator to the next (switches `carry` and `carry1`)

Branch `carry`, on the base `ccfb453`. 31 December 2026 and 1 January 2027. The spec is entry 4 of "chosen" in
`S/reuse/read/choice.json`; `S` is the scratchpad this clone stands in. Every figure was measured here, but for two of the first
round's that are named as such.

How to read them. A ratio is processor cycles of the first set over the second, a sum over a sum, so below 1 is a saving. The
interval is 95%, from resampling the games. "Median" is the median position's own ratio. All searches have 300 nodes.

## In short

- **It works, and nothing found speaks against its soundness.** A line that holds never ruled out a legal turn, in 435,000
  questions as the search asks them and 4.0 million with the lines moved about. Each clause of the condition left out was
  caught.
- **What it is worth on top of the other four ideas** (my own scratch merge of the five branches, section "On top of the other
  four"): on the stop rule's 49 ordinary and 13 wide games 0.848 of the cycles [0.730, 0.986], median search 0.969. On top of
  the form of the four that their reports recommend 0.829 [0.728, 0.931], median 0.980. On 45 fresh games 0.907 [0.849, 0.956]
  and 0.915 [0.861, 0.959]. On human positions nothing under 50 boards, and 2 to 5% from 50 to 199. So the stop rule is passed,
  the first time not by much. In the 52 games where generators run out of budget the gain is not sure: 0.922 [0.772, 1.061] and
  0.870 [0.765, 0.982].
- **On top of `barren` alone:** 0.825 [0.749, 0.912] on the same games, 0.872 [0.786, 0.958] on the fresh ones.
- **All five together** take 0.25 of the base's cycles on those games [0.17, 0.36], and 0.38 [0.32, 0.47] on the fresh ones.
- **The gain sits in few searches.** The median search gains 1 to 3%. Three games hold about two thirds of the saving; without
  them 0.960 [0.877, 1.072] and 0.924 [0.872, 0.968].
- **One board or every failure? No difference can be shown**, with 1, 2, 3 or all, with `barren` on or off, on any of four
  samples. The gap of the first round is not there in this build. I would take every failure (`carry`).
- **How much is carried:** of the failures a generator finds, 90% had been found by the sibling before it, 93% earlier in the
  same search, 56% by the last search of the game. The wider the position, the more. In ordinary and wide games the sibling
  gives a half to two thirds of the saving, the rest of this search what remains.
- **Between turns of the game**, which the owner asked for: it pays only in the rare games where generators run out of budget.
- **The box search that explodes:** the cause was in the bound, not in the failures or the split rule. Jumps' scores were shared
  before the carried failures were read. The other way round it is cured for the most part. Splitting by the position's own
  failures first is a clear negative. One known search still explodes.
- **It changes answers.** The legal turns are the same, but equal turns come in another order, and quiescence takes the first
  eight. 2.4% of the searches of ordinary and wide games end on another value, 0.7% of human positions. Six tests of the suite
  fail for that and for one more reason.
- **It plays no worse at equal nodes**, on top of the other four: +1 Elo [-1, +3] over 3,000 games from the tool's starts, and
  +1 [-1, +4] over 966 from starts of 100 boards or more. A match at equal time was not played.

## What was built

When a generator finds that a point loses a royal, it keeps the reason as a failure: "no legal turn takes one of these options
on each of these boards". That is written in options, which every position numbers afresh, so it died with its generator. Now it
is also kept as the line of the capture that caused it: the attacker's board and square, one step, the number of steps, the two
pieces. That is 16 bytes. The next generator of the same side asks every line what it says at its own position, and knows it
before its first box. So nothing carried is ever stale: it is a question, asked again each time.

| Where | What |
| --- | --- |
| `engine/include/t5d/failures.hpp` (new) | `FailureLine`; `FailureStore`, one for each side to move, owned by the `Search`; `FailureProbe`, the tests' way to the condition. The head comment has the condition, numbered 1 to 6 |
| `engine/src/hypercuboid.cpp` | `keep_line()` writes; `capture_region()` and `slot_nogoods()` call it. `read_failures()` reads, at the end of `start_causes()`. `ask()` is the condition. `start_best_first()` strikes out what is known, then shares the jumps' scores |
| `include/fractal/search.hpp`, `src/search.cpp` | the two stores. `run()` drops the lines that the last search neither found nor saw hold. `clear_heuristics()` and other rules empty them. `generator_extras()` hands the store over |
| `engine/include/t5d/reuse.hpp`, `proto.hpp` | the switches, one counter |
| `tools/bench/fractal_failures.cpp`, `tools/reuse/` | the checks, the counts and the sums |

What a line can say, and what becomes of it:

- **It rests on one board, or lies inside one new board.** Those options are struck out of the first box. Nothing is stored, and
  no box looks at them again.
- **It rests on two boards or more.** It is stored like the generator's own failures.
- **It names a place in the order in which timelines are made.** It is stored with the generator's own failures of that kind.
- **It doesn't hold.** It is passed over. Most lines stop at the first test, the attacker's board.

`carry` uses all of them. `carry1` uses those that rest on at most one board at the position where they are asked. `carry2` and
`carry3` are the same with two and three, for measuring only. `pairs` carries nothing: it is a second cure for the box search,
below. "all" switches on `carry` and none of the others.

Nothing is carried under other readings of four rules (`past_self_blocks`, `sliders_cross_void`,
`inactive_history_is_destination`, `turn_zero_reachable`), and nothing is handed to the detector.

**Where it differs from the spec.** A line has two forms, not four kinds: inside one new board, or anything else; the rest
follows from the coordinates. The spec's `sole` needs no kind: it is place 0 of the order. One-board failures are struck out,
not stored. The jumps' scores are shared after that. A line is 16 bytes, not 24.

**Memory.** At most 20,000 lines a side, under 1 MB. The most I saw in one store was 87 lines (12 of the stop games).

## The samples

`ord`: games 17:997:20 but 57, 49 games. `wide`: the spec's 13. `stop`: the 52 of `S/reuse/c-choose/all/stop_games.txt`, where
generators run out of budget. `mix`: 45 games that were in nobody's sample, every 21st from 5. I added it because every 20th
game falls on only five of the twenty kinds of game; `mix` has nineteen. The lists are in `tools/reuse/failures.sh`, and these
names work as its GAMES.

## Is it right?

| Check of the spec | Sample | Found |
| --- | --- | --- |
| (a) A line that holds rules out no legal turn of the shipped generator, up to 400 turns a position. The lines are all those the game has found so far, wherever they were found | 434,830 pairs of a line and a position (300,000 asked for); 41,385 hold; 11.9 million pairs of such a line and a legal turn | none ruled out |
| (b) The same lines moved by -2 to 2 timelines and -4 to 4 half-turns, those inside a board read as lines between boards | 4,026,870 pairs (500,000 asked for); 13,478 hold | none ruled out |
| (b) The other side's lines, as they are and moved | 4,750,723 pairs | none hold, as none may |
| (c) Each of the ten clauses left out in turn | the same pairs | each one then rules out legal turns: 10 of 10 caught |
| (d) The turns by score and successor, against a generator without the store | 9,172 generators, seven arms, two scorers: 64,204 pairs, both finished in 63,598 | the same turns in all |
| (d) The capture turns quiescence asks for | 9,114 positions | the same turns; equal ones in another order |
| (e) Two runs give the same `data` lines | 50 games for `carry+barren`, 50 for `carry1+barren` | 50 of 50 and 50 of 50 |
| Every switch off is the base | 50 games against the recorded lines | 50 of 50 |
| Every switch off is no slower | 49 games, 1,703 positions, this build against the unchanged programs, 4 repeats | the base 1.001 [0.996, 1.005], median 0.991; `barren` 0.998 [0.993, 1.003], median 0.991; no search with other counts |

How often each clause, left out, ruled out a legal turn (pairs of a line and a position, `ord`, `wide` and `stop`):

| Clause | The side's own lines | Moved | The other side's |
| --- | --- | --- | --- |
| 1 the attacker's side | 0 | 0 | 2,482 |
| 2 what a standing square holds | 4,801 | 21,385 | 0 |
| 3 the attacker's board is the last of its timeline | 263 | 4,928 | 0 |
| 4 the board is played | 5,679 | 17,238 | 0 |
| 4 what is left there | 75,544 | 73,988 | 0 |
| 5 no second new timeline | 1,225 | 21,194 | 0 |
| 5 the place in the order | 332 | 246 | 0 |
| 5 the new board's half-turn | 195 | 308 | 0 |
| 5 what the new board holds | 868 | 1,473 | 0 |
| 6 what the board holds, inside one | 31,694 | 0 | 0 |

    for s in ord wide stop; do bash tools/reuse/failures.sh build/out/rule_$s 3 rule 300 4 4 $s; done; bash tools/reuse/failures.sh build/out/rule_mix 3 rule 300 6 20 mix
    py -3.12 -X utf8 tools/reuse/failures.py build/out/rule_*/rule.*.txt                              # (a), (b), (c); 19 min
    for s in ord wide stop; do bash tools/reuse/failures.sh build/out/turns_$s 3 turns 300 29 1000 $s; done; bash tools/reuse/failures.sh build/out/turns_mix 3 turns 300 13 1000 mix
    py -3.12 -X utf8 tools/reuse/failures.py build/out/turns_*/turns.*.txt                            # (d); 10 min
    for s in ord wide stop; do bash tools/reuse/failures.sh build/out/eight_$s 3 eight 300 11 $s; done; bash tools/reuse/failures.sh build/out/eight_mix 3 eight 300 7 mix
    bash tools/reuse/lines.sh build/out/twice carry+barren,carry+barren+ 17:997:20 3                     # (e); and carry1+barren
    bash tools/reuse/lines.sh build/out/off recorded,base 17:997:20 3
    py -3.12 -X utf8 tools/reuse/two_builds.py BASE/fractal-sets.exe build/engine/fractal-sets.exe base,barren ord 4

**The project's copy check** (`py -3.12 tools/copy_check.py --offline`): no match in this branch's files, two in tools of the
base (`fractal_sets.cpp`, `positions.hpp`). It had found one in `fractal_failures.cpp`, a helper that splits a text at commas. I
wrote it anew; the program prints the same as before.

`rule` ends with status 1 if the games it was given don't catch every clause. One of three processes of `wide` missed "the new
board's half-turn" in its own share, and says so. The sum over all is what counts; `failures.py` prints `FAULT` if a clause was
never caught.

### The two suites

Compared by name with the base's lists (`REUSE=carry bash tools/reuse/suite.sh build/engine/fractal-tests.exe OUTDIR 3`):

| Program | Switches | Failing | Not in the base's list |
| --- | --- | --- | --- |
| `fractal-tests` | `carry` | 31 of 536 | six |
| | `carry1` | 30 of 536 | five of the six |
| | `carry`, `carry1`, `PROTO_BUDGET=100000` | 25 and 24 of 536 (base 18) | the same, and one more in each |
| | `pairs` | 25 of 536 | none |
| `t5d-tests` | `carry`, `carry1`, `pairs`, none | 5 of 369 each | none. The `gate_exe_*` tests share a file and clash when several run at once, so those were run one at a time |

Why each fails. None is a wrong turn or a wrong mate.

1. `heuristics_a_cleared_search_is_a_new_one_...`: it asks that a `Search` used before and NOT cleared gives a new one's counts
   when the history table is off. A search that carries knows more. After `clear_heuristics()` it is a new one, and the same
   test shows that: 32 of 32.
2. `search_is_deterministic_twice_and_on_every_kernel_path`: the second run is on a `Search` that has searched the position
   already. All 37 failures say "not the same twice"; none says that two kernel paths differ. Two new searches do the same
   (check e).
3. `heuristics_every_node_held_at_the_depth_...`, `quiescence_nm15_every_default_on_...`, `quiescence_the_budget_rule_...` and,
   with `carry` only, `heuristics_internal_iterative_reduction_...`; with whole budgets also
   `quiescence_nm15_limit_and_evasion_cap_off_...`. They compare a value with a plain reference that takes **the first eight
   capture turns its generator gives**. Equal turns now come in another order, so another eighth turn can be among them. Two
   things show that this is all. `eight`: the whole lists are the same, and a turn that is in one eight only has the eighth's
   score. And with that limit off (every capture turn taken) in a copy of this build, the tests have no false claim and no other
   failure, under the base, `carry` and `carry1` alike.

So with this switch the value of a quiescence node with more than eight capture turns is no longer a function of the position
alone. A merge has to accept that, or change those tests on purpose. I changed none.

## What it is worth

300 nodes, every set in turn at every position in one process, three processes, the least of 3 repeats (2 on `stop`), other
people's programs running beside. No output holds a `NONDET`: no set ever searched one position in two ways. No search ended
with its root undecided, under any set.

On top of `barren`, as the spec wants it:

| Sample | Positions, games | `carry` | `carry1` |
| --- | --- | --- | --- |
| `ord` | 1,703, 49 | 0.843 [0.761, 0.931] 0.985 | 0.837 [0.755, 0.920] 0.992 |
| `wide` | 307, 13 | 0.799 [0.675, 0.982] 0.989 | 0.770 [0.618, 1.001] 0.991 |
| **`ord` and `wide`, the stop rule's sample** | 1,993, 61 | **0.825 [0.749, 0.912] 0.986** | **0.807 [0.714, 0.913] 0.991** |
| **`mix`, fresh games** | 1,185, 45 | **0.872 [0.786, 0.958] 0.992** | **0.892 [0.828, 0.960] 0.994** |
| `stop` | 1,100, 52 | 0.869 [0.781, 0.963] 0.972 | 0.892 [0.806, 0.988] 0.974 |
| human positions under 50 boards | 533, 420 | 0.976 [0.956, 0.997] 0.993 | 0.977 [0.957, 0.998] 0.994 |
| human positions, 50 to 99 | 238, 115 | 0.922 [0.890, 0.955] 0.949 | 0.941 [0.909, 0.977] 0.956 |
| human positions, 100 to 199 | 134, 10 | 0.901 [0.849, 0.938] 0.946 | 0.914 [0.859, 0.953] 0.957 |

(Game 897 is in both of the first two lists and counts once in the third row. At a human position each search starts with
nothing known.)

Over the base:

| Sample | `carry` | `carry1` | `barren` | `carry+barren` | `carry1+barren` | the base twice |
| --- | --- | --- | --- | --- | --- | --- |
| `ord` | 0.788 [0.703, 0.924] 0.988 | 0.774 [0.688, 0.921] 0.992 | 0.705 [0.544, 1.005] 0.996 | 0.594 [0.453, 0.881] 0.986 | 0.590 [0.455, 0.878] 0.990 | 0.982 [0.973, 1.002] 1.005 |
| `wide` | 0.769 [0.628, 0.983] 0.991 | 0.757 [0.599, 0.999] 0.991 | 0.985 [0.949, 1.016] 0.999 | 0.787 [0.645, 0.988] 0.985 | 0.758 [0.602, 1.002] 0.990 | 1.010 [0.993, 1.026] 1.002 |
| `mix` | 0.887 [0.810, 0.968] 0.993 | 0.904 [0.848, 0.967] 0.994 | 1.010 [0.979, 1.039] 0.997 | 0.880 [0.808, 0.959] 0.991 | 0.901 [0.846, 0.961] 0.993 | 1.007 [0.992, 1.019] 1.005 |
| `stop` | 0.842 [0.714, 0.984] 0.965 | 0.867 [0.748, 0.993] 0.973 | 0.471 [0.393, 0.577] 0.995 | 0.410 [0.341, 0.501] 0.964 | 0.421 [0.356, 0.515] 0.966 | 1.011 [0.993, 1.029] 1.000 |
| human, under 50 | 0.981 [0.965, 0.998] 0.992 | 0.978 [0.960, 0.997] 0.989 | 1.009 [0.995, 1.023] 0.999 | 0.985 [0.965, 1.005] 0.993 | 0.986 [0.965, 1.006] 0.988 | 1.003 [0.986, 1.020] 1.002 |
| human, 50 to 99 | 0.903 [0.873, 0.933] 0.953 | 0.929 [0.901, 0.957] 0.960 | 0.994 [0.962, 1.023] 1.001 | 0.917 [0.878, 0.955] 0.943 | 0.936 [0.901, 0.974] 0.961 | 0.990 [0.965, 1.018] 1.008 |
| human, 100 to 199 | 0.921 [0.853, 0.968] 0.956 | 0.929 [0.881, 0.968] 0.959 | 1.010 [0.957, 1.070] 0.994 | 0.910 [0.837, 0.968] 0.949 | 0.923 [0.866, 0.978] 0.958 | 1.016 [0.967, 1.083] 1.005 |

By width, on top of `barren`:

| Boards | Sample | Positions | `carry` | `carry1` |
| --- | --- | --- | --- | --- |
| under 50 | `ord`, `wide`, `mix` | 1,212 | 0.963 [0.927, 1.001] 0.985 | 0.977 [0.958, 0.991] 0.988 |
| | `stop` | 558 | 0.951 [0.915, 0.984] 0.982 | 0.976 [0.926, 1.031] 0.987 |
| 50 to 99 | `ord`, `wide`, `mix` | 568 | 0.926 [0.890, 0.969] 0.998 | 0.947 [0.912, 0.985] 0.998 |
| | `stop` | 184 | 0.716 [0.507, 0.940] 0.974 | 0.618 [0.453, 0.845] 0.967 |
| 100 to 199 | `ord`, `wide`, `mix` | 822 | 0.916 [0.849, 0.979] 1.004 | 0.880 [0.795, 0.973] 1.005 |
| | `stop` | 182 | 0.921 [0.864, 0.967] 0.942 | 0.928 [0.844, 0.994] 0.951 |
| 200 or more | `ord`, `wide`, `mix` | 576 | 0.756 [0.665, 0.860] 0.969 | 0.748 [0.638, 0.881] 0.981 |
| | `stop` | 176 | 0.870 [0.752, 1.012] 0.927 | 0.937 [0.814, 1.083] 0.958 |

**The gain is large in a few searches and small in most.** Without the three games that save most:

| Sample | Set, over `barren` | All games | The three | Their share of the saving | Without them |
| --- | --- | --- | --- | --- | --- |
| `ord` and `wide` | `carry` | 0.825 [0.749, 0.912] | 818, 531, 657 | 58% | 0.907 [0.862, 0.958] |
| | `carry1` | 0.807 [0.714, 0.913] | 531, 818, 657 | 61% | 0.909 [0.861, 0.962] |
| `mix` | `carry` | 0.872 [0.786, 0.958] | 152, 572, 824 | 74% | 0.953 [0.926, 0.983] |
| | `carry1` | 0.892 [0.828, 0.960] | 152, 572, 824 | 70% | 0.956 [0.932, 0.980] |
| `stop` | `carry` | 0.869 [0.781, 0.963] | 835, 373, 878 | 46% | 0.932 [0.864, 1.000] |
| | `carry1` | 0.892 [0.806, 0.988] | 835, 373, 963 | 51% | 0.960 [0.892, 1.031] |

**What the box searches do**, counted over whole searches:

| Sample | Set | Boxes | a generator | Points judged | Failures found | read | Generators out of budget | Detector calls |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `ord` | `barren` | 3,010,831 | 25.7 | 479,735 | 151,227 | 0 | 374 | 193 |
| | with `carry` | 910,875 | 7.8 | 417,063 | 13,654 | 275,371 | 336 | 119 |
| | with `carry1` | 908,063 | 7.8 | 429,791 | 27,516 | 242,263 | 285 | 119 |
| `wide` | `barren` | 1,897,123 | 102.8 | 53,126 | 39,038 | 0 | 45 | 45 |
| | with `carry` | 698,584 | 37.8 | 45,226 | 4,105 | 37,184 | 0 | 0 |
| | with `carry1` | 397,383 | 21.5 | 47,255 | 7,921 | 31,885 | 0 | 0 |
| `mix` | `barren` | 723,709 | 9.1 | 325,731 | 79,304 | 0 | 0 | 0 |
| | with `carry` | 423,725 | 5.3 | 291,285 | 6,250 | 142,325 | 0 | 0 |
| | with `carry1` | 422,185 | 5.3 | 297,520 | 13,992 | 126,368 | 0 | 0 |
| `stop` | `barren` | 8,707,132 | 110.2 | 327,638 | 350,830 | 0 | 3,582 | 1,859 |
| | with `carry` | 4,477,794 | 57.6 | 247,413 | 26,676 | 353,274 | 3,152 | 1,613 |
| | with `carry1` | 4,129,029 | 53.4 | 258,636 | 54,880 | 295,815 | 2,901 | 1,513 |

So the box searches fall to between a half and a third, and a generator finds about a tenth of the failures it found before. The
cycles fall by much less, because the box search is a small part of most searches.

    SETS=base,barren,carry,carry+barren,carry1,carry1+barren,carry2,carry2+barren,carry3,carry3+barren,barren+pairs,carry+barren+pairs,base+
    bash tools/reuse/games.sh build/out/f_ord.csv 300 3 $SETS "$(seq 17 20 997 | grep -v '^57$' | paste -sd,)" 3       # f_wide, f_mix, f_stop: their lists, in failures.sh
    HUMAN=base,barren,carry,carry+barren,carry1,carry1+barren,carry+barren+pairs,base+
    bash tools/reuse/human.sh build/out/f_h0.csv 300 3 $HUMAN 30:7 0:50 3                                               # f_h1: 8:3 50:100; f_h2: 1:0 100:200
    py -3.12 -X utf8 tools/reuse/less.py -p carry+barren:barren build/out/f_ord.csv build/out/f_wide.csv                # -w 200:100000 for a width
    bash tools/reuse/failures.sh build/out/boxes_ord 3 boxes 300 barren,carry+barren,carry1+barren ord; py -3.12 -X utf8 tools/reuse/failures.py build/out/boxes_ord/boxes.*.txt

### On top of the other four

The spec's stop rule asks for this. The other four branches were ready before mine, so I merged them into a scratch copy,
`build/merged` (branch `trial`, not on any branch here): `node` 05f4426, `facts` a68590c, `replies` ac63b62, `budget` df9564e.
"For the merge" says how the conflicts were settled. Two forms of the four: **O** is the spec's, `node+facts+replies+barren`;
**R** is what their reports recommend, `node+-lent+facts+replies+barren+steps`. 3 repeats.

| Sample | Positions, games | `carry` on O | `carry1` on O | `carry` on R | `carry1` on R | O twice |
| --- | --- | --- | --- | --- | --- | --- |
| `ord` | 1,703, 49 | 0.913 [0.794, 1.068] 0.967 | 0.899 [0.773, 1.053] 0.967 | 0.868 [0.791, 0.944] 0.976 | 0.860 [0.770, 0.953] 0.976 | 0.993 [0.976, 1.007] 0.988 |
| `wide` | 307, 13 | 0.742 [0.570, 0.968] 0.976 | 0.733 [0.527, 1.052] 0.975 | 0.765 [0.587, 0.982] 0.988 | 0.739 [0.541, 1.046] 0.987 | 0.993 [0.977, 1.020] 0.987 |
| **`ord` and `wide`, the stop rule's** | 1,993, 61 | **0.848 [0.730, 0.986] 0.969** | **0.835 [0.700, 0.989] 0.968** | **0.829 [0.728, 0.931] 0.980** | **0.813 [0.691, 0.938] 0.980** | 0.992 [0.979, 1.005] 0.988 |
| **`mix`, fresh games** | 1,185, 45 | **0.907 [0.849, 0.956] 0.974** | **0.915 [0.860, 0.962] 0.968** | **0.915 [0.861, 0.959] 0.990** | **0.917 [0.866, 0.962] 0.987** | 0.999 [0.971, 1.028] 0.982 |
| `stop` | 1,100, 52 | 0.922 [0.772, 1.061] 0.985 | 0.887 [0.760, 1.014] 0.986 | 0.870 [0.765, 0.982] 0.982 | 0.889 [0.781, 1.010] 0.981 | 0.998 [0.995, 1.003] 1.004 |
| human, under 50 boards | 533, 420 | 0.990 [0.980, 0.999] 0.986 | 0.984 [0.973, 0.994] 0.984 | 0.994 [0.984, 1.004] 0.990 | 0.991 [0.978, 1.004] 0.991 | 0.985 [0.975, 0.995] 0.979 |
| human, 50 to 99 | 238, 115 | 0.954 [0.938, 0.971] 0.961 | 0.959 [0.940, 0.979] 0.957 | 0.957 [0.939, 0.975] 0.966 | 0.976 [0.954, 0.997] 0.972 | 0.990 [0.973, 1.007] 0.983 |
| human, 100 to 199 | 134, 10 | 0.962 [0.943, 0.977] 0.964 | 0.949 [0.928, 0.963] 0.959 | 0.977 [0.964, 0.993] 0.974 | 0.973 [0.961, 0.985] 0.970 | 0.987 [0.975, 0.997] 0.988 |

- **The stop rule**: 15% saved where it asks for 3, the interval ends at 0.986, and no search ended with its root undecided
  under any set. Passed. It is close on O because of one search: game 917, turn 16, took 2.0 G cycles without `carry` and 5.4
  with it. I traced it. Seven of its short generators now find a turn before they stop, each sets `barren`'s count back to
  nothing, and so 14 generators spend a whole budget instead of 2. On R none does (0.86 and 0.80 G).
- **In the games where generators run out of budget the gain is not sure any more**: 0.922 [0.772, 1.061] on O, 0.870 [0.765,
  0.982] on R, and without the three best games none can be shown. Some searches get much dearer, and get something for it: in
  game 835, turn 19, on R, 99 of one side's 100 generators gave up without a turn after 1,000 nodes each. With `carry` 40 of 64
  find turns, at 9,500 nodes each: 0.6 and 4.9 G cycles. Game 918, turn 13, is alike.
- **O's columns flatter `carry` by about 1%** (not on `stop`). O was timed straight after the base there, and a second O later
  in the turn was 1 to 2% cheaper in the median. R was timed after a set much like it. So R's columns are the better ones. In
  the median search of self-play they show 1 to 2%.
- Against each other: `carry` over `carry1` 1.016 [0.965, 1.075] on O and 1.019 [0.971, 1.081] on R (`ord` and `wide`), 0.992
  [0.983, 1.001] and 0.997 [0.980, 1.016] (`mix`), 1.040 [0.970, 1.106] and 0.979 [0.934, 1.021] (`stop`). On human positions
  two of the six intervals miss 1, one each way: 0.980 [0.963, 0.998] on R at 50 to 99 boards, 1.014 [1.004, 1.026] on O at 100
  to 199.

| Over the base | O | O with `carry` | R | R with `carry` |
| --- | --- | --- | --- | --- |
| `ord` and `wide` | 0.303 [0.226, 0.414] 0.774 | 0.257 [0.184, 0.360] 0.746 | 0.295 [0.213, 0.414] 0.780 | 0.245 [0.170, 0.357] 0.754 |
| `mix` | 0.408 [0.362, 0.485] 0.768 | 0.370 [0.311, 0.458] 0.745 | 0.411 [0.361, 0.492] 0.761 | 0.376 [0.315, 0.467] 0.742 |
| human, under 50 | 0.752 [0.737, 0.767] 0.800 | 0.744 [0.729, 0.760] 0.783 | 0.755 [0.740, 0.770] 0.803 | 0.751 [0.735, 0.767] 0.796 |
| human, 50 to 99 | 0.616 [0.575, 0.655] 0.725 | 0.587 [0.545, 0.629] 0.693 | 0.628 [0.587, 0.670] 0.738 | 0.601 [0.558, 0.642] 0.716 |
| human, 100 to 199 | 0.645 [0.588, 0.698] 0.678 | 0.621 [0.557, 0.680] 0.655 | 0.644 [0.580, 0.703] 0.682 | 0.629 [0.564, 0.690] 0.671 |

Without the three games that save most:

| Sample | Set | All games | The three | Their share | Without them |
| --- | --- | --- | --- | --- | --- |
| `ord` and `wide` | `carry` on O | 0.848 [0.730, 0.986] | 818, 531, 757 | 66% | 0.960 [0.877, 1.072] |
| | `carry` on R | 0.829 [0.728, 0.931] | 818, 531, 757 | 64% | 0.924 [0.872, 0.968] |
| | `carry1` on O | 0.835 [0.700, 0.989] | 818, 531, 757 | 67% | 0.964 [0.857, 1.076] |
| | `carry1` on R | 0.813 [0.691, 0.938] | 818, 531, 757 | 65% | 0.930 [0.853, 1.002] |
| `mix` | `carry` on O | 0.907 [0.849, 0.956] | 152, 572, 824 | 60% | 0.953 [0.932, 0.972] |
| | `carry` on R | 0.915 [0.861, 0.959] | 152, 572, 887 | 57% | 0.955 [0.934, 0.976] |
| `stop` | `carry` on O | 0.922 [0.772, 1.061] | 373, 926, 963 | 65% | 1.033 [0.926, 1.120] |
| | `carry` on R | 0.870 [0.765, 0.982] | 373, 963, 723 | 57% | 0.960 [0.886, 1.038] |
| | `carry1` on O | 0.887 [0.760, 1.014] | 373, 926, 963 | 66% | 0.993 [0.919, 1.063] |
| | `carry1` on R | 0.889 [0.781, 1.010] | 373, 963, 878 | 56% | 0.974 [0.901, 1.066] |

By width, `ord`, `wide` and `mix` together:

| Boards | Positions | `carry` on O | `carry` on R | `carry1` on R |
| --- | --- | --- | --- | --- |
| under 50 | 1,212 | 0.959 [0.945, 0.972] 0.974 | 0.971 [0.955, 0.984] 0.987 | 0.973 [0.958, 0.987] 0.985 |
| 50 to 99 | 568 | 0.955 [0.926, 0.978] 0.978 | 0.946 [0.914, 0.973] 0.993 | 0.951 [0.915, 0.978] 0.992 |
| 100 to 199 | 822 | 0.875 [0.767, 0.955] 0.981 | 0.876 [0.776, 0.953] 0.996 | 0.869 [0.767, 0.951] 0.994 |
| 200 or more | 576 | 0.808 [0.654, 0.997] 0.941 | 0.781 [0.654, 0.905] 0.932 | 0.761 [0.615, 0.934] 0.945 |

The checks, in that copy, with everything on (`REUSE=node+facts+replies+barren+steps`, `carry` added by the program):

- The rule: 187,327 lines asked, 16,731 held; moved, 2,950,875 asked, 9,153 held; the other side's 3,494,864, none held. No
  legal turn ruled out, 10 of 10 clauses caught. (`rule 300 6 20 mix`, `rule 300 8 8` on the other three samples.)
- The turns: 52,164 pairs of generators, both finished in 51,788, the same turns in all. (`turns 300 13 1000 mix`, `turns 300 29
  1000` on the others.)
- Every switch off: 50 of 50 games as the base's recorded lines. `carry+barren` alone: 50 of 50 as in this clone. `O` with
  `carry` twice: 50 of 50.
- Another value than without `carry`: 80 of 3,178 searches (2.5%) and 114 of 1,100 in `stop`, about as many as on the base. No
  proven mates that contradict each other.

`budget` has moved on since, to 94a56e0: its report, a comment and a script's name, no code. The branches may still change, so
the merged tree has to be timed again.

    cd build/merged; O=node+facts+replies+barren; R=node+-lent+facts+replies+barren+steps
    bash tools/reuse/games.sh build/out/m_ord.csv 300 3 base,$O,$O+carry,$O+carry1,$R,$R+carry,$R+carry1,$O+ "$(seq 17 20 997 | grep -v '^57$' | paste -sd,)" 3
    py -3.12 -X utf8 tools/reuse/less.py -p $O+carry:$O -p $R+carry:$R build/out/m_ord.csv build/out/m_wide.csv

## One board, two, three, or every failure

**No difference can be shown.** Over the four samples together, on top of `barren`, one board gives 0.875 and every failure
0.860; two and three give 0.853 and 0.846. The best of the four changes from sample to sample. Every interval of `carry` against
`carry1` holds 1.

On top of `barren`:

| Sample | At most 1 board | 2 | 3 | Every failure | Every failure against 1 board |
| --- | --- | --- | --- | --- | --- |
| `ord` | 0.837 [0.755, 0.920] 0.992 | 0.889 [0.793, 0.955] 0.987 | 0.842 [0.756, 0.933] 0.987 | 0.843 [0.761, 0.931] 0.985 | 1.007 [0.976, 1.062] 0.999 |
| `wide` | 0.770 [0.618, 1.001] 0.991 | 0.772 [0.623, 0.998] 0.990 | 0.768 [0.624, 0.981] 0.983 | 0.799 [0.675, 0.982] 0.989 | 1.038 [0.940, 1.165] 1.000 |
| `stop` | 0.892 [0.806, 0.988] 0.974 | 0.862 [0.784, 0.935] 0.969 | 0.854 [0.778, 0.929] 0.971 | 0.869 [0.781, 0.963] 0.972 | 0.974 [0.880, 1.095] 0.995 |
| `mix` | 0.892 [0.828, 0.960] 0.994 | 0.880 [0.797, 0.964] 0.989 | 0.885 [0.798, 0.973] 0.993 | 0.872 [0.786, 0.958] 0.992 | 0.977 [0.948, 1.004] 0.999 |
| all four, 154 games | 0.875 [0.807, 0.945] 0.990 | 0.853 [0.794, 0.910] 0.986 | 0.846 [0.787, 0.904] 0.985 | 0.860 [0.796, 0.930] 0.985 | 0.983 [0.909, 1.071] 0.998 |

With `barren` off, over the base:

| Sample | At most 1 board | 2 | 3 | Every failure | Every failure against 1 board |
| --- | --- | --- | --- | --- | --- |
| `ord` | 0.774 [0.688, 0.921] 0.992 | 0.787 [0.692, 0.931] 0.987 | 0.786 [0.691, 0.929] 0.986 | 0.788 [0.703, 0.924] 0.988 | 1.018 [0.981, 1.081] 1.000 |
| `wide` | 0.757 [0.599, 0.999] 0.991 | 0.774 [0.619, 1.018] 0.991 | 0.770 [0.613, 1.009] 0.989 | 0.769 [0.628, 0.983] 0.991 | 1.015 [0.920, 1.130] 0.999 |
| `stop` | 0.867 [0.748, 0.993] 0.973 | 0.889 [0.768, 1.016] 0.965 | 0.837 [0.720, 0.964] 0.972 | 0.842 [0.714, 0.984] 0.965 | 0.971 [0.852, 1.111] 0.996 |
| `mix` | 0.904 [0.848, 0.967] 0.994 | 0.885 [0.821, 0.957] 0.988 | 0.887 [0.820, 0.962] 0.989 | 0.887 [0.810, 0.968] 0.993 | 0.980 [0.949, 1.008] 1.002 |
| all four | 0.861 [0.759, 0.972] 0.989 | 0.880 [0.780, 0.987] 0.984 | 0.835 [0.735, 0.947] 0.985 | 0.841 [0.733, 0.964] 0.986 | 0.976 [0.865, 1.096] 1.000 |

Only positions of 200 boards or more, on top of `barren`. This is where the first round had 0.279 for one board against 0.328
for every failure:

| Sample | At most 1 board | Every failure | Every failure against 1 board |
| --- | --- | --- | --- |
| `ord`, 372 positions | 0.793 [0.658, 0.928] 0.986 | 0.779 [0.643, 0.919] 0.970 | 0.983 [0.951, 1.010] 0.993 |
| `wide`, 60 | 0.668 [0.492, 0.971] 0.962 | 0.713 [0.571, 0.963] 0.963 | 1.068 [0.920, 1.282] 0.985 |
| `stop`, 176 | 0.937 [0.814, 1.083] 0.958 | 0.870 [0.752, 1.012] 0.927 | 0.929 [0.785, 1.111] 0.989 |
| `mix`, 147 | 0.831 [0.747, 0.944] 0.973 | 0.796 [0.695, 0.938] 0.968 | 0.957 [0.923, 1.000] 0.994 |
| all four, 741 | 0.879 [0.781, 0.998] 0.977 | 0.836 [0.741, 0.947] 0.966 | 0.952 [0.839, 1.084] 0.992 |

So the first round's difference isn't there in this build. Here a one-board failure is struck out of the first box under both
switches, and the jumps' scores are shared after that, which is what the first round's builds did not do (see "Why knowing more
can cost more"). I did not prove that this is the reason.

I would take `carry`, every failure. It is never worse by an amount that can be shown, and its middle figure is a little better
on fresh games, on the stop games and on human positions (0.990 [0.974, 1.006] against `carry1`, 905 positions). `carry1` would
need about a dozen lines less.

    py -3.12 -X utf8 tools/reuse/less.py -p carry+barren:barren -p carry+barren:carry1+barren build/out/f_{ord,wide,mix,stop}.csv      # -w 200:100000 for the last table

## How much is known already, and from where

Searches that carry nothing note every line they find (`carry0`, with `barren` on). 214,780 generators of `ord`, `wide` and
`stop`, 462,527 lines found. The share of them that was known before:

| Boards | Lines a generator | From the sibling before* | From earlier in this search | From the last search of the game | From either of the last two |
| --- | --- | --- | --- | --- | --- |
| under 50 | 0.8 | 62% [55, 67] | 80% [76, 82] | 50% [45, 55] | 87% [84, 89] |
| 50 to 99 | 1.3 | 86% [81, 90] | 91% [88, 94] | 51% [41, 59] | 94% [91, 96] |
| 100 to 199 | 2.3 | 92% [88, 94] | 94% [92, 96] | 59% [49, 67] | 96% [94, 98] |
| 200 or more | 4.9 | 95% [93, 97] | 95% [92, 97] | 58% [51, 63] | 97% [95, 99] |
| all | 2.2 | 90% [87, 92] | 93% [90, 94] | 56% [51, 61] | 95% [93, 97] |

*Of the lines found by generators that have a sibling before them. "Sibling" is the generator of the same parent's turn before.

By sample, all widths: sibling 88, 94 and 90%, earlier in the search 88, 96 and 95%, either of the last two 91, 98 and 97%
(`ord`, `wide`, `stop`).

**What each source is worth, in cycles** (over `barren`, every failure, 2 repeats):

| Sample | The sibling's lines only | This search's lines | And the last search's too | This search over sibling only | The last search on top |
| --- | --- | --- | --- | --- | --- |
| `ord` | 0.886 [0.808, 0.957] 0.993 | 0.824 [0.744, 0.924] 0.983 | 0.845 [0.765, 0.940] 0.986 | 0.930 [0.886, 0.971] 0.989 | 1.026 [1.004, 1.048] 1.003 |
| `wide` | 0.897 [0.833, 0.987] 0.984 | 0.801 [0.683, 0.971] 0.977 | 0.800 [0.677, 0.975] 0.985 | 0.892 [0.784, 0.987] 0.990 | 0.999 [0.983, 1.015] 1.001 |
| `stop` | 0.957 [0.878, 1.062] 0.982 | 0.984 [0.887, 1.109] 0.973 | 0.866 [0.778, 0.958] 0.970 | 1.028 [0.982, 1.079] 0.990 | 0.880 [0.799, 0.956] 0.999 |
| all three | 0.942 [0.879, 1.020] 0.989 | 0.946 [0.867, 1.042] 0.979 | 0.857 [0.790, 0.929] 0.981 | 1.004 [0.962, 1.052] 0.990 | 0.906 [0.839, 0.966] 1.001 |

By width:

| Boards | Sample | The sibling's lines only | This search's lines | And the last search's too |
| --- | --- | --- | --- | --- |
| under 50 | `ord`, `wide` | 0.967 [0.929, 0.990] 0.991 | 0.961 [0.936, 0.980] 0.983 | 0.958 [0.934, 0.977] 0.985 |
| | `stop` | 0.983 [0.942, 1.005] 0.987 | 0.968 [0.932, 1.000] 0.980 | 0.968 [0.933, 1.003] 0.977 |
| 50 to 99 | `ord`, `wide` | 0.942 [0.906, 0.978] 0.990 | 0.917 [0.878, 0.963] 0.984 | 0.907 [0.857, 0.962] 0.995 |
| | `stop` | 0.900 [0.755, 0.992] 0.971 | 0.857 [0.698, 0.958] 0.956 | 0.735 [0.526, 0.939] 0.955 |
| 100 to 199 | `ord`, `wide` | 0.882 [0.760, 0.981] 0.991 | 0.872 [0.743, 0.981] 0.984 | 0.912 [0.829, 0.994] 0.996 |
| | `stop` | 0.934 [0.858, 0.986] 0.982 | 0.910 [0.831, 0.967] 0.968 | 0.905 [0.838, 0.956] 0.976 |
| 200 or more | `ord`, `wide` | 0.871 [0.771, 0.987] 0.996 | 0.740 [0.639, 0.869] 0.974 | 0.746 [0.645, 0.882] 0.970 |
| | `stop` | 0.985 [0.839, 1.183] 0.970 | 1.068 [0.888, 1.301] 0.964 | 0.867 [0.743, 1.010] 0.954 |

What that says:

- Nearly everything a generator learns about lost royals has been learned before, and mostly by the sibling just before it. The
  wider the position, the more so. Within one search each line is found about thirteen times on average.
- The sibling alone gives a half to two thirds of the saving in ordinary and wide games. The rest comes from earlier in the same
  search.
- The last search of the game knew more than half of it, but once a few generators have run, this search knows most of it
  itself. In ordinary and wide games it adds nothing (the median search pays up to 0.3% for the larger store). In the stop games
  it saved 12% on top, in a few positions: a search starts with nothing known, and there its first generators already run out of
  budget.
- So carrying failures between turns of the game, the owner's question, pays only in the rare games where generators run out. It
  costs about 20 lines of code.

    bash tools/reuse/failures.sh build/out/known_ord 3 known 300 ord;  py -3.12 -X utf8 tools/reuse/known.py build/out/known_*/known.*.txt      # and wide, stop
    bash tools/reuse/failures.sh build/out/worth_ord 3 worth 300 2 barren ord
    py -3.12 -X utf8 tools/reuse/less.py -p sibling:none -p tree:none -p all:none -p tree:sibling -p all:tree build/out/worth_*/worth.*.txt     # -w for a width

## Why knowing more can cost more

**The reason is the bound, not the failures and not the split rule as such.** A jump has two halves, on two boards, taken
together or not at all. The generator shares a jump's score between its halves so that each board's best option is a fair bound.
The first round's builds shared once, over all options, before a carried failure was read. The failures then took away exactly
the options that had set the shares. What was left had bounds that no turn could reach: many boards each had a jump's half at
the top whose other half was gone or lost. The search had to forbid those halves one by one, in every combination, before it
came to a turn. The more was known at the start, the more shares were wrong.

**The cure**: read the failures first, strike out and narrow the first box, and share the jumps' scores by what is left. That is
how `carry` and `carry1` are built. It isn't a patch: it is the same step in its right place.

To see it apart from everything else I replayed the generators of real searches, each with its own scorer, budget and store,
under one variant after another (`tools/reuse/split_trials.py` says how; it needs a copy, because the variants are not in this
tree):

| Variant | `ord`, 117,253 generators: boxes, cycles | `wide`, 18,508 | `stop`, 78,191 |
| --- | --- | --- | --- |
| **shared after the strikes (as built)** | 0.94 M, 1 | 0.70 M, 1 | 3.35 M, 1 |
| shared before, as in the first round | 1.21 M, 1.005 | 0.85 M, 1.025 | 5.42 M, 1.056 |
| as built, split by the generator's own failures first | 0.92 M, 0.970 | 1.16 M, 1.136 | 4.54 M, 1.033 |
| as built, split by the failure violated most often so far | 1.06 M, 0.983 | 1.36 M, 1.189 | 4.70 M, 1.040 |
| as built, split by the first one violated | 0.86 M, 0.975 | 1.17 M, 1.188 | 7.08 M, 1.124 |
| nothing carried | 2.46 M | 2.02 M | 9.23 M |

- **The cure works, but it is worth little on the whole**: 0.5, 2.5 and 5.6% of these generators' cycles. In the stop games 207
  generators took more than twice as many nodes without it, and one took less than half.
- **"Split only by failures this position has shown to matter" is a clear negative.** Own failures first, and the most often
  violated first (the idea of weights on what fails: Boussemart and others, 2004), save 2 to 3% on ordinary games and lose 14
  and 19% on wide ones. The rule that was there already is the best of the four where it matters: the violated failure that
  costs the bound most, and among equals the one with the fewest options left.
- **A second cure, `pairs`**, works on the bound during the search: a board whose best option is a jump's half that the other
  board won't match is charged the cheapest way it really has out (Cooper and Schiex, 2004, for costs moved along pairs; Kuhn,
  1955). Alone, over `barren`, it saves 9%: 0.913 [0.857, 0.962], median 1.006, 154 games. On top of `carry` 1%: 0.986 [0.960,
  1.013], median 1.002. So `carry` has most of what it could save. It is built, off, and not in "all". I would leave it out.
- Tried and dropped: sharing again during a long search (1.04, 1.17 and 0.93 of the cycles, a coin toss), and sweeps that shift
  scores along jumps before the first box (nothing).

**What is left of the tail.** Whole searches that took more than twice the cycles of `barren` alone: with `carry` 1 of 3,178
(`ord`, `wide`, `mix`) and 6 of 1,100 (`stop`), with `carry1` 1 and 7. Taken together the losers lost 48 G cycles and the
winners won 163 G in the stop games with `carry`, 63 and 157 with `carry1`; 7 and 69, 7 and 72 in the other three samples. Two
kinds remain:

- Game 926, turn 13, with `carry1`: no generator runs out of budget any more, so `barren` never starts, and each costs its whole
  share: 23.9 G cycles against 6.3 G. With every failure it is 4.9 G. Two savings get in each other's way.
- Game 963, turn 19 (254 boards), with `carry`: 674,346 boxes, against 179,843 with nothing carried and 56,563 with one-board
  failures. The splits there are by jumps, by what a new timeline needs and by counts, not by failures. I have no cure for that
  one.

    bash tools/reuse/failures.sh build/out/boxes_963 1 boxes 300 barren,carry+barren,carry1+barren 963

## What changes in the answers

The set of legal turns never changes: check (d). Three things do, and all three were free before:

1. **The order of turns of equal score.** The generator promises an order by score, and no more.
2. **Where a generator runs out of budget.** Knowing more, it gets further, or stops elsewhere.
3. **What follows from the two.** Quiescence takes the first eight capture turns, so an equal turn can come in for another. The
   search reduces and prunes by a turn's place in the list. And 300 nodes end elsewhere.

How often a search of 300 nodes ends otherwise, against the same set without the switch:

| Sample | Searches | `carry`: another value | another turn | `carry1`: another value | another turn | the base twice |
| --- | --- | --- | --- | --- | --- | --- |
| `ord`, `wide`, `mix` | 3,178 | 75 (2.4%) | 70 (2.2%) | 71 (2.2%) | 58 (1.8%) | 0 |
| of these with 200 boards or more | 576 | 39 (6.8%) | 34 (5.9%) | 38 (6.6%) | 28 (4.9%) | 0 |
| `stop` | 1,100 | 123 (11.2%) | 119 (10.8%) | 120 (10.9%) | 114 (10.4%) | 0 |
| human positions | 905 | 6 (0.7%) | 5 (0.6%) | 5 (0.6%) | 4 (0.4%) | 0 |

The values go up as often as down: 40 and 34, 58 and 63. The median difference is 49 and 83 points. At q-nodes: of 2,621
positions with more than eight capture turns, 117 had another eighth (`eight`).

Whole self-play games: 13 of 50 get another record with `carry`, 11 with `carry1`, on `barren` or not.

**Mates.** No set proves a mate that another set's proof denies, in 5,183 searches. In one of them (game 712, turn 29, 270
boards) the base finds a mate in one inside its 300 nodes and the carrying sets don't: the root's turns come in another order,
and the node limit ends the first iteration sooner. That can go the other way as well. A search that ends with no claim at all
(a value of 32,000 without a bound) is as rare as before: 30 of 5,183 under the base, 31 under `carry`, 29 under `carry1`.

**Proven claims.** 3,618 of the 5,183 searches end with a proven claim under the base and under `carry`. In 522 the claim is an
exact value, and it is the same value in all 522. In 72 of the others the two are different lower bounds ("worth at least"),
which contradict nothing. With `carry1` it is the same: 522 of 522.

**Matches.** 300 nodes a turn for both sides, both colours from each start, in the scratch merge: R with `carry` against R.

| Starts | Games | Won, lost, no winner | Elo of `carry` | Starts won by one side | Pairs that look like one game played twice | Processor time a turn |
| --- | --- | --- | --- | --- | --- | --- |
| the self-play tool's, seed 777101, 1 to 1,500 | 3,000 | 844, 834, 1,322 | +1 [-1, +3] | 40 and 35 | 1,069 of 1,500 | 15.9 and 16.9 ms |
| recorded games, from the first turn with 100 boards | 966 | 140, 136, 690 | +1 [-1, +4] | 7 and 3 | 339 of 483 | 22.3 and 24.9 ms |

So the other answers cost nothing that can be seen. (The interval is from resampling the starts. In most pairs no search
answered otherwise.) In two of the 3,966 games a side found no turn at all, once with `carry` and once without. I asked ten sets
about both positions with new searches, the base among them: none finds a turn there. That is the positions, not the switch.

    cd build/merged; R=node+-lent+facts+replies+barren+steps
    bash tools/reuse/match.sh build/out/match_tool.txt $R+carry $R 300 300 777101 1:1500 3; py -3.12 -X utf8 tools/reuse/matchsum.py build/out/match_tool.txt
    for i in 0 1 2; do build/engine/fractal-match.exe $R+carry $R 300 300 wide 100 3 $i S/runs_v6/lean_20k/part*.txt > build/out/match_wide.$i.txt & done; wait

## For the merge

**Tried.** `node`, `facts`, `replies` and `budget`, in that order, into this branch, in the scratch copy `build/merged` (branch
`trial`; its last commit is a working merge of all five). What conflicts, and how I settled it:

- `engine/src/hypercuboid.cpp`, with `node` only, six places. The includes and the members: both sides' lines. The head of
  `start_best_first`: `node`'s signature with `extras`; first `carried_ = extras.failures;`, then `node`'s `build(...)`. After
  the scores: `leveled_ = false;` alone, and `node`'s early call of `level_jumps()` goes, because this branch calls it further
  down. `level_jumps(const Box& box)`: this branch's head, `node`'s first three lines (`leveled_ = true`, the copy into
  `true_scores_`), and no `full_box()`/`propagate()` inside: the caller has narrowed the box. `TurnGenerator`'s constructor:
  `node`'s line.
- `src/search.cpp`: in `run()` both sides' lines (with `replies`). In `generator_extras()` `budget`'s block in the place of the
  one `barren` line, the others stay.
- `include/fractal/search.hpp` (`replies`), `CMakeLists.txt`, `tools/reuse/README.md` (all four): both sides' lines.
  `reuse.hpp`: a comment.
- Scripts of one name: `lines.sh` (mine and `replies`'), `builds.py` (`node`, `facts`). `budget` has renamed its `match.sh`.

**Files and functions touched.** `engine/src/hypercuboid.cpp`: `start_best_first`, `start_asking` (new), `capture_region` and
`slot_nogoods` (one line each), `start_causes` (two lines at its end), `learn` split into `store_cause` and `order_axes`,
`learn_slot` (returns whether the capture names one place; stores through `store_slot`), `level_jumps(const Box&)`,
`cost_of_pairs` (new, `pairs` only) and one line in `step_causes_timed`, the section "failures carried from one generator to the
next", `FailureProbe` after the class, `TurnGenerator`'s constructor. `src/search.cpp`: `run`, `clear_heuristics`,
`generator_extras`, `carried_boards` (new). `include/fractal/search.hpp`: `failures_`, `failures_rules_`, `failures()`.
`reuse.hpp`: `parse`. `CMakeLists.txt`: one program.

**What must hold**

1. `keep_line()` is called wherever a capture is learned: `capture_region()`, and `slot_nogoods()` when `learn_slot()` says yes.
   Miss one and nothing breaks, but less is carried.
2. `read_failures()` stays the last step of `start_causes()`: it needs the tables of causes empty and `build_links()` done.
3. While carrying, `level_jumps()` comes after the strikes and `narrow()`. Before them the box search explodes again.
4. The stores belong to the `Search`, one for each side to move. `lent` may lend `Hyper`'s tables between generators, never
   these. `Hyper`'s own new tables (`lines_`, `changing_`, `playing_`, `struck_`, `creations_`, `landings_` and so on) are
   filled before each use and may be lent.
5. With `floor` a generator leaves options out. A line is asked over the options that are there, and what it rules out of them
   is ruled out; what it learns is a real capture after a real turn. So `carry` needs no care about `floored()`, unlike a store
   of options.
6. A node cut by a reply builds no generator. That loses nothing: the store is the search's.
7. A new way to change the rules or the game between two runs must go through `clear_heuristics()` or the ruleset check in
   `run()`. Forgetting it is not wrong, only wasteful: a line that doesn't hold says nothing.
8. `barren` counts empty stops, and a generator that finds a turn sets the count back. With `carry` more of them do, so in
   single searches the two get in each other's way (917/16 above, 926/13). On the whole they don't: `barren` over the base 0.471
   [0.393, 0.577] in the stop games, over `carry` 0.486 [0.410, 0.592]; `ord` and `wide` 0.798 and 0.843. `steps` helps on top
   of `carry` as well: R over O, both with `carry`, 0.764 [0.637, 0.905] in the stop games. The first round found that `carry`
   must not go in without `barren`. In this build it may: over the base alone 0.781 [0.702, 0.903] and 0.842 [0.714, 0.984]. Not
   tried: a short generator that finds a turn setting the count back by one and not to nothing.
9. Neither switch is in the transposition table's tag. Give each set its own engine, as the tools here do.
10. To go into Fractal itself: `hypercuboid.cpp` is a copied file there and needs its header line and a row in `PROVENANCE.md`;
    `failures.hpp` needs a row under "Fractal's own files"; the tests named above have to be changed on purpose, or the switch
    left off.

**Then run again:** `REUSE=node+facts+replies+barren bash tools/reuse/failures.sh build/out/rule_mix 3 rule 300 6 20 mix` and
the same with `turns 300 13 1000 mix`. The searches they watch run under what `REUSE` names, with `carry` and `barren` added.

## What is not shown, and what would make it wrong

- **Strength at equal time.** The matches are at equal nodes, of one seed, on top of the other four. What the saved time is
  worth in play is not measured; it sits in few searches.
- **The real merge.** The figures on top of the other four, and the matches, are from my scratch merge.
- **Other budgets.** Everything is at 300 nodes a turn. At 3,000 I would expect a larger store and less from the last search.
  Not measured.
- **The gain rests on few searches.** Three games hold half to three quarters of it, and the median search gains 1 to 3% in
  self-play. A new sample can give a figure well outside these intervals: they come from resampling the games that are in them.
- **`ord` holds five of the twenty kinds of game.** `mix` has nineteen, but no game in which a generator runs out of budget.
- **`stop` was chosen by what happens in it**, so its figures are no estimate for games in general.
- **The machine was shared.** The same set twice differs by up to 2% in a sum (0.982 to 1.016) and half a percent in the median.
  A gain of 1% in the median is at that edge.
- **The rule check rests on the shipped generator.** If it leaves out a legal turn, a line that wrongly rules that turn out
  would pass. The 3,433 positions of 25,169 where it found no turn within 60,000 nodes were left out: mates, and the hardest
  ones.
- **Other rules.** Nothing is carried under other readings of the four rules, and the checks saw only the games' own rules.
- **Lines about creation orders are rare**: 3,060 of the 54,863 lines that held. Clause 5 is tested less than the others, though
  each part was caught.
- **Game 963, turn 19** still explodes with every failure.

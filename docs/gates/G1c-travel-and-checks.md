# G1c: boards that no piece moves from (the travel fix), and checks at the root

Built on 1 January 2027 on the branch `phase-1c-travel-fix`, cut from `phase-1c-search` at `2a4c0c1`. That branch had just taken in moves that make a new timeline last ([G1c-turn-order.md](G1c-turn-order.md), "the new order" below; the one before it is "the old order"). Two kinds of board that a turn moves no piece from now score as a neutral quiet move in place of 0. This is **on by default**. `docs/SPEC.md` and `docs/DECISIONS.md` are unchanged; the words that it departs from are listed near the end.

## Result

- **The travel fix is in the default order.** On top of the new order, and against it, its two parts gained +27 Elo (+7 to +46, 301 pairs) at 300 nodes a turn. A form with a third part, left out here, gained +15 (+5 to +26, 893 pairs) there and +26 (+3 to +48, 230 pairs) at 3,000.
- **It saves nodes:** the search reaches the same depth with 84% of them at depth 2 (78 to 92) and 88% at depth 3 (83 to 93), and chooses the same turn at 304 of 305 positions.
- **Checks at the root are not in.** They gained on the old order and lost 41 Elo (21 to 60) on the new one.
- **The part that was dropped is the one that finds mates.** Of the 12 mates in one that the new order misses, it finds 4 and the two parts built here find none. The mate check at the root, ruled on 1 January and built on a branch of its own, not merged yet, is meant to find them all ("NM16").
- **NM16's self-play clause:** still not met, by 2 games of 1,000, as on the new order alone. 854 end in a verdict (857 there) and 144 at the cap (141), with no fault. `docs/MEASUREMENTS.md`, entry 31.
- **NM16's mates in one:** 463 of 475 found, 12 missed and none false. The search claims the same as the new order alone at every one of the 15,371 positions.
- **Four pins moved,** each recorded again on purpose by its own command. Every check that holds an earlier search holds it still.
- **None of this is a test under §12.3.** The net knows only material, the searches were short, and the match program is a scratch one.

## What was asked, and how it was read

On 31 December 2026 the owner asked: "Should we give a bonus to moves that check on top of captures and other such stuff?" The answer proposed two changes to the order, and the owner chose "Build both: Travel fix plus root checks, on a new branch, then a match". Both were built behind switches, off, and played on the old order and on the new one. That work is the local branch `phase-1c-travel-and-checks` (`a1d99b0`), whose copy of this report defines everything that was tried there.

It asked for two rulings. On 1 January, after the new order had been committed and while it was being merged, the owner chose "Add travel fix: Once the new order is committed, add landing and optional there; root checks stay out". This was read as:

- **ruling 1 (a) of that report:** the landing and optional parts go in, on by default, and the skipping part is left out;
- **ruling 2 (a):** root checks are left out.

"On by default" is the session's reading. Ruling 1 (a) said "turn on", and the choice beside it was to "keep the travel fix, still switched off". Two defaults in `include/fractal/search.hpp` turn it off again, and the pins are then recorded again.

## The rule

`include/fractal/search.hpp`, "Neutral boards", has the definition. The neutral score is that of a quiet move on a mandatory board that is no killer's and has no history: 1 + `history_max`, or 1 with killers and history off.

| Switch | What scores it, in place of 0 |
| --- | --- |
| `SearchOptions::neutral_landing` | The mandatory board that a jump lands on, which the jump plays as well |
| `SearchOptions::neutral_optional` | An optional board left alone, or landed on by a jump |

- **Why.** Without it a turn's sum grows with the number of boards it moves a piece from. So one jump that plays two mandatory boards sorted below any two quiet moves. And "take a pawn on an optional board, and make any quiet move on the mandatory one" sorted above "take the queen on the mandatory board".
- **Leaving a mandatory board stays at 0.** §5.3 asks that it score "no higher than that board's lowest quiet move". The third part, `neutral_skip` on the first branch, went against that and gained no strength beside the other two: +2 (−10 to +14). It does find mates that they don't ("NM16").
- **What it can't change:** which turns are legal, any proof, the set of candidates below the root, any sub-move's rank for board-rank pruning, and quiescence's own order. Below the root an order also decides which turns a late-move cap or a reduction reaches, as it did before.
- **Where it is off:** in `plain()`, under `--heuristics off`, and for the self-play tool's openings, so that NM16's games start where they always did. Both switches are in the table's tag, and `fractal-searchcheck` and `fractal-evalshare` take their names in `--switches`.

## The same search as the one matched

The matches were played on a scratch copy of the first branch with the new order's working files merged in. This code was cut down from that branch for this tree and then held to that copy with `fractal-searchcheck`. Each row's two figures were printed by the two programs.

| Settings, with the new order and all eight devices on | This code | The copy that played |
| --- | --- | --- |
| Both parts, CI's line, test net 1 | 4119154859968500184 | the same |
| Landing alone, the same line | 9846794223231745971 | the same |
| Optional alone, the same line | 11528818123568673175 | the same |
| Both parts, depth 3, 3,000 nodes, every 60th position, the bootstrap net | 2429528385483367825 | the same |
| Neither part, CI's line | 17574165252261498463 | the new order's pin |

**The match was replayed in part on this code:** the first 28 of its 301 pairs, with ten times the clock. 52 of the 56 games equal the recorded ones in every column but the times. The clock had stopped the other four on the busy machine of that night, and here they ran to their ends.

## What it gains

Each opening is a turn start 4 to 14 turns into a t0database start game, and is played twice with the colours exchanged; the pair is the unit. One thread; the generator and the detector may each spend 5,000 nodes, on both sides. A game ends at a mate or stalemate that the search proves, or as a draw at 200 turns, at 150 boards, or when its share of the test's own clock runs out (60 s at 300 nodes a turn, 150 s at 3,000). Nothing is decided on a score. A setting that plays itself scores exactly level in every pair (36 of 36).

| Change | Nodes a turn | Pairs | Won, lost, drawn | Elo (95% interval) | Ended in mate | Timelines at the end |
| --- | ---: | ---: | --- | ---: | ---: | ---: |
| *Added to the old order (`phase-1c-search` at `f688099`)* | | | | | | |
| Both | 300 | 200 | 81, 47, 272 | **+30** (+14 to +46) | 32% | 30 |
| Root checks alone | 300 | 200 | 72, 44, 284 | **+24** (+11 to +38) | 29% | 30 |
| Travel fix alone, all three parts | 300 | 200 | 52, 54, 294 | **−2** (−15 to +12) | 26% | 32 |
| *Added to the new order* | | | | | | |
| Both | 300 | 300 | 126, 199, 275 | **−42** (−61 to −24) | 54% | 10 |
| Both, stopped early | 3,000 | 19 | 7, 18, 13 | **−104** (−181 to −35) | 66% | 9 |
| Root checks alone | 300 | 300 | 130, 200, 270 | **−41** (−60 to −21) | 55% | 10 |
| Root checks, but none that start a timeline | 300 | 294 | 160, 193, 235 | **−20** (−37 to −2) | 60% | 7 |
| Travel fix alone, all three parts | 300 | 893 | 646, 567, 573 | **+15** (+5 to +26) | 68% | 5 |
| Travel fix alone, all three parts | 3,000 | 230 | 206, 172, 82 | **+26** (+3 to +48) | 82% | 7 |
| Travel fix alone, a net that seldom ties | 300 | 400 | 396, 309, 95 | **+38** (+19 to +57) | 88% | 6 |
| Its landing part alone | 300 | 300 | 206, 192, 202 | **+8** (−8 to +24) | 66% | 5 |
| Its skipping part alone | 300 | 300 | 197, 195, 208 | **+1** (−5 to +7) | 65% | 5 |
| Its optional part alone | 300 | 300 | 190, 193, 217 | **−2** (−17 to +13) | 64% | 5 |
| **Its landing and optional parts, as built here** | 300 | 301 | 237, 191, 174 | **+27** (+7 to +46) | 71% | 5 |
| All three parts, against landing and optional | 300 | 272 | 199, 196, 149 | **+2** (−10 to +14) | 73% | 5 |

- **"Won, lost, drawn"** counts games from the changed side's view.
- **Not every match ran its length.** "Both, stopped early" was stopped while clearly losing, to free the machine, so its figure is a sign and not a size. The travel fix at 3,000 nodes was to be 300 pairs and ended at its time limit; the last two rows were to be 600 each and were stopped at 301 and 272. Both changes on the old order at 3,000 nodes were stopped after 7 pairs, which say nothing.
- **The travel fix's 893 pairs** at 300 nodes are two matches from different starts: +16 over 293 and +15 over 600. The first was played by the scratch prototype that each part was tried in: 80 of 80 of its games, played again by the first branch's code, are the same turn for turn and node for node. The matches of single parts were played by that prototype too.
- **The net that seldom ties** is the bootstrap net with a random value between −30 and +30, where a pawn is 100, for each kind of piece on each square. The bootstrap net calls many turns equal, and then the first in the order is played; this match says that the gain does not come from that.
- **On the old order most games are draws at 150 boards,** with some 30 timelines, so that part of the table measures little but who mates before the cap.
- **Why root checks lose on the new order.** Its gain is that moves which make a new timeline wait. Many checks are such moves, and raising them brings the timelines back: those matches end with 10 on average, the travel fix's with 5. And a check is joined to every quiet move of the other boards, so a few of them fill what the root looks at first: of its first 50 turns, 75% hold a raised check when two boards must be played. Raising only the checks that start no timeline loses less, and still loses.
- **Both parts against all three.** On the same 301 openings the two gained +27 and all three +12 (−8 to +31). Played against each other they came out level.

## Nodes to a fixed depth

Nodes the search needed to finish the depth, against the same order without the change; under 100% is a saving, and brackets are 95% intervals. Human turn starts, the bootstrap net and the engine's own budgets, at positions that the order without the change finishes within 30,000 nodes at depth 2 or 40,000 at depth 3. A search that ran past that counts at the limit.

| Added to the old order | Depth 2, one board to play (188 positions) | Depth 3, one or two (123 positions) |
| --- | ---: | ---: |
| Travel fix, all three parts | 93% (88 to 97) | 91% (87 to 95) |
| Root checks | 96% (91 to 100) | 100% (99 to 100) |

| Added to the new order | Depth 2, one board to play (188 positions) | Depth 3, one or two (118 positions) |
| --- | ---: | ---: |
| Travel fix, all three parts | 84% (78 to 92) | 88% (83 to 93) |
| **Its landing and optional parts, as built here** | 84% (78 to 92) | 88% (83 to 93) |
| Root checks | 101% (99 to 103) | 100% (99 to 100) |

On the new order the two parts chose the same turn as the order without them at all 188 positions of depth 2 and at 116 of the 117 of depth 3 that both searches finished. So the nodes they save cost no answer there.

## NM16

**Self-play.** The 1,000 games were played on this tree from the same starts (`docs/MEASUREMENTS.md`, entry 31). 799 end in mate, 55 in stalemate, 135 at the turn cap, 9 at the board cap and 2 undecided; on the new order alone it was 816, 41, 134, 7 and 2. The two undecided games, 252 and 604, are others than that order's two. **The clause is not met, at 2 of 1,000,** and the travel fix moves it neither way. More games end in stalemate, and that is more than chance: 18 went from mate to stalemate and 4 back, most of the 18 in two small set-ups. Stalemate is a verdict, so the clause does not feel it; why it happens was not looked into.

**Mates in one, at depth one.** The search was asked at all 15,371 start positions and held to the list of entry 30, which does not depend on the search. It finds 463 of the 475, and claims the same as the new order alone at every position. **The clause is not met, at 12 of 475.**

**Which part finds mates.** The first branch's report put three of the hard mates below to the travel fix, and its ruling 1 advised dropping the skipping part without saying what that costs. Each part was asked at the 12 mates that the new order misses:

| Added to the new order | Found, of the 12 |
| --- | --- |
| Landing; optional; both, as built here | none |
| Skipping alone | 4: t0db-0047 turn 49, 0053 turn 43, 0588 turn 46, 0651 turn 31 |
| All three parts | 3: the same but for 0651 |

The first three are the mates that the old order found and the new one lost. The skipping part raises only turns that leave a board which would otherwise have to be played, by bringing the present back. **The mate check at the root is the better way to them:** it is ruled ([search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md), ruling 2), another session has built it on `phase-1c-mate-check` (`2f67060`), and with the new order the prototype of it found all 475.

**The hard mates, under every order tried.** Of 518 positions known to hold a mate in one, the old order or the new one misses 38 with the engine's own budgets. Those were asked again on the scratch copy, under all the orders. 31 were done when the run was stopped, and the dearest were left.

| Order | Mates found, of 31 | Time, all 31 |
| --- | ---: | ---: |
| The old order | 6 | 1,816 s |
| - with the travel fix | 10 | 3,896 s |
| - with root checks | 21 | 3,253 s |
| - with both | 24 | 2,174 s |
| The new order | 14 | 286 s |
| - with the travel fix | 17 | 302 s |
| - with root checks | 23 | 1,195 s |
| - with both | 25 | 1,466 s |

- **Every mate claimed is one,** by the project's own check of the turn.
- **The travel fix,** here with all three parts, finds three more on the new order and loses none of these.
- **Root checks** find the most and still lose games: what helps with a mate in one gets in the way of every other move. A scan of the root's single travelling moves finds such mates without touching the order, for about 0.1 ms a root (`ideas-2026-12-31-measured.md`), and looks the better way.

## Pins

Each moved for the one reason that the default order changed, and each was recorded by its own command.

| Pin | Before | Now | Recorded by |
| --- | --- | --- | --- |
| The bench's signature, `tools/inventory/bench-signature.txt` | 10568871550704628884 | 8050456387791927434 | `tools/check_bench.py --record`; then "as pinned" on the widest path and on the scalar path |
| The self-play slice, `tools/inventory/selfplay-slice.txt` | 16585615163827489940; 33 verdicts, 7 at the cap, none undecided | 16925465164101564386; the same ends | `tools/check_selfplay.py --record`, 94 s for this and the next |
| The short run, `tools/inventory/selfplay-slice-short.txt` | 4888703055693764955; 19 verdicts, 21 at the cap | 15247912593132882981; 18 verdicts, 22 at the cap | the same run |
| The search check's default line, three times in `.github/workflows/ci.yml` | 17574165252261498463 | 4119154859968500184 | the line itself, "findings: 0" |

The other three lines of the search check did not move: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`) and 15845254965699778106 (`--heuristics off`). No pin of the rules engine moved, and no copied file changed.

**The test inventories** gain the new suite's 9 cases and one of the heuristics' suite: Fractal's suite has 556 cases where it had 546. The five were recorded again by `tools/run_tests.py --write-inventory`, each with the options its CI job runs it with. The first scalar half runs the new suite, and both thread jobs leave it out, since it starts no thread (`G1c-driver.md`, ruling 37).

## Tests

**A suite of its own,** `tests/test_search_neutral.cpp`, 9 cases, about 8 s:

- **The switches:** on by default; off in `plain()` and under `set_heuristics(false)`; each in the table's tag, so that a bound table refuses a search with one changed.
- **The scores:** every option of every playable board at 125 positions, under the four settings, with the new order off and on, with history, with killers and with neither, at the root's role and below it. Two worked positions, one for each part.
- **The turns:** under every setting the same set of turns, each sum read back and in order (106,800 turns), and never across the zero that the candidate set stops at. No sub-move's rank changes.
- **The search:** the root's turns in its scorer's order (816 searches). In a search that deepens, with history and killers as they stand: 82 roots, 1,766 nodes below the root and 680 of quiescence's nodes in check, each kind with nodes whose turns the switches change.
- **NM15:** 151 roots equal to plain minimax and 46,561 claims true, with both parts and the new order on.

**The older suites.** The option, tag and tool cases list the two switches. The heuristics' suite has a new case that holds every node of the search with the whole order and all eight devices on. Its first form was two more rows of the honesty sweep, and they held nothing new: few of the sweep's positions have two boards to play. So the case takes the positions where the neutral boards change the turns, and fails if they stop doing so. Every other row and digest is made with the two switches off, as it was recorded.

**Planted faults.** 23 faults were planted one at a time in scratch copies of `src/search.cpp`. 22 fail a case. The other recorded an optional board's neutral score among the scores that board-rank pruning ranks by. It can't change a rank: every capture on such a board scores above it, and every quiet move below 0.

## What the spec says now

Turning this on by default departs from the words of `docs/SPEC.md` in two rows of §5.3's table, beside those that `G1c-turn-order.md` lists. The decision is provisional [NT3]. This is the proposal for the next revision.

| Where | What it says | What it would say |
| --- | --- | --- |
| §5.3, "Leaving an optional board" | Zero: above every quiet move on that board | The score of a quiet move with no history: above every quiet move on that board, and no lower than an ordinary quiet move elsewhere |
| §5.3, "The arrival half of a jump" | Zero: a jump is scored once, on the board it leaves | The same score, for the board that the jump plays by landing on it |

## Checks

All on this desktop (Ryzen 9 9900X, Windows 11, MSYS2 ucrt64 g++ 16.2.0, Release, warnings as errors) on 1 January 2027, with other sessions' programs beside them. The code is that of `c0886b4` and this change: what `phase-1c-search` took in after that commit is documents alone.

| Command | What it printed |
| --- | --- |
| `cmake --build build/engine` | No warning |
| `tools/run_tests.py`, the copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| `tools/run_tests.py`, Fractal's suite, in the run that recorded its inventory | "total 556 0 0" |
| The same, CI's four divisions of it | "475 0 81", "81 0 475", "147 0 409", "214 0 342", each recording its inventory |
| `tools/check_inventory_split.py`, both of CI's lines | "28 suites and 556 cases of fractal-tests.tsv, each in exactly one half or named as left out", twice |
| `tools/check_provenance.py` | "221 copied files; 171 unchanged, 50 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "0 match(es) to settle, 3 waived" (the three that were there) |
| `tools/check_search_calls.py` | "20 search sources, 0 findings" |
| `tools/check_bench.py`, on the widest path and with `FRACTAL_SIMD=scalar` | "the signature is 8050456387791927434, as pinned", twice |
| `fractal-searchcheck`, CI's four lines | "checksum as expected" and "findings: 0" at each |
| The tools' own tests | "Ran 193 tests", "OK" |
| `oracles/harness.py verify --tracked-only` | Exit 0 |
| `oracles/harness.py gate --tier commit --tracked-only` | "oracle layer [commit]: ok", "SMOKE TEST - PASSED", "0 declined" |

- **`--tracked-only`,** as CI runs both: this worktree holds an untracked folder of an indexing tool, `graft/`, which the boundary check would report.
- **A thread test under load.** `threads_node_clock` failed in one of the timing runs below, while other programs filled the machine. Run 60 times on each tree under that load, it failed 26 times on `c0886b4` and 28 times on this one. It is one of the cases that `G1c-turn-order.md` names as failing now and then on a busy machine. It passed in every run of the table above.
- **Not run:** the nightly tier and `fractal-legality --verify`, since no copied file changed; the long cases; anything under a sanitiser; and CI.

## What this does not show

- **Strength with a trained net.** Every game used the bootstrap net, which knows only material, or that net with noise.
- **Play on the clock,** or at more than 3,000 nodes a turn.
- **A test by §12.3's rules.** The runner of NM7 does not exist yet. These are fixed-length matches with the generator and detector at 5,000 nodes in place of 100,000 and no opening book. The first match's programs and raw results are in `build/travel-and-checks-2027-01-01/`, and this tree's in `build/travel-fix-2027-01-01/`, both git-ignored, in the worktree where this was built.
- **Evaluation's share of search time** [NN12] was not measured again.
- **Other compilers and targets.** CI has not run this tree.
- **The sanitiser jobs' time.** Their projection is owed before a push (`G1c-driver.md`, ruling 46), on a machine that has the sanitisers, and was not made before this one. CI's own times have to show that they fit. An estimate without a sanitiser, made as in `G1c-turn-order.md` for the two jobs nearest their marks, two pairs each: the suites of the first scalar half grow by a factor of 1.019 at most and those of the second don't (0.996). On that report's figures the two jobs come to 2,579 s and 2,643 s, where the mark is 2,700 s. CI itself ran `c0886b4` in 1,166 s and in 1,253 s and 1,285 s.

## Rulings needed

1. **The travel fix, on by default.** (a) As built. (b) Its two switches off until a match under §12.3; the pins of `2a4c0c1` then come back. **Recommended:** (a), which stands if nothing is said.
2. **The skipping part.** (a) Left out, as chosen. (b) Put back as a third switch, on: NM16's count then finds 466 of 475 in place of 463, if it loses none of the others, which were not asked. It gains no strength, and it goes against the reason that §5.3 gives. **Recommended:** (a), since the root's mate check is meant to find these mates and the others. If that check does not go in, (b) is worth having.
3. **The spec's words,** the table above, in the revision that the rulings of 1 January ask for. **Recommended:** yes.
4. **The finished search.** By ruling 1 of 1 January it is the one with the new order, and NM16's counts and the budgets' sizing are run again once the root's mate check is in. **Recommended:** it is the one with this as well.

Checks at the root are left out, as chosen, and no ruling is asked. If the new order is ever turned down they are worth having again, at +24 on the old one. The form of NX22 that suits the new order is the one in `ideas-2026-12-31-measured.md`: at most four checks by a single move, each tried as a whole turn (+47, +29 to +65).

## How to merge

One commit on `phase-1c-travel-fix`, pushed on 1 January 2027 at the owner's word, with its pull request into `phase-1c-search`. A merge gives no ruling.

- **Pull request #15** (`1c-Self-Play-Adjustment`) changes the same lists of switches, suites and inventories, and has entries 30 to 33 of its own in `docs/MEASUREMENTS.md`. Whichever goes in second is merged by hand, its entries are numbered again, and its pins and inventories are checked on the merged tree.
- **`phase-1c-mate-check`,** another session's branch for the root's mate check, is cut from `c0886b4`. As it stood at `2f67060` it clashes with this in eleven files, where both add a switch, a suite or a note to the same list. Neither depends on the other: where no mate is proven, the check leaves the search as it was. Whichever goes in second is merged by hand, and its pins and inventories are recorded again on the merged tree.
- **`phase-1c-travel-and-checks`** is not merged. It is kept, on this machine alone, for the root checks and the third part.

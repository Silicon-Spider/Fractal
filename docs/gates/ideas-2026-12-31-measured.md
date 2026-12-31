# What the ideas pass of 31 December 2026 measured on Fractal

This goes with [ideas-2026-12-31.md](ideas-2026-12-31.md) and gives its main measurements; a few smaller ones stand where they are used, there and in the note on gen 1's data. The most promising ideas were tried on scratch copies of Fractal, outside the repository, and nothing of those copies is in this change. The figures are reasons to build a thing properly and measure it again, not results of record.

Unless a line says otherwise: a copy of `f688099`, all eight heuristics on, positions from the 15,371 human turn starts that NM16 uses, the bootstrap net, and this desktop (Ryzen 9 9900X) with other programs running beside it. Most searches here finish one to three turns deep, with one mandatory board. Counts are exact; seconds are for scale. A figure such as ×0.47 is a ratio of totals. "Entry" means an entry of `docs/MEASUREMENTS.md` on `phase-1c-search`.

"The leading turn" is the turn that the root searches with the full window.

Sections 1 to 9 were measured with today's order of turns. Section 10 changes that order, measures the changes of sections 1, 2, 4, 5 and 6 again on top of it, tries a rule for the loops of section 8, and adds two changes tried only there: checks by one travelling move (NX22) and captures that lose more than they take (NX50).

## 1. Reading relations without the move generator (§3.3 item 4, NN12)

The evaluator asks the move generator, once for each side, about the last board of every timeline, then groups and sorts what comes back. A scan that follows the lines out of those boards gives the same relations, as far as the net reads them: no difference on 31,850 positions (4,072,972 relations) and on 17,931 multiverses with their pieces placed at random. The first count includes play from all 16 set-ups. The scan covers the engine's default rule settings only. One evaluation takes a little under half the time: 19,650 to 9,169 ns in one run, 13,497 to 6,510 ns in a later one.

Three small follow-ups were tried on top: boards whose relations are cached are not scanned again, relations are sorted only where a board has more than the 250 that count, and a quiescence node asks whether it is in check before it evaluates.

With an untrained test net, as NN12 asks:

| Workload of `G1c-evalshare.md` | Evaluation's share today | With the scan | With all follow-ups |
| --- | ---: | ---: | ---: |
| (a) Depth 1, every 50th of entry 27's 23,308 turn starts (467) | 59.3% | 33.4% | 26.1% |
| (b) Depth 2, 100,000 nodes, every 200th of them (103 of 117 finished) | 68.7% | 47.1% | 39.3% at most |
| Seconds, (a) and (b) | 282 and 64 | 166 and 33 | 147 and 29 |

The last column also counts as evaluation the full scans that the search then makes for itself at quiescence nodes; the tool alone reads 25.2% and 35.4%.

- **The search is the same search.** Value, bound, proof, nodes and whether it was stopped agree at every position in every variant.
- **These are the first desktop readings of today's share,** and not NN12's verdict: one pass, a shared machine, a workload not yet ruled on, and for (b) a quarter of the positions that entry 27 used. In (b) the scan alone is close to the line: 48.7% once the clock's own cost is taken off.
- **The share climbs again when the rest gets cheaper.** If everything else took half its time, the scan alone would give 50% and 64%. NX44 at 10,000 did not raise it on these two workloads (section 10).

## 2. Mates by one travelling move (NM16)

NM16 asks for every mate in one at depth 1. Today's search finds 462 of 475. At the 13 misses the root's generator spends its 100,000 nodes before it reaches the mating turn. Most of those mates are one move of one piece to another board. Such moves are few and can be tried directly: each is replayed as a whole turn, put to the submission test, and then to the detector.

- The scan finds such a mate at 209 of the 15,371 positions, and the project's own check library confirmed every one. Today's search finds 188 of them. Of the other 21, 11 are among NM16's 13 misses, four are mates that the search claimed before the eight heuristics went in (`G1c-mates.md`), and six stand in no earlier list.
- The time for those 209 positions fell from 3,433 s to 7.3 s.
- The other two misses need more than one move: turn 30 of t0database's game 0005 and turn 67 of its game 0592. Entry 28 has today's search finding both when every generator may spend 300,000 nodes in place of 100,000.
- At 489 other positions the search was identical. With 10,000 detector nodes a move the scan costs about 0.1 ms a root and finds 208 of the 209 itself; the search's first depth finds the last. With 100,000 it finds all 209, at about 0.23 ms a root.
- Going by the lists of known mates, 2 of NM16's 475 would still be missed with the scan alone. With the new order as well, NM16's own count was run on the scratch copy: section 10.

## 3. Single moves when the root finds no turn (NM16)

18 of the 1,000 self-play games of entry 29 end undecided: the root's generator stops, and five calls of the detector find nothing. Fourteen were replayed to that point (the other four took too long), and two of them are the same game. At 12 of the 13 different positions one move alone is a legal turn, and trying the moves one by one finds it in under 10 ms. The thirteenth, game 46's, has none, so NM16's second clause would still fail there. In three of the games such a move is mate, which the scan of section 2 would find too.

If single moves are tried only after the detector's first call has stopped, they are tried at 23 of entry 29's 23,527 searches: the 18 that failed and five that a later call answered. Nine of the 23 were not looked at.

## 4. A small generator budget in quiescence (NX44)

551 turn starts from 40 self-play games, each searched as self-play does (300 nodes). The games were played with the budget of 1,000, so that they moved on. Quiescence's generator was allowed 100,000 nodes (today), 10,000 or 1,000, and the detector kept its 100,000. NX44 as listed gives the detector the same small budget; that form was not tried.

| | Today | 10,000 | 1,000 |
| --- | ---: | ---: | ---: |
| Time, all 551 positions | 750 s | 152 s | 86 s |
| Longest single search | 484 s | 44 s | 5.7 s |
| Time, the 29 dearest positions | 689 s | 96 s | 34 s |
| Time, the other 522 | 61 s | 56 s | 52 s |
| Same turn chosen as today | | 540 | 526 |
| Same value as today | | 537 | 516 |
| Searches in which a generator was stopped | 51 | 69 | 107 |

Nine tenths of the time goes to one search in twenty. There a budget of 1,000 is about 20 times faster, or seven times without the one search of 484 s; at 10,000 it is seven and four times. The 51 mates proven today are proven in every column, though at 22 of them the mate is already on the board. At 1,000 more generators stop and fewer turns stay the same, so 10,000 is the one to try first. Whether the changed turns are better or worse is not known; only a match would show it.

A second count says why it works. At 632 stalled quiescence nodes in check, all in 14 of 94 games, the detector answered every time: 275 are mates, 274 of them in one game, and at the other 357 it found a turn within 35,920 nodes. Forty of the games were cut short by a time limit, so later positions are missing. So the detector should be asked early, but with a budget of its own: a limit of 10,000 would have stopped it at some of those nodes.

## 5. The same captures, searched again and again (NX46)

Even with one mandatory board, a capture from an optional board can be joined to every quiet move of the mandatory one, and each combination is a new turn. 79% of the capture turns searched below the root at depth 2, and 88% at depth 3, repeat a set of captures already searched at that node. Nothing stops them, because the late-move cap counts quiet turns only.

A limit on such copies was tried, four times as high at full-window nodes, at 94 positions that both searches finish at depth 3. 86 have one mandatory board, and 17 end sooner on a proven mate:

| Copies allowed | Nodes | Time | Same value | Same turn |
| ---: | ---: | ---: | ---: | ---: |
| 16 | ×0.47 | ×0.44 | 92 | 93 |
| 8 | ×0.36 | ×0.33 | 90 | 92 |

- **At depth 2** a limit of 16 changed no turn at 166 positions, for ×0.79 of the nodes.
- **Where today's search runs out of nodes, the gain is depth and not time.** It leaves 39 of 133 positions unfinished at 100,000 nodes; with 16 copies 13 of those finish. Over all 133 the time falls only to ×0.91.
- **A stricter form saves far more and does lose answers.** One copy only, for a set with a capture from an optional board: ×0.20 of the nodes at depth 3, with the same turn at 35 of the 42 positions that get there, all with one mandatory board. At depth 2, ×0.61 of the nodes, with 13 turns worse and 3 better of 166.
- **A cap on every searched turn, Kairos's way, loses more still.** With the spec's cap sizes: ×0.26 of the nodes at depth 3, with the same turn at 81 of 100 positions. At depth 2, ×0.59 of the nodes, with 22 turns worse and 2 better of 179.
- **Never passing over a turn that is nothing but its captures** cost 0.2% more nodes at depth 2 and changed nothing. The figures above are without that exception.

## 6. A reply built from each board's last cutting move (NX40)

NX40 is an ordering bonus for the move on each board that last took part in a cutoff. Kairos builds one whole turn from those moves and tries it before the generator: +18.5 ± 7.6 over 5,820 games (`6a842f51`). The form tried here takes a killer of the same ply where a mandatory board has no such move, and builds nothing where no board has one.

It takes ×0.72 of the nodes at depth 3 (74 positions, 68 of them with one mandatory board; the same turn at 73) and ×0.84 at depth 2 where two or more boards are mandatory (24 positions, all with the same turn). The built turn ended the node in about four of five tries. With the copy limit of 16 as well, ×0.44 at depth 3 (29 positions): the two savings overlap.

**Two small matches** were played, 4,000 nodes a turn, one thread, both sides with generator and detector budgets of 5,000 nodes in place of today's 100,000. Many games ended on the test's own clock or at its limit of 160 boards, which both count as draws, or were decided on a score, which §12.3 does not allow. About one in six ended in mate. So both encourage, and neither is evidence of strength by the project's rules. Section 10 plays the limit at 16, the built reply and the two together on top of the new order of turns, at 3,000 nodes a turn, where the clock no longer decides.

| Change, against today's search | Pairs | Elo | Ended on the clock | Decided on a score |
| --- | ---: | ---: | ---: | ---: |
| The copy limit at 8 | 232 | +15.0 (−4.7 to +34.7) | 39% | 29% |
| The built reply with the copy limit at 16 | 240 | +21.7 (+5.5 to +38.1) | 43% | 24% |

In the second's 54 pairs that ended only by mate or on a score it reads +12.9 (−31.2 to +57.3). A third match, of the stricter form in section 5, was stopped level after 50 pairs, with six games in ten ended on the clock.

## 7. Replies that are left out (NT6, NA3)

At depth 2 two rules leave out replies to the leading turn: the candidate set, which passes over quiet moves on optional boards [NT6], and the late-move cap [NA3]. A missing reply can only flatter the mover. So the chosen turn of 210 searches that finished depth 2 was checked against every reply. Four hold a mate score and are left out of the table; at two of them today's search read +153 and +225 where the reply mates.

| Mandatory boards | Positions | Score too high | Average excess over all of them, in winning chance |
| --- | ---: | ---: | ---: |
| One | 167 | 19 | 1.2 points (±0.7) |
| Two or more | 39 | 30 | 7.9 points (±2.8) |

Lifting one of the two rules closes few of these gaps. Lifting both, only for replies to the leading turn, closes nearly all. At the positions where both searches finish, within 60,000 nodes with one mandatory board and 250,000 with more:

| Mandatory boards | One | Two or more |
| --- | ---: | ---: |
| Positions | 157 | 34 |
| Score too high: today, and with every reply to the leading turn | 15, 0 | 25, 2 |
| Turn changed for the better, for the worse, by the full check | 10, 0 | 12, 0 |
| Nodes: ratio of the totals (typical position, by the geometric average) | ×2.3 (×1.6) | ×5.3 (×8.4) |

**What this does not show.** The check is itself a full search of the replies to the same depth, so it says what the two rules hide, not what that costs in games. The search with every reply picks its turn by that same score, so a worse turn could hardly have shown. With several mandatory boards many searches did not finish and are not counted. NT6's rule was the largest search gain Kairos ever had (+117.3 ± 6.2). And Kairos met this same fault: it lost a game to a line through turns its cap had left out, and in October lifted the cap from depth 5 on for +1.2 ± 5.4 (`5ab2bd74`). In December a cap that doubles with each ply went back there for +5.7 ± 5.0 (`adb9d844`), and the caps at depth 1 to 4 have since come down to a quarter (`a68f0131`). The fault is real; the cure may be worth little in games.

§5.5 already has G3 try the full set at full-window nodes [NT6]. The proposal is to lift the late-move cap there too, and to try it early, since the same error reaches the scores that self-play stores. With several mandatory boards the price is steep, so a cheaper form belongs beside it: every reply only for the turn about to be played, once a depth is complete.

## 8. Self-play games that go round

Fractal has no repetition rule [R5], and its position key holds time, so nothing in the engine sees a game repeat itself. Here the turn starts of replayed games were keyed again without time: the side to move, the last board of every timeline, which timelines are active, and how far each active one lies from the present.

- **Every turn-cap game looked at is a loop.** 39 of entry 29's 1,000 games ran to the cap of 200 turns. 32 were replayed. Each goes round one cycle of four turns without a break, 25 of them to the cap and seven until the replay was stopped. Another 143 games were played to their end and none showed two rounds; 204 more were stopped too early to tell.
- **The search has nothing to play for there.** At 126 or 127 of the 128 positions in those cycles it scores the game exactly level, with 300 nodes or 4,000, with the heuristics on or off. The bootstrap net knows only material, so with nothing to win every turn is worth the same and the order decides. A trained net will rarely see two turns as equal, so loops should become rare, not vanish: nine of 5,248 games between two Kairos versions were loops (`97de87a9`).
- **The heuristics lead more games there.** Of the same 251 games, 12 ran to the turn cap with all eight on and one with all off, and ten of the twelve were mates without them, seven of these in Just Kings (entry 25).
- **They are rare in gen 1's own starts with today's order:** 11 of 400 games met the turn cap. 20 of the 39 are Just Kings. With the new order 77 of the 400 do; section 10 counts the 81 that met either cap.
- **What it costs is clean data.** The 39 games made at least 7,126 of the run's 23,527 searches. In the 32 replayed, 5,822 searches looked at no more than 502 different positions.

With the new order of section 10 more games go round, 134 of 1,000 in place of 39, and a rule for them is tried there. Most of them did not come from games that would have met the board cap: of the 13 new ones among the 105 games played here both ways, nine had ended in mate or stalemate before and four at that cap. The ray-scan note saw the same when it put turns that make fewer timelines first among equal ones. Kairos now ends such games. It first counted visits anywhere in a game, and so stopped games that were still being played for a result. Now it asks for an unbroken loop of seven rounds (`97de87a9`).

## 9. Threads (NA8)

No figure existed. 35 positions to depth 3, one pass, the bootstrap net: two threads finish 1.08 times as fast as one, four 1.13, eight 1.11. It matters for analysis only, since matches play one thread.

## 10. New-timeline moves last (NX37, wider)

Kairos takes its turns in the order of how many new timelines they make, fewest first, and only then by what their moves are worth, captures included. When it let those of them that give check or win a lot of material take their place by score, it lost 41.9 ± 5.9 Elo over 11,658 games (`8b438392`, October). At its root the turns so chosen are then sorted by what they capture, and single captures that make a timeline and move the present back come after them all (`3c3853b6`). The checks that this order reaches late or never are tried apart: at the root and one turn below it (`1ddf50ad`, +10.5 ± 9.4; `d85a86f4`, +9.2 ± 6.5), and where a node has reached its cap (`da2697c2`, +20.5 ± 9.3 for captures; `6e83640f`, +5.3 ± 5.4 for quiet moves). Fractal ranks a capture that makes a timeline with every other capture (§5.3). NX37, as proposed on 1 December, moves only the quiet ones.

Tried here, at the root, below it and among quiescence's escapes from check: a move that makes a new timeline scores as the last of the quiet moves, whatever it captures. A move that promotes keeps its place, and so does one that the table remembers for the node. The rule is on the move, not on the whole turn: a turn that makes a timeline on one board and captures on another still comes early, by that capture. At the root this changes the order and takes no turn out, though a search that is cut short may not reach the last of them. Below the root it also leaves turns out. A capture that makes a timeline lands in the optional band if it comes from an optional board, and is no longer a candidate. From a mandatory board it stands behind the late-move cap, which never cut a capture before.

**Matches against today's order.** The same starts with the colours exchanged, the same nodes for both sides, 5,000 nodes for generator and detector, and no decision on a score. A game that reaches 150 boards or 200 turns is a draw, and so is one that uses up the test's own clock (13 of the 2,712 games below).

| Form | Nodes a turn | Pairs | Won, lost, drawn | Elo |
| --- | ---: | ---: | --- | ---: |
| Captures too | 300 | 400 | 403, 56, 341 | +161 (+145 to +179) |
| Captures too | 3,000 | 174 | 188, 15, 145 | +190 (+162 to +219) |
| Captures too, but those from optional boards stay candidates below the root | 300 | 400 | 319, 57, 424 | +118 (+104 to +133) |
| Quiet moves only, as first proposed | 300 | 382 | 121, 77, 566 | +20 (+10 to +30) |

Two pairs of the second match and eighteen of the last were not finished. The pass on the NNUE article found the same sign on its own, with the default budgets and from other starts: +115 (+88 to +143) for the first form, over 320 games at 300 nodes.

**It is neither depth nor ties.** Finished depths were counted in 132 games of the first match's starts and in 48 at 3,000 nodes. At 300 nodes a search finishes a little more with the new order, 0.70 turns on average against 0.60, and about half of the searches finish none (48% and 53%). At 3,000 nodes, where the gain is no smaller, it finishes a little less, 1.37 against 1.43. So depth is not the main cause, and the gain comes from which turns are tried first. The bootstrap net calls many turns equal, and then the first in the order is played. So three of the matches were played again, from other starts, with nets that seldom call two turns equal: the bootstrap net with a random value between −30 and +30, where a pawn is 100, for each kind of piece on each square.

| Form | Nodes a turn | Pairs | Won, lost, drawn | Elo |
| --- | ---: | ---: | --- | ---: |
| Captures too | 300 | 341 | 338, 39, 305 | +163 (+146 to +182) |
| Captures too | 3,000 | 180 | 187, 20, 153 | +175 (+151 to +199) |
| Quiet moves only, as first proposed | 300 | 178 | 64, 39, 253 | +24 (+8 to +41) |

Nineteen pairs of the first of these matches and two of the last were not finished: in each, one game stood still at a root where neither the generator nor the detector found a turn, and the rest of that core's games was not played.

**Which part does it.** The new order goes beyond Kairos's at the root, so its parts were played apart, with the bootstrap net:

| Form | Against | Nodes a turn | Pairs | Won, lost, drawn | Elo |
| --- | --- | ---: | ---: | --- | ---: |
| The form nearest to Kairos's order: at the root only quiet moves that make a timeline come last, below it and in quiescence captures too | today's | 300 | 240 | 83, 52, 345 | +22 (+8 to +37) |
| The change at the root alone, from the same starts | today's | 300 | 240 | 228, 38, 214 | +145 (+125 to +167) |
| The change at the root alone | the new order | 3,000 | 240 | 173, 237, 70 | −47 (−74 to −20) |
| The change below the root and in quiescence alone | the new order | 3,000 | 322 | 49, 302, 293 | −144 (−163 to −126) |

So both parts count, and the root's counts most. At 300 nodes, where half of the searches finish no depth, the order at the root decides which turns are looked at at all. The part below the root shows its worth at 3,000 nodes, with the sign that Kairos found for it.

**Fixed depth.** At depth 3, within 100,000 nodes, 138 of 171 positions finish, against 115 today. Where both finish, the new order takes ×0.46 of the nodes and ×0.26 of the time, but it chooses the same turn at only 92 of 115. Its scores are more often lower than higher (30 against 7), as leaving out some of the mover's own captures would make them. So at a fixed depth it sees less, for much less work. 107 of the 115 have one mandatory board; with more, too few finish to say anything.

**Mates in one, at depth 1.** Today's order and the new one were compared at the 14,285 positions that both runs reached. They find 446 and 460 mates, every one confirmed by the project's own check. The new order loses five, where today's search played turns of two to four moves that make at least one timeline, and gains nineteen, among them the two that the scan of section 2 can't reach. At three of the five one travelling move mates as well, and the scan finds those. So with the scan two are lost: turn 24 of t0database's game 0300 and turn 48 of its game 0703. The first stays missed when the generator may spend 1,000,000 nodes, because its limit on positions held then stops it; for the second no run with more nodes was finished.

**NM16's own count, on the scratch copy.** The project's check of every start position was run with the new order and the mate scan on. Of 15,371 positions, 475 hold a mate in one that its listing of every legal turn finds, and the search finds all 475 at depth one, where today's search finds 462. It claims no false mate. At 14,387 positions there is no mate and none is claimed. At the other 509 the listing does not finish, or in one case the detector, and the check counts them apart as undecided. 41 of these hold a mate that the search claims and the check confirms. The two lost mates above are at two others of them, so this count does not show them as misses.

**NM16's 1,000 self-play games, played again** with the project's own tool, its settings and today's budgets:

| | Mate | Stalemate | Turn cap | Board cap | Undecided | Searches |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Entry 29, on a laptop | 605 | 76 | 39 | 262 | 18 | 23,527 |
| The new order | 816 | 41 | 134 | 7 | 2 | 42,246 |
| … and the loop rule | 942 | 46 | 1 | 9 | 2 | 23,006 |
| … and the mate scan | 952 | 41 | 1 | 5 | 1 | 20,544 |
| … and NX44 at 10,000 | 951 | 41 | 1 | 6 | 1 | 20,583 |

**These figures were corrected on 1 January 2027.** The tool draws the opening turns of games 16 to 799 from the first 32 that a generator yields. The scratch copy did that under its own order, so in the first runs 229 of those 784 games did not start where entry 29's did. All 1,000 were played again from entry 29's starts, and the table has those games. The counts moved by one or two games in a thousand. The time moved more: the first runs said that the order cuts it to a thirtieth, and it is about an eighth (below). Times marked "first run" are from those first runs.

- **The loop rule:** once the positions at the latest turns, compared without their time, are the same as those just before them, one turn is drawn at random from the first 32 that a generator yields, as NM16's tool draws its openings. It was needed 273 times, in 139 games. In the first run all 134 turn-cap games of the second row were loops, nearly all of four turns, and half of them began by turn 16.
- **What NX44 and NX50 do to the time** (first run). The new order with the loop rule and the mate scan was played side by side with the same plus NX44 and the same plus NX50, 1,000 games each from the same starts. It took 1,107 s, with NX44 917 s (×0.83) and with NX50 1,404 s (×1.27). A few long games decide such sums: the five longest are about a quarter of each. When the games are drawn again at random, the ratios lie between ×0.64 and ×1.13 for NX44 and between ×0.84 and ×1.91 for NX50, so neither is settled. In runs made one after the other NX44 had seemed to save two fifths, most of which was the machine's.
- **What the order does to the time.** Every ninth game was played on this machine under four orders, one after the other in the same place, with the relation scan on and up to 500 s a game. 105 of the 111 ended under today's order, in 2,520 s. The same 105 take 325 s with the new order: ×0.13, and between ×0.06 and ×0.24 when the games are drawn again at random. They end with 6 timelines on average in place of 32 (medians 4 and 9). The change at the root gives most of the saving. The part below it adds to that, but saves nothing without it: over the 101 of these games that all four forms finished, today's order took 2,321 s, the form nearest to Kairos's 3,195 s, the change at the root alone 1,056 s and the whole 315 s. 23, 32, 8 and 17 of them met a cap. Fewer turns make a timeline: in the 41 of these games from gen 1's own starts 5% do with the new order alone, whose loops make none, and 17% with the loop rule and the mate scan as well, against 36% today.
- **In gen 1's own starts** (400 of the games) a cap was met by 208 in entry 29, by 81 with the new order, by 6 with the loop rule and by 3 with the mate scan, in the games played again as in the first runs.

**What the other changes are worth on top of it.** At 3,000 nodes a turn, with the new order on both sides. About four games in five end in mate, the rest at the board cap. The rows that say so were played with a net that seldom calls two turns equal, as above:

| Change | Against | Pairs | Won, lost, drawn | Elo |
| --- | --- | ---: | --- | ---: |
| At most 16 copies of one capture set (NX46) | the new order | 240 | 217, 170, 93 | +34 (+10 to +59) |
| … again, from other starts | the new order | 720 | 677, 478, 285 | +48 (+35 to +62) |
| … with a net that seldom ties, from other starts | the new order | 208 | 190, 178, 48 | +10 (−18 to +38) |
| … with that net again, from other starts | the new order | 480 | 469, 391, 100 | +28 (+11 to +46) |
| The built reply (NX40) | the new order | 240 | 197, 181, 102 | +12 (−4 to +28) |
| … on top of the copy limit, from other starts | the new order with the copy limit | 400 | 334, 309, 157 | +11 (−3 to +25) |
| Both | the new order | 240 | 223, 160, 97 | +46 (+23 to +69) |
| Checks by one travelling move, tried early (NX22's second form) | the new order | 400 | 387, 280, 133 | +47 (+29 to +65) |
| … with a net that seldom ties, from other starts | the new order | 480 | 493, 370, 97 | +45 (+28 to +62) |
| … tried late (its third form) | the new order | 400 | 321, 326, 153 | −2 (−17 to +12) |
| … early and late | the new order | 400 | 388, 291, 121 | +42 (+25 to +60) |
| Captures that lose more than they take, ranked with the quiet moves (NX50) | the new order | 400 | 414, 232, 154 | +80 (+59 to +102) |
| … not at the root | the new order | 400 | 340, 303, 157 | +16 (−4 to +36) |
| … with a like rule for quiet moves | the new order | 400 | 401, 227, 172 | +77 (+57 to +98) |
| … the rule for quiet moves alone | the new order | 400 | 358, 310, 132 | +21 (+3 to +39) |
| … both rules, with a net that seldom ties, from other starts | the new order | 480 | 581, 268, 111 | +118 (+97 to +138) |
| NX50, NX22's second form and NX46 together, from the same starts as the first two | the new order | 400 | 495, 173, 132 | +148 (+126 to +172) |

At depth 3 the copy limit takes ×0.57 of the new order's nodes, with the same turn at 135 of 138 positions; the built reply ×0.75, with the same turn at all 138; both ×0.48. The copy limit still has much to do: at those 138 positions 80% of the capture turns searched repeat a set of captures already searched at that node, and over all 171 it is 85%.

**The checks by one travelling move** were tried so. *Early:* at the root and one turn below it, up to four travelling moves that are a whole turn and give check are searched right behind the remembered turns, the most valuable captures first. *Late:* at any other node that ended early, at its late-move cap, at the end of its candidates or with its generator stopped, up to four such checks that it has not had are searched last. The gain is the early form's: from the same starts both together scored about 4 Elo less than the early form alone (± 13) and 44 more than the late one alone (± 17). Kairos gained 20.5 ± 9.3 with the late form for captures, in much longer searches. With a net that seldom calls two turns equal the early form gained +45 (+28 to +62), so ties don't explain it. 

**Captures that lose more than they take** (NX50) rank with the quiet moves here, so that below the root the candidate rule and the late-move cap can leave them out. A like rule lowers a quiet move by four times what it leaves to be taken. What a move leaves was held against the rules engine's own generator: 59,153 moves in 1,287 recorded positions, with no difference. All the gain is the captures', and most of it comes from the root: from the same starts both rules together scored 3 Elo less than the captures' alone (± 23), and the captures' rule without the root 63 less (± 23). At 300 nodes a turn the captures' rule gained +47 (+29 to +66) in 400 pairs. Of the 518 start positions known from this pass's runs to hold a mate in one, the new order with the mate scan finds 516, and with this rule as well 514. The two more that go missing are turn 38 of t0database's game 0017 and turn 26 of its game 0577, where the generator stops before it comes to the mating turn. Today's search misses both, and the project's count can't decide either. Without the mate scan today's search finds 486 of the 518, the new order 501, and this rule on top of it 500: it loses four (those two, turn 25 of game 0133 and turn 57 of game 0139) and gains three (turn 49 of game 0047, turn 41 of game 0053 and turn 26 of game 0300). With the root left out it loses none and gains none, with the scan or without. NM16's 1,000 self-play games, played with it on top of the new order, the loop rule and the mate scan: 955 mates, 39 stalemates, six at a cap, none undecided, and 21,077 searches in place of 20,544. Its time is under the table of those games above.

**The three that gained most, together:** captures that lose more than they take, the early checks by one travelling move, and at most 16 copies of one capture set. From the starts of the first two they gained +148 (+126 to +172). One by one it was +80 (+59 to +102), +47 (+29 to +65) and, from other starts, +34 (+10 to +59) and +48 (+35 to +62). So the gains nearly add up.

**Evaluation's share** on the two workloads of section 1. With the relation scan on for both orders, in a run of its own, the new one takes it from 36% (33% in section 1's run) to 42% on (a), because the rest of the search gets cheaper faster than the evaluations do. On (b) it stays at 48% (47% in section 1's run). With NX44 at 10,000 as well, in a third run, the two read 41% and 46%. With today's reader they are 66% and 70%. So the scan still brings both under half.

**What to keep in mind.** None of these nets can see what a new timeline costs, so an order that puts such moves last may help them more than it will help a trained net. Kairos's figure, with a strong evaluation on both sides, is the better guide to the sign below the root. It says nothing about the root, where most of the gain here comes from. There Kairos takes about its first 1,000 turns in this order, sorts them by what they capture, and puts single captures that make a timeline and move the present back after them all; that read +0.2 ± 5.2 over 7,820 games against a root that never reached them (`3c3853b6`), and a version that put them first, and tried each for mate, read −13.7 ± 9.0 over 4,056 against the same (`5ee00f5d`). NX50 stands the same way. Kairos has such a term only in the order in which its turns are generated; its root sorts by what is captured, and its one try at ranking losing captures with the quiet turns in that sort read −0.2 ± 6.7 over 7,816 games (`8f923811`). Generator and detector had 5,000 nodes where the engine gives them 100,000, and today's order is the one whose generators stop more often. 340 of the first match's 800 games were stopped at 150 boards. No rule for loops was on, and the games were not played by the project's own runner.

## Found on the way

None of these needs a match or a ruling, unless it says so. They are for part c.

- **Stop at the first mate in one.** Once the root has a turn that mates, nothing can score higher. Today it goes on through every other turn: 17,829 more at one position whose ninth turn mates (entry 28).
- **Positions for the mate scan,** written from the rulebook, to pin what it may claim: mates, stalemates, and checks that one quiet move on another board answers.
- **A mate that the engine's own turn allows.** Kairos runs such a scan at every node one and two turns below the root. Taking it out, when it ran at the first of them only, read −7.1 ± 6.9; asking it once more of the turn about to be played gained nothing (−1.8 ± 5.7, October). First count how often Fractal's games end this way; the scan is there to do it.
- **A node that skipped turns** should not write its own best turn over one already in the table. The table already keeps the older turn for upper bounds, and ruling 5 of `G1c-driver.md` (open) words it for every such node. ×0.98 of the nodes at depth 3, same answers.
- **Small things.** A misspelt `go ndoes 1000` starts a search without end and says nothing: name the skipped words. The self-play tool hashes the net by opening its file again and takes the commit from the command line: hash the net that was loaded, and stamp the commit at build time (ruling 13 (b) of `G1c-selfplay.md`, open, has it otherwise). Its "completed depth" is the depth of the answer, which is an unfinished one after a cut (`tools/bench/selfplay.cpp:502`). After the root beats its window, start the repeated search with the turn that did it.

**For the speed list, bench only**

- **The relation scan** and its three follow-ups, above. Settle first which facts it should be able to list (the piece behind a blocker, check squares), each with a switch, so that it is written and checked once. NX4, attacks only, rests on its cost alone: measure it again once the scan is in.
- **One list of changed rows for both views, and paired rows side by side** (Stockfish `d0c57b667`, 1.4 to 1.9%).
- **Profile-guided builds.** Kairos measured about 9% (`cb11b917`).
- **A paired speed tool,** with the number of pairs fixed first and a run of one build against itself beside it.
- **Not worth it:** reading the stored evaluation, which ruling 21 of `G1c-heuristics.md` leaves unread, would save at most about 2.4% of search time.

The patches, the probes and their raw figures are in `build/ideas-2026-12-31/` of the worktree where the pass was made. That folder is not in git.

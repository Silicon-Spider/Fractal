# Ideas pass, 31 December 2026: the ray-scan idea, improved and tried

On 31 December 2026 the owner asked for a look at an idea of their own, written up with another AI agent in two documents (`5D-Chess-Engine-Brief 3.md`, 2,029 lines, and `5D-Chess-Idea-and-Implementation 3.docx`): read both in full, improve the idea, and say whether it is worth implementing in Fractal. This note is the result. On the same day, and again on 1 January 2027, they asked about carrying the cuts and the line data from turn to turn, and for other speed-ups: parts D and E answer that. The note changes no code, no line of `docs/SPEC.md` or `docs/DECISIONS.md`, and no register row.

**The idea.** Scan outwards from the king, as a queen and a knight would move, to find every attacker. Answer the checks by capture, block or king move. Keep scanning through the pieces a ray meets and record them all, so that the next turn considered redoes only the rays that changed. Use the same records to generate moves and to tell the net about pins, skewers and attacks. The longer document turns this into 66 numbered proposals.

The figures come from prototypes built outside the repository, on a private copy of `phase-1c-search` at `baa805f`. That branch isn't merged, so this note names its documents without linking them.

## Summary

- **Worth building, in a different shape.** The idea has three good instincts: read a whole ray at once, never work out the same failure twice, and redo only what changed. The documents aim all three at rays kept from one candidate turn to the next, where there is little left to save. Each pays well somewhere else.
- **Part A, for the net: scan all parallel rays together. Build this first.** The evaluator now runs the full move generator to find its attacks and defences. Reading them straight from the bitboards gives the same facts. Whole searches under 50 boards ran 2.1 times as fast with the same results, and evaluation fell from 65% of search time to 31%, inside NN12's half.
- **Part B, for the turn search: remember why turns fail.** The shipped generator uses each failure once and tries the creation orders of many new timelines one by one. The prototype keeps every failure for the whole search, settles the orders directly, and looks again only at the boards that changed. Over NM16's 1,000 self-play games, undecided ends went from 18 to none. In a match at equal nodes from 200 human positions it won 86 games and lost 79, on a thirtieth of the shipped search's thinking time.
- **Part C, for the net: pins, skewers and discovered attacks.** Part A's scan can read past the first piece it meets for 0.4 to 0.9 µs a position. That makes one arm affordable once gen-1 data exists.
- **Part D, between positions: carry results, not tables.** What a line found can be kept and read again only where a board changed. The reasons turns fail can be carried to the next generator. With three more ideas of the same kind, a 300-node search takes 0.41 of its cycles in self-play and 0.66 to 0.74 in human positions.
- **Part E, the code itself: the same search, faster.** Seven changes that leave every search identical take another third to a half off. A profile-guided build takes off about a tenth more.
- **Parts D and E together** bring a 300-node search to 0.20 of its cycles in self-play and 0.40 to 0.45 in human positions, on top of parts A and B.
- **Corrected on 1 January 2027:** this note first said that rays kept between turns weren't worth building. That holds for tables of what stands on a line. It was wrong for what the lines give.
- **Eight rulings are needed.** They are at the end.

## What was read and run

- **Read in full:** the two documents.
- **Read as `phase-1c-search` has them:** the spec, the decisions, the measurement log, the part-c gate reports, the generator, the detector, the check scan, the evaluator, the relation source and the search. No other engine's source was opened.
- **Built, outside the repository:** (1) a relation scan that replaces the evaluator's source; (2) a changed copy of `engine/src/hypercuboid.cpp`, which holds the generator and the detector; (3) a count of what stands behind the first piece on every ray. With its switches off, each gives the shipped code's results back.
- **Machine:** the desktop (Ryzen 9 9900X, g++ 16.2.0). Other programs of the owner's used about half of it during most timings, so read the ratios, not the seconds. Counts don't depend on the load.

## Where the time goes

The documents start from the check scan: does this candidate turn leave a king attacked? That was a dear part before G1a. It isn't now.

| Work | Cost | From |
| --- | --- | --- |
| The check scan of one more turn, under 50, 50–99 and 100–199 boards | 0.34, 0.40 and 0.43 µs of the 2.6, 7.8 and 14.2 µs that turn costs: 13%, 5% and 3% | Entry 3 |
| One evaluation, same buckets | 18.2, 33.9 and 55.7 µs, of which attacks and defences take 84% to 85% | This pass, `fractal-evalcost` |
| Evaluation's share of search under 50 boards | 65%; entry 27 reads 64% to 70% on the MacBook Air | This pass; entry 27 |
| Rare wide positions | 68 of the 1,000 self-play games took over ten minutes, and 18 ended undecided | Entry 29 |

So two things are worth attacking: how the evaluator finds its attacks, which almost every node pays for, and the rare position whose turn search runs to its budget.

**Why those rare searches stop.** Entry 29 leaves the cause open. Seventeen of its 18 undecided roots were replayed here (the last takes hours), and the shipped search failed on each again. Nine are in check and eight are not, so check isn't the common cause. The budget goes in two ways:

- **Creation orders.** A turn that makes 18 to 40 new timelines can make them in n! orders. The shipped code tries them one by one until one meets the rules on the Present and leaves no royal capturable.
- **Failures met again.** When a turn fails, the generator cuts the turns that fail the same way out of the box in hand (a box is a set of options for each board, and stands for every turn they can make), then forgets the reason. Every other box meets the same failure and pays for it again.

## Part A: scan all parallel rays at once

**The idea in words.** A board holds one 64-bit word per piece kind. A ray in 5D takes a fixed step each time: so many boards in time, so many timelines, and a step on the board. So every rook on a board that slides "one timeline up" reaches the same next board, whatever its square. Shift the whole set of sliders by the step, mask it with the next board's pieces, record what was hit, and carry on with the rest. One pass covers all the parallel rays of all those pieces, in each of the 80 directions. The owner's ray is the same scan from one square. The change is to start from every piece at once, and to keep nothing afterwards. G1a did this for kings (§3.3 item 8); this does it for the net's attacks and defences.

**What it replaces.** §3.3 item 4 already allows it. The evaluator reads its relations from the move generator today, and "a dedicated scan inside the rules engine may replace it for speed, held equal to it by test".

| Measured | Now | With the scan | Gain |
| --- | ---: | ---: | ---: |
| Whole searches of 1,000 nodes, 170 positions under 50 boards | 7.18 s | 3.42 s | 2.10× |
| The same, 21 positions of 50 to 99 boards | 1.30 s | 0.77 s | 1.69× |
| Evaluation's share of those searches, under 50 and 50–99 boards | 65%, 47% | 31%, 20% (with part B's generator as well: 41%, 35%) | |
| One evaluation, under 50, 50–99 and 100–199 boards | 18.2, 33.9, 55.7 µs | 5.9, 10.9, 17.8 µs | 3.1× |
| 40 of the self-play games, part B's generator in both | 105 s | 57 s | 1.86× |

**What it was held to.**

- The same facts as today's source on 18,500 turn starts of human games, 45,832 positions of random play and 117,854 random multiverses: about 75 million facts, no difference.
- The same turn, score and node count in all 191 searches, and the same record line in all 40 games.
- `fractal-tests`: 533 of 536 pass. Two of the other three count calls to the move generator that no longer happen, and the third pins the order in which facts are listed.

**What building it takes.** The scan belongs in the rules engine, since rules logic lives nowhere else; the prototype's sits beside the evaluator. It covers the default readings of the rules (Q18, Q19) and leaves the others to today's source, as the check scan does. Today's source stays as the reference, and a test holds the two equal. The three tests above are restated on purpose. No search pin moves.

## Part B: remember why turns fail

**The idea in words.** The documents keep the last candidate's *rays* and repair them for the next. Keep the *reason* it failed instead, and use it on every candidate still to come.

1. **A failure is a set of choices.** A turn leaves a king capturable because the attacker still stands on its square, the king on its own, and nothing blocks the line. For each board involved, list the options that keep it so. Any turn that takes a listed option on every one of those boards fails too, whatever it does elsewhere.
2. **Every box is held against every stored failure.** If all the boards of a failure can only take listed options, the box holds no legal turn and is dropped untested. If all but one can, that one loses its listed options. Repeat until nothing changes.
3. **Creation orders are settled, not tried.** The order decides only which new boards count for the Present and which place each board takes. So the rules on the Present become one direct test: is there a new board, made early enough, that can go among the places that count, after the creations it depends on? If not, that is a failure to store. When a royal capture runs through new boards, the failure is "these boards at these places", and no order that repeats it is tried.
4. **A jump's score is shared between its two boards.** The shipped order scores a jump once, on the board it leaves (§5.3). The turn's sum doesn't change if the score is split, but the bound gets much tighter: a board's best option may be half a jump that its other board would never complete.
5. **Some failures name a place.** "A new board of this shape at place 3 can be captured." Each box is asked whether its creations can still be given places that break every such failure, which is a matching between boards and places. If they can't, the boards that are too many for their places are the failure to store. Each box also carries how many timelines its turns create, and by when one must be made.
6. **Only the boards that changed are looked at again.** A box differs from the box it was split from on one board or a few. It starts from that box's finished work: only those boards, and the failures stored since, are gone over, and each board's best option is read from a list sorted once. This is the documents' "redo only what changed", moved from rays to boxes; their proposals 11 and 13 say it outright.

Points 1 and 2 are the no-good learning of constraint and SAT solvers (Dechter, 1990; Marques-Silva and Sakallah's GRASP, 1996). The matching is the test in Régin's filtering for all-different constraints (1994). They are published methods, taken as ideas and not from any program's source.

| Test | Shipped | Prototype, points 1 to 6 |
| --- | --- | --- |
| 17 of entry 29's 18 undecided roots: the detector, 100,000 nodes | A turn at none | A turn at all 17, in 300 to 3,511 nodes and 0.1 to 1.4 ms |
| The same roots: four turns from the generator | At none | At all 17, in 569 to 7,509 nodes and 1.5 to 49 ms |
| 40 quiescence nodes in check from entry 22's game 300, turn 4, at 20,000 nodes each | 1 answered, 782,802 nodes in all | 40 answered, 35,614 nodes in all, 40 ms |
| 55 quiescence nodes of game 983 with no legal turn | Undecided; six tried to 60,000,000 nodes | Proved at all 55, in 190 to 228 nodes |
| NM16's 1,000 self-play games: mate, stalemate, cap, undecided, fault | 605, 76, 301, 18, 0 (entry 29) | 581, 76, 343, 0, 0, with the generator's budget cut from 100,000 nodes to 20,000 |

On one core the prototype's 1,000 games took 37 minutes in all, part A's scan included: median 1.0 s, longest 41 s. Entry 29's took 58 hours on the MacBook Air, the longest 4.5 hours.

**A match against the shipped search.** From the 200 self-play starts taken from human games, both colours each. Both sides had the same net, 300 nodes a turn and part A's scan, and a game was cut once it passed 150 seconds. The new side was everything built but point 6, which changes only time.

| 393 games | New | Shipped |
| --- | ---: | ---: |
| Wins | 86 | 79 |
| Thinking time in all | 910 s | 26,953 s |

The other 228 had no winner: 176 reached the board cap, 13 the turn cap, 35 were cut, and in 4 the shipped search found no turn. Over the 164 starts where both games finished, the new side scored 51.4%: +10 Elo, between −5 and +24. In the median game it used a sixth of the shipped side's time. The last seven games were stopped unfinished.

**What it was held to.**

- **The same legal turns.** 18,500 turn starts of human games and 6,388 positions of random play, 30.9 million turns: none missing, none extra, the same scores. Where both reached a verdict, it was the same one.
- **The proofs.** A version without the newest part confirmed all 55 of the new "no legal turn" verdicts by a longer route. None was contradicted.
- **The suites.** 521 of `fractal-tests`' 536 pass, and no failure is a wrong result. Twelve pin node counts or checksums of the shipped search, two ask that built positions still reach a set case or count, and one records two undecided positions that are now decided. `t5d-tests` fails two of its 369 for the same reasons: the generator's pin, and a counter of boxes removed. Three more fail only from the way this pass linked it.
- **Point 6 changes nothing but time.** With it and without it, the 1,000 games are the same line for line.
- **These checks earned their keep.** They caught two faults in the prototype on the way: a legal turn lost, and one box split for ever. Both are fixed. Whoever builds this should expect to need them.

**What each point is worth.** Every tenth self-play game, a budget of 20,000 nodes, 90 seconds a game, part A's scan on in all. Each game was played by every design in turn on the same core, so that the machine's load fell on all of them alike.

| Design | Games finished, of 100 | Seconds, a cut game counted as 90 |
| --- | ---: | ---: |
| Points 1 to 6 | 100 | 104 |
| Without point 2's removal of options | 100 | 106 |
| Without point 3, in a run of its own on a busier machine | 91, of which 15 undecided | 1,590 |
| Without point 4 | 100 | 153 |
| Without point 5 | 99 | 348 |
| Without point 6 | 99 | 247 |
| Points 1, 2, 3 and 6 alone | 96 | 677 |

Points 3 to 6 each earn their place. Point 2's removal of options made no difference on this sample, so B1 should measure it alone and leave it out if it doesn't pay. Three more aids were built and are left out: seeding the store from the attacks that stand before anyone moves, charging each failure's least cost to the bound, and trying the options that fail least. With all three the same games took half as long again.

**Limits.**

- **Boxes have to stay cheap.** The budget counts boxes, not the work in each. Without point 6 a box of the two dearest games cost about 57 µs, nearly all of it on options that had not changed. With it, about 12 µs. So point 6 belongs in the first step and not at the end.
- **One rule setting only.** Points 3 and 5 cover the default rules, under which new timelines can be made in any order the moves allow. Elsewhere today's walk stays.
- **The first turn offered changes** at 2% of positions with two to four boards to play, 6% with five to eight, and 12% with nine or more, and never with one. It always has the same score as before, and makes new timelines as often. So pins move.
- **Keep today's rule for equal scores.** An earlier version put turns that make fewer timelines first among equals. Twice as many games then ran to the turn cap. This also counts against proposal 14.
- **Fewer mates from human positions.** Of the 200 self-play games that start from human games, 82 end in mate against the shipped search's 107, and more reach the board cap. From set-ups the counts agree, 499 and 498. The match, from the same starts, shows no loss of strength, but not why.
- **It doesn't find the mates in one that NM16 misses.** On a sample of 129 positions it finds what the shipped search finds.

## Part C: attacks through one piece

Part A's scan stops at the first piece. Letting it read on to the next one finds pins and skewers (an enemy piece in front, another behind) and discovered attacks (an own piece in front). Counted on 2,056 positions, each ray checked one at a time as well, with no difference:

| Boards | Direct attacks and defences | Through an enemy piece (onto a royal) | Through an own piece | The scan |
| --- | ---: | ---: | ---: | --- |
| Under 50 | 66.8 | 3.2 (0.30) | 8.0 | 1.29 to 1.66 µs |
| 50 to 99 | 129.7 | 7.1 (0.75) | 11.2 | 2.77 to 3.47 µs |
| 100 to 199 | 205.2 | 8.4 (1.07) | 16.5 | 4.49 to 5.40 µs |

They would be relation rows like the others, counted and unweighted, with one more key for what stands in between. §7.3 says "x-rays are not relations", so this is an arm and not a correction. It needs gen-1 data: with the bootstrap net there is nothing to learn from.

## Part D: what to carry from one position to the next

Two rounds of prototypes, built on parts A and B. Each idea was built clean in a private copy, then attacked by someone who hadn't built it, then mended. Figures are cycles over the same search without the idea, at 300 nodes, with a 95% interval drawn by games, unless it says otherwise.

| Idea | What is kept | On its own | Changes an answer? |
| --- | --- | --- | --- |
| Lines | What leaves each head, with a number for each board that was read. It is read again only if one of those boards changed | On top of the next row: 0.91 [0.84, 0.95] in self-play, 0.92 [0.82, 0.96] in wide games, 0.95 at 50 to 99 boards, nothing under 50 | No |
| Royal scan and short fact list | Nothing: captures of a royal are listed a board at a time, and the fact list is made only when asked for | 0.87 [0.83, 0.89] in self-play | No |
| Node once | The node's move list, serving its generator too; options no capture turn can use are left out; creation orders a few at a time | 0.80 [0.67, 0.87] in self-play, 0.79 [0.77, 0.81] in human positions. One small part of it (`lent`, 1% to 2%) is left out below | In 0.4% of searches: where a budget ends, or among turns of equal score |
| Short budget | How often a side's generators just ran dry | 0.39 [0.32, 0.48] in the games where generators run out (about 1 in 15), nothing elsewhere | It is a pruning: 1.8% of the searches in those games |
| Last good reply | The reply that refuted the sibling before, repaired where it no longer fits | 0.90 [0.85, 0.95] in quiescence in check; at main nodes nothing at 300 nodes and 0.94 at 20,000 | In check, where a generator stops on its budget |
| Carried failures | A capture of a royal that made turns fail, as a line in board coordinates, asked again at each new position | On top of all the others: 0.935 [0.918, 0.951] over 713 games nobody had timed, median search 0.980 | No turn is ruled in or out |

**The owner's first question, the cuts.** Carrying them works, and is worth 5% to 7%. A failure may be carried because a capture of a royal reads only certain squares: if those stand as they did, it still captures. The line is asked again at every position, so nothing is taken on trust. 90% of what a generator finds its sibling had just found, so most of the gain is from sibling to sibling. From one turn of the game to the next, failures pay only where generators run out of budget. The attack found one wrong answer: a slide of exactly 256 turns was stored with length 0, and gave a false mate in games past turn 256. It is mended. In 1,144 million pairs of a line and a turn no other was found.

**The owner's second question, the lines' occupancy.** Tables of what stands on each line would save at most 1.8% of search time. Keeping the result pays, as the table shows. The attack found that boards were told apart by a hash that could be fooled on purpose. Now boards get numbers after a full comparison, and nothing is trusted to a hash.

**Two faults in the rules, both mended.** The short budget first divided the position's move count too, which §5.4 forbids; it now divides the 20,000 alone. Carried failures first changed the order of turns with equal scores; that order is now fixed by the position and the scores.

**The idea has a name.** Repairing the last solution, and keeping deduced constraints with their justification, is how dynamic constraint problems have been solved since [Verfaillie and Schiex (1994)](https://dblp.org/rec/conf/aaai/VerfaillieS94).

## Part E: the same search in less time

The profile was flat: no function held 8%. So each hot area got one builder, who could keep only what left every search identical, and one attacker on fresh games.

| Change | Self-play | Human, under 50 and 50–99 boards | What it does |
| --- | --- | --- | --- |
| Small-block allocator | 0.90 [0.84, 0.93] | 0.91, 0.88 | Each thread keeps its own lists of free blocks. A process that plays many games holds about 30 MiB more, and its memory still grows slowly from game to game |
| Evaluation | 0.87 [0.86, 0.91] | 0.93, 0.91 | Loops the compiler hadn't vectorised; placements from a table of 432; a smaller map from facts to net rows |
| Needless work | 0.85 to 0.92 | 0.90 to 0.91 | A quiet node asks for its captures and the defended squares as bitboards, not for a list of every fact. An evaluation isn't made twice |
| Setting up a node | 0.91 [0.89, 0.94] | 0.95, 0.95 | A board's surroundings are read once for all its pieces |
| Best-first step | 0.92 [0.84, 0.98] | no gain | Only boards that changed are bounded again; boxes live in blocks. No gain at 3,000 nodes |
| Judging turns | 0.94 [0.92, 0.97] | 0.96, 0.97 | The check scan asks only for pieces that stand where some royal could be taken from |
| **All of them** | **0.53 [0.51, 0.55]** | **0.69, 0.67** | No count, value or bound differed in 1,193 searches, 136 of them of 3,000 nodes and 199 with part D off |
| **With a profile-guided build at -O3** | **0.46 [0.44, 0.48]** | **0.62, 0.61** | Trained on games of its own; its self-play lines are the plain build's |

**Don't turn on link-time optimisation.** With it the kept lines gave wrong evaluations from the first one on. The cause is the compiler, g++ 16.2 for Windows: in some loops over a `thread_local` object it writes to the program's own copy and not to the thread's. Two small files show it without link-time optimisation. [MSYS2 has it as issue 34789](https://github.com/msys2/MINGW-packages/issues/34789). The merged code hides the address from the compiler, and `check_tls.py` looks for such accesses in a finished program.

**The newer instruction set alone (x86-64-v3) gave nothing** that could be told from noise.

**Parts D and E together**, against parts A and B alone, one repeat:

| Sample, 300 nodes | Part D | Parts D and E | With the profile-guided build | Median search |
| --- | --- | --- | --- | --- |
| Self-play, 25 games | 0.41 [0.37, 0.60] | 0.24 [0.21, 0.41] | 0.20 [0.17, 0.37] | 0.36 |
| Human, under 50 boards | 0.74 [0.71, 0.77] | 0.51 [0.49, 0.54] | 0.45 [0.43, 0.48] | 0.50 |
| Human, 50–99 boards | 0.66 [0.59, 0.73] | 0.45 [0.39, 0.51] | 0.40 [0.35, 0.45] | 0.46 |
| Human, 100–199 boards, 8 games | 0.68 [0.56, 0.78] | 0.50 [0.38, 0.67] | 0.43 [0.34, 0.54] | 0.42 |

**Checks on everything merged.** With part D off, 24 of 24 recorded self-play games are the same line for line, and both suites fail only what the base fails (`fractal-tests` 25, now of 550; `t5d-tests` 5 of 369). With part D on, 19 more of `fractal-tests` fail, none for a wrong answer: 16 hold that every turn searched came from the generator, where a remembered reply is replayed and submitted instead, and three hold pinned counts. In three games 22,853 evaluations inside searches equal a fresh evaluator's. Evaluation takes 44%, 36% and 29% of the time (under 50 boards, 50 to 99, self-play), profiled without the allocator, so NN12's half holds, narrowly under 50 boards.

**Strength, part D on against off, part E in both.** At equal time, 0.05 s a turn: 783 won, 642 lost, 975 without a winner, +20 Elo [+13, +28] over 2,400 games; an earlier 600 gave +13 [-1, +28]. At equal nodes (300): 190 won, 187 lost of 600, +2 Elo [-10, +14], in 0.23 of the time.

**Seen on the way, not built, because they change the search:** turns that differ only in the order of their new timelines lie above 31% to 43% of all nodes; 8% of quiescence generators in self-play are built where no capture passes the exchange test; reverse futility weighed 6,439 nodes in self-play and cut none, with the bootstrap net.

## The 66 proposals

| Verdict | Proposals | Why |
| --- | --- | --- |
| Fractal has it (12) | 1, 6, 12, 20, 31, 33, 36, 38, 39, 40, 58, 59 | 39 is an arm already, NX22 |
| Scan afresh, faster (6) | 2, 41, 56, 60, 61, 66 | 2 is the check scan since G1a; the rest are part A |
| Part D (7) | 15, 17, 18, 19, 34, 42, 55 | 17 and 34 (try a known escape again, repair it) and 15 are the last good reply; 42 and 55 the kept lines; 18 and 19 node once. 17 and 34 were filed as not worth building: that asked what a fresh escape costs, not how often one is looked for |
| Part B (15) | 3, 4, 5, 7, 8, 9, 10, 11, 13, 24, 28, 29, 32, 35, 37 | Kept as reasons and boxes, not as rays. 10 also between positions (part D). 5 and 8 were tried between positions: no gain |
| Part C's arm (6) | 25, 26, 44, 45, 49, 50 | 50 as an extra training target from Fractal's own proofs [NL8] |
| Against a committed decision (6) | 16, 30, 43, 46, 47, 48 | 16 breaks the sum that bounds the generator's order (§5.2). The others give the net worked-out judgements [NI8]; NX2 and NX23 are the allowed forms |
| Not worth building (6) | 21, 27, 62, 63, 64, 65 | Move lists repaired from rays: options are made once a position and serve all its turns. Making them took 5% to 19% of the four games timed with both prototypes. Tried between positions: 1% to 2%, and the cheap key was wrong for 9 of 7,447 lists |
| Not worth building (7) | 22, 23, 51, 52, 53, 54, 57 | A separate table of king destinations: a king move is an option like any other, and its dangers are failures under part B |
| Not worth building (1) | 14 | A rule for equal scores; the one tried did harm (part B's limits) |

## Proposed work

One step a pull request, each measured alone, in this order.

| Step | Work | It stays if |
| --- | --- | --- |
| A | The relation scan in the rules engine, today's source kept as the reference | The facts are equal on the records, random play and random multiverses; no search pin moves; NN12 reads under one half on the desktop |
| B1 | Failures kept for the whole search, with only the changed boards looked at again (points 1, 2 and 6) | The legal turns are equal on the records and random play; the sampled games take less time |
| B2 | Creation orders settled (point 3) | As B1, and the undecided roots are decided |
| B3 | A jump's score shared (point 4) | As B1 |
| B4 | Failures that name a place (point 5) | As B1, and game 983's 55 positions are decided at the chosen budget |
| B5 | The budgets sized again, then NM16's 1,000 games and a match against the search before B1 | No undecided end; no loss of strength |
| D1 | Royal scan, short fact list, kept lines | Every search identical; less time at 50 boards and more |
| D2 | Node once | The same turns with the same scores, for no more of the budget |
| D3 | Short budget, the moves left whole; the seven tests that need whole budgets get a budget of their own | No verdict changed; no loss of strength |
| D4 | Last good reply in check, then carried failures | As D3; ruling 7 |
| E | The seven changes of part E one by one, then the profile-guided build | Every search identical; each still a gain on top of the one before |
| C | One arm: attacks through one piece | Screened on gen-1 data like any other arm |

B1 to B4, D1, D2, D4 and most of E change copied code. Each needs a row in `PROVENANCE.md`, both suites, the commit tier, and the nightly tier before it merges. The shipped walk and the shipped single-use cuts stay as the reference.

## What this note doesn't show

- **Strength at equal time.** The match gave both sides the same nodes. It shows no loss; it doesn't prove a gain, and the time saved isn't turned into Elo.
- **Parts D and E were measured on the bootstrap net, mostly at 300 nodes, on one shared machine.** A trained net moves the shares. Part D's gain in self-play sits in a few wide games; the median column is the typical search.
- **Nothing here was measured on top of the new turn order** (`phase-1c-turn-order`, new-timeline moves last). It keeps self-play games much narrower, so the gains that sit in wide games should shrink: time each step again on top of it.
- **The merge of parts D and E was checked by equality, by both suites and by the matches above, not by the gate.** Two of the repairs in part D (the last good reply and the carried failures) had their last round of checks cut short.
- **The prototypes aren't production code.** They were written to find out what pays. Build from the descriptions above, not from their source.
- **Seconds are for scale.** The machine was shared, and entry 29's games ran on another one.
- **The full mates-in-one run (15,371 positions) and the gate's tiers weren't run** on either prototype.

## Rulings needed

1. **Build part A now, as the dedicated scan of §3.3 item 4?** It changes no result and moves no search pin. **Recommended:** yes, on its own branch, before any more tuning of the search. **Given on 1 January 2027,** together with part E's allocator and evaluation rows, and built: [G1c-safe-speedups.md](G1c-safe-speedups.md).
2. **May part B move the generator's and the detector's pins?** Each step would record them again on purpose, with the reason in its gate report. **Recommended:** yes, after part A, in the order B1 to B5.
3. **What generator budget should B5 aim for?** An earlier build ended the 1,000 games at 5,000 nodes as it did at 100,000, but for two. **Recommended:** 20,000, which leaves a margin.
4. **Keep today's rule for the order of turns with equal scores?** **Recommended:** yes. Changing it once doubled the games that ran to the turn cap.
5. **Add part C's arm to the register, for after gen-1 data?** **Recommended:** yes. It takes the next free number; `phase-1c-search` uses up to NX45, and the pass of 31 December over other engines proposes NX46 to NX50.
6. **Build part D's D1 to D3 after B5, and part E after them?** **Recommended:** yes. E's allocator and evaluation changes don't need part B and could go in right after part A.
7. **May a quiescence node's value depend on what was searched before, where a generator stops on its budget?** Both halves of D4 do that: a remembered reply, or a carried failure, can find what the budget would have missed. §6.2 defines the value from the position alone. **Recommended:** yes, on the matches above, after one more at 3,000 nodes. The tests that take every searched turn for the generator's then have to learn about replies.
8. **Move the release build from -O2 to a profile-guided -O3?** `CMakeLists.txt` keeps -O2 because the copied engine was measured so. **Recommended:** yes for self-play and matches, with the script's own check that every training game is the same; never with link-time optimisation under this compiler.

## How to merge

File this note in `docs/gates/`. Nothing else changes until the rulings. If ruling 2 is yes, §5.2 and §5.4 gain a sentence each at the owner's request; if ruling 7 is yes, §6.2 gains one; if ruling 5 is yes, the register gains one row.

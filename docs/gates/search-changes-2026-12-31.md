# Three changes to the search and to self-play: a proposal

31 December 2026, at the owner's request. This note builds nothing, and it changes neither `docs/SPEC.md` nor `docs/DECISIONS.md`. It is written against the spec's eleventh revision and `phase-1c-search` at `f688099`. "Entry" means an entry of `docs/MEASUREMENTS.md`.

**Ruled on 1 January 2027: yes to all four, as recommended.** The record is [search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md). It also corrects some self-play figures of this note, most of them times. The text below stands as it was ruled on.

**As the search stands, G1c can't pass, and gen 1's games couldn't be trained on.** The search misses 13 of 475 mates in one, and 18 of 1,000 self-play games end undecided: no turn found, and none ruled out [NM16]. Of 400 self-play games from gen 1's kind of start, 208 ran into a cap of 200 turns or 400 boards. Above one in five, §9.2 has the settings looked at again before anything trains. On scratch copies three changes removed nearly all of this:

1. **New-timeline moves last.** A move that makes a new timeline is tried after every move that doesn't, even when it captures.
2. **A mate check at the root.** Before the search starts, every single move that is a turn by itself is tried for mate.
3. **A way out of loops, in self-play only.** When a game has gone round the same turns twice, one turn is played at random.

**Recommended:** yes to all three, in that order. They don't cure NN12, G1c's other open clause. With a few minutes, read the table below and the rulings at the end.

The figures come from two passes made on the same day: this one, and one that read Stockfish, Kairos and Lc0 and tested far more ("the other pass"). A third note of that day, on scanning rays, bears on the same clauses ("How they fit with the day's other work"). All the figures are reasons to build, not results of record.

## What they would settle

| | Today | Change 1 | All three |
| --- | ---: | ---: | ---: |
| Mates in one found at depth one, of NM16's 475 | 462 | 463 | 475 |
| Self-play games that end undecided, of NM16's 1,000 | 18 | 1 | 0 |
| Games that meet a cap, of 400 from gen 1's kind of start | 208 | 81 | 3 |
| Elo against today's order, 300 nodes a turn | | +115 (+88 to +143) | not played |
| Time for 79 self-play games, the same starts in every column | 2,207 s | 74 s | about 40 s |
| Evaluation's share of search time on two workloads; NN12 asks for at most 50% | 36%, 48% | 42%, 48% | not measured |

Today's first three figures are the project's own ([G1c-step10.md](G1c-step10.md) and entry 29). The Elo figure is this pass's. The rest are the other pass's, whose mate check tried travelling moves only.

- **Mates.** NM16's clause needs both changes: going by the mates known from all runs, change 2 alone would find 473 of the 475. It isn't closed by them either. Two mates that today's search finds are lost, at positions where the project's count can't list every legal turn. How the clause is read there is ruling 3 of [G1c-mates.md](G1c-mates.md), and this note leaves it open.
- **Undecided games** become rare, but their cause stays: a turn generator that doesn't finish. Ruling 2 of [G1c-selfplay.md](G1c-selfplay.md) stays open.
- **NN12.** The last two rows were measured with the new relation scan on, a faster way for the evaluator to find attacks and defences, with the same results. Today's engine doesn't have it. Without it both shares are above half: 59% and 69% today, 66% and 70% with change 1. So NN12 needs that scan either way. It is ruling 3 of `ideas-2026-12-31.md` and isn't asked here.

## Change 1: new-timeline moves last

**Today** captures come first (§5.3), even one that makes a new timeline. So self-play spreads out: the 79 games above ended on 36 timelines on average, and on 5 with the change.

**The change.** A move that makes a timeline takes the last place in the quiet band, whatever it captures, or in the optional band if it comes from an optional board. Two kinds keep their place: a move that promotes, and one that the transposition table remembers for the node. This holds at the root, below it, and among quiescence's escapes from check. Quiescence's search of captures keeps its order.

- Only the score changes. Such a capture is still a capture for the late-move cap's count, reductions, rank pruning, killers and history.
- The rule is on the move and not on the turn. A turn that makes a timeline on one board and captures on another still comes early.

**It is the order, not the role weights.** [G1c-selfplay.md](G1c-selfplay.md) named two possible causes for the spread and measured neither: the role weights of §8.1, and the root's order among equal turns. This pass took 243 self-play turn starts with five or more active timelines. The chosen turn makes another one at 65% of them, and at 63% with no score at all.

**What it gained.** Every start was played twice with the colours exchanged, against today's order and with the bootstrap net unless a row says otherwise.

| Played | Nodes a turn | Games | Elo (95% interval) |
| --- | ---: | ---: | ---: |
| The change, with the engine's own budgets (this pass) | 300 | 320 | +115 (+88 to +143) |
| The change | 300 | 800 | +161 (+145 to +179) |
| The change | 3,000 | 348 | +190 (+162 to +219) |
| The change, with a net that seldom calls two turns equal | 3,000 | 360 | +175 (+151 to +199) |
| The root's half alone | 300 | 480 | +145 (+125 to +167) |
| The root's half alone, against the whole change | 3,000 | 480 | −47 (−74 to −20) |
| Captures from optional boards kept as candidates | 300 | 800 | +118 (+104 to +133) |
| Quiet moves alone, as arm NX37 was proposed | 300 | 764 | +20 (+10 to +30) |

All but the first are the other pass's. They gave generator and detector 5,000 nodes where the engine gives 100,000. That may favour the change, because today's order is the one whose generators stop more often. So +115 is the figure for the engine as it stands. Equal scores don't explain the gain: with a net that seldom ties it is about as large.

**What it costs.**

- **Below the root such moves are seldom looked at.** Three rules would leave out captures that make a timeline: the candidate set, the late-move cap, and quiescence's limit of four escapes. Quiet moves that make one fall to the end of their board's ranks, so the cap and board-rank pruning catch them more often. The other pass found that today's search already leaves out replies that matter. What this adds to that isn't known.
- **At the root nothing is struck out,** but a search that is cut short may never reach the last turns. At 300 nodes between a quarter and a half of searches finish no depth, depending on the positions.
- **Known mates in one.** Of 518 known from all runs, today's search finds 486 and change 1 alone 501: six lost, twenty-one gained. With change 2 as well two stay lost, turn 24 of t0database's game 0300 and turn 48 of its game 0703.
- **The data gets narrower.** In 41 games from gen 1's kind of start, turns with nine or more active timelines fell from 27% to 7% with all three changes. §9.2 merges a stack that falls under 2%.

**What isn't known.** No net used here can judge a new timeline. One that can may gain less from this order, or nothing. Nothing was played on the clock. And only the half below the root has outside support, from Kairos's results. The root's half, where most of the gain is, goes beyond them.

## Change 2: a mate check at the root

**Today** the root's generator can run out of budget before it reaches the mating turn. That is how NM16's 13 mates are missed ([G1c-mates.md](G1c-mates.md), ruling 7), and 11 of them are a single move. With fewer nodes more are missed. This pass took 7,600 of NM16's own turn starts and found a mate by one move at 219. At 300 nodes today's search missed 69 of them, and change 1's 50.

**The change.** Before the first iteration the root plays each single move on a copy. If that move alone isn't a legal turn, it is dropped. If it is, and it gives check, the depth-first detector is asked whether it is mate. A proven mate is the engine's turn, reported as a proven win with a lower bound. §6.3 already allows that to a node that skipped turns, so NA9 stays as it is. If there is no mate, the search runs as it does now.

**Every single move, not only those that travel.** The other pass's version tries travelling moves only. Of the 50 above, 7 can be given only by a move within its own board. Trying those too adds about three quarters to the cost.

**Limits.** Each move gets up to 10,000 detector nodes and 100,000 positions held. The check as a whole gets a limit too, because one position here has 81 single moves that give check. No run had such a limit, so its figure is set in the build: high enough that none of the 11 is lost, with travelling moves tried first. The check looks at the clock and the stop flag between moves, and only the main thread runs it.

**What it gained.** No run used exactly this form. As long as the limit on the whole check isn't reached, it should find at least as much as each of these:

| Form | What it showed |
| --- | --- |
| Travelling moves only, 10,000 nodes each, with change 1 (the other pass) | NM16's own count finds all 475 and claims no false mate |
| Every single move, 300 nodes each, change 1 on both sides (this pass) | +35 Elo (+27 to +43) in 1,038 games at 300 nodes a turn. Both sides play the same moves until the check finds a mate, so this shows the size of a gain and doesn't prove one |
| Every single move, 3,000 nodes each (this pass) | About 0.15 ms at a human turn start without such a mate. A self-play search takes about 50 ms with all three changes and the relation scan (the other pass) |

**What it costs.** Two permissions that the spec doesn't give, set out in ruling 2. And NM16's count judges a mate by the same detector that the check asks, so it needs a second judge.

## Change 3: a way out of loops

**Today** nothing in the engine sees a game go round. There is no repetition rule (R5), and a position's key holds its time. With nothing to win, the bootstrap net scores every turn the same, and the same few turns are played until the cap. Change 1 makes this more common: 134 of 1,000 games run to the turn cap, all of them loops, where 39 did.

**The change,** in self-play only. Two turn starts count as the same when four things agree: the side to move, the newest board of every timeline, which timelines are active, and how far each of those lies from the present. When the last 2, 4, 6, 8, 10 or 12 turn starts are the same as those just before them, one turn is drawn at random from the first 32 that the generator yields, and the game goes on. If the generator yields none, the game goes on without it. The draw comes from the game's own seed, so the game can be repeated. The turns before the random one train on their scores alone, because the result is no longer theirs. No rule of the game changes, and the search knows nothing of it.

This is the other pass's rule, but for one point. That pass listed the 32 turns, and NM16's openings with them, in the new order. This note keeps today's order for both, so that NM16's games start where entry 29's did. This pass played it so, with a looser rule for what counts as a loop.

**What it gained.** With change 1, capped games fell from 81 of 400 to 6, and with all three to 3. On gen 1's four set-ups, from entry 29's own openings, this pass saw 39 of 191 games meet a cap with change 1, where entry 29 has 121 of 200. With all three changes 131 games ended in mate and none met a cap. One more was still running when the test stopped, and it had met the board cap in each of this pass's other runs.

**What it costs.** Over the same 400 games, 81 needed a random turn, and 24% of all turns come at or before a game's last random one. Those turns lose their result, which is four fifths of a gen 1 label (§9.3). One that finished no depth has no label left at all. Little of that was there to keep: without the rule 77 of the 81 games ran to the turn cap, and only four ended by themselves.

## How they fit with the day's other work

| Branch or note | What it is | How it meets these changes |
| --- | --- | --- |
| `phase-1c-turn-order` | Change 1, being built at the owner's word since the evening of 31 December | It needs ruling 4 before it goes into `phase-1c-search` |
| `phase-1c-travel-and-checks` | Two more changes to the order, begun the same evening: a fairer score for boards that no piece moves from, and checks first at the root | Both sit behind switches that are off. At the root, checks first and change 1 contradict each other for a move that does both, but that branch's own matches say to leave its root checks off beside change 1's order |
| `ideas-2026-12-31-ray-scan.md` | The relation scan, and a repair of the turn generator | It would build the scan before any change to the order. The repair removes the cause of undecided games. With today's order it played the 1,000 games in 37 minutes of one core, where change 1 took 31, so once it is in, speed may no longer speak for change 1. The caps still do: 343 of those games met one, against 301 today and 140 with change 1. The two haven't been tried together |

## How they would be built and checked

1. **In the order 1, 2, 3.** Change 2 stands without change 1. Change 3 is of little use without it, because 197 of today's 208 capped games end at the board cap, which it doesn't touch.
2. **Each behind its own switch.** Those of changes 1 and 2 are off in `plain()` and under `--heuristics off`, and change 3's is the self-play tool's. No new counter goes into the search's digests. With the switches off, every pin of today comes out unchanged.
3. **Tests.**
    - *Change 1:* a case for each row of §5.3's table that it touches.
    - *Change 2:* a mate, a stalemate, and a check that a quiet move on another board answers, all written from the rulebook; NM15's second half with the check on; and each claimed mate confirmed by a turn generator run to its end. The answer carries a finished depth-one iteration, which the search check asks for. Six cases of the mates suite and one of the protocol's read the root's own search at a mate in one. They run with the check off where they can, and are otherwise changed on purpose, with the reason in the gate report.
    - *Change 3:* a game built to loop, a game that never loops and must not change, and one seed played twice.
4. **Two traps for whoever builds change 2.** Its switch stays out of the shared table's tag, because the helper threads don't run the check and would be refused the table. And under a node cap with several threads, each look at the stop flag takes one node from the shared count.
5. **Then the defaults go on and each pin is recorded once, on purpose:** the bench signature, the search check's default line, both self-play pins and the test inventories. NM16's two counts are run again. So is the sizing of the generator's and the detector's budgets, since entry 28 measured today's order. The CI line that ruling 6 of [G1c-mates.md](G1c-mates.md) holds back can then go in.
6. **A real match before gen 1.** If the match runner is built by then, as ruling 9 of `ideas-2026-12-31.md` asks, its first match after the one against itself confirms change 1.
7. **At G3 changes 1 and 2 get their ablations [P5].** Change 3 is looked at again in G2's report, for the bootstrap's games, and in gen 2's, the first that a trained net plays.

## What would change in the spec

Only the owner changes these. If the rulings are yes, one revision makes them, with those of the other pass's notes.

| Where | What it would say |
| --- | --- |
| §1 and §5.2 | The search never plays part of a turn to find out whether it is legal [NF13]. The root's mate check may play a single move to see whether it is a turn by itself |
| §5.3, its opening and its table [NT3, NT4] | A new row for moves that make a timeline. A turn's sum no longer shows such a capture as a capture |
| §5.5 [NT6], §6.1 step 8 [NA3], §6.2 [NA5] | What that does to the candidates, the late-move cap, the ranks and the escapes from check |
| §5.4 [NT5, committed] | The root may also play the turn that the mate check proved |
| §6's table and §6.3 [NA6, committed] | A detector that terminates having found no legal turn gives a verdict under §5.4 or in the root's mate check |
| §6's table [NA7], §6.1 before step 1, §6.4 | The mate check, its limits and its look at the clock; both changes on the list that G3 ablates |
| §9.1 [ND1, committed] | A mark on a turn that was drawn at random |
| §9.2 and §9.3 [ND4, ND5] | The rule for loops, and the turns that train on their scores alone |

## What this rests on

- **Short searches and one kind of net.** Every match used the bootstrap net, or that net with random values added, at 300 or 3,000 nodes a turn. A game that reached 150 boards was a draw: 340 of the other pass's first 800, and 92 of this pass's 320.
- **NM16's games stand in for gen 1's.** The 400 come from gen 1's four set-ups and from t0database, but with NM16's openings. §9.2's opening generator isn't built.
- **The times hang on a few long games.** The 79 come from every ninth of the 1,000 games: those that start alike under both orders and that today's order finished within 500 s each. When they are drawn again at random, change 1 is 15 to 55 times as fast, and its root's half 2 to 13.
- **A second look.** This pass recomputed the other's match, self-play, mate and share figures from its raw files, and they agree with its notes. The 463, the 79 games and all counts of turns were made from those files for this note.
- **Scratch code** on a busy desktop, with no tests of its own. Counts don't depend on the load.
- **Where the papers are.** The other pass's notes are `ideas-2026-12-31.md`, `ideas-2026-12-31-measured.md` and `gen-1-data-2026-12-31.md`, with the branch `phase-1c-turn-order`. The ray-scan note lies in the worktree `cranky-goodall-fb19ea`. None was committed when this was written, so they are named and not linked. This pass's programs and results are in `build/ideas-2026-12-31-nnue/` of its worktree, which is not in git.

## Rulings needed

**Answered on 1 January 2027, all four as recommended** ([search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md)). What follows is as it was asked.

"As recommended" answers all four. It also asks for one revision of the spec and the register, with the rows under "What would change in the spec", three of them on committed decisions, and for a change under `oracles/`. Ruling 4 is the urgent one, because it holds up work already in hand.

1. **New-timeline moves last: on by default, and into `phase-1c-search`?** The change is being built on a branch of its own, at the owner's word.
    - (a) At the root and below it, each half behind its own switch.
    - (b) At the root alone. At 300 nodes that has most of the gain. At 3,000 it is 47 Elo weaker than (a), and self-play is about four times as fast as today, not thirty. It met fewer caps, 9 in 111 games against 17. But all 17 are loops, which change 3 ends, and so are most of the 9. A no to ruling 3 would speak for (b).
    - (c) Not now. It waits as an arm. NM16's first clause then stays at 473 of 475 even with change 2, and gen 1 at 208 capped games of 400.
    - **Recommended:** (a), for its strength and, with change 3, for the capped games.
    - **The price.** Such moves are seldom looked at below the root. Two known mates in one stay lost even with change 2, both outside NM16's 475. Gen 1's games will hold far fewer wide positions. G3's test of this change will lean its way, because the net will have learned from games that it shaped. And a net that can judge a new timeline may gain nothing from it.
    - **It reopens part of an answer.** On 24 December the eight pruning devices were turned on at once and not after a change to the order, and the cure for the missed mates was left open. This is part of one, since two of the 13 need it. The search named as finished that day becomes the one with this order. Ruling 23 of [G1c-heuristics.md](G1c-heuristics.md) asks that the scorer's other layout be part of any proposal for the root's order. It isn't here: it wasn't tried, and these gains came with the layout as built.
2. **The mate check at the root?**
    - (a) Every single move, on by default behind its switch, within the limits set out under change 2.
    - (b) The same, for travelling moves only. This is the form that found all 475. It misses some mates by a move within its own board: at self-play's 300 nodes, 7 of the 219 one-move mates that this pass looked at.
    - (c) Not now. NM16's first clause is recorded as not met, at 463 of 475 with change 1, and its cure is left to G3.
    - **Recommended:** (a). It needs two permissions, for the root alone, and a no to either means no check:
        - to play a single move on a copy to see whether it is a legal turn by itself. §1 and §5.2 say the search never does, though §6.1 step 5 already does so for the remembered turn;
        - to ask the detector where no generator has stopped, and to play the turn it proves [NT5 and NA6, both committed].
3. **A way out of loops in self-play?**
    - (a) One turn at random, and the game goes on. About a quarter of all turns lose their result.
    - (b) The game stops there with no result. The same share of turns loses its result, and the later ones are never played: over the 400 games that leaves 6,878 turns with a result, where (a) leaves 8,947. §9.2's ends change as well, and so do two committed texts, §9.1's list of ends [ND1] and NM16's words.
    - (c) Nothing. With change 1, 81 of 400 games then meet a cap, still just over the limit, and those games hold 65% of all turns.
    - **Recommended:** (a), in NM16's tool now and in gen 1's generator when it is built. It needs a mark in the game's record for the random turn [ND1, committed], which ruling 2 of `gen-1-data-2026-12-31.md` asks for as well. Matches are not asked about here. For them that note proposes a draw after seven rounds.
4. **How is code checked against the Kairos and ftxi commits that the ideas passes opened?** Neither copy check covers those commits. Changes 1 and 2 widen ideas first taken from Kairos's results, and ruling 11 of [G1b.md](G1b.md), a delegate's decision and still open, keeps such ideas out of the code until this is answered. It is ruling 7 of [G1a.md](G1a.md), with the commits opened on 31 December added.
    - (a) The harness's own copy check reads them as well as its pins. This changes files under `oracles/`. The branch `phase-1c-turn-order` is building it beside change 1.
    - (b) A waiver in `oracles/gate.toml` lets `tools/copy_check.py` name them.
    - (c) The gap stays, recorded, and code is written from the notes alone.
    - **Recommended:** (a), as both earlier notes have it, and before changes 1 and 2 go into `phase-1c-search`.

**What each answer also settles:**

| Ruling | Also answers | Sets aside |
| --- | --- | --- |
| 1 | Ruling 5 (a) of `ideas-2026-12-31.md` | Three open recommendations: ruling 2 of [test-list-2026-12-17.md](test-list-2026-12-17.md), which advised against NX37 in v1; the branch band in ruling 2 of [ideas-2026-12-01.md](ideas-2026-12-01.md); and, for this change, ruling 2 (b) of [test-before-merge-2026-12-02.md](test-before-merge-2026-12-02.md), by which a heuristic goes in on a match |
| 2 | Ruling 2 (a) of `ideas-2026-12-31.md`, except how NM16's clause is read; its ruling 1, for the root's check alone; and which cure is taken under ruling 7 of [G1c-mates.md](G1c-mates.md) | |
| 3 | The self-play half of ruling 1 of `gen-1-data-2026-12-31.md` | The settings of NM16's 1,000 games in ruling 4 of [G1c-selfplay.md](G1c-selfplay.md), also open, which have random turns in the opening only |
| 4 | Ruling 10 of `ideas-2026-12-31.md` | |

## How to merge

- File this note under `docs/gates/` on `phase-1c-search`, beside the other pass's three.
- Nothing measured here goes into `docs/MEASUREMENTS.md`. Each figure is taken again when its change is built.
- Run `python tools/check_docs.py`.

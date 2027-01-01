# Proposal for G3, 15 December 2026: time management that reads the search

On 15 December 2026 the owner asked how Fractal calculates its search time, whether ideas could be taken from Stockfish, Leela, Reckless and Kairos, and then: "Make this a proposal for G3". This note says what Fractal does today, what those four engines do, and proposes what G3 should build and test. The owner answered the four rulings of its first version the same day and asked a further question. An independent agent reviewed the first version and then the revision; its findings are worked in, and what the revision changed after his answer is put to him again under "Rulings needed".

It is written against the spec's eleventh revision and the tree of `phase-1c-search` at `d269a79`, and changes neither `docs/SPEC.md` nor `docs/DECISIONS.md`. Ideas only, no code [NF11, NF12]: the four engines' source was read by agents that reported in prose, each idea is stated here in this note's own words with where it came from, and no line, formula or figure of another engine is in this note. Nothing here has been built or run.

## Summary

- **Fractal's time is a fixed share of the clock, and nothing the search finds changes it.** Each `go` gets a soft and a hard limit from the clock and the count of active timelines; deepening stops at the first complete iteration past the soft limit, and the hard limit cuts an iteration short.
- **All three alpha-beta engines read share Fractal's skeleton and add the same three things to it.** The limit is scaled after each complete iteration by what the search found: a falling score, a best move that keeps changing, and the share of the nodes that went to the best move. Kairos, the one 5D engine, also refuses to start an iteration it does not expect to finish.
- **Two of Fractal's first guesses are open to question on its own records.** The soft limit assumes forty turns to come, where t0database's 464 record games run about 19 turns a side. And a turn usually spends at least its soft limit and at most its hard limit, a fifth of the clock, with one stretch between polls: an iteration can start just under the first and run to the second for a result that may not be used. How much of a clock is left unspent or overrun between those bounds is the first thing to measure.
- **Proposed for G3: seven steps, each its own test arm,** in this order: measure; gate the next iteration; scale the soft limit by the search's own results; estimate the turns to come from Fractal's games; reply at once when one turn is legal; keep the clock from falling when it is low; and more time for a turn on more boards.
- **Every step is computable from node counts and search results,** so it holds on the node clock without reading a clock [NE4]. Every decision taken during a search stays at a complete iteration, as the driver's rule has it; the rest are taken when the `go` starts.
- **The node clock cannot be the only judge.** It does not count the generator's or the detector's work, which grows with timelines, so each accepted step is also shown on the wall clock.
- **Not proposed:** pondering, a bank of unspent time, a net output that predicts the turns left, and Leela's stop rule, which belongs to a tree search.
- **The owner has answered the four rulings of the first version; four are open,** the first of them to confirm the plan as revised.

## What was read

A reading pass of 15 December 2026: one agent an engine read the source that bears on time and reported in prose with file and line references; a second, independent agent then read the same source and held the first's note to it. The checkers corrected 50 statements and added 40 the readers had missed; this note uses the corrected reading. The readers' notes are not in the tree.

| Engine | Repository and commit | How the commit is held | Read |
| --- | --- | --- | --- |
| Stockfish | `official-stockfish/Stockfish` at `96b1f64ec4b4bf725e6e5443fe99d14bac003f81` | `tools/copy_check.toml`, source `stockfish` | `src/timeman.cpp`, `src/timeman.h`; in `src/search.cpp` the start of a search, the iteration loop's stop block, the in-search poll and the root's bookkeeping; `src/search.h`, `src/thread.cpp`, `src/uci.cpp`, `src/engine.cpp` for what feeds them |
| Lc0 | `LeelaChessZero/lc0` at `fd41ee6be74fb8715b60ac5cc34082d650cb856e` | `tools/copy_check.toml`, source `lc0` | `src/search/classic/stoppers/` (the four time managers, the common stoppers, smart pruning) and where `src/search/classic/search.cc` asks them |
| Reckless | `codedeliveryservice/Reckless` at `8d7d1dd88eef69182b16fc10cfda0fc1daabac75` | `tools/copy_check.toml`, source `reckless`: the project's head on the day of the reading is the commit already pinned | its time manager and the iteration loop of its search |
| Kairos | `FirePlank/5d-chess-engine` at `8bfea4a6e8d1cec2cc27cafa387b1bd78c0c94e0` | the oracle harness's pin (`oracles/oracles.lock.toml`); `tools/copy_check.toml` may not name it, so it is listed here | `src/engine/time.rs`; in `src/engine/ab.rs` the iteration loop, the abort test, the root's set-up, the root's scan for a mate in one and the count of boards the mover must play; the interrupt of the turn enumerator in `src/core/hypercuboid.rs`; `src/engine/uci.rs`; its README and two design documents, one of them on verifying mates |

- No commit was opened that the copy checks do not already hold, so no pin is added or moved.
- Kairos was read from GitHub at the pinned commit. Nothing under `oracles/third_party/` was opened.
- **Kairos is a rules oracle of the harness, and some of what was read is its rules code.** To follow where its clock reaches, the pass read the hook by which its turn enumerator is interrupted, its root scan for a mate in one as far as that scan bears on time, with the scan's design document, how it counts the boards the mover must play, and which turns its root enumeration covers. None of that is used here except as the four time ideas the next section names, and no rules logic of Fractal's is to be written from it: Fractal's generator, detector and proof rules stand as they are.
- One tool output of the pass held a whole source file of Lc0's and was kept by the session's harness in a file outside the repository; that file was removed.

## How Fractal sets its time today

`include/fractal/timeman.hpp` and `src/timeman.cpp` (the limits), `src/engine.cpp` (their use), from the time piece of step 8.

- **The inputs** of one `go`, for the player to move: the time left, the increment, the two delays (one a turn, one an active timeline, counted at the turn start), `MoveOverhead`, or `movetime`.
- **The delay** is lost if unused, so it goes into both limits, less the overhead.
- **The soft limit** is the delay, a fortieth of the main time and three quarters of the increment, and never above the hard limit. **The hard limit** is the delay and a share of the main time: a fifth of it with the increment, the share never more than the main time itself. With `movetime` both are that time less the overhead. The header calls each constant a first guess to be tuned at G3.
- **The soft limit is read after each complete iteration:** once it has passed, no further iteration starts. **The hard limit is read during the search:** every search thread polls it, and the first to find it passed halts them all.
- **A search the hard limit stopped** answers with its last complete iteration, unless the interrupted iteration had searched a root turn to its end and held a best above its alpha, whose turn it then gives (`include/fractal/search.hpp`, "The outcome").
- **On the node clock** (`Nodestime` n) no clock is read: a millisecond is n nodes, the hard limit is a node cap and the soft limit a count compared after each complete iteration. Spec §12.3 makes it the default "for net-against-net tests, every Actions shard and self-play". (CI's bench and self-play steps, and NM16's self-play tool, use plain node limits with no clock at all, so no limit of the time manager runs in them.)
- **Nothing else is read.** The limits do not depend on the turn number, the score, the best turn's history or the cost of the last iteration, and the time manager carries nothing from one turn to the next.

## What the four engines do

Stockfish, Reckless and Kairos have Fractal's skeleton: a soft and a hard figure fixed when the move starts, a decision to stop taken only after a completed iteration, and a hard stop inside an iteration by polling. Lc0 is a tree search with no iterations; it asks whether to stop after every batch of evaluations.

| Idea | Stockfish | Reckless | Kairos | Lc0 |
| --- | --- | --- | --- | --- |
| **How many moves the clock must last** | a horizon of moves to come with a cap; the share of the clock grows slowly with the game's ply and depends on how long the clock is | the share grows with the move number | a small fixed guess of own turns to come, because 5D games are short | its default manager estimates the moves left from the ply, by a curve fitted to the distribution of game lengths: near the typical length at the start, falling about one for one as moves are played, down to a floor; it takes the interface's moves-to-go when that is smaller |
| **An iteration that cannot finish** | once a set share of the scaled limit is used, later iterations of that move run at a reduced depth | none: an iteration starts unless the scaled limit has passed | no depth starts once a set share of the target has gone, on the argument that the next depth costs about as much as all before it; and a second test against the hard limit | not applicable |
| **A falling score** | more time when the score has dropped against the previous move's and against a few iterations back; one-sided, a steady or rising score earns nothing | only a drop against the previous search's score lengthens; a steady score already shortens, a rise a little more | more time when the score is under a running average of the iterations' scores, less when it is over | not read |
| **A best move that changes** | less time the longer the best move has held; more for recent changes at the root, older ones counting less | less time the longer the best move has held; more for changes within the last iteration only; also less while the score stays near its average | more time by a decaying count of changes between completed iterations | the smooth manager extends its limit while a rival's visits are rising fast enough to pass the leader |
| **The best move's share of the nodes** | a discount that deepens only when nearly all the nodes went to the best move | a wide factor either way, each thread on its own counts | a discount only when one action took nearly all the nodes and has been stable | smart pruning: stop when the runner-up cannot catch the leader in the visits that are left |
| **A forced or decided root** | a root list of one caps the time | none | a single root action is played at once; so is a mate in one | with smart pruning on: one legal move, a proven win, or every move but one lost, stops at once |
| **A low clock** | less time when behind the opponent on the clock; one move never takes more than a set share of the clock | both limits fall to what is left; the first iteration always completes, whatever the clock | with the clock under a few increments both figures drop to near one increment | its smooth manager caps one move's share of the clock |
| **Carried between moves** | the previous move's score and its stability factor; a factor fixed once a game from the length of the clock; a budget of nodes when nodes stand for time | the previous move's score | nothing | a bank of the time earlier moves did not use |
| **Several threads** | the main thread decides | each thread votes at its own iteration's end, and a majority stops all | the main thread decides | any thread, and a watchdog |

What is specific to 5D, all of it Kairos's:

- **More time for a turn on more boards.** The base time rises for each further board the mover must play this turn, up to a cap: a turn on several boards is several moves' worth of decisions.
- **The delay as a floor.** Unused delay is lost, so the search does not stop before it is used; if a stop test fires earlier, the search goes on but only until the delay ends.
- **The turn enumerator is interrupted too.** Finding a legal turn can take long, so the enumerator reads the same deadline; at the root it is let run on until it has one turn, so that a stop never yields no move.
- **Its "single action" is not "one legal turn".** The root list it tests may leave out moves on optional boards (the checker's correction), so the reply at once is for the only action of that reduced list.

Four warnings the reading gives:

- **The soft figure is a scale, not the expected spend.** In Stockfish the calm product of the factors is well under one, so the typical move ends well before the nominal figure, and a turbulent one runs to the hard limit. A factor taken alone, without the others it was tuned beside, changes the average spend.
- **Virtual-clock modes drift from the wall clock.** Stockfish computes its once-a-game factor in nodes when nodes stand for time, so the same game is allocated differently. Fractal's node clock must give every factor the same inputs in both modes, or state the difference.
- **An interrupted iteration needs guards.** All three alpha-beta engines keep what the interrupted iteration finished, and all three refuse to trust a loss it reports or to forget a mate an earlier depth found. Fractal's proof rules already type an interrupted result (LOWER or none).
- **Carried state goes stale.** In Stockfish it comes from whatever search ran last, whatever its kind and whichever side it was for; in Reckless a new position does not clear it and it can come from an interrupted iteration.

## What fits Fractal

- **The node clock [NE4].** Every factor above reads node counts, scores and the root's turns, none of them a clock. "Elapsed" is nodes on the node clock and microseconds on the wall clock, as the soft limit is today. The same search then makes the same decisions.
- **What the node clock does not see.** Fractal's own reports found it: "The node clock does not see the work that grows with timelines. A 300-node move took 43 s at about 60 timelines", "The node clock does not count a generator's work", and a one-thread game on the node clock "is unbounded too, since the retries never poll the node limit" (`docs/gates/G1c-selfplay.md`, "Delegate decisions"). This is a larger drift than the one Stockfish's warning names. A step that gives wide turns more nodes gives them more real time twice over, and a loss on time cannot show where the costly work is not charged. Hence the wall-clock test below.
- **Complete iterations.** Every engine read that has iterations decides at their ends, as Fractal's driver does. Nothing proposed acts inside an iteration.
- **The proof rules.** Deepening already ends at a complete iteration that proves a win or a loss. Kairos waits for a depth well past a mate's length because its pruning can report a false mate; Fractal's proven claims need no such margin, and none is proposed.
- **The stretch between two polls.** The spec bounds it by the generator's budget. That is a bound in counted work, not in time: the longest stretch is one generator's budget or one detector call, and at the root a retried detector call "whose budget may by then be large" is not ended by the hard limit (`docs/gates/G1c-engine.md`, "What it is"). Kairos's enumerator reads the deadline itself. The stretch, in time, is among step 1's measurements.
- **No figure is taken.** Each number of the steps below is Fractal's own first guess, named in the header with its reason, and then tuned by G3's matches. The engines' numbers were tuned for chess, or for another 5D search, beside factors Fractal will not have. Two of Fractal's present first guesses, the increment's share in the soft limit and the main time's share in the hard limit, are close to figures the reading met in Reckless and in Stockfish. They were written from the design brief before this reading; G3's tuning derives both again from Fractal's measurements.
- **Lazy SMP.** The main thread decides, as now. Reckless's vote is noted for G3's thread tests and not proposed.

## The proposal: seven steps for G3

Each step is a pure integer function with its own unit tests and its own test arm (§12.3: an addition is kept on its test, and an inconclusive test keeps the simpler engine). How an arm is switched on for a match is ruling 7.

1. **Measure first.** On games played with a clock under `Nodestime`, as G3's node-clock matches are, with today's limits. (NM16's self-play tool plays a node limit a turn with no clock, so the limits never run in it; whether Phase 2's self-play carries a game clock is not settled by §9.2.) Measured: the game's length in own turns, and how well the turn number predicts the turns still to come; the nodes of each complete iteration against the one before, by depth; how many searches the hard limit cut, and the share of a search's nodes spent in an iteration that was cut; what a turn really spends between its soft and its hard limit; the best turn's share of the root's nodes; how often the best turn changes between iterations; and, on the wall clock, the longest time between two polls. These size every number below and show which step has anything to gain. A tool's work, with no change to the search beyond counters.
2. **Gate the next iteration.** After a complete iteration, start no further one when the elapsed time has passed a share of the soft limit, the share set from step 1's growth between iterations, or when what is left to the hard limit is less than the next iteration is expected to cost. This is the step with the clearest case if step 1 shows the growth between depths to be steep: today the soft limit stops nothing that started just before it.
3. **Scale the soft limit by what the search found,** after each complete iteration, by three bounded factors: more when the score has fallen (one-sided); more while the best turn keeps changing and less the longer it has held (a decaying count over complete iterations); less when nearly all the root's nodes went to the best turn. The product is bounded by the hard limit. Each factor is its own arm, then the three together, since each changes the average spend (the first warning above). **What the falling-score factor compares with** is fixed here, against the fourth warning: the previous complete iteration of this search, and the value of the engine's own last complete iteration on its previous turn of the same game for the same side. It is never an interrupted search's outcome nor the fallback of a search with no complete iteration, and it is cleared by a new game on every thread, as a new game clears the table, and whenever the position does not continue the game it came from. The self-play tool's "a game alone equals the game in a run" must still hold.
4. **Estimate the turns to come from Fractal's own games.** The forty becomes a small table: for each turn number, the typical number of own turns still to come in games that reached that turn, with a floor, built from the lengths of Fractal's own games and fixed in the source. It needs nothing at run time but the turn number. This is the idea of Lc0's default manager, the typical remaining length given the moves played, measured from Fractal's games where Lc0 fits a curve. A game that was stopped at a cap has no natural length: it counts among the games that reached each turn it played and as ending at none, the usual treatment of records cut short, and the table states the share of its games so treated. Fractal's records already show the forty is long for human play: a count of the move lists of t0database's 464 record games gives 17,830 turns, about 38 a game and 19 a side, the median 18 a side and half the games between 27 and 47 turns in all. Fractal's own games may differ from human games, which is why step 1 comes first. The question the owner asked on this, and the alternatives, are under "The turns to come".
5. **Reply at once when one turn is legal.** When the root's generator is exhausted, not stopped, having yielded exactly one legal turn, a `go` on a clock answers with it and searches nothing. By the spec's rule a stopped generator proves nothing, so a root whose generator was stopped is searched as now. Two things are fixed here: it lives in the search's root, which already pulls its generator, since the engine drives the search only through its public interface; and `movetime` is not a clock for this purpose. One is left to G3's design: what the end record, the `info` lines and a self-play record carry for a turn with no search, which has no score and so no label.
6. **Keep the clock from falling when it is low.** Today, once the main time is under five quarters of the increment, the hard limit takes the whole main time, and a stretch past it longer than the overhead loses the game. Proposed: below a small multiple of the increment, the main time's share of both limits is held under the increment less the overhead, so that each turn returns to the clock at least what it took from it; the delay is still added. The multiple is Fractal's own first guess, in the header with this reason.
7. **More time for a turn on more boards.** The base time rises with the number of boards the mover must play this turn, up to a cap. It reads a count the rules engine gives. Its arm comes last and must pass on the wall clock, where a wide turn's nodes already cost more.

Left out, with the reason:

- **Pondering.** 5DUCI's `go` has no ponder (spec §11), and nothing here needs it.
- **A bank of unspent time** (Lc0's legacy manager). Steps 2 and 3 already return unspent time to the clock, where the next turn's share takes it.
- **Smart pruning and the visit trend** (Lc0). They count visits of a tree search. The node share of step 3 is the alpha-beta form of the same question.
- **Less time when behind on the clock** (Stockfish). It may suit G3's tuning after the steps above; it is not a 5D question.
- **Anything carried between turns beyond step 3's one value.**

## The turns to come

After the first four rulings the owner asked: "should we have a system to predict the number of turns left in the game?" The answer proposed is yes, the small one of step 4, and no more than that until step 1's measurements say otherwise.

- **What the engines read do.** None reads the position. Stockfish and Reckless spend a share that grows with the moves played, Stockfish's also with the length of the clock; Kairos assumes one fixed number; Lc0's default manager fits a curve to the ply. Stockfish and Lc0 also take the interface's moves-to-go when it is given. Lc0's networks can have an output that predicts the moves left. Where a network has it, it enters only the search's request for more time, and only in decided positions; that request is otherwise a test of visits against value, and one of Lc0's four managers acts on it.
- **Why a table by turn number is enough to start.** The soft limit is worked out again each turn from what is left on the clock, so an estimate that is wrong one turn is corrected on the next; what must be right is the average. The table costs nothing at run time, is fixed in the source, and reads only Fractal's own games.
- **A net output that predicts the turns left** is not proposed. It is a change to the net's design and its training (spec §8 and §10), for a quantity the time manager can do without; it would be an experiment arm of a later phase if step 1 shows that the turn number predicts the turns to come badly.
- **An estimate read off the position** (the score, the count of timelines) is not proposed either. A proven win or loss already ends deepening, and step 3 spends more when the score is falling.

## How each step is tested

- **Unit tests,** as `tests/test_timeman.cpp` has now: each function on its edges, no overflow for any `go`, and the node clock's decisions equal for equal searches.
- **Matches on the node clock,** by §12.3's classes: each step an arm against the engine before it. The node clock is deterministic and is what the Actions shards use.
- **A match on the wall clock for what the node-clock arms accept.** Steps 2 to 7 each change how real time is spent, and the node clock does not charge the work that grows with timelines ("What the node clock does not see"). Ruling 6 is how many such matches.
- **Losses on time** counted in every wall-clock match, and required to be none. On the node clock the count shows little.
- **The pins.** The bench and both self-play pins run on node limits with no clock, so no step should move them; each step's commit shows that they did not.

## What it would change in the spec

Only the owner changes these, and nothing here asks for a change before G3's results.

- **Spec §6, row NA7** ("A soft and a hard limit per move from the clock (§11); the generator budget bounds the longest stretch between clock checks", Provisional) would gain the steps G3 accepts: that the soft limit is scaled after each complete iteration by the search's results, and that no iteration starts that is not expected to finish.
- **`docs/DECISIONS.md`, NA7** (Provisional, Retrofittable, G3) would move to Committed with the accepted steps named.
- **Spec §14's Phase 3 row** already lists time management; step 1's measurements would be named among its tools.
- **Spec §11, NE2,** only if ruling 7 chooses a sixth 5DUCI option.

## Rulings given, 15 December 2026

The four rulings of the first version, each with its recommendation, were put to the owner in the session in a few lines each. He answered: "Do it". The session reads that as the four recommendations accepted, as they were then worded. Nothing is built before G3 on that reading, and a different meaning changes only this section. The review's corrections came after his answer: steps 1, 3, 4, 6 and 7 are reworded, how an arm is switched became a ruling, and the reasoning set out under ruling 2 below was not before him. Ruling 5 asks him to confirm the plan as it now stands.

1. **The plan as first written is G3's plan for time management,** its seven steps in their order, each step kept or dropped on its own test. (The alternative was to tune only the three constants the header names.)
2. **Step 7 may read a count of boards to set time.** What follows was added after his answer. The rule it touches is P1, "Facts, not opinions; unweighted counts only in arm NX2", in `CLAUDE.md`'s words "No hand-crafted evaluation of any kind. The net is the only evaluator; unweighted rule-fact counts appear only in arm NX2". The proposal reads P1 as a rule about what scores a position, the evaluator's inputs; step 7 sets how long to think and scores nothing. It is a choice of the time manager's all the same, unlike the per-timeline delay, which is a term of the game's own clock that `go` carries. (The alternative was to leave board counts out of the time manager.)
3. **Step 2 stays in G3,** after step 1's measurements. (The alternative was to build the gate in part c with a first-guess share.)
4. **One wall-clock match confirms the accepted steps together,** not one each. As first written this named steps 2, 3 and 6 and rested on §11's budget; the review found that §11's budget is for Actions, not for the desktop, and that steps 4, 5 and 7 change real time too. It is put again as ruling 6 on its true basis.

## Rulings needed

5. **Confirm the plan as revised.** Since the answer above, the review changed what step 1 measures and on which games, fixed what step 3's falling-score factor compares with, made step 4 a table by turn number, gave step 6 its own reason and bound, and required step 7 to pass on the wall clock; and ruling 2's reasoning, which quotes the clause on unweighted rule-fact counts, was written afterwards. Recommended: confirm. The alternative is to strike or change a step, step 7 above all if P1 is read to cover the time manager.
6. **How many wall-clock matches** (ruling 4, put again). The basis is Fractal's own finding that the node clock does not count the work that grows with timelines. Recommended: one wall-clock match for the steps the node-clock arms accepted, taken together, and a second for step 7 alone, which is the one step that gives wide turns more. The alternative is one for each step.
7. **How an arm is switched.** NE2 (Committed) names five 5DUCI options, so a match runner that speaks 5DUCI cannot turn a step on without a sixth option, an engine setter the runner reaches some other way, or a build for each arm. Recommended: a build for each arm at G3, which changes no committed decision; a sixth option would be a spec change for the owner.
8. **How the turns to come are estimated.** Recommended: step 4's table by turn number, from Fractal's own games. The alternatives are a net output that predicts them, as a later phase's experiment arm, or the single fixed figure tuned.

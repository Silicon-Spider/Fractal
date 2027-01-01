# G1c: the self-play code reviewed, why 18 of 1,000 games ended undecided, and the turn finder

On 31 December 2026 the owner asked for the 1,000 self-play games of 25 December ([MEASUREMENTS.md](../MEASUREMENTS.md) entry 29) to be checked, for the self-play code to be read again and improved, and for the findings to be reported. This is that report. Everything built here that could change a game was built off by default, because it changes what spec §5.4 and NT5 name, and that is the owner's to rule on (the rulings are at the end). **On 1 January 2027 the owner had the turn finder turned on** (ruling 1, given). The q-nodes' own budget stays off.

**Most of this report is about the search of 31 December.** On 1 January 2027 two changes to the order went in: new timelines last ([G1c-turn-order.md](G1c-turn-order.md)), and the travel fix ([G1c-travel-and-checks.md](G1c-travel-and-checks.md)). This branch holds both. What they change comes first.

## On the search as it stands (1 January 2027)

**All 1,000 games end in a verdict or at the cap, with no fault: NM16's self-play clause is met by the search as it stands,** with the turn finder asked after the detector, which is the default since ruling 1 was given. Without the finder 2 end undecided. All runs so far, from [MEASUREMENTS.md](../MEASUREMENTS.md):

| The search | Turn finder | Root retries | Verdict | Cap | Undecided | Entry |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| December | off | 4 | 681 | 301 | 18 | 29 |
| December | before the detector, q-node budget 10,000 | 4 | 735 | 263 | 2 | 35 |
| New timelines last | off | 4 | 857 | 141 | 2 | 30 |
| New timelines last | before the detector, q-node budget 10,000 | 4 | 856 | 143 | 1 | 36 |
| New timelines last | off | 10 | 858 | 142 | 0 | 37 |
| With the travel fix | off | 4 | 854 | 144 | 2 | 31 |
| With the travel fix | off | 10 | 855 | 144 | 1 | 31, its two games played again in 38 |
| **With the travel fix, as now** | **after the detector** | 4 or 10 | **856** | **144** | **0** | 38, and 39 by the tool's own settings |

No run has a fault.

- **The finder is what meets the clause.** At game 252's end a single move is a legal turn. The finder has it after 10 moves tried. The detector stops under 102,400,000 nodes without it, so more retries do not help there.
- **Asked after the detector, it changes little.** None of the slice's forty games changes, and no recorded figure moves: the bench's signature, both self-play checksums and CI's four search-check lines stay as they are. Of the cap's 144 games it cures none.
- **More retries are no cure.** Before the travel fix ten of them left no game undecided (the next section). With it they leave one. So ruling 10 no longer asks for ten.
- **NM16 as a whole is not met:** 463 of its 475 mates in one are found. The mate check of pull request 19 is for those. That pull request leaves the same two games undecided, 252 and 604.
- **The finder is on by default,** in the engine, in `fractal` and in the self-play tool (`--turn-finder off` switches it off there). It is off in `SearchOptions::plain()`, the first search, which the tests compare with. No pin moved.

## On the new order, before the travel fix (1 January 2027)

**This section is about one change only, the order that puts new timelines last, and its first finding no longer holds.** With that order and ten root retries in place of four, all 1,000 games ended in a verdict or at the cap, and the turn finder was not needed for it (the table above, entry 37).

- **The clause was met at ten retries and not at the tool's own four.** The engine itself allows 40; four was set for self-play alone, to bound a game's work. Any number from 10 to 40 gives these same games, and neither self-play pin's checksum moves. NM16 as a whole was not met either way: 463 of its 475 mates in one are found.
- **The finder's reason was time, not NM16.** The root asked its detector in 17 of 42,256 searches, where December's asked in 733 of 23,527. At the two roots where four retries ran out, the finder sees a legal turn at once: a single move at one, and after one dead end at the other. The detector's calls went up to 102,400,000 nodes at the first, about four minutes of one turn, and to 6,400,000 at the second. In timed play the first would lose the game.
- **The one end that the finder left undecided is checkmate.** The detector proves it after 49,344,097 nodes, and with nine retries the game ends so.
- **The cap is mostly loops now.** 134 of the 142 games at the cap stop at the cap of turns. 44 of the 200 on gen 1's four set-ups have no result, and 38 of the 200 on t0database starts. The rule for loops was given the same day and is not built. Ruling 4.
- **The 1,000 games are cheap now:** 36 minutes on four cores, with no speed change and no q-node budget. Rulings 2 and 3.
- **Two machines agree on all 1,000.** At four retries this branch gives the checksum that entry 30 printed on the desktop, by another compiler on another system.
- **The finder follows the new order.** It tries its moves in the order of the node that asks it, so moves that make a new timeline go last there too, by the switch of the root or of the nodes below. A case of its own holds that.

## The short answer, for the search of 31 December

- **None of the 18 undecided games was a hard position.** Every one had a legal turn at its end, and at 17 of the 18 a single move was a legal turn. The engine did not see it.
- **The cause is in the search, not in the self-play tool.** At a node whose generator yields nothing, the search asks the depth-first detector for a turn. Both begin with turns that move on many boards, each of which is one more way to leave a royal to be taken, and both rule failures out in a way that forgets them. Their budgets run out first.
- **What was built against it is a turn finder,** `include/fractal/turn_finder.hpp`, off by default when this was written. It tries every single move, then a search that writes down why each choice failed, then a generator that moves on as few optional boards as it can, then new timelines one after another. It finds a legal turn at all 18 ends in under 2 ms each (on the scale of entry 33), where the recheck gave the detector 102,400,000 nodes and answered three.
- **With it on, 2 of the 1,000 games end undecided, not 18** ([MEASUREMENTS.md](../MEASUREMENTS.md) entry 35). 735 end in a verdict, 263 at the cap, and none has a fault. **So NM16's clause is not met with it either.** The run used a q-node generator budget of 10,000 too, and a scratch build with the speed changes below. None of the 18 games ends undecided in it. The two that do, 102 and 668, are new, and neither is settled: the detector stops there under 102,400,000 nodes too, and at 668 under 2,000,000,000, and it is open whether they have a legal turn or are an unproven mate or stalemate.
- **The cap needed a decision before Phase 2.** 301 of the 1,000 games ended at the cap, 121 of the 200 on gen 1's four set-ups and 87 of the 200 on t0database starts. NQ9 predicts under one in five, and the build prompt says to stop and report above that. The finder is no cure: with it on, 263 games end there, 106 of them on gen 1's set-ups and 71 on t0database starts.
- **The tool now says what happened, checks its verdicts a second and independent way, and can run the 1,000 games by itself.**

## How the review was done

Twelve agents: six readers (the run's figures, the game logic, the runner and the pin check, the root and the detector, the undecided ends, the cost) and a verifier for each, who had to reproduce or refute every finding. 51 findings came back, several of them the same thing seen by two readers: 50 were confirmed, several of them with a cause, a figure or a proposed fix corrected, and one was refuted. The readers were told to open no oracle and no other engine. Then the pieces below were built, each in a worktree of its own and each attacked by agents that had not built it, with faults planted one at a time to see whether a test fails. Four fresh readers went over the whole before it was pushed, and what they found is mended here.

## Why the 18 games ended undecided

Under the default rules only the mandatory boards need a move (T5, T6): the active boards in the present. Every other playable board may be left, and a move that makes a new active timeline in the past moves the present back and can free every mandatory board at once (T8).

| Game | Boards | Timelines | Mandatory boards | In check | Pseudo-legal moves | Single moves that are a legal turn |
| ---: | ---: | ---: | ---: | --- | ---: | ---: |
| 12 | 339 | 56 | 30 | yes | 1,798 | 257 |
| 46 | 80 | 20 | 12 | no | 361 | 0 |
| 52 | 397 | 83 | 24 | no | 3,648 | 667 |
| 130 | 392 | 72 | 3 | yes | 1,588 | 16 |
| 131 | 324 | 76 | 2 | yes | 3,050 | 44 |
| 284 | 289 | 64 | 3 | yes | 1,206 | 3 |
| 340 | 246 | 68 | 39 | yes | 2,723 | 202 |
| 384 | 373 | 87 | 35 | yes | 3,211 | 314 |
| 536 and 632 | 294 | 106 | 1 | no | 1,982 | 11 |
| 584 | 234 | 62 | 2 | yes | 902 | 1 |
| 600 | 287 | 71 | 9 | no | 1,468 | 58 |
| 771 | 173 | 43 | 15 | yes | 1,876 | 199 |
| 815 | 300 | 61 | 29 | yes | 4,624 | 41 |
| 820 | 275 | 63 | 1 | no | 3,122 | 48 |
| 890 | 54 | 14 | 1 | no | 984 | 33 |
| 920 | 179 | 51 | 5 | no | 2,151 | 50 |
| 972 | 298 | 34 | 22 | yes | 2,939 | 144 |

Games 536 and 632 are the same game turn for turn, so the 18 ends are 17 positions.

**What the two searches do with such a position,** read from the code and from counts:

- The detector's first point (one choice for every playable board at once, so one candidate turn) plays every board that can be played, optional ones included, and fills it with moves in list order, so it often makes four or five new timelines at once (five at every point of game 46, four at nearly every point of game 890). Each is hard to realise and says little when it fails.
- One point with many new timelines is walked through the orders in which they can be made, up to k! of them. At game 536's end a single point of about 55 new timelines takes the whole budget at any size tried, 25,000 to 1,600,000 nodes. Each move of an order and each finished order costs a node, but judging an order reads the whole multiverse for captures. So a node costs more the wider the position: from 1.4 to 490 microseconds on a loaded machine.
- Both rule out a failed turn by cutting the space of turns into boxes. The same two boards then fail together again in every other box.

So a larger budget helps little. At 102,400,000 nodes, a thousand times the first budget, the detector found a turn at three of the 18 ends (46, 340 and 890). At nine it stopped, and six games were stopped at two hours of play and recheck together. Entry 29's rechecks showed the detector's weakness and not the positions' difficulty.

## What was built

### The turn finder

`SearchOptions::turn_finder` is `Off` (the budget rule as spec §5.4 words it), `AfterDetector` (asked once the detector's first call has stopped; the default since ruling 1 was given) or `BeforeDetector`. It is asked only at a node whose generator yielded no turn. The steps, each only when the one before found nothing:

1. **One move.** Every pseudo-legal move is played as a whole turn on a copy and put to the submission test, in the order of the search's own scores.
2. **Clauses** (`turn_clauses.hpp`, `turn_finder_conflicts`, 2,000 dead ends; a dead end is a contradiction met or a full turn played that failed). See the notes below.
3. **Fewest optional boards** (`turn_finder_nodes`, 10,000). A second `t5d::TurnGenerator`, whose scorer takes one off for each mandatory board left and each optional board moved on.
4. **New timelines, one after another.** Moves that make a timeline and leave no royal to be taken are played one after another on a copy, in up to four attempts that begin with different moves. The clause search is asked for the rest of the turn after the first new timeline and whenever other boards are due than before, 16 times at most. See the note on game 584 below.

**What it may claim.** A turn it finds is replayed whole and submitted before the search uses it, as the detector's witness is, and is then the node's one turn: the node claims a lower bound at most. Only step 3's generator, exhausted, proves that there is no turn, by the rule any exhausted generator has (NA6). The other steps finding nothing proves nothing. With `BeforeDetector` the detector is asked next. With `AfterDetector` it has stopped already: the root then asks it again under its doubled budgets, and any other node takes its static evaluation, unproven.

**The idea behind step 2, in our own words** (the note `AGENTS.md` asks for; NF12). *Source: the satisfiability literature, not a chess engine. Marques-Silva and Sakallah's GRASP (1996) for learning a clause from each contradiction and going back to the level where it first says something; Moskewicz, Madigan, Zhao, Zhang and Malik's Chaff (2001) for watching two literals of a clause and for choosing what was most often to blame; Luby, Sinclair and Zuckerman (1993) for the lengths between restarts. No solver's code was read.* Treat a turn as one choice for each playable board: leave it, or one of its moves, a jump between two playable boards being the choice of both, with at most one move that makes a new timeline. A royal capture that a finished turn allows rests on a few squares. Each of those squares is on a board that stood before the turn or on one this turn made, so the capture says: *one of these boards must take an option that leaves something else there.* That sentence is a clause, and it holds for every later turn. When the choices and the clauses contradict each other, the choices to blame give a new clause. So a combination that fails is never tried twice, which is what the boxes cannot do.

**What it cannot reach.** It takes each board's moves as they are listed at the start of the turn, with at most one new timeline. So it misses turns that need two new timelines or more, and turns in which a jump lands on a board that an earlier move of the same turn has played, which also makes a timeline (J3). Those are left to steps 3 and 4 and the detector.

**What it costs.** Its limit counts dead ends, and one dead end costs more in a wider position. Step 2 took 0.09 s at most over 1,483 saved self-play positions. Two contrived positions of about 30,000 moves took over 20 s and up to 170 MB before the limit stopped it. It reads no clock and no memory ceiling (ruling 6).

**It asks the rules engine and states no rule of its own.** The boards each move leaves come from `GameState::apply`, the boards still owed a move from `GameState::mandatory`, the captures from `t5d::for_each_royal_capture` and `capture_places`, and the verdict on a finished turn from `GameState::submission_status`. What its plan does take for granted (each board moves once, and the listed moves do not change each other) is written in its header, with the four alternative readings of the rules that break it. The default rules are not among them. A plan that was wrong could cost a turn and never give a wrong result, because every turn is played whole and submitted.

**Why there is a step 4: game 584.** With the first three steps on and a q-node generator budget of 10,000, game 584 took another line from its 21st turn and stopped undecided at turn 26, two turns later than in December. It looked like a mate: two boards were due, one of them had no safe move, and a scratch solver found no legal turn with one, two, three, four or six new timelines. There was a legal turn all the same. Each new timeline wakes one of the opponent's inactive ones (T11), and the seventh would wake one that lies behind the present, which moves the present back to it (T12). So a turn of seven new timelines and one move on the woken board is legal. No step tried that many. Step 4 finds such a turn in 0.04 s, and it finds one at all 19 of the saved positions where only the detector had found one. It is asked last, so no answer of the first three steps changes. Its idea is our own, from the rulebook and from this position.

**What step 4 still misses.** Its list of moves is made once, at the start of the turn. A piece can also make a timeline by jumping onto a board already played in the same turn (J3, J6). A turn that needs even one such jump, onto a board that a plain move of the turn has played, is out of its reach. One position like that was reached by playing on from the saved ones, among 46,886 turn starts, and another was known from an earlier random game: the first needs one such jump. At the second the detector's own turn has seven, and a legal turn with five was found. The detector answers both. A wider form that would find them was tried and costs about twenty times as much at every mate. If it is ever wanted, it belongs after a detector that has stopped.

**What step 4 costs.** A dead end is not the measure of its work, since each clause search plays every move once before it can meet one. That is why the number of clause searches is limited too. The slowest position met by playing on takes 0.19 s, and the worst of the positions built for it, 222 playable boards with 93,733 moves, 9.6 s. The time grows with the number of moves.

### A generator budget for the quiescence nodes

`SearchOptions::quiescence_generator_nodes` (0, the default: the same 100,000 as every other node). The slice (every 25th game, forty in all) spends 277 of its 287 million generator nodes at q-nodes, 104 million of them at q-nodes not in check. In games 300 and 890 every one of the 256 generators stopped at q-nodes in check had yielded no turn. At 10,000 the slice took 344 s where it took 1,230 s (both on a scratch build with the speed changes below), with 30 verdicts, 10 at the cap and none undecided. It changes ten of the slice's forty games, and **nobody has measured whether it plays worse**.

### The self-play tool

`tools/bench/selfplay.hpp` holds the definitions. No game, record or checksum moves at the default settings.

- **It checks its verdicts a second way.** The old cross-check used the same elimination code that had produced the verdict. Every mate and stalemate now also goes to the naive detector, which shares none of it, under 1,000,000 nodes and 5,000 positions held. On 153 verdicts from games capped at 60 boards it agreed at 99, contradicted none and ran out at 54. At six mates of 62 to 183 boards it ran out every time, so in wide positions it seldom confirms.
- **It says what happened.** A game's line of data now gives what stopped an undecided root, how many turns were forced, and how often memory stopped a search. An undecided game that repeats another turn for turn is named as the same game.
- **A failure inside the search is a fault,** where it used to pass as an undecided end.
- **The recheck asks the turn finder first.** It answered the six ends tried within 5 ms each. The old recheck had answered two of those (46 and 890), stopped at three and not finished one.
- **It runs the 1,000 games by itself.** `--games` takes a list. `--jobs J` plays on J threads with the same bytes of output but for the seconds. `--journal FILE` keeps each game as it ends, so a run that is stopped goes on where it was. `--progress` says what each game is doing. `--recheck FILE` rechecks the undecided ends of finished files without playing a game again. December's forty processes, runner script and two recheck queues are now two commands:

  ```
  fractal-selfplay --records build/t0db --no-recheck --jobs 4 --journal run.journal --progress --commit "$(git rev-parse --short HEAD)" > run.txt
  fractal-selfplay --records build/t0db --jobs 4 --recheck run.txt
  ```

- **`--combine` replays every game** from its record and refuses a file whose fields its own games contradict.
- **It can play with the new settings:** `--turn-finder off|after|before` and `--quiescence-generator-nodes N`. A run's settings now name every option of its search, so runs of two different searches can't be combined.
- **A failed write is an error,** where a run on a full disk used to end with status 0.
- **What its checker found and mended.** Two runs started on one new journal wrote over each other's lines. A run started with a standard stream closed wrote its text into the journal. A commit name of two lines made a journal that could not be gone on with. A journal read short would have been cut there. A root that the turn finder proved to have no turn was counted only when the finder was asked after the detector. A recheck's answers were lost when it was stopped. Six of the thirty faults the checker planted were caught by no case; they are now. The last readers found one fault more: a journal line that a full disk cut short was written again when the run ended, and the journal was refused from then on.

### The pin check

`tools/check_selfplay.py`, with no pin moved.

- **A mismatch now lists the forty games,** each with its end and a hash of its record, so two machines' logs show which game differs.
- **A run stopped by the time limit names the game it was in,** and `--output FILE` keeps what the run printed.
- **A run with record games missing is refused** with status 2, where it used to show only as another checksum.
- **A check that is killed stops the tool too.**
- **Still open:** a record file that is emptied or cut short is not refused, because the pin holds the records' numbers and not their text. A check shows it only as a mismatch, and `--record` would record from it. The cure is a hash of the text in the pin, at the next deliberate recording (ruling 7).

## What was measured

Entries 33 to 35 of [MEASUREMENTS.md](../MEASUREMENTS.md) hold the figures and how they were taken.

- **At the 18 ends** the finder gives a legal turn every time: a single move at 17, the clause search at game 46.
- **Inside the searches:** 1,084 saved positions had no single move that is a turn. The clause search answered 863 of them, step 3 proved that 118 have none, step 4 answered 19, and 84 were left to the detector, which proved all of them mated.
- **On all 30,512 turn starts of t0database** the clause search and the detector never disagree. It finds a turn at 29,882 of the 29,883 that have one.
- **Against every turn within its reach, listed by brute force,** at 249,123 drawn positions, the clause search finds one exactly when there is one. Its last change was checked in the same way at 5,021 positions more.
- **The search with the finder on** was held to an exhaustive solver over 9,348 searches of drawn positions, in which the finder gave 17,716 turns. The solver settled 33,413 of the 37,749 claims of a proven mate and 27,430 of the 27,495 verdicts, and none of those was false. The rest were too large for it and were not checked.
- **Away from the saved positions,** at 46,886 turn starts (those and what was reached by playing on from them) and 14,073 drawn wide ones, no turn was illegal, with step 4 as first built.
- **With the finder off** the search is what it was: 3,999 random settings, each run twice, gave the same results, node reports and counters as the commit before it. That was before the clause search and step 4 were added; on the final code the bench's signature and the short self-play pin hold.

## The other findings

| Finding | What was done |
| --- | --- |
| The cap rate is 301 of 1,000: 121 of 200 on gen 1's four set-ups, 87 of 200 on t0database starts | Ruling 4 |
| 35 of the 44 games that start where another starts replayed it turn for turn, although their node counts differ. Spec §9.2 says the jitter prevents that. All 44 had openings of at most three turns | Ruling 5 |
| The verdicts' cross-check used the generator's own elimination code, so "0 faults" was weak evidence | A second check by the naive detector (the tool, above). On 153 verdicts of games capped at 60 boards it agreed at 99, contradicted none and ran out at 54 |
| About 3% of the engine's turns were forced: the root searched only the one turn it was handed | Counted by the tool now. Searching several is left for later |
| A search that failed inside (a generator that threw, a witness rejected) could pass as an undecided end | A fault now |
| In timed play one generator or detector call can overrun the clock many times over: `go movetime 2000` at game 890's end gave no move after 12 to 21 s | Not built. Ruling 6 |
| Each root retry repeats the smaller ones: 1.5 of 3.1 million nodes | Left: 23 of 23,527 searches retry |
| Entry 29 leaves out two of the tool's tables | They are only in the forty range files on the laptop: keep them |
| `selfplay-slice` runs twice on a push that moves the pins when a pull request is open | Left to the owner: a workflow |
| `fractal` ends with status 0 when its output cannot be written | Left: outside this piece |
| One finding was refuted: giving up the abstract check sooner does not help | Nothing |

## What was left out, and why

**Speed changes to the copied engine.** Four changes to `engine/src/check.cpp` and `hypercuboid.cpp` were tried in a scratch copy: the set scan before the line scan when captures are listed, one list of captures shared by the two readers of it, a flat table for the abstract check's memory, and the last branch of an order played in place. Together they took game 890 from 289 to 46 s, game 46 from 24 to 8 s, and changed no count and no checksum. They are not in this branch: G1b's ruling 11 says that no copied file changes in part c. Ruling 3.

**A better detector or generator.** Choosing fewer boards first inside the detector answered six of the eight ends it was tried on (not 771 or 972), but moves the pin in `engine/tests/test_detectors.cpp`. If the generator and the detector are later changed to remember why turns fail, the finder's second step does the same work twice and should be looked at again. Ruling 1 gives that road as an alternative.

## Checks

**Faults planted.** Each piece was given faults one at a time, by its writer and then by an agent that had not built it, to see whether a test fails. Those that no test caught have one now, except the few that change nothing that can be seen.

| Piece | Faults | Change nothing |
| --- | --- | --- |
| The finder as it stood without the clause search, and its use in the search | 55 by the writer of its tests, 23 by its checker, nine of which no case had caught | 4 |
| The clause search | 61 by the writer of its tests, 10 by its checker | 3 |
| New timelines, one after another | 48 by the writer of its tests, 41 by its checker | 4 |
| The self-play tool | 83 and 84 by its two builders, 30 by its checker | |
| The pin check | 50 by its builder, 22 by its checker | |

Run on 31 December 2026 on the final code, on the machine of entry 33.

| Check | What it printed |
| --- | --- |
| `t5d-tests` with its inventory | 29 suites as recorded |
| `fractal-tests`, the whole suite | 594 passed, 0 failed, in 27 suites (536 in 26 before this work). On the scalar path too, in the three parts CI runs |
| `check_inventory_split.py`, both lines of the workflow | 594 cases, each in exactly one part or named as left out, on both lines |
| `check_provenance.py` | 221 copied files, 0 failing; no copied file changed here |
| `check_docs.py` | 0 problems |
| `copy_check.py` | exit 0, the three waivers that were there before |
| `check_search_calls.py` | 24 search sources, 0 findings |
| `harness.py verify` | exit 0 |
| `harness.py gate --tier commit` | exit 0. It is a smoke test and gates no ruleset |
| `check_bench.py` | 10783869319108338455, as pinned |
| `check_selfplay.py --short` | 4379147599067268971, as pinned |
| The slice, `fractal-selfplay --slice --no-recheck` | 3231556643579234487, as pinned: 29 verdicts, 10 at the cap, game 600 undecided as recorded, no fault, no stop by the memory ceiling. By the final code on the scratch build with the speed changes, which give the same checksum |
| The tools' own tests | 233 run, all passed |
| The new cases under the sanitisers | 58 pass under address and undefined behaviour on both kernel paths, and under the thread sanitiser, with no report |

The inventories are recorded by `run_tests.py --write-inventory` with each job's own options, because cases were added: `test_selfplay.cpp` 29 to 47, `test_engine.cpp` 24 to 25, and `test_turn_finder.cpp` 39, new. No case is gone.

Four existing checks were changed for the new options, and no recorded number moved: the digests of `test_search_heuristics.cpp` leave out the finder's counters and hold them to zero, `search_reference.hpp` allows the finder's turn as it allows the detector's, and the lists of options in `test_tt.cpp` and `test_mates_in_one.cpp` hold the four new ones.

### On the merged tree, 1 January 2027

Run again after the merge of the travel fix, on the same machine.

| Check | What it printed |
| --- | --- |
| `t5d-tests` with its inventory | 29 suites as recorded |
| `fractal-tests`, the whole suite | 616 passed, 0 failed, in 29 suites. On the scalar path too, in the three parts CI runs |
| `check_inventory_split.py`, both lines of the workflow | 616 cases, each in exactly one part or named as left out, on both lines |
| `check_provenance.py`, `check_docs.py`, `check_search_calls.py` | 221 copied files and 0 failing; 0 problems; 24 search sources and 0 findings |
| `copy_check.py` | exit 0, the waivers that were there before |
| `harness.py verify`, `harness.py gate --tier commit` | exit 0 both, with the opened commits that the copy check reads since the order went in. The gate is a smoke test and gates no ruleset |
| `check_bench.py` | 8050456387791927434, as pinned with the travel fix |
| `check_selfplay.py --short` | 15247912593132882981, as pinned with the travel fix |
| The slice, `fractal-selfplay --slice --no-recheck` | 16925465164101564386, as pinned with the travel fix: 33 verdicts, 7 at the cap, none undecided |
| The tools' own tests | 233 run, all passed |
| `test_turn_finder.cpp`, `test_selfplay.cpp` and `test_search_neutral.cpp` under address and undefined behaviour, widest path | all cases pass, with no report |

The six inventories are recorded again by their own command. Against the base, `test_engine.cpp` goes from 24 to 25, `test_selfplay.cpp` from 29 to 47, and `test_turn_finder.cpp` comes in with 41. No case is gone. The case of a recheck that no search answers looks for its game now, since the order decides which it is, and a driver with killer hits takes seeds 121 and 122 in place of 103 and 104. The searches recorded before the order was built are held with the order off, and their numbers did not move.

**What the travel fix asked of the finder.** Its first step tried a move by what it scores above leaving its own board. A jump onto another playable board plays that board too, and what it scores there was 0 until the travel fix. It is counted now, so the turns of one move are tried in the order of their sums, as the node's own generator has them. Two cases hold that, and each of two planted faults fails one of them.

**With the finder on by default** (the commit `e931bbc`) the same list was run again, and no recorded figure moved: both suites, the bench's signature, the short run, the slice, the four search-check lines and the harness's two checks. 19 cases of the tests changed. Most of them keep a search from finding its turn on purpose, and the finder found it for them, so they now switch it off; the rest held the old default. No check was taken out, no case was added, and no inventory moved, so the sanitiser jobs' projections below stand. Before that commit CI had passed on this branch in all 26 jobs of its two runs (`f5c0339`).

**A test of the base is mended here.** A case of `test_search_neutral.cpp` gave a scorer values that were gone when it read them, and CI's two address-sanitiser jobs that run the suite fail on it on `phase-1c-search`. Pull request 19 has the same mend, word for word.

### The sanitiser jobs

Each job is projected before a push by the rule in [G1c-driver.md](G1c-driver.md) (rulings 44 to 46). A base is the seconds outside the job's test step plus the step's own, from that report's standing bases taken through the last push's instruction ratios. r and T are the growths: the new cases' user seconds beside those of the suites as they stand, on one machine under the same sanitisers. The new cases of a divided part are its share of the 162 s by which the first half grows. The machine was loaded and the pairs were not made back to back, so a growth can be off either way, and only the new cases were timed, not the old ones again. No job is near its mark but the two that were divided or relieved.

| Job | Base | New cases beside the suites as they stand | Growth | Projection | Mark |
| --- | --- | ---: | ---: | ---: | ---: |
| Address and undefined behaviour, widest path | 601 + 1,682 x r | 344 s beside 3,834 s | 1.090 | 2,434 s | 2,700 s |
| Scalar path, first half, as it was | 283 + 2,275 x r | 310 s beside 4,347 s | 1.071 | **2,720 s** | 2,700 s |
| Scalar path, first half, divided | 283 + 1,185, its new cases 46 | | | 1,514 s | 2,700 s |
| Scalar path, third part | 283 + 1,090, its new cases 116 | | | 1,489 s | 2,700 s |
| Scalar path, second half | 283 + 2,232 | none | 1 | 2,515 s | 2,700 s |
| Thread, the suites that start threads | 171 + 1,129 x T | 657 s beside 1,315 s | 1.499 | 1,864 s | 2,400 s |
| Thread, the other suites, with the finder's cases | 181 + 1,765 x T | 738 s beside 2,558 s | 1.288 | **2,455 s** | 2,400 s |
| Thread, the other suites, without them | 181 + 1,765 x T | none | 1 | 1,946 s | 2,400 s |

- **The first scalar-path half passed its mark, so it is divided once more** (ruling 46), in a commit of its own that was pushed alone. Its two runs passed every job. The two parts' test steps took 799 and 786 s, and 970 and 879 s. By these the third part is the dearer of the two: its base would be about 1,250 s and its projection about 1,650 s, still under the mark.
- **The finder's cases are a suite of their own,** `tests/test_turn_finder.cpp`, and neither thread-sanitiser job runs it. Ruling 37 leaves out the single-thread search suites, since they start no thread and there is no race in them to find. The finder in a search of four threads is a case of `tests/test_engine.cpp`, which the first of those jobs runs. All 58 new cases, the finder's among them, were run once under the thread sanitiser here and passed, with no report. Ruling 9.
- **After the merge** each step is also multiplied by the new order's growth, as [G1c-turn-order.md](G1c-turn-order.md) estimated it without a sanitiser. The travel fix's growth is its report's estimate: 1.019 at most for the first half's suites, taken here for the widest path too, and 0.996 for the second's. The two cases added since cost under 1 s beside the finder's suite's 43 s in a plain build, and are not counted. Every job is under its mark, and the second half has 48 s of room. On the base CI has run that half to its end five times since the new order, in 1,253 to 2,337 s.

  | Job | Projection after the merge | Mark |
  | --- | ---: | ---: |
  | Address and undefined behaviour, widest path | 601 + 1,682 x 1.090 x 1.017 x 1.019 = 2,501 s | 2,700 s |
  | Scalar path, first half | 283 + (1,185 + 46) x 1.019 = 1,537 s; the order's 0.990 is not taken off | 2,700 s |
  | Scalar path, third part | about 1,650 s by its own two runs, above | 2,700 s |
  | Scalar path, second half | 283 + 2,233 x 1.061 = 2,652 s; the travel fix's 0.996 is not taken off | 2,700 s |
  | Thread, the suites that start threads | 171 + 1,129 x 1.499 = 1,864 s; the order's 0.94 is not taken off | 2,400 s |
  | Thread, the other suites | 181 + 1,765 = 1,946 s; the order's 0.994 is not taken off | 2,400 s |

## Rulings needed

1. **Turn the finder on, and where?** **Given on 1 January 2027: on, after the detector.** The session recommended it so, asked "Should I turn the turn finder on by default in #15?", and the owner answered "Turn the finder on". The session reads that as `AfterDetector`, and as allowing the two things below that §1, §5.2 and NF13 do not have. The spec's own words are not changed here: they are owed in its next revision, §5.4 to read "the node asks the depth-first detector for one legal turn, and the turn finder once its first call has stopped". What was asked: Spec §5.4 names the detector as the step after a generator that yields nothing, and NT5 says that "the root always plays a legal turn", which 18 of 1,000 games did not in December. Two more sentences bear on it: §1 has the search never check a move's legality itself, and §5.2 has it never apply moves to find out whether they are legal [NF13]. The finder plays a whole turn on a copy and puts it to the submission test, which is legality of a turn and not of a move, as for the hint in §6.1 step 5. Step 4 also asks, after each move of a turn it has only begun, whether a royal can be taken as the boards stand, and takes the move back if so. It claims nothing about that move in any other turn. It was proposed as `AfterDetector`. It takes the 1,000 games from 2 undecided to none (entry 38). It acts only where the detector has stopped. **No recorded figure moves:** with `AfterDetector` as the default in a scratch build, the bench's signature and CI's four search-check lines print as pinned, and neither self-play pin's checksum moves. No match has been played with it, so its strength is not known. The alternatives were: `BeforeDetector`, this report's first proposal, which answers sooner but moves more games and was not played on this search; off, with the clause not met by 2 games of 1,000, or by 1 with ten retries; or a change to the generator and the detector themselves, which is copied code, moves its pins and would need a ruling of its own (ruling 3 covers only four changes that move none).
2. **A quiescence generator budget of 10,000?** *Proposed, changed on 1 January 2027:* no; the option stays at 0. It was proposed to make the 1,000 games cheap, and the new order has done that. Nobody has measured whether it plays worse. If yes, it needs a match first.
3. **May the four speed changes to the copied engine go in,** one at a time, each with the old path kept as the reference and the nightly tier before it merges? *Proposed:* yes, as a piece of its own, and after part c closes, since self-play no longer waits for them. Their gain was measured on the old order's positions and should be measured again on the new order's before the work is begun. If not, self-play runs at today's speed.
4. **The cap (NQ9).** In December 60% of the games on gen 1's own set-ups ended with no result, and 44% on t0database starts. This ruling first asked that the order of moves that make a new timeline be looked at, and that has been done: on the search as it stands it is 22% and 20.5% (entry 31; 44 of 200 games and 41 of 200 in entry 38), where NQ9 predicts under one in five. With nine timelines or more active the engine makes another at 32% of its turns, where it did so at 78% in `G1c-selfplay.md`'s table 4. 135 of the 144 games left at the cap stop at the cap of turns, and the rule for loops is given ([search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md), ruling 3) and not built. *Proposed:* no gen-1 games until that rule is in and the rate has been measured again. If gen 1 starts as things stand, about a fifth of its games have no result to learn from.
5. **Equal starts (spec §9.2).** *Proposed:* in Phase 2 drop a game whose turns equal one already kept, and do not count on the jitter. If not, repeated games are weighted twice or more.
6. **Timed play:** a clock limit on each generator and detector call, in timed play only (`t5d::SearchBudget::max_time`), and the same for the finder's steps before it is used there, with a cap on what its clause search may store. *Proposed:* yes; node-limited play stays as it is. If not, timed play can overrun its clock by many seconds in a wide position, with the finder or without. **It matters more since ruling 1 was given:** the finder now runs in timed play too, after a detector that has stopped, and reads no clock.
7. **The pin check's own choices.** Built, to confirm or reverse: missing records are an error with status 2, and the games' hashes are printed only when a check fails. To be built, if you agree: the pin holds each game's hash and a hash of the records' text from its next recording on, and the two workflows keep a failed run's output as an artifact. *Proposed:* all four. Without the last two, a mismatch on one machine still has to be run again elsewhere to find the game. The other way for the first two: missing records show as a mismatch with status 1, and a check that passes prints the forty hashes too.
8. **The self-play tool's own choices.** *Proposed,* all as built, and any one can be turned round alone: the second check is on by default and holds at most 5,000 positions; a game with a fault is counted as a fault and not by its end; `--recheck` ends with status 1 when an end is still unanswered; and games kept by a journal stand for the "played again" of `G1c-selfplay.md`'s ruling 17. The other way round: no second check unless it is asked for; such a game is counted by its end; `--recheck` ends with status 0 once it has run; and the games around a stopped one are played again, so a run gone on with from its journal, entry 35's among them, does not count for that ruling.
9. **The sanitiser jobs.** *Proposed:* confirm that the scalar-path pass is three jobs, and that the turn finder's suite is left out of both thread-sanitiser jobs by ruling 37's rule. The alternative for the second: it runs in the job of the other suites, which must then be divided too, for one more build on every push. If the first is not confirmed, the first two parts are one job again, 20 s past its mark, and the mark or the cases have to give way.
10. **How often does self-play's root ask its detector again?** Four times now, set by a delegate on 5 December for you to confirm or reverse (`G1c-selfplay.md`, ruling 3), where the engine's own default is 40. An earlier form of this ruling asked for ten. *Proposed:* leave it at four, now that ruling 1 is a yes. With the finder on no root asks twice, so the number changes nothing in the 1,000 games. Without the finder ten is not enough either. The one thing it may still be for is a mate too wide to prove in five calls, as at the end of game 236 in entry 36, which took nine retries. The alternative: ten, which bounds one root at 204,700,000 detector nodes, a few minutes.

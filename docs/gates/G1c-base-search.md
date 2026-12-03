# G1c: the base of the search

The first piece of step 8 of spec §14.2: what a search returns, the option scores the turn generator orders turns by (§5.3), the candidate set (§5.5), the budget rule (§5.4), and plain alpha-beta over whole turns to a fixed depth with the proof rules of §6.3. It has no transposition table, no hint, no iterative deepening, no quiescence, no pruning, no clock and one thread: those are the pieces after it. It is on `phase-1c-search`, cut from G1b's closing commit `22710a2`, under the conditions of `docs/gates/G1b.md` ruling 11.

**Result.** The base search is built, equals plain minimax where it must, and reported no false mate anywhere it was tried.

- **NM15, first half.** With the candidate limit off, its value equals plain minimax written apart in the test on all 366 comparisons: 82 positions of tiny multiverses at depths 1 to 3, with the bootstrap net and a test net.
- **NM15, second half.** With the limit on, the same 366 comparisons give 31 proven mates and none is refuted. The limit changed the value in 7.
- **On every t0database turn start,** 23,308 of them at depth 2 under a limit of 1,000 nodes: every root turn replays as a legal turn, a turn is returned exactly where the rules engine's detector finds one, and each of the 1,045 proven mates is a checkmate by the detector. No finding, with either net, with the limit on or off.
- **The generator's budget stopped 43 generators in 1,108,603** on those positions (bootstrap net), each time by its node count. The detector then supplied a turn 38 times in 39.
- **24 test cases** pass, and two long ones. 33 planted faults: 32 fail a case that is not a pin, and the other one is harmless.
- **A new CI check** holds the search's sources to the calls CLAUDE.md forbids them.
- **A delegate decided seven questions** the spec's text leaves open, one of which goes past the words of two Committed decisions. They are rulings 1 to 6 below, for the owner to confirm or reverse.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/search.hpp`, `src/search.cpp` | Values and mate scores, `SearchResult`, the ordering values, `BandLayout`, `OptionScorer`, `SearchOptions`, the counters, the test seams, and `Search` |
| `tests/test_search_base.cpp` | 24 cases and two long ones; the reference minimax |
| `tests/mate_positions.hpp`, `tests/test_symmetry.cpp` | The hand-built checkmate and stalemate of Fractal's own symmetry test, moved unchanged to a header so that both suites read them. No case of that suite changed |
| `tools/check_search_calls.py`, `tools/tests/test_check_search_calls.py` | The check on the search's sources, and its own test of planted offenders |
| `tools/bench/fractal_searchcheck.cpp` | `fractal-searchcheck`: the search held to the rules engine on recorded games |
| `.github/workflows/ci.yml` | Two steps more in the Linux and Windows jobs, one in the ARM job |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`, because a suite was added: `test_search_base.cpp`, 24 cases. No other line moved |
| `AGENTS.md` | One line in the list of checks, added by the delegate (ruling 5) |

- **A value** is an integer. The side to move at a node `p` turns below the root, with no legal turn and in check, scores −(32,256 − p). The constant is `kScoreClamp` + 255 + 1, so every mate score lies outside the evaluation's clamp of ±32,000, as G1b's ruling asked, and a sooner mate scores further out. Stalemate is 0.
- **A result** is a value, a bound (exact, lower, upper or none) and a proven bit. A node that skipped a turn for any reason returns a lower bound or nothing. A mate score is only ever carried by a proven result; an unproven one is replaced by ±32,000 with no bound.
- **Nothing assumes a score negates when the side to move changes.** Negamax's negation of a child's result is the only negation in the file.
- **Option scores** are integers in bands set for each position from its number of playable boards (below). The generator's interface takes doubles; every double given to it or read from it is an integer converted exactly, and `exact_integer` is the one place a double is read.
- **Ordering values** [NT4]: one integer a piece kind, the mean of that kind's own-side material weights in the loaded net over the 64 view squares and the five stacks, rounded toward minus infinity. Captures are ordered by the rank of the victim's value, then the attacker's, lowest attacker first. The bootstrap net gives pawn 100, rook 350, knight 400, bishop 450, queen 1,200 and the king 0. It gives 0 to the six kinds outside gen 1 as well, since it holds no weights for them.
- **The candidate set.** Every legal turn at the root. Below it the node stops pulling when the generator's `bound()` is below zero, which the bands make mean that every turn left plays a quiet move on an optional board. While the node has searched no turn, or its best is a mated score, the limit does not apply.
- **The budget rule.** A generator may spend `generator_nodes` plus the position's move count, and hold `generator_stored` positions. Stopped with turns yielded, the node uses them and returns at most a lower bound. Stopped, thrown or unbuildable with none, the node asks the depth-first detector under a second budget, replays its witness whole (each move pseudo-legal and applied, then the submission test) and searches it. If the detector stops too, the node takes its static evaluation, with no bound and the proven bit clear.
- **Verdicts** come from an exhausted generator that yielded no turn, then `in_check`. A detector that terminates having found no legal turn stands for the exhaustion (ruling 1). `in_check` is asked nowhere else. The search calls neither `outcome` nor `has_legal_action`, and nothing from `t5d/legal.hpp`.
- **A node limit** stops the search at the same node every time. A child cut short is never used.

## How it was made

- **The design is the session's;** one delegated agent built it from that design in two passes, and the session read the header and the source, ran the suite, planted the faults again and ran the tool over t0database.
- **It was written from spec §5 and §6 and from what is in this repository.** No other engine was opened, and nothing from the ideas pass of 1 December was used, as ruling 11 requires until G1a's ruling 7 is given.
- **No copied file changed.** The search reads the rules engine through its public headers.

## The bands

For a position with n playable boards and L levels of quiet move (L is 1 until killers and history rank them):

| Option | Score |
| --- | --- |
| Leaving any board; the arrival half of a jump | 0 |
| A quiet move on a mandatory board | 1 + its rank |
| A capture or promotion, on any playable board | C + key, the key at most 155 |
| A quiet move on an optional board | −O + its rank |
| A hinted sub-move | H more, on the board it leaves |

with C = nL + 1, O = n(C + 155) + 1 and H = (n + 1)O. With one playable board that is 2, 158 and 316; with 66 it is 67, 14,653 and 981,751.

- **A sum tells the three things §5.3 asks,** exactly and for any n. Write a turn's sum as hH − kO + P, with h its hinted sub-moves, k its quiet moves on optional boards and P the rest. P lies in 0 to O − 1, so −kO + P lies in −nO to O − 1, and h, k and P follow by two floor divisions. The turn holds a capture or promotion exactly when P is at least C. The proof is in the header.
- **A turn with no hint sums below zero exactly when it plays a quiet move on an optional board.** That is the candidate limit's test.
- **The layout is used while every sum is an integer a double holds:** up to about 130,000 playable boards. Beyond that the node builds no generator and goes to the detector.
- **Tested** on 7,600 composed sums for n from 1 to 130,000, and on 27,604 turns the generator yielded on 16 positions of 1 to 66 playable boards, with and without a hint. Each read the same from its sum as from its moves, and the turns arrived in band order.

## NM15 on tiny multiverses

The reference is plain minimax in the test file. It shares no code with the search: every turn of a generator given a neutral scorer and no node budget, the same verdicts, and an evaluator of its own at depth 0.

- **Positions:** the starts of the six small set-ups the engine has (Very Small, Very Small - Open, Small, Focused - Just Kings, Just Pawns and Just Brawns), the turn starts of two short seeded games of each, and six built by hand: 82 in all. A depth is compared while the full-width tree has at most 4,000 nodes; depth 1 always is.
- **Limit off:** 366 comparisons (164 at depth 1, 138 at depth 2, 64 at depth 3), all equal, every root exact and proven with a legal turn worth the value. The search entered 64,212 nodes where the reference expanded 150,782 positions. Every node's result was proven, and each claim held of the reference's value.
- **Limit on:** the value changed in 7 of the 366. 31 proven mates, none refuted. The limit stopped 118 nodes. At depth 1, where only the root's set matters, every value still equals the reference's, and in 6 of those roots the best turn plays a quiet move on an optional board, which a limit applied at the root would have hidden.
- **Two positions built to tempt the limit,** each with one timeline at White's move and a second ahead of the present at Black's:
    - *No candidate.* After White's Qf3-e3 Black has no piece on the mandatory board, so every legal reply is a quiet jump from the optional one. The node widens and is not taken as mated.
    - *Mated candidates.* After White's Bd1-c2 Black's one candidate, the queen's capturing jump, lets White mate at once, and a quiet jump from the optional board escapes. At depth 4 the node widens, its best is not mated and no loss is reported. The case first proves both properties from the generator and the detector, so that a change in the engine cannot leave it testing nothing.
- **The long case** holds every node of both tempting roots at depth 4 to the reference, limit on and off.

## On t0database

`fractal-searchcheck --records DIR [--depth D] [--nodes N] [--stride S] [--net bootstrap|test:SEED] [--limit on|off] [--path ...] [--repeat K] [--json FILE]` runs one search on each distinct turn start of the records and holds it to the rules engine, whose detector is given 10,000,000 nodes for the facts. It exits nonzero on any of these:

- a root turn returned where no legal turn exists, or none returned where one does; no legal turn at a position the recorded game went on from;
- no turn returned, and the result is not the verdict's value, exact and proven;
- a root turn that does not replay whole: each move pseudo-legal, applied, then the submission test;
- a proven loss at distance 0 that is not a checkmate; a proven mate at distance d whose line is not d turns that replay whole and end in checkmate;
- a mate score not proven; an upper or exact bound at the root of a search the node limit stopped;
- the same search twice differing in its result, its line or any counter (every tenth position is searched twice).

Depth 2, 1,000 nodes a search, on the desktop, on the code as committed, MEASUREMENTS entry 19:

| Run | Positions | Findings | Search nodes | Generators built | Stopped by budget | Detector calls | Proven mates | Checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Bootstrap net, limit on | 23,308 | 0 | 11,800,086 | 1,108,603 | 43 | 39 | 611 + 434 | 5524131176771300913 |
| Test net 1, limit on | 23,308 | 0 | 19,122,678 | 630,100 | 60 | 59 | 611 + 388 | 7794781173325365430 |
| Test net 1, limit off, every fourth | 5,827 | 0 | 5,346,917 | 65,768 | 0 | 0 | 154 + 61 | 7277671440006013630 |

The builder ran each of the three; the session ran the first twice more and the other two once more, and every counter and checksum came out the same.

- **The proven mates** are losses at distance 0 and wins at distance 1: 611 turn starts of the records are checkmates and one is a stalemate, and the search says so of each. Every one of the 22,599 positions a game went on from has a legal turn.
- **Every stop was by the node count.** No generator was stopped by positions held or by the memory ceiling, and none threw.
- **The detector found a turn** on all but one of its calls. That one was below the root, where the node took its unproven evaluation.
- **The detector never proved "no legal turn" after a stopped generator** in these runs, so ruling 1 below was not exercised on real positions.
- **3,704 of the bootstrap run's root turns are the first turn pulled:** the node limit cut the search before one root turn's subtree was finished. A depth-2 search of a position with many boards does not fit in 1,000 nodes.
- **Nodes a second,** a timing and not a check: 37,435 for the bootstrap run and 41,552 for the test net's, from 41,000 to 44,000 under 50 boards down to about 28,000 from 100. Nine nodes in ten are leaves, so this is mostly the evaluation of entry 18 and the generator's successor.

## What a generator spends

§5.4 has the budget "sized at G1 from positions in Fractal's own search trees". The bootstrap run's 1,108,603 generators:

| A generator | Median | 90% | 99% | 99.9% | Most |
| --- | ---: | ---: | ---: | ---: | ---: |
| Nodes spent | 68 | 195 | 1,713 | 8,333 | 100,684 |
| Positions held | 0 | 1 | 257 | 998 | 999 |
| Bytes, by the engine's estimate | 74,096 | 128,696 | 755,856 | 5,257,928 | 15,778,172 |
| Bytes a position held, where 100 or more were held | 2,873 | 4,937 | 8,337 | 12,442 | 15,905 |

- **The node budget of 100,000 is twelve times the 99.9th percentile** and still stopped 43 generators. The most one spent is the budget plus its move count.
- **Positions held is capped here by the 1,000-node searches:** a generator keeps each successor it emits, and no node pulled more than 999 turns. So these runs do not size `generator_stored`; they give the bytes a position costs.
- **100,000 positions held** is about 1.6 GB at the most bytes a position seen, under the copied 2 GiB ceiling, so the positions budget binds before the bytes estimate does (§5.4, NE4). At the median it is about 290 MB.
- **The detector** on every position, for the facts: 40 nodes at the median, 412 at the 99.9th percentile, 1,394 at most; 8 positions held at most.
- **The test net's run** spends more per generator (99.9th percentile 10,153 nodes) because random weights order captures badly and the nodes pull further.

## Three facts about the rules engine

None is a fault in the copied code, and no copied file changed.

- **Its statistics name no stop.** They carry a flag for the memory ceiling and the most positions held. The search infers the rest: the memory flag, then more positions held than allowed, then nodes. The engine writes the held count before it tests it, so a positions stop always leaves the count above the budget.
- **A generator records a position only for a turn it has found.** A stop by positions held, or by the ceiling, therefore always follows a yielded turn and never reaches the detector fallback. 205 such stops in the tests each followed turns and gave at most a lower bound.
- **The generator's bytes estimate is not deterministic.** `TurnGenerator::memory_bytes()` counts the capacity of tables lent from a per-thread pool, which earlier searches on the thread have grown. The same search run twice gave 8,693,688 and then 8,694,144. The engine's own ceiling test does not count those tables, so a ceiling stop does not depend on them. The figure is therefore kept out of the counters, in `SearchEstimates`, and never compared. The memory setting of a later piece cannot count this figure and stay deterministic (ruling 22).

## Tests

`tests/test_search_base.cpp`, 24 cases in the default run and two long ones. Each case is isolated.

| Cases | What they hold |
| --- | --- |
| NM15, four and a long one | Above |
| Verdicts, four | The hand-built checkmate scores −32,256 and the stalemate 0 at the root, exact and proven, with no turn. A mate in one is found at depth 2 with Qb1-b7 first in its line, proven, at distance 1, and again at depth 3. With the node limit swept over every count below the whole search, no loss is ever proven and no proven win is refuted. Where a stand-in detector proves no legal turn, the check status is `in_check`'s and not the detector's: each says the opposite of the other, and the result follows `in_check` |
| The bands, three | Above; each option's score; the ordering values against the mean computed apart |
| The budget rule, seven | A generator too small to yield a turn sends the node to the detector, whose witness is replayed and searched. Both budgets too small give the static evaluation, unproven. A generator stopped after turns gives a lower bound. A scorer and a generator made to throw are destroyed, never asked again and prove nothing. A false witness fails the submission test and is not searched. A stop by positions held acts as one by nodes. The counters tell the three stops apart, for generators and for the detector. The root returns a legal turn in every case where one exists |
| Honest bounds, three and a long one | At every node of every search above: exact only where no turn was skipped; no upper bound after a skip; no unproven mate; no proven loss after a skip; every proven claim true of the reference. A depth-4 case where windows are finite, with 38 nodes whose best is exactly alpha and 258 exactly beta. Node limits swept |
| Determinism, one | The same search twice, and on every kernel path, gives the same result, line and every counter |
| The calls it may make, one | `in_check` is asked once at a node whose generator was exhausted with no turn, once where the detector proved there is none, and nowhere else; the detector only after a generator yielded none. 22 and 103 calls in the case, 6 of them the detector's proofs |
| Pins, one | Value, line and node count of a handful of positions at depth 3, recorded from this implementation on 4 December 2026 |

## Faults planted

Each planted alone, the suite rebuilt and run, the sources restored and checked. One command reruns them all (a scratch script outside the tree; about 25 minutes). The session ran the first 32 after the builder had, with the same table, and ran 1, 2, 3, 16, 17, 21 and 33 again on the code as committed.

| # | Fault | Caught by, besides the pin |
| ---: | --- | --- |
| 1 | A stopped generator with no turn treated as mate | The budget cases; the calls case |
| 2 | An exhausted generator with no turn and no check scored as mate | NM15; the verdict cases; honest bounds |
| 3 | Mate distance not counted | NM15; the mate in one; the node-limit sweep |
| 4 | A skipped turn still reported exact | Eleven cases |
| 5 | A node of mated candidates not widened | The mated-candidates case |
| 6 | The candidate limit applied at the root | NM15, limit on |
| 7 | The optional band not below zero | NM15, limit on; both tempting cases; the bands |
| 8 | Leaving a mandatory board scored above its quiet moves | The bands |
| 9 | The witness searched without the submission test | The false-witness case |
| 10 | A thrown generator asked again | The throw case |
| 11 | The node limit making a proven mate of a partial search | The node-limit sweeps |
| 12 | The child's value not negated | Twelve cases |
| 13 | The child's value negated twice | Twelve cases |
| 14 | A cut at a value equal to beta typed exact | NM15; the mate in one; honest bounds |
| 15 | Ordering values from the enemy rows | The ordering-values case |
| 16 | An unproven static evaluation returned as proven | The both-budgets case; the false-witness case |
| 17 | `in_check` asked at every node | The calls case |
| 18 | A stopped generator with turns taken as complete | The budget cases |
| 19 | A candidate-limit stop not counted as a skip | Six cases |
| 20 | A losing mate kept after a skip | Honest bounds |
| 21 | The detector's stopped answer taken as proof | The both-budgets case |
| 22 | A capture scored in the quiet band | The bands |
| 23 | No cut on equality, equality typed exact | The pin alone: harmless |
| 24 | A fail-low at alpha typed exact | The depth-4 honest-bounds case |
| 25 | The generator's positions budget not passed | Both new budget cases |
| 26 | The detector's positions budget not passed | Both new budget cases |
| 27 | A positions stop read as a nodes stop | Both new budget cases |
| 28 | A memory-ceiling stop not read as one | The counters case |
| 29 | The root's second asking not doubling the positions budget | The positions case |
| 30 | The most nodes one generator spent not kept | Both new budget cases |
| 31 | Generator positions stops counted as node stops | Both new budget cases |
| 32 | Detector positions stops counted as node stops | Both new budget cases |
| 33 | The detector's own split of checkmate and stalemate read, not `in_check` | The calls case; the detector-proof case |

- **Fault 23 changes nothing a caller can see but the node count.** Without a cut on equality, a node whose best lands on the window's edge has searched every turn, so "exact" is true of it.
- **Fault 24 was not caught at first,** because a best exactly at alpha needs a finite window, two turns down. The depth-4 case was added for it and requires such nodes to occur.
- **The first "mated candidates" position the builder's scratch search printed was false:** its mate test was capped. The case's own proof of its property caught that before the position was used.

## What it costs

- **The default run of Fractal's suite** takes 31 s, 15 to 20 s of it this suite. The two long cases take four minutes and are not in the default run. The sanitiser jobs run the suite, so they grow with it: the thread job took 31 minutes before this piece.
- **The CI step** for the real-data check takes 10 s on the desktop: every fiftieth turn start, 467 positions, checksum 10077710911993804378, the same number expected of every job. The sanitiser jobs do not run the tool.
- **Depth 3 from the start,** rough, one thread: Standard takes 636 nodes with the bootstrap net at about 150,000 nodes a second; Standard - Turn Zero takes 3,338 with the limit on and 13,278 with it off. These are for scale. NN12 is measured when the search is whole.

## Checks

On the code as committed, 4 December 2026.

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors, g++ 16.2.0 (MSYS2 ucrt64) |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_search_base.cpp 24 0 0"; "total 235 0 0"; "inventory: 14 suites as recorded (fractal-tests.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "184 files of this repository"; "0 match(es) to settle, 3 waived". No search code matches any engine's |
| `tools/check_search_calls.py` | "2 search sources, 0 findings"; its own tests and the tools' other tests, "Ran 24 tests", "OK" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` and `--ceilings` | "0 difference(s)"; build 2.15 against 4, the eight-turn node 40.81 against 45 |
| `fractal-relhist --records build/t0db --check-source` | The histogram "EQUAL"; "turn starts differing from the evaluation from scratch 0"; checksums 16000372583468422575 and 16538610305817644518, as before |
| `fractal-searchcheck`, CI's setting | "findings: 0"; checksum 10077710911993804378 |
| `fractal-searchcheck`, the three runs above | "findings: 0" each; the checksums in the table |

- **Not run:** the nightly tier. No copied code changed.
- **Not built here:** clang, the sanitisers and ARM. CI builds and runs the new files on all of them.
- **No pin moved.** The copied suite, the legality pins and the evaluation's checksums are as they were.

## Delegate decisions

The owner is away, and his standing instruction puts to a delegated agent each question the session would have asked him. One delegate read the header, the source, spec §5 and §6 and ruling 11, and decided seven questions on 4 December. Each is the owner's to confirm or reverse; the first goes past the words of two Committed decisions.

1. **A detector that terminates having found no legal turn stands for the generator's exhaustion, and `in_check` then says mated or stalemate.** §5.4 names two outcomes for a node whose generator stopped with no turn: the detector supplies a turn, or it stops too. This is the third. The search as first built took the detector's own split of checkmate and stalemate; the delegate had it ask `in_check` instead, which is how the rules engine reaches its own verdict and gives every verdict its check status from one function. It goes past NA6's "an exhausted generator" and NT5's "else a flagged static eval", and contradicts neither §5.4's "only if the detector also stops". No edit was made to the spec. Proposed for §5.4 at its next revision: "If the detector terminates having found no legal turn, that is the node's verdict as an exhausted generator's would be; `in_check` decides mated or stalemate." It did not happen once on t0database; the tests force it.
2. **The root asks the detector again.** When the root's generator yields nothing and the detector is stopped by its nodes or its positions held, the root asks again with both doubled, up to 40 times, until the detector answers or its memory ceiling stops it. NT5 has the root always play a legal turn, and stopping sooner can only return none where one exists. Where that meets §5.4's "the 2 GiB ceiling is never the limit in deterministic mode", the root's turn wins: `detector_stopped_by_memory` shows it, and such a run is not a determinism reference. The time piece must bound the loop by the hard limit in timed play.
3. **The proven bit stays as built:** the claim holds of the node's full-width value to the same depth. §6.3's "only when" is a necessary condition, so a stricter bit contradicts nothing, and the delegate traced no case that lets an unproven mate through or blocks one the spec means to be reported. For the transposition table: mate scores are stored relative to the node and re-based by ply at a probe, a re-based mate whose ply would pass 255 is not used as a mate, and a hit returns the stored bit unchanged. Reductions, quiescence and the null move will break "to the same depth"; the invariant every later piece keeps is the one about mates.
4. **The mate guard tests for a mate score,** the letter of §6.3. A child whose mate could not be proven returns 32,000 with no bound, so its parent's best is −32,000 and the candidate limit applies there. No unproven mate can be reported either way. Noted for G3.
5. **Widening lasts only while its reason does.** Once a turn that is not mated has been searched, the limit applies again. §6.3 and NA9 both say "while". G3's ablation of the candidate set covers it.
6. **`python tools/check_search_calls.py` is in AGENTS.md's list of checks to run before a change is reported done.** The delegate added the one line. It is the only edit a delegate made for this piece.
7. **The call check also fails on `count_legal_actions`, `count_legal_successors` and `list_legal_actions`,** whose default budget is unlimited, and on a detector call given a default-constructed budget. The search calls none of them.

The delegate also noted, for later pieces: a depth of 255 leaves no room below `kMaxPly` for quiescence's two turns, so that piece must lower the depth's cap or bound the ply; and the four budget defaults are owed their sizing in `docs/MEASUREMENTS.md` before G1c closes.

## Rulings needed

Rulings 1 to 6 are the delegate's decisions above. The rest are choices the spec left to the building, each with its alternative.

1. **The detector's proof of no legal turn as the verdict,** and the sentence proposed for §5.4. **Recommended:** confirm, and put the sentence in at the next revision.
2. **The root asking the detector again,** with the root's turn ahead of the ceiling rule where the two meet. **Recommended:** confirm.
3. **What the proven bit means,** and the two conditions on the table. **Recommended:** confirm.
4. **The mate guard's test, and widening only while its reason holds.** **Recommended:** confirm both, and let G3 measure them.
5. **The line in AGENTS.md.** **Recommended:** confirm.
6. **The wider call check.** **Recommended:** confirm.
7. **`kMaxPly` is 255 and the mate constant 32,256,** so every score fits 16 bits, which the table's entry will want. The alternative is a larger constant and a wider score. **Recommended:** confirm, with the delegate's note on quiescence.
8. **Stalemate scores exactly 0.** §6.1 says "a draw". **Recommended:** confirm.
9. **The budgets:** a generator may spend 100,000 nodes on top of its position's move count and hold 100,000 positions; the detector 100,000 nodes and 100,000 positions. The alternative for the first is the larger of a base and the move count plus one. These are starting values and are not yet sized: the spreads above are from depth-2 trees under 1,000 nodes, and positions held is capped by that. **Recommended:** accept for now; sizing is owed before G1c closes, from deeper trees.
10. **Ordering values** are the mean of a kind's own-side material rows over all 64 view squares and the five stacks, rounded toward minus infinity. The unmoved rows are not read, and squares off a small board are averaged with the rest. **Recommended:** confirm.
11. **Captures are ordered by the ranks of the ordering values, not their sizes,** and a promotion that captures nothing ranks below every capture. The alternatives are sizes, and promotions ordered by the piece promoted to. **Recommended:** confirm; the ranks keep the bands small.
12. **Every quiet move scores alike** until killers and history rank them, so quiet turns come in the generator's own order for equal sums. **Recommended:** accept; the heuristics piece changes it.
13. **Jumps are read from §5.3's table as it stands.** A quiet jump from a mandatory board onto an optional one is a candidate; a quiet jump from an optional board onto the mandatory one is not. **Recommended:** confirm.
14. **A turn already pulled that is not a candidate is passed over,** though the generator's work on it is spent. **Recommended:** confirm: searching it would make the candidate set depend on what `bound()` happened to say.
15. **The candidate limit's test is `bound()` below zero.** The bands make that the same as §5.5's "falls into the optional band". **Recommended:** confirm.
16. **A position too wide for the bands,** from about 130,000 playable boards, builds no generator and goes to the detector. The alternative is a coarser layout that tells only the optional count. **Recommended:** accept; no known position is near it.
17. **Any exception from building a generator or pulling a turn counts as its failure,** a logic error included, and a failed generator with no turn goes to the detector. The alternative lets logic errors through, since they mean a bug. `generators_failed` was 0 on t0database. **Recommended:** accept, and have `bench` require the counter to be 0.
18. **The node limit** counts nodes entered, leaves included. The root is never refused. A child cut short is not used. A root cut short before one turn finished returns the first turn its generator yielded and its static evaluation, unproven. **Recommended:** confirm.
19. **A turn is legal when each of its moves is pseudo-legal as it is applied and the whole passes the submission test.** This is §6.1 step 5's rule for the hint, used here for the detector's witness. **Recommended:** confirm.
20. **No verdict at depth 0.** A mated leaf scores its evaluation until quiescence exists. **Recommended:** accept until that piece.
21. **A complete node may carry a proven mate score as the weak bound,** an upper bound on a win or a lower bound on a loss. A node that skipped a turn turns a losing mate into −32,000 with no bound. **Recommended:** confirm.
22. **The generator's bytes estimate is kept out of everything compared.** G1b's ruling 11 has the memory setting count the generator's tables. That figure depends on the thread's earlier searches, so the memory piece must either count something else or accept that the count is not reproducible. **Recommended:** note it for that piece; a ruling is needed there.
23. **The stop is inferred,** since the engine's statistics name none. The alternative is a field in the copied statistics, which changes copied code. **Recommended:** accept the inference; it holds by the engine's construction and a test holds it.
24. **The real-data check runs in three CI jobs** on every fiftieth turn start, about 10 s on the desktop, and its checksum is compared across the jobs by eye, not pinned. `bench` will carry NE4's pinned node count. **Recommended:** confirm.
25. **Fault 23 fails only the pin.** **Recommended:** accept: it changes no value, bound or proof.

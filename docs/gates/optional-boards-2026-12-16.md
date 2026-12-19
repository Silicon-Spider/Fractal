# Proposal for G3, 16 December 2026: optional boards in the candidate set

On 3 December 2026 the owner asked: "Should we include optional/non forcing boards sometimes? Like maybe giving them a way higher pruning rate and LMR pruning etc and prioritizing "active" moving a pawn, attacks something that could be won in a trade, defends something etc by a small amount to enhance pruning." The answer that day was: not in that form, with one narrow form worth a test arm. It rested on a count made by a scratch program. On 16 December he asked: "Write the note". This is that answer written up, with the count made again by a tool in the tree and recorded as entry 23 of `docs/MEASUREMENTS.md`.

It is written against the spec's eleventh revision and the tree of `phase-1c-search` at `7f8742c`, and changes neither `docs/SPEC.md` nor `docs/DECISIONS.md`. Ideas only, no code [NF11, NF12]. The search is not changed: the one thing built is the counting tool, `fractal-optional` (`tools/bench/fractal_optional.cpp`). Three things differ from the answer of 3 December:

- Its figures came from the records as the source labels them, 716 games. The figures here are from the relabelled records, 733 games (entry 10), and replace them.
- It said that where no candidate is legal the search's widening reaches the turn the game played, and so put the gap at 0.35% of turns. That was wrong. As built, such a node searches the first turn the generator yields and stops unless that turn is mated. The gap is 0.51%, and it is set out under "What the games play".
- One of its points, about the root, was wrong in its mechanism. It is corrected under "The root".

## Summary

- **The spec schedules the two ends of the question and not its middle.** NT6 is provisional: "G3 ablates it against the full set, and against the full set at PV nodes only." In the full set a turn with a quiet move on an optional board comes after every turn without one (§5.3; a turn that holds a hinted sub-move apart), and §6.1's late-move caps and reductions then fall on it as on any other turn, by whether it is quiet and how late it comes. That is an order, not a pruning rate of its own. A band with its own cap and reduction, which is what the question asks about, would be a third setting.
- **The games say what such a band would hold.** In 733 human games the candidate set leaves out 170 of 28,683 turns played, 0.59%. Of the 170, 157 are a single quiet move from an optional board that completes the turn by itself, and 149 were played in check. A quiet move that stays within an optional board, the non-forcing move the question is about, was played 10 times in 30,820 moves and never by a pawn. The 4,122 turn starts with an optional board offered 163,498 such moves between them.
- **A cap on the band would cut the turns the games play from it.** As the search is built, those one-move turns come last among the turns that hold one quiet move from an optional board, and such turns number 94 at the median in check and 2,386 out of check, where a pull of 100,000 turns got through them. It did not at 42 turn starts in check and 512 out of check. Out of check, none of the 21 turns the games played from outside the set is among the first hundred the generator yields there.
- **The band is dear.** An optional board offers 53.8 quiet moves against 3.99 captures or promotions. Over the turn starts counted, the legal turns number about ten times the candidate set at the median. That median is no bound: the turn starts not counted are those whose candidates alone reached the cap or whose generator ran out of nodes.
- **Kairos's record points the same way.** No wider set it tested gained, whether it widened by kind of move, by depth or by ply: most lost between 12 and 64 Elo, and the mildest was flat. Pruning or reducing one class of travel turns changed nothing.
- **The search as built has a gap in check, wider than the answer of 3 December said.** The games escaped a check by a single branch from an optional board at 146 turn starts. At 77 of them a legal candidate existed, and the search looks no further there unless every candidate is mated. At the other 69 it searches one turn from outside the set, the first the generator yields, and that was the game's turn at 25. So it leaves out the game's turn at 121 of the 146, unless the mate guard widens the node.
- **One narrow form is worth an arm, NX43:** at a node in check, a quiet branching move from an optional board that alone is a legal turn is searched after the candidates. In check the games played such a turn at 146 of the 579 turn starts that had one: at all 69 where no candidate was legal, and at 77 of the 510 where one was, 15%. Out of check it was 7 of 822, 0.9%.
- **The arm can find its turns in two ways, and the cheap one needs a ruling.** Replaying each such option as a turn of one move applies 26.8 moves at the average turn start in check with an optional board, and 2.5 of them pass. NF13's row allows a turn "replayed whole", but §5.2 says the search never applies moves to find out whether they are legal. Taking the turns from the generator needs no ruling. With a wide budget it pulls 94 turns there at the median and 1,702 on average, over the 1,054 of the 1,096 turn starts in check with an optional board where 100,000 pulls got through them. Under a node's own generator budget the pull does not get through them at 83 of the 1,096, and a node there would spend the whole budget. So that form carries a limit on its pulls, for cost. A limit of a thousand turns pulled from outside the set reaches 141 of the 146 escapes the games played, against 144 with none.
- **Its prior is mixed.** For it: the games, and that where no candidate is legal the search scores the position by one turn, which was the game's turn at 25 of the 69. Against it: Kairos's nearest test, which was not confined to checks or to one-move turns, was inconclusive at +0.6 ± 5.5. And a rewinding escape postpones a check, which a depth-limited search can mistake for answering it.
- **No bonus for "active" quiet moves is proposed.** The ordering values are the net's, and a hand-set bonus would be a second table (§5.3). The register's nearest arms are different ideas: NX34 raises a quiet move of a piece under attack, and NX41 reads the threat from the null move's refutation. Kairos's static forms lost or did nothing: −13.0 ± 7.3, +0.4 ± 6.9 and −8.5 ± 7.2.
- **The scheduled ablation should count as well as play,** so that it says where the full set's Elo goes: how often a turn outside the candidate set is a node's best turn or its cutoff, by depth, in and out of check, with a capture or without, and by the kind of its optional-board move.
- **Three rulings are needed,** at the end.

## What was read

| Source | Commit | How the commit is held | Read |
| --- | --- | --- | --- |
| Kairos, `sprt` and `main` | `49beeef` and `5081bb2`, as the pass of 1 December read them (`docs/gates/ideas-2026-12-01.md`) | Neither copy check holds them: `docs/gates/G1a.md`, ruling 7, open | On 16 December only that pass's extraction: each test's verdict line, and the comment lines its patch added. Kairos's repository was not opened |
| Temporal-5D's measurement log | `03eca7a`, the pin of record (§13.1) | The pin | The definition behind §5.2's 1.2% / 2.5% / 1.1%: a move made on a board that was not mandatory at the turn's start, a jump onto such a board included |
| Fractal | `phase-1c-search` at `7f8742c` | | Spec §1, §5.2, §5.3, §5.5, §6.1 to §6.4 and §15.1; the option scorer, the band layout and the node's turn loop (`include/fractal/search.hpp`, `src/search.cpp`); the generator's contract (`engine/include/t5d/turngen.hpp`); the ruling on widening (`docs/gates/G1c-rulings-2026-12-04.md`, ruling 4) and the open one on evasions (`docs/gates/G1c-quiescence.md`, ruling 11); the rulebook's T2 to T12, J2, J5, J6, R1, C4 and Q3 (`docs/rules/README.md`) |

The extraction also holds fragments of the patches' code, and its comment lines name some of Kairos's identifiers. One code fragment was displayed by a search during this pass. None of it is used: each test is described below in this note's own words, and no line, name or constant of Kairos's is in this note or in the tool. The tool's logic is the rulebook's, and its reading of the candidate set is the search's own scorer.

**Checked.** On 16 December an independent reader held a first version of this note, entry 23 and the tool to the spec, the rulebook, the search's code and the tool's outputs. It was a read-only agent, briefed to read no other engine's source and not to open the extraction. It made 13 findings, and all were taken. The first was that the search is not shown to reach the game's turn where no candidate is legal, which the answer of 3 December and the first version both said it did. The tool gained two sections and three checks against the generator to measure it: the search reaches that turn at 25 of the 69. This note's main figure and its proposal's reach changed with that. The same reader then read the revised version and made seven more, also all taken. The first was that the generator form of NX43 had been measured at the tool's budget of 2,000,000 nodes and not at the search's. The tool gained a mode that pulls under the search's own budget, and ruling 1's second form gained its limit from it. It then read what that mode measured and the text built on it, found the mode's budget and every figure to hold, and made five more findings, all taken. The main one was that the limit on the generator form's pulls is there for cost alone, and that what it saves of a node's budget is not measured.

## What the search does today

§5.5 [NT6]: at the root, every legal turn. Below the root, "only turns that leave each optional board or capture or promote on it", and the node "stops pulling when `bound()` falls into the optional band". A node with no legal candidate, or whose candidates are all mated, "keeps pulling from the full set (§6.3)".

As built (`src/search.cpp`, the switch `SearchOptions::candidate_limit`, on by default):

- **The limit holds below the root once the node has searched a turn and while its best score is not a mated one.** Otherwise the node pulls from the full set, and the search counts those widenings.
- **Widening lasts only while its reason does.** §5.5's "keeps pulling from the full set" could be read as widening the node for good. The search takes §6.3's "while": once a turn that is not mated has been searched, the limit applies again. The owner confirmed that reading on 4 December, with G3 to measure it (`docs/gates/G1c-rulings-2026-12-04.md`, ruling 4). So a node with no legal candidate searches the first turn the generator yields from the full set, and goes on only while every turn it has searched is mated.
- **A turn's sum is below zero exactly when it plays a quiet move on an optional board** and holds no hinted sub-move. A jump is scored once, on the board it leaves.
- **Outside the set the order is by the same sums.** A turn with one quiet move from an optional board comes before every turn with two. Among those with one, a capture or promotion elsewhere in the turn sums highest and each quiet move on a mandatory board adds one. So a turn that is that one move and nothing else sums lowest of them. The quiet rank is 0 for every move until history is built, and turns of equal sum come in the generator's fixed order (§5.2).
- **Captures and promotions from an optional board are candidates** wherever they land, branching ones included.
- **The table's hint is searched first whether or not it is a candidate.** The search counts the hints that come from outside the set.
- **§6.1 step 8 is not built yet:** the late-move caps, the reductions and board-rank pruning come with the heuristics piece.
- **Quiescence is apart.** In check a quiescence node takes up to four evasions from the full set, in an order of its own (§6.2). It is built so, and the ruling on it is still open (`docs/gates/G1c-quiescence.md`, ruling 11). That order puts leaving a mandatory board in its optional band, so a one-move branch from an optional board sums below every evasion that plays the mandatory boards alone.

Kairos's set is narrower than NT6. As its comments describe it, it leaves out every turn with a move on a board the mover need not play, captures included.

## Why a quiet move within an optional board can wait

Three rules give the argument:

- **T6.** Only the active boards in the present are mandatory. Any other playable board of the mover's may be played or left.
- **T2 and T3.** A board takes one move, and the board that follows it is the opponent's.
- **J2.** A jump lands only on a board of the mover's colour, so the opponent cannot arrive on a board where it is our move.

While a board of ours is optional, nothing happens on it but our own move. A quiet move within it changes that board alone, and it can be made on a later turn with the same effect there. Making it now hands the opponent the next move on that timeline.

How long it can wait depends on the board (T4, T6):

- **An active board ahead of the present** becomes mandatory when the present reaches its column, and the search then gives it full width.
- **A board on an inactive timeline** is never mandatory while the timeline stays inactive. It is activated when the opponent of the player who made it makes a timeline (T11). Whether play on it can activate it too is the rulebook's open question Q3. Below the root a quiet move on it is never a candidate. 472 of the 5,566 optional boards counted are of this kind, at 218 of the 4,122 turn starts.

The argument covers moves within the board and no others. A move that leaves the board acts on this turn:

- **A branch can rewind the present** (T8, T12), after which the boards that were mandatory need not be moved on.
- **An arrival can satisfy a mandatory board** (T6).
- **A branch makes a timeline at once,** and the opponent moves first on it (T7). It can give check from there.

The games show the first two: almost every move they play from an optional board completes the turn by itself. They do not show that the third never matters. Two of the turns counted below lose a check they gave when their quiet branch is taken out.

## What the games play

`fractal-optional` replays the 733 t0database games that replay to their end, of 761 records, and reads every turn start. A turn is outside the candidate set when it holds a quiet move from an optional board. The two tests behind that are the search's own, so the tool does not check the definition. It checks the arithmetic: over all 28,683 turns, the search's reading of the turn's sum gives the same count. It also pulls the search's generator at every turn start with an optional board and holds it to the games: wherever the pull went far enough, the generator yielded the turn the game played. Entry 23 has the tables, by size of position, and the commands.

| | Under 50 boards | 50-99 | 100-199 | All |
| --- | ---: | ---: | ---: | ---: |
| Turn starts | 25,419 | 3,089 | 175 | 28,683 |
| With an optional board | 2,628 (10.3%) | 1,379 (44.6%) | 115 (65.7%) | 4,122 (14.4%) |
| Played a move from or onto one (§5.2's count) | 299 (1.18%) | 76 (2.46%) | 2 (1.14%) | 377 (1.31%) |
| Played a move from one | 275 (1.08%) | 66 (2.14%) | 1 (0.57%) | 342 (1.19%) |
| Outside the candidate set | 137 (0.54%) | 32 (1.04%) | 1 (0.57%) | 170 (0.59%) |
| Of them in check | 120 | 28 | 1 | 149 |

The 346 moves those 342 turns made from optional boards:

| Move from an optional board | Played | In check | Completes the turn by itself |
| --- | ---: | ---: | ---: |
| A capture or promotion | 173 | 149 | 163 |
| Quiet, within the board, by a pawn or brawn | 0 | 0 | 0 |
| Quiet, within the board, by another piece | 10 | 2 | 0 |
| A quiet jump onto a mandatory board | 4 | 0 | 4 |
| A quiet jump onto another optional board | 1 | 0 | 0 |
| A quiet branching jump | 158 | 148 | 153 |
| All | 346 | 299 | 320 |

- **Optional boards are played for what the move does to the turn.** 320 of the 346 moves, 92%, complete the turn by themselves: applied alone to the turn start, they meet its obligations. That holds for captures as for quiet moves.
- **16 of 30,820 moves played are quiet moves from an optional board that do not.** Ten stay within the board. Six of the ten are king moves, and none is a pawn move.
- **The candidate set's line is capture against quiet, and the games' line is elsewhere.** NT6 holds the 163 captures that complete a turn and leaves out the 157 quiet moves that do.
- **Most of it happens in check.** In check with an optional board, 298 of 1,096 turns moved from one: 149 by a capture and no quiet move, 149 with a quiet move. Not in check it is 44 of 3,026.

The 170 turns outside the candidate set:

- **157 are one move and nothing else,** 153 of them a branching jump and 4 a jump onto the mandatory board. The move is the whole turn.
- **The other 13 hold more moves, and none of them needs its quiet moves from optional boards.** With those taken out, each is still a legal turn. Eleven lose no check the game's turn gave, and two lose one.
- **In check, 146 of the 149 are a single quiet branching jump.** A legal turn lay inside the candidate set at 77 of them, and none did at the other 69.
- **Out of check, a legal candidate existed at all 21.**

What the search as built would do with those 170 turn starts, taken as nodes below the root with no hint, depends on where the game's turn comes among the turns the generator yields from outside the set. With up to 100,000 turns pulled a turn start:

| Turn starts | | The first | 2nd to 10th | 11th to 100th | 101st to 1,000th | Later | The pull ended first |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| In check, no legal candidate | 69 | 25 | 35 | 8 | 0 | 1 | 0 |
| In check, a legal candidate | 80 | 6 | 19 | 35 | 15 | 3 | 2 |
| Not in check, a legal candidate | 21 | 0 | 0 | 0 | 3 | 14 | 4 |

- **With a legal candidate the node stops at its candidates,** unless every one of them is mated. That is 101 turn starts.
- **With none it searches the first turn from outside the set,** and another only while every turn searched is mated. The game's turn was that first turn at 25 of the 69.
- **Which escape comes first is not chosen by anything yet.** At 37 of the other 44 the first turn is another one-move turn, which sums as the game's turn does. Ties come in the generator's fixed order until history gives quiet moves a rank. At the remaining 7 the first turn sums higher, because it holds a capture or a move on a mandatory board as well. At one of the 7, more than 10,000 turns come before the game's.

So below the root the search as built leaves out the turn the game played at 145 of 28,683 turn starts, 0.51%, unless the mate guard widens the node. 124 of the 145 are in check, and 121 of those are the single branching jump.

## What the band costs

Options here are the pseudo-legal moves the move generator lists. The turn generator's axes hold more: the branching twin of every jump between two playable boards (J6), which no figure here counts.

- **An optional board offers 53.8 quiet moves and 3.99 captures or promotions,** over 5,566 optional boards. A turn start with an optional board has 55 quiet moves from optional boards at the median and 140 at the 90th percentile.
- **More than half of them stay within the board:** 163,498 of 299,186. Another 117,480 are branching jumps, and 18,208 are other jumps, each of which has a twin.
- **Legal turns.** With up to 100,000 turns pulled a turn start, 4,010 of the 4,122 turn starts were counted. Over those, the candidate set holds 140 legal turns at the median. Where it holds any, the legal turns number 11.0 times those inside it at the median. With 10,000 pulled, 3,781 were counted and the figures are 120 and 9.8.
- **Those medians are not bounds.** A ratio that stopped at the cap is a lower bound. And the turn starts not counted are not left out at random: at each the candidates alone reached the cap, or the generator's nodes ran out.
- **In check the candidate set is small:** 10 legal turns at the median, against 260 out of check, with 100,000 pulled.

## What the count cannot say

- **These are human games.** A turn start in a game is not a node of a search tree. The search meets positions in check that no player would walk into, and far more of them. How often a node in check has an optional board, and what a rewinding branch is worth there, are the search's to measure. The counters of the proposal are for that.
- **The record says what was played, not what was best.** A quiet move that players never make on an optional board could still be the best move in some position.
- **Options are added up and moves are counted.** Setting the 10 within-board moves played beside the 163,498 offered compares moves made with options summed over 4,122 turn starts. It says the class is rarely chosen. It does not say how often it is best.
- **Turn starts are counted game by game.** The 28,683 are 23,308 distinct positions (entry 10): a position two games share is counted in each. 28 of the 761 records do not replay and are left out.
- **Wide positions are thin.** 25,419 of the 28,683 turn starts have under 50 boards. 175 have 100 or more, with one turn outside the candidate set among them, and none has 200, where self-play reaches several hundred boards (entries 21 and 22).
- **The order is the search's as built.** No quiet move has a rank until history is built. History will change which turns come first in the band.
- **The places are a node's with no hint.** A hint from the table is searched first, whatever set it is in, and its sub-moves can lift a turn above the rest.
- **A node's budget is the search's default as built.** §5.4 sizes the generator's budget at G1. A different size moves the figures given for it: the 83 turn starts where it ends early, and the 144 it reaches.

## What Kairos found

Kairos's own test matches, in Elo, each described in this note's words. Rows 1 to 4 ran at 100 ms a move on 15 and 16 October, the rest at 10+0.1. Kairos is a different engine with its own order and pruning, so each figure is outside evidence of the kind §6.4 uses, to be tested again here.

| | What was tested | Result | Bears on |
| ---: | --- | --- | --- |
| 1 | Mandatory boards only below the root | +117.3 ± 6.2 over 11,988 games | NT6 |
| 2 | The same, but a piece on a board ahead of the present may still travel back | −63.8 ± 5.9 | A wider set, by kind of move |
| 3 | The same, but a piece on an optional board may travel onto a board that must be played | −19.0 ± 5.4 | A wider set, by kind of move |
| 4 | Wider from three plies of remaining depth, and at the root: travel back from boards ahead of the present; travel to or from them | −48.0 ± 5.5 and −52.2 ± 5.7; −45.5 ± 5.6 and −61.9 ± 5.8 | "Sometimes", by depth |
| 5 | Travels that touch an optional board and create no timeline, captures first and quiet ones last; travels onto optional boards at interior nodes of the first two plies | −2.4 ± 6.2; −23.5 ± 8.2 | By kind of move; by ply |
| 6 | At the root: turns with a move on an optional board added, best first; departures back in time from optional boards kept | −19.2 ± 11.0 over 2,540 games; −11.8 ± 7.0 | NX36 |
| 7 | A single branch from an optional board that changes which timelines are active, by activating one or by rewinding the present, with nothing else played on optional boards: to a ply limit; to ply 2 | +0.6 ± 5.5 over 9,040 games; −4.2 ± 6.2 | The nearest test to NX43, not confined to checks |
| 8 | Turns that create an inactive timeline and give no check: pruned; reduced one ply more | +0.8 ± 6.6; −0.0 ± 5.8 | A higher pruning rate for one class |
| 9 | In check, evasions taken in phases, those that create a timeline last, and left out once an earlier phase has found an evasion | −29.2 ± 10.1; −41.4 ± 8.9 | NX43, by analogy |
| 10 | Turns that rewind the present: no reduction, and an extension after one (as the note of 1 December records it; not read again) | −104.4 ± 12.7 | Against treating a rewind as special beyond admitting it |
| 11 | A quiet move ordered up when its piece then attacks an enemy piece that is worth more or undefended; the same as a nudge inside the history order; static traits such as leaving an attack | −13.0 ± 7.3; +0.4 ± 6.9; −8.5 ± 7.2 | The "active" bonus |

- **Nothing wider won.** Rows 2 to 6 widen the set by kind of move, by depth and by ply. One is flat (−2.4 ± 6.2), one is inconclusive on 2,540 games, and the rest lost between 12 and 64 Elo.
- **Rows 2 to 5 widened by travel only.** The first test of row 6, at the root, is the one test here that admitted a quiet move within an optional board.
- **Row 4 is the nearest test of "sometimes" by depth:** travel from or to boards ahead of the present, admitted where three plies or more remain. It lost between 45 and 62 Elo. It is not the question's whole form, since it admitted no quiet move within a board.
- **Row 8 is a higher pruning rate for one class of turn, and not for optional boards as such:** turns that create an inactive timeline and give no check. Pruning them, or reducing them a ply more, changed nothing.
- **Row 7 is the nearest test to NX43, and neither of its results was conclusive.** It searched a branch from an optional board at nodes near the root, in check or not. It counted a branch that activates a timeline as well as one that rewinds the present, and it did not ask that the branch be the whole turn.
- **Row 9 bears on NX43 by analogy only.** In check, Kairos lost 29 to 41 Elo by leaving out the evasions that create a timeline once another evasion was found. Those evasions were inside its own set. What NT6 leaves out in check, the quiet branches from optional boards, is a different set of turns, and whether they matter as much is what the arm would test.
- **Row 11 is three static bonuses for quiet moves.** None gained.

## What G3 already tests, and what the question adds

The question has two parts.

**A higher pruning rate for optional boards.** G3 plays the two ends: mandatory boards only, and the full set, at every node and at PV nodes only. The question's form lies between them, and the full-set arm is not it:

- **The full set gives an order and not a rate.** With the limit off, a turn with a quiet move on an optional board comes after every turn without one.
- **Step 8 treats quiet turns alike, wherever their moves are.** A turn is quiet when none of its sub-moves captures or promotes. A turn that pairs a capture with a quiet move on an optional board is never capped, reduced or rank-pruned.
- **The late-move caps hold at depths 1 to 4,** four times as large at PV nodes. From depth 5 nothing is capped.
- **Board-rank pruning skips only quiet turns that move on two or more boards.** It never skips a one-move turn.

A middle arm would give the optional band a cap and a reduction of its own. The count says what such a cap would reach, with the order as built:

- **The turns the games play from the band come late in it.** A one-move turn sums lowest of the turns that hold one quiet move from an optional board. Those turns number 94 at the median at a turn start in check and 2,386 out of check, over the turn starts where 100,000 pulls passed them all (1,054 of 1,096, and 2,514 of 3,026). At the rest the pull ended first, so neither median is that of every turn start.
- **In check, a cap of ten turns from the band reaches the game's turn at 25 of the 80 turn starts** where it lay outside the set and a legal candidate existed. A cap of a hundred reaches it at 60.
- **Out of check, a cap of a hundred reaches it at none of the 21.**
- **What a cap would search first is variants of the candidates:** a capture or the mandatory boards' quiet moves, with one quiet move on an optional board added. Within-board moves are more than half of the band's options and 10 of 30,820 moves played.

Kairos's nearest tests of a middle setting are rows 4 and 8, on other classes of turn, and neither gained. This note proposes no such arm. It proposes that the scheduled ablation count what it searches, so that the question can be answered from the search's own data, and one arm that takes the turns the games play by their kind and not by their place in the order.

**A bonus for active quiet moves.** §5.3 orders quiet moves by killers and history, and says of the ordering values that "no second hand-set table exists". A hand-set bonus for pawn moves, attacks and defences would be one, and would change NT4. The register's nearest arms are different ideas:

- **NX34** raises a quiet move of a piece that an enemy relation reaches: a piece under attack moving away. The scan it reads is the node's.
- **NX41,** proposed on 1 December, reads the threat from the null move's refutation.
- **A move that attacks or defends** is read from the position after the move. Each quiet option would have to be tried before the generator is built, the cost NX22's row gives for checks. Kairos's row 11 is this idea in a static form, and it lost.

On optional boards the games give such a bonus nothing to find: no quiet pawn move was played from one, and six of the ten within-board moves are king moves. This note proposes nothing here.

## The proposal

1. **NT6 stays as it is for G3,** with its ablation as §5.5 schedules it.
2. **The ablation counts.**
    - With the limit off, below the root: the turns searched from outside the candidate set, how many were their node's best turn, and how many cut off. Each is split by remaining depth (1 to 4, 5 and more), by whether the mover is in check, by whether the turn holds a capture or promotion, and by kind: a one-move turn from an optional board, or any other.
    - With the limit on: the widenings, which the search already counts, split by whether no candidate was legal or every candidate was mated; where none was legal, how many turns the node searched before the limit applied again; and the hints searched from outside the set, which it also counts.
    - The kind of a searched turn is read from its sum and its number of sub-moves, so the counters cost nothing a node would notice.
3. **Arm NX43, in check: the one-move branch from an optional board.** At a main-search node below the root whose mover is in check, the quiet branching moves from optional boards that alone are a legal turn are searched after the node's candidates. Nothing else about the node changes, and quiescence is left as built. The proof rules stand: such a node has still skipped turns, so it proves no loss, and it still widens while every turn searched is mated. The turns can be found in two ways:
    - **By replay.** Each quiet branching option from an optional board is replayed as a turn of one move, as a hint is (§6.1 step 5): applied to the position, then put to the submission test. Those that pass are searched, each known by its successor key so that no turn is searched twice. This is the cheaper form, and it needs a ruling. §5.2 says "The search never applies moves to find out whether they are legal [NF13]", and this applies about 27 a node to find the two or three that are. NF13's own row allows a turn "replayed whole", and each of these is a whole turn.
    - **Through the generator.** The node goes on pulling past its candidates, through the turns that hold one quiet move from an optional board, and searches those that are a single branching move. Every turn is legal because the generator yielded it, so no ruling is needed. It costs the pulls: as the search is built the one-move turns sum lowest of that group, so the node pulls all of it, and at some nodes that takes the generator's whole budget. To bound that cost, this form carries a limit on the turns it pulls from outside the set.
4. **No arm for an optional band with caps and reductions of its own, and none for an "active" bonus.**

NX43 comes from Fractal's own count. Kairos's record is cited for and against it, and nothing of Kairos's is needed to build it.

### NX43 in figures

- **How often it applies.** 2,713 of 28,683 turn starts are in check, 1,096 of them with an optional board, and 579 of those have a quiet branching move from an optional board that alone is a legal turn. Eight of the 579 also have a quiet jump onto a mandatory board that is one. None of those eight was played, and the arm leaves them out.
- **What it adds to a node.** At those 579 turn starts there are 3 one-move turns at the median, 11 at the 90th percentile and 21 at most, the eight jumps counted in. At the 69 with no legal candidate there are 2 at the median. The candidate set of a turn start in check holds 10 legal turns at the median.
- **What it costs by replay.** A turn start in check with an optional board has 26.8 quiet branching options from optional boards on average, and the figure stays between 24 and 35 across the sizes: 24.1 under 50 boards, 34.9 at 50 to 99 and 31.3 at 100 to 199. Each option is one copy of the position, one move and one submission test, and 9.3% of them pass.
- **What it costs through the generator.** The node must pull every legal turn that holds one quiet move from an optional board, since the one-move turns come last among them. With the tool's wide budget and up to 100,000 turns pulled, that is 94 turns at the median, 1,350 at the 90th percentile and 1,702 on average, at the 1,054 turn starts in check where the pull passed them all. At the other 42 the pull ended before the group did, so these are not the figures of all 1,096. The average grows with the position: 1,275, 2,533 and 11,454 by size. The turns of that group whose optional-board move is a branch number 33 at the median and 821 on average. Pulling those alone would take a band of their own in §5.3 [NT3], which this note does not propose.
- **A node's own budget does not always last through them.** The search gives a node's generator 100,000 nodes on top of the position's move count, and 100,000 positions held (`SearchOptions`' defaults; §5.4). Under that budget the pull passed the group at 1,013 of the 1,096 turn starts in check with an optional board, with 79 such turns at the median and 551 on average. At the other 83 the budget ended first, among the candidates or inside the group. The tool does not say how many of the one-move turns the pull had met by then. A node there spends its whole budget on the pull.
- **So the generator form carries a limit on its pulls, for cost, and the limit sets its reach.** Take the 146 turn starts where the game escaped a check by such a move. Ten turns pulled from outside the set reach the game's turn at 85 of them, a hundred at 126 and a thousand at 141. A node's whole budget reaches it at 144.
- **What a limit saves is not measured.** The tool counts turns and not generator nodes, so it does not say how much of a node's budget a thousand pulls leave unspent. The thousand of ruling 1 is chosen on reach alone. The arm's own counters would give the cost.
- **The two ways find the same turns.** Wherever a pull passed that group, the generator's one-move turns are as many as the moves that pass the submission test alone: at 3,568 turn starts with the wide budget, in and out of check, and at 3,282 under a node's budget.
- **What it reaches by replay.** Every such move at the node, so the game's turn at all 146. The search as built leaves it out at 121 of them: the 77 where a legal candidate existed, and 44 of the 69 where none did.

### What could make it lose

- **Postponement.** A branch that rewinds the present does not answer the check. The boards that were in the present wait, with the attack still standing on them. A search a few plies deep may count the wait as an escape. Row 10 is what happened in Kairos when rewinds were also extended.
- **Kairos's nearest test.** Row 7 searched a wider class of the same move at nodes near the root, and neither result was conclusive.
- **Width in check.** Three more turns on a set of ten is a third more work at those nodes.

What it could gain is in two places:

- **Where a candidate is legal,** the search as built never looks at the one-move branch unless every candidate is mated. The engine's own checks are scored as if that escape were not there. Its own defence lacks a move the games played at 77 of the 510 turn starts in check that had both, 15%.
- **Where no candidate is legal,** the search as built scores the position by one turn, the first in the generator's order. At the 69 such turn starts it was the game's turn at 25, another one-move escape at 37 and a longer turn at 7. They have two one-move escapes at the median.

## The root

On 3 December this answer said that a quiet threat made at the root on an optional board is scored as if only a capture could parry it. That mechanism is wrong. After the root plays a quiet move on its optional board B, the board that follows is the opponent's (T2, T3), and the root's side cannot move on that timeline again until the opponent has. So the threat cannot be carried out, and nothing needs parrying.

What does happen is this. The root's move makes the next board on B's timeline, with the opponent to move. Unless the turn also moved the present or activated that timeline, the new board is optional for the opponent as B was for the root. Below the root the opponent's quiet reply on it is outside the candidate set, and a capture there is inside. Until that board is mandatory, the search's leaves read the timeline with the root's move made and no quiet answer to it. If the net likes the move, the root is credited with it in every line, and the comparison with the same turn without it is one-sided. The size of that bias is not measured, and it cannot be with the bootstrap or test nets.

It bears on NX36, the root's candidate set, which the note of 1 December proposes and which is not yet ruled on. Kairos's row 6 is the outside evidence. This note adds the mechanism and proposes nothing further.

## How each is tested

- **The ablation's counters** are read at G3 beside its Elo. They answer three questions. Does the full set lose because of the width of the band or the turns found in it? Are the turns found in it the one-move branches or something else? Is the answer different in check?
- **NX43 before any match.** The arm's own counters over self-play positions: nodes in check with an optional board, options replayed or turns pulled, the generator nodes those pulls spent, turns found, and how often one was the node's best turn or its cutoff. Then the 121 turn starts above, each searched from one turn earlier so that the game's escape is a reply below the root, with the arm on and off: whether the root's turn or score changes.
- **NX43 as a match,** after G3, as every search arm is (§15.1), bucketed by active timelines [NM8]. It runs after NX36 and NX37 if those are taken, since all three move the same line.
- **The mate set** (NM16) is run with the arm on, as for any change to the search: every mate it claims must be proven, and every mate the base search proves must still be found. The arm changes no proof rule: a node that searched the one-move branches has still skipped turns.

## What it would change in the spec

Nothing unless the rulings say so. If they do:

- **§15.1 and the register's Arms table** gain the row below.
- **§5.5** gains a sentence that its ablation counts what it searches outside the candidate set.
- **§5.5's "humans play an optional board in about 1–2.5% of turns"** could give the sharper figure beside it: 0.59% of turns played lie outside the candidate set (MEASUREMENTS entry 23).
- **§5.5's "keeps pulling from the full set"** could say "while", as §6.3 does and as the ruling of 4 December reads it.
- **If NX43 is taken by replay,** two sentences need the clause that §6.1 step 5 has for the hint, that a turn replayed whole and put to the submission test is turn-level legality: §5.2's "The search never applies moves to find out whether they are legal [NF13]", and §1's "the search never checks a move's legality itself". NF13's row says so already.

| ID | Arm | Changes | Kind | Why |
| --- | --- | --- | --- | --- |
| NX43 | In check, a quiet branching move from an optional board that alone is a legal turn is searched after the candidates | NT6 | Match | t0database: such a turn was played at 146 of the 579 turn starts in check that had one (all 69 with no legal candidate, and 77 of the 510 with one), and at 7 of 822 out of check; the search as built leaves it out at 121 of the 146 (MEASUREMENTS entry 23). Kairos's nearest test, not confined to checks, was inconclusive: +0.6 ± 5.5 |

The id is NX43 if the eight ids of the note of 1 December stand; its ruling 1 is open.

## Rulings needed

1. **Arm NX43, and how it finds its turns.** Whether to run it. And whether it may find them by replay: that reads NF13's "replayed whole" as covering a turn of one move, where §5.2 says the search never applies moves to find out whether they are legal. **Recommended:** yes, as a match arm after G3, with its counters and the 121 positions run first. By replay if that reading is given. If it is not, through the generator with a limit of a thousand turns pulled from outside the set, which reaches 141 of the 146 escapes in the games, against 144 with no limit. The thousand is chosen on reach alone, since the count does not say what a limit saves of a node's budget. It is the arm's one constant.
2. **Counters in G3's ablation of the candidate set,** as item 2 of the proposal lists them. **Recommended:** yes. They add no arm and no match, and they give the ruling of 4 December on widening the measurement it asks of G3.
3. **No arm for an optional band with caps and reductions of its own, and none for an "active" bonus.** **Recommended:** none now. The first is reopened if ruling 2's counters show turns other than the one-move branch as best turns or cutoffs often enough to pay for the band. The second would be a new arm, apart from NX34 and NX41, and Kairos's result is against its static form.

## How to merge

- File this note under `docs/gates/` on `phase-1c-search`, with the tool and entry 23.
- If ruling 1 is yes, add the row above to §15.1 and the register. That is a spec revision of its own, with this note and the rulings as its record.
- Run `python tools/check_docs.py`.

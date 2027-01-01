# G1c: moves that make a timeline, last in the order (arm NX37)

Built on 31 December 2026 and 1 January 2027 on the branch `phase-1c-turn-order`, cut from `phase-1c-search` at `f688099`. It is ruling 5 (a) of [ideas-2026-12-31.md](ideas-2026-12-31.md), called "the note" below, and with it ruling 10 of that note, which had to come first. What was measured before the build is in [ideas-2026-12-31-measured.md](ideas-2026-12-31-measured.md), "the note on the measurements". `docs/SPEC.md` and `docs/DECISIONS.md` are unchanged; the words that this change departs from are listed at the end, for a revision that the owner may ask for.

## Result

- **It is built and on by default.** A move that makes a new timeline and does not promote is now searched after the ordinary quiet moves, whatever it captures. One switch holds this at the root, another everywhere below it.
- **It is the search that the matches were played on.** Those matches used a prototype. This code gives the same checksums as that prototype at every setting of the switches. 200 of their games were played again on it: 199 equal the recorded ones in every column but the times, and the last, which the prototype's clock had stopped, ran on to the board limit. So their result stands for it: +161 Elo (+145 to +179) at 300 nodes a turn and +190 (+162 to +219) at 3,000, against the order before. In those matches generator and detector were held to 5,000 nodes, where the engine gives 100,000. The one match at the engine's own budgets, another session's with a copy of its own at 300 nodes, gave +115 (+88 to +143).
- **NM16's self-play clause is still not met, by 2 games in place of 18.** Of its 1,000 games 857 end in a verdict (681 before), 141 at the cap (301) and 2 undecided (18), with no fault. The run took 16 minutes on this desktop with ten processes. `docs/MEASUREMENTS.md`, entry 30.
- **NM16's mates in one are still not all found:** 463 of 475 at depth one, where the search before found 462. No false mate in all 15,371 start positions. The scan that finds the rest is a change of its own (rulings 1 and 2 of the note).
- **Four pins moved,** each recorded again on purpose by its own command. Every check that holds an earlier search holds it still.
- **None of this is a test under §12.3.** The runner for one does not exist yet, the net knows only material, and the searches were short.

## What was asked, and how it was read

On 31 December the owner was given the results of the day's ideas pass. The message named the turn order as the first thing to build and four rulings that unlock the most, ruling 5 ("the new turn order and the test list") and ruling 10 ("how the copy check covers the Kairos commits I opened. It comes before building anything from Kairos") among them. The owner answered: "Build the turn order".

This was read as a yes to two things and no more:

- **ruling 5 (a):** new-timeline moves last, on by default, one switch for the root and one for the rest;
- **ruling 10, as recommended there:** the harness's own copy check reads the commits of ftxi and Kairos that reading passes have opened. That is ruling 7 of [G1a.md](G1a.md), alternative (a), open since 2 December, and until it was given, ruling 11 of [G1b.md](G1b.md) held back everything taken from Kairos.

Both readings are the session's, and the owner can reverse either. Ruling 5's other parts, the list of tests and the ablations held back, are not taken as given, and neither is any other ruling of that note.

## The rule

`include/fractal/search.hpp`, "Branches last", has the definition. In short:

- **What it reads.** One move, not the whole turn. A move *branches* when it makes a new timeline: it lands on a board that is not the last of its timeline, or on one that another move of the turn has already played.
- **What it does.** Under the main scorer such a move, unless it promotes, ranks last of the quiet moves. Killers and history don't rank it, and a capture leaves the capture band. On a board that must be played it takes the lowest score of the quiet band, which is still above leaving the board. On another it takes the lowest of the optional band.
- **What keeps its place.** A promotion; a move that the transposition table remembers for the node, which keeps the hint's band; and a turn that branches on a board that must be played and captures without branching on another, which still sums in the capture band.
- **At the root** the rule changes the order and leaves no turn out by itself. But where the root's generator stops at its budget, or the search is cut short, the turns not reached are now those that make a timeline.
- **Below the root** turns are left out by it as well, each as a skip: a branching capture from a board that need not be played is no candidate; one from a board that must be played lies behind the late-move cap; and a quiet turn of two or more moves that holds a branching one is skipped by board rank more often. Among quiescence's escapes from check the first four of this order are searched.
- **Quiescence's own scorer never reads it,** so which captures it takes does not change.

The switches are `SearchOptions::branches_last_root` and `::branches_last_below`. Both are off in `plain()` and under `--heuristics off`, so the lines that hold earlier pieces' searches hold them still. Both are in the table's tag, and `fractal-searchcheck` and `fractal-evalshare` take both names in `--switches`.

**Where the idea is from.** Below the root it is Kairos's: that engine orders its turns first by how many new timelines they make (its commits `8b438392` and `3c3853b6`; the note has the figures). At the root it goes past Kairos, which has it there only in part. The code was written from the note's words, the header and the rulebook. No source of Kairos was open while it was written, and the copy check below finds nothing of it here.

## The same search as the one measured

The matches of [ideas-2026-12-31-measured.md](ideas-2026-12-31-measured.md), section 10, were played on a scratch copy of `phase-1c-search` with the rule behind a switch. This code was written again for the tree and then held to that copy:

| What | Both switches on | The root's alone | The other alone | Both off |
| --- | --- | --- | --- | --- |
| `fractal bench` | 10568871550704628884 | 12637494560454721836 (the copy's) | 6354164331687925796 (the copy's) | 10783869319108338455 |
| The search check on CI's line, test net 1 | 17574165252261498463 | 17188528347165727837 | 12786655793810481771 | 3953747515176712902 |
| The same at depth 3, 3,000 nodes, every 60th position, the bootstrap net | 56890201100988469 | 9230518525953811768 | 12934019400671835345 | 10919760823165848162 |

Each figure of the two search checks was printed by both programs, and the bench's where the tool can set the switches. "Both off" is the search before, and its first two figures are the pins it had.

- **The digests** of 82 small positions, under quiescence 2 and 0, equal the copy's too, once one counter is set aside. The copy went on counting remembered turns outside the candidate set by the old set, which moves the digest at 12 of the 82. With that counter left as the copy had it, all 82 are equal.
- **Two of the matches were replayed in part on this code:** the same starts, limits and ends, but ten times the clock. 152 games at 300 nodes a turn and 48 at 3,000 were played. All 152 and 47 of the 48 equal the recorded games in every column but the times. The 48th had been stopped by the clock on the busy machine of that night, and here it ran to the board limit.

## What it gains

From section 10 of the note on the measurements, against the order before, on the copy, with the bootstrap net unless said. "A net that seldom ties" is that net with small random values added, so that it seldom gives two turns the same score.

| Form | Nodes a turn | Pairs | Won, lost, drawn | Elo |
| --- | ---: | ---: | --- | ---: |
| Both switches | 300 | 400 | 403, 56, 341 | +161 (+145 to +179) |
| Both switches | 3,000 | 174 | 188, 15, 145 | +190 (+162 to +219) |
| Both switches, a net that seldom ties | 300 | 341 | 338, 39, 305 | +163 (+146 to +182) |
| Both switches, a net that seldom ties | 3,000 | 180 | 187, 20, 153 | +175 (+151 to +199) |
| The root's switch alone | 300 | 240 | 228, 38, 214 | +145 (+125 to +167) |
| The root's switch alone, against both | 3,000 | 240 | 173, 237, 70 | −47 (−74 to −20) |

That section says what to keep in mind: no net used could see what a timeline is worth, generator and detector had 5,000 nodes and not 100,000, games at 150 boards counted as draws, and the root's half has no support from Kairos.

## NM16

**Self-play.** The 1,000 games were played on this tree from the same starts as in December ([MEASUREMENTS.md](../MEASUREMENTS.md), entry 30). 816 end in mate, 41 in stalemate, 134 at the turn cap, 7 at the board cap and 2 undecided; in December it was 605, 76, 39, 262 and 18. The two undecided games, 484 and 556, are new, and none of December's 18 is among them: the detector finds a legal turn at both when it is given more nodes. **The clause is not met, at 2 of 1,000.** The slice's pin no longer names an undecided game, so `check_selfplay` no longer prints "NM16 NOT MET": the pin speaks for its 40 games alone.

More games run to the turn cap than before, 134 for 39, and nearly all of them are loops. A rule for loops is ruling 1 of [gen-1-data-2026-12-31.md](gen-1-data-2026-12-31.md), and no part of this.

**Mates in one, at depth one.** The project's own count, `fractal-searchcheck --mates start`, was run whole on this search, from 23:36 on 31 December to 03:39 on 1 January. It lists every legal turn at each of the 15,371 start positions without the search, and holds the search's claim to that list. 475 of the positions have a mate in one, and the search finds 463 of them, where the search before found 462. It gains four (t0db-0005 turn 30, 0261 turn 29, 0365 turn 22 and 0592 turn 67) and loses three (0047 turn 49, 0053 turn 43 and 0588 turn 46). It claims none at the 14,387 that have no mate. At the 509 that the count can't decide 38 of its claims are confirmed, where 24 were. **The clause is not met, at 12 of 475** (checksum 18235821755153974755; December's was 4213352810767119543). At all twelve the root's generator stops at its budget before it comes to the mating turn. Of the 518 mates in one known from any run the search before finds 486 and this one 501: it loses six and gains twenty-one.

## Pins

Each moved for the one reason that the default order changed, and each was recorded by its own command.

| Pin | Before | Now | Recorded by |
| --- | --- | --- | --- |
| The bench's signature, `tools/inventory/bench-signature.txt` | 10783869319108338455 | 10568871550704628884 | `tools/check_bench.py --record`; then "as pinned" on the widest path and on the scalar path |
| The self-play slice, `tools/inventory/selfplay-slice.txt` | 3231556643579234487; 29 verdicts, 10 at the cap, game 600 undecided | 16585615163827489940; 33 verdicts, 7 at the cap, none undecided | `tools/check_selfplay.py --record`, 119 s for this and the next |
| The short run, `tools/inventory/selfplay-slice-short.txt` | 4379147599067268971; 18 verdicts, 22 at the cap | 4888703055693764955; 19 verdicts, 21 at the cap | the same run |
| The search check's default line, three times in `.github/workflows/ci.yml` | 3953747515176712902 | 17574165252261498463 | the line itself, "findings: 0" |

The other three lines of the search check did not move: 10077710911993804378 (`--driver plain`), 1885327506247645378 (`--quiescence 0 --heuristics off`) and 15845254965699778106 (`--heuristics off`). No pin of the rules engine moved, and no copied file of the engine changed.

**The test inventories** gain the new suite's 9 cases and one case of the heuristics' suite. Fractal's suite has 546 cases where it had 536. The five inventories (`fractal-tests.tsv` and the two halves each of the scalar-path and thread-sanitiser jobs) were recorded again by `tools/run_tests.py --write-inventory`, each with the options its CI job runs it with. CI's scalar-path jobs run the new suite in the second half, and both thread jobs leave it out, since it starts no thread.

## Tests

**A suite of its own,** `tests/test_search_order.cpp`, 9 cases, 23 s here. It states the rule again in its own words and holds the search to that:

- every option of every playable board at 89 positions, one of them under Reversed Royalty's rules, at both roles, with the switch on and off, with and without a hint, killers and history, the branching twins of jumps among them: 98,832 scores;
- every turn read back from its sum as from its moves, and in the bands' order: 14,642 turns;
- the nodes of a one-iteration search taking the turns that a generator under the rule's own scorer yields first, at each of the four settings: roots, nodes below the root, and a sample of quiescence's nodes in check, each kind with nodes whose turns the switch changes;
- the same in a search that deepens, with a table, replayed hints, aspiration, the null move and reductions: 2,123 nodes;
- in the default search as it plays, at nodes with one playable board: every turn that the rule puts last searched after every one it doesn't;
- a branching capture from a board that need not be played: no candidate, and found by widening where it is the only legal turn; the root taking every legal turn;
- one from a board that must be played: behind the late-move cap;
- NM15: 1,552 roots equal to plain minimax over the four settings and two nets with nothing left out, and 230,349 claims true with the candidate limit on.

**The older suites.** The options, the tag and `fractal-evalshare`'s case list the two switches. The honesty sweep has six new rows for the order: alone, with the caps, with board-rank pruning, and with all eight devices far from their defaults. A digest case holds it with all eight on. Board-rank pruning's ranks, history's and the killers' models and the mate guard are each held with it on as well. The sweep's rows of the eight devices switch the order off, so that they and their floors are the ones recorded in December. In `tests/test_selfplay.cpp` two cases take another game, because under the new order the old ones no longer showed what the case needs: a game that history changes, and a game that makes timelines. The search check's mates mode now prints every switch it searches under.

**Planted faults.** 25 faults were planted one at a time in private copies of `src/search.cpp` and its header, and each fails at least one case. A reviewer planted 59 more ("Reviews").

## The harness's copy check reads opened commits

`oracles/gate.toml` has a list, `[[boundary.opened]]`, of the commits of pinned engines that reading passes opened. `python oracles/harness.py sync` fetches them, and the harness's copy check reads their files by the rules it reads the pins by. 35 are listed: the thirteen of the passes of 1 and 31 December that ruling 10 names, 21 more test commits of Kairos that the second pass's readers had opened and the note left out, and ftxi's `7e8bbca` of 17 November.

- **It finds nothing of them in the tree:** `harness.py boundary` prints "boundary: ok". It holds 49,006 fingerprints of the pins, the same as before and each placed where it was.
- **The rest of what the pass of 31 December looked at was checked once.** Its agents' own commands show that they had files or changes on the screen at 394 commits of Kairos, and read the messages of 394 more. The same check, run in memory with all 788 read, finds nothing either. They are not on the list: most lie behind a listed commit, and a list of hundreds would cost every fresh checkout their fetching (ruling 3).
- **The note was wrong about one of them.** It said that only notes and design documents were read on Kairos's `relabel` branch. Two source files were opened there too. The note is corrected.
- **What a fresh checkout pays.** CI checks the pins out without history, so its gate job now runs `sync` first. Into such a checkout the commits come without their history and without files over 200 KB: one of them holds a gigabyte of data, and comes down as 18 MB in 4 s from GitHub. A full checkout, such as a developer's, takes them whole.
- **A misspelt entry is refused** now, where before a name that `[boundary]` doesn't have was dropped without a word.
- **The change is to copied files,** eight under `oracles/`, each marked in its header and in `PROVENANCE.md`. Nineteen tests are new. The one edit to a test that was copied is in the fixture `oracles/tests/support.py`: its made-up repositories are checked without the list, as they are without the waivers, since they have none of its engines (ruling 5).

A builder made it, and two agents that had not seen it built checked it: one against the rules, one by breaking it. They found no fault in the code. They found that CI's gate job would have failed without the `sync` step, the missing commits, and 19 planted faults that the first tests let through. The tests as they are catch 18 of those; the last would only refuse one commit id listed under two projects, which can't happen. Seven more faults in what was changed after them are each caught.

## Reviews

Three agents that had not seen it built each tried to break it on 31 December and 1 January. **None found a fault in the search.**

- **The logic.** With both switches off, about 900 random searches (random positions, numbers, tables, hints and node limits; over 500,000 nodes) equal the base's in every node report and counter. With them on, 2,054 random searches gave 2.1 million claims, each held to the full-width reference, and none is false. No turn is dropped anywhere without the skip that keeps the bounds honest.
- **The text.** Fourteen points, and eleven more from the reader of the logic, all taken. Among the twenty-five: a unit test of the search check's printed line that CI would have failed; two sentences of the header that were not true of a turn that branches from an optional board, or where the root's generator stops; and board-rank pruning, which the header had left out: a quiet turn that holds a branching move is now skipped by rank more often, since such a move ranks below nearly everything on its board.
- **The tests.** 59 faults more were planted. The first form of the tests saw 31 of them without help from a recorded number, 25 only through one, and three not at all. Ten additions came of it: the order held in a search that deepens with a table, replayed hints, aspiration, the null move and reductions; in the default search as it plays; under Reversed Royalty's rules; with Black to move and with three boards at the root; for the branching twins of jumps; in board-rank pruning's ranks, history's and the killers' models; and the mate guard with the order on. As they are now the tests see 53 of the 59 without a recorded number, and five more through the digests. One is not seen: it only miscounts a statistic, the remembered turns outside the candidate set, for a promotion that branches from a board that need not be played.

**A tool reads the old set on purpose.** `fractal-optional` counts what recorded games play against the candidate set as §5.5 words it. It says so now, and keeps giving `docs/MEASUREMENTS.md` entry 23's figures (ruling 4).

**The self-play tool's openings do not follow the order** (ruling 4). It draws an opening turn from the first 32 that a generator yields, scored by the search's scorer with this rule off, so the 1,000 games start where they always did.

**That corrected the note of 31 December.** Its prototype had drawn the openings under its own order, so 229 of its 1,000 games had not started where December's did. All 1,000 were played again from the right starts. The counts of ends moved by one or two in a thousand. The time moved far more: the note said that the new order plays the same 105 games in a thirtieth of the time, 85 s for 2,649 s, and it is about an eighth, 325 s for 2,520 s, played side by side. The notes carry the corrected figures and say so.

**The papers were read once more,** by two agents that had followed none of the work: one held this report, entry 30 and the corrected notes to the raw files, the other read them as the one who has to rule on them. Thirty points, all taken. Among them: sentences of the notes that still had figures of the first runs, one of them under a ruling; the 229 above, which stood here as 784, the number of games that draw an opening; and what rulings 1, 4, 6 and 7 cost.

## Checks

All on this desktop (Ryzen 9 9900X, Windows 11, MSYS2 ucrt64 g++ 16.2.0, Release, warnings as errors), on the tree as it is filed, 1 January 2027.

| Command | What it printed |
| --- | --- |
| `cmake --build build/engine` | No warning |
| `tools/run_tests.py`, the copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| `tools/run_tests.py`, Fractal's suite, in the run that recorded its inventory | "total 546 0 0" |
| `tools/check_inventory_split.py`, both of CI's lines | "27 suites and 546 cases of fractal-tests.tsv, each in exactly one half or named as left out", twice |
| `tools/check_provenance.py` | "221 copied files; 171 unchanged, 50 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "20 search sources, 0 findings" |
| `tools/check_bench.py`, on the widest path and with `FRACTAL_SIMD=scalar` | "the signature is 10568871550704628884, as pinned", twice |
| `tools/check_selfplay.py`, and with `--short` | "the slice checksum is 16585615163827489940, as pinned"; "the short run's slice checksum is 4888703055693764955, as pinned" |
| `fractal-searchcheck`, CI's four lines | "checksum as expected" and "findings: 0" at each |
| `fractal-searchcheck --mates start`, the whole count | "with a mate in one (the enumeration's witness): 475", "found at depth one: 463", "missed: 12", "false mates: 0" |
| The tools' own tests | "Ran 193 tests", "OK" |
| `oracles/harness.py verify` | Exit 0; all eight sections ok, the boundary's copy check over the pins and the 35 commits among them |
| `oracles/harness.py gate --tier commit` | "oracle layer [commit]: ok", "SMOKE TEST - PASSED", "0 declined" |
| `oracles/harness.py gate --tier nightly` | "oracle layer [nightly]: ok", "engine differential: PASSED", "0 declined"; it gates Defended Pawn, Half Reflected, Reversed Royalty and Two Timelines. 34 minutes on the busy machine |
| The harness's own tests, its 27 files run side by side | 724 tests, every file OK, 5 skipped |

**Not run:** the long cases of the suites; `fractal-legality --verify`, since no file of the rules engine changed; anything under a sanitiser; and CI. The nightly tier's cwmtt and chessin5d were built for it by the harness's own command, from archives that this machine already had.

A first run of the whole suite failed one case, `engine_position_and_go_right_after_the_end_record`, at its watchdog's 300 s while the machine was overloaded. It passes in 2 s alone, and in every run since. Three cases of `tests/test_threads.cpp` that count nodes against a clock fail now and then on a busy machine, on the base commit as on this tree.

## What this does not show

- **Strength by §12.3's rules.** The runner of NM7 does not exist. The note has the runner's first match, after one of the runner against itself, confirm this order.
- **Strength with a trained net.** A net that can see what a timeline is worth may gain less from this order, or nothing. Row 14 of the note's list of tests has both halves tested again with the first trained net, and P5 (committed) lets a half go that its test does not support.
- **The scorer's other layout.** Ruling 23 of `G1c-heuristics.md` says that it belongs in any proposal for the root's order. It was not tried with this one: the gains came with the layout as built.
- **Evaluation's share of search time** [NN12], part c's third open clause, was not measured on this tree. On the scratch copy the order raised it from 59% to 66% on workload (a) of `G1c-evalshare.md`, and from 69% to 70% on a quarter of (b), where at most 50% is asked. The new relation scan, ruling 3 of the note, brought it to 42% and 48%.
- **What it does to gen 1's data.** In 41 of NM16's games from gen 1's own starts, played on the copy under both orders, 5% of the turns make a timeline, where 36% did; part of that is its loops, which make none. So gen 1's net will seldom see a crowded position (item 9 of `gen-1-data-2026-12-31.md`). And 81 of the 400 games from those starts meet a cap, where 208 did: still just over the one in five at which §9.2 has the settings looked at again before anything trains. With the rule for loops it was 6.
- **Other compilers and targets.** Every figure here is this desktop's, under MSYS2's g++ 16.2.0. CI has not run this tree.
- **The sanitiser jobs' time.** They run near their marks, and the rule is that a push is projected first ([G1c-driver.md](G1c-driver.md), ruling 46). It is made from pairs measured under the same sanitiser, before and after, and this machine has none, so it is owed. An estimate stands here until then ("The sanitiser jobs, estimated").

## The sanitiser jobs, estimated

Each job's suites, in the sample that a sanitiser build takes, were run before and after the change without a sanitiser: Release, each pair at the same time, processor time, at least two pairs a job, and the larger growth is given. The bases are those of `G1c-driver.md` as its last runs left them: each step on the slowest runner on record, and the most that a job has spent outside its step.

| Job | Base | Growth here | Estimate | Mark |
| --- | --- | ---: | ---: | ---: |
| Address and undefined behaviour, widest path | 601 + 1,680 x r | 1.017 | 2,310 s | 2,700 s |
| Scalar path, first half | 283 + 2,276 x r | 0.990 | 2,536 s | 2,700 s |
| Scalar path, second half, where the new suite is | 283 + 2,233 x r | 1.061 | 2,652 s | 2,700 s |
| Thread, the suites that start threads | 171 + 1,129 x T | 0.94 | 1,230 s | 2,400 s |
| Thread, the other suites | 181 + 1,765 x T | 0.994 | 1,935 s | 2,400 s |

Every job stays under its mark, the second scalar half by the least: it reaches 2,700 s at a growth of 1.08. The two pairs of a job agree to within 0.01. The suites that start threads had a first pair of 0.51 on a crowded machine, which three more did not bear out (0.94 together), so it is left out. In the last two runs of the code this is built on (52963388556 and 52963388528) the three address and undefined-behaviour jobs took 1,558 s to 2,177 s. The pairs of record are still owed, since a sanitiser may weigh the new cases otherwise.

## What the spec says now

Turning the order on by default departs from the words of `docs/SPEC.md` and the register in these places. All the decisions are provisional [NT3, NT4, NT6, NA3, NA5, ND4]. Neither file is edited; this is the proposal for the next revision.

| Where | What it says | What it would say |
| --- | --- | --- |
| §5.3, the table | A capture is in the capture band, on any playable board | But a move that makes a timeline and does not promote, whatever it captures, comes last of the quiet moves: below every killer and history value on a board that must be played, and at the foot of the optional band on one that need not be |
| §5.3, above it | A turn's sum shows whether it holds a capture | Whether it holds one from the capture band |
| §5.5 | Below the root a turn leaves each optional board, or captures or promotes on it | Captures there without making a timeline, or promotes |
| §6.1 step 8 | A node searches at most so many quiet turns | And at the cap leaves the captures that make a timeline too |
| §6.2, in check | Up to four evasions from the full set | The same words; the four are the first of the new order |
| §6.4 | The outside evidence for each part | A row: Kairos orders its turns by how few timelines they make, and letting some of them compete by score instead cost it 41.9 ± 5.9 (its `8b438392`, 11,658 games); at its root it has this in part |
| §9.2 [ND4] | Gen 1's opening turns are drawn from the candidate set of §5.5 | From that set and the captures it no longer holds, so that the openings don't follow the order (ruling 4) |
| §15.1, and the register's arms | Neither has NX37 yet | NX37 in its wider form, on by default, its two halves ablated with the first trained net |

## Rulings needed

1. **The order, on by default.** Ruling 5 (a) of `ideas-2026-12-31.md`, read from "Build the turn order". (a) As built. (b) The root's switch alone. It gives most of the gain at 300 nodes a turn, +145 of the +161, and leaves no turn out by itself; at 3,000 the two together beat it by 47 (20 to 74). The pins and NM16's two counts are then taken again. (c) Both off until a match under §12.3. December's pins and figures then come back, its 18 undecided games among them. **Recommended:** (a), which stands if nothing is said.
    - (a) and (b) set aside three open recommendations: ruling 2 of `test-list-2026-12-17.md`, which would keep NX37 an arm; the branch band in ruling 2 of `ideas-2026-12-01.md`, which was for quiet moves alone; and, for these two switches, ruling 2 (b) of `test-before-merge-2026-12-02.md`, by which they would enter on a match.
    - They also reopen part of the answer of 24 December. "Change the order first" was offered then and not taken, and that day's file reads the answer as leaving the main scorer's layout as built (ruling 23 of `G1c-heuristics.md`).
2. **The spec's words,** the table above, in the next revision. **Recommended:** yes.
3. **Which opened commits the harness's copy check reads,** G1a's ruling 7. (a) The 35 listed, by the rule that `oracles/gate.toml` states: a commit whose files a pass opened is listed, and those behind it of which only the changes were read are not. The rest of the 788 were checked once. (b) Every commit whose files or changes a pass had on the screen, 394 for the last one. (c) The thirteen alone. **Recommended:** (a). A commit can vanish upstream: 28 of the 32 of Kairos are on side branches, which its owner may rewrite or delete. Then `sync` names it and CI's gate job fails until its entry is taken out, with the reason in a gate report.
4. **Two tools that keep the order's rule off:** `fractal-optional`, which measures §5.5's set as worded, and the self-play tool's openings. The other way is to let both follow the order: entry 23's figures would then move, and 229 of NM16's 1,000 games would start elsewhere than in December. **Recommended:** as built. The first follows the spec when ruling 2 changes it, and §9.2's opening generator, not built yet, would keep to the old set as these openings do.
5. **The edit to a copied test's fixture,** `oracles/tests/support.py`. **Recommended:** accept. It loosens nothing: the made-up repositories have none of the listed engines.
6. **A sentence of `AGENTS.md`** is out of date, and is the owner's to change. It says of a commit of an engine that the harness pins: "list such a commit in the gate report instead". Proposed: "where files were opened as they stand at such a commit, add it to `[[boundary.opened]]` in `oracles/gate.toml` instead, run `python oracles/harness.py sync`, and name it in the gate report; a commit of which only the changes were read is named in the gate report alone". Two readers of the last pass followed the old sentence to the letter, and their commits reached neither list. **Recommended:** yes.
7. **The finished search.** `G1c-rulings-2026-12-24.md` names the search with the eight devices on as the one that NM16's games and the budgets' sizing are run on. (a) It is now this one, and entry 30 stands for NM16's 1,000 games on the desktop. The sizing of the budgets (entry 28) was measured on December's search, so it is owed again on this one before G1c closes. (b) December's stays, and this is an arm. **Recommended:** (a).

## How to merge

- The branch is `phase-1c-turn-order`, on `phase-1c-search` at `f688099`. That branch's pull request into `main` is a draft with two clauses of NM16 open, and this can go into it.
- **The three notes of 31 December and the 33 pins of `tools/copy_check.toml` go in first:** the header, the harness's list and `PROVENANCE.md` cite them.
- **`phase-1c-travel-and-checks`,** another session's branch from the same base, changes the same scorer behind switches that are off. The two meet in `SearchOptions`, the table's tag, `OptionScorer`'s constructor and `move_score_counted()`, the tools' lists of switches, and the test lists, and every meeting is small. That session played its switches on top of this order, on a copy with the two merged, and reports +15 (+5 to +26) at 300 nodes a turn and +26 (+3 to +48) at 3,000 for one of them, its travel fix. The other, checks first at the root, lost 41 (21 to 60) and should stay off beside this order. If this goes in first, its pins move only when a switch of its own is turned on.
- **`phase-1c-search-proposal`,** a third session's branch from the same base, holds one note and no code, `search-changes-2026-12-31.md` (`889d5c1`). Its rulings 1 and 4 ask what rulings 1 and 3 ask here, so one answer serves both papers. Its rulings 2 and 3, a mate check at the root and a rule for loops, are no part of this. It was written before the games were played again from the right starts. Where it has 1 of the 1,000 games undecided with this order and none with all three of its changes, the replay has 2 and 1. Its 79 games, 2,207 s and 74 s there, took 2,106 s and 130 s when they were played side by side.
- **Before the push:** the sanitiser jobs projected (ruling 46 of `G1c-driver.md`), on a machine that has the sanitisers. By the estimate above all five fit. CI's four targets then print the pins above, or NE4 is broken. The nightly tier, which a change to copied files owes before it merges, has passed on this tree ("Checks"); it is run again only if such a file changes once more.

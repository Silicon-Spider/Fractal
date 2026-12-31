# Rulings of 1 January 2027 on the three changes to the search and to self-play

[search-changes-2026-12-31.md](search-changes-2026-12-31.md), "the proposal" below, ended with four rulings. The owner answered all four on 1 January 2027, each as it recommended. This file records the question and the answer, what they rule, what they leave open, and the figures of the proposal that have been corrected since. **Nothing has been built on this answer yet,** and `docs/SPEC.md` and `docs/DECISIONS.md` are unchanged.

**G1c has not passed.** NM16 is not met on `phase-1c-search`. It isn't met with change 1 either, which another session has built on the branch `phase-1c-turn-order`: 463 of the 475 mates in one are found there, and 2 of the 1,000 self-play games end undecided.

## The question and the answer

The session asked "How do you want to rule on the proposal?" and offered three answers. The owner took the first:

> As recommended
> I record yes to all four in docs/gates on this branch. I build nothing yet

The second line is the session's own description of that answer. The other two were "Push it first", with no rulings yet, and "Build the mate check", which was a yes to rulings 2 and 4 only.

## The rulings

| # | Question | Ruling |
| --- | --- | --- |
| 1 | New-timeline moves last: on by default, and into `phase-1c-search`? | **Yes, (a):** at the root and below it, each half behind its own switch |
| 2 | The mate check at the root? | **Yes, (a):** every single move, on by default behind its switch, within the limits set out under change 2. With it come two permissions, for the root alone: to play a single move on a copy to see whether it is a legal turn by itself, and to ask the detector where no generator has stopped and play the turn that it proves [NT5, NA6, both committed] |
| 3 | A way out of loops in self-play? | **Yes, (a):** one turn at random, and the game goes on, in NM16's tool now and in gen 1's generator when that is built. The game's record marks the turn [ND1, committed] |
| 4 | How is code checked against the Kairos and ftxi commits that the ideas passes opened? | **Yes, (a):** the harness's own copy check reads them as well as its pins, before changes 1 and 2 go into `phase-1c-search` |

The price of each is set out beside it in the proposal.

By the proposal's own words "As recommended" also asks for one revision of the spec and the register, with the rows under "What would change in the spec", three of them on committed decisions. It is owed. It isn't made here, since the answer was to record and to build nothing yet.

## What they settle in other reports

Each is marked where it stands, but for the last two rows, whose notes are on `phase-1c-turn-order`.

| Report | Its ruling | What this answer gives |
| --- | --- | --- |
| [G1a.md](G1a.md), [G1a-copy-check.md](G1a-copy-check.md) | 7; 4, second part | (a) |
| [G1b.md](G1b.md) | 11, "Left out" | Everything from the ideas pass of 1 December was kept out of the code until the ruling above was given. That condition is met. Each idea still needs a ruling of its own, and part c's closing report still waits until its code has been held to those commits |
| [G1c-mates.md](G1c-mates.md), [G1c-step10.md](G1c-step10.md) | 7; 2 | The cure of NM16's first clause: changes 1 and 2 together |
| [G1c-selfplay.md](G1c-selfplay.md) | 4 | One setting of NM16's 1,000 games: the random turn where a game goes round. The others are still to be confirmed |
| [G1c-heuristics.md](G1c-heuristics.md) | 23 | The new order goes in without the scorer's other layout, which wasn't tried with it |
| [G1c-rulings-2026-12-24.md](G1c-rulings-2026-12-24.md) | The finished search | It becomes the one with the new order. The proposal said that a yes reopens this part of that day's answer |
| [test-list-2026-12-17.md](test-list-2026-12-17.md) | 2 | Set aside: NX37 goes in now, in a wider form, and doesn't wait as an arm |
| [ideas-2026-12-01.md](ideas-2026-12-01.md) | 2 | The branch band goes in, for captures as well as quiet moves. Killer replay stays open |
| [test-before-merge-2026-12-02.md](test-before-merge-2026-12-02.md) | 2 | Set aside for change 1, as the proposal says. Change 2 goes in the same way by its own ruling: on by default without a match of record, and ablated at G3. Open for everything else |
| `ideas-2026-12-31.md` | 5 (a) and 10; 2 (a); 1 | Yes to 5 (a) and 10. Yes to 2 (a), but not to how it reads NM16's clause, and with every single move tried where that note has the travelling ones. 1 for the root's mate check alone |
| `gen-1-data-2026-12-31.md` | 1 | (a), for self-play. Its half on matches wasn't asked |

## What they settle in the turn-order report

`G1c-turn-order.md` came with change 1 on `phase-1c-turn-order` (`c0886b4`), after the proposal was put. So its seven rulings were not before the owner with these four, though two of them ask the same thing. Pull request #14, which would merge that branch into `phase-1c-search`, names its rulings 1 and 7 as the two that matter most before the merge. This answer gives the first, and the second but for one point. The session reads it so:

| Its ruling | What this answer gives |
| --- | --- |
| 1. The order, on by default | (a). What is built there is the form ruled here: the session held the commit's search code to the proposal's words |
| 2. The spec's words | Those for §5.3, §5.5, §6.1 step 8 and §6.2, which both tables have. Its rows for §6.4's evidence, §9.2's openings and §15.1's arm weren't asked here |
| 3. Which opened commits the check reads | (a), by ruling 4's words, "the commits that the ideas passes opened": its 35 are those whose files a pass opened. The proposal didn't put the choice between them and the 394 whose changes were on the screen |
| 4. Two tools that keep the new order off | Yes for the self-play tool's openings, which the proposal keeps in today's order. `fractal-optional` wasn't asked here |
| 5. The edit to a copied test's fixture | Not asked here |
| 6. A sentence of `AGENTS.md` | Not asked here |
| 7. The finished search | It is the one with this order, and the generator's and the detector's budgets are to be sized again on it. Whether entry 30 stands for NM16's 1,000 games wasn't asked here |

## Figures corrected since

The proposal took its self-play figures from the other pass's first runs. On 1 January, after the proposal was put, that pass found that 229 of those 1,000 games had not started where entry 29's did. It played all 1,000 again from the right starts, and timed every ninth game under each order on one machine. This session counted both sets of files with one program. The first set gives the proposal's figures, and the second gives these:

| | In the proposal | Corrected |
| --- | ---: | ---: |
| Undecided, of NM16's 1,000 games: change 1; all three | 1; 0 | 2; 1 |
| At a cap, of the same 1,000: change 1 | 140 | 141 |
| Time for the same games: today; change 1 | 2,207 s; 74 s (79 games) | 2,520 s; 325 s (105 games) |
| Change 1 is faster by | 30 times (15 to 55) | 8 times (4 to 16) |
| Its root's half alone is faster by | 4 times (2 to 13) | 2 times (1 to 4) |
| Timelines at the end of those games: today; change 1 | 36; 5 | 32; 6 |
| Turns that keep a result under ruling 3: (a); (b) | 8,947; 6,878 | 8,775; 6,966 |

- **One of them was the proposal's own mistake.** It counted 81 searches that ended a game, and so played nothing, as turns: its 8,947 should have been 8,866.
- **Not taken again:** the 40 s for the same games with all three changes.
- **What didn't move.** Of the 400 games from gen 1's kind of start, as many meet a cap as before: 208 today, 81 with change 1, 6 with changes 1 and 3, and 3 with all three. With all three a quarter of the turns lose their result, as before. The mates and the matches don't rest on those starts.
- **No recommendation rested on a figure that moved.** Ruling 1 was for strength and, with change 3, for the capped games. Its alternative (b), the root's half alone, looks weaker than it did, since it may save no time at all. Under ruling 3, (a) still leaves a quarter more turns with a result than (b).

## What stays open

- How NM16's first clause is read where its count can't decide ([G1c-mates.md](G1c-mates.md), ruling 3), and what an undecided game means for its second ([G1c-selfplay.md](G1c-selfplay.md), ruling 2).
- NN12, and the relation scan that it needs (`ideas-2026-12-31.md`, ruling 3).
- Playing a move to see whether it is legal anywhere but in the root's mate check ([optional-boards-2026-12-16.md](optional-boards-2026-12-16.md), ruling 1).
- What a match does with a game that goes round.
- Everything above that wasn't asked here, and every other ruling of the day's notes.

## What follows

1. **Change 1 and the copy check** are built, in one commit on `phase-1c-turn-order`, which the owner had pushed on 1 January 2027. Pull request #14 is open for it, and rulings 1 and 4 allow the merge. The sanitiser jobs were not projected before the push, as ruling 46 of [G1c-driver.md](G1c-driver.md) asks, so CI's own times on it have to show that they fit.
2. **Change 2** is not begun. It goes on a branch of its own on top of that one, built and tested as the proposal says. The limit on the whole check is set there, with its reason in that piece's report.
3. **Change 3** is not begun. It comes after change 2.
4. **NM16's two counts and the sizing of the budgets** are run again on the search with the changes in.
5. **The spec's revision** is made once, with the rows of the proposal and of the turn-order report together, and those of the day's notes as they are ruled.

## Rulings needed

None new. The turn-order report's 5 and 6 are still to be given, with the parts of its 2, 3 and 4 that weren't asked here.

## How to merge

This branch holds documents only: the proposal, this file, and a sentence or two in each report marked above. It was cut from `phase-1c-search` at `f688099`, and changes no file that `phase-1c-turn-order` or `phase-1c-travel-and-checks` changes, so it can go in before or after them.

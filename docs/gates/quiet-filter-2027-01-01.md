# The quiet filter, and the positions the net gets wrong

1 January 2027. The owner asked whether to train more on the positions where the net does worse, as Leela and Kairos have, and then for what is best here and how such engines handle it. This note answers both, with a count made on Fractal's own self-play.

**The owner gave all six rulings on 1 January 2027, each as recommended.** [quiet-filter-2027-01-01-rulings.md](quiet-filter-2027-01-01-rulings.md) records them and the twelfth spec revision. The text below stands as it was ruled on.

It was written against the spec's eleventh revision and changed neither `docs/SPEC.md` nor `docs/DECISIONS.md`. Documents that are only on `phase-1c-search`, `phase-1c-turn-order` or `phase-1c-search-proposal` are named and not linked. Ideas only, no code [NF12].

## Summary

- **Fractal is set to do the opposite of what was asked.** The quiet filter [ND6, spec §9.4] keeps a position only where the search agreed with the net. Of 22,186 positions from 800 self-play games it keeps 36%, and those hold 0.6% of all the disagreement between search and net.
- **It also throws away most of what makes this 5D chess.** It keeps 85% of the positions with one active timeline and 5% of those with three or more. Those are 52% of the positions searched and would be 7% of the positions trained on.
- **Gen 1 would take about a million games** to reach the ten million positions ND2 asks for. ND2 names 250,000 games as the least.
- **The strong engines use such positions more, not less.** Lc0, KataGo, Stockfish and Kairos have each done it in some form. A few small ones have a rule like Fractal's. The two published tests of such a rule both lost by it, 39 Elo and about 29. In this spec it looks like a slip in a rewrite.
- **Proposed: a position is quiet when the mover is not in check and quiescence finds nothing there worth more than K/8.** That keeps 70% of the positions, 46% of the disagreement and half of the positions with three or more timelines. Ten million positions then take about half a million games. In shogi a filter of this kind gained 87 rating points over none.
- **The owner's idea then gets a place of its own, from gen 2:** a share of the games starts from positions that the last net misjudged, as Stockfish did in 2021. Extra weight on them [NX27] stays last.
- **Six rulings are needed.** The second is due before the writer of game records is built, the others before gen 1 is trained on.

## What the filter says, and where it came from

Spec §9.4 calls a position quiet when three rules hold. This note calls them by what they test.

| Rule | The spec's words | Drops, of all positions searched |
| --- | --- | --- |
| Check | "not in check" | 17% |
| Capture | "no sub-move of the best turn captures or promotes" | 43% more |
| Closeness | "the search score within K/8 of the static eval": 50 units, at most 3.1 points of win chance on the net's scale | 4% more |

- **The first draft had another third rule.** It said "not in check, best turn not a capture, and quiescence within a small margin of the static eval" (`334becf`, 8 November). Those are nearly the tests that Kairos gives the positions of its own games.
- **The rewrite of 15 November (`7ab1b72`) put the search score where quiescence had been.** Neither the register's list of changes nor `G0-rulings.md` mentions it. The likely reason is that a record holds the search score and the static eval, and not quiescence's score. The two ask different things: quiescence asks whether a capture is waiting now, and the search score asks whether the search found out anything the net didn't know.
- **The first draft also had the owner's idea:** "Positions where deep search disagrees most with the static eval are sampled more often" [ND11]. The rewrite took it out on purpose (§9.5) and left NX27 to test it. With the closeness rule in force NX27 has nothing to work on: the largest gap left is 3.1 points and the mean is 0.12.

## How other engines handle it

| Engine | Where search and net disagree | In check, or a capture as the best move |
| --- | --- | --- |
| Lc0 | Never dropped. Its older data loader can draw such positions more often: the chance grows with the gap between the net's own value and the search's, and with how far the search moved from the net's choice of moves. At the last settings it published, a gap of Fractal's 3.1 points makes a position about six times as likely to be drawn as no gap. Code almost identical to this ran on all its training runs in October 2021 (pull request 169 of its trainer). It is off by default there now, and what its runs use today was not found | Never dropped |
| KataGo | Never dropped. In all eight of its shipped self-play settings half of a game's weight is shared out by how far the search moved from the net's choice of moves, a tenth by how far the net's value was from how the game went on, and four tenths evenly | No such test in Go |
| Stockfish | Never dropped: its data holds no static eval to compare with. In June 2021 it added such positions on purpose, and then made large errors count for more in the loss (below) | Both dropped |
| Kairos | Never dropped. One labelling run, on 30 December, did the reverse of Fractal's rule: it kept only the positions where a 4,000-node search moved the win chance by five points or more | From games: dropped in check, where a capture gains material, and where the turn played captures or gives check. 42% stayed. From inside its searches: dropped in check and, at first, where a capture gains material |

**A rule like the closeness rule has been tested twice, and lost twice.**

- Texel's author first left out every position where quiescence and the search's score were too far apart, to keep the noise down. Letting them back in gained him 39 Elo.
- Leaf, a one-author chess engine, kept positions within 60 centipawns. Beside a rule against captures, checks and promotions in the first two moves of the search's line, which comes close to Fractal's filter as it stands, that cost it about 29 Elo: +4.4 with both rules and +33.2 with the second alone, each with a standard error of 3.5, at a fixed depth of 8 and in one run. Its author took it out. With no other rule beside it, it had been better than no filter by 28 ± 11 against an outside opponent.
- Arasan has such a rule, off by default, and a paper of 2024 on a xiangqi engine uses one. Neither reports a test against leaving it out.

**Quiescence as the test has gained in shogi.** Yamaoka took out every position where quiescence makes a move. 65% stayed, and the net came out 87 rating points above one trained on everything. That is the filter proposed here with no margin, which would keep 64%. tanuki's author found that training on the leaf of quiescence was worth 130 ± 10 over training on the position itself, and that leaving out the positions whose best move captures won back only 12 of those 130.

**Using such positions more: what it gave.**

- *Stockfish, as starts of games.* It added two billion positions to 64 billion, from games started where the static eval and a depth-9 search differed by more than 100 units. The net passed both its tests, by about 1.2 and 1.3 Elo, worked out from its counts (`d53071ef`).
- *Stockfish, in the loss.* That success led one of its developers to raise the error to the power 2.6 in place of 2, so that large errors count for more: about +10 Elo at 20,000 nodes a move (nnue-pytorch, issue 130).
- *Kairos, as extra weight.* On 30 December it gave about 5% of the weight to the positions its net misjudged most: +1.4 ± 7.0 (`7ae8a6f4`). With three times the share: −3.6 ± 6.9 (`3a32f91e`). It took the net out again the same day (`26e7ca24`).
- *Kairos, mixed in.* On 31 December it mixed 900,000 misjudged positions with 6.3 million from new games, and on the positions it already knew it trained the net towards its own answers, so that it would not drift. That net gained 13.0 ± 7.1 and passed its test (`19224549`). Which part did it isn't known. The two nets after it took positions from level starts with one or two timelines instead: +8.1 ± 7.0 and +4.3 ± 6.8 (`89d8c339`, `790cbd0b`).
- *Lc0 and KataGo.* No strength figure was found. KataGo's author calls the half that goes by moves one of its larger gains, for reasons that belong to a net that proposes moves, and the form that goes by value "much more experimental and unproven". KataGo also starts some games from positions its net got wrong. Its author says that this mends rare blind spots and adds little strength.

**What carries over.** Lc0 and KataGo appear to have no quiescence search, so their nets have to judge a position in the middle of an exchange themselves. Fractal, Kairos and Stockfish have one, so some filter makes sense for them. It should test whether a capture is waiting, which quiescence answers for the net, and not whether the net was right.

## What it does here

The count: 800 self-play games with the bootstrap net at 300 nodes a turn, half from gen 1's four set-ups and half from t0database's start games. "How it was counted" has the details.

| A position passes when it is | Kept | Of the disagreement | A game | Games for ten million | Share with 1, 2, 3–4, 5–8, 9+ active timelines |
| --- | --- | --- | --- | --- | --- |
| searched at all | 100% | 100% | 27.7 | 0.36M | 36, 12, 15, 22, 15% |
| not in check | 83% | 75% | 23.1 | 0.43M | 43, 13, 14, 18, 12% |
| **quiet by today's filter** | **36%** (34 to 39) | **0.6%** | **10.0** | **1.00M** | **84, 9, 3, 2, 2%** |
| quiet by today's filter without the closeness rule | 40% | 9% | 11.1 | 0.90M | 80, 10, 4, 3, 3% |
| quiet by the first draft's filter, its margin read as K/8 | 39% | 7% | 10.9 | 0.92M | 81, 10, 4, 3, 3% |
| **not in check, with quiescence within K/8** | **70%** (69 to 71) | **46%** | **19.4** | **0.52M** | **48, 13, 12, 16, 12%** |

"Disagreement" is the distance between the search's win chance and the net's, added up over positions. The bootstrap net knows only material, and the search moves its win chance by 7.4 points on average. Where today's filter keeps a position, the average is 0.12 points. Where the proposed one does, it is 4.8.

Read the other way: today's filter keeps 85% of the positions with one timeline, 26% with two, and 7%, 3% and 5% in the three groups above. The proposed one keeps 94%, 73%, 55%, 51% and 53%.

**Why the capture rule bites so hard.** It was made for chess, where a turn is one move. In this self-play a turn makes 2.8 moves on average with three or four active timelines and 4.7 with more, and one capture on any board drops the position. There a turn of one move captures about one time in four, and turns as a whole nine times in ten. In 71% of the positions that the rule drops, quiescence finds nothing worth more than 50 units.

- *Longer searches don't cure it.* On 926 positions with three or more timelines, 7% pass the check and capture rules after 300 nodes and 8% after 3,000. Captures are searched first, and in 94% of these positions even 3,000 nodes finish no depth.
- *Better play would soften it.* In 464 human games a turn with three or four timelines makes 1.3 moves. The two rules keep 48% of those positions and 74% of those with one timeline.

**One open ruling would make it worse.** Ruling 3 (b) of `gen-1-data-2026-12-31.md` would label a position with the score of the last finished depth, or with the game's result alone where none was finished. At 300 nodes six positions in ten finish none. The closeness rule then has no score to read there. If it drops them, 97% of what passes has one timeline.

**Are the labels of the dropped positions worse?** Some were searched again with 3,000 nodes. Where that got a depth further than the 300 had, the question is how much of the gap between search and net it bears out.

| Dropped by | Positions | Of the gap, borne out | Nearer the short search, nearer the net |
| --- | --- | --- | --- |
| The capture rule, with a gain waiting | 48 | 86% (73 to 99) | 42, 6 |
| The capture rule, with nothing waiting and a gap over 50 units | 83 | 78% (62 to 91) | 53, 30 |
| The closeness rule alone | 150 | 46% (31 to 62) | 76, 74 |

So most of what the capture rule drops is something the net really doesn't know. At the positions that the closeness rule alone drops it is about half that and half noise.

## What is proposed

### The filter [ND6, provisional]

> **Quiet** means: not in check (R1's check status), and quiescence at the position scores it within K/8 of the static eval, so that no capture or promotion there wins more than that at once.

- **It asks what the search asks.** The search relies on a static eval where quiescence stands pat, and this is the test for that.
- **It reads the position and not the turn,** so it doesn't get stricter with every board that a turn moves on.
- **It works for positions from inside searches too** [NX31], where no turn was played. Kairos's best supported gain, +25.7 ± 10.6 for three nets together, came from such positions picked by this test.
- **It reads no search score,** so it holds whatever is decided about unfinished searches, and a position that finished no depth can still train on its game's result.
- **It needs a margin.** With a trained net an even trade moves the score by a few units. Asking for no change at all would keep 64% here.

It costs about 10 nodes a position, 73 at most, on top of a 300-node search.

### The record [ND1, committed]

One more number for each searched position: quiescence's score. The writer isn't built, so the field is free now. Later it could still be had from the stored games, but only by keeping the evaluator of the net that played them running inside the data loader.

### NX5 goes first, and G2 asks for it

Every other net screen trains on what the filter lets through, and the filter sets how many games gen 1 needs. So it is settled first, on gen 1's first tranche: 62,500 games, the quarter mark at which G2 trains anyway. That is about 1.2 million positions under the proposed filter. The loads, all from the same games:

1. the proposed filter;
2. the same with the capture rule as well, which is the first draft's filter and nearly Kairos's;
3. a position that isn't quiet replaced by the leaf of its quiescence line;
4. every position not in check.

The closeness rule isn't among them, since both outside tests of it lost. All are read on one held-out set, every position not in check, by number of timelines. The loss alone can't settle it: Kairos's net trained on every position predicted results better than its hand-made evaluation and then lost to it by 43 Elo. So the best two loads play a match.

### NX51, new: games that start where the last net was wrong

This is the owner's idea in the form that fits Fractal best. From gen 2 on, a tenth of a generation's games start from positions of the generation before where the search and the net were more than five points of win chance apart. A start is taken only if it is quiet by §9.4 and level by the search's score, as §9.2 asks of any start.

- **Why starts and not weight.** A game from such a position gives nearly thirty positions after it, each with a result that was really played out. Extra weight only repeats one label, noise included. The loss, the held-out set and the trainer stay as they are.
- **It needs nothing new in the record.** The search score, the static eval and each game's start source are in it [ND7].
- **It waits for gen 2.** The bootstrap net knows only material, so what it misjudges says little about what a trained net will.
- **What to expect of it:** little but cheap. It gave Stockfish about an Elo at its level, and KataGo's author says much the same of his form.
- **How it is tested.** Gen 2 is trained with and without those games, at the same number of positions, and the two nets play a match. It changes ND4 and runs at G4, beside NX31.

### NX27, extra weight on misjudged positions

It stays last. Its present form can run once the closeness rule is gone, and a match decides it. It gains a second form, Stockfish's power of 2.6 on the error, from gen 2 on. That one isn't for gen 1: where labels are mostly results it pulls every win chance towards even. At λ 0.2 the net would learn 72% where the truth is 80%, and at λ 0.7 it would learn 77% (worked out here, not measured).

### What this means for gen 1's size [ND2]

Its words can stand. By item 6 of `gen-1-data-2026-12-31.md` a game costs 1.7 to 1.8 s of one core at 300 nodes, once the changes that note counts on are in. Half a million games are then about 21 hours of the desktop, and a million about 40. Count again over the first thousand games, as that item asks.

## What speaks against it

- **A filter of some kind is needed.** Kairos's net trained on every position lost 43.0 ± 10.9 to its hand-made evaluation, and the net trained on the quiet 42% gained 32.5 ± 25.7 (`326d2c80`, `a8ead2bd`). The first also read a relation channel (§13.2). Its author's reason is that a search score holds tactics that a static evaluation can't confirm.
- **The capture rule has done well in chess.** Stockfish's trainer uses it, Kairos has it, and it was Leaf's best filter, there on the first two moves of the search's line. 44% of what the proposed filter keeps has a capture in its best turn. That is why load 2 is in NX5. In chess a turn is one move, though, and here the rule would leave three of the five output stacks nearly empty. It also weighs less in gen 1, whose labels are four fifths result, than it will at λ of 0.5 to 0.7.
- **Crowded positions may matter less than their number suggests.** Kairos left its older search sets out of the net of `89d8c339`, because 40% of them were crowded and mostly decided. It had learned them before. Fractal's net starts from nothing, and three of its five output stacks are for three timelines or more.
- **The closeness rule does take out some noise,** as the table above shows, at 4% of the positions. It does so by picking the positions where the net was right, and Texel's author gave the same reason for his before he measured it. A better score is the better cure: the last finished depth's, as ruling 3 (b) of `gen-1-data-2026-12-31.md` has it, or a longer search. In gen 1 the score is a fifth of the label.

## Limits of the count

- The net knows only material, and the searches are short. A trained net will capture less and search differently, so count again at G2.
- No game was played to test any of this. The shares are facts about gen 1's data. What they are worth in strength is NX5's question.
- 128 games were cut once they had gone round, and the positions of the loop are left out. Under the loop rule that the owner gave on 1 January (`search-changes-2026-12-31-rulings.md`, 3) they will go on after a random turn, which adds a few positions a game.
- The bootstrap's scores hardly predict results in these games: fitted to them, K_g [§9.3] comes out near 2,200, where K is 400 (near 500 with one timeline, 2,400 with more). So points of win chance here are on the net's own scale, and results can't tell which labels are better.

## How it was counted

The programs and raw results are in `build/quiet-filter-2027-01-01/`, git-ignored. A scratch program played NM16's self-play games again through the engine object: the 400 that start from Standard, Turn Zero, Half Reflected, Defended Pawn and t0database, under seed 20261205 and again under 20270101. Its search is that of `c0886b4` on `phase-1c-turn-order`, with new-timeline moves last. The first 400 games are the recorded ones move for move, 323 to their end and 77 up to where they were cut for going round.

For each position the program wrote the check status, the static eval, the score as the search ended and at each finished depth, whether the best turn captures or promotes, and quiescence's score from a call of the search's own quiescence with an open window. The longer searches were of every twelfth position, by its key, and of 476 more that a rule drops, from a run over 1,572 that was stopped when others needed the machine. Each began with an empty table. Ranges are from drawing whole games again. This isn't an entry of `docs/MEASUREMENTS.md`, because the counting program isn't in the tree. It should be taken again as one at G2.

## Corrections to the record

- **§9.5 and §13.2 say that Kairos's October tests were on "hard" positions,** and count the −9.7 ± 7.4 against extra weight. Its `1cf98ddc` says how those positions were picked: for several active timelines and many moves through time, then given deeper labels. They weren't picked for being misjudged. The direct tests are the two of 30 December and the net of 31 December, above.
- **`ideas-2026-12-31.md` calls NX27 "flat three times in Kairos".** That was right when it was written. The net of 31 December came a few hours later.
- **The same note doesn't carry one finding of its own judges:** that the closeness rule "removes the ones that could teach most". This note comes to the same on its own count.

## What was read

Three helper passes read the engines' data code and reported in prose, with files and lines and no code. The session then checked at the source what this note rests on: the commit messages, Leaf's and Texel's accounts, the two shogi blogs, KataGo's settings files, and Lc0's pull request. What it could only take from the helpers is Lc0's exact rule, how KataGo picks its starts, Kairos's tools, Arasan's rule and the xiangqi paper.

| Project | What was opened | At |
| --- | --- | --- |
| Kairos | The exporter of game positions, the tools that take positions from searches, its trainers, the settings of its labelling runs; the messages of some forty commits | main `790cbd0b` and `12f3ca03`, relabel `a2a7f92e` and `0303fa06`, sprt `f6940a53`, and `3e60f40e`; the exporter's changes in `bba99604`, `30d9f3db`, `1cf98ddc`, `326d2c80`, `d2a8490d`, `cf055d3d`, `faae6751`, `103fb5c3`, `428235d7` and `30273072` |
| Lc0 and its trainer | Both data loaders, the rescorer, how self-play records; pull requests 160, 164 and 169 and issue 1308 by their text; a contributor's wiki | `c03df599`, `f699257c` |
| KataGo | How self-play weights its rows, its settings files, its starts, its methods document | `864d4448` |
| Stockfish's trainer, and its data tools of 2020 to 2023 | What a position passes at load; every option of the generator and the filter | `17d9a8f6`; `9a4c7cf4`, `00797a3d`, `7d666851`; vondele's `3ce43ab0` |
| bullet and viriformat, Viridithas | Their filters | `5d701776`, `d0b59326`, `495d5d65` |
| YaneuraOu, tanuki, and two forks of Stockfish's trainer for shogi | The learner's filters and its use of quiescence's leaf | `eb2856f9`, `98d13f5c`, `e1894867`, `ef5d7453` |
| Arasan, Leaf, Seer, Fairy-Stockfish's data tools | Their filters; Leaf's two records of its experiments | `3b2bb50d`, `2160b0af`, `d9ec8772`, `1cda4864` |

- **Pins.** `tools/copy_check.toml` gains thirteen: each project at the newest commit read, and three older ones that hold code the newest doesn't, two of Stockfish's and one of YaneuraOu's. Lc0's two commits and `17d9a8f6` are pinned on `phase-1c-turn-order` already, the others named here on `main`. Older commits of the same projects were opened to date a rule: twelve more of Arasan's, six of Stockfish's tools, five of Fairy-Stockfish's, two of tanuki's and one each of viriformat's, Seer's and nnue-pytorch's. They aren't pinned, as in the passes before this one.
- **Kairos is the harness's to check.** The list of opened commits in `oracles/gate.toml` names the six whose files were opened: `12f3ca03` and `0303fa06` stood there from the pass of 31 December, and `790cbd0b`, `a2a7f92e`, `f6940a53` and `3e60f40e` are added. By that list's rule the ten commits behind them, whose changes to the exporter were looked at, are named here only. So are the job settings of nine test commits on `sprt`, which hold no code: `ee1a93b0`, `8fcd7e7e`, `b2903e4c`, `9cd40310`, `e3edc17d`, `feaff336`, `8bab0332`, `74971020` and `6f75f732`.
- **Some twenty more engines were searched by keyword** for such a rule and none was found: Ethereal, Berserk, Minic, RubiChess, Caissa, Halogen, Velvet, Stormphrax, PlentyChess and Integral among them. Their separate trainers were not all searched.

## Rulings needed

1. **The filter** [ND6]. (a) As proposed. (b) The first draft's, which adds the capture rule and is nearly what Kairos uses on games. (c) Today's without the closeness rule. (d) No change. **Recommended:** (a), until NX5 has been run.
2. **Quiescence's score in the record** [ND1, committed]. **Recommended:** yes, before the writer is built.
3. **NX5 before every other net screen,** with the four loads, one held-out set and a match, and asked for by G2. It changes §15.1's order and ruling 8 of `ideas-2026-12-31.md` (open), whose order would follow it. **Recommended:** yes.
4. **NX51,** games that start where the last net was wrong, from gen 2. **Recommended:** yes. An arm costs nothing until it runs.
5. **NX27:** last, with its second form, and decided by a match. **Recommended:** yes.
6. **The corrections to §9.5 and §13.2.** **Recommended:** yes.

## Rows to merge

If the rulings are yes, these are the changes. They can go into the one spec revision that the rulings of 1 January already ask for. The order of screens in §15.1 begins with NX5.

| Where | Now | Then |
| --- | --- | --- |
| §9.1, a searched position's fields | "the best turn, the static eval, and flags" | "the best turn, the static eval, quiescence's score, and flags" |
| §9.2, what every generation reports | "positions per stack and per variant" | "positions per stack and per variant, before and after the quiet filter" |
| §9.2, a new source of starts | — | "From gen 2, arm NX51: positions that the last net misjudged." |
| §9.4, **Quiet** | "not in check (R1's check status), no sub-move of the best turn captures or promotes, and the search score within K/8 of the static eval. All three are read from the record's flags and numbers" | "not in check (R1's check status), and quiescence at the position scores it within K/8 of the static eval, so that no capture or promotion there wins more than that at once. Both are read from the record's flags and numbers" |
| §9.5, **Why rescoring is only provisional** | "Kairos's deep relabelling of hard positions" | "Kairos's deep relabelling of positions with many timelines" |
| §9.5, **Why uniform weights** | "Kairos's heavier weighting of hard positions did not gain either (the −9.7 above)." | "Kairos's extra weight on the positions its net misjudged most did not gain either: +1.4 ± 7.0, and −3.6 ± 6.9 at three times the share. A later net that mixed such positions in and was held to its own answers on the old ones gained 13.0 ± 7.1, with other changes (NX27)." |
| §13.2, "Deep relabelling of hard positions" | "Rescoring stays provisional [ND9]; uniform weights [ND11]" | The row's name becomes "Deep relabelling of positions with many timelines", and it bears on ND9 alone. A new row: "Extra weight on the positions its net misjudged most, then at three times the share; the same positions mixed in, with other changes", "+1.4 ± 7.0, −3.6 ± 6.9; +13.0 ± 7.1", "Uniform weights [ND11]; NX27" |
| §15.1, NX5 | "All positions instead of quiet ones; or a non-quiet position replaced by the leaf of its quiescence line" | "Four loads of the same games: quiet as §9.4 has it; with no capture or promotion in the best turn as well; a non-quiet position replaced by the leaf of its quiescence line; every position not in check". Kind: "Screen, then a match". Why, added: "It sets how many games gen 1 needs, so it runs first, on the first tranche" |
| §15.1, NX27 | "Sample weights by search surprise: at most half the weight, capped, each game keeping its total" | Added: "Second form, from gen 2: the error raised to the power 2.6 in place of 2, as Stockfish does". Kind: "Screen, then a match" |
| §15.1, a new row | — | "NX51", "From gen 2, a tenth of a generation's games start from positions of the one before where search and net were more than five points of win chance apart, quiet by §9.4 and level by the search's score", "ND4", "Screen at G4, then a match", "Stockfish added such games in June 2021 and its net passed both tests. The label is a result that was played out, where extra weight repeats one that may be noise" |
| Register | ND1's "a score, flags and result per searched position"; ND6's "Quiet positions only, filtered at load"; 34 arms on `main` | ND1's "a score, quiescence's score, flags and result per searched position"; ND6's "Quiet positions only, by a test of the position and not of the turn, filtered at load"; a row for NX51 and one arm more. These changes, and the slip of 15 November, go in its list of what changed |

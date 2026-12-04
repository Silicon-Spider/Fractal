# The eighth spec revision, 3 December 2026, after t0database's labels, the copy check and item 1

Three G1a changes of 2 December 2026 made statements of the spec and the register untrue, or left them saying that work was still to come: t0database's games are now labelled by the set-up they replay under (`docs/gates/G1a-t0database-labels.md`), the copy check of NR8 is in place (`docs/gates/G1a-copy-check.md`), and item 1 is done (`docs/gates/G1a-item-1.md`). This file records the revision that brings them up to date.

**Who made it.** A delegated agent, not the owner. On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question or consult it if you should edit the spec doc and if it says yes get that agent to do the edit." The agent was sent the open questions of the labels change and the copy check, and asked whether the spec should be revised. It judged that it should: §13.4 still described the relabelling as to come, with a wrong count; §9 gave figures the relabelling moves; §0 called every t0database game Turn Zero; and the register still had the copy check to come. It drafted the edit on 2 December. Item 1 landed before the draft was committed, so on 3 December the same agent was asked to bring it up to date, and judged that the statements of fact item 1's landing makes untrue belong in it too, while §3.3 item 1's own wording waits for the owner (below). Its answers to the questions of the labels change and the copy check are listed in each report. The owner can reverse any of it.

**No decision changed:** 109 decisions, 68 of them committed. ND4's row, in the register and in §9's table, was reworded where the relabelling made a description in it untrue, keeping what it gives; the reason is below.

**Its number.** It follows the seventh in §0's list and the register's header, which do not count the licence change of 1 December (`docs/gates/G1a-spec-revision-7.md`, "Its number").

**G1a has not passed.** The fix owed for the harness's running time remains, with the rulings of the corpus change, item 1, the labels and the copy check, and pull request #2 stays open.

## What changed in the spec

| Section | Now says |
| --- | --- |
| §0, the revisions | The eighth revision, on 3 December 2026, after the reports on t0database's labels, on the copy check and on item 1; where the three reports and this file are, and that a delegated agent made it. It said the spec was revised once on 2 December |
| §0, gen-1 variants | Turn Zero is the set-up of nearly every t0database game, and replay finds 18 of the 761 played on others. It said Turn Zero was every t0database game |
| §3.3 item 6 | A sentence after the target: item 1 is done, with construction at 2.15 and the eight-turn node at 40.82 (MEASUREMENTS entry 9). It said only what the target would be when item 1 was done |
| §3.5, the copy check | The NR8 bullet keeps its words and adds what is in place: `tools/copy_check.py` and `tools/copy_check.toml`, in CI as a job of its own; `oracles/` left out, as the boundary requires, while the harness's own check skips the harness's files, so the harness's code is held by neither; the heads the ideas pass of 27 November read are pinned; the commits the pass of 1 December opened on ftxi's and Kairos's branches are held by neither check, an open item |
| §4, the multiverse | Copying a position costs one count update per timeline, and its timeline table is held inside the position for up to four timelines and takes one block beyond four. It said a copy costs one allocation and one count update per timeline, which item 1's step 1 made untrue |
| §9, ND4's row | Starts from "t0database's start games played on Turn Zero". It said "t0database's start games, which are all Turn Zero" |
| §9.2, t0database starts | 464 usable start games played on Turn Zero; the 15,387 distinct positions were counted on the 465 of before, game 115 among them, and not again; the start side's 11 usable games on other set-ups (9 Defended Pawn, 1 Standard, 1 Two Timelines) supply none unless G2 rules otherwise. It said 465 usable games, all Turn Zero |
| §9.2, timeline mix | "the 692 games usable as the source labels them". It said "the 692 usable games" |
| §9.4 | 234 usable held-out games, 227 before 7 were relabelled. It said 227 |
| §9.5 | Recorded by the source as Turn Zero, of which replay finds 18 played on other set-ups; 692 replay to the end as the source labels them (691 under the check ruling), with 27,097 turns, and 709 as relabelled, under the check ruling too. It said all were recorded as Turn Zero, and 692 |
| §13.4 | The relabelling as done: the 46 records that stop early in full replay (the ruling's 69 counted the 24 duplicates); 18 relabelled, 15 Defended Pawn, 2 Two Timelines and game 115 Standard; the table, the tool that records and checks it, and the converter's `--as-source`; 28 keep the server's label, the 2 custom games among them; ftxi's list against replay; 692 and 709. It said the converter labels every game Turn Zero and that the 69 records were to be replayed before G2 |
| §14.2, step 3 | Item 1 is done, with its report and the eight-turn node at 40.82 against 51; next, the fix to the harness's running time. It said next were that fix, then item 1 |
| §14.2, part b | The copy check, required before part b's first commit, is in place since 2 December 2026. It said it was to be in place |
| §14.3 | Two bullets: the reports on the labels and the copy check, their questions sent to a delegated agent, one ruling kept open for the owner, and this revision; and item 1's report, its nine rulings, and §3.3 item 1 left as ruled until the owner rules |

Looked at and not changed:

- **§3.3 item 1, for the owner.** Item 1's report proposes new wording for it (the bound as built, the 64-handle ceiling, per-thread roots waiting for the search) and asks for rulings on each (its rulings 1, 3, 7 and 8). Writing any of it here would record rulings nobody has given, so the item keeps the wording ruled on 29 November, including "First each search thread builds its own root" and the figures of the estimate. For the same reason §4's storage line ("per-thread roots and pools as §3.3 item 1 sets out") and the register's NB2 ("Per-thread roots, then pooled storage") are not touched: whether roots wait for the search is item 1's ruling 7. Nor is the register's open item on the turn generator's pool widened to name the handle pools: that is its ruling 2.
- **§3.3 item 6's other figures** (MEASUREMENTS entries 3 and 5) and item 1's (entry 9) were taken on the records as the source labels them, as were entries 1 to 9. CI's ceilings now hold the target on the relabelled records. Entry 10 gives both sets at the same engine: before item 1, 3.15 and 87.88 as the source labels them against 3.15 and 87.90 relabelled; after it, 2.15 and 40.82 against 2.15 and 40.81 (and 86.71 against 86.53 at 50 to 99 boards). On the relabelled records CI holds construction at 2.15 against a ceiling of 4, and the eight-turn node at 40.81 against 45. The spec states no ceiling, so none is added.
- **§5.2's table** of the generator's times is G1a's first part's, and says so.
- **§3.5, the corpus.** Its counts are of the harness's records, ftxi's files, which keep ftxi's labels; game 115 is `ftxi/171` there, refused alike by every implementation that holds submissions to the rules.
- **§3.6.** `fractal-legality --verify` still covers every t0database turn start CI converts, now 23,308 of them.
- **§14.1 item 8.** 507 start games and 254 held out: no game changed side.

## What changed in the register

- **The header** names the eighth revision, made by a delegated agent on 3 December.
- **ND4** reads "t0database's start games played on Turn Zero", where it read "t0database's start games, which are Turn Zero".
- **Open items:**
  - Phase 1, part a: item 1 done, with its figure against the target and its rulings open, among them §3.3 item 1's wording; next the fix to the harness's running time. It said next were that fix, then item 1.
  - The copy check of NR8: in place; still open, the commits the pass of 1 December opened on ftxi's and Kairos's branches.
  - t0database's labels: done, with the count corrected to 46; open for G2, whether the start games on other set-ups supply starts.
  - The owner's living docs need all eight revisions.

## ND4's rewording

ND4's row, in the register and in §9's table, described t0database's start games as all Turn Zero. 11 usable start games are now labelled with other set-ups. §9.2 already said that Standard, Defended Pawn and Half Reflected starts come from the generator alone, so the rows now say what ND4 gives today: starts from the start games played on Turn Zero. Whether the other 11 should supply starts too is for G2, where ND4 is ruled anyway; the labels report leaves it there. If the owner reads ND4 as meaning every start game, the rows go back to their old words and those 11 games' starts are his to rule on.

## Where each number comes from

| Number | Source |
| --- | --- |
| 18 relabelled (15, 2 and 1); 715 to the end as Turn Zero; 28 under no set-up | `tools/t0db_labels.py`'s full replay of the 761 games, in the labels report |
| 46 in full replay, 45 in parse mode; 24 duplicates | The labels report's correction; `docs/gates/G0.md` (692 usable, 24 duplicates, 45 that do not replay) |
| 464 Turn Zero start games; 9, 1 and 1 on other set-ups | `data/splits/t0database-nd8.tsv` as recorded again: 475 usable start games, less games 57, 124 to 127, 297, 313, 368 and 380 (Defended Pawn), 346 (Two Timelines) and 115 (Standard) |
| 234 usable held-out games; 709 in all | The same file: 227 and 7 (games 128, 129, 295, 296, 323, 324 and 344); 692 and 17 |
| 709 under the check ruling too | Derived. Full replay is stricter than parse mode, so the records it stops on include the 28 the split marks refused; it stops on 28 as relabelled, so they are those 28, none of them a duplicate. 761 less 24 less 28 is 709 |
| 2.15 and 40.82 after item 1 | MEASUREMENTS entry 9 and item 1's report, on the records as the source labels them |
| 3.15 and 87.88 against 3.15 and 87.90; 2.15 and 40.82 against 2.15 and 40.81; 86.71 against 86.53; the ceilings 4 and 45 | MEASUREMENTS entry 10 |

## What is now unmeasured

- **15,387 distinct positions** (§9.2): counted on the start side's 465 usable games as the source labelled them, game 115 among them as Turn Zero. Not counted on the 464 Turn Zero start games of now.
- **31% on one timeline, 1% at nine** (§9.2): of the 692 games usable as the source labels them. Not measured on the 709.
- **27,097 turns** (§9.5, §13.4): of the 692. Not counted on the 709.

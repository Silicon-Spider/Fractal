# G1a: t0database's games labelled by the set-up they replay under

Ruling 3 of 29 November 2026 (`docs/gates/G1a-rulings-corpus-and-item-1.md`) asked, before G2: each of Fractal's t0database records that stops early is replayed under the other set-ups and labelled by the one it replays under, so that the labels are Fractal's own and ftxi's list is only the cross-check; the 2 custom-position games stay out. This report gives what replay found, what changed, and what moved downstream.

**Result.** 18 of the 761 games were not played on Standard - Turn Zero: 15 on Standard - Defended Pawn, 2 on Standard - Two Timelines and 1 on Standard. The first 17 are the games ftxi lists. The last, game 115, is not on ftxi's list. The converter now labels all 18 from a table recorded by the engine's own replay, and CI holds the table to that replay.

**Who decided what.** On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question or consult it if you should edit the spec doc and if it says yes get that agent to do the edit." The questions this change raised went to a delegated agent under that instruction, which also made the eighth revision of the spec and the register. Its decisions are marked **(delegate)** below and listed again at the end, so that the owner can reverse any of them.

## A correction first: 46 records stop early, not 69

`G1a-corpus.md` said the mislabelled games "are among the 69 of Fractal's 761 records that do not replay to the end", and the ruling took the number over. It was wrong. 69 is 761 less the 692 usable games of G0's table, and that table's other two columns are 24 duplicates and 45 records that do not replay (`docs/gates/G0.md`). The records that stop early are:

| How the record is replayed | Stop early |
| --- | ---: |
| Parse mode: moves held to pseudo-legality, submissions not held to royal safety | 45 |
| In full: every submission held to the rules | 46 |

The one more in full is game 115. The procedure ruled does not depend on the number, and was applied to all 46. The number is corrected in spec §13.4 and the register's open item by the eighth revision, and struck through in `G1a-corpus.md` as that report's other corrections were; the ruling's record keeps its words **(delegate)**.

## How a game is labelled

- Every game is replayed in full by the engine's gate adapter (`t5d-gate`), as the source's own server labels it: Standard - Turn Zero.
- A game that does not replay to the end is replayed under every other set-up the engine has on 8x8 boards: Standard, Standard - Two Timelines, Standard - Half Reflected, Standard - Defended Pawn and Standard - Reversed Royalty.
- It is labelled by the one set-up it replays to the end under. Replaying to the end under two would stop the tool for a ruling; none does.
- A game that replays to the end under none keeps the server's label.

No move is read or judged outside the engine, and nothing is taken from ftxi: its list was compared afterwards.

## What replay found

| | Games |
| --- | ---: |
| Replay to the end as Standard - Turn Zero | 715 |
| Replay to the end under another set-up, and so relabelled | 18 |
| Replay to the end under no set-up | 28 |

- **The 18:**
  - **Standard - Defended Pawn, 15:** games 57, 124 to 129, 295 to 297, 313, 323, 324, 368 and 380.
  - **Standard - Two Timelines, 2:** games 344 and 346.
  - **Standard, 1:** game 115.
- **Against ftxi's list.** ftxi's README names the same 15 and the same 2, and the 2 custom games. It does not name game 115.
- **Game 115.** As Turn Zero, the engine refuses White's ninth action: it leaves White's king on the turn-zero board capturable by Black's bishop from (0T5) e6, a capture that travels back to (0T0) e1. ftxi, cwmtt and Chess in 5D refuse the same action in ftxi's file of the game (`ftxi/171` in the corpus). Without a turn-zero board there is no such capture, and under Standard the game replays to its end, 18 actions. The client would not have let White submit that action on Turn Zero, so the game was played on a board without turn zero. It keeps the label replay gives it, as the procedure ruled, with ftxi's list as the cross-check and not the judge **(delegate)**.
- **The 28 that keep the server's label:**

| Why the record stops | Games |
| --- | ---: |
| Its last action is unfinished: the present has not moved on | 13 |
| A move the reader cannot read (`ccxd5`, `ggxf5`: a file written twice; one bare `c`) | 11 |
| A move on a board that is not playable (games 35 and 193: transcription faults) | 2 |
| A custom set-up the engine does not have (games 148 and 149) | 2 |

  The 2 custom games stay out, as ruled.

## What changed

- **`data/t0database/variants.tsv`** (new, Fractal's own): the 18 games and their boards. It is recorded by `python tools/t0db_labels.py --exe build/engine/t5d-gate --write`, never by hand.
- **`tools/t0db_labels.py`** (new, Fractal's own): the replay above. Without `--write` it fails if the table is not what replay gives, or if a game the table labels does not replay to the end as the converter now writes it.
- **`data/t0database/to_5dpgn.py`** (copied, changed): a game the table lists gets the table's `Board` in place of the server's. `--as-source` leaves the table out.
- **`data/t0database/README.md`** (copied, changed): says so.
- **`data/splits/t0database-nd8.tsv`**: recorded again by its own command (below).
- **CI:** both jobs run the labels check after the legality step.
- **`docs/MEASUREMENTS.md`:** entry 10, on the two sets of records (below).
- **The spec and the register:** the eighth revision (below); and `G1a-corpus.md`'s count of 69, struck through and corrected.

## Tests

The labels check is the test: it replays all 761 games and takes about 15 seconds. Six faults were planted, one at a time, and each made it fail:

| Fault | What the check said |
| --- | --- |
| A label changed by hand (115 to Half Reflected) | "game 115: recorded Standard - Half Reflected, replay gives Standard" |
| A row removed by hand (344) | "game 344: recorded no label, replay gives Standard - Two Timelines" |
| A row added by hand for a Turn Zero game | "game 1: recorded Standard, replay gives no label" |
| The table's header edited | "the table's text differs from what --write would record" |
| The converter leaves the table out | "the converter does not label exactly the games of the table" |
| The converter writes the server's board for a listed game | "game 368, as the converter writes it: rejected after 4 actions" |

## What moved downstream

- **The records.** `to_5dpgn.py OUT --as-source` writes the 761 records byte for byte as the converter wrote them before. The default output differs in the 18 files' `Board` header and nowhere else.
- **Legality by second routes** (`fractal-legality --verify`): 0 differences on both sets.

| Turn starts | Under 50 boards | 50 to 99 | 100 to 199 | All |
| --- | ---: | ---: | ---: | ---: |
| As the source labels the games | 19,410 | 3,162 | 189 | 22,761 |
| As relabelled | 19,927 | 3,192 | 189 | 23,308 |

- **The allocation ceilings** CI holds on those positions: at the engine after item 1, construction is 2.15 allocations and the eight-turn node 40.81 on the relabelled records, against 2.15 and 40.82 on the records as the source labels them and ceilings of 4 and 45. Before item 1 the pair was 3.15 and 87.90 against 3.15 and 87.88 (`docs/MEASUREMENTS.md` entry 10).
- **The split by game** (ND8, `data/splits/t0database-nd8.tsv`), recorded again by `tools/split_t0db.py` from `fractal-relhist`'s replay of the relabelled records, and accepted as part of this change **(delegate)**:
  - No game changes side and no cluster changes.
  - 17 rows change in one column: the Defended Pawn and Two Timelines games go from "refused" to "usable".
  - Usable games: 465 to 475 among the start games, 227 to 234 among those held out, 692 to 709 in all.
  - Game 115 was usable already, in parse mode. It no longer starts from the turn-zero position.
- **Not recorded again:**
  - `docs/MEASUREMENTS.md` entries 1 to 9, which were taken on the records as the source labels them. `--as-source` writes those records. Entry 10 records the change of records **(delegate)**: the turn starts above on both sets, the allocation counts of the engine before item 1 on both (3.15 and 87.88 as the source labels the games, 3.15 and 87.90 as relabelled), and that every entry from it on names the records it was taken on. No time was taken on the relabelled records.
  - Phase 0's figures (`tools/phase0_figures.py`, `docs/gates/G0.md`).

## What the spec says that is no longer so

They were brought up to date in the eighth revision of the spec and the register, made with the copy check's report and recorded in `docs/gates/G1a-spec-revision-8.md` **(delegate)**. No decision changed.

| Where | Said | Now says |
| --- | --- | --- |
| Spec §0, gen-1 variants | Turn Zero is "every t0database game" | The set-up of nearly every t0database game; replay finds 18 of the 761 played on others |
| Spec §13.4 | The converter labels every game Turn Zero; "each of the 69 records that stop early" is to be replayed before G2 | The relabelling as done: 46 records, 18 relabelled, the table, its tool and `--as-source`; 28 keep the server's label; ftxi's list against replay; 692 as the source labels the games, 709 as relabelled |
| Spec §9, ND4's row, and the register's ND4 | t0database's start games, "which are all Turn Zero" | Its start games played on Turn Zero: what ND4 gives today, since §9.2 has the other gen-1 variants' starts from the generator alone |
| Spec §9.2 | 465 usable start games, all Turn Zero; "the 692 usable games" | 464 played on Turn Zero; the 11 on other set-ups supply none unless G2 rules otherwise; "the 692 games usable as the source labels them" |
| Spec §9.4 | 227 usable held-out games | 234, and 227 before |
| Spec §9.5 | All recorded as Turn Zero; 692 replay to the end | Recorded so by the source, 18 played on others; 692 as the source labels them, 709 as relabelled |
| Register, open items | The labels to be fixed before G2, with 69 | Done, with 46; open for G2, whether the start games on other set-ups supply starts |

Three figures the relabelling moves have not been counted again, and are left as they were with the records they describe named: the 15,387 distinct start positions, the shares of games ending on one timeline and reaching nine, and the 27,097 turns. The revision's record lists them.

## Checks

Run on the tree that holds this change, the copy check and the eighth revision together, on top of item 1 (`86d1fd6`).

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | The two bench tools rebuilt, warnings as errors; nothing else changed |
| The copied suite | "total 366 0 3 (369 selected, 19.3 s)"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "total 54 0 0"; "inventory: 6 suites as recorded (fractal-tests.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 178 unchanged, 43 changed as recorded, 8 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `python -m unittest discover -s tools/tests` | "Ran 20 tests", "OK" |
| `tools/copy_check.py` | "147 files of this repository against" 18 sources; "0 match(es) to settle, 3 waived; 0 run(s) of tokens shared by two or more engines and 27 inside copied text left as it was, not reported" |
| `tools/t0db_labels.py --exe build/engine/t5d-gate` | "761 games replayed in full; 715 replay to the end as Standard - Turn Zero; 18 replay to the end under another set-up; 28 under none"; "variants.tsv: as recorded (18 games), and each replays to the end as the converter writes it" |
| `harness.py verify` | All eight sections "ok", the boundary among them; the 55 notes on the release tier, as before |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify`, on the relabelled records and on the records as the source labels them | "23308 positions ... 0 difference(s)" and "22761 positions ... 0 difference(s)" |
| `fractal-legality --ceilings` | Relabelled: "build 2.15 ... ceiling 4.00: ok", "K turns 40.81 ... ceiling 45.00: ok". As the source labels them: 2.15 and 40.82 |
| `fractal-bench --quick --sections mate --no-pin` | Ran to the end, as CI runs it |
| `harness.py gate --tier nightly` | "oracle layer [nightly]: ok"; "engine differential: PASSED"; "0 declined"; 1,640 s. It gates Defended Pawn, Half Reflected, Reversed Royalty and Two Timelines, as after the corpus change, and not Turn Zero, for the same reason |

- **Not run again:** the harness's selftest. Nothing under `oracles/` changed, and CI runs it on the push.
- **After the last edits to the documents,** `check_provenance`, `check_docs`, the copy check, the labels check, `verify` and the commit tier were run once more on the finished tree, with the same results.

## Decisions a delegate made

Each was made under the owner's standing instruction of 2 December, quoted above, and each can be reversed.

1. **Game 115 labelled Standard,** as replay gives it. The ruled procedure gives that label; as Turn Zero the engine and three oracles refuse its ninth action, and under Standard it replays to its end. The ruling made ftxi's list the cross-check, not the judge.
2. **The split's `usable` column recorded again** for 17 games, by its own command, as part of this change. It follows from the relabelling, and no game changed side or cluster, so the held-out third is the same games.
3. **The relabelled records are the default,** and `--as-source` writes the records of entries 1 to 9; a figure compared with those entries is taken on the records they used, and entry 10 bridges the two sets. Ruling 3 asked for labels that are Fractal's own, and a comparison with an old figure needs the old records, which `--as-source` gives.
4. **Starts from the 18 left to G2,** and until then ND4 gives none from them. ND4 is ruled at G2, nothing trains before then, and the opening generator's results bear on it.
5. **The count corrected to 46** in spec §13.4 and the register, and struck through in `G1a-corpus.md`; the ruling's record keeps the owner's words. A ruling is his text; the spec, the register and the report are where the number is used.
6. **The eighth revision** of the spec and the register, made with the copy check's report (`docs/gates/G1a-spec-revision-8.md`). §13.4 still described the relabelling as to come, with the wrong count, and §0 and §9 said every t0database game was Turn Zero.

## Rulings needed

Every ruling below was decided by a delegate, for the owner to confirm or reverse; none was held for him, and none blocks the next change.

1. **Game 115 as Standard.** **Decided (delegate):** accepted as replay gives it. To reverse it, the labels tool needs an exception for the game, which then stops at its ninth action for every reader that holds submissions to the rules.
2. **Whether the 18 supply starts at G2.** ND4 has t0database give Turn Zero starts only, with the other gen-1 variants' starts from the opening generator alone. There are now 9 usable Defended Pawn games, 1 Two Timelines game and 1 Standard game on the start side of the split, and 6 and 1 and none held out.
   - **Decided (delegate):** left to G2, as recommended; until then they supply none, and ND4's rows say "start games played on Turn Zero". The owner rules at G2, with the opening generator's results.
3. **The split's "usable" column recorded again** for 17 games. No side changed, so the held-out third is the same games. **Decided (delegate):** accepted as part of this change.
4. **Which records later measurements are taken on.** **Decided (delegate):** the default stays the relabelled records, as the change has it: they carry the labels ruling 3 asked for, CI's cross-check and ceilings then cover the Defended Pawn and Two Timelines positions too, and `--verify` agrees on both sets. `--as-source` writes the records of entries 1 to 9. A figure compared with those entries, or with item 1's baseline, is taken on `--as-source` records, or beside its baseline engine on the same records. Item 1's measurements, begun before this change, stay on the source's labels. `docs/MEASUREMENTS.md` gets a numbered entry, 10, not a note: it is a measurement, the turn starts on both sets and the allocation counts on both at one engine, and every entry from it on names its records.
5. **The count of 46.** **Decided (delegate):** corrected in spec §13.4 and the register's open item by the eighth revision, and struck through in `G1a-corpus.md`; the ruling's record keeps its words.
6. **The eighth revision** of the spec and the register, made by a delegated agent (`docs/gates/G1a-spec-revision-8.md`). **Recommended:** confirm, or say what to change.

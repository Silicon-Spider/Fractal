# Rulings on the quiet filter, 1 January 2027, and the twelfth spec revision

[quiet-filter-2027-01-01.md](quiet-filter-2027-01-01.md) counted what the quiet filter drops, read how other engines treat the positions their nets get wrong, and ended with six rulings. The owner gave all six the same day, each as recommended, and asked for them to go into the spec. A committed decision changes only on a written proposal in a gate report: the note is the proposal, and this file is the record.

**Who made the revision.** The session that wrote the note, at the owner's request. No delegated agent was asked. The owner can reverse any of it.

**Its number.** It follows the eleventh in §0's list and the register's header. The eleventh is on `phase-1c-search` and not on `main`, so this one is on a branch cut from `phase-1c-search` at `f688099`. The owner's rulings of the same day on the search and on self-play ([search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md)) ask for a revision of their own, still owed. Whichever of the two is merged second has some lines to settle by hand: §0's list, the register's header and its list of changes, and §9.1 with the register's ND1, where the other adds a mark for a turn drawn at random.

## The question and the owner's words

The session reported what the note says and asked: "How much of this should go into the spec?" It offered "All six changes", described as everything it had reported, plus a new record field and two corrections about Kairos; "Only the filter", described as the filter and that field; or the note committed as it was. The report linked the note and gave its recommendations in short. It did not mention NX27's second form, which only the note has, nor the lines of the build plan that change below. The session pointed both out afterwards. The answer:

> All six changes

## The rulings

| # | Question | Ruling | Where |
| --- | --- | --- | --- |
| 1 | The filter [ND6] | **(a),** until NX5 has been run: not in check, and quiescence within K/8 of the static eval | Spec §9, §9.4; ND6 |
| 2 | Quiescence's score in the record [ND1, committed] | **Yes,** before the record's writer is built | Spec §9.1; ND1 |
| 3 | NX5 before every other net screen, with four loads, one held-out set and a match, and asked for by G2 | **Yes** | Spec §14, §15.1; NX5 |
| 4 | NX51, games that start where the last net was wrong, from gen 2 | **Yes** | Spec §9.2, §15.1; NX51 |
| 5 | NX27 last, with its second form, and decided by a match | **Yes** | Spec §15.1; NX27 |
| 6 | The corrections to §9.5 and §13.2 on Kairos's tests | **Yes** | Spec §9.5, §13.2 |

## What changed in the spec

| Section | Now says |
| --- | --- |
| §0 | The twelfth revision, and where the note and these rulings are |
| §9, the filter's row | That the filter tests the position and not the turn |
| §9.1 | Quiescence's score among a searched position's fields |
| §9.2 | NX51 as a source of starts from gen 2. Every generation reports its positions per stack and per variant before and after the filter |
| §9.4 | The new test. A paragraph on why it reads the position and not the turn |
| §9.5 | Kairos's relabelled positions were picked for having many timelines. Its tests of extra weight on misjudged positions are the two of 30 December, and its net of 31 December is named beside them |
| §13.2 | The same two corrections, as a renamed row and a new one |
| §14, G2 | NX5 and the four screens after it, in place of the first four |
| §14.3 | The note, these rulings and this revision |
| §15.1 | NX5 first and NX27 last in the order, with the reason for NX5's place. The rows of NX5 and NX27 as the note words them, and NX51's |

## What changed in the register

- **The header** counts 35 arms and names this revision. The decision count is unchanged: 109, of them 68 committed.
- **ND1** gains quiescence's score. **ND6** says what the filter tests.
- **Arms.** NX5 and NX27 reworded, NX51 added, and NX51 named among those screened at G4.
- **Open items.** The owner's living docs need all twelve revisions.
- **The list of changes** gains three rows dated 1 January 2027. The first also records what the revision of 15 November 2026 did not: that it had put the search score where the first draft had quiescence.

## What had to change with them

These go past the rows that the note listed, and each keeps a passage true that a ruling had changed.

- **NX27 names ND5 beside ND11.** Its second form changes the loss, which is ND5's. The note gave ND11 alone.
- **NX27 stands after NX30.** It was last but one, and ruling 5 says last.
- **NX5's row says how its loads are read,** on one held-out set and then by a match, because ruling 3 asks for both.
- **§9.4's new paragraph** gives the count behind the test. The paragraph before it gives reasons for a rule on the best move, which was true of the old filter.
- **§15.1 and the register say why the numbers jump** from NX34 to NX51. The arms between are proposed in other notes and not ruled on.
- **`docs/BUILD_PROMPT.md`,** Phase 2: step 3 reports the positions before and after the filter, and step 5 asks for the first five screens with NX5 before the others. It said "the first four", which G2 no longer asks for alone.

## What follows

1. The record's writer stores quiescence's score, and the data loader's filter reads it with the static eval and the check flag. Neither is built.
2. NX5 runs on gen 1's first 62,500 games, before any other net screen. Its answer settles the filter, and with it how many games gen 1 needs.
3. The count is taken again at G2, with a trained net as well, as an entry of `docs/MEASUREMENTS.md`.
4. Ruling 8 of `ideas-2026-12-31.md` is still open. It asks for the order of the first four net screens, and that is now the order of the four after NX5.
5. Kairos's commits that this pass opened are in the list in `oracles/gate.toml`, which reached `phase-1c-search` the same day. The owner asked for them to be added.

## Looked at and not changed

- **ND2.** "At least 10M positions that pass the quiet filter, from at least 250,000 games" keeps its words. With the new filter ten million take about half a million games, so the first number binds and not the second.
- **ND5 and ND11.** The loss and the uniform weights stand. NX27 tests changes to both.
- **§13.2's lead** says the record was read on 15 November 2026. The new row's results are later and carry their dates.
- **§13.3.** The outside evidence behind rulings 1, 4 and 5 (Stockfish's starts of June 2021 and its steeper loss, Texel's and Leaf's tests, the two shogi results) is in the note. §13.3 has no rows for it, and the note asked for none.
- **CLAUDE.md and AGENTS.md.** Nothing in either rests on the filter.

## Checks

- `tools/check_docs.py`: "0 problem(s)", with 109 decisions and 35 arms.
- `tools/check_provenance.py`: "0 failing".
- `tools/check_search_calls.py`: "0 findings".
- `tools/copy_check.py`, with the note's thirteen pins: "0 match(es) to settle, 3 waived", the three it had before.

- `harness.py verify`, run once `phase-1c-search` had been merged in and the four Kairos commits stood in `oracles/gate.toml`: every part "ok", the boundary's copy check among them, with the 39 opened commits read.

The engine's tests and the gate were not run, since no engine code changed here.

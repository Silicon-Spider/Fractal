# G1a: t0database's games in the oracle corpus, recorded

The rulings of 29 November 2026 on `docs/gates/G1a-corpus.md` (`docs/gates/G1a-rulings-corpus-and-item-1.md`) asked for the corpus change as its own change: the harness feeds ftxi's online games with a `Board` header; the notation adapter reports unsupported at the two forms its parser misreads, the castling keyed on the position; the 12 nested-comment files go out with `[[excluded]]` entries; the rest go in at the nightly tier. This report gives what was done, what the recording and the nightly tier found, and what is gated.

**The result.** The 727 games are in the corpus at the nightly tier, recorded on the evening of 2 December 2026 with no losses, and the nightly tier passes on them: oracle layer ok, engine differential passed, 0 records declined. It now gates Standard - Defended Pawn (15 records, 510 positions) and Standard - Two Timelines (2 records, 63 positions), beside the two rulesets it gated before. **Standard - Turn Zero, which the change was for, is still not gated:** it has 715 records now, but one older commit-tier record, `cwmtt/tesseractMageOChicken`, is followed as far as the engine goes by cwmtt alone, and a ruleset is gated only when two oracles follow each of its records. Between the oracles the games show one new disagreement, a third false checkmate of Chess in 5D, which the engine does not share (KD-0173, citing C5). KD-0051 is withdrawn. G1a has not passed: the fix owed for the harness's running time and item 1 remain, and pull request #2 stays open.

**Who decided what.** On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question or consult it if you should edit the spec doc and if it says yes get that agent to do the edit." The questions this change raised went to two such agents in turn: one settled the review's findings before the recording, and a second finished the change after it and wrote this report. Their decisions are marked **(delegate)** below and listed again at the end, so that the owner can reverse any of them.

## What changed

All of it is under `oracles/`, plus `PROVENANCE.md`, `docs/MEASUREMENTS.md` and this file. The spec revision that follows from it is a commit of its own.

- **The feed.** `oracles/oracle_harness/variant_header.py` (Fractal's own) rewrites the one `[Variant "X"]` header of a record under ftxi's `test/pgn/online/` as `[Board "X"]`, and nothing else. A record with a `Board` header already, or with no `Variant` header or two, is fed as it is. No other source's record is touched: `notation/1.4` keeps its `Variant` header.
- **The pin.** `corpus.py` pins the text fed by its SHA-256 in the record's `converted`, as it pins the one record converted from the export form. A manifest entry that does not match is refused before any source runs, and `corpus --unlisted` prints the pin in its stubs.
- **The manifest.** 727 of t0database's 739 games are listed at the nightly tier, under t0database's MIT licence as ftxi's BSD-2-Clause conversion carries it. The entries were written from `corpus --unlisted`, not by hand. The corpus goes from 41 records to 768: 708 of Standard - Turn Zero, 15 of Standard - Defended Pawn, 2 of Standard - Two Timelines and 2 custom set-ups.
- **The 12 exclusions.** Files 227, 277, 341, 352, 380, 448, 459, 488, 493, 507, 516 and 747 each keep an unfinished final action in a comment that holds a comment of its own. Each has an `[[excluded]]` entry citing the notation specification's "Comments": "Nested comments are not supported."
- **The 56 games of ftxi's other collection** (`001` to `056`, from `game.toml`, no licence stated) now have `[[excluded]]` entries too, where they had only a comment **(delegate)**. That records ruling 3 of 28 November on the pin ("The 56 with no stated licence stay out"), keeps `corpus --unlisted` from offering 56 ready-made stubs, and has `verify` notice if the files move at a pin change. `corpus --unlisted` now prints no ftxi stub; it prints the two Kairos records it printed before.
- **Five notes completed.** The notes of `ftxi/060`, `200`, `506`, `594` and `617` named one t0database game where the file stands for two (`G1a-corpus.md`, the five silent merges). They now name both, as ftxi's `import.json` pairs them. No record's `id`, `blob`, `sha256`, `converted` or `tier` changed with these edits (the manifest was compared, parsed, before and after).
- **The notation driver.** When the parser refuses a move with "no matching move", the driver reports the record `unsupported` from that move if the move is one of the two forms. Each form has a reason of its own, so the recorded outcome names it:
  - **`pawn_source_square`:** the square the parser took for the destination is on the board and holds the mover's own pawn, on the file the text named, and the record's text goes straight on from the move's own with a square (`e2` then `e4`). The driver finds the move's place in the record by walking the moves in the order the parser plays them.
  - **`castling_king_move`:** the set-up is one of the parser's own layouts; the mover's one king stands two files from the destination on its rank; any source file or rank the text gave is that king's; and that king, and a rook of its colour on the side it moves towards, have stood where they are on every earlier board of their line, back to the first board of the game.

  Any other refusal stays a soft rejection, and so does a fault in the driver's own reading. The change is in the driver, not `notation.py`, because only the driver sees the position.
- **The manual and the notes.** `oracles/README.md`, the manifest's header, the lock file's notes on ftxi and on the notation parser, and the paragraph `DISAGREEMENTS.md` prints above the records not read as stored now say what is true: two exceptions to "fed as stored", 727 played games, and the two forms reported unsupported. The manual's account of the disagreements between the oracles, which it asks to be revisited "when a pin or the corpus moves", now gives the corpus's size, a third false checkmate of Chess in 5D, and game 115. It also said that ftxi counts two fewer actions than cwmtt at one position; that has been untrue since the ftxi pin change, and now says so **(delegate)**.
- **`observe`** prints its note ("read with its Variant header written as the notation's Board header") for every record not read as stored, where it printed one only for the export form. `golden.py`'s paragraph and two comments in `gate.py` name both exceptions.
- **Two divergence entries.** KD-0051 is withdrawn and KD-0173 added (below).

## The driver on the real records

From the recorded `oracles/golden/notation.json`:

| What the notation parser says | Online games | The 41 older records |
| --- | ---: | ---: |
| Reads it to the end | 54 | 28 |
| Unsupported, `pawn_source_square` | 629 | 1 |
| Unsupported, `castling_king_move` | 18 | 0 |
| Unsupported, `notation`: the parser cannot read the record | 24 | 4 |
| Unsupported: a set-up it does not have (`timeline`; `fen`, `size`, `variant`) | 2 | 8 |
| Rejected at a move | 0 | 0 |

- **Nothing moved on the 41 older records except `cwmtt/100_timelines`.** Its first move is `(0T1)a2a3`, the pawn form: it was "rejected, no matching move" and is now unsupported, `pawn_source_square`.
- **A correction to `G1a-corpus.md`.** It gave 630 pawn moves and 17 castlings. Read from the refused move in its position, it is 629 and 18. Game 147 (`ftxi/203`) has no pawn move with a source square; its first refusal is `25. ... Kg8`, a castling. The total, 647, is unchanged.
- **A second correction to `G1a-corpus.md`.** It said of option (b): "The parser still answers ... on every record it reads now." It no longer answers on `cwmtt/100_timelines` from its first move. See KD-0051 below.

## KD-0051 withdrawn

`known-divergences.toml` held one entry for exactly this misreading: KD-0051, the parser's refusal of `(0T1)a2a3` in `cwmtt/100_timelines`. With the driver reporting that record unsupported, the parser gives no answer there, and an entry is about an answer the oracle gives. Once the notation source was recorded, `verify` reported it, and nothing else:

```
known divergences: 1 problem(s)
  [divergence-golden] known divergence KD-0051: the golden file records nothing from notation about legality at 1 of cwmtt/100_timelines - an entry is about an answer the oracle gives
```

KD-0051 is withdrawn **(delegate)**, with a dated paragraph in the file's preamble; its id is not reused.

- **It is within ruling 1.** Option (b) was chosen over one entry per record, and KD-0051 was that entry for the same form on one older record.
- **It silences no telltale.** The engine's "accepted" does not move, and ftxi, cwmtt and Chess in 5D still play the move, so an engine that refused it would still be found.

## A review, and what it changed

Before the recording, the change was reviewed by agents reading it along five lines (the driver, the feed, the manifest, the tests, documents and rules), and their 32 findings were settled by one more. The owner stopped the review's fan-out part-way, so the seven findings on the driver had no second reader; the settling agent checked those against the code itself.

- **Fixed before the recording** (they change what the notation source says):
  - A square off the board could be read as the pawn form or the castling form (`1. i1` on eight files wrapped onto a2).
  - A bare push onto the mover's own pawn (`2. e4` with a pawn on e4) was reported as written with its source square. The text is now checked.
  - The castling test took the parser's own walk over the earlier boards, which stops before the first turn's, so a king that moved on turn 1 counted as unmoved. The driver walks the boards itself now.
  - Under a 5DFEN set-up the parser drops the unmoved marker, so nothing can be told: the refusal stays a rejection.
  - No rook was asked for. An unmoved rook of the mover's colour on that side is now needed.
  - A fault inside the reading replaced the parser's error. It now leaves the refusal as it was.
  - Both forms ended with the shared reason `notation`. Each has its own now, so the golden file shows which fired: 630 `pawn_source_square` (629 online games and `cwmtt/100_timelines`) and 18 `castling_king_move`.
- **Fixed after the recording** (text and tests only; none is in a golden file's signature, which holds only the adapters and drivers): the manifest's header and five notes; the lock notes; `golden.py`'s paragraph and docstring; `corpus.py`'s docstrings; `observe`'s note; `gate.py`'s comments; the manual; the tests below.
- **Not changed, on the first delegate's conclusion:** a castling written with both squares, `Ke1g1`, the specification's own form. The parser does not refuse it: it plays it as a plain king move and leaves the rook. The ruling was on the parser's refusals, so the driver does not catch it; the board it reports would differ from every other source's, and the gate would find that. All 306 such tokens in the 727 files come after the parser's first stop, so no record is affected today.
- **The idea behind "unmoved".** The driver decides it by reading the earlier boards, which is the parser's own idea (`Game.castle`, `parsers/game.js` at the pin). The driver walks the boards itself because the parser's walk stops before the first turn's. The driver is harness code under `oracles/` that drives that parser; nothing of it is in the engine.
- **Owed, not in this change:** `verify`'s cost (below).

## Tests

- **`oracles/tests/test_variant_header.py`** (Fractal's own): the one header rewritten and nothing else; found in any case and spacing; the three records fed as they are; only ftxi's online collection. A new sandbox class, modelled on `test_export_form.ManifestTests`, with the fake oracle standing in for ftxi, holds the pin: `verify` gives `record-converted` with the value to write for an entry with no pin or a wrong one; `feed()` refuses both and gives the rewritten text on a good pin; `describe_candidate` carries the pin; a game with a `Board` header already is fed as stored, pins nothing, and is told to drop a pin. It needs no oracle checkout, so it runs in CI's linux and windows jobs. The old assertion that compared a hash with `""`, which could not fail, is gone.
- **`test_notation_reports_unsupported_at_the_two_forms_it_misreads`** (in `test_repository.py`): 19 records, with every expected value read from the specification and the position. Both forms for both colours, with and without the board written, king's side and queen's side; and ten that must stay rejections.
- **Faults planted, each shown to fail its test, each file restored and checked byte for byte afterwards:**

| Fault planted | Caught by |
| --- | --- |
| Driver: no bounds on the destination; the pawn form without the text test; the walk stopping before the first turn's boards; the castling form under a 5DFEN set-up; no unmoved rook asked for; a written source file not held to the king's; the king not held unmoved; both forms under the old shared reason (8 faults, before the recording) | `test_notation_reports_unsupported_at_the_two_forms_it_misreads` |
| `verify` names an online game's wrong pin as an export-form record | `test_an_entry_that_does_not_pin_the_rewritten_text_is_found_with_the_value_to_write` |
| `verify` does not check an online game's pin | the same, and `test_a_game_with_a_board_header_already_is_fed_as_stored_and_pins_nothing` |
| `feed()` does not hold a rewritten text to its pin | `test_a_read_refuses_a_stale_pin_and_gives_the_rewritten_text_on_a_good_one` |
| `feed()` gives the stored text for an online game | the same; and, against the real corpus, `test_every_other_record_is_fed_exactly_as_before` at its new assertion (line 240) |
| `describe_candidate()` gives no pin for an online game | `test_the_stub_for_an_unlisted_game_carries_the_pin` |
| The rewrite applies over a `Board` header | `test_a_game_with_a_board_header_already_is_fed_as_stored_and_pins_nothing` and `test_a_record_fed_as_it_is` |
| `test_gate_live.py`'s set-up loading every corpus record, as the copied test did | `setUpClass` errors: `KeyError: 'ftxi/057'` |

- **Two copied tests changed, on purpose.**
  - `test_every_other_record_is_fed_exactly_as_before` in `test_export_form.py` held that every record but `cwmtt/many2` is fed as stored. The ruled rewrite makes that untrue for the 727. It now holds the rewrite exactly instead: each online game is fed with every byte as stored but its one header, its `converted` is the hash of that text, and it has no export-form conversion. After the recording it gained two assertions that hold the rewrite directly, without leaning on the manifest's pin, which the code under test wrote: the stored text has no `Board` header, and the fed text is the stored text with its `[Variant "` written `[Board "`. Every other record is held to the identity as before.
  - `test_gate_live.py`'s set-up loaded every corpus record and then wrote a commit-tier baseline from them. Once the corpus held nightly records, `baseline.from_run` looked each of them up among the commit tier's reads and raised `KeyError: 'ftxi/057'`, so all ten tests errored. It now loads the commit tier's records, as `baseline --write` does (`gate.write_baseline`). No assertion changed; the ten tests pass, in 902 s.

  Nothing was loosened in either, but they are edits to copied tests, so they are in the rulings below. `AGENTS.md`'s "the one trim so far, in `test_search.cpp`" stays true: neither edit trims a test.

## The recording

- **When and how.** On the evening of 2 December 2026, from 20:27 to 22:03, by `golden --write --repeat 2 --jobs 8 --source S`, one source at a time, then `golden --render` and `verify`:

| Source | Seconds |
| --- | ---: |
| `notation` | 74 |
| `ftxi` | 82 |
| `chessin5d` | 358 |
| `cwmtt` | 235 |
| `cwmtt:naive` | 2,413 |
| `ftxi:naive` | 2,560 |

- **Why one source at a time.** A recording writes its files only at its end. The first full recording, on the evening of 1 December, died with the session after one of its two passes and wrote nothing. Source by source, an interruption costs one source, and one source can be recorded again alone.
- **Why the evening, not overnight.** `G1a-corpus.md` proposed overnight so that the recording overlapped no timing run, which is the spec's condition ("recorded when no timing runs", §14.2 step 3). The owner chose "now, if quiet". The first delegate accepted an evening recording on conditions **(delegate)**: no timing run, gate run or selftest alongside; a CPU log kept; nothing under `oracles/` edited while it ran. All three held.
- **The CPU log** (`build/g1a/corpus/cpu-during-recording.log`, a sample a minute, git-ignored). 13% before the start, with no job of another project running. During the recording, 34% on this 24-thread machine nearly throughout, the recording's eight jobs; 54% to 68% for four minutes of Chess in 5D's source, and about 42% for a minute as each search source started. No other project's job ran at any sample.
- **The calibration probe** took 5.47 s, against 5.98 s at the ftxi pin change's recording.
- **No losses.** None of the six recordings printed a loss ("Compared with the golden files it replaced ...").
- **One gain, in both exhaustive searches.** `cwmtt/ctp1` was cut at its 300-second deadline at position 16 by `ftxi:naive` and by `cwmtt:naive`. Both now finish it: `ftxi:naive` gives check and checkmate there, `cwmtt:naive` no action. The engine cannot read that record from action 10 (KD-0044), so nothing of the engine's is compared there.
- **The 41 older records.** Apart from that gain and `cwmtt/100_timelines`, no answer of any source changed on them.
- **What each source says of the 727 new records:**

| Source | To the end | Refused at a move | Unsupported | Cut at 300 s |
| --- | ---: | ---: | ---: | ---: |
| `ftxi` | 726 | 1 | 0 | 0 |
| `ftxi:naive` | 710 | 1 | 0 | 16 |
| `cwmtt` | 690 | 1 | 36 (17 notation, 19 variant) | 0 |
| `cwmtt:naive` | 676 | 1 | 36 | 14 |
| `chessin5d` | 724 | 1 | 2 (custom) | 0 |
| `notation` | 54 | 0 | 673 | 0 |

The one refusal is the same in every rules source: game 115 (`ftxi/171`), its ninth action, refused as a submission (`cannot_submit`), as the engine refuses it.

- **What each tier requires** rose for every source, and fell nowhere. The nightly tier now requires 242,872 recorded values of `ftxi` (8,328 before), 238,740 of `ftxi:naive` (6,708), 204,421 of `cwmtt` (6,272), 201,674 of `cwmtt:naive` (4,755), 211,228 of Chess in 5D (6,461) and 19,502 of the notation parser (3,012).

## What the oracles disagree on now

Between the oracles, one new rules disagreement, and one gone:

- **New: a third false checkmate.** Chess in 5D calls the final position of `ftxi/126` (t0database game 70, Turn Zero, position 28) checkmate. ftxi, ftxi's exhaustive search, cwmtt and cwmtt's exhaustive search each count 164 legal actions there, all five sources hold the same boards and pieces, and ftxi and Chess in 5D agree that White is in check. Chess in 5D's own action enumerator stops at its heap limit at that position (`observe --actions 28`), so it cannot show which actions its mate search misses, as it did for the other two.
- **Gone:** the three soft refusals of `cwmtt/100_timelines`' first move by the notation parser.
- **Nothing else.** No new parse divergence, no contradictory count, no check verdict on which ftxi and Chess in 5D differ (30,112 positions both answered), no hard legality disagreement.

## KD-0173 added

A nightly run restricted to `ftxi/126` (never a tier's result) gave one finding:

```
FAIL  engine vs oracles (1)
        [divergence] ftxi/126 position 28: terminal: engine=none vs chessin5d=checkmate
```

The engine's adapter, asked directly, gives in check, 164 legal actions, no end. The rulebook settles it: C5 (high), "The game ends at the start of a player's turn if that player has no legal turn"; 164 legal turns exist, counted alike by two independent implementations with two searches each and by the engine, so the position is not checkmate and Chess in 5D is wrong. KD-0173 records it, citing C5, in the form of KD-0038 and KD-0039, Chess in 5D's two false checkmates under R7. Its `upstream` says that whether it is the same mate-search defect is not confirmed, and leaves it to the owner to file with the other two. A paragraph of the preamble records it **(delegate)**.

The entry was added before the full nightly run, from the restricted run, so that a known finding would not cost a second full run, about half an hour **(delegate)**; the full run then checks it like any other.

## The nightly tier

`gate --tier nightly`, run alone on the desktop after every edit above, from 22:53 to 23:21, 1,659 s. Every check passed (pins, corpus, known divergences, rulebook, boundary, provenance, engine baseline, golden observations, oracle builds, source self-consistency, fresh run against required sets, ftxi's driver against its stock CLI, harness unchanged, engine against oracles). Every source reproduced every value the tier requires of it: 242,872 of `ftxi`'s, 238,740 of `ftxi:naive`'s, 204,421 of `cwmtt`'s, 201,674 of `cwmtt:naive`'s, 211,228 of Chess in 5D's and 19,502 of the notation parser's. KD-0173 matched; no entry was reported stale. Its last lines:

```
oracle layer [nightly]: ok
engine differential: PASSED
  baseline:  41 record(s) compared with what the engine read on the last green run (commit tier, recorded 2026-10-17): 0 declined
  gated:     Standard - Defended Pawn (15 records, 510 positions; an oracle held the engine's boards and pieces at 510 of them, and its exact state (markers included) at 510; independently answered: check 510, count 510, mate 510; each record followed as far as the engine went by at least 2 oracles)
  gated:     Standard - Half Reflected (1 record, 21 positions; an oracle held the engine's boards and pieces at 21 of them, and its exact state (markers included) at 21; independently answered: check 21, count 21, mate 21; each record followed as far as the engine went by at least 2 oracles)
  gated:     Standard - Reversed Royalty (1 record, 122 positions; an oracle held the engine's boards and pieces at 122 of them, and its exact state (markers included) at 122; independently answered: check 122, count 122, mate 122; each record followed as far as the engine went by at least 3 oracles)
  gated:     Standard - Two Timelines (2 records, 63 positions; an oracle held the engine's boards and pieces at 63 of them, and its exact state (markers included) at 63; independently answered: check 63, count 63, mate 63; each record followed as far as the engine went by at least 2 oracles)
  NOT gated: (custom positions) - the engine could not read ftxi/niceAndrey (a refusal as unreadable is no verdict)
  NOT gated: Focused - Just Brawns - only one oracle followed cwmtt/brawnsPuzzles-another (cwmtt) as far as the engine went - a ruleset is gated only when at least 2 answer for each of its records (H47)
  NOT gated: Focused - Just Kings - only one oracle followed cwmtt/JustKings (cwmtt) as far as the engine went - a ruleset is gated only when at least 2 answer for each of its records (H47)
  NOT gated: Focused - Just Pawns - only one oracle followed cwmtt/smallTest (cwmtt) as far as the engine went - a ruleset is gated only when at least 2 answer for each of its records (H47)
  NOT gated: Misc - Small - no oracle followed notation/game as far as the engine went
  NOT gated: Misc - Timeline Battleground - only one oracle followed cwmtt/ctp2 (cwmtt) as far as the engine went - a ruleset is gated only when at least 2 answer for each of its records (H47)
  NOT gated: Misc - Timeline Invasion - the engine did not replay notation/invasion
  NOT gated: Misc - Timeline Marauders - the engine did not replay notation/marauders
  NOT gated: Standard - the engine could not read ftxi/softmate (a refusal as unreadable is no verdict)
  NOT gated: Standard - Turn Zero - only one oracle followed cwmtt/tesseractMageOChicken (cwmtt) as far as the engine went - a ruleset is gated only when at least 2 answer for each of its records (H47)
  NOT gated: Very Small - Open - the engine could not read cwmtt/ctp1, ftxi/verysmall (a refusal as unreadable is no verdict)
proof channel: DISABLED - only a complete run of a tier that requires an engine and runs every oracle over the whole corpus can enable it
exit 0
```

**What it gates, before and after:**

| Ruleset | Before (28 and 29 November) | Now |
| --- | --- | --- |
| Standard - Defended Pawn (gen 1) | No record | **Gated:** 15 records, 510 positions, each followed by ftxi and Chess in 5D |
| Standard - Two Timelines | No record | **Gated:** 2 records, 63 positions, each followed by ftxi and Chess in 5D |
| Standard - Half Reflected (gen 1) | Gated: 1 record, 21 positions | The same |
| Standard - Reversed Royalty | Gated: 1 record, 122 positions | The same |
| Standard - Turn Zero (gen 1) | Not gated: 7 records, one of them `cwmtt/tesseractMageOChicken`, followed by cwmtt alone | Not gated, for the same record: 715 records |
| Standard (gen 1) | Not gated: the engine cannot read `ftxi/softmate` | The same |
| The other eight | Not gated | The same, for the same reasons |

**Why Turn Zero is still not gated.** `cwmtt/tesseractMageOChicken`, a commit-tier record of cwmtt's tests, runs 33 actions. The engine, cwmtt and cwmtt's exhaustive search play all of them. ftxi stops at action 28, `(-1T10)Nf6>x(+1T10)g6`, because its reader does not take a timeline written with its `+` (KD-0054, citing the notation's "Even-numbered starting boards"). Chess in 5D stops at action 25, `(0T13)Qg3>>(0T10)g6*  (>L+1)`, as notation it does not read ("Source super-physical coordinates missing or incorrect!"). The notation parser plays all 33 but judges nothing, so it never counts. Of the 708 Turn Zero games added, ftxi and Chess in 5D each read 707 to the end and cwmtt 690, and all three refuse the other one (game 115) where the engine does; the gate names no other record. The corpus is not changed to get round this: moving the record to another tier, or out of the corpus, would weaken the check. Ruling 7 asks what to do.

## Checks

On the desktop, each run alone, after every edit under `oracles/`, in this order. `check_docs.py` was run again after this report and the spec revision were written.

| Check | Last lines | Time |
| --- | --- | ---: |
| `harness.py selftest` | `Ran 697 tests in 1089.882s` / `OK (skipped=5)` | 1,091 s |
| `cmake --build build/engine` | `ninja: no work to do.` | 0 s |
| `run_tests.py`, `t5d-tests` | `total 366 0 3 (369 selected, 20.8 s)` / `inventory: 29 suites as recorded (t5d-tests.tsv)` | 21 s |
| `run_tests.py`, `fractal-tests` | `total 25 0 0 (25 selected, 1.2 s)` / `inventory: 4 suites as recorded (fractal-tests.tsv)` | 2 s |
| `check_provenance.py` | `provenance: 221 copied files; 183 unchanged, 38 changed as recorded, 4 of Fractal's own in the copied trees, 0 failing` | 0 s |
| `check_docs.py` | `decisions 109 (committed 68, provisional 41); arms 34; refusals 13; predictions 9` / `0 problem(s)` | 0 s |
| `harness.py verify` | `pins`, `corpus`, `known divergences`, `rulebook`, `boundary`, `provenance`, `engine baseline`, `golden observations`: all `ok` | 54 s |
| `harness.py gate --tier commit` | `oracle layer [commit]: ok` / `engine differential: SMOKE TEST - PASSED` / `baseline: 41 record(s) compared ... 0 declined` | 73 s |
| `harness.py gate --tier nightly` | above: `oracle layer [nightly]: ok` / `engine differential: PASSED` | 1,659 s |

- **The selftest's ten new tests** are the four sandbox tests and the five older ones of `test_variant_header.py`, and the driver's test in `test_repository.py`. Its five skips are the ones before: four need Kairos built, which it never is, and one needs symlinks.
- **`verify` also prints 55 notes** on the release tier's required sets (`proof-channel-vacuous`), where it printed 17: verdicts of the exhaustive searches and of Chess in 5D on the new games that the release tier's budgets cannot require. The release tier is not used (spec §3.5), and `verify` does not fail on them.
- **The commit tier gates nothing,** as before: it is a smoke test, and its 41 records are unchanged.
- **After merging the branch's other commits of 1 and 2 December** (the licence change from `main` and two proposals: documents and `LICENSE`, nothing under `oracles/`, no code), `check_provenance.py`, `check_docs.py`, `verify` (50 s) and the commit tier (68 s) were run again and passed with the same last lines. The selftest and the nightly tier were not run again: nothing they test changed.

## Times

Entry 8 of `docs/MEASUREMENTS.md`. Nothing else ran alongside any of them.

| | Before | After |
| --- | ---: | ---: |
| The corpus check alone (`corpus.verify`), HEAD's manifest against the new one, the same checkouts, two runs each | 2.0 s and 2.3 s, 158 git launches | 41.5 s and 42.1 s, 3,066 git launches |
| `harness.py verify` | not timed | 54 s |
| `harness.py gate --tier commit` | 33 s (17 November) | 73 s |
| `harness.py selftest` | 459 s, 687 tests (28 November) | 1,091 s, 697 tests |
| of which `test_gate_live.py` | not timed | 902 s |
| `harness.py gate --tier nightly` | about 7 minutes (28 November) | 1,659 s |

- **The corpus check is the growth of `verify` and the commit tier,** about 40 s each: the check runs over the whole corpus in every tier, and asks git four times about each pinned record. `test_gate_live.py` runs the gate 14 times, so it carries most of the selftest's growth.
- **The nightly tier's growth is mostly real work:** the oracles and the engine over 727 more games, with the exhaustive searches at 120 s a record.
- **The fix is the next change,** as the first delegate concluded: ask once per pin whether its checkout is at the locked commit, and take each record's blob from one listing of the pinned tree. It touches nothing a golden file's signature holds.

## Spec and register statements this change made untrue

The nightly tier's result settles each of them, so they were brought up to date in the seventh revision of the spec and the register, recorded in `docs/gates/G1a-spec-revision-7.md` **(delegate)**. No decision changed.

| Where | Said | Now says |
| --- | --- | --- |
| Spec §0, gen-1 variants | "Defended Pawn's set-up rests on one image and no oracle record covers it." | "Defended Pawn's set-up rests on one image, and 15 t0database games played on it are oracle records at the nightly tier, which gates it (§3.5)." |
| Spec §3.5, "What it covers" | The nightly tier gates Half Reflected and Reversed Royalty; Defended Pawn has no record; the corpus change "adds the 739 t0database games" to come | 727 of the 739 in, 12 and 56 out, 768 records; the nightly tier also gates Defended Pawn and Two Timelines; Turn Zero ungated, and why |
| Spec §0, the revisions; §14.2 step 3; §14.3 | Six revisions; next 6d, the corpus change, item 1 | Seven; 6d done and the corpus change recorded, next the fix owed, then item 1; a bullet for this report |
| Register, header and open items | Six revisions; Defended Pawn has no record; the corpus change to come | Seven; the corpus as it is; Turn Zero's ruling; KD-0173 to file |

## Owed

- **`verify` is slower,** and every gate run and the selftest with it: the corpus check asks git four times about every pinned record, 3,066 launches where there were 158. The fix (asking once per pin, and resolving blobs from one listing of each tree), with `readable()` in `test_export_form.py`, is the next change on this branch, before pull request #2 merges **(delegate)**. It touches `corpus.py`, perhaps `gitutil.py`, and tests; none is in a golden file's signature.
- **Upstream:** KD-0173 joins the two false checkmates of R7 for the owner to file.

## Decisions a delegate made

Each was made under the owner's standing instruction of 2 December, quoted above, and each can be reversed.

By the first delegate, which settled the review before the recording:

1. **The driver's two forms, tightened** beyond the review's findings to the rules above: the text test for the pawn form; for the castling, the driver's own walk back to the game's first board, an unmoved rook, a written source held to the king's, and nothing under 5DFEN. No form is recognised from the parser's message alone, as ruling 1 asked.
2. **Each form a reason of its own** (`pawn_source_square`, `castling_king_move`), so that the golden file shows which fired.
3. **`Ke1g1` left uncaught.** It is no refusal, so it is outside the ruling on the parser's refusals; no record reaches one today, and if one did, the gate would see a placement divergence.
4. **The edited copied test** (`test_export_form.py`) is acceptable, tightened by two assertions, and recorded as at the pin change; **`test_gate_live.py`** gets the same treatment.
5. **The 56 games of the other collection** excluded by entry, recording ruling 3 of 28 November.
6. **KD-0051 withdrawn** after the recording, when `verify` reported it, as at the pin change.
7. **The lock file's notes** brought up to date within this change. A note is not a pin.
8. **The spec revised once,** at the end of this change, when the nightly tier's result is known.
9. **The evening recording** accepted, on the spec's own condition and three more.
10. **`verify`'s cost** measured here and fixed as the next change, not in this one.

By the second delegate, which finished the change after the recording:

11. **KD-0173 added,** citing C5, for Chess in 5D's false checkmate at `ftxi/126`, and added from a restricted run before the full nightly run.
12. **The manual's account of the disagreements** brought up to date, the stale "one count" included.
13. **The seventh revision** of the spec and the register, made once the nightly tier's result was known, with every number from this report.
14. **Turn Zero left ungated,** with no change to `cwmtt/tesseractMageOChicken` or its tier, and the question put to the owner (ruling 7).
15. **`verify`'s time before the change** is given for the corpus check alone, measured on HEAD's manifest with today's checkouts, rather than for the whole command, which would have needed a second checkout of every oracle at HEAD.

## Rulings needed

Rulings 1 to 6 and 8 are decisions already taken by a delegate, listed for the owner to confirm or reverse; ruling 7 is a question this change could not settle. None blocks the next change.

1. **The two edited copied tests.** `test_export_form.py`'s identity test holds the ruled rewrite instead of the identity for the 727 games, with two assertions of its own; `test_gate_live.py`'s set-up loads the commit tier's records only. Neither loosens an assertion. **Recommended:** confirm both.
2. **KD-0051's withdrawal.** The entry described an answer the notation parser no longer gives under ruling 1. **Recommended:** confirm.
3. **KD-0173.** Chess in 5D's checkmate at `ftxi/126` position 28, settled by C5 against the engine's and four searches' 164 legal actions. **Recommended:** confirm, and file it upstream with R7's two.
4. **The 56 exclusions** of ftxi's other collection. **Recommended:** confirm; they record ruling 3 of 28 November.
5. **`Ke1g1` left uncaught** by the notation driver. **Recommended:** confirm; if a record ever reaches one before the parser stops, the gate's placement finding says so, and the driver can be extended then.
6. **The evening recording,** source by source, with the CPU log as evidence that nothing else ran. **Recommended:** accept it in place of the overnight recording `G1a-corpus.md` proposed.
7. **How Turn Zero is to be gated.** One commit-tier record, `cwmtt/tesseractMageOChicken`, keeps it ungated: cwmtt alone follows it as far as the engine goes. Options that keep the rule of two oracles a record:
   - **(a)** Ask ftxi's author whether its reader should take a timeline written with its `+`, as the notation allows ("Even-numbered starting boards"; KD-0054's citation). If ftxi read `(+1T10)`, it would follow the record to its end, and the next pin bump could gate Turn Zero.
   - **(b)** Look into why Chess in 5D stops at action 25, `(0T13)Qg3>>(0T10)g6*  (>L+1)`. If the specification allows that text, its reader is at fault too, and the question goes to its authors. Its pin is of June 2022, so a fix there is less likely.
   - **(c)** Leave Turn Zero ungated until another oracle follows that record.
   - Not offered: moving the record to another tier or out of the corpus, or gating with one oracle. Each weakens the check.
   - **Recommended:** (c) now, and (a): ftxi is maintained, and one change to its reader would let the nightly tier gate Turn Zero at the next pin bump.
8. **The seventh revision** of the spec and the register, made by a delegated agent (`docs/gates/G1a-spec-revision-7.md`). **Recommended:** confirm, or say what to change.

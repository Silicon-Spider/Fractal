# G1a: t0database's games in the oracle corpus, before recording

The rulings of 28 and 29 November 2026 asked for the t0database games in ftxi's checkout to go into the oracle corpus at the nightly tier, as a change of their own, recorded when no timing runs. They also asked the report to say:

- why ftxi's conversion holds 739 games where `data/t0database/to_5dpgn.py` writes 761 from the same `Data.csv`;
- whether any game in both replays differently.

This report answers both. It also gives what every source reads of the 739 games. **Two rulings are needed before the recording,** because as things stand adding the games would fail the nightly tier on hundreds of records the engine reads correctly, and leave Turn Zero ungated.

Nothing has been added to the corpus, and no harness, adapter or golden file has changed. Every probe below listed temporary copies in the manifest and removed them afterwards.

## How the games reach the oracles

The rulings did not say which of the three ways of 28 November to use. This report takes the recommended one.

- **The rewrite.** For ftxi's online collection (`test/pgn/online/`) only, the harness rewrites the record's `[Variant "..."]` header as the notation's `[Board "..."]` before every source reads it, the engine included. Nothing else changes, and nothing is added.
- **How it is pinned:** like the one cwmtt record converted from the client's export form, by the SHA-256 of the text fed in its manifest entry.
- **Why only that collection.** One record already in the corpus, `notation/1.4`, has a `[Variant "custom"]` header and must not change.
- **The probes ran it so.** The `[Mode "5D"]` header the first probe added turned out to be unneeded.

## Why 739 and not 761

ftxi's files are matched to t0database game numbers by their own headers. Its README says a file's `Round` is the game number of the source record it was written from, and a comment "t0database/game N records the same game" names each other game merged into it. (`import.json` names files by an older numbering: it lists a `796.5dpgn` that is not in the checkout.)

| | Games |
| --- | ---: |
| Fractal's records, one per populated row of `Data.csv` | 761 |
| ftxi's files | 739 |
| Games merged into another file and named in its comments (16 files stand for 2 or 3 games) | 17 |
| Games merged without a comment | 5 |

- **Each of the five silent merges** (games 163, 465, 507, 586 and 608) replays through the same number of positions to the same final position as another of ftxi's files: `060`, `200`, `506`, `594` and `617`.
- **Why there is no comment:** ftxi writes one only where the two copies' details conflict. Its README: "Games represented in multiple source records share one fixture."
- **So 739 + 17 + 5 = 761.** No game is missing from ftxi's collection; 22 rows of `Data.csv` repeat another game.

## Whether any game replays differently

Each of Fractal's 761 records and the ftxi file for its game number were replayed by the engine's gate adapter. The boards after every action were compared, with unmoved marks left out.

| | Games |
| --- | ---: |
| The same positions, all the way | 712 |
| The same positions as far as both go, one longer | 25 |
| Different from the first position | 19 |

- **No pair that starts from the same position ever differs.** In all 737 such pairs the two agree at every position both reach.
- **The 19 differ at the start because Fractal's records start from the wrong board.** They are t0database's 15 Defended Pawn games (57, 124 to 129, 295 to 297, 313, 323, 324, 368, 380), its 2 Two Timelines games (344, 346) and its 2 custom-position games (148, 149), as ftxi's README lists them.
  - `Data.csv` has no variant column. `to_5dpgn.py` gives every game with no headers the headers that t0database's own server adds, `[Board "Standard - Turn Zero"]`.
  - So Fractal's records of these 19 start from Turn Zero, and the engine refuses each within its first nine actions. ftxi's files name the right variant and replay to the end.
- **The 25 one-longer pairs:**
  - **13 where ftxi corrected a transcription.** Fractal's record stops on an illegal or unreadable move, and ftxi's file plays on (games 35, 193, 615, 725, 728, 734, 737, 740, 747, 748, 752, 758, 760). `import.json` lists ftxi's corrections, such as game 35's reconstructed turn 5.
  - **12 where ftxi's file is unreadable at its last action.** ftxi keeps an unfinished final action in a comment that holds a clock comment of its own: `{unfinished final turn: / {0:00}(-1T23)Qh2f4 (1T23)Nf6e4}`. The braces nest. The engine ends the comment at the first `}`, and then finds a `}` without a `{`. Fractal's record of the same game has the unfinished action as moves, and stops one action later on a submission the rules refuse, its obligations unmet.

**What this means for Fractal's own data.** ~~The 19 mislabelled games are among the 69 of Fractal's 761 records that do not replay to the end.~~ *Corrected on 2 December: 69 is 761 less G0's 692 usable games, and counts the 24 duplicates. 46 records do not replay to the end in full, 45 in parse mode, and the 19 games ftxi lists are among them (`docs/gates/G1a-t0database-labels.md`).* Two things follow:

- Spec §13.4's "all recorded as Standard - Turn Zero" describes the converter's output, not the games.
- Nothing trains on them yet: the openings from t0database (ND4) start at G2.

Ruling 3 asks what to do about it.

## What each source reads of the 739 games

Each source was asked about every game with its header rewritten, at a budget of 120 seconds.

| Source | To the end | Refused or unread |
| --- | ---: | --- |
| ftxi | 738 | 1 submission refused (game 115) |
| cwmtt | 690 | 29 notation it does not read (12 nested comments; 17 with moves written without their board); 19 variants it does not set up; game 115 |
| cwmtt, exhaustive | 670 | as cwmtt; 20 more cut at 120 s |
| Chess in 5D | 724 | 12 nested comments; 2 custom set-ups; game 115 |
| The notation parser | 54 | 647 at a move it cannot match; 36 notation it does not read (the 12 among them); 2 custom set-ups |

- **Game 115 is refused by every implementation, the engine included, at the same action.** ftxi: "royal piece exposed to capture by (0T5)Be6>>x(0T0)e1". No rules question arises.
- **690 games are read to the end by cwmtt and Chess in 5D,** and by ftxi: three independent implementations behind each, all Turn Zero.
- **The 15 Defended Pawn games are read to the end by Chess in 5D and ftxi.** Two oracles, enough to gate a gen-1 variant that has no record today. The 2 Two Timelines games are read by the same two.
- **Cost.** The probes took about 19 seconds of ftxi's time, 47 of the notation parser's, 443 of cwmtt's, 489 of Chess in 5D's and 3,353 of cwmtt's exhaustive search's (20 cut at 120 s). ftxi's exhaustive search was not timed.
  - Recorded twice at eight jobs, at the recording budget of 300 seconds, that is about an hour.
  - The nightly tier would grow by roughly 10 to 15 minutes.

## What stops the games from being gated

**1. The notation parser refuses 647 of the games at a move it cannot match.** There are two forms:

- **630 pawn moves written with their source square,** such as `(0T1)e2e4` or `(-2T6)e2e4`. The parser takes the source file for the move.
- **17 castlings written as the king's move to its square,** such as `Kg1` or `(1T24)Kg8`, in games written in plain SAN. Checked on one of them: before the move White's king stands on e1 and a rook on h1, both unmoved; after it they are on g1 and f1.

The notation specification allows both forms:

- "As in SAN, parts of the source square's coordinates may be omitted", and in 5D "the source square's coordinates should still be specified" ("Notes" > "Omission"). A full source square is the move with nothing omitted.
- "Castling" writes castling as `K<file_from><rank_from><file_to><rank_to>`, and "Omission" lets the source square go.

The parser misreads text the specification allows. The engine plays these moves, as cwmtt, Chess in 5D and ftxi do.

The gate's rule: every engine-versus-oracle disagreement that `known-divergences.toml` does not record is a finding, a soft refusal included. The finding fails the gate and leaves the record's ruleset ungated. So as things stand, the 647 would fail the nightly tier and leave Turn Zero ungated, and gating Turn Zero was the change's reason. The ways out:

- **(a) 647 entries** in `known-divergences.toml`, one per game, each citing "Omission". They would be written by script from the golden files, and the register would grow from 18 entries to 665.
- **(b) The notation adapter reports such records unsupported,** as the adapters already do "when the record uses a notation its oracle misreads" (`oracles/README.md`). Then the parser gives no answer about them, so no disagreement.
  - The pawn form can be seen in the text before the parser runs. The castling form cannot be told from an ordinary king move without the position, so the adapter would recognise it by the parser's own refusal ("No piece candidate found", at a king's move to g1 or g8), as the cwmtt adapter turns some of its parser's stops into "unsupported" now.
  - It is a change to an adapter, which `AGENTS.md` keeps for when it is asked. It makes the notation golden file stale, so that file is recorded again with the rest.
  - The parser still answers on the 54 games it reads, and on every record it reads now.
- **(c) Only the 54 games the parser reads go in.** Nothing that matters would be gated.

**2. The 12 nested-comment files.** ftxi alone reads them. The engine, cwmtt, Chess in 5D and the notation parser all stop at the nested brace. ~~The notation specification says comments go in curly braces and says nothing about nesting, so there is nothing to cite either way.~~ *Corrected on 29 November: the specification settles it. Its "Comments" section says, on the line after the one this report quoted: "Nested comments are not supported."* The ways out:

- **(i) Leave them out,** each with an `[[excluded]]` entry in the manifest saying why. ~~The games stay in the corpus through Fractal's own records, which write the unfinished action as moves.~~ *Corrected: Fractal's t0database records are not in the corpus, so the games would not stay in it.*
- **(ii) Add them, after a project ruling that comments do or do not nest.** *(Corrected: no ruling is needed; the specification does not support nesting.)*

## What happens once these are ruled

As its own change:

1. The rewrite in the harness, with its tests and the manual's paragraph on conversions.
2. The manifest entries at the nightly tier, under t0database's MIT licence as ftxi's BSD-2-Clause conversion carries it. That is 727 games under (b) and (i).
3. If (b), the notation adapter's change.
4. The recording, run overnight so that it overlaps no timing run.
5. Then triage of every new disagreement between the engine and an oracle, if there are any, against the rulebook. The probes saw none between the oracles that read the games to the end, but only the recording and the nightly tier compare them with the engine position by position.
6. A report with the nightly tier's result, saying what is gated.

## Rulings needed

1. **The notation parser's 647 refusals.**
   - **Recommended:** (b), the notation adapter reports the records unsupported at the two forms its parser misreads, citing "Omission" and "Castling". 647 one-line entries would record two misreadings 647 times.
2. **The 12 nested-comment files.**
   - **Recommended:** (i), leave them out with `[[excluded]]` entries. Four of five implementations refuse them. *(Corrected: the reason is the specification's "Nested comments are not supported." Fractal's records of the same games are not in the corpus.)*
3. **Fractal's 19 mislabelled records.** `to_5dpgn.py` gives 19 games a variant they were not played in.
   - **Recommended:** record it in spec §13.4 now, and decide before G2, when t0database's openings are first used (ND4), whether the converter takes the variant from ftxi's analysis, or the 19 are left out. `to_5dpgn.py` is copied code, and its output is the input to every t0database measurement so far.

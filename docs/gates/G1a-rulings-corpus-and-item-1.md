# G1a rulings on the corpus change and on item 1, 29 November 2026, and the sixth spec revision

The owner ruled on 29 November 2026 on the three questions of `G1a-corpus.md` and the one of `G1a-item-1-estimate.md`, and confirmed how the games reach the oracles. This file records the rulings, two corrections they made to those reports, and what they changed in the spec and the register.

**G1a has not passed.** The corpus change and item 1 are still to do, and pull request #2 stays open.

## The rulings

| # | Question | Ruling |
| --- | --- | --- |
| — | How ftxi's online games reach the oracles | **Confirmed as assumed:** the harness rewrites the online collection's `Variant` header as `Board`, for every source |
| 1 | The notation parser's 647 refusals | **(b):** the notation adapter reports unsupported at the two forms its parser misreads, citing "Omission" and "Castling". **The castling case is keyed on the move being a castling in the position** (an unmoved king moving two files), not on the parser's error text alone, so that it cannot hide an ordinary king move the parser refuses |
| 2 | The 12 nested-comment files | **(i):** they go out with `[[excluded]]` entries citing the notation specification at the pin, "Comments": "Nested comments are not supported." |
| 3 | Fractal's mislabelled t0database records | **Recorded in §13.4 now. Ruled now, done before G2:** each of the 69 records that stop early is replayed under the other set-ups and labelled by the one it replays under. That finds every mislabelled game, not only the 19 ftxi lists, and keeps the labels Fractal's own; ftxi's list is the cross-check. The 2 custom-position games stay out |
| 4 | Item 1's wording | **Yes:** inline for up to four timelines and from the pools beyond, with two sentences added: "No pool frees memory that a live object still uses, whichever thread ends first. Each thread's pools keep a bounded amount, counted against the engine's memory setting, as the generator's tables are." The target stays 51 or fewer, judged after item 1 |

## Two corrections

- **The specification is not silent on nesting.** `G1a-corpus.md` said the notation specification "says nothing about nesting". Its "Comments" section says, on the line after the one the report quoted: "Nested comments are not supported." The report also said the 12 games would stay in the corpus through Fractal's own records; those records are not in the corpus. Both passages are struck through and corrected in the report.
- **A handle is 16 bytes.** `G1a-item-1-estimate.md` put four inline handles at about 32 bytes. `TimelineRef` is a `std::shared_ptr<const Timeline>`, 16 bytes, so four add about 64. The report is corrected. The choice stands.

## What changed in the spec

| Section | Now says |
| --- | --- |
| §0 | The sixth revision, and where this file is |
| §3.3 item 1 | The wording as ruled: a copied position's timeline table, held inline for up to four timelines and from the pools beyond; pools that free no live memory whichever thread ends first, and keep a bounded amount counted against the engine's memory setting. The estimate, about 61 as worded before and about 41 now |
| §13.4 | t0database's games: `Data.csv` has no variant column; the converter labels every game Turn Zero; at least 19 were played under other set-ups; the relabelling ruled for before G2 |
| §14.3 | The two reports and this file |

## What changed in the register

No decision changed: 109 decisions, 68 of them committed.

- **The header** names the sixth revision.
- **Open items:**
  - Phase 1, part a: the corpus change, then item 1 as reworded.
  - The oracle corpus: the method as ruled.
  - A new item: t0database's labels, to be fixed before G2.
  - The owner's living docs need all six revisions.

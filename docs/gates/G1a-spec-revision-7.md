# The seventh spec revision, 2 December 2026, after the corpus change was recorded

The corpus change was recorded on 2 December 2026, and the nightly tier ran on it (`docs/gates/G1a-corpus-recorded.md`). Its result made statements of the spec and the register untrue: what the corpus holds, which rulesets the nightly tier gates, and what part a does next. This file records the revision that brings them up to date.

**Who made it.** A delegated agent, not the owner. On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question or consult it if you should edit the spec doc and if it says yes get that agent to do the edit." The first agent sent the corpus change's questions concluded that the spec should be revised once, at the end of the change, when the nightly tier's result was known, and gave the sentences for §0 and §3.5. The second, which finished the change, judged that the result was settled (the nightly tier passed, and its last lines name what it gates) and made the edit. The owner can reverse any of it.

**No decision changed:** 109 decisions, 68 of them committed. No ruling was made for this revision; the corpus change's own rulings are in its report.

**Its number.** The licence change of 1 December 2026 (`docs/gates/licence-2026-12-01.md`), made on `main` at the owner's request and merged into this branch the evening this revision was made, also edited the spec (§3.4, §11, §14.3) and the register (NE5). §0's list of revisions and the register's header do not count it, and this revision keeps their count, so it is the seventh in that list. The owner may prefer to number the licence change too.

**G1a has not passed.** The fix owed for the harness's running time and item 1 remain, and pull request #2 stays open.

## What changed in the spec

| Section | Now says |
| --- | --- |
| §0, the revisions | The seventh revision, on 2 December 2026, after the corpus change was recorded; where the report and this file are, and that a delegated agent made it |
| §0, gen-1 variants | Defended Pawn's set-up still rests on one image, and 15 t0database games played on it are oracle records at the nightly tier, which gates it. It said no oracle record covered it |
| §3.5, "What it covers" | The corpus grew on 2 December 2026: 727 of the 739 t0database games in ftxi's checkout at the nightly tier, read with `Board` for `Variant`; 12 excluded for nested comments; the other collection's 56 out; 768 records, 41 at the commit tier. The nightly tier gates Defended Pawn (15 records) and Two Timelines (2), followed by ftxi and Chess in 5D, beside Half Reflected and Reversed Royalty. Turn Zero stays ungated, and why. Gating Turn Zero and growing the corpus further are open. It said the nightly tier gated two rulesets, that Defended Pawn had no record, and that the corpus change was to come |
| §14.2, step 3 | 6d done and the corpus change recorded; next the fix to the harness's running time, then item 1. It said next were 6d, the corpus change and item 1 |
| §14.3 | A bullet: the corpus change's report, its eight rulings, and this revision by a delegated agent |

## What changed in the register

- **The header** names the seventh revision, made by a delegated agent.
- **Open items:**
  - Phase 1, part a: the corpus change recorded, its rulings open; next the fix owed, then item 1.
  - The oracle corpus: what is in it and gated now; Turn Zero ungated and why; how to gate it is a ruling of the report.
  - A new item: Chess in 5D's third false checkmate (KD-0173), to file upstream with R7's two.
  - The owner's living docs need all seven revisions.

## Where each number comes from

| Number | Source |
| --- | --- |
| 727 records, 12 and 56 excluded, 768 in all, 41 at the commit tier | `oracles/corpus/manifest.toml`, parsed; `harness.py verify` ("corpus: ok") |
| 15 Defended Pawn, 2 Two Timelines, 715 Turn Zero | The manifest's `board` fields (708 new Turn Zero games and 7 older records); `DISAGREEMENTS.md`, "Which rulesets each oracle replays" |
| What the nightly tier gates, and why Turn Zero does not | The last lines of `gate --tier nightly` on 2 December 2026, quoted in the report |
| Followed by ftxi and Chess in 5D | The recorded golden files: cwmtt does not set up those variants (unsupported, `variant`), and the notation parser stops at a pawn move with its source square |

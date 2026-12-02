# The ninth spec revision, 3 December 2026, after the corpus check's fix and G1a's closing report

The last change of G1a, the fix to the harness's corpus check (`docs/gates/G1a-corpus-check-time.md`, `e456f15`), and G1a's closing report (`docs/gates/G1a.md`) left the spec and the register saying that work was still to come: §14.2 still sent the coding session to the fix as its next step, and still had the allocation test of §3.3 item 6 to land; the register's first open item said the same. Two more statements were found untrue while the revision was open: §14.3 said pull request #2 stays open until G1a passes, and it was merged on 1 December; and §3.4 step 5 gave upstream as it stood on 15 November, where the closing report reviewed it again. This file records the revision that brings them up to date.

**Who made it.** A delegated agent, not the owner. On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question or consult it if you should edit the spec doc and if it says yes get that agent to do the edit." The session consulted an agent on 3 December about the closing report, about whether the spec should be revised and about whether part b may start. It judged that the spec should be revised now, and only to record what is done: §14.2 is the coding agent's brief, part b is to start from it, and as it stood it named as next a fix already made and as owed a test in CI since 28 November. Leaving it to the revision that records the owner's rulings on G1a would leave the brief wrong for as long as he is away. Later the same day, before anything was committed, the session sent the same agent two facts: `gh pr view 2` gives pull request #2 as merged, and the session had reviewed upstream as §3.4 step 5 asks at every gate. The agent judged both within the same test (a statement of what is, no decision changed, nothing the owner is asked to rule on taken as settled) and added them to this revision rather than a tenth. The owner can reverse any of it.

**No decision changed:** 109 decisions, 68 of them committed. No target, no ruled wording and no register row moved, and no ruling was made for this revision.

**Its number.** It follows the eighth in §0's list and the register's header, which do not count the licence change of 1 December (`docs/gates/G1a-spec-revision-7.md`, "Its number").

**G1a has not passed.** Its closing report ends with eleven rulings, none given.

## What changed in the spec

| Section | Before | After |
| --- | --- | --- |
| §0, the revisions | "and on 3 December 2026, after the reports on t0database's labels, on the copy check of NR8 and on item 1." The list of reports ended with the eighth revision | "and twice on 3 December 2026, after the reports on t0database's labels, on the copy check of NR8 and on item 1, and after the fix to the harness's corpus check and G1a's closing report." The list adds: "the fix to the corpus check is reported in `docs/gates/G1a-corpus-check-time.md` and G1a's work as a whole in its closing report, `docs/gates/G1a.md`, and the ninth revision, made by a delegated agent under the same instruction, in `docs/gates/G1a-spec-revision-9.md`" |
| §3.4, step 5 | Ended "Upstream was 18 commits past the pin on 15 November 2026, none of them touching engine source." | Keeps that sentence and adds: "At G1a's close, on 3 December 2026, it was 210 past it, and four copied engine files differed there: an optional deadline for exact legality (`legal.hpp`, `legal.cpp`), comments in `turngen.hpp`, and a fix to `certificate.cpp` under the reading of Q3 in which play activates a timeline, a file Fractal copies and does not build. Nothing was merged; whether and when that fix is merged is a ruling of G1a's closing report (`docs/gates/G1a.md`)." |
| §14.2, step 2 | "Done, with the two tests of §3.3 item 8 (`docs/gates/G1a-tests-owed.md`), but for the allocation test of §3.3 item 6, which lands with items 6b to 6d." | "Done, with the two tests of §3.3 item 8 (`docs/gates/G1a-tests-owed.md`) and the allocation test of §3.3 item 6: `fractal-legality --ceilings`, in CI since item 7 (`docs/gates/G1a-item-7.md`), fails if, under 50 boards, construction makes more than 4 heap allocations or the eight-turn node more than 45 (MEASUREMENTS entry 10)." |
| §14.2, step 3 | "Next: the fix to the harness's running time that the corpus change left owed (`verify` asks git about every record)." | "The fix to the harness's running time that the corpus change left owed is done too: the corpus check asks git once a pinned source, not once a record, and `verify` takes 11 s where it took 54 (`docs/gates/G1a-corpus-check-time.md`, MEASUREMENTS entry 11). Part a's closing report is `docs/gates/G1a.md`, and G1a has not passed while its rulings are open (§14.3)." |
| §14.3, G1a's first part | "Pull request #2 stays open until G1a passes." | "Pull request #2 was merged into `main` on 1 December 2026, when the licence change, whose branch was cut from it, was merged; G1a's later work went in with pull request #7 on 2 December, and the rest goes with the closing report's pull request." |
| §14.3, a new bullet | No bullet for the corpus check's fix or the closing report | After item 1's bullet: the fix asked for no ruling; the closing report sets the criterion against the reports, lists the delegated agents' decisions for the owner to confirm or reverse, reviews upstream again (§3.4), and ends with eleven rulings (whether G1a passes, seven carried from earlier reports, three new); this revision, which records only what is done |

The first bullet of §14.3 keeps its rule: "A gate with an open ruling has not passed, and its pull request stays open." It now holds for the closing report's pull request. The bullet on G1a's first part said which pull request that was in November; it now says where that one went.

## What changed in the register

| Where | Before | After |
| --- | --- | --- |
| The header | Eight revisions, the last "an eighth time on 3 December 2026 … (`docs/gates/G1a-spec-revision-8.md`)" | Adds "and a ninth time the same day, after the fix to the harness's corpus check and G1a's closing report, by a delegated agent under the same instruction (`docs/gates/G1a-spec-revision-9.md`)" |
| Open items, Phase 1 part a | "continues (spec §14.2)", the corpus change and item 1 "with its rulings open", "next the fix to the harness's running time that the corpus change left owed. G1a has not passed, and pull request #2 stays open until it does." | "has done its work (spec §14.2), and its closing report is `docs/gates/G1a.md`", the corpus change and item 1 as before, and the fix done (`docs/gates/G1a-corpus-check-time.md`); "The closing report ends with eleven rulings, among them the wording of §3.3 item 1, and lists the delegated agents' decisions for the owner to confirm or reverse. G1a has not passed, and its pull request stays open until it does." |
| Open items, mate certificates | Ended "decide in Phase 3 whether to write a Fractal-owned checker." | Adds: "Upstream has since fixed the copied checker, which could confirm a false win when play activates a timeline (Q3); the fix is not merged, and whether and when it is merged is a ruling of G1a's closing report (`docs/gates/G1a.md`)." |
| Open items, the owner's living docs | "all eight revisions" | "all nine revisions" |

"Its pull request" replaces "pull request #2" in the register because #2 is merged: `gh pr view 2`, as the session read it on 3 December, gives it as merged, `fractal-spec-revision` into `main`, at 10:29:26 UTC on 1 December. That is two seconds after the merge commit of pull request #6, the licence change (`b658ccd`), whose branch was cut from `fractal-spec-revision`'s head (`e399fb3`), so merging #6 took #2's commits into `main`. G1a's work since then went in with pull request #7 on 2 December, and the rest goes with the closing report's own pull request.

## Looked at and not changed

- **§3.3 item 1, for the owner.** Its wording waits for the closing report's ruling on it, which waits in turn for item 1's rulings on the bound, the ceiling and per-thread roots. So does §4's storage line, and NB2 in the register.
- **§3.1's removal of unused copied files at G1's close,** `certificate` among them (G1a ruling 5), and the register's open item on it. Both stand. They bear on the ruling about upstream's fix, which this revision does not answer.
- **The rulings' numbers.** The spec and the register name none of the closing report's rulings by number, so a renumbering leaves them true; §14.3, the register's open item and this file give their count, eleven.
- **The §14 table's G1a row.** The criterion is unchanged, and whether it is met is the closing report's first ruling.
- **§3.5.** It gives no running time for the harness, so the fix leaves it true. Standard and Turn Zero stay ungated, as it says; the closing report asks about each.
- **§3.6.** "the allocation target of §3.3 item 6 is asserted by test" was already true.
- **The register's other open items.** The pools' count against the memory setting and the copy check's gap each keep their words; each is a ruling of the closing report.
- **Part b.** Whether part b may start while G1a's rulings are open was asked of the same agent and is recorded in the closing report as a delegate's decision, with its conditions. It is no statement of the spec's, so nothing here records it.

## Where each figure comes from

| Figure | Source |
| --- | --- |
| The ceilings, 4 and 45, under 50 boards; in CI since item 7 | MEASUREMENTS entries 9 and 10; `docs/gates/G1a-item-7.md`, "The ceilings"; `5f31504` added the step to `.github/workflows/ci.yml` |
| `verify` 11 s, 54 s before | MEASUREMENTS entries 8 and 11; `docs/gates/G1a-corpus-check-time.md` |
| Eleven rulings: one on the gate, seven carried, three new | `docs/gates/G1a.md`, "Rulings needed" |
| Pull request #2 merged on 1 December, with the licence change | `gh pr view 2`, read by the session on 3 December; in git, `b658ccd` (pull request #6, 21:29:24 +1100 on 1 December) has `d9c807a` as its second parent, whose parent is `e399fb3`, the head of `fractal-spec-revision` |
| 210 commits past the pin; four copied engine files differing, and what each change is | `docs/gates/G1a.md`, "Upstream, reviewed again": the session's review of Temporal-5D's `main` at `2de9587` on 3 December. This agent did not read upstream |

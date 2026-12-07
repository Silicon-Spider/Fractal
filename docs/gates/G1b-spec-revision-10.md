# The tenth spec revision, 3 December 2026, after G1b's closing report

Part b of Phase 1 finished its work on `phase-1b-net` (`docs/gates/G1b.md`), and the spec and the register still described it as work to come: §14.2's steps 4 to 7 gave no word on what is done, §3.6 still had the check of relations against an independent reading "still to come, in part b", §14.3 had no bullet for part b's reports, and the register's open items said nothing of part b. This file records the revision that brings them up to date.

**Who made it.** A delegated agent, not the owner. On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question or consult it if you should edit the spec doc and if it says yes get that agent to do the edit." The session consulted an agent on 3 December about G1b's closing report, about whether the spec should be revised and about whether part c may start. It judged that the spec should be revised now, and only to record what is done: §14.2 is the coding agent's brief, part c starts from it under the closing report's ruling 11, and as it stood it gave the part just finished as if it were still to do, and §3.6 named as owed a check in CI since part b's first commit. Leaving it to the revision that records the owner's rulings would leave the brief silent for as long as he is away. The owner can reverse any of it.

**No decision changed:** 109 decisions, 68 of them committed. No target, no ruled wording and no register row moved, and no ruling of G1a's or G1b's is taken as settled: §14.2 says which reports hold the work and leaves whether each check is met to the closing report's rulings.

**Its number.** It follows the ninth in §0's list and the register's header, which do not count the licence change of 1 December (`docs/gates/G1a-spec-revision-7.md`, "Its number").

**G1b has not passed.** Its eight reports end with ninety rulings and its closing report adds its own; the owner has given none. G1a's eleven are open too.

## What changed in the spec

| Section | Before | After |
| --- | --- | --- |
| §0, the revisions | "and twice on 3 December 2026, after the reports on t0database's labels, on the copy check of NR8 and on item 1, and after the fix to the harness's corpus check and G1a's closing report." The list of reports ended with the ninth revision | "and three times on 3 December 2026, after the reports on t0database's labels, on the copy check of NR8 and on item 1, after the fix to the harness's corpus check and G1a's closing report, and after G1b's closing report." The list adds: "part b's work is reported piece by piece in eight reports and as a whole in its closing report, `docs/gates/G1b.md`, and the tenth revision, made by a delegated agent under the same instruction, in `docs/gates/G1b-spec-revision-10.md`" |
| §3.6, Fractal's own tests | "Still to come, in part b: relations equal an independent reading through movegen before anything relies on them." | "Since part b's first step, relations equal an independent reading through movegen: by two routes on seeded games in `fractal-tests`, and against Phase 0's reading on every t0database turn start in CI (`docs/gates/G1b-relations.md`)." |
| §14.2, part b's lead | "The copy check of §3.5, required before its first commit [NR8], is in place since 2 December 2026 (`docs/gates/G1a-copy-check.md`)." | The same, then: "Part b was built on a branch of its own while G1a's rulings were open, on the conditions in `docs/gates/G1a.md`. Its closing report is `docs/gates/G1b.md`, and G1b has not passed while its rulings are open (§14.3)." |
| §14.2, step 4 | The step alone | Adds: "Done (`docs/gates/G1b-relations.md`, MEASUREMENTS entry 12): it reproduces G0's relation histogram, and CI holds it to Phase 0's reading on every t0database turn start." |
| §14.2, step 5 | The step alone | Adds: "Done (`docs/gates/G1b-features.md`, `docs/gates/G1b-eval.md`, `docs/gates/G1b-evaluator.md`, `docs/gates/G1b-net-file.md`, `docs/gates/G1b-simd.md`; MEASUREMENTS entries 13 to 17). The NEON path is built and run on CI's ARM runner." |
| §14.2, step 6 | The step alone | Adds: "Done: the bootstrap net is the first entry of `NETS.md`, and the test nets are seeded fixtures (`docs/gates/G1b-eval.md`, `docs/gates/G1b-net-file.md`)." |
| §14.2, step 7 | The step alone | Adds: "Done (`docs/gates/G1b-evaluator.md`, `docs/gates/G1b-simd.md`, `docs/gates/G1b-sanitisers-symmetries.md`, `docs/gates/G1b-cost.md`; MEASUREMENTS entries 16 to 18), but for NM17's thread sanitiser on the Lazy SMP tests, which come with the search; meanwhile its job runs the per-thread pools. Whether each check is met is for the closing report's rulings." |
| §14.3, a new bullet | No bullet for part b | After G1a's closing report's bullet: part b built one piece at a time on the conditions in `docs/gates/G1a.md`, in eight reports ending with ninety rulings, the session's choices, none put to a delegate; the closing report sets the criterion against them, names those to read first and adds rulings of its own, among them whether G1b passes and whether part c may start, the second decided by a consulted agent for the owner to confirm or reverse; this revision, which records only what is done |

## What changed in the register

| Where | Before | After |
| --- | --- | --- |
| The header | Nine revisions, the last "a ninth time the same day … (`docs/gates/G1a-spec-revision-9.md`)" | Adds "and a tenth time the same day, after G1b's closing report, by a delegated agent under the same instruction (`docs/gates/G1b-spec-revision-10.md`)" |
| Open items, a new bullet after part a's | Nothing on part b | "Phase 1, part b has done its work (spec §14.2) on a branch of its own, begun while G1a's rulings were open on the conditions in `docs/gates/G1a.md`, and its closing report is `docs/gates/G1b.md`. Its eight reports end with ninety rulings, none given; NM17's thread sanitiser on the Lazy SMP tests waits for the search. The closing report adds rulings of its own and a delegated agent's decision on whether part c may start, for the owner to confirm or reverse. G1b has not passed, and part b's pull request waits for G1a's." |
| Open items, the owner's living docs | "all nine revisions" | "all ten revisions" |

## Looked at and not changed

- **§3.3 items 2, 3 and 4.** Part b built items 2 and 3 and item 4's first step, the source over the unchanged API; item 4's second step, a scan inside the rules engine, changes copied code and is not done. The items keep their words, and no "done" is written into them: whether the record was built as §8.2 words it turns on open rulings (`G1b-evaluator.md`, rulings 3 and 4). §14.2 now says where the work is.
- **§3.3's order of work,** "then 2 and 3 with the net plumbing; then 4". §14.2 and part b took the relation-fact source first. The order may mean item 4's second step. Which is meant is the owner's to say.
- **Sentences part b's reports propose or find short:** two for §7.3 (`G1b-relations.md`, ruling 4) and its "depend only on that board" (`G1b-evaluator.md`, ruling 2); what a defence is under Q19's alternative (`G1b-relations.md`, ruling 3); "behind is decided before rounding" for §7.4 (`G1b-features.md`, ruling 2); §8's "about 10 MB", which is 10.30 MB (`G1b-net-file.md`, ruling 16); §8.2's royal flags in the record and its on-board sum "rescanned from the board itself" (`G1b-evaluator.md`, rulings 3 and 4); §8.4's VNNI path (`G1b-simd.md`, ruling 4); what §10's feature-set hash covers (`G1b-net-file.md`, ruling 9). Each is a ruling.
- **§7 and §8 as a whole.** Nothing in them is rewritten to match what was built, even where a report proposes a sentence. Those are the owner's.
- **§8.5's "G1b first records microseconds per evaluation by bucket."** Done (MEASUREMENTS entry 18), and §14.2 step 7 says so. §8.5 is the design and keeps its words.
- **§3.4 step 5.** Upstream is where it was at G1a's close (`G1b.md`, "What part b found"), so the step is still true.
- **§11's "AVX-512 is checked on the desktop".** CI's x86 runners also had AVX-512 and ran that path (`G1b-simd.md`, "NEON"); the sentence is still true.
- **§0's "Phase 1, optimise and build, is under way".** Still true; the list after it now names part b's closing report.
- **§12.1 and the §14 table's G1b row.** The criterion is unchanged, and whether it is met is the closing report's ruling.
- **Part c.** Whether part c may start while both gates' rulings are open was asked of the same agent and is the closing report's ruling 11, a delegate's decision with its conditions. It is no statement of the spec's, so nothing here records it, as the ninth revision did not record part b's start.
- **The register's rows and its other open items.** None moved. The open items on the turn generator's pool, the copy check's gap and the generator budget keep their words; part c is where each is next met.

## Where each figure comes from

| Figure | Source |
| --- | --- |
| Ninety rulings in eight reports: 4, 12, 20, 13, 17, 10, 6 and 8 | Each report's "Rulings needed", counted by this agent |
| MEASUREMENTS entries by step: 12 the relation source; 13 and 14 the feature index and the bound of 250; 15 the evaluation from scratch; 16 the evaluator; 17 the kernel paths; 18 the cost | `docs/MEASUREMENTS.md`, entries 12 to 18 |
| The relation source reproduces G0's histogram | `G1b-relations.md`, "Result"; MEASUREMENTS entry 12 |
| Relations by two routes in `fractal-tests`; against Phase 0's reading in CI | `G1b-relations.md`, "Tests"; `.github/workflows/ci.yml`, the step that holds the relation-fact source on every t0database turn start, in the Linux, Windows, ARM and address-sanitiser jobs |
| NEON built and run on CI's ARM runner | `G1b-simd.md`, "NEON": run 47083587362 on `479eef2` |
| NM17's thread job runs the per-thread pools, and the Lazy SMP tests wait for the search | `G1b-sanitisers-symmetries.md`, "NM17" and ruling 6 |
| Part b built on the conditions in `G1a.md` | `G1a.md`, "Part b begun with G1a open"; `G1b.md`, "The conditions part b was started under" |
| Upstream unchanged since G1a's close | `G1b.md`, "What part b found": the session's review. This agent did not read upstream |

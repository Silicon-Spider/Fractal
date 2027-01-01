# G1a: the rules engine, closing report

Part a of Phase 1 (spec §14.2): the safety net of §3.5 and §3.6 first, then the review checklist of §3.3 one item at a time, from 17 November to 3 December 2026. Each change has its own report under `docs/gates/`; this one sets the gate's criterion against them and lists what is left for the owner.

**Result.** Each of the five clauses of G1a's criterion (spec §14) is met on the evidence below. The gate has not passed: rulings are open, seven carried from earlier reports and three new, and a gate with an open ruling has not passed (spec §14.3). Its pull request stays open until the owner rules.

- **The rules engine is faster and gives the same answers.** On t0database's turn starts under 50 boards, a node that builds a turn generator and takes eight turns went from 519 heap allocations to 41, and from 52.0 µs to 22.0 µs by two measurements fifteen days apart, the first on a busier machine. Both pins of `tests/test_legality.cpp` are the values recorded on 22 November.
- **The oracle corpus went from 41 records to 768,** and the nightly tier gates four rulesets where it gated two.
- **The owner was away from 2 December,** and told the session to put its questions to a spawned agent. 27 of the rulings the reports asked for were decided that way. Each is recorded as a delegate's in its report and listed below for the owner to confirm or reverse.

## The criterion, clause by clause

| Clause (spec §14, G1a) | Met? | Evidence |
| --- | --- | --- |
| NM1 holds after every item, with the commit tier in CI and nightly on the desktop | Yes | Every report's checks table gives both suites and the commit tier after its change, and every one but the tests owed, which changed no copied code, the nightly tier too ("What was done", below). CI's `gate (commit tier)` job runs `verify`, the selftest and the commit tier on every push; the run on `e456f15` passed in all five jobs (run 46911494150) |
| Every pin is unchanged or re-recorded on purpose | Yes | "The pins", below |
| The two tests of §3.3 item 8 pass, and fail with their faults planted | Yes | `docs/gates/G1a-tests-owed.md`: check status read in place against the line scan at 65 to 256 timelines, and with Q8 or Q20 off its default (`71d47bc`). Each fails with its fault planted, and nothing else in either suite did |
| The allocation target of §3.3 item 6 is met, or its measured figures and a proposed target are ruled on | Yes, met | Construction 2.15 against 18; the eight-turn node 40.82 against 51 (MEASUREMENTS entry 9). `fractal-legality --ceilings` holds them at 4 and 45 in both engine jobs of CI, Linux (g++ and clang) and Windows |
| Speed is recorded after each item | Yes | MEASUREMENTS entries 3 to 6 and 9, one for each change to the engine, with item 6d's times in entry 7; entries 8, 10 and 11 for the harness and the records |

## What was done

| Change | Commits | Report | Measured |
| --- | --- | --- | --- |
| The safety net: five oracle checkouts, the CI job, the pins and the inventories | `d2a94dd` to `e715b95` | `G1a-rules-review.md` | |
| Item 8, the set scan; item 6a, construction without building boards; two savings per turn | `ea9419e` to `2604d61` | `G1a-rules-review.md` | Entry 3 |
| ftxi's pin to v0.5.2 (G1a ruling 2) | `ee15da6` | `G1a-ftxi-pin.md` | |
| The tests owed: the C API's game calls, the turn state, the two tests of item 8 | `33779c1`, `71d47bc` | `G1a-tests-owed.md` | |
| Item 7, first step: move buffers reserved once and reused | `5f31504` | `G1a-item-7.md` | Entry 4 |
| Item 6b, three steps: the generator's working memory kept, its tables from a per-thread pool | `e51fd6f` to `1717a8a` | `G1a-item-6b.md` | Entries 5 and 7 |
| Item 6d: the realised state moved into the record | `407d5be`, `eb74faa` | `G1a-item-6d.md` | Entries 6 and 7 |
| The corpus change: 727 of t0database's games in the oracle corpus | `26cfb00` | `G1a-corpus.md`, `G1a-corpus-recorded.md` | Entry 8 |
| Item 1, three steps: the timeline table inline, then handles from per-thread pools | `e4da92f`, `e28c1dd`, `84eadb7` | `G1a-item-1-estimate.md`, `G1a-item-1.md` | Entry 9 |
| t0database's games labelled by the set-up they replay under | `5ced461` | `G1a-t0database-labels.md` | Entry 10 |
| The copy check for the engines the harness doesn't pin (NR8) | `041b0b8` | `G1a-copy-check.md` | |
| The corpus check asks git once a source | `e456f15` | `G1a-corpus-check-time.md` | Entry 11 |

- **Merged so far:** the work up to item 6d and the corpus proposal is in `main`. Pull requests 3 and 4 took the first part into `fractal-spec-revision`, the branch of pull request #2. That branch reached `main` on 1 December with the licence change (pull request #6), whose branch was cut from it, and GitHub records #2 as merged then. Pull request #7 took the rest, to item 6d and the corpus proposal, on 2 December. The last five rows are on `phase-1a-rules` and go in with this report's pull request.
- **Spec revisions made on the way:** the second to the ninth. The second and the fourth to sixth record the owner's rulings on G1a's reports, and the third his rulings on the ideas pass of 27 November. The seventh, eighth and ninth were made by a delegate (`G1a-spec-revision-7.md`, `G1a-spec-revision-8.md`, `G1a-spec-revision-9.md`). The licence change of 1 December, made at the owner's request, is not numbered.
- **Of the checklist,** items 8, 6 (6a, 6b, 6d) and 1 are done, and item 7's first step. G0's review folded item 7's later steps into item 6 (`G0.md`), and 6b's per-thread pool is where they landed. Items 2, 3 and 4 are part b's (§3.3, "Order of work"), and item 5 is a decision to change nothing.

## The figures

t0database's turn starts under 50 boards (19,410 positions), a node that builds a turn generator and takes up to eight turns:

| State of the engine | Construction, heap allocations | The node, heap allocations | The node, ns |
| --- | ---: | ---: | ---: |
| As copied | 181 | 518.8 | 51,975 |
| After items 8 and 6a and the two savings (entry 3) | 36.9 | 318.2 | 28,268 |
| After item 7's first step (entry 4) | 18.24 | 286.4 | 26,462 |
| After item 6b (entry 5) | 3.15 | 107.4 | 22,917 |
| After item 6d (entry 6; the time is entry 9's "before") | 3.15 | 87.88 | 23,016 |
| After item 1 (entry 9) | 2.15 | 40.82 | 21,959 |

- **The allocation counts are exact:** the program's own count, the same on every run and machine.
- **The times are each entry's own,** taken days apart on a desktop whose load differed. Within an entry the before and after are a clean pair; down the column they are not. Entry 3's machine was 10.5% busy, for one.
- **Check status and the submission test's scan** (item 8), on human positions under 50 boards: 1.6 µs to 0.15-0.3 µs, and 2.5 µs to 0.3-0.6 µs.
- **Legality by second routes** (`fractal-legality --verify`) agreed on all 22,761 turn starts after each of items 7, 6b, 6d and 1. On the records as now labelled it agrees on all 23,308 (entry 10), and CI runs it on every push.

## The pins

| Pin | Through G1a |
| --- | --- |
| The two hashes of `tests/test_legality.cpp` (the generator's output and node counts; the check verdicts) | Unchanged since they were recorded from the engine as copied (`badc73c`, 22 November): 255262815562744191 and 12584223856404732645, with their counts |
| `engine/tests/test_detectors.cpp` | Not touched since the copy |
| The test inventories (`tools/inventory/`) | The copied suite's is as first recorded: 29 suites, every count the same. Fractal's own was recorded again in seven commits, each one adding tests (the tests owed, item 6b, item 1): it grew from 1 suite to 6, and no count went down |
| ftxi's pin (`oracles/oracles.lock.toml`) | Moved once, to v0.5.2, on G1a ruling 2 (`ee15da6`) |
| The golden files, their `MANIFEST` and `DISAGREEMENTS.md` | Recorded twice by `golden --write`: for ftxi's new pin (`ee15da6`) and for the corpus change (`26cfb00`) |
| The known divergences | Changed in the same two commits. With ftxi's pin, 151 entries that no longer occur were retired and 2 added: 167 entries to 18. With the corpus, KD-0051 was withdrawn and KD-0173 added, citing rulebook C5: still 18 |
| The engine baseline (`oracles/engine-baseline.json`), the rulebook (`docs/rules/`), `oracles/gate.toml` | Not touched |

## What the nightly tier gates now

| Ruleset | At the start of G1a | Now |
| --- | --- | --- |
| Standard - Half Reflected | Gated: 1 record, 21 positions | The same |
| Standard - Reversed Royalty | Gated: 1 record, 122 positions | The same |
| Standard - Defended Pawn | No record | Gated: 15 records, 510 positions |
| Standard - Two Timelines | No record | Gated: 2 records, 63 positions |
| Standard - Turn Zero (gen 1's set-up) | Not gated: 7 records | Not gated: 715 records, and one of them, `cwmtt/tesseractMageOChicken`, is followed by cwmtt alone (`G1a-corpus-recorded.md`) |
| Standard (gen 1's set-up) | Not gated: the engine cannot read `ftxi/softmate` | The same |
| The other eight | Not gated | The same, each for the reason the tier prints |

- **Every record is still compared.** A ruleset is gated only when at least two oracles answer for each of its records (H47), but a disagreement on any record is a finding whether its ruleset is gated or not. On `e456f15` the tier passes over all 768 records, and the engine declines none of the 41 records of its baseline.
- **The release tier is not used** (spec §3.5): it fails on 17 findings inherited from Temporal-5D's recordings.
- **The harness's times** are back where they were before the corpus grew: the commit tier 30 s (33 s before), the selftest 449 s (459 s), and `verify` 11 s, which was not timed before. The nightly tier takes 27 minutes, which is the oracles' work over 768 records (entry 11).

## What part a leaves

Not done in part a, each with where it goes:

| Left | Why | Where it goes |
| --- | --- | --- |
| Non-atomic handles (§3.3 item 1, its last step) | The spec does it only if count updates are 3% or more of node time after pooling [NB2]. No profile was taken | Ruling 8 |
| Per-thread roots (§3.3 item 1, its first step) | There is no search to own a root | With the search (part c) |
| The pools' kept bytes counted against the engine's memory setting (items 1 and 6), and the handle pools' bound of 1 MiB, 99% used in the deepest case, looked at again | The memory setting comes with the search | With the search (part c) |
| A ThreadSanitizer run of the pools | NM17 | G1b |
| Allocation-failure injection through the engine, which G0 named for item 1 | Owed with the search (`G1a-item-1.md`, ruling 5); the table's own failure path is tested | Ruling 10 |
| Standard - Turn Zero gated | One commit-tier record, `cwmtt/tesseractMageOChicken`, is followed by cwmtt alone | Ruling 2 |
| Standard gated | One of its 17 records, `ftxi/softmate`, holds a parenthesised variation, which the notation does not define. The engine refuses it, rightly (KD-0047, KD-0048), and a ruleset with a record the engine refuses is not gated. Recorded in the first part's report, never put as a ruling | Ruling 9 |
| The 28 t0database records that still stop early | They replay to the end under none of the six set-ups tried (`G1a-t0database-labels.md`) | Refused by whatever reads them, never edited (`data/t0database/README.md`) |
| The commits of ftxi and Kairos the ideas pass of 1 December opened | Neither copy check holds them: the harness pins other commits of both, and `tools/copy_check.toml` may not name the harness's engines | Ruling 7 |
| Growing the corpus further from t0database | 12 of its 739 games are out, their comments nesting; the 56 of ftxi's other collection, which are not t0database's, stay out for want of a licence (`G1a-corpus-recorded.md`) | An open item of §3.5 and the register (NR6); nothing is proposed here |
| Upstream's fix to `certificate.cpp` | Fractal copies the file and does not build it ("Upstream, reviewed again", below) | Ruling 11 |
| `corpus.feed` reads one record a run of git | About 10 seconds of a 27-minute tier | Left |

## Upstream, reviewed again

Spec §3.4 step 5 has upstream reviewed at every gate. The first part's report did it on 22 November; this is 3 December.

- **Temporal-5D's `main` is 210 commits past the pin** (`2de9587`), where it was 18. 35 of the 221 copied files differ there: four of the engine's, 14 tests and 17 of the harness's. Nothing under `engine/tools` changed, and the five oracle pins are the same commits there as at the pin.
- **The four engine files are the three branches the first review saw unmerged,** now merged. Their diffs were read: 95 lines added and 5 removed.

| File | What changed upstream | For Fractal |
| --- | --- | --- |
| `legal.hpp`, `legal.cpp` | The exact-legality classifier takes an optional wall-clock deadline, none by default, and counts the root searches it does not start past one | Not a rules fix, and no answer changes without a deadline. Nothing to merge: Fractal's search never calls per-move exact legality |
| `turngen.hpp` | Comments only: a generator whose `next()` threw promises nothing but its destruction | No code. The note belongs with the search's allocation-failure tests (ruling 10) |
| `certificate.cpp` | A fix. Under Q3's play activation the checker's listing keeps one successor per action key, so it could miss a defence, and a false Win(3) was confirmed. It now answers Undecided unless the listing's distinct results are every distinct successor | The one fix. Fractal copies the file but does not build it: it needs the prover, which was not copied (§3.2). `play_activates` is off by default. Ruling 11 |

- **The tests and the harness files** were read by name and commit subject, as on 22 November. `test_zobrist.cpp`, `test_turngen.cpp` and `test_alloc.cpp` gain tests. The harness's changes are the ones the first review listed: Kairos's parse mode, and the two-oracle bar counted by lineage. Neither matters while Kairos is never built here.
- **One of those commits bears on ruling 2:** by its subject, `f9bd436` of 8 November drafts bug reports on three gaps in the oracles' notation readers, ftxi's signed timeline labels among them. That is the report ruling 2's option (a) would file.
- **Nothing was merged.**

## Decisions a delegate made, for the owner to confirm or reverse

On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question". Everything dated from then was decided that way. Each report lists its decisions; this is the whole set.

| Report | Decided by a delegate |
| --- | --- |
| `G1a-corpus-recorded.md` | Rulings 1 (the two edited copied tests), 2 (KD-0051 withdrawn), 3 (KD-0173), 4 (the 56 exclusions), 5 (`Ke1g1` left uncaught), 6 (the evening recording) and 8 (the seventh revision) |
| `G1a-item-1.md` | Rulings 1 (the bound as built: `bound()` kept and `bound()` waiting a thread), 2's first part (the count against the memory setting owed with the search), 4 (the bound stays 1 MiB), 5's first part (the ThreadSanitizer run deferred to G1b), 7 (per-thread roots wait for the search) and 9 (the copied memory estimate left as copied) |
| `G1a-t0database-labels.md` | Rulings 1 (game 115 as Standard), 2 (the 18 relabelled games supply no starts until G2 rules), 3 (the split's column recorded again), 4 (which records measurements use), 5 (46 records stop early, not 69) and 6 (the eighth revision) |
| `G1a-copy-check.md` | Rulings 1 (the two waivers for Temporal-5D's M9 stream), 2 (MD5's table waived), 3 (three helpers rewritten), 4's first part (the pins for the pass of 27 November), 5 (the harness left out of the new check), 6 (the thresholds), 7 (`AGENTS.md` and the CI job) and 8 (the eighth revision again) |
| This report | No numbered ruling. The agent consulted on 3 December made the ninth revision (`G1a-spec-revision-9.md`), and let part b's step 4 begin on a branch of its own while these rulings are open, with this report's pull request opened for the owner to merge (below) |

Three to read first:

- **Item 1 against the wording ruled on 29 November** (`G1a-item-1.md`, ruling 7 and the code delegate's decision 3). This is the plainest departure from a text the owner ruled, in two sentences of §3.3 item 1:
  - "First each search thread builds its own root." Item 1 was built without roots, and the delegate held that they come with the search.
  - "A board, a timeline or a table goes back to a pool on whichever thread releases it." As built, a board, a timeline or a chunk list goes back to its maker's pool, and only a table to the releasing thread's. Whether that departs depends on how the sentence is read.
  - Ruling 6 carries the wording that matches what was built.
- **The three spec revisions,** the seventh, the eighth and the ninth: each is recorded line by line in its own file, for reversing in part or whole.
- **Part b begun with G1a open** (this report). §14.3 keeps a gate with an open ruling from passing, and its pull request open; it does not hold the next part back, and P7 holds back only training. So part b's step 4, the relation-fact source, may start on a branch of its own, and this report's pull request is opened for the owner to merge, never by an agent. The conditions: part b changes no copied file while these rulings are open, and its step 4 reads the rules engine only through the unchanged movegen API, as §3.3 item 4 says; nothing in it rests on an open ruling, and nothing from the ideas pass of 1 December goes into it (ruling 7); whatever the rulings ask of part a is done on `phase-1a-rules`, and part b's branch takes it by merge, its own pull request waiting until this one has merged; nothing trains, so the bootstrap net stays hand-set (NN8) and the fitted material net of `gen-1-start-2026-12-02.md` is not built.

## Rulings needed

Rulings 2 to 7 and 10 are open in earlier reports and collected here; nobody has answered them. (Ruling 7 was answered on 1 January 2027.) Rulings 8, 9 and 11 are new. The delegate's decisions above are for confirming or reversing and are not repeated.

1. **Whether G1a passes.** The five clauses of the criterion are met. **Recommended:** it passes once rulings 2 to 11 are given and the delegates' decisions are confirmed or reversed.
2. **How Turn Zero is gated** (`G1a-corpus-recorded.md`, ruling 7). One commit-tier record, `cwmtt/tesseractMageOChicken`, keeps its 715 records ungated: ftxi stops at a timeline written with `+`, and Chess in 5D at action 25.
   - (a) Ask ftxi's author to read `(+1T10)`.
   - (b) Look into why Chess in 5D stops.
   - (c) Leave it ungated.
   - **Recommended:** (c) now, and (a).
3. **The 64-handle ceiling** (`G1a-item-1.md`, ruling 3). A timeline table of more than 64 timelines, or a chunk list of more than 64 chunks, takes its block from the heap. No measured position passes 13 timelines. **Recommended:** accept.
4. **The rewritten test** (`G1a-item-1.md`, ruling 6). The old tail of `pool_positions_made_on_threads_that_end_are_read_and_released_elsewhere` asserted blocks waiting at bound 0, which was the defect the review found. No delegate's list names the rewrite, so it is put here as open. **Recommended:** confirm it as a correction, not a weakened check.
5. **Whether the register's open item on the count against the memory setting names the handle pools too** (`G1a-item-1.md`, ruling 2, second part). **Recommended:** yes.
6. **The wording of §3.3 item 1** (`G1a-item-1.md`, ruling 8): the revision that report proposes, to apply once the bound, the ceiling and the roots are ruled. **Recommended:** apply it.
7. **Ruled by the owner on 1 January 2027: (a),** for the commits opened on 31 December as well ([search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md), ruling 4). As it was asked: **The commits the ideas pass of 1 December opened** on ftxi's and Kairos's branches (`G1a-copy-check.md`, ruling 4, second part): Kairos `main` at `5081bb2` and `sprt` at `49beeef`; ftxi `playground` at `eb2b6bd` and `ce142ff`. Neither copy check holds them. Nothing from that pass is in the code.
   - (a) The harness's own copy check reads them as well as its pins: a change under `oracles/`.
   - (b) A waiver in `oracles/gate.toml` lets `tools/copy_check.py` name them.
   - (c) The gap stays, recorded, and part c's search code, where that pass's ideas land, is written from the notes alone, as it must be anyway.
   - **Recommended:** (a), before part c's first commit: that pass's ideas are for the search, and (a) keeps the harness's engines named only inside the harness. The copy check's report gave no recommendation.
8. **Non-atomic handles** (§3.3 item 1, NB2): when the profile is taken that decides them.
   - (a) Now, on the generator's node.
   - (b) With the search, on its node.
   - **Recommended:** (b). The 3% is of node time, and the search's node will hold the evaluation as well, so a share measured now would overstate it.
9. **Standard is not gated,** for one record that is not valid notation (`ftxi/softmate`). It is a gen-1 set-up.
   - (a) Leave it: every Standard record is still compared, and the tier passes on them.
   - (b) Have it looked into what else stands between Standard and gating, with the record's place in the corpus put to the owner first. Taking a record out is not a session's to do.
   - **Recommended:** (a) for G1a, and (b) before G2 if the owner wants Standard gated for gen 1. The tier prints only the first reason a ruleset is not gated, so whether anything else stands in Standard's way is not known.
10. **Allocation-failure injection through the engine, deferred to the search** (`G1a-item-1.md`, ruling 5, second part). G0 named it for item 1. The report defers it, and no delegate's list names the deferral, so it is put here as open. The timeline table's own failure path is tested. **Recommended:** accept; the owner may pull it forward.
11. **Upstream's fix to `certificate.cpp`** ("Upstream, reviewed again"). The file is copied and not built here, so a merge could not be compiled or tested. Spec §3.1 (G1a ruling 5) removes `certificate` in one recorded change when G1 closes, if nothing uses it by then, and G1 closes before Phase 3.
   - (a) Merge it by hand now, as a recorded change to copied code that nothing exercises.
   - (b) Merge it only if the module is kept past G1's close because something builds it by then.
   - (c) Record it only: the register's open item on mate certificates now carries the fix, for whoever writes Phase 3's checker.
   - **Recommended:** (c), and (b) if the module is kept. As things stand the file goes at G1's close, before anything could use the fix.

**The owner's own to do,** from rulings already given:

- Switch on branch protection for `main` (G1a ruling 6).
- File the Half Reflected question with ftxi's author (KD-0171, KD-0172; ruling of 28 November).
- File Chess in 5D's three false checkmates with its authors (R7's two and KD-0173).
- Supply `fuzz_check.cpp` for comparison with the two tests of §3.3 item 8 (G1a ruling 1). It is not in the tree.
- Bring the living docs up to the revisions made in the repository.

**Smaller asks, outside the numbered rulings:** whether the licence change is numbered as a revision (`G1a-spec-revision-7.md`); "AGPL-3.0-only" or "-or-later" (`licence-2026-12-01.md`, ruling 2). Nothing waits on either.

**Proposals waiting that are not G1a's:** `test-before-merge-2026-12-02.md` (five rulings), `gen-1-start-2026-12-02.md` (four) and `ideas-2026-12-01.md` (five). None is answered, and none is needed for G1a.

## Corrections made with this report

- **`G1a-t0database-labels.md`, ruling 4** said `--as-source` writes "the records of entries 1 to 8" and gave the relabelling's entry as 9. They are entries 1 to 9 and entry 10, as the rest of that report and `docs/MEASUREMENTS.md` have it. Corrected.
- **`G1a-copy-check.md`** gave 141 source files where its checks table gives 147. Both were right for their trees: 141 when the tool was first run, 147 with item 1's five files and the labels tool. The report now says so.
- **Two figures that differ on purpose,** left as they are: 69 records that stop early in the ruling of 29 November against 46 since the labels report (the ruling's record keeps its words); and the pool's nested case at about 7.8 MB in the ruling of 29 November, an estimate, against 2.9 MB measured (MEASUREMENTS entry 7).
- **The ninth revision** (`G1a-spec-revision-9.md`), made by the agent consulted on 3 December, records what is done and nothing more: §14.2 step 2 has the allocation test in CI since item 7, step 3 the corpus check's fix done and this report as part a's close, §14.3 a bullet for both, §3.4 step 5 this report's upstream review, §0 and the register's header the ninth revision, the register's first open item the same as step 3, and its open item on mate certificates upstream's fix, unmerged, with ruling 11 open. No decision, target or wording the owner ruled changed; §3.3 item 1 waits for ruling 6.
- **Pull request #2:** §14.3 said it stays open until G1a passes; it was merged on 1 December with the licence change, and the ninth revision says so, with G1a's later work going in with pull request #7 and this report's pull request.

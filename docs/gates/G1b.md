# G1b: the net, closing report

Part b of Phase 1 (spec §14.2, steps 4 to 7): the relation-fact source, the net's inputs, the evaluation and its integer pipeline on four instruction sets, the net file, the bootstrap net and the test nets, and the checks of §12.1 that go with them. It was built on 3 December 2026 on `phase-1b-net`, one piece at a time, each with its own report under `docs/gates/`. This report sets the gate's criterion against them and lists what is left for the owner.

**Result.** Five of the six checks of G1b's criterion (spec §14) are met on the evidence below, and the sixth, NM17, as far as part b can: its thread sanitiser is to run on the Lazy SMP tests, which come with the search. The gate has not passed: every choice the spec left open was made in the building and is listed in its report as a ruling, 90 in all, and a gate with an open ruling has not passed (spec §14.3). G1a's rulings are open too, and part b has no pull request until G1a's has merged.

- **Fractal has an evaluator.** A turn start is scored by a net in 11.1 µs under 50 boards, in integers, and to the same bits on scalar, AVX2, AVX-512 and NEON.
- **It is held to a reference on every human position.** The fast path equals the evaluation from scratch on all 23,308 t0database turn starts, on every push, and the evaluation from scratch equals a second evaluator written in its test on 823 positions with four nets.
- **The inputs are the spec's, counted:** 68,304 live relation rows, 18,072 for gen 1, read from the rules engine and from no table.
- **The attack channel is 84% of an evaluation.** The spec calls it the risk and has G1c judge it. The figures are in "What part b found".
- **No copied file changed,** as the condition for starting part b required. The copied suite, both pins and the allocation ceilings are as G1a left them.
- **Nothing was put to a delegate while it was built.** The 90 rulings are the session's choices, each with its alternative and a recommendation, and none is yet anyone's decision but the session's. None stopped the work: each was a choice the spec left to the building, and each can be changed where it stands. At the close one agent was consulted under the owner's standing instruction of 2 December: it decided ruling 11, whether part c may start, and made the tenth spec revision, both for the owner to confirm or reverse.

## The criterion, clause by clause

G1b: "NM2, NM4, NM14, NM17, NM18; microseconds per evaluation recorded, with the attack channel's cost for attacks alone and with defences [NM6]."

| Check | Met? | Evidence |
| --- | --- | --- |
| NM2: incremental board records and relation sums equal a from-scratch rebuild at every node, with the test nets | Yes | `G1b-evaluator.md`. Every field equal on 1,478 nodes of synthetic trees in search order, with three nets, caches of 1 to 16,384 records, forced collisions and shuffled orders; and on every t0database turn start, held in CI |
| NM4: one eval checksum on every SIMD target, over a fixed position set covering every variant, stack and role, with the bootstrap net, the current net and the test nets; a position and its colour swap give the same eval | Yes | `G1b-simd.md`. Three checksums, one a net (the bootstrap net and test nets 1 and 2), the same on scalar, AVX2, AVX-512 and NEON, on Windows and Linux, x86 and ARM, with gcc and clang. The pinned set holds nine set-ups, gen 1's four among them, every stack and every role. A further case, new with this report, runs all sixteen of the engine's set-ups through every path with the same three nets, held to the evaluation from scratch, with three checksums of its own (ruling 9). It ran on the desktop's three paths before this report's commit; CI holds it on the others from that commit on. The bootstrap net is the current net |
| NM14: seeded random nets of the full shape with every weight non-zero, built to reach every clipping bound | Yes | `G1b-eval.md`. `test_net(seed)`; every clip meets both bounds and a pooled sum passes 8,191 in the tests |
| NM17: sanitiser builds in CI, address and undefined behaviour on every push, thread on the Lazy SMP tests | In part: all that part b can (ruling 12) | `G1b-sanitisers-symmetries.md`. Two jobs, green. The thread job runs the per-thread pools G1a left owed; the Lazy SMP tests are part c's, with the search |
| NM18: a position's colour swap and its file mirror give the same move counts, check status and legal-turn counts | Yes | The same report, on the 812 turn starts of the random games: moves and check status on all of them, legal-turn counts on those that count within 10,000 nodes (253 do not under the mirror). Both hold under the default rules; the mirror also under four alternatives, and the swap under three of them |
| NM6 at G1b: microseconds an evaluation, with the attack channel's cost for attacks alone and with defences | Yes | `G1b-cost.md`, MEASUREMENTS entry 18 |

## What was done

| Piece | Commits | Report | Measured |
| --- | --- | --- | --- |
| Step 4: the relation-fact source over the unchanged movegen API | `86f1a27` | `G1b-relations.md` | Entry 12 |
| Step 5: the feature index, with the live-row map read from movegen | `3c4c76d` | `G1b-features.md` | Entry 13 |
| Step 5: live relations a board and view, counted against the bound of 250 | `359458c` | None: the entry is its record | Entry 14 |
| Steps 5 and 6: the net in memory, the evaluation from scratch, the bootstrap net and the test nets | `63a9264` | `G1b-eval.md` | Entry 15 |
| Step 5: board records, the content cache | `f5e903e` | `G1b-evaluator.md` | Entry 16 |
| Step 5: the net file, and `NETS.md` | `fb4ffa5` | `G1b-net-file.md` | |
| Step 5: the kernels on four paths | `479eef2`, `54f8796` | `G1b-simd.md` | Entry 17 |
| Step 7: sanitiser builds, the rules symmetries | `f023a27`, `c39bcdd`, `1974e07` | `G1b-sanitisers-symmetries.md` | |
| Step 7: the cost of an evaluation | `839bcb4` | `G1b-cost.md` | Entry 18 |

- **How each piece was made.** The session wrote the design. One delegated agent built it and planted faults in it. The session then read the code, planted the faults again, ran every check, added a check on real games where one could be had, and wrote the report.
- **Faults planted and caught, piece by piece:** 20, 22, 50, 28, 25, 53, 9 and 5: 212 in all, each planted alone and each shown to fail a test.
- **Part b added about 17,500 lines in 36 files outside `docs/`,** in `include/fractal/`, `src/`, `tests/` and `tools/`, with `CMakeLists.txt`, CI's workflow and `NETS.md`. Fractal's suite went from 54 cases to 211.
- **CI went from five jobs to eight:** an ARM job, and two sanitiser jobs.
- **No other engine was opened for any of it.** The copy check passed at every commit. Once it stopped new code, in two places of the cost tool that resembled files nobody had read; both were written again, with no waiver.

## The conditions part b was started under

A delegate let part b start while G1a's rulings were open, on four conditions (`docs/gates/G1a.md`). Each was kept.

| Condition | Kept? |
| --- | --- |
| No copied file changes | Yes: nothing under `engine/`, `oracles/`, `data/` or `docs/rules/` differs from `ad4d0ba` |
| Nothing rests on an open ruling of G1a's | Yes: nothing from the ideas pass of 1 December is in it, and nothing assumes the 64-handle ceiling, the pools' bound or a memory setting |
| Part a's follow-ups stay on `phase-1a-rules`; part b's pull request waits for G1a's | Yes: `phase-1b-net` has no pull request |
| Nothing trains | Yes: the bootstrap net is hand-set, and the test nets are random |

## What part b found

- **The attack channel costs more than the figure at which Kairos dropped its own.** Under 50 boards it is 9.3 µs with defences and 4.2 µs with attacks alone, against about 3 µs there. More than half of an evaluation is reading relations through the move generator. `G1b-cost.md` lists three ways down, none taken: a scan inside the rules engine (§3.3 item 4's second step, which changes copied code); arm NX4; and not building the defences onto history boards, which are half the facts and are then dropped.
- **§7.3's "a head's same-board relations depend only on that board" holds within one ruleset and not across rulesets,** and needs one care for en passant (`G1b-evaluator.md`). The cache is built that way.
- **The spec's counts all come out of the engine:** every row count of §7.3, the Δt buckets and the relation totals of G0 exactly, and §8's parameter counts to the precision it gives them, 3.1M and 9.8M.
- **The file mirror held exactly wherever it was tried,** under five rule sets, castling included, so NL9 may train on mirrored positions. The colour swap is exact under the default rules, as claimed, and not under Q8's alternative.
- **The copied rules engine runs on ARM and under three sanitisers** with nothing found in it. The sanitisers' one finding was a leak in Fractal's own test.
- **Human play never reaches the bound of 250 relations a board:** the most is 168.
- **69% of human turn starts fall in the first output stack** and 45 positions in all in the fifth.
- **Upstream is where it was at G1a's close** (spec §3.4 step 5): Temporal-5D's `main` is still `2de9587`, 210 commits past the pin, with the one unmerged fix G1a's ruling 11 is about.

## What part b leaves

| Left | Why | Where it goes |
| --- | --- | --- |
| NM17's thread sanitiser on the Lazy SMP tests | There is no search | Part c (ruling 11) |
| NM2 at the nodes of a real search | There is no search: synthetic trees in search order stand in | Part c (ruling 11) |
| The content cache's size, set from the engine's memory setting | There is no memory setting (`G1b-cost.md` ruling 6, `G1b-evaluator.md` rulings 1 and 11) | Part c (ruling 11) |
| What the engine does with a position that has an input on a dead row | The evaluation throws until the search exists (`G1b-eval.md` ruling 15) | Part c |
| The evaluation's share of search time [NN12] | It is measured in a search | G1c |
| A scan of relations inside the rules engine | It changes copied code | After G1a's rulings |
| The royal flags in the board record (§8.2) | They come from the facts read at each call (`G1b-evaluator.md` ruling 3) | With that scan |
| A reach map and the on-board part's tests for another ruleset; rows of kinds a file does not hold | Gen 1's four set-ups share one ruleset and six kinds (`G1b-features.md` ruling 9, `G1b-evaluator.md` ruling 13, `G1b-net-file.md` ruling 2) | Before a variant outside it [NI7] |
| A VNNI path, which §8.4 names | The byte layers are under a microsecond now | Only if a later measurement asks |
| WASM | Phase 5 | |
| The featuriser through the C API, for the trainer [NL1] | It is the trainer's side | G2 |
| The relation scope in the net file | No net of another scope exists | With NX4's first net |
| Part b's pull request | It waits for G1a's | When pull request 8 has merged |

## The rulings

**Ninety, in eight reports.** Each says what the spec left open, what was built, the alternative and a recommendation. Most ask the owner to confirm a choice that nothing has since contradicted. They are not repeated here.

| Report | Rulings | What they are about |
| --- | ---: | --- |
| `G1b-relations.md` | 4 | Where Fractal's own code lives; defences onto history reported and not inputs; Q19's alternative; two sentences for §7.3 |
| `G1b-features.md` | 12 | What "the present", "rounded up" and "the centre" mean; one reach for every board size and ruleset; the symmetric drop |
| `G1b-eval.md` | 20 | The cut at 250; the score's clamp; widths, shifts and layout; rounding; validation's worst case |
| `G1b-evaluator.md` | 13 | The cache's shape; what the on-board part is tagged with; the royal flags |
| `G1b-net-file.md` | 17 | The checksum; rows of kinds a file does not hold; the hand-kept versions; the provenance |
| `G1b-simd.md` | 10 | Counting on every path; how the CPU is read; no VNNI path |
| `G1b-sanitisers-symmetries.md` | 6 | The jobs; the test program's `operator new` under a sanitiser; Q8 |
| `G1b-cost.md` | 8 | The scope; the cache size NM6 is recorded at; the channel's cost |

**The ones that are not just confirmations,** to read first:

1. **The attack channel's cost** (`G1b-cost.md`, ruling 8). Nothing is proposed before G1c measures it in a search. The owner may want the scan inside the rules engine brought forward, which needs G1a's rulings first.
2. **One reach map for every ruleset** (`G1b-features.md`, ruling 9) and **rows of other kinds read as zero** (`G1b-net-file.md`, ruling 2). Both are right for gen 1, whose four set-ups share one ruleset and six kinds, and both must be looked at again before a variant outside it [NI7].
3. **The order of the cut at 250 relations, and the score's clamp at ±32,000** (`G1b-eval.md`, rulings 1 and 2). Every later path is held to them, and part c's mate scores must sit outside the clamp.
4. **Rounding toward minus infinity makes the material term lopsided by up to one** (`G1b-eval.md`, ruling 13): three timelines with Black a pawn down score 28 with White to move and −29 with Black to move. §8.4 asks for that rounding; the search must not assume a score negates when the side to move changes.
5. **Where Fractal's code lives** (`G1b-relations.md`, ruling 1): `include/fractal/` and `src/`. About 6,100 lines are there now, and about 10,900 of tests and tools beside them.
6. **The thread sanitiser job takes 31 minutes,** most of it the copied suite (`G1b-sanitisers-symmetries.md`, ruling 3).
7. **The net file's format is version 1 with no net of record trained.** Its rulings are cheap to change now and dearer after G2.

**New with this report:**

8. **Whether G1b passes.** **Recommended:** it passes once the ninety rulings and those of this report are given, and G1a has passed.
9. **NM4's "covering every variant"** is met by two cases, not one set. The pinned set of 823 positions holds nine of the engine's sixteen set-ups, gen 1's four among them, with every stack and role. A second case, added with this report at the delegate's suggestion, plays a short game of each of the sixteen: 173 turn starts, each held to the evaluation from scratch on every path with three nets, with a checksum a net recorded on 4 December from this implementation: 14526129453069932623, 5813552660486135477 and 1845451623571133724. The copied random player gives up at the start of one set-up, Misc - Timeline Tactician, so that game is played on by the turn generator. The alternative is one pinned set over all sixteen, which would move the first set's pins. **Recommended:** accept the two cases.
10. **NM4's "the current net"** is the bootstrap net, there being no other. **Recommended:** accept; G2 adds its net to the same checks.
11. **Whether part c may start** while both gates' rulings are open. **Decided by a delegate,** the agent consulted on 3 December under the owner's standing instruction, for him to confirm or reverse: **it may, all of steps 8 to 10, on a branch of its own cut from the commit that carries this report, once CI has passed on that commit in all eight jobs.** §14.3 keeps a gate with an open ruling from passing and its pull request open; it does not hold back the next part, and P7 holds back only training. Most of the search rests on no open ruling. The parts that do are fenced off below, so that any answer the owner gives costs a switch or a constant, not a rewrite.
    - **As for part b.** No copied file changes; a piece that needs a change to copied code stops there and is listed as owed. Nothing trains, and self-play runs only as NM16's test. Part c's pull request waits for part b's, which waits for G1a's. Whatever the rulings ask of parts a and b is done on their branches and merged forward.
    - **Built as the spec stands.** Per-thread roots, which change no copied code (§3.3 item 1, NA8). The engine's memory setting, with the content cache, the generator's tables and the handle pools counted against it (§3.3 items 1 and 6); how `Hash` divides between the table and the rest is a ruling of part c's. Nothing rests on the 64-handle ceiling or on the pools' bound of 1 MiB. The profile that decides non-atomic handles may be taken there, and allocation-failure injection through the engine written, as G1a's rulings 8 and 10 recommend; non-atomic handles themselves change copied code and wait.
    - **Built so that G1b's rulings stay open.** Mate scores lie outside the evaluation's clamp and are defined from its constant (`G1b-eval.md` ruling 2). Nothing assumes a score negates when the side to move changes, the null position included (`G1b-eval.md` ruling 13). The cache's size is a parameter set from the memory setting (`G1b-cost.md` ruling 6). The royal flags only ever spare a call to `in_check`: when they read false, under the default rules, with relations read; anywhere else the search asks the rules engine, and a test holds "no flag, no check" on every node the search's tests visit (`G1b-evaluator.md` ruling 3, `G1b-cost.md` ruling 1). NN12 is measured with v1's reading and reported, never met by changing the scope or the rules engine (`G1b-cost.md` ruling 8).
    - **Left out.** Everything from the ideas pass of 1 December, its arms, starting values and tests among it, until G1a's ruling 7 is given; part c's closing report waits until its code has been held to those commits by whatever check that ruling sets. (**It was given on 1 January 2027:** [search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md), ruling 4. The check is the harness's, and each idea still needs a ruling of its own.) No other engine's code is opened: if the session finds it needs a reading pass, it asks a delegate first, and records any commit opened as `AGENTS.md` says. 5DUCI is written from the draft's text (§11) and the notation specification, never from another engine's protocol code, and the document read is cited.
    - **The three proposals.** The spec as written governs until the owner rules on each. So v1's nine heuristics of §6.4 go in, as option (a) of `test-before-merge-2026-12-02.md` has it, but each in its own commit after the base search and behind its own switch, which NM15 needs anyway: option (b) then costs no rewrite. The test-match runner and the opening generator stay in Phases 3 and 2. `bench`'s node count is recorded as a pin and held in CI on every target and kernel path, which NM16 asks; the rule that a change moving it merges only on a test waits for that proposal's ruling 1. Nothing of `gen-1-start-2026-12-02.md` is built.
    - **The search's own rules, each checked.** A check in CI shows that the search's sources call neither per-move exact legality nor the unbudgeted verdict functions (§6.3, NF13). No mate is reported unless every legal turn was searched (NA9, NM15). A node-limited single-thread search gives the same `bench` on every CI target and kernel path (NE4). NM2 holds at the nodes of a real search with the test nets. NM17's thread job runs the Lazy SMP tests.
    - **Every choice the spec leaves open** is recorded with its alternative and a recommendation, as part b's were.

12. **NM17's "thread on the Lazy SMP tests" moves to G1c,** with the search that those tests are of. What part b can run under the thread sanitiser, it runs. **Recommended:** accept, and hold G1c to it.

## The spec

- **The tenth revision** (`G1b-spec-revision-10.md`), made by the agent consulted on 3 December, records what is done and nothing more: §14.2's steps 4 to 7 with their reports and this one, and NM17's Lazy SMP part still to come; §3.6's check of relations against an independent reading, in place since step 4 and no longer "still to come"; a bullet in §14.3 for part b's reports, this report and the revision; §0 and the register's header the tenth revision; and an open item in the register for part b. No decision, target or wording the owner ruled changed, and no ruling of either gate is taken as settled.
- **Left for the owner, unchanged:** the sentences part b's reports propose for §7.3, §7.4, §8, §8.2, §8.4 and §10, each a ruling of its report; and §3.3's order of work, which puts items 2 and 3 before item 4 where §14.2 and part b put the relation-fact source first. The revision's record lists them.
- **Not in the spec:** whether part c may start (ruling 11). It is a delegate's decision, recorded here as part b's start was recorded in `G1a.md`.

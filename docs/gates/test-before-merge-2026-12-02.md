# Proposal, 2 December 2026: nothing changes how the engine plays without a test, as Stockfish does it

On 2 December 2026 the owner asked whether every idea should have to pass an SPRT before it goes into the engine, "like the Stockfish approach". This note says what that approach is, what the spec already has of it, and proposes the rest.

It is written against the spec's sixth revision (`phase-1a-rules` at `b923598`) and changes neither `docs/SPEC.md` nor `docs/DECISIONS.md`. Ideas only, no code [NF12]: Stockfish's contributor documents were read, no source file was opened, and each rule is stated in this note's own words. Nothing here has been run.

## Summary

- **The spec already tests every idea before it stays.** §12.3 has a test class for an addition, for a removal and for a net. P5 drops an imported heuristic unless its ablation accepts the gain. An inconclusive test keeps the simpler engine.
- **It differs from Stockfish in two places.**
    - Nothing mechanical says which changes alter play, so no rule stops one merging untested.
    - v1's heuristics go in first, on Kairos's evidence, and are tested afterwards, at G3. In Stockfish nothing goes in first.
- **Proposed: Stockfish's signature rule.** `bench`'s node count is recorded and checked in CI, and a change that moves it merges only on its test (ruling 1).
- **Proposed: v1's heuristics enter one at a time, each on a test.** That needs the test-match runner in part c and not in Phase 3 (ruling 2). It is the larger change, and it settles ruling 2 of the 1 December ideas pass.
- **Not taken:** Stockfish's bounds, its second stage at a long control, and its rule that a test is never stopped.
- **Five rulings are needed.**

## What Stockfish does

Read on 2 December 2026: the fishtest wiki's pages on creating a test, on its questions and answers and on its mathematics, and Stockfish's contributing guide. The links are under "Sources".

- **A signature.** Its `bench` command searches a fixed set of positions and prints the nodes searched. Every commit message ends with `Bench:` and that figure when the change alters play, or with "No functional change" when it does not. CI checks that the search gives the same result under several compilers.
- **A change that alters play is tested twice** before its pull request: an SPRT at 10+0.1, then one at 60+0.6. Passing both does not oblige the maintainers to merge.
- **A removal or a simplification** takes the same two stages on non-regression bounds. The one example in the text has bounds of −1.75 to 0.25 and LLR limits of ±2.94, which is 5% each way. The bounds for a gain are shown as images and were not read.
- **A change that does not alter play.** A cleanup needs no test. A refactor that might cost speed is tested as a non-regression. A speed-up is timed locally over several runs and generally tested as well; about half a percent is the size it treats as worth having.
- **Constants.** A changed constant alters play and is tested like anything else. Values tuned by SPSA then take the two-stage test.
- **The record.** A merged commit gives, for each stage, the test's link, its LLR and bounds, the games played and the five pair counts.
- **Base and retries.** A test runs against the current main branch, and a pull request is brought up to date with it first. "Four or five tries" is the stated limit on one idea. A standard test is never stopped by hand.
- **Statistics.** Pairs of games with five outcomes, a generalised SPRT in normalised Elo, and a chi-squared check that flags a worker whose results stand apart.

## What Fractal has of it

| Stockfish | Fractal today | Here |
| --- | --- | --- |
| Pentanomial GSPRT in normalised Elo, 5% each way | The same [NM7, §12.3] | — |
| Separate bounds for a gain and for a removal | Gainer and non-regression, with two classes more, promotion and measurement (§12.3) | — |
| SPSA, then a test of the tuned set | The same (§12.3) | — |
| A check on each worker | Each shard against the pooled counts [NM13] | Each shard also checks both engines' bench figures (ruling 4) |
| The bench figure on every commit | `bench` has a node-count signature, equal on every CI target (§11, NM16). No figure is recorded and nothing depends on it | Recorded, checked in CI, and the line between a change that alters play and one that does not (ruling 1) |
| Nothing that alters play merges untested | The classes say how each kind of change is tested. No rule says an untested one cannot merge | That rule (ruling 1) |
| Nothing goes in first | v1's heuristics go in on Kairos's evidence and are ablated at G3 (§6.4, P5) | Each enters on a test (ruling 2) |
| The test named in the commit | "Every speed and strength result" goes in `docs/MEASUREMENTS.md` (build plan, Records) | The commit that moves the figure names its test, and failed tests are entered too (ruling 3) |
| Four or five tries at one idea | No limit stated | Three (ruling 3) |
| Against the current main branch | "Against v1" (§12.3, §15.1) | Against the head the change would merge onto (ruling 1) |
| Two stages, 10+0.1 then 60+0.6 | The node clock, and the wall clock at 10+0.1 as well for a change that alters speed | Not taken |
| Bounds 2 wide, in the example read | 10 wide, and 5 for small gains | Not taken |
| Never stopped | Stopped as inconclusive at 12,000 or 42,000 games, with the simpler engine kept | Not taken |

## The signature rule

Proposed for §12.3, as a paragraph of its own:

> **Merging** [NM19]. `bench` (§11) prints one node count for a fixed set of searches, and the repository records it. CI fails when a build prints another figure. A change that leaves the figure alone needs no match: if it claims speed, the claim is a timing in `docs/MEASUREMENTS.md`. A change that moves the figure records it again by its own command and merges only when its test has passed: a gainer for anything added, a non-regression for anything removed or simplified, the promotion test for a net. The test's base is the head the change would merge onto. The commit that records the new figure ends with `Bench:` and the figure, and names the test: class, bounds, clock, games, LLR and the five pair counts.
>
> - Time management, the clock code and anything that needs more than one thread do not move the figure. They alter play all the same, and take their test on the wall clock.
> - A correction (a rules fault, an unsound mate, a crash, a failed determinism check) merges on its own tests. It also runs as a non-regression test, whose result is reported and does not decide.
> - Until the runner has passed NM7, a change that moves the figure records it again with the reason in the gate report, as any pin is recorded.

- **It starts in part c,** when `bench` is written. The merge rule starts the day the runner passes NM7: at G3 as the plan stands, in part c under ruling 2 (b).
- **Parts a and b are untouched.** There the pins do this job (the generator's output hash, its node counts, the check verdicts), and a change that leaves them alone is timed into `docs/MEASUREMENTS.md` already.
- **Why a speed-up is timed and not played.** On the node clock two engines with one node count play the same games, so a match cannot see the gain. A timing on the desktop sees it in a minute. Stockfish times a speed-up and generally plays it as well; Fractal has one reference machine, and the timing is enough.
- **Why a correction does not wait on its match.** The rulebook decides what is right, not the score (`AGENTS.md`). Both sides of a match share the rules engine, so a match cannot see a rules fault at all.
- **The "No functional change" line is not taken.** The recorded figure says it for every commit that leaves it alone.

## v1's heuristics: after, or before

**The switches in question** are nine: mandatory boards only below the root [NT6]; killers and history [NT4]; reverse futility, internal iterative reduction, late-move caps, late-move reductions and board-rank pruning [NA3]; and the null move [NA4]. They are eleven if the killer replay and the branch band of [the 1 December pass](ideas-2026-12-01.md) join them.

**What is not a switch:** the driver [NA1], the table and the hint replay [NA2], quiescence [NA5], verdicts, proofs and honest bounds [NA6, NA9], time and threads [NA7, NA8], and the ordering of captures. The search cannot run sensibly without these, or they are soundness rules. Quiescence keeps its own test, arm NX1.

- **(a) After, as the spec has it.** Part c writes v1 with all of them. Phase 2 plays bootstrap self-play with them in. The runner is Phase 3's first step, and G3 ablates each: v1 against v1 without it, as a gainer, dropped unless the test accepts the gain.
- **(b) Before, as Stockfish has it.** Part c writes the search without them, then the runner. Each then enters on a gainer test against the engine as it stands, with the bootstrap net. G3's ablations with gen 1 stay as they are [P5].

**What (b) moves.** No work is added but the tests; two steps change places.

- The runner, its book, the check of its LLR against fishtest and the smoke match: from Phase 3's first step into part c, after the base search and 5DUCI.
- The opening generator [ND4]: from Phase 2's second step into part c, because the book is made with it.
- NM7's gate goes from G3 to G1, and G1c's criterion gains a line: each of the nine entered on a passed test, or is listed as left out.

**What (b) buys.**

- A fault in a heuristic shows as a missing gain at the step that added it, in a small engine. Under (a) it shows at G3 as one of nine failed ablations, where a fault and a bad idea look the same.
- Bootstrap self-play runs on a search each of whose parts gained with the net that search uses.
- The runner, the book and the Actions workflow are proven before Phase 2 depends on the engine, and not after it.
- A second proposal of the same date, [a fitted material net, and gen 1 played in rounds](gen-1-start-2026-12-02.md), needs two nets to play a match in Phase 2. With the runner in part c it has one, and its ruling 3 falls away.
- Kairos's figures are priors, not results (P5). Of §6.4's nine rows, three were inconclusive in Kairos and one was merged at −0.2 ± 6.5.

**What (b) costs.**

- **A later G1c,** by the runner's build and nine to eleven tests.
- **Those tests are extra.** G3 still runs its ablations. Their length depends on the true gain. These are estimates from the usual approximation to the LLR, on a width of 10:

    | True gain, normalised Elo | Games to decide, about |
    | ---: | ---: |
    | +100 | 400 |
    | +30 | 1,400 |
    | +20 | 2,400 |
    | +10, or 0 | 6,400 |
    | +5, the worst case | 10,500, against the cap of 12,000 |

    The same arithmetic puts the worst cases at about 10,500 games on a width of 10 and 41,900 on a width of 5, beside the spec's caps of 12,000 and 42,000. With almost no draws, one normalised Elo is about one Elo or a little more. At Kairos's rate, 7,800 games in about ten runner-hours (§11), 2,400 games are about three. Fractal's rate is not measured.
- **A net of material weights judges some heuristics poorly.** Reverse futility and the null move's condition lean on the static eval. One of them may fail here and gain with gen 1. It then stays out of bootstrap self-play, which is right for that data, and takes a gainer test at G3 in place of its ablation.

**Recommended: (b).** It is what the question asks for, it finds faults where they are cheapest to find, and it moves work without adding any but the tests.

**The 1 December pass's ruling 2** asks whether the killer replay and the branch band go into v1 or become arms. Under (b) here they enter as the nine do, each on its test, and that ruling needs no answer of its own. Under (a) here it stands as asked.

## The record and retries

Proposed for §12.3:

> **The record.** Every test started has an entry in `docs/MEASUREMENTS.md`, passed or not, with both commits and their bench figures. A test that fails or stops as inconclusive is not run again unchanged unless it was flagged. A changed form of the idea is a new test, entered as a retry of the first, and an idea has three tests at most.

- **Why failed tests are entered.** A list of passes alone cannot show how many tries each took, and the next ideas pass needs to know what has already lost.
- **Why three.** A change worth nothing passes a gainer test one time in twenty. Over three tries that is 14%, and over five it is 23%. Stockfish allows four or five with a far larger budget.

## Shards

Proposed addition to §12.3's Shards paragraph [NM13]:

> Each shard runs `bench` on both engines before it plays, and stops if either figure is not the one its commit records.

A runner that built the wrong commit, or built it wrongly, then fails in a second and not after an hour of games. NE4 makes the figure equal on every runner.

## What is not taken

- **Stockfish's bounds.** Its example is 2 wide, and its tests run on many volunteers' machines. On a width of 2 the worst case is about 260,000 games by the arithmetic above. Fractal's budget is one match at a time, of 20 jobs of an hour (§11).
- **A second stage at a long control.** The wall-clock rule of §12.3 is there for the same reason, the change that wins fast and loses slow. What a game costs is not known until the runner exists. Worth asking again at G3 with that cost measured.
- **Never stopping a test.** The cap stays. Kairos's record is why: 77% of its standard tests ended inconclusive, and 37 of those changes were merged.

## Proposed doc changes

For the owner to apply or not; I have not edited either file.

1. **§12.3:** the "Merging" and "record" paragraphs and the line on shards, as worded above.
2. **§11 and NM16:** `bench`'s figure is recorded in the repository. NM16's check becomes "equal on every CI target and to the recorded figure".
3. **The register:** a new row, NM19, "A change that moves the bench figure merges only on its test (§12.3)", committed and retrofittable.
4. **§13.3 and §13.4:** the fishtest row gains "the bench signature and the rule for merging"; the four links below join the sources.
5. **Only under ruling 2 (b):**
    - §6.4's first line becomes: "Every heuristic below is a candidate for v1 on Kairos's evidence. Each enters in part c on a gainer test with the bootstrap net, and is tested again by ablation at G3 with gen 1 [P5]."
    - P5 becomes: "an imported heuristic enters only on a test match and stays only after its ablation".
    - §14.2's part c, the phase table's G1c and Phase 3 rows, NM7's gate and the build plan's steps change as "What (b) moves" says.

## Sources

- [fishtest wiki: creating a test](https://official-stockfish.github.io/docs/fishtest-wiki/Creating-my-first-test.html)
- [fishtest wiki: questions and answers](https://official-stockfish.github.io/docs/fishtest-wiki/Fishtest-FAQ.html)
- [fishtest wiki: mathematics](https://official-stockfish.github.io/docs/fishtest-wiki/Fishtest-Mathematics.html)
- [Stockfish's contributing guide](https://github.com/official-stockfish/Stockfish/blob/master/CONTRIBUTING.md)

The pages were read by a helper pass that reported in prose. Their text is all that was checked: the figures shown only as images were not, and nor was how Stockfish's CI or its workers use the bench figure beyond what the pages say.

## Rulings needed

1. **The signature rule,** as worded under "The signature rule": the bench figure recorded and checked in CI from part c, and a change that moves it merging only on its test once the runner has passed NM7.
    - **Recommended:** yes.
2. **v1's heuristics: (a) in first and ablated at G3, as the spec has it, or (b) each entering on a test in part c,** with the runner and the opening generator moved into part c.
    - **Recommended:** (b).
    - Under (b), ruling 2 of the 1 December ideas pass is answered by it, and so is ruling 3 of the gen-1 start proposal of the same date as this note.
    - **Set aside for two changes on 1 January 2027** ([search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md), rulings 1 and 2): new-timeline moves last and the root's mate check go in without a match of record, and are ablated at G3. Still open for everything else.
3. **The record and retries:** every test entered, passed or not, and three tests an idea at most.
    - **Recommended:** yes. The alternative is Stockfish's four or five.
4. **Each shard checks both bench figures before it plays.**
    - **Recommended:** yes.
5. **The three things not taken:** Stockfish's bounds, a second stage at a long control, and never stopping a test.
    - **Recommended:** leave them out, and ask about the long control again at G3.

Each yes carries its lines under "Proposed doc changes".

# 5D NNUE engine — decision register

1 November 2026 · the owner

109 decisions (68 committed, 41 provisional), plus 35 arms, 13 refusals and 9 predictions, for the [design spec](SPEC.md). Revised on 15 November 2026 after G0: IDs kept their meaning, new rows took new IDs, and `docs/gates/G0-rulings.md` gives the evidence for every change. Revised again on 27 November 2026 on the rulings in `docs/gates/G1a-rulings.md`, a third time on 28 November 2026 on the rulings in `docs/gates/ideas-2026-11-27-rulings.md`, and a fourth time the same day on the rulings in `docs/gates/G1a-rulings-2026-11-28.md`, a fifth time on 29 November 2026 on the rulings in `docs/gates/G1a-rulings-2026-11-29.md`, a sixth time the same day on the rulings in `docs/gates/G1a-rulings-corpus-and-item-1.md`, a seventh time on 2 December 2026, after the corpus change was recorded, by a delegated agent under the owner's standing instruction of that day (`docs/gates/G1a-spec-revision-7.md`), and an eighth time on 3 December 2026, after the reports on t0database's labels, on the copy check of NR8 and on item 1, by a delegated agent under the same instruction (`docs/gates/G1a-spec-revision-8.md`), and a ninth time the same day, after the fix to the harness's corpus check and G1a's closing report, by a delegated agent under the same instruction (`docs/gates/G1a-spec-revision-9.md`), and a tenth time the same day, after G1b's closing report, by a delegated agent under the same instruction (`docs/gates/G1b-spec-revision-10.md`), and an eleventh time on 4 December 2026 on the rulings in `docs/gates/G1c-rulings-2026-12-04.md`, by a delegated agent at the owner's request of that day, in the same way, and a twelfth time on 1 January 2027 on the rulings in `docs/gates/quiet-filter-2027-01-01-rulings.md`. (The rewrite of 7 November renumbered the IDs, so references older than that don't carry over.)

- **Status:** committed rows hold unless a gate or test match overturns them; provisional rows wait on the gate named.
- **Class:** committed-class decisions get expensive to change once code depends on them; retrofittable ones can change later.
- **Gate** names the gate (G0–G4), arm (NX) or measurement (NM) that settles a row; **Spec** names the section with the detail.

## Scope, principles and rules engine

Twenty-one rows: 21 committed and 0 provisional.

| ID | Decision | Status | Class | Gate | Spec |
| --- | --- | --- | --- | --- | --- |
| NS1 | Standalone engine, Fractal: own repo (github.com/Silicon-Spider/Fractal), C++20, CPU only, alpha-beta with an NNUE | Committed | Committed-class | — | §0 |
| NS2 | Completely separate: nothing in the engine's build or in the running engine depends on Temporal-5D, Kairos or any other engine. Test-time oracles are fixtures, not dependencies: a clone without submodules builds the engine and passes its own tests | Committed | Committed-class | — | §0, §3.5 |
| NS3 | Borrow Temporal-5D code only where it would be identical in an NNUE engine, after review | Committed | Committed-class | — | §0, §3 |
| NS4 | Kairos: ideas and test results only, no code | Committed | Retrofittable | — | §0, §13.2 |
| NS5 | Gen-1 variants: Standard, Standard - Turn Zero, Standard - Defended Pawn, Standard - Half Reflected | Committed | Retrofittable | — | §0 |
| P1 | Facts, not opinions; unweighted counts only in arm NX2 | Committed | Committed-class | — | §2 |
| P2 | Rules live in the rules engine | Committed | Committed-class | — | §2 |
| P3 | Immutability: per-board work computed at most once per thread while cached, and shared | Committed | Committed-class | — | §2 |
| P4 | One evaluator; a hand-set bootstrap net stands in before training | Committed | Committed-class | — | §2 |
| P5 | Measure, don't assume: an imported heuristic stays only after an ablation test match | Committed | Committed-class | — | §2, §12.3 |
| P6 | Self-taught: nets train only on this engine's own searches and results | Committed | Committed-class | — | §2 |
| P7 | Untrained first: G1 passes before anything trains, with the bootstrap net for play and test nets for exactness and cost | Committed | Committed-class | — | §2 |
| P8 | Borrowed code passes its own tests unchanged before any change, then after each | Committed | Committed-class | — | §2 |
| NR1 | Copy Temporal-5D's rules engine at a pinned commit, with its tests, harness, rulebook and t0database: done at `c8a9c49`, whose tree, `ce35e1e5`, is the pin of record since Temporal-5D's history was rewritten | Committed | Committed-class | — | §3.1 |
| NR2 | Don't copy transformer, MCTS or verification-layer code | Committed | Retrofittable | — | §3.2 |
| NR3 | Review checklist before any change, applied one item at a time in the order G0's review set, with the royal-capture scan added and done first, then item 6's first step (G1a ruling 1) | Committed | Retrofittable | G1 | §3.3 |
| NR4 | Rulings R1–R11 bind; the engine keeps its own rulebook, and Fractal's decisions replace the Temporal-5D conventions it cites | Committed | Committed-class | — | §3.1 |
| NR5 | Every copied file has its provenance recorded in PROVENANCE.md, and in a header where the file can carry one; later fixes merged by hand and recorded | Committed | Retrofittable | — | §3.4 |
| NR6 | The gate: five pinned oracles as test-time submodules; the commit tier in CI, the nightly tier before a change to copied code merges; the release tier unused | Committed | Retrofittable | G1 | §3.5 |
| NR7 | A faster routine that takes over from a copied one keeps the copied one as its reference, held equal by test on random positions, on recorded games and case by case | Committed | Retrofittable | G1 | §3.3 |
| NR8 | A Fractal-owned copy check under `tools/` for the engines the harness doesn't pin (Stockfish, YaneuraOu, Lc0, KataGo, dlshogi, Temporal-5D's §3.2 parts), from pinned sources in a cache outside the tree that only the tool reads: exact lines, and token runs with identifiers ignored; in place before part b | Committed | Retrofittable | G1 | §3.5 |

## Position, turns and search

Nineteen rows: 9 committed and 10 provisional. Every imported search heuristic stays provisional until its G3 ablation (P5).

| ID | Decision | Status | Class | Gate | Spec |
| --- | --- | --- | --- | --- | --- |
| NB1 | Board: Temporal-5D's immutable board, with its net state in a per-thread record outside it | Committed | Committed-class | — | §4 |
| NB2 | Per-thread roots, then pooled storage behind the same handle types | Provisional | Retrofittable | G1 | §3.3, §4 |
| NB3 | Persistent multiverse, copy-on-write per timeline; positions are values, with no unmake | Committed | Retrofittable | — | §4 |
| NB4 | Hash: one term per board and per timeline, summed by 64-bit addition; the search keys on the game state's key | Committed | Retrofittable | — | §4 |
| NT1 | Search unit: the complete turn, one option on every playable board, counted by distinct successor | Provisional | Committed-class | NX9 | §5.1 |
| NT2 | Hypercuboid best-first turn generator, copied; legal turns only | Committed | Committed-class | — | §5.2 |
| NT3 | Turn order: integer option scores in bands, with a rule for leaving a board; the hint by replay or by score | Provisional | Retrofittable | G3 | §5.3 |
| NT4 | Sub-move scores: captures by ordering values from the net's material path, then killers and history with gravity and maluses | Provisional | Retrofittable | G3 | §5.3 |
| NT5 | Budget rule: a stopped or failed generator proves nothing; the depth-first detector supplies a turn or proves there is none, else a flagged static eval; the root always plays a legal turn | Committed | Committed-class | — | §5.4 |
| NT6 | Candidate set: every legal turn at the root, mandatory boards only below it, widening when no candidate is legal or all are mated | Provisional | Retrofittable | G3 | §5.5 |
| NA1 | Iterative deepening, aspiration windows, PVS over whole turns | Committed | Retrofittable | — | §6 |
| NA2 | TT keyed by the game state's key: score, bound, depth, static eval, proven bit and up to three sub-moves of the best turn; a whole stored turn is replayed before any generator is built | Provisional | Retrofittable | G3 | §6 |
| NA3 | Reverse futility, internal iterative reduction, late-move caps at depth 1–4, late-move reductions and board-rank pruning | Provisional | Retrofittable | G3 | §6.1 |
| NA4 | Null move as the rules engine's passed position; no reductions or board-rank skips where passing gets mated | Provisional | Retrofittable | G3 | §6.1 |
| NA5 | Quiescence: two turns of capture turns with an exchange test, and evasions in check | Provisional | Retrofittable | NX1 | §6.2 |
| NA6 | Verdicts come from the rules engine: an exhausted generator, or under the budget rule a detector that terminates having found no legal turn, then check status; no repetition rule (R5) | Committed | Retrofittable | — | §6.3 |
| NA7 | Time management: a soft and a hard limit per move from the clock | Provisional | Retrofittable | G3 | §6 |
| NA8 | Lazy SMP over one shared TT; each thread owns its root, pools, caches and history | Committed | Retrofittable | — | §6 |
| NA9 | Proofs and bounds: a mate is proven only when every legal turn was searched at each defending node; a node that skipped a turn stores no upper bound and widens while it looks mated | Committed | Committed-class | NM15 | §6.3 |

## Inputs and network

Twenty-one rows: 6 committed and 15 provisional. Inputs and widths stay provisional until the net shows it learns from them. Records store games, so any of them can change later without regenerating data (ND1).

| ID | Decision | Status | Class | Gate | Spec |
| --- | --- | --- | --- | --- | --- |
| NI1 | Boards: head boards in four roles with a fixed precedence, plus past boards of active timelines, near (1–2 half-turns back) and far (3–4) | Provisional | Retrofittable | G2 | §7.1 |
| NI2 | Pieces: 2,048 features per board and view, unmoved flags included; gen 1 uses the six kinds its variants hold | Provisional | Retrofittable | G2 | §7.2 |
| NI3 | Attack relations by G0's reading (semantics B): attacks wherever the victim stands, defences only onto head boards; royals stay as victims | Provisional | Retrofittable | G3, NQ2, NM12 | §7.3 |
| NI4 | Relation index: attacker kind × colour × victim kind × colour × location × class, colours by view, value a count; 68,304 live rows, 18,072 for gen 1 | Provisional | Retrofittable | G2, NX12 | §7.3 |
| NI5 | Nine displacement classes in whole turns, edges cut from t0database at G0 | Provisional | Retrofittable | G2 | §7.3 |
| NI6 | Placement: 18 features per head board, recomputed at each evaluation; Δt in whole turns | Provisional | Retrofittable | G2 | §7.4 |
| NI7 | No ruleset flag: the gen-1 variants share one ruleset, board size and piece set; each gets its own test match | Provisional | Retrofittable | G3 | §7.4 |
| NI8 | Excluded: hand-crafted terms, eval outputs, search-derived values, global counts | Committed | Committed-class | — | §7.5 |
| NN1 | Piece accumulator 2,048 → 256 per view, once per board | Provisional | Retrofittable | NX11 | §8 |
| NN2 | Board embedding 256 → 32 per view, cached with the board | Provisional | Retrofittable | NX11 | §8 |
| NN3 | Relation accumulator → 128 per view from 8-bit rows: the same-board part once per board, the rest scanned at each evaluation; clipped ReLU before pooling | Provisional | Retrofittable | G1, NX11 | §8 |
| NN4 | Placement layer 18 → 16 per view | Provisional | Retrofittable | G2 | §8 |
| NN5 | Six roles: head roles pooled by sum and max (176 per board), past roles by sum (32); an empty role gives zero | Provisional | Retrofittable | NX19 | §8 |
| NN6 | Head: 2 × 1,472 = 2,944 → 32 → 32 → 1 | Provisional | Retrofittable | NX15, NX24 | §8 |
| NN7 | Five output stacks by active-timeline count, with a shared part in training and a fallback for starved stacks; edges re-cut at G2 | Provisional | Retrofittable | G2 | §8 |
| NN8 | Bootstrap net: the material path alone, hand-set, in the same file format | Committed | Committed-class | — | §8.1 |
| NN9 | Incremental contract: board records built at first use from the lineage parent; every update equals a from-scratch rebuild | Committed | Committed-class | NM2 | §8.2 |
| NN10 | Content cache keyed by content hash, board size and net, confirmed on a hit; it is the store of the board records | Committed | Retrofittable | G1 | §8.3 |
| NN11 | Integer pipeline with stated types, bounds and rounding, bit-identical across targets and the reference | Committed | Committed-class | NM4 | §8.4 |
| NN12 | Eval at most 50% of search time, on a stated workload | Committed | Retrofittable | G1 | §8.5 |
| NN13 | Material path: five more piece-table columns, one per stack, summed by role straight into the score; score scale K fixed in the header | Provisional | Retrofittable | G2 | §8 |

## Data and training

Twenty-three rows: 9 committed and 14 provisional.

| ID | Decision | Status | Class | Gate | Spec |
| --- | --- | --- | --- | --- | --- |
| ND1 | Records store games (start plus turns) with a score, quiescence's score, flags and result per searched position, never features; each searched position has room for a list of search-tree samples, empty in gen 1 | Committed | Committed-class | — | §9.1 |
| ND2 | Gen 1: bootstrap self-play, at least 10M quiet-filter positions from at least 250,000 games, more if the learning curve is still falling | Provisional | Retrofittable | G2 | §9 |
| ND3 | Gen 2 on: self-play with the latest net, training on a growing window | Provisional | Retrofittable | G4 | §9 |
| ND4 | Starts: own opening generator for every variant, plus t0database's start games played on Turn Zero; the timeline mix is steered and reported | Provisional | Retrofittable | G2 | §9.2 |
| ND5 | Labels in win-probability space; λ is the weight on the score, 0.2 in gen 1 and chosen by test after | Provisional | Retrofittable | G2 | §9.3 |
| ND6 | Quiet positions only, by a test of the position and not of the turn, filtered at load | Provisional | Retrofittable | NX5 | §9.4 |
| ND7 | Provenance on every game, including the machine or runner and its CPU model | Committed | Committed-class | — | §9 |
| ND8 | Validation split by game: a twentieth of each generation for the offline gate; a held-out third of t0database as a sanity check | Committed | Retrofittable | — | §9.4 |
| ND9 | Rescore stored positions with each newly promoted net | Provisional | Retrofittable | G4 | §9 |
| ND10 | Depth caps: every position recorded; a quarter of turns at the full budget, the rest at a sixth | Provisional | Retrofittable | G2 | §9 |
| ND11 | Sample weights uniform; surprise weighting only after its screen | Provisional | Retrofittable | NX27 | §9 |
| ND12 | Self-play on the desktop; shards on GitHub Actions only if the measured rate needs them | Provisional | Retrofittable | G2 | §9, §11 |
| ND13 | A game ends on the rules engine's verdict or at a cap of 200 turns or 400 boards; a cap is not a verdict | Provisional | Retrofittable | G2 | §9.2 |
| ND14 | The window is shuffled across games each epoch; of duplicate positions the newest label is kept | Committed | Retrofittable | — | §9 |
| NL1 | Featuriser: the engine's feature code through its C API, a whole batch per call | Committed | Committed-class | NM3 | §10 |
| NL2 | PyTorch trainer with an exact integer reference | Committed | Retrofittable | NM3 | §10 |
| NL3 | Factorised features in training, folded in at export | Provisional | Retrofittable | G2 | §10 |
| NL4 | Training runs on a desktop CPU, never on GitHub Actions | Committed | Retrofittable | — | §10 |
| NL5 | Net file header: format, hashes, scales, score scale, stack map, provenance, checksum | Committed | Committed-class | — | §10 |
| NL6 | NETS.md; promote only by the promotion test; keep the last good net | Committed | Retrofittable | — | §10, §12.3 |
| NL7 | Quantisation-aware training: the trainer simulates the engine's integer rounding | Provisional | Retrofittable | G2 | §10 |
| NL8 | Training-only auxiliary targets from the game's future, dropped at export | Provisional | Retrofittable | G2 | §10 |
| NL9 | The file mirror of each position as training data | Provisional | Retrofittable | G2 | §10 |

## Interface and measurement

Twenty-five rows: 23 committed and 2 provisional.

| ID | Decision | Status | Class | Gate | Spec |
| --- | --- | --- | --- | --- | --- |
| NE1 | 5DUCI as ftxi's published draft: long-algebraic moves with `submit`, positions as initial boards plus moves | Committed | Committed-class | — | §11 |
| NE2 | Options: Threads, Hash, EvalFile, MoveOverhead, Nodestime | Committed | Retrofittable | — | §11 |
| NE3 | Targets: AVX2, AVX-512 and NEON; WASM through Emscripten | Committed | Retrofittable | Phase 5 | §11 |
| NE4 | Determinism: a node-limited single-thread search reproduces exactly | Committed | Committed-class | — | §11 |
| NE5 | AGPL-3.0 since 2026-12-01 (GPL-3.0 before), copyright the owner's, with the MIT data and the BSD-noticed test driver keeping their notices | Committed | Committed-class | — | §11 |
| NE6 | Toolchain: C++20, g++ 13+ or clang, CMake and Ninja, MSYS2 ucrt64; Python 3.12+ and git for tests | Committed | Retrofittable | — | §11 |
| NE7 | Compute: the desktop by default; GitHub Actions for CI and the gate, and as spare capacity for test matches and self-play shards within a written budget; every job also runs locally | Committed | Retrofittable | — | §11 |
| NM1 | Copied tests and the gate's commit tier pass after each change; nightly before copied code merges | Committed | Committed-class | G1 | §12.1 |
| NM2 | Incremental equals from-scratch at every node, with the test nets | Committed | Committed-class | G1 | §12.1 |
| NM3 | Featuriser and integer reference in parity with the engine | Committed | Committed-class | G2 | §12.1 |
| NM4 | Eval checksums agree on every target; a colour swap leaves the eval unchanged | Committed | Retrofittable | G1 | §12.1 |
| NM5 | Own tactics and mate sets, every mate proven by the detector | Committed | Retrofittable | G3 | §12.1 |
| NM6 | Search time by stage; attack-channel cost first, with attacks alone and with defences | Committed | Retrofittable | G1 | §12.1 |
| NM7 | Own test-match runner: paired openings, pentanomial GSPRT in normalised Elo, four test classes | Committed | Retrofittable | G3 | §12.3 |
| NM8 | Results bucketed by the opening's active timelines | Committed | Retrofittable | G3 | §12.1 |
| NM9 | Offline gate as a filter before any match | Committed | Retrofittable | G2 | §12.1 |
| NM10 | Board-only control net | Committed | Retrofittable | G3 | §12.1 |
| NM11 | Kairos at commit 194e426 as an optional outside yardstick | Provisional | Retrofittable | — | §12.1 |
| NM12 | Offline family check: board-only, plus attacks, plus head defences, plus history defences | Committed | Retrofittable | G2 | §12.1 |
| NM13 | Test matches on GitHub Actions: shards on disjoint openings, both engines on the same runner, results pooled and checked | Provisional | Retrofittable | G3 | §12.3 |
| NM14 | Seeded random test nets that reach every clipping bound | Committed | Retrofittable | G1 | §12.1 |
| NM15 | Search soundness against plain minimax on tiny multiverses | Committed | Retrofittable | G1 | §12.1 |
| NM16 | Search function: mates in one, clean self-play games, a bench signature equal on every target | Committed | Retrofittable | G1 | §12.1 |
| NM17 | Sanitiser builds in CI | Committed | Retrofittable | G1 | §12.1 |
| NM18 | Rules symmetries: colour swap and file mirror | Committed | Retrofittable | G1 | §12.1 |

## Arms

Thirty-five arms, all prototype; NX16 is retired. Input, network and data arms are screened offline before any match, at G2, or at G4 for NX31, NX33 and NX51; search arms run as matches after G3, bucketed by active timelines (P5, NM8). Spec §15.1 gives the order. The numbers between NX34 and NX51 belong to arms proposed in `docs/gates/` and not ruled on.

| ID | Arm | Tests against | Spec |
| --- | --- | --- | --- |
| NX1 | Quiescence depth of 0, 2 or 4 turns; the exchange test on or off | NA5, NQ5 | §15.1 |
| NX2 | Unweighted rule-fact counts as extra inputs; the fallback if relations fail NQ2 | NI8 | §7.5 |
| NX3 | Reach: moves onto empty squares across boards | NI3 | §7.3 |
| NX4 | Attacks only: drop defence relations | NI3 | §7.3 |
| NX5 | Four loads of the same games: the quiet filter; no capture in the best turn as well; quiescence leaves; every position not in check | ND6 | §9.4 |
| NX6 | Futility pruning | NA3 | §6.4 |
| NX7 | Correction history | NA1 | §6.4 |
| NX8 | Move-prior head for turn order | NT3, NT4 | §15.1 |
| NX9 | One sub-move per ply instead of whole turns | NT1 | §5.1 |
| NX10 | Attention over head boards: a learned ΔL/ΔT/role bias, then a position-dependent mix of bias tables | NN5 | §15.1 |
| NX11 | Widths: relations 64 or 256, pieces 512, embedding 64 | NN1–NN3 | §15.1 |
| NX12 | Full victim squares across boards | NI4 | §7.3 |
| NX13 | The attacker's square in the relation index | NI4 | §7.3 |
| NX14 | King buckets for piece features | NI2 | §15.1 |
| NX15 | Squared clipped ReLU or pairwise products instead of clipped ReLU | NN2, NN3, NN6 | §15.1 |
| NX16 | WDL head (retired) | NN6 | §15.1 |
| NX17 | Signed ΔL | NI5 | §7.3 |
| NX18 | Singular extensions | NA1 | §6.4 |
| NX19 | Pooling: sum alone, or mean with sum and max | NN5 | §8 |
| NX20 | Attacker counts per square, or piece inputs split by attack counts | NI3 | §7.3 |
| NX21 | Proof-number mate solver (df-pn) on a helper thread at the root | NA8 | §15.1 |
| NX22 | Checks first in turn order | NT3 | §6.4 |
| NX23 | Royal neighbourhood: attacks on the empty squares beside a royal | NI3 | §7.3 |
| NX24 | A mixing layer on each head board before pooling | NN5, NN6 | §15.1 |
| NX25 | Branch priority as two inputs to the head | NI8 | §15.1 |
| NX26 | Cross-timeline attack rows split by whether the capture would branch | NI4 | §15.1 |
| NX27 | Sample weights by search surprise; or a steeper loss | ND11, ND5 | §9.5 |
| NX28 | A second output-stack key: queen presence or a piece-count class | NN7 | §15.1 |
| NX29 | Piece rows in 8 bits | NN1, NN11 | §15.1 |
| NX30 | Facing pawns on relation rows of their own | NI3, NI8 | §15.1 |
| NX31 | Search-tree samples, trained on score alone | ND1, ND10 | §15.1 |
| NX32 | Decided positions thinned at load | ND6 | §15.1 |
| NX33 | A wider teacher of Fractal's own behind the scores | ND5, ND9 | §15.1 |
| NX34 | Quiet order from the relation scan | NT4 | §15.1 |
| NX51 | Games started from positions the last net misjudged | ND4 | §15.1 |

## Refusals

Thirteen refusals. Each holds unless the principle or decision it rests on changes.

| ID | Refused | Rests on | Spec |
| --- | --- | --- | --- |
| NF1 | Hand-crafted eval as an input, overlay, fallback or blend | P1, P4 | §0, §15.2 |
| NF2 | Lazy-eval gates or a second net | P4 | §15.2 |
| NF3 | An offset-indexed kernel over L/T | P2; it can't see whether a slider's path is clear | §7.3 |
| NF4 | Raw-offset indexing | 5D offsets are unbounded | §7.3 |
| NF5 | Training on another engine's evaluations | P6 | §2 |
| NF6 | Rules logic outside the rules engine | P2 | §2 |
| NF7 | Storing features instead of positions | ND1 | §9.1 |
| NF8 | MCTS or a policy-driven main search | NS1 | §15.2 |
| NF9 | GPU inference | NS1 | §15.2 |
| NF10 | Any dependency of the engine's build, or of the running engine, on Temporal-5D, Kairos or an oracle | NS2 | §0, §3.5 |
| NF11 | Copying Temporal-5D code built for the transformer or MCTS | NS3 | §3.2 |
| NF12 | Code from Kairos, Stockfish, Lc0, KataGo, dlshogi, YaneuraOu or the oracles in the engine, its tools, its tests or its trainer, copied or ported; the harness's test drivers keep their notices | NS4, NR8 | §3.5, §13.3 |
| NF13 | Exact per-move legality in the search loop | NT2; it has taken up to 200 s for one position at 600 boards | §5.2 |

## Predictions

Nine predictions, written down before their tests run.

| ID | Prediction | Tested by | Result |
| --- | --- | --- | --- |
| NQ1 | Gen 1 beats the bootstrap net by more than 100 Elo | Measurement match at G3 | Pending |
| NQ2 | The full net beats the board-only control by more than 100 Elo; if it doesn't, NX2 is next | NM10 at G3 | Pending |
| NQ3 | That margin grows with active timelines | Bucketed results (NM8) | Pending |
| NQ4 | Eval takes under 50% of search time | Search-time split (NM6) at G1 | Pending |
| NQ5 | Quiescence at two turns beats zero and four | NX1 | Pending |
| NQ6 | By gen 8 the engine beats Kairos at commit 194e426 at 10+0.1, one thread each | NM11 | Pending |
| NQ7 | Adding defences onto history boards does not lower held-out loss | NM12 at G2 | Pending |
| NQ8 | The mandatory-boards candidate set beats the full set by more than 50 Elo | NT6's ablation at G3 | Pending |
| NQ9 | Fewer than one bootstrap self-play game in five ends on the cap | G2's data report | Pending |

## Open items

- **Phase 1, part a** has done its work (spec §14.2), and its closing report is `docs/gates/G1a.md`: the corpus change is recorded (`docs/gates/G1a-corpus-recorded.md`); item 1 as reworded on 29 November is done (`docs/gates/G1a-item-1.md`), the eight-turn node at 40.82 allocations against the target of 51 (§3.3 item 6, NR3); and the fix to the harness's running time that the corpus change left owed is done (`docs/gates/G1a-corpus-check-time.md`). The closing report ends with eleven rulings, among them the wording of §3.3 item 1, and lists the delegated agents' decisions for the owner to confirm or reverse. G1a has not passed, and its pull request stays open until it does.
- **Phase 1, part b** has done its work (spec §14.2) on a branch of its own, begun while G1a's rulings were open on the conditions in `docs/gates/G1a.md`, and its closing report is `docs/gates/G1b.md`. Its eight reports end with ninety rulings, none given; NM17's thread sanitiser on the Lazy SMP tests waits for the search. The closing report adds rulings of its own and a delegated agent's decision on whether part c may start, for the owner to confirm or reverse. G1b has not passed, and part b's pull request waits for G1a's.
- **Phase 1, part c** is under way (spec §14.2) on a branch of its own, begun while G1a's and G1b's rulings were open on the conditions of ruling 11 of `docs/gates/G1b.md`, a delegate's decision that is still the owner's to confirm or reverse. Its first piece, the base of the search, is reported in `docs/gates/G1c-base-search.md`, and the owner gave that report's 25 rulings on 4 December 2026, each as recommended (`docs/gates/G1c-rulings-2026-12-04.md`). The rest of step 8 and steps 9 and 10 remain. G1c has not passed.
- **Branch protection on `main`** is not yet switched on; the owner sets it (spec §3.6, G1a ruling 6).
- **ftxi's set-up of Standard - Half Reflected** exchanges White's king and queen where the rulebook exchanges Black's (KD-0171, KD-0172), so ftxi checks nothing on that gen-1 variant. The owner files the question with ftxi's author (ruling of 28 November 2026, NR6).
- **The copy check of NR8** is in place (`docs/gates/G1a-copy-check.md`), its delegate's decisions open for the owner to confirm or reverse. Still open: the commits the ideas pass of 1 December opened on ftxi's and Kairos's branches, which neither copy check holds (the harness pins other commits of both, and the new tool may not name them). Nothing from that pass is in the code; its ideas are for part c and after.
- **The turn generator's pool** (spec §3.3 item 6): what it keeps a thread is measured and recorded; once the engine's search exists, it counts against the engine's memory setting, a set above a size bound is freed when its search ends, and nothing that stops or steers a search reads the lent capacity. The generator's own bytes estimate counts the tables that pool lends, so it differs from run to run, and the base search keeps it out of everything compared. What the memory setting counts of a generator's tables is therefore a ruling owed when that piece is built (G1c ruling 22, `docs/gates/G1c-rulings-2026-12-04.md`).
- **Unused copied files** stay until G1 closes, then go in one recorded change (spec §3.1, G1a ruling 5).
- **The oracle corpus:** 727 of the t0database games in ftxi's checkout are records at the nightly tier since 2 December 2026 (`docs/gates/G1a-corpus-recorded.md`), and that tier now gates Defended Pawn and Half Reflected among the gen-1 variants. Turn Zero stays ungated: one of its 715 records, `cwmtt/tesseractMageOChicken`, is followed as far as the engine goes by cwmtt alone (ftxi does not read a timeline written with its `+`, KD-0054). Standard stays ungated as before. How Turn Zero is to be gated, without weakening the rule that two oracles follow each record, is a ruling of that report; growing the corpus further from t0database stays open (NR6).
- **Chess in 5D's false checkmates:** a third, at `ftxi/126` (KD-0173), joins the two of R7, for the owner to file upstream with them.
- **t0database's labels** are Fractal's own (`docs/gates/G1a-t0database-labels.md`, spec §13.4): the 46 records that stop early in full replay (the ruling's 69 counted the 24 duplicates) were replayed under the other set-ups, and 18 relabelled, game 115 among them, which ftxi's list does not have. Open for G2: whether the start games played on other set-ups supply starts (ND4).
- **Mate certificates:** the copied certificate module cannot build without the prover, so NM5 uses the detector; decide in Phase 3 whether to write a Fractal-owned checker. Upstream has since fixed the copied checker, which could confirm a false win when play activates a timeline (Q3); the fix is not merged, and whether and when it is merged is a ruling of G1a's closing report (`docs/gates/G1a.md`).
- **Generator budget size,** set at G1 from positions in Fractal's own search trees (NT5). The base search runs on starting values, accepted for now (G1c ruling 9): a generator may spend 100,000 nodes on top of its position's move count and hold 100,000 positions, and the detector 100,000 nodes and 100,000 positions. Their sizing is owed before G1c closes, from deeper trees: the first data, from trees two turns deep and 1,000 nodes at most, sizes none of them (MEASUREMENTS entry 19).
- **Bootstrap values for the six kinds outside gen 1** (NN8).
- **Gen-1 node budgets,** once the datagen rate is measured (ND2, ND10).
- **Stack edges,** re-cut from gen-1 data at G2 (NN7).
- **NX2's list of counts,** written before G3.
- **Auxiliary targets:** which to train first (NL8).
- **Browser build:** WASM through Emscripten, threads, and the net budget (NE3).
- **The owner's living docs:** all twelve revisions were made in the repository, so they need the same changes before the next export.

## Reversals log

| Date | Was | Now | Why |
| --- | --- | --- | --- |
| 2027-01-01 | Quiet: not in check, no capture or promotion in the best turn, and the search score within K/8 of the static eval (ND6) | Quiet: not in check, and quiescence's score within K/8 of the static eval (ND6; §9.4) | Ruling 1 on `docs/gates/quiet-filter-2027-01-01.md`: the old filter kept 36% of self-play positions and 5% of those with three or more active timelines. Its third test had replaced the first draft's, quiescence near the static eval, in the revision of 15 November 2026, which did not record it |
| 2027-01-01 | A searched position's annotation: score, depth, nodes, best turn, static eval, flags and room for tree samples | The same, with quiescence's score (ND1; §9.1) | Ruling 2: the filter reads it, and the record's writer is not built yet |
| 2027-01-01 | NX5 eighteenth among the screens and NX27 last but one; G2 requires the first four | NX5 first and NX27 last; G2 requires NX5 and the four after it (§15.1, §14) | Rulings 3 and 5: every other net screen trains on what the filter lets through |
| 2026-12-04 | A node whose generator stopped or failed with no turn had two ends: the detector's turn, searched, or a flagged static eval. A verdict came from an exhausted generator alone (NT5, NA6) | A third end: a detector that terminates having found no legal turn gives the node's verdict as an exhausted generator would, and `in_check` decides mated or stalemate (NT5, NA6; §5.4, §6.3) | G1c ruling 1, confirming a delegate's decision: §5.4 named a turn or a stop as the detector's two outcomes, and a terminated search that found no turn is neither. Not met once on t0database's turn starts; the tests force it (`docs/gates/G1c-base-search.md`) |
| 2026-12-01 | GPL-3.0 (NE5) | AGPL-3.0 (NE5) | The owner's request: whoever runs a modified engine as a network service must offer its users the source. Temporal-5D changed the same day (`docs/gates/licence-2026-12-01.md`) |
| 2026-11-29 | Item 6's target: construction 18 or fewer, the eight-turn node 51 or fewer | Construction 18 or fewer; the eight-turn node 95 or fewer when item 6 is done, 51 or fewer when item 1 is done (§3.3 item 6) | Item 6b report, ruling 1: what is left above 51 is mostly successor states, which item 1's storage serves |
| 2026-11-29 | 6d: boards built at construction reused when a turn is realised, with item 2 | 6d: the realised state moved into the record, not copied, with the record's vectors reserved at first use (§3.3 item 6; NR3) | Item 6b report, ruling 2: since 6a, construction builds no board |
| 2026-11-28 | A searched position's annotation: score, depth, nodes, best turn, static eval and flags | The same, with room for a list of search-tree samples, empty in gen 1 (ND1) | Ideas-pass ruling 2 (a): the format is expensive to change once gen-1 data exists; filling the list is NX31's question at G4 |
| 2026-11-28 | 27 arms | 34: NX28 to NX34 added, and NX13 and NX14 gain a note and a form (§15.1) | Ideas-pass ruling 1: Stockfish's main branch since Stockfish 19, its trainer and Viridithas |
| 2026-11-27 | §3.3 in G0's order: the safety net, then items 7, 6, 1 | The safety net, then the royal-capture scan (new item 8) and item 6's first step, then 7, the rest of 6, and 1 (NR3) | G1a ruling 1: the scan was done ahead of the checklist on the owner's request to speed up legality checking; ratified, on condition of two more tests |
| 2026-11-27 | No rule for a faster routine replacing a copied one | The copied routine stays as the reference, held equal by test (NR7) | G1a proposal 9; the set scan and the line scan in `check.cpp` set the pattern |
| 2026-11-27 | Item 6's target: 90% fewer heap allocations per node | 90% on construction and on the eight-turn node: 181 to 18 or fewer, 519 to 51 or fewer, asserted by test (§3.3 item 6) | Ruled with G1a: "per node" named no workload |
| 2026-11-27 | The pin named by its commit id | The tree id is the pin of record; the headers keep `c8a9c49` (NR1, NR5) | G1a ruling 3: Temporal-5D's history was rewritten, and every commit id changed |
| 2026-11-27 | Engines the harness doesn't pin left to the written rule | A Fractal-owned copy check against them, before part b (NR8, NF12) | G1a ruling 4 |
| 2026-11-27 | NF12 covered the engine, its tools and its trainer | Its tests too, copied or ported (NF12) | G1a proposal 8 |
| 2026-11-27 | ftxi pinned at v0.4.10 | v0.5.2 (NR6) | G1a ruling 2: three later ftxi commits fix rules the commit tier compares |
| 2026-11-15 | The engine was called Chronos | Fractal (NS1) | Renamed by the owner; the repository, tools and build option follow |
| 2026-11-15 | No oracle checkouts; G0's "gate passes unchanged" unmet | Five pinned oracles as test-time submodules; commit tier in CI, nightly before copied code merges; release tier unused (NS2, NF10, NR6, NM1) | G0 ruling 1: CI compared the engine with an oracle at no position, and the register already kept Kairos as a harness oracle |
| 2026-11-15 | NF12 refused every oracle's code; "sole copyright" | The harness's test drivers keep their notices; NE5 names the MIT data and the BSD-noticed driver (NF12, NE5) | G0 ruling 2 |
| 2026-11-15 | A provenance header on every copied file | A row in PROVENANCE.md for every file, a header where it can carry one (NR5) | 39 of the 221 files have pinned bytes or no comment syntax |
| 2026-11-15 | Board state beside the board; BoardBuilder records changed squares | Per-thread records outside the copied board, built from the lineage parent by comparing square codes (NB1, NN9, NN10, P3) | G0 ruling 5; no copied code changes |
| 2026-11-15 | Royal-attack maps extended to every attack; relations updated from them | The maps stay unused; relations are scanned, and the same-board part is cached with the board (NN3, §3.3 item 5) | The maps' update rule fails under the relation reading, and 70% of heads are replaced each turn |
| 2026-11-15 | Movegen emits the net's relation indices | A Fractal-owned relation-fact source over the unchanged API (§3.3 item 4) | Net indices in copied rules code would break P2 |
| 2026-11-15 | Relations onto own and enemy victims everywhere | Attacks everywhere, defences only onto head boards (NI3) | Half of all relations were defences onto history boards, where nothing can be captured. This also settles G0 ruling 4 |
| 2026-11-15 | The reading for the side not to move unstated | G0's semantics B (NI3) | G0 ruling 3 |
| 2026-11-15 | ΔT in half-turns | Whole turns (NI5) | Pieces move in whole turns |
| 2026-11-15 | 110,592 relation rows, 16-bit | 68,304 live rows, 18,072 for gen 1, 8-bit, colours by view (NI4, NN3) | G0's probe, the head-defence rule and Stockfish's practice |
| 2026-11-15 | Placement: 20 features, Δt buckets to be cut | 18 features; Δt in whole turns (NI6, NN4) | "Who moves next" duplicated "playable"; G0's histogram |
| 2026-11-15 | No ruleset flag because pieces and placement identify the variant | No flag because the gen-1 variants share ruleset, size and piece set (NI7) | The old reason was false for board size and for Turn Zero |
| 2026-11-15 | Activations before pooling and the scale of pooled sums unstated | Clipped ReLU on every part; sums clipped to 8,191 into a 16-bit layer; stated integer rules (NN5, NN11) | §8.4 could not be implemented as written |
| 2026-11-15 | Five independent output stacks | A shared part in training, a fallback for starved stacks, edges re-cut at G2 (NN7) | Human positions average 1.4 active timelines under 50 boards |
| 2026-11-15 | Bootstrap values open; equal role weights | Pawn 100, knight 400, bishop 450, rook 350, queen 1,200; role weights one over the stack's timeline count, inactive a quarter (NN8) | Published 5D value sets; a plain sum rewards branching when ahead |
| 2026-11-15 | Eval at most 50% of node time, undefined | The same bound on a stated workload (NN12) | Not checkable as written |
| 2026-11-15 | Turn order: TT hint, summed scores, quiet turns by their moves | Integer option scores in bands with a rule for leaving a board (NT3) | The generator has one order; Kairos's "quiet by moves" defines a quiet turn and measured −1.6 ± 7.2; best-first failed where every move outscored leaving |
| 2026-11-15 | Every legal turn searched at every node | Mandatory boards only below the root, with widening (NT6) | 12–70% of turn starts have 1,000 or more legal turns; Kairos +117.3 ± 6.2 |
| 2026-11-15 | Pruning: uncapped late-move pruning, LMR, board-rank pruning | Reverse futility, internal iterative reduction, caps at depth 1–4, reductions, board-rank pruning as Kairos defines it (NA3) | Kairos's record re-read: four of the five imports were not wins there, and larger winners had been passed over |
| 2026-11-15 | Quiescence: captures with SEE ≥ 0 | Capture turns with an exchange test from relations; evasions in check (NA5) | SEE has no definition across boards |
| 2026-11-15 | A generator that yields nothing takes a static eval | The depth-first detector first; a failed generator proves nothing; the root always plays a legal turn (NT5) | Temporal-5D: 3,672 detector nodes against 2,000,000; its issue 535 |
| 2026-11-15 | "Never a false mate" by the budget rule alone | Proven mates and honest bounds (NA9) | Pruned nodes can look mated; Kairos's fix gained 17.4 ± 8.2 |
| 2026-11-15 | Arms in ID order, correction history first | Screens before matches, ordered by expected gain (§15.1) | Records store games; Kairos lost with correction history twice |
| 2026-11-15 | Records as 5DFEN or start plus moves; only quiet positions recorded | Games as start plus turns; every searched position recorded with flags; filters at load (ND1, ND6) | 5DFEN loses the mover, en passant and timeline creators; arm NX5 could not have run |
| 2026-11-15 | A three-generation window | A growing window, shuffled, duplicates keeping the newest label (ND3, ND14) | Viridithas's record and KataGo's window |
| 2026-11-15 | Labels λ × score + (1 − λ) × result | The same mix in win-probability space with a fitted scale, a stated loss and K fixed in the header (ND5, NN13) | Not implementable as written |
| 2026-11-15 | Shallow self-play moves unrecorded | Every position recorded with its budget class (ND10) | The result is the scarce label; KataGo's reason does not apply |
| 2026-11-15 | Oversampling by search surprise | Uniform weights; surprise weighting is a screen (ND11, NX27) | KataGo's method is for its policy target; Kairos's weighting did not gain |
| 2026-11-15 | No rule for how a game ends | A verdict or a cap, and a cap is not a verdict (ND13) | The only draw is stalemate and a game need not end |
| 2026-11-15 | 5DUCI defined here over 5DFEN and 5DPGN | The existing 5DUCI draft by ftxi (NE1) | It exists and Kairos speaks it; the copied code has no 5DPGN writer |
| 2026-11-15 | A colour swap negates the eval | A colour swap, now defined, leaves the mover's eval unchanged (NM4) | The net reads the mover's view first |
| 2026-11-15 | Promotion "on a test-match win" | Four test classes with bounds, clocks, caps and a rule for inconclusive results; promotion on [−5, +5] with anchors (NL6, NM7) | Undefined before; Kairos merged 37 inconclusive tests |
| 2026-11-15 | Offline gate: beat the current net on held-out loss | A filter: tolerance, parity and mates solved (NM9) | Offline measures disagreed with play three times in Kairos |
| 2026-11-15 | Three-way offline check | Four nets by relation family (NM12) | Tests the head-defence rule |
| 2026-11-15 | One gate for Phase 1, plumbing criteria only | Three parts, with test nets and functional search criteria (NM14–NM18) | G1's exactness checks pass trivially with the bootstrap net, and nothing tested the search |
| 2026-11-15 | Held-out human games scored against their results | A sanity check on rows the rules engine does not contradict; a twentieth of self-play games held out for the offline gate (ND8) | 227 usable held-out games; 22 rows in the file contradict their final position |
| 2026-11-15 | NS5 provisional | Committed | Confirmed at G0, with the caveats in spec §0 |
| 2026-11-15 | NX16, a WDL head | Retired | Draws are 0.25% of Kairos's games |
| 2026-11-08 | Everything except CI on the desktop | Test matches on GitHub Actions from Phase 3 and optional self-play shards from Phase 2; training stays on the desktop (NE7, NM13, ND12, NL4) | Fractal is public, so standard runners are free; Kairos runs its matches this way |
| 2026-11-07 | Defence relations as arm NX4 | In v1 (NI3); NX4 tests dropping them | Stockfish's threat inputs count both; Kairos's most useful counts need defence |
| 2026-11-07 | Sum pooling only | Sum and max for head roles (NN5) | The worst board decides; Kairos's max-pooling test ran with its worst-board counts present |
| 2026-11-07 | Board state built when a board is published | Built at first use (NN9) | Many generated boards are never evaluated; Stockfish defers its updates the same way |
| 2026-11-07 | Bootstrap net as hand-set weights through the whole net | The material path alone (NN8, NN13) | A direct material path lets gen 1 learn material from the first batch |
| 2026-11-07 | Rust | C++20 (NS1) | Temporal-5D's engine is C++20 with a C API and ctypes, not Rust with PyO3 as first stated; porting its tested rules code would lose that testing |
| 2026-11-07 | Rules shared with Temporal-5D as a crate | Rules engine copied in after review (NS3, NR1) | A completely separate project; code is borrowed only where it would be identical in an NNUE engine |
| 2026-11-07 | Per-move legality tiers not copied | Copied only because search includes them, never called in the search loop (NR1, NF13) | P8: copied code first passes its own tests unchanged |
| 2026-11-07 | Roles and lineages tied to Temporal-5D | Dropped | No relation to Temporal-5D beyond the copied code |
| 2026-11-07 | Kairos as teacher, match runner and test sets | Self-taught gen 1, own runner, own test sets (P6, NM5, NM7) | No relation to Kairos beyond ideas and results |
| 2026-11-07 | Quiet-only training refused | Quiet positions only (ND6) | Kairos: training on all positions lost 43 ± 11 |
| 2026-11-07 | Reach inputs in v1 | Arm NX3 | Kairos: reach terms lost 11 ± 7 |
| 2026-11-07 | Head boards only, no unmoved flags | Past boards near and far, cached embeddings, unmoved flags (NI1, NI2, NN2) | Kairos: past boards won 9.7 ± 7, and the cache makes them nearly free |
| 2026-11-07 | Null move and board-rank pruning left for later | In v1 (NA3, NA4), re-tested at G3 | Kairos test-match wins |
| 2026-11-01 | A GPL-3.0 fork of Kairos | A standalone engine (NS1) | An entirely new engine with an NNUE design, not a fork |
| 2026-11-01 | Hand-crafted terms overlaid on the net | Raw board inputs only (P1, NF1) | The net looks at the board itself |

Rows dated before 15 November give the reasons as they were understood then. Where the 15 November reading of Kairos's record differs (the 43 ± 11, the 11 ± 7 and the "test-match wins" above), spec §13.2 and §6.4 have the corrected account.

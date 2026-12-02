# G1b: the net in memory and the evaluation from scratch

The second part of step 5 of spec §14.2, with step 6's bootstrap net and test nets: a net held in memory, and the scalar integer evaluation of a turn start, computed from scratch (§8, §8.4). It is the reference that the board records, the content cache and the SIMD paths are each held equal to when they come. It is on `phase-1b-net`, after the feature index (`docs/gates/G1b-features.md`), under the same conditions: no copied file is changed, nothing rests on an open ruling of G1a's, and nothing trains.

**Result.** The evaluation is built and tested.

- **A second evaluator written in the test,** in 64-bit arithmetic and sharing no code with the library, gives the same score and the same pooled values on all 823 positions with four nets.
- **A position and its colour swap score the same** with every net (NM4's second half).
- **The bootstrap net scores what §8.1 says:** seven positions worked by hand, each exact.
- **20 test cases** pass. 50 planted faults each fail at least one case that is not a pin.
- **It runs on every t0database turn start,** 23,308 of them, with the bootstrap net and a test net: no row is cut by the bound, no score reaches the clamp, and the bootstrap net's scores run from −2,669 to 2,150. 69% of the positions fall in the first output stack and 45 in the fifth (MEASUREMENTS entry 15).
- **§8 left twenty things to decide.** They are the rulings below, each with what was built and the alternative.

Nothing here is a hand-crafted evaluation. Every number the code produces comes from a net's weights, and the bootstrap net is weights: material columns and role weights, as §8.1 gives them.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/net.hpp`, `src/net.cpp` | The shapes of §8's table; `Net`, every weight and shift; validation; `bootstrap_net()`; `test_net(seed)` |
| `include/fractal/eval.hpp`, `src/eval.cpp` | A turn start's inputs, the bound on relations, and the evaluation |
| `tests/test_eval.cpp` | 20 cases |
| `tests/relation_games.hpp` | Gains the colour-swap helpers, moved unchanged from `test_features.cpp`, whose 21 cases pass unchanged |
| `tools/relhist/fractal_relhist.cpp` | `--check-source` also evaluates every turn start with the bootstrap net and a test net, and prints the positions a stack and a checksum of the scores |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`: one more suite, `test_eval.cpp`, 20 cases |

**A position's inputs.** The output stack's class, from the number of active timelines (1, 2, 3-4, 5-8, 9+). Every head board in ascending timeline order, with its role and, in each view, its piece rows, its live relation rows and its five placement features. Every past board with a role, with its piece rows. The mover.

**The net.** Every table of §8: the piece table (2,048 × 256, 16-bit) and its bias; material (2,048 × 5, 16-bit); the embedding layer (256 → 32); the relation table (68,304 live rows × 128, 8-bit) and its bias; placement (18 × 16); five heads (2,944 → 32 → 32 → 1); role weights for each stack; one right shift for each rescale; the stack map; K = 400. It is 10.3 MB in memory with all twelve kinds, 8.7 MB of it the relation table.

**The evaluation,** all in integers, a right shift rounding toward minus infinity and a clip being a clamp to 0..127:

1. **A board's record in a view.** The piece accumulator is the bias plus the board's piece rows, in 16-bit wrapping arithmetic. Its material is the sum of its material rows, one figure a stack. Its embedding is 32 values: the clipped accumulator through the dense layer, clipped again.
2. **A head board's vector, 176 values:** its embedding; 128 from the relation accumulator, which is the bias, the rows on the board and the rows leaving it, clipped; 16 from placement.
3. **Pooling, 1,472 values a view:** for each head role, the sum of its boards' vectors, capped at 8,191, and their largest; then the sums of the near and of the far past boards' embeddings. A role with no board gives zeros.
4. **The head:** the mover's view first, then the other's, through the stack's two hidden layers to one output.
5. **The material term:** for each role, the mover's view's material less the other's, summed over the role's boards; each multiplied by the stack's role weight, and the total halved by the shift.
6. **The score** is the output plus the material term, from the mover's side.

**Validation.** A net is refused unless every bound is proven: no 8-bit weight of −128; every shift within its type; no piece-accumulator column able to leave 16 bits on any board of 64 squares, one piece a square, with or without unmoved rows; no relation column able to leave 16 bits with 250 rows; no dense sum able to leave 32 bits given its inputs' ranges; the material term within 64 bits on the largest multiverse the engine allows. The evaluation throws on a net that has not passed.

**The bootstrap net** (§8.1): pawn 100, knight 400, bishop 450, rook 350, queen 1,200, king and the other six kinds 0, own positive and enemy negative, the same on every square and in every stack. Role weights of one over 1, 2, 3.5, 6.5 and 12 for mandatory, optional and opponent boards, and a quarter of that for inactive ones, in fixed point with 65,536 as one: 65,536, 32,768, 18,725, 10,082 and 5,461; inactive 16,384, 8,192, 4,681, 2,521 and 1,365. Every other weight is zero.

**The test nets** (NM14): `test_net(seed)` fills the full shape from a 64-bit linear congruential generator, with every weight and bias non-zero, and passes validation. Some columns are built to saturate always and some to die always, at each clip, so that every clip meets both bounds on ordinary positions. One seed gives one net on every platform.

## How it was made

- **The design is the session's;** one delegated agent built it from that design, and the session read the evaluation's code, ran the suite, planted the faults again and ran it over t0database.
- **It was written from the spec's text and plain integer arithmetic.** No other engine was opened for this change, and no inference code, quantisation scheme or file format of another engine was consulted.

## The bootstrap net, by hand

| Position | Working | Score |
| --- | --- | ---: |
| Standard's start; after 1. e4; Two Timelines' start | Equal material | 0 |
| One timeline, Black's queen gone, White to move | 65,536 × 2,400 >> 17 | 1,200 |
| The same, Black to move | | −1,200 |
| Two timelines: White a rook down on one, a queen and a pawn up on the other | 32,768 × 1,900 >> 17: the mean a board | 475 |
| Three timelines, Black a pawn down, White to move | 18,725 × 200 >> 17, the floor of 28.57 | 28 |
| The same, Black to move | The floor of −28.57 | −29 |
| An inactive timeline where White is a knight up | 8,192 × 800 >> 17: a quarter of an active board's 200 | 50 |

The fifth and sixth rows are ruling 13: a shift rounds toward minus infinity, so the two sides' scores are not each other's negatives.

## Tests

| Cases | What they hold |
| --- | --- |
| The bootstrap net's values; its scores by hand | The table above, and every weight §8.1 names |
| A second evaluator | Written from §8's table in the test: 64-bit throughout, wrapping only where §8.4 says accumulators wrap, features straight from the index. Equal to the library on the score, the output, the material term and all 2,944 pooled values, on 823 positions with four nets, one of them with its stacks mapped |
| Colour swap, on pairs built by hand and on the random games | A position and its swap score the same with every net |
| Every clip meets both bounds | With a test net over the position set; a pooled sum passes 8,191 on a multiverse of 65 head boards in one role; every stack and every role is used |
| The stack's class at each edge | 1, 2, 3, 4, 5, 8 and 9 active timelines |
| The bound on relations, in two cases | The cut on row lists (on-board alone over 250; both together over 250; exactly 250), and on a real position, two timelines of 32 queens, with its swap cut the same |
| Validation, in three cases | A net refused for each reason, planted alone, at each edge of each bound; the shipped nets pass; the evaluation throws on a net not validated |
| Wrapping is real | A piece accumulator that passes +32,767 on the way and ends in range gives the same result in any order of rows |
| Shifts round toward minus infinity | A negative sum the two roundings tell apart |
| The score's clamp; the pooled layout; the inputs | ±32,000; the order of the 1,472; what a turn start lists |
| Pins | One checksum a net over the 823 positions, and a hash of each test net's weights |

**The position set** is the 812 turn starts of the seeded random games and 11 positions built by hand.

**The pins,** recorded from this implementation: bootstrap 8271279728929755492; test net 1, 7171407181150327557; test net 2, 2767655654371349052. The weights of seed 1 hash to 7882328414071769724 and of seed 2 to 512682712344256648.

## Faults planted

Each was planted alone, by the agent and again by the session. Every one fails a case that is not a pin.

| Fault | Caught by |
| --- | --- |
| The two views' order in the head input exchanged | The second evaluator |
| A pooled sum not capped | The second evaluator; the 65-board cap |
| The max started below zero, or taken over the wrong role | The second evaluator; the clip bounds; the 65-board cap |
| A shift rounding toward zero, in three forms | The second evaluator; the shift case; the scores by hand |
| Accumulators saturating, not wrapping | The wrapping case |
| Each of the four stack edges off by one | The stack edges; the second evaluator |
| The stack map ignored, for the head or for the material | The second evaluator, on the net with mapped stacks |
| "Half the difference" left out | The scores by hand; the second evaluator; the swap pairs |
| The inactive quarter left out of the bootstrap net | The bootstrap's values; the scores by hand |
| Material from the mover's view only, doubled | The second evaluator alone: the bootstrap net is antisymmetric, so only the test nets tell |
| Material from the mover's view only | The scores by hand; the second evaluator |
| The role order of the pooled vector changed | The layout; the second evaluator |
| Near and far exchanged; far boards not listed | The second evaluator; the inputs |
| The relation bias added twice, or not at all | The second evaluator; the 65-board cap; the wrapping case |
| Rows leaving the board left out; rows on it left out | The second evaluator; the inputs; the real cut |
| On-board and leaving split by timeline alone | The inputs |
| Placement left out; placement read in White's view for both | The second evaluator; the inputs; the colour swap |
| Unmoved rows left out | The second evaluator; the wrapping case |
| The bound applied to the leaving rows first | Both cut cases; the second evaluator |
| A clip's top at 128 | The second evaluator |
| The score not clamped | The clamp; the second evaluator |
| A net evaluated without validation; a weight of −128 accepted | Validation |
| Validation's bounds off by one, and six of its checks weakened one at a time | Validation's edges |
| The bootstrap's bishop and rook exchanged; a role weight rounded down | The bootstrap's values; the scores by hand |

## What it costs

Rough, one run, on the random games' 812 turn starts with a test net: about 39 µs to read a position's inputs and about 74 µs to evaluate them, 110 µs from the state. This is the reference, written to be read: every board's record is rebuilt at every call and nothing is cached. NM6's costs are step 7's, on the paths the search will use.

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors, g++ 16.2.0 (MSYS2 ucrt64) |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_eval.cpp 20 0 0"; "test_features.cpp 21 0 0"; "test_relations.cpp 13 0 0"; "total 108 0 0"; "inventory: 9 suites as recorded (fractal-tests.tsv)". The run takes 4.5 s, 2.5 s of it this suite |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "159 files of this repository"; "0 match(es) to settle, 3 waived" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` and `--ceilings` | "0 difference(s)"; build 2.15 against 4, the eight-turn node 40.81 against 45 |
| `tools/t0db_labels.py` | "variants.tsv: as recorded (18 games)" |
| `fractal-relhist --records build/t0db --check-source` | The histogram "EQUAL to this tool's own"; "0 on dead rows"; roles differing 0; "evaluation from scratch: 23308 turn starts ... relation rows cut by the bound 0" |

- **Not run:** the nightly tier. No copied code changed.
- **Not built here:** clang. CI's clang job builds the new files with warnings as errors.
- **CI's cross-check step** now takes about 4.5 s where it took 1.4 s: it evaluates every turn start twice.

## Rulings needed

The first five are the session's choices in the design; the rest are what the build had to decide. None is needed before the next part, but every later path is held equal to this one, so each is cheaper to change now.

1. **The cut at 250 relations.** The rows on the board itself are taken first, in ascending live-row order, up to 250; then the rows leaving it, in the same order, up to what is left. §8.4 says only "in a fixed order". Row order makes the cut the same for a position and its colour swap, and lets the on-board part be kept with the board. No t0database position passes 168 (MEASUREMENTS entry 14). **Recommended:** confirm.
2. **The score is clamped to ±32,000,** 80 times K. §8 gives no range. **Recommended:** confirm, and let part c place its mate scores outside it.
3. **Material rows are 16-bit,** a board's material 32-bit and the term 64-bit. §8 gives the piece table's width and not the material columns'. **Recommended:** confirm.
4. **The pooled vector's order:** for each of mandatory, optional, opponent and inactive, the sums and then the maxes; then near and far. Role weights are in the same order. **Recommended:** confirm; the net file fixes it.
5. **The relation bias is added once a head board,** with the rows, before the clip. **Recommended:** confirm.
6. **One shift for each rescale, the same for every stack.** The alternative is a set of head shifts for each stack. **Recommended:** confirm.
7. **Shift ranges:** 0 to 15 after a 16-bit value, 0 to 31 after a 32-bit sum and for the role weights. **Recommended:** confirm.
8. **Placement is proven to fit 16 bits** in every partial sum, as an accumulator is, where §8.4's "dense sums are 32-bit" would give it 32. **Recommended:** confirm.
9. **The worst board validation assumes** is any kind and side on any of the 64 squares, flagged or not, pawns on their last rank included. The alternative is a tighter bound over boards a game can reach. **Recommended:** confirm: the looser bound refuses a few more nets and needs no argument.
10. **The material term's proof** covers the engine's largest multiverse, 2,097,154 head boards. The alternative is to refuse positions above a smaller figure. **Recommended:** confirm.
11. **The stack map picks the material column and the role weights too,** not the head alone. **Recommended:** confirm: a stack served by its neighbour is served whole.
12. **Validation refuses a K other than 400.** **Recommended:** confirm [NL5].
13. **Rounding toward minus infinity makes the material term lopsided:** 28 against −29 above. §8.4 asks for that rounding everywhere. A position and its colour swap still score the same, which is what NM4 holds. **Recommended:** accept.
14. **The counters count a clip only when it acts:** a value below 0 or above 127 before it, and a pooled sum above 8,191. A value exactly at a bound is not counted. **Recommended:** confirm.
15. **A position with an input on a dead row is not evaluated:** the index throws, so the evaluation does. It happens on boards built by hand, such as a pawn standing on its last rank, and on no position of t0database or the random games. The alternative is to skip such a fact and count it. **Recommended:** keep the throw until the search exists, then decide with `G1b-features.md`'s ruling 9.
16. **No active timeline** throws. The engine gives no such position.
17. **Material is a table of its own in memory,** 2,048 × 5, where NN13 calls it five more columns of the piece table. The file's layout is the net file's to fix. **Recommended:** confirm.
18. **All twelve kinds' rows are held:** 10.3 MB, where §8 gives 3.4 MB for a gen-1 net. Nothing here drops the rows gen 1 never uses; the net file may hold the gen-1 rows alone. **Recommended:** decide with the net file.
19. **Wrapping matters only to the incremental path.** On a validated net a from-scratch sum in ascending row order never wraps, since each part of it is itself a board. Only the case that adds rows in other orders catches a saturating accumulator, and NM2 will hold the rest.
20. **The test nets' generator and shifts.** A 64-bit linear congruential generator with Knuth's constants, read from its top 32 bits; the same shifts for every seed (piece 2, embedding 10, relation 2, placement 1, hidden 11 and 8, output 5, role 16), chosen so that sums spread across the clips. They are test fixtures, and a pin moves if either changes. **Recommended:** confirm.

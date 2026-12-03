# G1b: what an evaluation costs, and the attack channel

The last check gate G1b owes, from step 7 of spec §14.2: microseconds an evaluation by bucket (§8.5), with the attack channel's cost for attacks alone and with defences [NM6]. It is on `phase-1b-net`, after the sanitiser builds and the symmetries (`docs/gates/G1b-sanitisers-symmetries.md`), under the same conditions as the parts before it: no copied file is changed, nothing rests on an open ruling of G1a's, and nothing trains.

**Result.** The cost is measured and recorded (MEASUREMENTS entry 18), and the attack channel is most of it.

| Boards | An evaluation | With no relations | The channel, attacks alone | The channel, with defences |
| --- | ---: | ---: | ---: | ---: |
| Under 50 (85% of human turn starts) | 11.1 µs | 1.75 µs | 4.2 µs | 9.3 µs |
| 50-99 | 20.5 µs | 3.2 µs | 8.0 µs | 17.3 µs |
| 100-199 | 32.2 µs | 4.1 µs | 12.7 µs | 28.1 µs |

- **The attack channel is 84% of v1's evaluation.** §8.5 calls it the risk. Kairos dropped its own at about 3 µs an evaluation; Fractal's costs 4.2 µs with attacks alone and 9.3 µs with defences.
- **More than half of an evaluation is reading relations through the move generator:** 6.1 µs of 11.2 under 50 boards. That is the part §3.3 item 4 says a dedicated scan inside the rules engine may replace.
- **Defences cost more than attacks:** 5.1 µs of the channel's 9.3. Arm NX4, attacks alone, would take an evaluation from 11.1 µs to 6.0.
- **Whether this is too much is G1c's to say:** NN12 holds the evaluation to half of search time, measured there in a search. For scale, the turn generator's eight-turn node under 50 boards takes 22.0 µs.
- **To measure it, the library gained a relation scope** (none, attacks alone, attacks and defences), which is also what arm NX4 needs. No existing pin moved.

## What was built

| File | What changed |
| --- | --- |
| `include/fractal/relations.hpp`, `src/relations.cpp` | `RelationScope`, taken by `relation_facts`; counts of the move generator's work |
| `include/fractal/eval.hpp`, `src/eval.cpp` | `eval_inputs` and `evaluate` take a scope |
| `include/fractal/evaluator.hpp`, `src/evaluator.cpp` | An evaluator is made for one scope |
| `tools/bench/fractal_evalcost.cpp` | New: the measuring tool |
| `tests/test_relations.cpp`, `test_eval.cpp`, `test_evaluator.cpp` | 14 more cases |
| `.github/workflows/ci.yml` | A quick run of the tool in the Linux and Windows jobs, so that it cannot rot |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`: three suites' counts up, by 5, 4 and 5 |

- **The scope's default everywhere is attacks and defences,** so every caller and every pin is as it was.
- **Attacks alone:** the move generator is asked for no defence record, which is the saving, and the facts are exactly the attacks of the full reading, in the same order.
- **None:** the move generator is not called. The royal flags then say nothing and read false; a search with such a net would ask the rules engine for check status itself (ruling 1).
- **The work is counted,** so that a test can tell asking for defence records and throwing them away from not asking: readings, movegen calls, calls that ask for defences, records returned, passed multiverses built.

## The tool

`fractal-evalcost --records DIR [--passes P] [--path scalar|avx2|avx512|neon] [--net test:SEED|bootstrap] [--stride N] [--cache N] [--json FILE] [--no-pin]`

It takes positions as `fractal-legality` does: every distinct turn start of the records that replay to the end, in record order, in Phase 0's buckets by board count. One thread, pinned, priority raised. Each figure is the median pass, with the lowest and highest beside it.

- **Inside the clock:** the loop over a bucket's positions and the one call named. The evaluator, its cache, the net and the positions are made outside it.
- **As met:** a fresh evaluator carried through the bucket in record order. **Warm:** the same evaluator over the same positions again.
- **The scan:** `relation_facts` alone, under each scope, passed multiverses included.
- **The stages** come from the evaluator's own timers, in passes of their own, since the timers cost a little.
- **The three scopes run in an order that rotates from pass to pass,** so that none always follows another.

A run of nine passes takes 36 seconds on the AVX-512 path.

## Where the time goes

Under 50 boards, as met, on the AVX-512 path, in nanoseconds:

| | In all | Reading the facts | Records | Rows leaving the board | Pooling and the head |
| --- | ---: | ---: | ---: | ---: | ---: |
| No relations | 1,859 | 61 | 747 | 92 | 931 |
| Attacks alone | 6,044 | 3,897 | 771 | 361 | 977 |
| Attacks and defences | 11,160 | 6,093 | 2,265 | 1,783 | 1,000 |

- **Reading the facts** is the move generator, asked 2.8 times a position, and a passed multiverse built for 1.1 colours. Asking for defence records adds 1.8 µs to the scan alone.
- **Records** grow with defences because a board the cache does not hold needs its on-board relation sum: 58 defences a position land on heads.
- **Rows leaving the board** are found and added at every call.
- **Pooling and the head** are a microsecond on a SIMD path. On the scalar path they are 14.5 µs, and the evaluation 30.5.

**What could bring the channel down,** none of it proposed here:

- **A scan inside the rules engine** (§3.3 item 4, its second step) in place of the move generator: it would not build moves it throws away, and could skip a board whose on-board part is cached. It changes copied code, so it waits for G1a's rulings.
- **Arm NX4,** attacks alone, if NM12 shows defences do not pay: 5.1 µs.
- **Not reading defences onto history boards:** 70 of the 142 facts a position are those, built and then dropped. Only a scan of Fractal's own could leave them out.

## Tests and faults

14 cases: the facts under attacks alone are the full reading's attacks, in order, on every turn start of the random games; no defence record is asked for; under none there are no facts and no call; the evaluator equals the reference under each scope on the whole node set, on every kernel path; three evaluators, one a scope, run side by side on every node and each matches its own reference; two new pins for a test net.

Five faults were planted, by the agent and again by the session, and every one is caught:

| Fault | Caught by |
| --- | --- |
| Defence records still asked for under attacks alone | The counts: 2 cases |
| Defences left in the facts | 7 cases |
| The evaluator reads its facts without its scope | 4 cases |
| One cache shared by every evaluator | 3 cases, the side-by-side one among them |
| None still calling the move generator | The counts: 2 cases |

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, g++ 16.2.0 (MSYS2 ucrt64); a separate build of the touched targets with warnings as errors was clean |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_eval.cpp 24 0 0"; "test_evaluator.cpp 25 0 0"; "test_relations.cpp 18 0 0"; "total 210 0 0"; "inventory: 13 suites as recorded (fractal-tests.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "177 files of this repository"; "0 match(es) to settle, 3 waived" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` and `--ceilings` | "0 difference(s)"; build 2.15 against 4, the eight-turn node 40.81 against 45 |
| `fractal-relhist --records build/t0db --check-source` | Exit 0; checksums 16000372583468422575 and 16538610305817644518, unchanged; every path "evaluations differing from the evaluation from scratch 0" |

- **No existing pin moved:** the relation totals, the feature rows, the evaluation's scores on every path, the bootstrap files' checksums and the cross-check's two checksums.
- **The copy check stopped the new tool once.** Its option loop and its number formatting matched two files of Temporal-5D's that were not copied and had not been opened. Both were written again in another form; there is no waiver.
- **Not run:** the nightly tier. No copied code changed.

## Rulings needed

1. **With no relations the royal flags read false** and say nothing. The alternatives are a "not read" state, or a scan for royals alone. **Recommended:** confirm; v1 always reads relations.
2. **The scope is not in the net file.** A net trained for arm NX4 carries nothing that says so, and `kReadingVersion` stays 1. A header field would move the net file's pins. **Proposed:** add it with NX4's first net, at G2.
3. **The scope is not in the cached relation part's tag,** because a cache is one evaluator's and an evaluator has one scope. **Recommended:** confirm.
4. **The move generator's work is counted on the public interface** (`RelationScratch`, `EvaluatorStats`). The alternative is a hook for tests alone. **Recommended:** confirm: the tool prints the counts too.
5. **An unknown scope throws.** **Recommended:** confirm.
6. **NM6 is recorded "as met" with a cache of 16,384 records,** which is what every earlier entry used. At that size the under-50 bucket's second pass is not warm, so a warm figure is also given at 131,072. **Recommended:** confirm, and let part c set the size from the engine's memory setting.
7. **The tool's defaults:** the widest kernel path, whatever `FRACTAL_SIMD` says; the test net of seed 1; nine passes for a figure of record. **Recommended:** confirm.
8. **The channel costs more than the 3 µs at which Kairos dropped its own.** Nothing is proposed: §8.5 has G1 measure it first and NN12 judge it at G1c, and the three ways to bring it down are listed above for then.

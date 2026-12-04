# G1b: sanitiser builds and the rules symmetries

Two of the checks gate G1b owes (spec §12.1), from step 7 of §14.2: NM17, sanitiser builds in CI, and NM18, the rules symmetries. They are on `phase-1b-net`, after the kernels (`docs/gates/G1b-simd.md`), under the same conditions as the parts before them: no copied file is changed, nothing rests on an open ruling of G1a's, and nothing trains.

**Result.**

- **NM18 holds as the spec states it.** The file mirror is an exact symmetry of the rules engine under every rule set tried, castling included. The colour swap is exact under the default rules, and is not under one alternative, Q8's, which the spec does not claim.
- **No difference was found in the copied rules engine.** 81,916 moves were mapped through each symmetry and compared one by one.
- **NM17 is in CI and green.** Both sanitiser jobs pass on every test of both suites. Their first run found one fault, a leak in one of Fractal's own tests, which is fixed; they found nothing in the copied engine or in Fractal's library.
- **14 test cases** pass. 9 faults planted in the tests' own symmetry maps each fail one.

## NM18: the rules symmetries

`tests/test_symmetry.cpp`, 14 cases, on the 812 turn starts of the seeded random games: nine set-ups under five rule sets.

**What is compared,** between a position and its image:

- **Moves:** the number of pseudo-legal moves in all and on each head board, and the moves themselves, each mapped through the symmetry.
- **Check status:** the engine's `in_check`.
- **Legal-turn counts:** the engine's counts of distinct legal successors and of legal actions, each within 10,000 nodes. A position where either side runs out is not counted as compared.
- **The verdict:** ongoing, checkmate or stalemate.

**The file mirror** reverses files within the board's width on every board and keeps everything else. It was written for this test. **The colour swap** is the one the feature tests already use: colours exchanged, ranks mirrored, timelines negated (in an even-start game L becomes −1 − L), creators exchanged and every half-turn shifted by one. Four cases work both maps by hand on small positions first.

| | Moves | Check status | Legal-turn counts | Verdicts |
| --- | --- | --- | --- | --- |
| File mirror, default rules | 272 compared, none differing | 272, none | 173, none; 99 not compared | 272, none |
| File mirror, the four alternatives | 540, none | 540, none | 386, none; 154 not compared | 526, none; 14 not compared |
| Colour swap, default rules | 272, none | 272, none | 173, none | 272, none |
| Colour swap, three alternatives (not Q8's) | 481, none | 481, none | 326, none | 466, none |
| Colour swap, Q8's alternative | 59, **4 differing** | 59, none | 59, **4 differing** | 59, none |

- **Castling under the mirror holds.** The rulebook's castling rules name no file: the king moves towards an unmoved rook (S1 to S5), and only notation is keyed to a side (S6). A case worked by hand maps Ke1-g1 with Rh1-f1 to Kd1-b1 with Ra1-c1, and the other side likewise. The compared moves include 29 castles, 8 en-passant captures, 312 promotions and 25,911 moves that branch.
- **The random turn starts hold 222 positions in check** and 58 checkmates. No stalemate arose, so one is built by hand, with a checkmate, and both maps keep both verdicts.
- **NL9 may train on mirrored positions:** the mirror is exact wherever it was tried.

**Why the colour swap fails under Q8's alternative.** That alternative forbids landing on a turn-zero board, and the engine reads "turn zero" as half-turns 0 and 1. A colour swap must shift by an odd number of half-turns, so that each board keeps its mover's colour, and any such shift splits turn zero's two half-turns. The smallest case: one timeline with the two kings alone on boards at half-turns 1 to 3, Black to move, has 5 moves under the alternative and its swap has 10; under the default rules both have 10. The default rules read no absolute turn, so the swap is exact there, which is what the spec says. A case of its own, named as a counter-example, asserts the break, so that nobody reads the suite as holding the swap under that alternative.

**Faults planted in the test's own maps,** each alone, each shown to fail a case: the mirror also flipping ranks; the mirror or the swap dropping unmoved flags; either keeping the en-passant square where it was; the swap not negating timelines; an even start's L becoming −L; the half-turn not shifted; creators not exchanged. Nine of nine are caught, by the agent and again by the session. So the tests can tell a true symmetry from a broken one.

## NM17: sanitiser builds

**The option.** `-DFRACTAL_SANITIZE=address;undefined` or `=thread` adds the sanitiser to every target, with reports fatal and frame pointers kept. A default build is unchanged.

**The jobs,** both on Linux, on every push:

| Job | Compiler | What it runs |
| --- | --- | --- |
| Address and undefined behaviour | clang | The copied suite with its inventory; Fractal's suite with its inventory on the widest kernel path, and again with `FRACTAL_SIMD=scalar`, which is §8.4's "the scalar path with the undefined-behaviour sanitiser"; the cross-check on every t0database turn start |
| Thread | gcc | Fractal's suite, which holds the per-thread pools' cases and the generators run on threads; then the copied suite |

- **A report fails the job even after the last test.** Each sanitiser writes its reports to files, and a last step prints them and fails if there is one. The test runner reads results, not exit status, so a leak found as the program exits would otherwise pass unseen.
- **Clang for the first job,** because its undefined-behaviour group checks more than GCC's. **GCC for the thread job,** because clang links its thread runtime in a way that leaves no room for a program's own `operator new`.
- **The thread run is the one G1a left owed:** the per-thread pools of §3.3 item 1 (`docs/gates/G1a-item-1.md`).

**On the desktop** MinGW has no sanitiser runtime, so only GCC's undefined-behaviour checks could run, as traps: both suites on the default, AVX2 and scalar paths, and the cross-check. Nothing trapped. A probe showed the traps do fire.

**The test program's own `operator new`.** `tests/test_net_file.cpp` replaced the global `operator new` and `delete` to watch allocations while a hostile header is read (`docs/gates/G1b-net-file.md`, ruling 17). Under the address sanitiser that would have failed the job: the runtime keeps its own forms of `new` that the test did not replace, a standard-library sort takes a buffer from one of them, and the test's `delete` frees it, which the sanitiser reports as mismatched. It would also have taken the sanitiser's new-and-delete checks away from every test in the program. So in a sanitised build the operators are now left to the sanitiser. The hostile-header cases still hold there that every such file is refused; how little was allocated on the way is held by every build without a sanitiser (ruling 2).

**The first run** (CI run 47094732293 on `f023a27`).

- **The thread job passed:** Fractal's suite and the copied suite under the thread sanitiser, with no report. That is the run of the per-thread pools G1a left owed.
- **The address and undefined-behaviour job passed every test and then failed on a leak report.** The copied suite, Fractal's suite on the widest path and on the scalar path, and the cross-check on every t0database turn start all ran with no memory error and no undefined behaviour. The leak sanitiser then reported 643 bytes in 8 allocations as each run of Fractal's suite ended.
- **The leak was in Fractal's own test,** `tests/test_capi_game.cpp`. The C API gives its caller an error message to free with `t5d_free` (`capi.h`, "Strings"). The test kept one holder through several failing calls and let each new message overwrite the last. The library did as its header says; nothing copied was at fault or was changed.
- **The fix** (`c39bcdd`): the test's holder releases what it has before the library writes again. No assertion changed.

**The second run** (47098837226 on `c39bcdd`): all eight jobs pass, both sanitiser jobs among them. The address and undefined-behaviour job takes 9 minutes. The thread job takes 31, most of it the copied suite, and is now CI's longest; its step limit is 20 minutes for that suite (ruling 3).

## How it was made

One delegated agent built both parts from the session's brief. The session read the result, planted the symmetry faults again, ran every check, and made the change to the test program's `operator new` itself. No other engine was opened. Rules questions were settled from the rulebook.

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors, g++ 16.2.0 (MSYS2 ucrt64) |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_symmetry.cpp 14 0 0"; "test_net_file.cpp 41 0 0"; "total 196 0 0"; "inventory: 13 suites as recorded (fractal-tests.tsv)"; 16.2 s |
| `tests/test_net_file.cpp` compiled as a sanitised build sees it | No warning |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "176 files of this repository"; "0 match(es) to settle, 3 waived" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` and `--ceilings` | "0 difference(s)"; build 2.15 against 4, the eight-turn node 40.81 against 45 |
| `fractal-relhist --records build/t0db --check-source` | Exit 0; every path "evaluations differing from the evaluation from scratch 0" |

- **Not run:** the nightly tier. No copied code changed.
- **One thing seen in copied code, not a defect:** g++ 16 with the undefined-behaviour sanitiser gives a false array-bounds warning inside the standard library, reached from `engine/src/legal.cpp:313`. With warnings as errors it stops such a build. Neither CI job is built that way: the first uses clang, and the second has no undefined-behaviour sanitiser.

## Rulings needed

1. **The colour swap is no symmetry under Q8's alternative,** because the engine reads that alternative by absolute turn. The spec claims the swap under the default rules only. **Recommended:** accept; nets and their tests use the default reading of Q8.
2. **In a sanitised build the test program leaves `operator new` to the sanitiser,** and the allocation watch is off there. The alternative replaces every form of `new` and `delete` in the test, which keeps the watch and takes the sanitiser's own checks of them away from the whole program. **Recommended:** confirm.
3. **The jobs as built:** clang for address and undefined behaviour, gcc for thread; optimised builds with debug information; warnings as errors; the extra address-sanitiser checks (use after return, initialisation order); the copied suite under the thread sanitiser, which makes that job 31 minutes long. The alternative runs only Fractal's suite there, since the copied suite's threaded code is not what the pools changed. **Recommended:** confirm, and look again if CI's time starts to matter.
4. **Reports are caught by file,** with a last step that fails on any, and the test runner is left as it is. **Recommended:** confirm.
5. **NM18's legal-turn counts** are of successors and of actions, within 10,000 nodes each; 253 of 812 positions run out under the mirror and are not compared. **Recommended:** accept: moves and check status are compared on all 812, and the counts on every position small enough to count.
6. **NM17's thread sanitiser "on the Lazy SMP tests"** waits for part c, which writes that search. What runs now is the pools' share of it.

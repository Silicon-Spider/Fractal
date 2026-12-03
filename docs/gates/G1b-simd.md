# G1b: the kernels and their SIMD paths

The last part of step 5 of spec §14.2: the integer pipeline of §8.4 on scalar, AVX2, AVX-512 and NEON paths, each bit-identical to the evaluation from scratch (NM4). It is on `phase-1b-net`, after the net file (`docs/gates/G1b-net-file.md`), under the same conditions as the parts before it: no copied file is changed, nothing rests on an open ruling of G1a's, and nothing trains.

**Result.** All four paths are built and bit-identical: scalar, AVX2 and AVX-512 on the desktop and on CI's x86 runners, NEON on CI's ARM runner.

- **Scalar, AVX2 and AVX-512 give one checksum a net** over the position set, the evaluation tests' pins, and equal the reference on every t0database turn start, 23,308 of them, with both nets.
- **The evaluator takes about 21 µs a position** on the random games on either SIMD path, against 43 on the scalar path and 111 from scratch. Pooling and the head go from 16 µs to 1.3.
- **What is left is the relation scan:** 13 µs reading the facts through movegen and 6.5 finding the rows that leave each board. Neither is arithmetic a kernel can take.
- **13 kernel cases and three new evaluator cases** pass. 53 planted faults, 27 in the AVX2 kernels and 26 in the AVX-512 ones, each fail a case that is not a pin.
- **NEON built and passed at its first run,** on CI's ARM runner: the same checksums as every other path, and no t0database turn start differing. The copied rules engine's own suite passes there too, its first run on ARM.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/kernels.hpp` | The paths, which of them this machine runs, and the table of kernels |
| `src/kernels.cpp` | Reading the CPU and the operating system once, and handing out a path's table |
| `src/kernels_scalar.cpp`, `kernels_avx2.cpp`, `kernels_avx512.cpp`, `kernels_neon.cpp` | The four paths |
| `include/fractal/evaluator.hpp`, `src/evaluator.cpp` | The evaluator now does its arithmetic through a path's kernels |
| `tests/test_kernels.cpp`, `tests/test_evaluator.cpp` | 13 new cases, and 3 more for the evaluator |
| `tools/relhist/fractal_relhist.cpp` | `--check-source` runs an evaluator on every path the machine has and holds each to the reference |
| `.github/workflows/ci.yml` | A job on an ARM runner; every job's log says which paths ran |
| `CMakeLists.txt` | Each SIMD file compiled with its own flags, and only that file |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`: `test_kernels.cpp`, 13 cases, and `test_evaluator.cpp` from 17 to 20 |

**The kernels,** each defined by the scalar loop it must equal, with its sizes fixed to the net's shapes:

| Kernel | What it does |
| --- | --- |
| `piece_update` | Adds some 16-bit rows to a 256-wide accumulator and takes others off, wrapping |
| `relation_add` | Adds 8-bit rows, sign-extended, to a 128-wide 16-bit accumulator, wrapping |
| `clip16` | Shifts 16-bit values right arithmetically and clips them to 0..127 |
| `dense` | A layer of 8-bit weights over bytes 0..127 into 32-bit sums: 256 → 32, 32 → 32, 32 → 1 |
| `head1` | The first head layer: 8-bit weights over 16-bit inputs, 2,944 → 32 |
| `clip32` | The same clip from 32-bit sums |
| `pool` | Adds a board's 176 bytes into a role's sums and takes the largest of each |

**Why each equals the scalar loop,** on every input validation allows:

- **Wrapping adds** are the instruction sets' plain 16-bit adds, which keep the low 16 bits.
- **An arithmetic right shift** is the reference's floor.
- **The byte layers** use the multiply that takes unsigned bytes by signed bytes and adds neighbouring pairs with saturation. Inputs are at most 127, so a pair is at most 32,258 in magnitude and the saturation never acts (§8.4, "Byte products stay in range").
- **The first head layer's** pair products are at most 2,080,514, and all its products together at most 1,620,544,384, so no partial sum leaves 32 bits in any order of adding.
- **A role's sum** is kept in unsigned 16 bits with saturating adds. The reference caps it at 8,191, and a sum saturated at 65,535 is still above the cap, so the capped value is the same however many boards a role has. The cap is applied before the head reads it.
- **The first head layer skips blocks of 32 inputs that are all zero.** A role with no board gives zeros, and on the random games 34 of the 92 blocks are not all zero. Adding nothing changes nothing.

**Three things found in checking the arithmetic:**

- **The byte layers' bound comes from the inputs alone.** Even a weight of −128 would give 32,512.
- **The first head layer reads its inputs as signed.** A role's sum must be capped before that layer runs: an uncapped 65,535 would read as negative. The evaluator caps first, and the kernel's comment says why.
- **A sum of many 32-bit lanes is exact because of the bound above,** not because addition wraps.

**A file compiled for a wider instruction set must give nothing to the rest of the program.** The compiler may use those instructions anywhere in such a file, and a function it emits there that another file can link to, a standard-library template for one, could be chosen for the whole program and fault on a machine without them. So the SIMD files use no standard-library template or inline function, keep every helper private to the file, and export one table. The symbols of each object file were listed to confirm it.

**Which path runs.** The CPU's features and what the operating system saves are read once, by Intel's documented procedure: CPUID says the OS uses XSAVE, and XCR0 says which registers it saves. AVX2 needs the 256-bit state, and AVX-512 the mask and both 512-bit states as well, with every feature its file's flags turn on. A test holds this equal to the compiler's own check. An evaluator takes the widest path the machine runs unless told otherwise; `FRACTAL_SIMD=scalar|avx2|avx512|neon` overrides it, and a path the machine cannot run throws.

**Counting clips** still works on every path: a clip is counted from the values just before the kernel runs. With counting off, which is now the default, the clip counters are zero and nothing is paid for them.

## How it was made

- **The design is the session's;** one delegated agent built it from that design, and the session read the AVX2 kernels against the scalar loops, ran the suite on each path, planted the faults again and ran every path over t0database.
- **Every intrinsic was looked up before it was used,** and what was relied on is written beside its first use. The x86 ones were read in Intel's Intrinsics Guide 3.6.9 (the offline edition, 12 July 2024); the NEON ones in Arm's ACLE listing and each instruction's pseudocode in the A64 instruction-set release of December 2025. The live pages of both vendors could not be fetched.
- **No other engine was opened for this change.** No engine's SIMD code, helper macros or layer code was consulted. The compiler's own CPU-detection source and intrinsics headers were read, to settle what its feature check does about the operating system.

## The paths, measured

Rough, one run each, the machine about 10% busy; MEASUREMENTS entry 17. None is NM6's.

Microseconds a position on the random games, test net 1:

| | In all | The facts | Records | Rows leaving the board | Pooling and the head |
| --- | ---: | ---: | ---: | ---: | ---: |
| From scratch | 110.8 | | | | |
| Scalar path, warm | 42.9 | 13.2 | 0.6 | 12.6 | 16.3 |
| AVX2, warm | 21.8 | 13.2 | 0.5 | 6.6 | 1.3 |
| AVX-512, warm | 21.3 | 13.0 | 0.4 | 6.5 | 1.2 |
| AVX2, cold (80% of lookups hit) | 25.7 | 13.3 | 4.2 | 6.7 | 1.3 |
| AVX-512, cold | 24.7 | 13.2 | 3.6 | 6.5 | 1.2 |

- **AVX-512 is barely ahead of AVX2:** what is left is not arithmetic.
- **The zero-block skip** takes the first head layer from 1,668 ns to 661 on AVX2 and from 1,328 to 555 on AVX-512.
- **On t0database,** both nets together: 123.7 µs a position from scratch, 59.3 on the scalar path, 19.5 on AVX2 and 18.1 on AVX-512.

## Tests

| Cases | What they hold |
| --- | --- |
| Each kernel of each path against the scalar kernel | Seeded random inputs and the extremes: bytes at 0 and 127; weights at −127 and 127; accumulators at −32,768 and 32,767, so that wrapping shows; every shift; each side of each clip edge; the largest sums validation allows; a role's sum over 600 boards of 127s; one non-zero input at each of the first head layer's 2,944 positions |
| The scalar kernels against plain loops | Written in the test |
| The evaluator on each path against the reference | The whole position set, three nets, a large cache and one of four entries, counting off; and counting on, every counter too |
| NM4 | One checksum a net, the same on every path the machine has and equal to the evaluation tests' pins. The paths that ran are printed |
| Dispatch | The widest supported path is the default; an unsupported one throws; `FRACTAL_SIMD` overrides; the scalar path is always there; this check of the CPU equals the compiler's |
| No path to test | Fails, not skips, if an x86-64 or AArch64 build finds no SIMD path |

## Faults planted

Each was planted alone, by the agent and again by the session; every one fails a case that is not a pin.

| Fault, in the AVX2 kernels and again in the AVX-512 ones | Caught by |
| --- | --- |
| A saturating add where the reference wraps, for pieces and for relations | The kernel's own case |
| A logical shift for the arithmetic one, 16-bit and 32-bit | The clips |
| A clip's top at 128; its bottom left out | The clips |
| A pack's lanes left out of order (AVX2); an output read from its neighbour's lanes (AVX-512) | The clips; the dense layers |
| The two operands of the unsigned-by-signed multiply exchanged | The dense layers |
| A sum across lanes that drops one | The dense layers; the first head layer |
| A layer's last block left out; a bias left out | The dense layers; the first head layer |
| The zero-block test reading half a block | The first head layer, by one non-zero input at each position |
| A role's sum with wrapping adds | Pooling, by the 600 boards |
| The max not taken, or taken against the sums | Pooling |
| Zero extension for sign extension, of relation rows and of head weights | Their kernels' cases |
| A subtract done as an add; half an accumulator left out | The piece accumulator |
| Another path's table handed out | Dispatch |

Nine of the 53 are caught by the kernel cases alone: the saturating adds, the wrapping role sums and the partial zero-block tests. No position of real play wraps an accumulator, saturates a role's sum or leaves one input alone in a block, so those cases are the only guard there.

## NEON

`src/kernels_neon.cpp` is written one operation at a time from the scalar loops, with base AArch64 intrinsics only: no dot-product extension and nothing 32-bit ARM lacks a note for. Each instruction's meaning was read in Arm's instruction-set pseudocode.

- **It could not be compiled or run where it was written.** The desktop has no ARM compiler and no emulator.
- **CI's new job, `linux arm64 (gcc)`,** on GitHub's `ubuntu-24.04-arm` runner, builds everything with warnings as errors and then runs: the paths and NM4's checksums, printed; the copied suite with its inventory; Fractal's suite with its inventory, which holds every NEON kernel to the scalar one and the NEON evaluator to the reference; and the cross-check on every t0database turn start.
- **It is also the first build of the copied rules engine on ARM.** Nothing copied was changed for it.

**The first run** (CI run 47083587362 on `479eef2`, job `linux arm64 (gcc)`, g++ 13.3.0 on aarch64): it built with warnings as errors and every step passed.

| Step | What it printed |
| --- | --- |
| The paths | "compiled scalar neon; supported here scalar neon; best neon; default neon" |
| NM4 | 8271279728929755492, 7171407181150327557 and 2767655654371349052 on the scalar path and on NEON: the same three as on x86 |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "total 182 0 0"; "inventory: 12 suites as recorded (fractal-tests.tsv)" |
| The cross-check on t0database | The reference's checksums 16000372583468422575 and 16538610305817644518, as on x86; "evaluator, neon path: evaluations differing from the evaluation from scratch 0" |

- **The evaluation is the same bits on ARM as on x86,** from scratch and on every path, over all 23,308 turn starts.
- **On that runner** the NEON evaluator took 46.9 µs a position for the two nets against 107.0 on its scalar path. A shared runner's clock is no measurement; it shows only that NEON is doing the work.
- **The same run's x86 jobs** had both AVX2 and AVX-512 on their runners, with gcc and with clang, and ran every path with none differing. A runner without AVX-512 would skip that path and say so in its log.

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors, g++ 16.2.0 (MSYS2 ucrt64): "Fractal kernel paths compiled: scalar avx2 avx512 (AMD64)" |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_kernels.cpp 13 0 0"; "test_evaluator.cpp 20 0 0"; "total 182 0 0"; "inventory: 12 suites as recorded (fractal-tests.tsv)"; 12.8 s |
| The same with `FRACTAL_SIMD` set to scalar, to avx2 and to avx512 | "total 182 0 0" and the inventory as recorded, each time |
| The paths | "compiled scalar avx2 avx512; supported here scalar avx2 avx512; best avx512"; "OSXSAVE set, XCR0 0xe7" |
| NM4 | 8271279728929755492, 7171407181150327557 and 2767655654371349052 on each of the three paths: the evaluation tests' pins |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "175 files of this repository"; "0 match(es) to settle, 3 waived" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` and `--ceilings` | "0 difference(s)"; build 2.15 against 4, the eight-turn node 40.81 against 45 |
| `fractal-relhist --records build/t0db --check-source` | "evaluator paths run: scalar avx2 avx512"; each path "evaluations differing from the evaluation from scratch 0"; the reference's checksums unchanged |

- **Not run:** the nightly tier. No copied code changed.
- **Not built on the desktop:** clang, and anything on ARM. CI built both: its clang job and its ARM job passed on `479eef2` ("NEON", above).

## Rulings needed

1. **Counting clips works on every path** and is fixed when an evaluator is made, where the design had it force the scalar path. With counting off, the bound's overflow is still counted and the clip counters are zero. **Recommended:** confirm.
2. **`FRACTAL_SIMD`:** an unknown value throws; a named path the machine cannot run throws when it is used; a path given to an evaluator in code wins over the variable. The alternative falls back to the best path with a warning. **Recommended:** confirm: a forced path that silently is not the one run would make a measurement lie.
3. **The CPU is read by this code's own check** of CPUID and XCR0, held equal to the compiler's by test. The compiler's manual does not say that its check reads the operating system, though its source does. **Recommended:** confirm.
4. **AVX-512 is its F and BW parts.** There is no VNNI path, which §8.4 names among the paths that must agree. **Proposed:** add one only if NM6 shows the byte layers matter; after this change they are under a microsecond.
5. **The SIMD paths exist for x86-64 and AArch64 only,** with g++ or clang. Every other target has the scalar path. **Recommended:** confirm; WASM is Phase 5's.
6. **The first head layer skips blocks that are all zero,** and the kernel that reads every block stays in the table for tests and measurement. **Recommended:** confirm.
7. **An evaluator made without naming a path runs the widest one.** **Recommended:** confirm.
8. **Pooling writes into the head's input in place,** and placement, material and the past boards' sums stay scalar: none is large enough to gain. **Recommended:** confirm.
9. **The cross-check now holds two evaluators for each path,** about 175 MB on x86, and Fractal's suite takes 13 s where it took 6.5. **Recommended:** accept.
10. **NM4's colour swap is checked on positions outside Q8's alternative,** as in the evaluation's tests: that rule reads absolute turns and a swap moves the turn-zero board. **Recommended:** accept, as `G1b-features.md` already records.

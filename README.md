# Fractal

A CPU-only engine for 5D Chess With Multiverse Time Travel: alpha-beta search over whole turns, scored by an NNUE that reads the boards themselves. Written in C++20.

It is a standalone project. The rules engine was copied in once from Temporal-5D, and nothing in the build or in the running engine depends on that project or on any other engine.

## Status

Phase 1 of the [design spec](docs/SPEC.md) is under way. `main` has the rules engine and the net, but not yet the search or the protocol. The engine that plays is on the branch `phase-1c-search`; [Try the engine](#try-the-engine) says how to run it.

| Part | State |
| --- | --- |
| Phase 0: copy and review the rules engine | Done ([G0](docs/gates/G0.md)) |
| Phase 1, part a: make the rules engine faster and check it harder | In `main` ([G1a](docs/gates/G1a.md)). Rulings in its report are still open |
| Phase 1, part b: the net and its evaluation | In `main` ([G1b](docs/gates/G1b.md)). Rulings in its report are still open |
| Phase 1, part c: the search, the 5DUCI protocol and `bench` | Built on the branch `phase-1c-search`, in [pull request 10](https://github.com/Silicon-Spider/Fractal/pull/10). Not merged: one check is still to be settled, and rulings in its reports are open |
| Phase 2: self-play and the first trained net | Not started |

What `main` has today:

- **Rules.** Every legal turn, check and mate comes from the copied rules engine. On human games under 50 boards, building a turn generator and taking eight turns from it now takes about 22 µs, less than half what it took as copied, and gives the same answers. It is compared with independent implementations of the rules on a corpus of 768 game records.
- **Evaluation.** The net reads the pieces on each board, which pieces attack or defend which (within a board and across boards), and where each board stands in the multiverse. It runs in integers and gives the same result, bit for bit, on its scalar, AVX2, AVX-512 and NEON paths. An evaluation takes about 11 µs under 50 boards (one thread, AVX-512, on the project's desktop).
- **Nets.** No net has been trained yet. The only net of record is the bootstrap net, which is set by hand and knows material alone ([NETS.md](NETS.md)).

What `phase-1c-search` adds, as of 1 January 2027:

- **Search.** Alpha-beta over whole turns, with quiescence, a transposition table, pruning, time management and several threads. A mate is reported only when it is proven.
- **Protocol.** The program `fractal` speaks 5DUCI, a text protocol modelled on chess's UCI, and has `bench` and `eval` commands of its own.
- **Checks met.** At depth one it finds all 475 mates in one that are known in the start positions. In 1,000 self-play games, 861 ended in a mate or a stalemate and 139 at the limit on length, with none left undecided and no illegal turn.
- **Check still to be settled.** Evaluation may take at most half of the search's time. The latest reading is about 40% on positions under 50 boards, but there is no verdict yet on the full set of positions.

## Build and test

You need CMake 3.20 or later, Ninja, and g++ 13 or later or clang. The tests also need Python 3.12 or later and git. On Windows, build with MSYS2 ucrt64; the Python command there may be `py -3.12`.

```
cmake -S . -B build/engine -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/engine
python tools/run_tests.py --exe build/engine/t5d-tests --inventory tools/inventory/t5d-tests.tsv
python tools/run_tests.py --exe build/engine/fractal-tests --tests-dir tests --inventory tools/inventory/fractal-tests.tsv
```

`t5d-tests` is the suite copied with the rules engine, and `fractal-tests` is Fractal's own. Both build and pass with no submodule checked out.

Comparing the rules engine with other implementations does need the submodules. Fetch them with `python oracles/harness.py sync`, never with a recursive submodule update, then follow the commands in [AGENTS.md](AGENTS.md). [The harness's manual](oracles/README.md) explains what it checks.

## Try the engine

The search is only on its branch for now, so switch to that and build it:

```
git switch phase-1c-search
cmake -S . -B build/engine -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/engine --target fractal
build/engine/fractal
```

The program reads commands from the keyboard. These ask for its turn from the usual starting position after two seconds' thought:

```
position startpos
go movetime 2000
```

It prints a line for each depth it finishes, then `bestmove` and the turn. `quit` ends it. It needs no net file: unless the `EvalFile` option names one, it plays with the bootstrap net, which knows material alone, so don't expect strong play yet.

`build/engine/fractal bench` searches a fixed set of positions and prints a signature that is the same on every machine.

## Try the evaluation

Nets are kept out of git, so write the bootstrap net first. The last command prints what the file holds and whether the engine accepts it.

```
cmake -E make_directory build/nets
build/engine/fractal-net bootstrap build/nets/bootstrap-gen1.fnet --kinds gen1
build/engine/fractal-net info build/nets/bootstrap-gen1.fnet
```

To time evaluations on positions from human games, convert the game records once and run the cost tool over them:

```
python -I data/t0database/to_5dpgn.py build/t0db
build/engine/fractal-evalcost --records build/t0db --net bootstrap
```

## Where things are

| Path | What it holds |
| --- | --- |
| `engine/` | The rules engine copied from Temporal-5D, with its tests and the harness's adapter. Every file is listed in [PROVENANCE.md](PROVENANCE.md) |
| `include/fractal/`, `src/` | Fractal's own engine code: the net's inputs, the net and its evaluation |
| `tests/` | Fractal's own tests |
| `tools/` | Measurement tools, the net tool and the repository's checks |
| `data/` | Human games from t0database, and their split into start games and held-out games |
| `oracles/` | The harness that compares the rules engine with other implementations. Test-only: nothing outside it may use it |
| `docs/` | The design, the decisions, the rulebook, the measurements and the gate reports |

## Documents

- [Design spec](docs/SPEC.md) and [decision register](docs/DECISIONS.md)
- [Rulebook](docs/rules/README.md): the rules of 5D chess as the engine plays them
- [Gate reports](docs/gates): what each piece of work did, what it measured and what is still to be ruled on
- [Measurements](docs/MEASUREMENTS.md) and [nets](NETS.md)
- [Rules for agents and contributors](AGENTS.md), and [the procedures around the oracle harness](CONTRIBUTING.md)
- [Build prompt for the coding agent](docs/BUILD_PROMPT.md), and [the prompt that started Phase 0](docs/INITIAL_PROMPT.md), kept for the record

## Licence

AGPL-3.0 (see [LICENSE](LICENSE)); commits before 1 December 2026 were released under GPL-3.0. The human games from t0database keep their MIT licence, and the oracle harness's ftxi driver keeps the BSD 2-Clause notice for the part adapted from ftxi.

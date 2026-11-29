# G1a: item 6d, the realised state moved into the record

Item 6d of the review checklist (spec §3.3), as ruled on 29 November 2026: "the realised state moved into the record, not copied", with the record's vectors reserved at first use. Done the same day in two steps, each committed and checked alone. With it, item 6 is done. The measurements are entries 6 and 7 of `docs/MEASUREMENTS.md`.

## Summary

- **Heap allocations, on t0database turn starts under 50 boards:**

  | | As copied | After 6b | After 6d | Target |
  | --- | ---: | ---: | ---: | ---: |
  | Construction | 181.0 | 3.15 | 3.15 | 18 |
  | Eight-turn node | 518.8 | 107.43 | 87.88 | 95 for item 6; 51 after item 1 |

- **Item 6 meets its target,** as the ruling set it: the eight-turn node is at 87.88 against 95.
- **No answer changed.** After each step:
  - both pins hold;
  - legality by second routes agrees on all 22,761 turn starts, at eight and at twelve turns;
  - both suites pass, with the copied suite's long tests;
  - the commit tier passes.

  The nightly tier passes after the second step.
- **Times,** taken once the other project's test runs had ended, as the median of five runs because the machine was not quite steady: under 50 boards the eight-turn node is about 3% faster after both steps (23,933 to 23,183 ns); at 50 boards and more the difference is within the spread; construction and the first turn are unchanged (entry 6, "Entry 6's times").
- **What the pool keeps a thread is measured** (the ruling's first condition on the pool): one set holds 137 KB after the turn starts under 50 boards and 229 KB after all of them; 64 searches nested on the largest turn starts keep 2.9 MB (entry 7).

## The two steps

**Step 1, `407d5be`: a legal realised state moved into the record.**

- `SearchRun::record` has a second overload that takes its state by move. It reads what it needs first: whether the game started with an even number of timelines, as the ruling asks.
- The overload by reference now copies and calls the new one, so the callers that pass a state they still need record exactly as before. Those are the naive detector (`search.cpp:188`, the reference) and the detector's own start (`hypercuboid.cpp:246`, `s0_`).
- The realisation's visit takes the final state as the realisation's to give away, and moves a legal one into the record. At each of its four call sites the state is a local the caller doesn't read again:
  - the ordered regime's two places (`finish`, and the last-branch shape);
  - the free-order regime's `free_step`, whose state is `realise_free`'s copy of `s0_` or the previous level's copy.
- **The general regime gives the visit a copy.** Its walk's root can be `s0_`, and its states are read again after a visit. So the walk keeps copying, as `record` did before; its resume cursor, which visits nothing, copies nothing.
- **Effect:** the eight-turn node goes from 107.43 allocations to 99.42, the profile's figure for that copy.

**Step 2, `eb74faa`: the record's tables reserved at its first action.** At its first action the record reserves room for 16 actions in its tables: the states, and the kept actions with their texts and results. Each used to grow from one.

- **No budget moves:** the budget counts what the record holds (`kept_bytes`), not its room.
- **Effect:** the node goes from 99.42 to 87.88. That is more than the profile's 8.6, which counted three of the four tables' growth; the fourth, the kept actions, grows the same way.

## Faults planted

| Fault | Caught by |
| --- | --- |
| Step 1: the state's evenness read after the move, not before | **Nothing, and nothing can.** A defaulted move copies a `bool` member, so a moved-from multiverse still says whether the game started even. The code reads it before the move, as the ruling asks; a test cannot tell the difference |
| Step 2: the results table resized to 16 instead of reserved | The generator pin, and 11 of the copied suite's turn-generator tests |

Step 1's protection is the pins and legality by second routes, which compare every action recorded with the engine as copied. A state read after it was moved, where it mattered, would change what is recorded.

## The checks, and what they printed

| Check | Step 1 | Step 2 |
| --- | --- | --- |
| `t5d-tests` | 366 passed, 3 skipped; `--long` 372 | The same |
| `fractal-tests` | 25 passed; `--long` 26 | The same |
| `fractal-legality --verify`, 8 turns and 12 | 0 differences | 0 differences |
| `fractal-legality --ceilings` | 3.15 / 99.42, ceilings 5 / 104 | 3.15 / 87.88, ceilings 5 / 92 |
| `tools/check_provenance.py`, `tools/check_docs.py`, `harness.py verify` | ok | ok |
| `harness.py gate --tier commit` | Passed, 0 declined | Passed, 0 declined |
| `harness.py gate --tier nightly` | | Passed, 0 declined, two rulesets gated |

## What item 1 has to work with

The ruling asks for an estimate, before item 1 starts, of what item 1 as worded reaches. That estimate, and a proposed wording that takes in the state's timeline table, will be its own short report after the corpus change, as the order of work sets it.

## Rulings needed

None.

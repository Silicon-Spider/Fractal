# Prototypes behind docs/gates/ideas-2026-12-31-ray-scan.md

Our own work of 31 December 2026 and 1 January 2027, kept here so that the steps of that note can be built cleanly on the current
search. This branch is for reading: it has no history in common with the engine and is never merged.

- `part-b/`: the turn generator and detector of part B alone (points 1 to 6 of the note), a changed copy of
  `engine/src/hypercuboid.cpp` at `baa805f`. `proto.hpp` holds its switches; the set the note measured is
  `store+orders+unit+level+range+early+slots+redo`, with the generator's budget at 20,000.
- `steps/`: each later idea as a patch. D1 to D4 are against part B's tree, E against D's merged tree. `D2` is the mended form
  (`orders4` grows its steps); leave its switch `lent` out. In `D3` the short budget leaves the position's moves whole.
- `all/`: everything merged (parts A, B, D and E), with the tests that came with part E. The switches are in
  `all/engine/include/t5d/reuse.hpp`; the set measured is `node+-lent+facts+barren+steps+checkrep+carry`.
- `reports/`: what each builder and each attacker found, with figures, faults mended and what was tried and dropped.

Part A, the evaluation changes and the allocator are in the engine already (pull request 20). In the reports, `SCRATCH` stands for
a folder outside the repository. Test and timing tools are not here.

# Nets

Every net Fractal has made, with what it was made from and how it did [NL6]. A net is promoted only by the promotion test of spec §12.3, and the last good net stays the default.

Nets are not kept in git. Each entry says how its file is made or where it is kept, and gives the file's size and checksum, so that a file can be told to be the one recorded. `fractal-net info FILE` prints a file's header, both hashes and its checksum, and says whether this engine accepts it.

## bootstrap

The bootstrap net of spec §8.1 [NN8]: the material path alone, every other weight zero. It is not trained. It only has to make gen-1 games sensible, and it retires once gen 1 beats it [NQ1].

| | |
| --- | --- |
| Made | 3 December 2026, by `fractal-net bootstrap build/nets/bootstrap-gen1.fnet --kinds gen1`. The command writes the same bytes on every platform |
| File | 3,402,209 bytes |
| Checksum | `3e01963b5118f00e75397b8d8b3a2842` |
| Kinds held | Pawn, knight, bishop, rook, queen, king |
| Architecture hash | `b6041c4d7b3390af952ff510dc9e7916` |
| Feature-set hash | `4f786284c27c408282d251023f6d91cc` |
| Data | None |
| Settings | Material: pawn 100, knight 400, bishop 450, rook 350, queen 1,200, king 0, own positive and enemy negative, the same on every square and in every stack. Role weights: one over 1, 2, 3.5, 6.5 and 12 active timelines for mandatory, optional and opponent boards, a quarter of that for inactive ones, in fixed point with 65,536 as one |
| Offline gate | Does not apply: nothing was trained |
| Test matches | None yet |
| Report | `docs/gates/G1b-net-file.md`, `docs/gates/G1b-eval.md` |

The same net with all twelve kinds' rows, as `--kinds all` writes it, is 10,299,617 bytes with checksum `62cc606252d3a3595b3c93cd1aa52e5a`. Its rows for the six kinds outside gen 1 are zero, as §8.1 leaves them until a variant with those kinds is added.

## Test nets

`fractal-net test SEED OUT` writes the seeded random nets of NM14. They are test fixtures and not nets of record: every weight is random, and they exist so that the checks on the evaluation cannot pass on wrong features. They are not listed here.

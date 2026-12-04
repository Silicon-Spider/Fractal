# G1b: the net file

Part of step 5 of spec §14.2: the file a net is kept in [NL5], and the first entry of `NETS.md`. It is on `phase-1b-net`, after the evaluator (`docs/gates/G1b-evaluator.md`), under the same conditions as the parts before it: no copied file is changed, nothing rests on an open ruling of G1a's, and nothing trains.

**Result.** The format is built and tested, and the bootstrap net is a file.

- **A gen-1 net is 3.40 MB and a twelve-kind net 10.30 MB,** with 3,099,465 and 9,763,017 parameters: §8's 3.4 MB, 3.1M and 9.8M, and a little over its "about 10 MB".
- **A file read back is the net written,** field for field, and gives the evaluation's pinned scores.
- **A file is untrusted input.** Reading refuses it for any of fourteen kinds of reason, each named, and a header that claims a 4 GB payload is refused without allocating for it.
- **The two hashes are computed, not typed in,** and a guard fails if what they stand for changes while a hand-kept version number does not.
- **41 test cases** pass. 25 planted faults each fail a case that is not a pin.
- **The bootstrap net is the first entry of `NETS.md`:** 3,402,209 bytes, checksum `3e01963b5118f00e75397b8d8b3a2842`, the same bytes on every platform.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/net_file.hpp`, `src/net_file.cpp` | The format, written out byte by byte in the header; writing, reading and inspecting; the two hashes |
| `tools/net/fractal_net.cpp` | `fractal-net bootstrap OUT`, `fractal-net test SEED OUT`, `fractal-net info FILE` |
| `tests/test_net_file.cpp` | 41 cases |
| `NETS.md` | New: the net log of NL6, with the bootstrap net |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`: one more suite, `test_net_file.cpp`, 41 cases |

**The header is 101 bytes.** Every number is little-endian and is written and read a byte at a time, never by copying a structure, so a file is the same bytes on every platform.

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 8 | Magic: "FRACTNET" |
| 8 | 4 | Format version: 1 |
| 12 | 16 | Architecture hash |
| 28 | 16 | Feature-set hash |
| 44 | 4 | The piece kinds the file holds, one bit a kind: 0x03F for gen 1, 0xFFF for all twelve |
| 48 | 4 | Piece rows held |
| 52 | 4 | Relation rows held |
| 56 | 8 | The eight shifts |
| 64 | 4 | K |
| 68 | 5 | The stack map |
| 73 | 4 | Length of the provenance |
| 77 | 8 | Length of the whole file |
| 85 | 16 | Checksum of every byte but these 16 |

Then the provenance, UTF-8 text for the trainer to fill with a net's data and settings. Then the weights, in one fixed order: the piece rows of the kinds held and the piece bias; material for the same rows; the embedding layer; the live relation rows both of whose kinds are held, in ascending order, and the relation bias; placement; the five heads; the role weights.

- **A file holds only the rows of its kinds.** A net in memory has all twelve kinds' rows, and those a file does not hold are zero ("the rest stay empty", §7.2). The writer refuses a kind mask that would drop a row that is not zero.
- **The checksum and both hashes are MD5,** through the copied engine's own public header. It is a check against damage, not against tampering.
- **The architecture hash** is computed over every shape, width, cap and bound, the pooled vector's order, each table's element width, and `kPipelineVersion`, a number kept by hand for what constants cannot say, such as where the relation bias is added.
- **The feature-set hash** is computed over what §10 lists and a little more: the kinds held; the piece-row layout; every held live row's number; the displacement class of every step up to four; the Δt bucket of each difference; the centre distances; and `kReadingVersion`, kept by hand for the relation reading of §7.3.
- **Reading refuses,** naming the reason: a wrong magic; an unknown version; an architecture or feature-set hash that is not this engine's for the file's kinds; a kind mask that is empty or has a bit past the twelve; counts that do not follow from the mask; a length that is not what the header implies; a shift, K or stack-map entry out of range; provenance too long or not UTF-8; a wrong checksum; and last, a net whose bounds validation cannot prove. A refused file never yields a net.
- **The checks run in an order that names the fault:** a bad field is reported as that field, where a checksum-first order would call everything a bad checksum.
- **One routine walks the weights for both writing and reading,** so the two cannot disagree on the order of the tables.

## How it was made

- **The design is the session's;** one delegated agent built it from that design. A session restart interrupted it with the tests unwritten; the same agent was resumed and finished. The session then ran the suite, planted the faults again and ran the tool by hand.
- **It was written from the spec's text and the design.** No other engine was opened for this change, and no engine's net file format, header or loader was consulted.

## The sizes

| | Gen-1 kinds | All twelve |
| --- | ---: | ---: |
| Piece rows held | 1,152 | 2,048 |
| Relation rows held | 18,072 | 68,304 |
| Parameters | 3,099,465 | 9,763,017 |
| Bytes, without the provenance | 3,401,769 | 10,299,177 |
| The bootstrap net's file | 3,402,209 | 10,299,617 |
| §8's figures | 3.1M parameters, 3.4 MB | 9.8M, "about 10 MB" |

A file's weights are 522 bytes a piece row, 128 a relation row and 487,108 for everything else. No file this engine accepts is longer than 10,364,713 bytes, and a longer one is refused before it is read.

## The hashes

| | |
| --- | --- |
| Architecture, every mask | `b6041c4d7b3390af952ff510dc9e7916` |
| Feature set, gen 1 | `4f786284c27c408282d251023f6d91cc` |
| Feature set, all twelve | `ed66554862c46622447dbef34aadc4e1` |
| `kPipelineVersion`, `kReadingVersion` | 1 and 1 |

**The guard against a stale version.** One test pins the two version numbers together with the three hashes and with pins the earlier suites already hold: the rows of the random games' facts, the relation source's totals, and the evaluation's three score checksums. If the reading's pins move and the feature-set hash did not, it fails and says to raise `kReadingVersion`. If the evaluation's pins move and neither hash did, it says to raise `kPipelineVersion`. If a hash moves, it says to record the pin again, on purpose.

## Tests

| Cases | What they hold |
| --- | --- |
| Round trips | The bootstrap net with gen-1 kinds and with all twelve; two test nets; a net cut down to gen-1 kinds with weights everywhere a gen-1 file holds: bytes to net, equal field for field, and back to the same bytes |
| Sizes | Computed in the test from the shapes; the table above |
| The bytes are what the format says | The bootstrap gen-1 file's header, field by field against values written out in the test, with one number's byte order; and a second decoder written in the test that reads the weights in the documented order |
| Evaluation through a file | Nets read back give the evaluation's pinned scores. A gen-1 file's net scores each of the 596 positions that hold only gen-1 kinds as the twelve-kind net it was cut from does, and differs on all 227 others |
| Every refusal | Each planted alone on a good file, each naming its reason: truncation at every section's edge and at other offsets; bytes appended; one bit flipped at a spread of offsets through header and weights; a right checksum over a net validation refuses |
| Huge claims | A tiny file claiming a 4 GB payload is refused with no allocation over 16 MiB asked for |
| Writing refuses | A net not validated; a mask that would drop a non-zero row; bad provenance |
| The hashes | Different feature-set hashes for the two masks and one architecture hash; each of a list of shapes and edges changes its hash; the guard above |
| Pins | The size and checksum of both bootstrap files |

## Faults planted

Each was planted alone, by the agent and again by the session. Every one fails a case that is not a pin.

| Fault | Caught by |
| --- | --- |
| One field written big-endian | 26 cases, the round trips first |
| The same field big-endian in writer and reader | The header's byte order |
| The checksum not covering the header; not covering the weights | The bit flips; the header check |
| Two tables exchanged, in writer and reader alike | The second decoder |
| The kind mask ignored on reading | 20 cases |
| The relation rows of every kind written; every live row counted as held | The round trips; the sizes; the header |
| Bytes left over accepted | That refusal |
| A truncated file padded with zeros | Truncation |
| The architecture hash, or the feature-set hash, not checked | That refusal |
| The feature-set hash not depending on the mask | The two masks' hashes |
| Validation's refusals not acted on | A right checksum over a refused net |
| The provenance length trusted before it is checked | Huge claims; the bit flips |
| The stack map not written; a shift read into the wrong field | The round trips |
| The unmoved rows of kinds not held written anyway, in two forms | The sizes; the header; the round trips |
| The magic, the version, the counts, the total length or the UTF-8 not checked | Each its own refusal; huge claims |
| A dropped non-zero row not checked by the writer | Writing refuses |

A swap of two tables in the writer alone cannot be planted, since one routine orders both. The swap in both was planted instead, and only the second decoder sees it.

## The tool, by hand

- **`fractal-net bootstrap build/nets/bootstrap-gen1.fnet --kinds gen1`:** "wrote build/nets/bootstrap-gen1.fnet: 3402209 bytes, kinds 0x03f (P N B R Q K), checksum 3e01963b5118f00e75397b8d8b3a2842".
- **`fractal-net info` on it:** every field with this engine's own value beside it, both hashes "matches", the checksum "matches", the provenance, and "accepted".
- **`info` on a copy with one byte changed:** the same fields, then "refused: a wrong checksum", with the header's checksum and the bytes' own. It exits 1.
- **`fractal-net test 1 OUT --kinds gen1`** is refused and writes nothing: a test net has weights in rows a gen-1 file leaves out.

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors, g++ 16.2.0 (MSYS2 ucrt64) |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_net_file.cpp 41 0 0"; "total 166 0 0"; "inventory: 11 suites as recorded (fractal-tests.tsv)". The run takes 10.7 s, about 4 s of it this suite, which hashes 10 MB files many times |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "167 files of this repository"; "0 match(es) to settle, 3 waived" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` and `--ceilings` | "0 difference(s)"; build 2.15 against 4, the eight-turn node 40.81 against 45 |
| `fractal-relhist --records build/t0db --check-source` | Exit 0; the evaluation's checksums unchanged; "turn starts differing from the evaluation from scratch 0" |

- **Not run:** the nightly tier. No copied code changed.
- **Not built here:** clang, and nothing on Linux. The bootstrap files' pins have run on Windows with g++ only; CI's three other builds are the first to hold them on another platform.

## Rulings needed

The first five are the session's choices in the design; the rest are what the build had to decide. The format's version is 1 and no net of record is trained yet, so each is cheap to change now and dearer after G2.

1. **The checksum is MD5,** as are both hashes, through the copied engine's public header. It guards against damage. The alternative is a stronger hash, which would need new code. **Recommended:** confirm.
2. **Rows of kinds a file does not hold are zero in memory,** so a gen-1 net scores a position with other kinds as if those pieces had no weights. The alternative is to refuse such a position. **Recommended:** confirm for now, and decide with `G1b-features.md`'s ruling 9 when a variant with other kinds is added [NI7].
3. **Two version numbers are kept by hand,** `kPipelineVersion` and `kReadingVersion`, for what the hashes cannot compute, with the guard above. **Recommended:** confirm.
4. **The provenance is free UTF-8 text** of at most 65,536 bytes; empty is allowed, and nothing is normalised. The alternative is named fields. **Recommended:** confirm, and let G2's trainer set what goes in it.
5. **The file extension is `.fnet`,** and nets live under `build/nets/`, which git ignores. **Recommended:** confirm.
6. **"The net header lists the live rows"** (§7.2) is read as the kind mask and the two counts, with the rows themselves covered by the feature-set hash. The alternative writes all 19,224 row numbers into a gen-1 header, about 77 KB. **Recommended:** confirm.
7. **"Quantisation scales"** (§10) are the eight shifts and nothing else. The trainer's own scales, if it has any, would go in the provenance. **Recommended:** confirm.
8. **Any non-empty set of the twelve kinds is a mask,** each with its own feature-set hash. The alternative allows gen 1 and all twelve only. **Recommended:** confirm.
9. **The feature-set hash covers more than §10 lists:** also the piece-row layout, the relation slots, the unmoved kinds' order and the centre distances; and `kReadingVersion` also stands for views, roles and placement. **Recommended:** confirm, and say so in §10.
10. **A change to the test nets or to the test position set trips the guard,** since the evaluation's pins move. It then asks for a pin recorded again on purpose. **Recommended:** accept.
11. **Only format version 1 is read.** The version is not part of the architecture hash. **Recommended:** confirm until a second version exists.
12. **The stack map may send any class to any stack.** The alternative requires a class to be served by itself or a lower one, from §8's "served by its lower neighbour". **Recommended:** confirm the looser rule; the trainer chooses.
13. **Material is a section of its own,** after the piece bias, where NN13 calls it five more columns of the piece table. **Recommended:** confirm.
14. **The writer trusts a net's validated mark** and does not run validation again; the reader always runs it. **Recommended:** confirm.
15. **`fractal-net bootstrap` writes gen-1 kinds unless told otherwise,** and `test` all twelve. **Recommended:** confirm.
16. **§8's "about 10 MB" is 10.30 MB.** **Proposed:** say 10.3 MB at the next revision.
17. **The test program replaces the global `operator new` and `delete`,** forwarding to `malloc` and `free`, so that a test can watch the largest request while a hostile header is read. It applies to all of `fractal-tests`. The alternative is a seam in the reader. **Recommended:** accept, and look at it again with NM17's sanitiser builds, which interpose on the same operators.

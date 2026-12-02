# G1b: board records, the content cache and NM2

The third part of step 5 of spec §14.2: the `Evaluator`, which gives the evaluation from scratch (`docs/gates/G1b-eval.md`) without rebuilding every board at every call. It keeps a record for each board, builds a record from the board before it on the timeline, and caches records by the board's content (§8.2, §8.3). NM2 asks that it equal a from-scratch rebuild at every node. It is on `phase-1b-net`, under the same conditions as the parts before it: no copied file is changed, nothing rests on an open ruling of G1a's, and nothing trains.

**Result.** The evaluator is built and equals the reference everywhere it was tried.

- **On every t0database turn start,** 23,308 of them with one evaluator kept across all 733 games, none differs from the evaluation from scratch, with the bootstrap net or with a test net. CI now holds that on every push.
- **NM2 on synthetic trees:** 1,478 nodes with three nets, in tree order as a search visits them, and 3,768 in the long case, with caches from 1 entry to 16,384, forced collisions and shuffled orders. No field differs, the clip counters included.
- **84% of lookups hit.** A record that misses is built from its parent's by changing one or two squares in 99% of cases, and never more than four.
- **It takes half the reference's time:** about 31 µs a position for a net against 63 on t0database. The facts, the rows leaving the board and the head are now what is left.
- **17 test cases** pass. 28 planted faults each fail a case that is not a pin.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/evaluator.hpp`, `src/evaluator.cpp` | `Evaluator`, the per-board record, the cache, `lineage_parent`, `record_from_parent` |
| `include/fractal/eval.hpp`, `src/eval.cpp` | The royal flags, added to the reference and so to both paths. No score pin moved |
| `tests/test_evaluator.cpp` | 17 cases, and three long ones |
| `tests/eval_positions.hpp` | The evaluation tests' hand-built positions, moved unchanged so that both suites read one set |
| `tools/relhist/fractal_relhist.cpp` | `--check-source` also runs every turn start through an evaluator and fails if one differs from the reference |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`: one more suite, `test_evaluator.cpp`, 17 cases |

- **An evaluator is one thread's.** It is made from a validated net, which it holds by reference: a net is 10 MB and each search thread would otherwise carry its own. It throws if the net was edited and not validated again.
- **A board's record** (§8.2), for its content, in both views: the piece accumulator, the material of all five stacks, the embedding, and, once the board has been read as a head, the sum of its on-board relation rows with how many rows that sum holds. An entry is about 1.78 KB.
- **The cache** (§8.3) is keyed by the board's content hash and size. A hit is confirmed against the 64 squares, piece and unmoved flag, and the en-passant square; a key that matches the wrong board is a miss. It holds sets of four entries and replaces the least recently used of a set.
- **A record that misses is built from the lineage parent's:** the board before it on the timeline, or for a timeline's first board the one it branched from. The two boards are compared square by square, and the rows of the squares that differ come off and go on, in both views, in wrapping arithmetic. With no parent, or a parent not in the cache, it is built from scratch.
- **The on-board relation sum is kept with the board.** A board with an en-passant square serves only the colour to move on it that it was computed for, and every part serves only the rules it was computed under.
- **The rows leaving the board, and placement, are computed at every call** from the position's facts, and bounded as the reference bounds them: 250 less the rows the on-board part holds.
- **Whether a royal is attacked** (§6.1 step 3): one flag a colour, set when an attack reaches a royal of that colour, on any board, a passed copy included. It is in the reference's result and this one's.

## How it was made

- **The design is the session's;** one delegated agent built it from that design, and the session read its interface, ran the suite, planted the faults again and ran it over t0database.
- **It was written from the spec and from what is in this repository.** No other engine was opened for this change, and no engine's accumulator, cache or transposition code was consulted.

## NM2

**On t0database** (`fractal-relhist --records build/t0db --check-source`, MEASUREMENTS entry 16): every turn start of every record in file order, through one evaluator a net with 16,384 entries.

| | |
| --- | ---: |
| Turn starts | 23,308 |
| Differing from the evaluation from scratch, either net | 0 |
| Lookups | 168,811 |
| Hits | 142,175 (84.2%) |
| Records built from a parent | 26,634 |
| Records built from scratch | 2 |
| Evictions | 10,982 |
| Squares changed from the parent: 1, 2, 3, 4, more | 3,414, 22,879, 7, 334, 0 |

- **§8.2's "at most four squares" holds:** 86% of the parent builds change two squares, as a move does; 13% one, as a piece leaving or arriving across boards does; 334 four, as a castling does.
- **Two records in 23,308 positions are built from scratch.** A game's first board is the last game's, so it hits.

**On synthetic trees,** in the test: the 812 turn starts of the seeded random games, then below every 18th of them the first turns the generator yields and a few of theirs, in tree order, and 11 positions built by hand.

| Check | Evaluations compared |
| --- | ---: |
| Three nets, one evaluator each, 16,384 entries | 4,467 |
| Six caches: 1, 4 and 16 entries; every board in one set; every hash equal | 2,958 |
| Reversed and shuffled orders | 2,956 |
| The reference's pins through the evaluator | 2,469 |
| The long case, the tree below every third turn start, six caches | 22,608 |

Every field of the result is compared, the clip counters too: a record keeps the clips it met when it was built and adds them whenever it is read.

## Does a board's on-board part depend on the board alone?

§7.3 says a head's same-board relations depend only on that board, and the cache rests on it. It was tested: each head's on-board facts against every other place the same content was met, and against that content alone on a timeline with each colour to move.

- **It holds within any one set of rules.** Under the five rule sets the random games use: 2,089 head readings of 1,573 contents, none differing. Under the default and each of the 20 yes-or-no rule options turned alone: none.
- **Q8's alternative does not break it.** It reads absolute turns, but not for moves within a board.
- **The en-passant care is needed.** All 8 contents with an en-passant square give other facts when the other colour is to move there.
- **It does not hold across rules.** A white brawn beside a black pawn that has just stepped two takes it en passant with `en_passant_brawns` on and not with it off. So a part is tagged with the rules it was computed under, and an evaluator carried from one ruleset to another recomputes.
- **Not tested:** the five rule options that are not yes or no (activation, initial credit, mandatory boards, reactivation, the double-step right).

## The royal flags

- **Seven positions built by hand** give the flags expected, from both paths: a royal attacked on its own board, through a passed copy, across timelines; a royal queen; a common king; royals defended and not attacked; nothing attacked.
- **Under the default rules the flag covers every check,** as §7.3 says: of 253 turn starts of the random games, 66 are in check and all 66 have the mover's flag set. 3 have it set without check.
- **Under the alternatives** the same: 559 turn starts, 156 in check, none without the flag, 7 with the flag and no check.

## Tests

| Case | What it holds |
| --- | --- |
| Every node | NM2 on the synthetic trees, three nets |
| Tiny caches and collisions | The same with 1, 4 and 16 entries, with every board forced into one set, and with every hash equal, so that confirmation alone keeps it right |
| Order | Reversed and shuffled orders give the same results |
| A record from a parent, on the games and by hand | Equal to the record from scratch, field by field: every board of the games that has a parent, and pairs built by hand differing on 1, 2, 4 and many squares, on an unmoved flag alone and on an en-passant square alone |
| The parent update wraps | A net built to pass 16 bits in the middle of an update |
| A branch; no cached parent | A timeline's first board is built from the board it branched from; a board whose parent is not cached, from scratch |
| The en-passant care | One board read with White to move and then with Black through one evaluator |
| The rules in the key | The brawn position above under both settings through one evaluator |
| On-board parts | The section above |
| Least recently used | Which entry of a set is replaced |
| The royal flags, by hand and on the games | The section above |
| Pins | The reference's score pins, reproduced |

## Faults planted

Each was planted alone, by the agent and again by the session. Every one fails a case that is not a pin. Five leave every evaluation right and are caught by what the evaluator reports of itself; they are marked.

| Fault | Caught by |
| --- | --- |
| Confirmation skipped on a hit | Tiny caches and collisions; the en-passant care |
| The unmoved flag left out of the comparison with the parent | Every node; order; a parent by hand |
| The en-passant square left out of confirmation | The en-passant care |
| One view alone updated from the parent; material not updated; rows put on and not taken off; the embedding not recomputed | Every node; tiny caches; order; a parent on the games and by hand; a branch |
| Saturating in the parent update | The parent update wraps |
| The parent taken from the wrong timeline (results right) | A branch, by the lineage and the count of builds |
| The on-board sum reused across the en-passant care | The en-passant care |
| The on-board row count not kept; the allowance one too many | Every node; on-board parts; tiny caches; order |
| The relation bias stored in the kept sum and added again | Every node; on-board parts; the en-passant care; the rules in the key |
| A stale record returned after eviction | Nine cases |
| A slot's key alone not updated (results right) | The same nine, by `find` and the counts |
| The least recently used not the one replaced; a hit not marked used (results right) | Least recently used |
| A past board's record used for a head without its relation part | Every node; tiny caches; order |
| The royal flag taken from defences too | The flags by hand; the reference's second evaluator |
| The rules left out of the key | The rules in the key |
| The on-board overflow, or a past board's clips, left out of the counters | Every node; order |
| On-board told from leaving by `dl` alone | Every node; on-board parts; order |
| A relation part computed and never kept; the parent never probed; a built entry left marked empty (results right) | Every node and others, by the counts |
| A from-scratch build keeps the slot's old relation part | Tiny caches |
| A parent build keeps the parent's relation part | Every node; on-board parts; a parent by hand |

## What it costs

Rough, one or two runs each; none is NM6's measurement.

| | Microseconds a position, one net |
| --- | ---: |
| The reference, on the random games | 107 to 109 |
| The evaluator, first pass over them (80% hits) | 53 to 54 |
| The evaluator, second pass (every lookup hits) | 42 to 43 |
| The reference, on t0database | about 63 |
| The evaluator, on t0database (84% hits) | about 31 |

Where the evaluator's time goes on the random games, warm: reading the facts 13 µs, the records 0.4, the rows leaving the board 12, pooling and the head 17. Cold, the records take 11.5. So what is left is the relation scan through movegen and the two parts the SIMD paths are for.

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors, g++ 16.2.0 (MSYS2 ucrt64) |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_evaluator.cpp 17 0 0"; "test_eval.cpp 20 0 0"; "total 125 0 0"; "inventory: 10 suites as recorded (fractal-tests.tsv)". The run takes 6.5 s, 1.9 s of it this suite |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "163 files of this repository"; "0 match(es) to settle, 3 waived" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` and `--ceilings` | "0 difference(s)"; build 2.15 against 4, the eight-turn node 40.81 against 45 |
| `fractal-relhist --records build/t0db --check-source` | "turn starts differing from the evaluation from scratch 0"; the reference's checksums 16000372583468422575 and 16538610305817644518, as before; the histogram "EQUAL"; "0 on dead rows" |

- **Not run:** the nightly tier. No copied code changed.
- **Not built here:** clang. CI's clang job builds the new files with warnings as errors.
- **CI's cross-check step** now takes about 6 s: it evaluates every turn start four times.

## Rulings needed

The first three are the session's choices in the design; the rest are what the build had to decide.

1. **Sets of four entries, the least recently used replaced.** The capacity rounds down to a multiple of four, and a set is the hash modulo the number of sets. §8.3 says only "bounded and evicts". **Recommended:** confirm; the search's memory setting sizes it in part c.
2. **The on-board part remembers the colour to move** when its board has an en-passant square, and the rules it was computed under. §7.3's "depend only on that board" holds within one ruleset and with that care, and not otherwise. **Recommended:** confirm, and say so in §7.3 at its next revision.
3. **The royal flags are not kept in the record,** where §8.2 says the record notes them. They come from the facts, which are read at every call. They would move into the record with a scan of one board. **Recommended:** accept for now.
4. **The on-board part comes from the position's facts, not from a scan of the board alone** (§8.2's "rescanned from the board itself"). The facts are read whole at every call anyway. **Recommended:** accept; a dedicated scan is §3.3 item 4's later step.
5. **The key holds no net.** An evaluator serves one net, held by reference. The alternative is a net's identity in the key. **Recommended:** confirm.
6. **A key that matches the wrong board does not end the search of its set.** **Recommended:** confirm.
7. **The counters equal the reference's,** at 16 bytes a record. The alternative counts only the clips met at the call. **Recommended:** confirm: every field can then be compared.
8. **The parent is the lineage parent and nothing further back.** If it is not cached the board is built from scratch. **Recommended:** confirm.
9. **Looking a parent up does not mark it used** and is not counted as a lookup. **Recommended:** confirm.
10. **The record keeps all five stacks' material,** not the one in use. **Recommended:** confirm: a board's record must serve any position it stands in.
11. **An entry is about 1.78 KB,** so 16,384 entries are 29 MB a thread. **Recommended:** note it for the memory setting.
12. **The colour that tags an en-passant part is the colour to move on that board,** not the game's mover. **Recommended:** confirm.
13. **The five rule options that are not yes or no are untested** for ruling 2's claim. **Recommended:** test them before a variant that sets one is added [NI7].

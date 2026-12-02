# G1b: the relation-fact source

Step 4 of spec §14.2, the first of part b: a Fractal-owned source that gives every relation of §7.3 from the unchanged movegen API (§3.3 item 4). It is on `phase-1b-net`, cut from `phase-1a-rules` at `ad4d0ba`, and was begun while G1a's rulings are open, on the conditions a delegate set (`docs/gates/G1a.md`): no copied file is changed, nothing rests on an open ruling, and nothing trains.

**Result.** The source is built and tested, and it reproduces G0's relation histogram exactly.

- **On G0's 507 start games** it gives 2,496,465 relations over 15,387 turn starts, 245,320 of them attacks and 1,254,802 inputs: the figures of MEASUREMENTS entry 2 to the last digit (entry 12). All 47,026 tuples of the histogram agree with Phase 0's tool, count by count.
- **On every t0database record** the two agree as well: 3,791,525 relations over 23,308 turn starts. CI now holds them equal on every push.
- **13 test cases** pass, seven of them positions worked by hand from the rulebook. 20 planted faults each fail at least one.
- **No copied file changed.** The copied suite, both pins, the ceilings and the commit tier are as before.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/relations.hpp` | `RelationFact`, `is_input`, `relation_facts`, and the reading written out |
| `src/relations.cpp` | The source: 247 lines |
| `tests/test_relations.cpp` | 13 cases |
| `CMakeLists.txt` | A new static library, `fractal_core`, which the tests and `fractal-relhist` link |
| `tools/relhist/fractal_relhist.cpp` | `--check-source`: the histogram built again from the library and held equal to the tool's own |
| `.github/workflows/ci.yml` | That check as a step of both engine jobs |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`: one more suite, `test_relations.cpp`, 13 cases |

- **These are the first files of Fractal's own engine code,** and the spec names no place for them. They are in `include/fractal/` and `src/`, in namespace `fractal` (ruling 1).
- **A fact** is one relation: the attacker (piece, square, the timeline and half-turn of its head board, whether it was read from a passed copy), the victim (piece, square, timeline, the half-turn of the real board it stands on, whether movegen reached it on a copy, whether that board is a head), whether the capture is en passant, the displacement `dl` and `dt` as movegen gave it, and whether the reading was on the passed multiverse.
- **The reading is §7.3's.** Each colour's passed multiverse is the real one with an unchanged copy, without its en-passant square, after every head on which that colour is not to move. The mover's pieces on heads where the mover is to move are read on the real multiverse. Everything else is read on its colour's passed multiverse, from the head where that colour is to move there and from the copy where it is not.
- **Attacks are movegen's capture moves,** a promoting capture once; defences are movegen's Defence relations. A victim reached on a copy is reported on its timeline's real head.
- **It reports defences onto history boards too,** marked as not inputs. `is_input` is §7.3's "which relations": every attack, and a defence only onto a head. NQ7 predicts that the others do not help, and NM12 needs them to test it (ruling 2).
- **It implements no rule and no index.** Mapping a fact to a feature row is the featuriser's, in step 5.
- **A broken contract throws.** Anything movegen's contract rules out, such as a capture with no captured piece or a defence onto an empty square, raises `std::logic_error` naming it. Nothing is skipped silently. None fired over 812 synthetic turn starts or t0database's 23,308.

## How it was made

- **The design is the session's;** one delegated agent built it from that design, and the session read the code, ran the suite and planted the faults again itself.
- **The idea is Fractal's own:** the reading G0 ruled (§7.3), as Phase 0's tool `fractal-relhist` already made it for its histograms. No other engine was opened for this change.
- **Test positions are worked from the rulebook** and plain chess, with every expected fact written out in a comment beside its case.

## Tests

| Case | What it holds |
| --- | --- |
| Standard's start | 40 facts, all defences and all inputs: the 20 plain chess gives each side. White's are read on the real board; Black's from the copy, every victim counted on the head |
| 1. e4 d5 | 79 facts: the two pawns attack each other; 33 defences onto the head; 44 one turn back onto history, none an input, 8 of them a piece defending its own earlier self |
| Two timelines, after a knight's jump back in time | Relations across timelines in both directions, with `dl`, `dt`, the victim's real half-turn and whether it is on a head checked for each |
| En passant | The victim's square is the captured pawn's, not the square moved to |
| A passed copy has no en-passant square | A board built by hand: one en-passant fact when its colour is to move, none when it is read from the copy |
| A promoting capture | One fact, whether movegen lists it once or four times |
| An inactive timeline's history under Q20 | One attack under the default, none under the alternative |
| Attacks by two routes | On seeded random games: the mover's attacks equal the captures of `generate_moves`, and every colour's equal the captures of `append_moves_from` piece by piece on a passed multiverse the test builds itself |
| A defence is the capture it would be | The own piece is recoloured on its board and the reading made again: the captures that now land on it come from exactly the pieces that defended it. About 28,000 recolourings, on heads and on history boards |
| Once each, in the documented order | No fact twice; White's then Black's, by ascending timeline, attacks then defences |
| Relations never change the moves | `append_moves_of` lists the same moves with relations asked for and without |
| A broken contract throws | Moves and relations movegen never makes, handed to the step that reads them |
| The totals are pinned | Counts and a hash of every fact in order, for a later scan to be held equal to |

**The random games** are 27 seeded games over nine set-ups, the ones `tests/test_legality.cpp` uses, played to 60 boards under the default rules and four alternatives. The thirteen cases take about 0.5 s.

**The pins,** recorded from this implementation: 812 turn starts; 16,714 attacks; 130,891 defences onto heads; 116,275 onto history boards; 134,102 facts read from a copy; 191,740 leaving the attacker's board; hash 7774459719347857020.

## Faults planted

Each was planted alone in `src/relations.cpp`, by the agent and again by the session, and each fails the cases named.

| Fault | Caught by |
| --- | --- |
| Every colour read on the real multiverse | The start; 1. e4 d5; two timelines; two routes; recolouring; once and order; the pins |
| The mover's own heads read on its passed multiverse | Two timelines; two routes; recolouring; once and order; the pins. The source's own guard throws |
| The same, with that guard removed | Two timelines; two routes; once and order; a broken contract; the pins |
| The other colour's own heads read on the real multiverse | Two timelines; Q20; two routes; once and order; the pins |
| The en-passant square kept on the copy | The copy's en-passant case only (below) |
| A promotion counted once a promotion piece | The promotion; two routes; once and order; a broken contract; the pins |
| A victim on a copy left at the copy's half-turn | The start; 1. e4 d5; two timelines; two routes; recolouring; once and order; the pins |
| A copy not counted as its head | The start; 1. e4 d5; two timelines; two routes; the pins |
| The inactive-timeline list not passed | Q20; two routes; once and order; the pins |
| `dt` in half-turns | 1. e4 d5; two timelines; Q20; two routes; the pins |
| `dl` reversed | Two timelines; two routes; the pins |
| Defences dropped | The start; 1. e4 d5; two timelines; two routes; recolouring; once and order; the pins |
| X-rays included as defences, in two forms | The start; 1. e4 d5; two timelines; recolouring or en passant; once and order; a broken contract; the pins |
| The en-passant victim's square taken as the destination | En passant; the copy's en-passant case; two routes; recolouring; once and order; the pins |
| The same, with the victim check removed | En passant; the copy's en-passant case; two routes; once and order; a broken contract; the pins |
| History defences marked as inputs | 1. e4 d5; two routes |
| The two colours' order swapped | The start; once and order; the pins |
| A repeated capture that is no promotion folded silently | A broken contract |
| The attacker's half-turn taken from the copy | The start; 1. e4 d5; two timelines; two routes; the pins |

"Relations never change the moves" caught none: it tests movegen, not the source.

**The check against Phase 0's tool was given five of them** on the start games. It fails on three: every colour read on the real multiverse, `dt` in half-turns, and history defences marked as on a head. It passes on two, and both are expected:

- **A promotion counted once a promotion piece.** t0database's games promote to a queen only, so movegen lists each promoting capture once.
- **The en-passant square kept on the copy.** It can change no fact in a position a game reaches (finding 1). Only the board built by hand catches it.

## What was found

1. **The copy's en-passant square never changes a fact in a reachable position.** A board gets the square only from a double step, so the colour that is passed there is the one that made it, and the pawn it could take that way would stand on the square its own pawn just left. §7.3's "without its en-passant square" stays as it is; it matters on boards built by hand.
2. **A head where the other colour is to move keeps its square.** Such heads are ones the mover has played ahead of the present. The other colour is read there from the head itself, and an en-passant capture it has there is a fact. §7.3 implies this and does not say it.
3. **Under Q19's alternative a defence is not "the capture it would be".** With `past_self_blocks` off, movegen's slide passes a piece's own earlier self of the same kind and records no defence of it, where an enemy there would be captured. Under the default the two agree, and the recolouring test holds under the default, Q8 and Q20. No test runs Q19's alternative (ruling 3).
4. **`dt` is movegen's, from the board read to the board reached.** Where an attacker is read from a copy and its victim stands on another timeline's real head, `dt` is not the difference of the two real half-turns, which would be odd. A queen on a head at half-turn 5, read from the copy at 6, reaches a head at half-turn 4 with `dt` of one turn back. §7.3's displacement classes are stated on this basis already ("from the board the attacker is read on"); G0's histogram keys carry both.

## What it costs

Not measured here. `fractal-relhist` takes 0.86 s over t0database's 23,308 turn starts without the check and 1.35 s with it, so the source and a map update for each of its facts, about 163 a position, together cost about 21 µs a position. That is a bound, not a measurement: NM6's cost of the attack channel is step 7's.

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors, g++ 16.2.0 (MSYS2 ucrt64) |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_relations.cpp 13 0 0"; "total 67 0 0"; "inventory: 7 suites as recorded (fractal-tests.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing". The new directories hold no copied file, so no row is asked for |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "150 files of this repository"; "0 match(es) to settle, 3 waived" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` | "23308 positions; 446424 scans compared"; "0 difference(s)" |
| `fractal-legality --ceilings` | "build 2.15 ... ceiling 4.00: ok"; "K turns 40.81 ... ceiling 45.00: ok" |
| `tools/t0db_labels.py` | "variants.tsv: as recorded (18 games)" |
| `fractal-relhist --records build/t0db --check-source` | "3791525 relations (372413 attacks); 1914428 are inputs, 515046 of them leaving the attacker's board; positions whose count differs 0; histogram EQUAL to this tool's own" |
| The same on the start games, `--as-source` records | "2496465 relations (245320 attacks); 1254802 are inputs, 331516 of them leaving the attacker's board"; equal |

- **Not run:** the nightly tier. No copied code changed, and NM1 asks for it before a change to copied code merges.
- **Not built here:** clang. CI's clang job builds the new files with warnings as errors.

## Rulings needed

1. **Where Fractal's own engine code lives.** `include/fractal/` and `src/`, namespace `fractal`, library `fractal_core`, with its tests beside the others in `tests/`. The session chose it; the spec names no place. **Recommended:** confirm, before step 5 adds more files there.
2. **Defences onto history boards are reported, marked as not inputs.** The alternative is a source that gives §7.3's inputs alone and is widened when NM12 tests NQ7. **Recommended:** keep them: the reference then serves that test unchanged, and `is_input` is one line.
3. **Q19's alternative.** Under it movegen's defences are not the spec's definition (finding 3). **Proposed:** nets are trained and tested under the default reading of Q19 only, and §7.3 says that a defence is what movegen records. **Recommended:** yes; nothing is needed while the default stands.
4. **Two sentences for §7.3,** at its next revision: that a head where the other colour is to move is read with its en-passant square (finding 2), and that the displacement runs to the board the victim is reached on, copy or not (finding 4). **Recommended:** add them.

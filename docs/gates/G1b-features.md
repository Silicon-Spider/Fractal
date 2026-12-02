# G1b: the feature index

The first part of step 5 of spec §14.2: the index of the net's inputs (§7). It says which row a piece, a relation or a placement feature is, in each colour's view, and which relation rows can fire at all. It holds no weights and does no arithmetic on them. It is on `phase-1b-net`, after the relation-fact source (`docs/gates/G1b-relations.md`), under the same conditions: no copied file is changed, nothing rests on an open ruling of G1a's, and nothing trains.

**Result.** The index is built and tested, and every count the spec states comes out of the engine exactly.

- **68,304 live relation rows of 110,592,** 18,072 of them among the gen-1 kinds: the spec's figures, with the live-row map read from the engine's move generator and from no table.
- **On every t0database record,** 3.8 million relations in each view, no input lands on a dead row. CI now holds that on every push.
- **The Δt buckets of G0's start games are reproduced:** 611 / 17,611 / 1,663 / 1,375 / 1,853 / 2,089 over 25,202 head boards, MEASUREMENTS entry 2's figures.
- **21 test cases** pass. 22 planted faults each fail at least one.
- **§7 left twelve things to decide.** They are rulings 1 to 12, each with what was chosen and the alternative.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/features.hpp` | Every definition below, written out with its spec section, and the interface |
| `src/features.cpp` | The index, the reach read from movegen, the live-row map, roles and placement |
| `tests/test_features.cpp` | 21 cases |
| `tests/relation_games.hpp` | The seeded random games, moved out of `test_relations.cpp` so both suites share one copy. The relation tests' 13 cases and pins pass unchanged |
| `tools/relhist/fractal_relhist.cpp` | `--check-source` also maps every fact to its row in both views, and holds each head board's role to Phase 0's |
| `tools/inventory/fractal-tests.tsv` | Recorded again by `--write-inventory`: one more suite, `test_features.cpp`, 21 cases |

- **Views** (§7). Each input is built once in each colour's view. A piece is own or enemy, and Black's view mirrors ranks within the board's height. Every index taken from a square, zones included, is taken after the mirror. The engine already numbers squares rank × 8 + file on every board size, so only the mirror needs the height.
- **Piece rows** (§7.2): 2,048 a board and view. Kind × side × 64 squares, then the unmoved flag of king, rook, pawn and brawn × side × 64. Those four are the kinds the engine keeps the flag on.
- **Relation rows** (§7.3): attacker kind × side × victim kind × side × 192 slots. A slot is the victim's square on the attacker's own board, or a 2×2 zone in one of the eight classes that leave it. The nine classes come from `dl` and `dt` as the relation source gives them.
- **The live-row map** numbers the rows that can fire, in ascending order. A row is dead by the first of four reasons:
  1. **Unreached:** movegen never makes it.
  2. **Promotion rank:** its victim would stand on the rank where its kind promotes.
  3. **Time-only defence:** such a relation always lands on a history board, where a defence is not an input.
  4. **Symmetric half:** on one board, an enemy piece attacking an own piece of the same kind. Each view records the pair once, as own attacks enemy.
- **The reach is the engine's** [P2]. What each kind and side captures onto, on its own board and in each class across boards, is read from movegen once, in about 6 ms, and kept. Which kinds promote, and on which rank, is read the same way: the library holds no list of pawn and brawn. The map derived for White's view must equal the one derived for Black's, and does.
- **A fact's row.** A defence onto a history board has none. An input on a row dead by reason 4 is the dropped half of a pair. An input on a row dead by reasons 1 to 3 contradicts the engine's reach or the reading, and throws naming the fact.
- **Roles and placement** (§7.1, §7.4): a head board's role, a past board's (near, far or none), and the five placement features, 18 values in one block.
- **Not here:** listing a whole position's features, the cap on relations a board, accumulators, the feature-set hash and the net file. They are the next parts of step 5.

## How it was made

- **The design is the session's;** one delegated agent built it from that design, and the session read the interface, ran the suite, planted the faults again and added the placement check to the tool itself.
- **The ideas are Fractal's own:** §7 as ruled after G0, and the probe and row count of Phase 0's `fractal-relhist` and `tools/relations_g0.py`. No other engine was opened for this change.

## The counts

| Count | The spec's figure | From the engine |
| --- | ---: | ---: |
| Full relation rows | 110,592 | 110,592 |
| Live | 68,304 | 68,304 |
| Live, on the attacker's own board | 28,752 | 28,752 |
| Live, across boards | 39,552 | 39,552 |
| Live among the gen-1 kinds | 18,072 | 18,072 |
| Of them, on the own board and across | 8,472 and 9,600 | 8,472 and 9,600 |
| Dead by reach and promotion rank | 32,832 | 32,832 |
| Time-only defence rows dropped | 8,832 | 8,832 |
| Of them, gen-1 | 2,304 | 2,304 |
| Symmetric halves dropped | 624 | 624 |
| Piece rows | 2,048 | 2,048 |
| Piece rows of the gen-1 kinds | 1,152 | 1,152 |

- **G0's split of the 32,832** holds too: 25,344 across boards, 6,912 on the own board and 576 on the promotion rank.
- **What each kind reaches** is G0's table ("What the probe reaches, by kind"), by two routes and for both colours, and every class a kind reaches covers all 16 zones.

## On real games

`fractal-relhist --check-source`, on the relabelled records and on G0's start games (MEASUREMENTS entry 13):

| | G0's 507 start games | Every record, relabelled |
| --- | ---: | ---: |
| Inputs on live rows, White's view | 1,248,131 | 1,904,618 |
| Inputs on the dropped half of a pair, White's view | 6,671 | 9,810 |
| The same two, Black's view | 1,248,135 and 6,667 | 1,904,617 and 9,811 |
| Inputs on dead rows, either view | 0 | 0 |
| Live rows that fire at least once | 9,726 | 10,805 |
| Head boards | 25,202 | 38,110 |
| Δt: behind, 0, 1, 2, 3-4, 5+ | 611, 17,611, 1,663, 1,375, 1,853, 2,089 | 777, 26,740, 2,568, 2,118, 2,678, 3,229 |
| Head roles differing from Phase 0's reading | 0 | 0 |

- **The 6,671 halves** of White's view on the start games are G0's own count of relations on its dropped rows.
- **The two views differ by four halves** on the start games and by one over every record: en passant is not mutual (ruling 8).
- **Every row that fires is a gen-1 row,** as t0database holds no other kind. 54% of the 18,072 fire in the start games and 60% over every record.

## Tests

| Cases | What they hold |
| --- | --- |
| The counts, in four cases | The table above, each figure its own check: relation rows, gen-1 rows, piece rows, and the live rows numbered in full-row order |
| What each kind reaches | G0's table, by a route of the test's own: quiet moves on empty boards and captures among enemies through `generate_moves`, and a lone victim captured from d4 in each class |
| Promotion ranks; one reach for both views | The rank each kind and side promotes on, from the engine; White's map equal to Black's |
| Displacement class edges | Each of the nine classes at both sides of every edge |
| A hand-built position and its colour swap | Colours exchanged, ranks mirrored and timelines negated: the same rows with the views exchanged, for pieces, relations and placement |
| Every random turn start and its swap | The same on the seeded games. 59 turn starts under Q8's alternative are left out: that rule reads absolute turns, and a swap moves the turn-zero board |
| Hand-worked rows, in three cases | Standard's start, 1. e4 d5 and the two-timeline position: the piece rows of each view and the rows of named facts, worked in comments |
| Every input of the random games | Lands on a live row or on the dropped half of a pair |
| A contradiction throws | An input handed over on a dead row |
| Roles and placement, in four cases | Every role and every value of every feature, on multiverses built by hand: an inactive timeline behind the present, a game starting on two timelines, a new branch with a short past, Δt at each edge |
| Two pins | A hash of the live-row map, and of the rows of the random games' facts |

**The pins,** recorded from this implementation: the live-row map's hash 33311638296166437; on the random games, both views together, 293,308 live facts, 232,550 not inputs and 1,902 halves, hash 128716736352702987.

## Faults planted

Each was planted alone, by the agent and again by the session. Each fails the cases named; the two pin cases are left out unless nothing else failed.

| Fault | Caught by |
| --- | --- |
| The rank mirror left out of Black's view | 15 cases |
| The mirror within 8 ranks, not the board's height | The swap over random games |
| Zones taken before the mirror | Both swap cases; 1. e4 d5; two timelines |
| Own and enemy exchanged | What each kind reaches; promotion ranks; one reach for both views; the three hand-worked; a contradiction |
| The timeline-only edge off by one | The class edges |
| The time-only edge off by one | The counts; what each kind reaches; the start; the class edges |
| The both-class edge off by one | What each kind reaches; the class edges |
| Time-only defences kept live | The counts; the start; 1. e4 d5; a contradiction |
| The symmetric drop on the wrong half | 1. e4 d5; a contradiction |
| The symmetric drop across boards too | The counts; the start; every input of the random games |
| The promotion rank from the wrong colour | The counts; 1. e4 d5; every input of the random games; a contradiction |
| Unmoved rows: knight for brawn | The piece-row counts; both swap cases |
| Unmoved rows: rook before king | The start; 1. e4 d5 |
| Role precedence: inactive after optional | Roles and placement |
| Δt rounded down | The Δt edges; roles and placement |
| Distance without the two-timeline rule | The swap over random games; the two-timeline distance |
| Near and far exchanged | Past roles |
| Owner by absolute colour, not by view | Both swap cases; roles and placement |
| The gen-1 subset takes either kind, not both | The gen-1 counts |
| A history defence given a row like an input | 1. e4 d5; two timelines; every input of the random games; a contradiction |
| Unreached rows kept live | The counts; the start; 1. e4 d5; a contradiction |
| Reach across boards read from the wrong boards | 15 cases |

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors, g++ 16.2.0 (MSYS2 ucrt64) |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_features.cpp 21 0 0"; "test_relations.cpp 13 0 0"; "total 88 0 0"; "inventory: 8 suites as recorded (fractal-tests.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "154 files of this repository"; "0 match(es) to settle, 3 waived" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify` and `--ceilings` | "0 difference(s)"; build 2.15 against 4, the eight-turn node 40.81 against 45 |
| `fractal-relhist --records build/t0db --check-source` | The histogram "EQUAL to this tool's own"; "0 on dead rows" in both views; roles differing 0 |

- **Not run:** the nightly tier. No copied code changed.
- **Not built here:** clang. CI's clang job builds the new files with warnings as errors.

## Rulings needed

Each is what §7 left open, what was built, and the alternative. None changes a count above.

1. **"The present"** is the engine's `GameState::present()`, the half-turn of the earliest head among active timelines, and Δt is the head's half-turn less that. **Recommended:** confirm.
2. **"Rounded up."** A head behind the present, by any number of half-turns, is "behind"; otherwise the whole turns are the half-turns divided by two and rounded up, so 1 is one or two half-turns ahead. The alternative rounds one half-turn behind up into bucket 0. As built it gives G0's six counts exactly. **Recommended:** confirm, and say "behind is decided before rounding" in §7.4.
3. **The centre** is the magnitude of the engine's timeline label: |L| on an odd start, and −0 and +0 as 0 on an even one. A set-up with more initial timelines than two counts from the same centre. The alternative is the distance to the nearest initial timeline. No gen-1 set-up tells them apart. **Recommended:** confirm.
4. **"Playable" is the same in both views:** it is for the player to move, and only the owner depends on the view. The alternative is "playable for me" in each view. **Recommended:** confirm; §7.4 says "for the side to move".
5. **An inactive head the mover is to move on** has the role inactive and is playable "optional", because the engine lets the mover play there and "no" means the opponent moves next. **Recommended:** confirm.
6. **Mandatory and optional are the engine's** (`mandatory()`, `playable_by_mover()`). They are the spec's words, "in the present" and "ahead of it", under the default rules, and differ under the alternatives of Q5 and Q6. **Recommended:** confirm; rules stay in the rules engine [P2].
7. **Past boards** are counted in half-turns on the timeline's own boards. An inactive timeline has none. The near board one half-turn back is one where the other colour was to move. **Recommended:** confirm.
8. **The symmetric drop** is by kind alone, whatever the unmoved flag, and each view drops the other colour's attacks. It is not exact for en passant, which is not mutual: 8 of the 1,902 halves on the random games have no live partner, and G0 counted 14 such captures in the start games. **Recommended:** accept, as G0 did ("the symmetric drop isn't free").
9. **One reach, read on 8×8 boards under the default rules, serves every board size and rule option.** It holds on the 5×5 set-ups and four rule alternatives of the random games. It is not proven for every option: with brawns that do not promote, a brawn could stand on its last rank and its row would throw. The alternative is a map a ruleset, with its own feature-set hash. **Recommended:** accept for gen 1, whose four set-ups share one ruleset and one board size [NI7]; a set-up with another ruleset needs its map first.
10. **The promotion-rank rule removes own-board squares only.** A zone always holds a rank the piece can stand on. **Recommended:** confirm.
11. **Unmoved rows are for the king, not the common king or the royal queen,** which carry no flag in the engine. **Recommended:** confirm.
12. **An input on a time-only-defence row throws,** as one on an unreached row does, where the design listed only the first two reasons. A time-only relation cannot reach a head. **Recommended:** confirm.

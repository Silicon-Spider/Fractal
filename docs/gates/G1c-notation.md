# G1c: the text of 5DUCI

The first piece of step 9 of spec §14.2: the reader and the writer of 5DUCI's moves, turns, lines and the arguments of `position`, and the mapping of timeline labels in even-start games, which spec §11 calls new Fractal code. Pure functions over text and the rules engine's states. The command loop, `go`, `info`, the options, `bench` and `eval` are a later piece and are not here. It was built on `phase-1c-search` at `0a420dc`, before any of 4 December's code, on the session's MacBook Air (Apple M4) under the conditions of the session's build notes; every figure below names its compiler.

**Result.** The reader and the writer are built, and every recorded game and every move of 273 states of seeded games on the sixteen set-ups goes through them and back unchanged.

- **Every move of 273 states** of seeded games on the sixteen set-ups, mid-turn included, 10,622 moves, is written and read back to the same move field for field, and 4,995 of them in the long form too. No two moves of one state write the same text.
- **On every t0database game,** 733 of the 761 records: written as `position`, read back, the same start, the same moves field for field, the same state at every one of the 28,683 turn starts, and the same text written again. The same with the last turn of each game left open. No difference.
- **The draft's own session example is refused** at Black's move, token 3, because it leaves out the `submit` after White's move; with the `submit` put in, it reads.
- **No input throws:** 40,000 strings, random and damaged valid commands, every fourth character any of the 256 byte values, give a value or an error each.
- **7 test cases** pass. 29 planted faults: every one fails a case. Faults 27 to 29 passed the suite as first built and were found by review; the cases that catch them were added by it (section Review).
- **The choices the draft leaves open** are rulings 1 to 12 below, and the further choices the building made are rulings 13 to 30.

## What it is

| File | What it holds |
| --- | --- |
| `include/fractal/notation.hpp`, `src/notation.cpp` | `write_board`, `write_move`, `write_turn`, `write_line`; `parse_move`, `resolve`, `read_move`; `PositionStart`, `start_of`, `write_block`, `engine_board_string`; `GamePosition`, `parse_position`, `write_position` |
| `tests/test_notation.cpp` | 7 cases |
| `tools/bench/fractal_notation.cpp` | `fractal-notation`: every t0database game written as `position` and read back; fails when it checked no game, and with `--games N` unless exactly N were checked |
| `CMakeLists.txt` | The two sources in `fractal_core`, the suite in `fractal-tests`, the tool, its MinGW static link, and the comments that list them |

- **The document read** is ftxi's 5DUCI draft 0.3.3 (docs/5duci.md in ftxi/5dchess_engine), at commit `e6cf82403c3580ebad4b385f24d610a87438d322`, the release v0.5.2 the harness pins: its "Commands" table, "Syntax" section 1 (5DFEN) and section 2 (the move format), "Engine States", "Notes" and "Example". The draft gives no date; its last change is of 20 September 2026. It is a specification, not code.
- **A board on the wire** is `(<l>T<t>)`. `<l>` is a plain integer and is the engine's own timeline position p in odd and even games alike: the draft writes +0 as 0 and −0 as −1 (Syntax 1.6), which is exactly `t5d/timeline.hpp`'s numbering. So the label mapping is the identity on moves and does work only in the 5DFEN blocks. `<t>` is the turn; the board is the mover's half of it, half-turn 2t + 1 when Black moves, since a piece starts and ends on boards of its owner's colour (rulebook L4, L5).
- **The writer** writes a move within one board short, `(0T1)e2e3`, and a move to another board long, `(0T1)e2(1T0)e2`: spec §11's two examples. A promotion always carries its letter in upper case, the queen's included. No piece letter, no capture, check or branching mark; castling is the king's two-square move, en passant the pawn's diagonal move. A turn is its moves separated by single spaces, without `submit`; a line closes every turn with `submit`.
- **The reader** is two steps kept apart. `parse_move` is syntax only and never throws. `resolve` finds the one move of the state the text names among `t5d::generate_moves`' moves for the state as it stands: same source board and square, same destination board and square, and for a promotion the kind written or the queen. Branching, castling, en passant and the double step are read from the move found. So a move read from the wire is always one the move generator produced.
- **Why at most one move matches** is in a comment in `resolve`: a generated move is fixed by its two boards, its two squares and its promotion kind, and every other field follows from those and the state. The suite holds it on every state it visits.
- **`position`** reads `[[size WxH] [odd|even] fen <blocks> | startpos] [moves <move>*]`. `startpos` and a missing start are Standard - Turn Zero. The moves are applied in order and `submit` submits under the engine's check ruling. A turn left unsubmitted at the end is kept: `GamePosition` holds the start, the turns, the moves since the last `submit`, the turn start and the state as it stands.
- **The label mapping.** A block's timeline field is the draft's integer. The engine's 5DFEN reader takes 5dpgn's labels and refuses whitespace, so each block is handed to it with the field rewritten as the label of p for the game's parity (`t5d::timeline_label_string`); the writer writes p from the boards.
- **The ruleset of a fen start.** When the blocks are exactly the initial boards of a named set-up (the same size, parity and canonical block text), the game is played under that set-up's rules, as `t5d::variant_start` gives them; otherwise under the rules the caller gives, the standard rules by default. No two set-ups of the engine's table share their boards: each of the sixteen, sent as a fen start, is read back as itself (case 5), which it could not be if an earlier row of the table held the same boards.
- **Every error is a value** with a message that names the token and what was wrong, and for `position` the index of the token at fault. Nothing the engine throws on bad input (the 5DFEN reader, the state's constructor, `apply`, `submit`) escapes.

## How it was made

- **The design is the session's;** one delegated agent built it from that design, on a worktree of its own.
- **It was written from the draft's text, spec §11 and the rulebook.** The reading notes of the draft were the source, with the draft's sections. No source file of ftxi, of Kairos or of any other engine was opened, nor anything else under `oracles/third_party`. Nothing from the ideas pass of 1 December was used.
- **Its test positions** are the engine's own set-ups, games the turn generator plays from them under a seed, and boards written for the case from the rulebook's rows: S1 castling, S7 en passant, S8 promotion, J3 to J6 jumps, L7 and L8 timelines. None is taken from another implementation's tests.
- **No copied file changed.** The text layer reads the rules engine through its public headers.

## The draft and the reader

- **The draft's grammar writes both boards; its examples write one** (A1). Both forms are read, the short one is written.
- **The draft's session example sends `(0T1)e2e3 (0T1)g8f6 submit`** with no `submit` after White's move (A3). The reader is strict: Black's knight is not on a playable board of White's, and the error says so, with a hint: "token 3, "(0T1)g8f6": ... White is to move, and (0T1) is not a playable board of White's: timeline 0's latest board is at turn 1 with Black to move (a move of Black's: is a `submit` missing?)". No `submit` is guessed.
- **The same example's last reply, `bestmove (0T1)g1f3`,** is a move of White's on turn 1. After the position the example sends, read with or without its missing `submit`, White's playable board is at turn 2, so the reply cannot be a move of that position. It is a move of `startpos`. The example is illustrative; nothing in the reader depends on it.
- **The draft does not define castling, en passant, the letter's case, `size`'s order, a default parity, a missing start, separators or the ruleset of a fen start.** Each choice is a ruling below.

## On t0database

`fractal-notation --records DIR [--stride S] [--games N]` replays every S-th record under the engine's check ruling, writes its start and its turns as the arguments of `position`, reads them back under the same ruling, and exits nonzero on any of these:

- no game written and read back at all (an empty or wrong directory), with a message saying so;
- with `--games N`, a count of games written and read back other than N, with both counts printed;
- the text refused;
- the start read not the record's start (the same state, rules included), or not written as the set-up the record names;
- a turn read differing from the record's in any move, field for field;
- at any turn start, the reader's moves replayed from its start giving a state that is not the record's (`t5d::same_position` and the key); the reader's last turn start or state not the record's;
- the text written again from what was read differing from the text.

It does the same once more with each game's last turn left open after its first move.

| Run | Records | Written and read back | Turns | Moves | Longest command | Checksum | Differences |
| --- | ---: | ---: | ---: | ---: | ---: | --- | ---: |
| Every record, Apple clang 15.0.0 | 761 | 733 (12 unreadable, 16 do not replay) | 28,683 | 30,820 | 2,495 bytes (`t0db-0723.5dpgn`) | 10473768376539220448 | 0 |

- **733 is also the count fractal-searchcheck replays** in parse mode, with the check ruling off.
- **The checksum** is FNV-1a over the bytes of every command written, in order, each followed by a zero byte. It counts text, not time, so it is the same number on every machine, compiler and target, or the writer differs.
- **The run takes under a second here,** for scale only.

## Tests

`tests/test_notation.cpp`, 7 cases in the default run. Each case is isolated, prints one line of what it compared, and ends with a check that it exercised what it guards. In the examples case and the special-moves case the closing count rises only when the property was seen on the move read back (the text written back equal, the castle's rook square, the double step, the promotion's kind and capture, the branching), so the count cannot reach its total unless the case met what it guards.

| Case | What it holds |
| --- | --- |
| The draft's and spec §11's examples | `(0T1)e2e3`, `(0T1)g1f3` and Black's `(0T1)g8f6` read and written back; spec §11's jump as text; the writer on numbers of two digits and more: `(-12T30)a2(10T11)h8` from a move between boards of Black's turn 30 and White's turn 11, and `(45T123)e2e4` within one board; `+` on a positive timeline and the long form of a move within one board read; the session example refused at token 3, and read with its `submit` |
| Every move of every state | 16 set-ups, 273 states, 10,622 moves read back from their text and 4,995 from the long form; 5,627 jumps, 2,794 of them branching; no two moves of a state alike; no `+` written |
| Special moves | Castling both ways for both colours, with the rook's square; a double step and en passant; a promotion to each of the ten kinds a ruleset may allow, quiet and capturing, either case read, no letter read as a queen; a branching jump back in time onto the same timeline, creating +1; a jump between two playable boards that does not branch, and the same text after its destination was played, which branches (J6). 29 moves |
| Even starts | 22 moves on −0 written −1 and 22 on +0 written 0; Black's first timeline is p = −2, label −1, and 35 moves on it written −2; a turn and a line written; the 8 blocks of the 4 even set-ups written with −1 and 0 and handed to the engine as −0 and +0 |
| `position` | `startpos`, an empty start, `moves` alone and tabs; Standard - Turn Zero's boards sent as `odd fen` and the blocks, read as Turn Zero, the same position and key as `startpos`, and written back as `startpos`; each of the 16 set-ups as a fen start read under its own rules and rule family; a seeded game of each, 112 turns, read to the same turn start and state with 30 moves of turns left open; a start that is no set-up, under the default rules; blocks separated by spaces with the size inferred |
| Refusals | 47 malformed tokens and 38 refused positions, each message checked, and each position's token index: missing parentheses, bad files, ranks, timelines and turns, `-0`, `+0`, leading zeros, trailing text, letters that name no piece, an empty token, a NUL byte inside a token (quoted as `"\x00"`, and the end named only where a message really is at the end); moves that are no move of the state; a promotion letter on a move that does not promote and a kind the rules do not allow; a promotion with no letter under rules that allow only a knight, refused at token 3 with "no letter was written", and the same move with `N` read; `submit` with obligations unmet and with a royal capturable; bad sizes, blocks, words and starts |
| No input throws | 20,000 random strings and 20,000 valid commands each damaged by one character, through `parse_move` and `parse_position`; every fourth character drawn is any of the 256 byte values (NUL, CR, LF and 0x80 to 0xFF included), built through `unsigned char` so the strings are the same where `char` is signed and where it is not: 1,267 values, 78,733 errors, nothing thrown; 774 values from the damaged commands; 392 strings hold a NUL byte and 18,520 a byte from 0x80 up (Apple clang 15.0.0) |

The suite takes about 1.3 s here. It starts no thread; it is not named among the suites the thread-sanitiser job leaves out (`G1c-driver.md` ruling 37), so it runs there too.

## Faults planted

Each planted alone in `src/notation.cpp`, the suite rebuilt and its notation cases and the tool run, the source restored. One script outside the tree runs them all. Apple clang 15.0.0.

| # | Fault | Caught by |
| ---: | --- | --- |
| 1 | A move within one board written long | Four cases |
| 2 | The queen's promotion letter left out | Special moves |
| 3 | The promotion letter written in lower case | Special moves |
| 4 | A positive timeline written with `+` | The examples; every move |
| 5 | The half-turn written for the turn | All seven cases; the tool, 1,466 differences |
| 6 | A line's last turn not closed by `submit` | Even starts |
| 7 | `-0` and `+0` read as 0 | Refusals |
| 8 | `+` read as a minus sign | The examples; refusals |
| 9 | A leading zero read | Refusals |
| 10 | The short form's destination put on timeline 0 | Five cases; the tool, 949 |
| 11 | The source board read at White's half of the turn whoever moves | All seven cases; the tool, 1,466 |
| 12 | No letter read as a rook | Special moves |
| 13 | A promotion letter on a move that does not promote accepted | Refusals |
| 14 | The destination board left out of the match, the first move taken | Four cases; the tool, 877 |
| 15 | A trailing unsubmitted turn counted as submitted | Special moves; `position`; refusals; the tool, 2,199 |
| 16 | `submit` tested without the check ruling | Refusals |
| 17 | A fen start never matched to a named set-up | Even starts; `position`; the tool, 1,466 |
| 18 | The blocks' timelines handed to the engine as odd-game labels | Four cases; the tool, 4 |
| 19 | An absent size not inferred from the blocks | `position` |
| 20 | `even` when neither `odd` nor `even` is given | Three cases |
| 21 | A missing start refused | `position`; no input throws |
| 22 | Tabs not read as separators | `position` |
| 23 | The size always written | Special moves; `position` |
| 24 | Standard - Turn Zero's boards not written as `startpos` | The examples; `position` |
| 25 | The index of the token at fault one too high | The examples; refusals |
| 26 | The branching flag cleared from the move resolved | Four cases; the tool, 1,014 |
| 27 | A promotion with no letter takes the first move found, not the queen or an error | Refusals; the tool, 0 |
| 28 | Standard - Turn Zero skipped in the match of a fen start to a named set-up | `position`; the tool, 1,430 |
| 29 | The turn written modulo 10 | The examples; the tool, 1,185 |

- **Faults 27 to 29 were found by review:** they passed the suite as first built. The checks of items 1 to 3 of section Review were added for them, and each of the three now fails a case. Fault 27 changes only text the records never hold (a promotion written with no letter, under rules that allow no queen), so the tool has no difference to show. All 29 were run again on the code after the review's changes: every one fails at least one case, and the sets of cases of rows 1 to 26 are those above (row 15 now also fails the refusals case).

- **Three faults could pass a round trip unseen,** and checks were added for them before any fault was planted. A `+` on a positive timeline (fault 4) reads back to the same move, so the every-move case fails on any `+` written. Nothing called `write_line` (fault 6) or read a `+` (fault 8), so the even-start case writes a turn and a line, and the examples case reads `(+1T3)a2(-12T30)h8`.
- **The tool alone misses the faults that change only text the records never hold** (letters, signs, sizes, separators, refusals). The suite catches each of them.

## Review

Two independent reviews were run on commit `e9ba6b6`, each on a copy of its own. Every finding below was confirmed. Items 1 to 7 are closed in the commit that follows; the figures of the reviewers' own runs are from the session's MacBook Air under Apple clang 15.0.0, and a time is for scale only.

**What the reviews found, and what changed**

1. **A promotion with no letter, under rules that allow no queen, was not tested** (fault 27 passed). Case 6 reads `fen [r6k/1P6/8/8/8/8/8/K7:0:1:w] moves (0T1)b7b8` under a promotion set of the knight alone and requires a refusal at token 3 whose message says "no letter was written", and it requires the same position with `(0T1)b7b8N` to read.
2. **Standard - Turn Zero's boards sent as a fen start were never read** (fault 28 passed), because case 5's loop writes that set-up as `startpos`. Case 5 now sends the boards as `odd fen` and the blocks, and requires that they read, that the set-up is Turn Zero, that the start is the same position and key as `startpos`, and that the position is written back as exactly `startpos`.
3. **The writer was never run on numbers of two digits** (fault 29 passed: a turn written modulo 10 changes no text of a game shorter than ten turns). Case 1 now writes a move between timelines -12 and 10 and turns 30 and 11, and requires exactly `(-12T30)a2(10T11)h8`, and a move within one board on timeline 45 at turn 123, written short, `(45T123)e2e4`.
4. **The closing counts of cases 1 and 3 could not fail:** each was incremented straight after a `REQUIRE`. Each now rises only when the property the case guards was seen on the move read back, and the totals are unchanged (3, and 29).
5. **Case 7's random alphabet was printable ASCII and a tab.** Every fourth character drawn, in the random strings and in the damaged commands, is now any of the 256 byte values, built through `unsigned char` so the strings are the same on x86 and on ARM. The counts it prints changed (the Tests table).
6. **An embedded NUL byte was reported as "found the end",** because the cursor's `peek` returns `'\0'` both at the end and for a real NUL. `shown` now takes the cursor, names the end only when the cursor is at the end, and quotes any other character (a NUL as `"\x00"`). The malformed-token table has a row for `(0T1)e2`, a NUL, `e3`, built with an explicit length, and each row now also holds that its message names the end exactly when the row says so.
7. **`fractal-notation` exited 0 when it checked no game** (an empty or wrong `--records` directory). It now exits 1 with a message when no game was written and read back, and `--games N` exits 1 unless exactly N were, printing both counts (ruling 27).

**What the reviewers' own runs found** (all under Apple clang 15.0.0, the session's MacBook Air)

- **Random walks:** 850 games on all 16 set-ups under random rule options (a random promotion set, `timeline_double_step`, `earlier_playable_jump_branches`, `moves_after_shift`), 31,378 states, 5,128,795 moves written and read back (3,389 castles, 250 en passant, 3,406 promotions, 1,578,906 branching, 723,591 jumps that do not branch): 0 duplicate texts, 0 bad reads, and 850 positions written and read back to the same state and text.
- **Fuzzing under the address and undefined-behaviour sanitisers:** three seeds, 8,755,905, 8,744,808 and 8,943,713 damaged commands (bytes including CR, LF, NUL and 0xFF): 0 thrown, 0 round-trip failures, 0 sanitiser reports.
- **Twenty further faults planted by a reviewer:** 16 caught by the suite as first built, 3 not caught (now faults 27 to 29, each caught), and 1 that changes nothing a caller can see (dropping the parity comparison from the named-set-up match).
- **Limits as values:** a 20-digit timeline or turn, sizes 0x0 and 99x99, a 1 MB token and 10,000 blocks: each an error or a value, none thrown.
- **Cost:** each `resolve` generates every move of the state, so reading a position grows faster than linearly in the number of timelines. A built position of 2,000 timelines (79.6 KB of text) read in 2.32 s, 1,000 in 0.45 s and 250 in 0.03 s. Real games are far smaller: the longest t0database command is 2,495 bytes. If the command loop must bound its time against hostile input, it caps the line's length there.
- **Portability, by reading:** every standard header used is included; no implicit narrowing; hashes in unsigned types; `char` bytes go through `unsigned char`. What g++ says, only CI shows.

## Checks

On the code as merged into `phase-1c-search` on top of the search's driver (`4e0e8b4`), 5 December 2026, Apple clang 15.0.0 (AppleClang 15.0.0.15000100), Release, `-O2 -DNDEBUG`, `build/engine`, on the session's MacBook Air (Apple M4). The piece was built and reviewed in a worktree at `0a420dc`; the merge changed nothing in its four source files and kept both sides of `CMakeLists.txt`'s comments.

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, with warnings as errors |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_notation.cpp 7 0 0"; "total 287 0 0"; the inventory reported "test_notation.cpp: recorded absent; this run 7 passed, 0 skipped" and was recorded again once by `--write-inventory` ("17 suites, 287 passed, 0 skipped"): the one added line. The thread job's inventory was recorded again by its own command for the same line ("17 suites, 242 passed, 45 skipped") |
| `fractal-notation --records build/t0db --games 733` | "733 written and read back, 12 unreadable, 16 do not replay"; "turns 28683, moves 30820"; "longest command 2495 bytes"; "checksum 10473768376539220448"; "differences: 0"; exit 0 |
| `fractal-notation --records` on an empty directory | "no game was written and read back"; "differences: 0"; exit 1 |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "194 files of this repository"; "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "4 search sources, 0 findings"; given the two new sources and the tool as arguments, "ok" each and "0 findings" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |

- **Not run:** the nightly tier; `fractal-legality --verify` (no copied code changed).
- **Not built here:** g++ 13.3, MSYS2's g++ 16.2, clang 18.1, the sanitisers and ARM Linux. CI builds and runs the new files on all of them.
- **In CI:** `fractal-notation --records build/t0db --games 733` runs in the Linux, Windows and ARM jobs, after the search check.
- **No pin moved.**

## CI

GitHub Actions on `phase-1c-search`; the runs are tabled in `G1c-driver.md`, "CI". This piece's suite, `test_notation.cpp` with 7 cases, passed in every job that ran the suite: on `a86fa9e` (run 47432378422: linux gcc 13.3, linux clang 18, Windows MSYS2 g++ 16.2, arm64, and under address and undefined behaviour) and on `3b407c1` (run 47463683570: the same, and under the thread sanitiser inside the whole suite). **The `fractal-notation --records build/t0db --games 733` step has not run in CI:** it is in the commit that changes the workflow, which the session's token may not push. Here it prints "differences: 0" and the checksum 10473768376539220448.

## Delegate decisions

The owner's instruction of 4 December 2026 puts to a delegated agent each question the session would have asked him. The second delegate of that day decided what the protocol's code may be written from and three points of this piece. Each decision is the owner's to confirm or reverse. The delegate changed no file and opened no other engine's file. (The first delegate's decision, that part c may be built on the session's MacBook Air and on what conditions, is in `G1c-driver.md`.)

1. **What 5DUCI is written from.** The draft defines the handshake, `setoption`, `isready`, `5ducinewgame`, `position`, a `go` without parameters, `stop`, `quit`, `bestmove` with one move, `nobestmove` and the move format, and nothing else of what §11 lists. Decided: the words UCI shares are written from the published UCI specification's text, a specification and not an engine, cited by title, date and address and not pasted into the tree; a reading pass of Kairos is allowed over its documents only, for the two delays' tokens and the forms of `bestmove` and the principal variation; where its documents differ from §11, §11 governs and the difference is a ruling. None of this is in this piece, which reads and writes moves and `position` from the draft alone. The pass's record (each file and line opened) goes in the command loop's report.
2. **A position that ends mid-turn** (ruling 3 below). The reader keeps the turn in progress, as built. Fractal searches turn starts only, and completing a turn is order-sensitive rules work (rulebook J6). Decided: `go` on such a position will answer an `info string` with the reason and then `nobestmove`, so that every `go` gets its end mark. Completing the turn is owed, and the owner's to schedule.
3. **`nobestmove` as a verdict** is sent only on a proof that the mover has no legal turn (G1c's ruling 1), for mate and stalemate alike; the `info` score tells them apart. That binds the command loop.
4. **The ruleset of a fen start** (ruling 12 below, A21). No new option: NE2 is Committed. A fen start is read under the default ruleset with every timeline initial, and takes a named set-up's rule family where its boards equal that set-up's in the rules engine's table. Built so.

The delegate also noted, for the owner: spec §11 needs sentences for the sources beyond the draft, for the `id` and `option` lines, and for the second meaning of `nobestmove` (a position that ends mid-turn).

## Rulings needed

Rulings 1 to 12 are the choices the draft leaves open (its ambiguities, numbered as in the reading notes). The rest are choices the building made. Each names what was built and the alternative.

1. **A1, the second board of a move within one board.** Both the short form and the long form are read; the short form is written, as in the draft's examples and spec §11. The alternative writes the long form, strict to the draft's grammar. **Recommended:** confirm; a reader that follows the grammar alone would refuse the draft's own examples, so the short form is what other engines expect.
2. **A2, timeline spellings.** Plain integers are written. A `+` is read on a positive timeline; `-0` and `+0` are refused, since in an even game −1 already means −0. The alternative reads plain integers only. **Recommended:** confirm.
3. **A3, a missing `submit`, and a turn left open.** The reader is strict: a move that is not the mover's is an error naming the token, its index and the likely missing `submit`, and nothing is inserted. A trailing unsubmitted turn is kept as a turn in progress. The alternative inserts a `submit` where a move fits the opponent, which cannot be made exact (the mover may still move after the present shifts, R8). **Recommended:** confirm; the command loop decides what `go` does with a turn in progress.
4. **A4, castling** is the king's own two-square move on one board, and no other token is read. **Recommended:** confirm.
5. **A5, en passant** is the capturing pawn's diagonal move, resolved against the generated moves. **Recommended:** confirm.
6. **A6, the promotion letter.** Either case is read, upper case is written, and the queen's letter is always written. A move written without a letter promotes to a queen. **Recommended:** confirm.
7. **A7, `Y`** is the royal queen and `Q` the queen, as the engine and 5dpgn read them. **Recommended:** confirm.
8. **A8, `size W x H`** is files by ranks, as the engine's Size header reads it. **Recommended:** confirm; it matters only for boards that are not square.
9. **A9, the parity of a fen start** is odd unless `even` is given. The alternative guesses it from the blocks' integers, which cannot always tell. **Recommended:** confirm.
10. **A10, a missing start** (`position`, or `position moves ...`) is `startpos`. The alternative ignores the command. **Recommended:** confirm.
11. **A16, separators.** Any run of spaces and tabs separates tokens; the 5DFEN blocks may be separated by them and hold none. A carriage return is not a separator: `startpos moves (0T1)e2e3\r` is refused at the last token, so the command loop strips line endings (CR and LF) before the reader sees a line. The alternative reads CR as a separator. **Recommended:** confirm.
12. **A19 and A21.** The engine's 5DFEN reader is lenient in three ways the writer never produces (A19): `+` piece prefixes, multi-digit blanks, and a `*` after a piece that does not track being unmoved (for example `Q*`), which is read and dropped; the draft's Syntax 1.4 allows the mark on `p`, `r`, `k` and `w` only. A fen start that is a named set-up's boards is played under that set-up's rules, and otherwise under the rules given (A21). The alternative for A21 always plays the default rules, which would play Reversed Royalty sent as boards under the standard ruleset's ID. **Recommended:** confirm both.
13. **Integers on the wire** have no leading zeros. A timeline's magnitude is at most 2^20 + 1, the engine's own largest, and a turn at most 2^20. **Recommended:** confirm.
14. **Case.** Only the promotion letter is read in either case. `T` is read in upper case only, and the files and the command words (`startpos`, `size`, `odd`, `even`, `fen`, `moves`, `submit`) in lower case only. The alternative reads them all in either case. **Recommended:** confirm; the draft writes them so.
15. **An absent `size`** is the size the first block's rows give, else 8x8. The draft's default is 8x8; inferring it changes no 8x8 start and reads the small set-ups without a `size`. **Recommended:** confirm.
16. **The writer's start.** `startpos` for Standard - Turn Zero's boards, sent either way; otherwise `odd` or `even` always written, `size` only when not 8x8, and the blocks written one after another with no space. **Recommended:** confirm.
17. **A fen start's player to move** is the engine's inference from the present (`t5d::game_from_fen` without a colour), and every timeline is initial (`all_initial`). **Recommended:** confirm; the draft says the side to move "can always be inferred".
18. **The rules and the ruling are the caller's.** `parse_position` takes the rules (standard by default) and the check ruling (the engine's by default); a named set-up's rule family replaces the given one. **Recommended:** confirm.
19. **A promotion with no letter where the queen is not allowed** is an error that lists the letters allowed. The alternative takes the first kind allowed. **Recommended:** confirm.
20. **`P` and `W` as promotion letters** are read, since they name pieces, and refused by `resolve`, since no ruleset allows them. **Recommended:** confirm.
21. **`submit` with no move** is refused as obligations unmet, the state machine's answer. **Recommended:** confirm.
22. **The token index** of an error counts the arguments' tokens from 0; a missing token is one past the last. **Recommended:** confirm.
23. **A last guard.** Any exception inside `parse_position` or `resolve`, a bug included, becomes an error value. The alternative lets a logic error through. **Recommended:** accept; the no-throw case would show a bug as an error with "position:" before it.
24. **`GamePosition` holds more than the brief named:** the start's state before any move, and the resolved moves of every turn. **Recommended:** confirm; the tool and the command loop both want them.
25. **The functions are in namespace `fractal`,** named as the design named them. **Recommended:** confirm.
26. **`src/notation.cpp` is not listed in `tools/check_search_calls.py`.** It is not search code. It calls none of the names the check forbids; given as arguments, both new sources pass. **Recommended:** list it when the command loop that drives the search arrives.
27. **`fractal-notation` replays under the engine's check ruling,** not parse mode, and reads under the same ruling; the same 733 records replay either way. `--stride` takes every S-th record. The tool fails when it checked no game: an empty or wrong `--records` directory exits 1 with a message, where it exited 0 as first built. `--games N` holds the count: it exits 1 unless exactly N games were written and read back, and prints both counts. CI passes 733. **Recommended:** confirm, and add the tool to CI on every record with `--games 733`: it takes under a second here.
28. **The draft's last example reply, `bestmove (0T1)g1f3`,** is not a move of the position the example sends before it, read either way. **Recommended:** note it; nothing depends on it.
29. **The worktree was at `main` (`28d376a`), not at `phase-1c-search`.** The builder moved the worktree's own branch to `0a420dc`, the commit the build notes name as the base, before writing anything; no other branch was touched. The session then carried the two commits' files onto the branch by hand. **Recommended:** note it.
30. **The suite is in the inventory** as `test_notation.cpp` with 7 cases, recorded with this piece's merge, and in the thread-sanitiser job's inventory, where it runs. **Recommended:** confirm.

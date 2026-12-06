# G1c: 5DUCI's command loop, `bench` and `eval`

The second piece of step 9 of spec §14.2, stage B of the session's design brief for what sits around the search: the program `fractal`, which reads 5DUCI's commands and drives the engine object (`include/fractal/protocol.hpp`, `src/protocol.cpp`, `src/main.cpp`); Fractal's two commands of its own, `bench` and `eval` (spec §11, NE1; §12.1, NM16; NE4), with the bench's positions (`include/fractal/bench.hpp`, `src/bench.cpp`); the bench's pin and the tool that holds the engine to it (`tools/check_bench.py`, `tools/inventory/bench-signature.txt`); and CI's steps for them. It sits on the engine object of `docs/gates/G1c-engine.md` (stage A) and the text of moves and positions of `docs/gates/G1c-notation.md`, and changes neither. Two builders made it, one after the other, in a worktree of its own on `phase-1c-search` at `c134025`, while the search was changed in the main tree, so it edits no file of the search, the table or the engine object. Built under the conditions of `docs/gates/G1b.md` ruling 11 and the delegate decision of 4 December that part c may be built and tested on the session's MacBook Air (Apple M4). **Every figure below was measured on that machine under Apple clang 15.0.0 (clang-1500.1.0.2.5); seconds are for scale only. The session has not yet rerun them.**

**Result.** `fractal` speaks the draft's commands and the ones spec §11 adds from UCI, writes every line whole and flushed, and answers every `go` the engine accepts with exactly one end mark. Its `info` lines read back through a strict reader written from the grammar, their principal variations replay legally, and every `bestmove` is a legal turn; a scripted game of twenty turns plays through the text alone. Under `nodes`, and under `Nodestime` with clocks, two runs give the same text byte for byte with a clock that throws if read. `bench` searches 24 positions (the sixteen set-ups' starts and eight positions of t0database games) with one thread, a fresh table and 5,000 nodes each, never a clock, in about 2 s here; its signature, 5910712389654120484, is the same on both kernel paths this machine has and is pinned in `tools/inventory/bench-signature.txt`. `eval` writes the evaluation's parts, each equal to the evaluation from scratch. The protocol suite holds 38 cases after the review round, all passing, 28 s under ThreadSanitizer with no report; 26 faults planted in the loop by the first builder and 22 by the second were each planted alone, and all but one of the second builder's are caught (the one left has no effect any output can show). Two reviews then planted 46 more and found 13 caught by no case; this round closed them with ten new cases, two seams and 24 faults planted again, every one caught by a check (Review).

- **The signature is not the total of the nodes.** Under a node limit nearly every position spends exactly its limit, so the total (120,000) barely moves when the search changes. The signature is a 64-bit FNV-1a hash of every iteration's depth, nodes, score and line and every position's end, so any change to a count, score or line moves it (ruling 23).
- **The engine object needed nothing for the loop.** The review round (below) changed it for the concurrency review's findings and added one test seam, `EngineSeams::search_options`, which the loop's NoTurn case uses; those changes are the engine report's (`docs/gates/G1c-engine.md`). No file of the search or of the copied code changed.

## What it is

- **The loop** (`fractal::Protocol`). It owns one engine (`Engine`) and writes to the stream it is given. `execute(line)` runs one line; `run(stream)` reads lines until `quit` or the end of input; `end_of_input()` and `wait()` finish a search. Every line is written under one lock and flushed; the lines of an end mark (the last `info` line, an `info string`, the end mark) and of the handshake are written under one hold of it, so nothing comes between them. The engine's records arrive on its main search thread, and the loop's sinks only format and write lines and read the loop's own `silent_` flag; they never call the engine (engine.hpp, "The sinks"). One thread, the reader, makes every other call. A `position` or `go` that comes while the last end mark is still being written waits inside the engine (engine ruling 23), so the loop has no wait of its own before them.
- **The program** (`src/main.cpp`, target `fractal`). It only builds the argument list and calls `fractal::run_main` in `protocol.cpp`, where all its logic is, so the suite reaches it. With arguments, they are joined by single spaces into one command line, which is run, then the end of input (`fractal bench --expect N` runs from a shell); without, it reads standard input until `quit` or its end.
- **Adding a command** is a member, its definition and one row of the table `kCommands`. `bench` and `eval` were added that way.

## The commands

A line of input has its CR and LF read as spaces; its tokens are the runs of characters other than spaces and tabs. The first token is the command, matched exactly, in lower case. An unknown command is ignored with its whole line and nothing is written (the draft's Notes 2). A known command skips a token it does not know (UCI's rule), except `position`, whose arguments are read strictly, and `bench`, whose arguments are refused (below). An empty line is ignored.

| Command | What is written |
| --- | --- |
| `5duci` | `id name Fractal 0.1.0` (the build's project version); `id author Silicon Spider`; five `option` lines; `5duciok` |
| `isready` | `readyok`, at once, thinking or not. While idle it first builds what the options need (`Engine::prepare`); a failure, and the memory note when there is one, are each an `info string` before `readyok` |
| `setoption name <key> [value <value>]` | nothing; refused (an unknown key, a value not an integer or out of range, a search running): an `info string` with the engine's reason, and nothing changes |
| `5ducinewgame` | nothing; empties the table and every evaluator cache; refused while thinking with an `info string` |
| `position <arguments>` | nothing; refused (text that does not read, a search running): an `info string` naming the token at fault by its index among the arguments, 0 the first, and the position stays as it was |
| `go [token ...]` | `info` lines, then one end mark; refused while a search runs: an `info string`, and no end mark for it |
| `stop` | nothing of its own: the search's end mark follows. Ignored when idle |
| `quit` | `bye`; a search that runs is stopped, and no `info` line or end mark is written after the word was read |
| `bench [depth D] [nodes N] [--expect S]` | the bench's lines (below) |
| `eval` | the evaluation's parts (below) |

The option lines, their defaults and ranges taken from `engine.hpp`'s constants, never retyped:

```
option name Threads type spin default 1 min 1 max 256
option name Hash type spin default 256 min 64 max 65536
option name EvalFile type string default <empty>
option name MoveOverhead type spin default 30 min 0 max 5000
option name Nodestime type spin default 0 min 0 max 1000000
```

**`setoption`.** The key is the words between `name` and `value`, joined by single spaces (so a two-word name reaches the engine and is refused as unknown); option names match in any case (the engine's rule). The value is the rest of the line after `value`, its inner spaces kept, so a path may hold them. `<empty>` or no value is the empty value.

**`go`.** `movetime`, `depth`, `nodes`, `wtime`, `btime`, `winc`, `binc`, `wdelay`, `bdelay`, `wtldelay` and `btldelay` each take the integer after them (milliseconds, turns, nodes); `movestogo` takes one and does not use it; `infinite` takes none. Every other token is skipped. A value that is not such an integer is reported in an `info string` and its token ignored, the token after it then read on its own, and the `go` still runs. `nodes` must be 0 or more; times are any 64-bit integer, a negative one handed on for the time manager to clamp; `depth` is clamped by the loop to 0 .. 255 (the engine clamps it to 1 .. 255). With no `position` yet the engine's own, `startpos`, is searched.

**The end of input** ends the loop as `quit` does, but writes the search's end mark and no `bye`. A search that ends by itself, bounded by `depth`, `nodes`, `movetime` or the mover's clock and not `infinite`, is waited for (the state is polled every millisecond); any other is stopped; then `stop()` releases a search that waits for it. So a script can pipe its commands in and read every answer **of one search**: a `go` or `position` that arrives while a search runs is refused with an `info string`, and a piped script's lines arrive faster than any search ends, so a second `go` in it is refused or not as the timing falls. A script that runs several searches writes each `go` and waits for its end mark (`bestmove` or `nobestmove`) before its next command, as a GUI does (ruling 40).

**The `info` line**, one for each complete iteration of the main thread and one before the end mark of a search that ran:

```
info depth <turns> [score <score>] nodes <n> [nps <n> time <ms>] [pv <move> ... submit (<move> ... submit)*]
```

`nps` and `time` appear only when the engine's record carries a time: none is read for one thread under `nodes` alone, and under `Nodestime` both are counts, so that they too are the same on every run (engine rulings 11 and 12). `pv` appears only when the line holds a turn, each turn closed by `submit` (`notation.hpp`'s `write_line`).

**The end mark.** `bestmove <moves>`: every move of the turn in the order the search holds them, an order in which they can be played, written by `write_turn`, without `submit`. `nobestmove`: after a proof that the mover has no legal turn, the `info` line before it carrying `score mate 0` for a mate and `score cp 0` for a stalemate; or after an `info string` that gives another reason: the position ends in the middle of a turn (not searched, delegate B4), no turn was found and none was proven absent, or the search failed. MidTurn and Failed get no `info` line, since no search ran.

A session, as the program printed it here (`printf '5duci\nisready\nposition startpos\ngo depth 2\n' | build/engine/fractal`):

```
id name Fractal 0.1.0
id author Silicon Spider
option name Threads type spin default 1 min 1 max 256
option name Hash type spin default 256 min 64 max 65536
option name EvalFile type string default <empty>
option name MoveOverhead type spin default 30 min 0 max 5000
option name Nodestime type spin default 0 min 0 max 1000000
5duciok
readyok
info depth 1 score cp 0 nodes 21 nps 3500 time 6 pv (0T1)b1a3 submit
info depth 2 score cp 0 nodes 83 nps 11857 time 7 pv (0T1)b1a3 submit (0T1)a7a6 submit
info depth 2 score cp 0 nodes 83 nps 11857 time 7 pv (0T1)b1a3 submit (0T1)a7a6 submit
bestmove (0T1)b1a3
```

The last `info` line repeats the iteration's line: it is the end record's, written before every end mark of a search that ran (ruling 11).

## Scores and mate distance

The score is the side to move's, from the search's result (`search.hpp`, "Results"):

- **A proven win** (`proves_win`): `mate <p>`, p the turns from the root to the mated node, positive; `lowerbound` after it when the result is a lower bound (mate in at most p turns).
- **A proven loss** (`proves_loss`): `mate -<p>`; `mate 0` when the mover is mated now; `upperbound` after it when the result is an upper bound.
- **Any other result:** `cp <v>`, v the value clamped to -32,000 .. 32,000, with `lowerbound` or `upperbound` for a bound that is not exact. So a value in the mate range that is not a proven win or loss, which the search never gives (a proven win with an upper bound is one), is never printed as a mate nor past the evaluation's range. It is not asserted with an abort, since the loop runs in a match.
- **A result with bound NONE** says nothing of its node: no score is written.

**Mate distance counts turns** (spec §11), every turn from the root to the mated node, the mover's and the opponent's: a mate in one is `mate 1`, and a mate the mover delivers on its second turn is `mate 3`. UCI counts the mover's own moves, so its "mate 2" is Fractal's `mate 3` and its "mate -1" Fractal's `mate -2`; `depth` counts turns, which match UCI's plies (ruling 9).

**One `cp` is one unit of the evaluation as it is:** the score whose logistic over 400 is the win probability (spec §9, NL5); the bootstrap net's pawn is 100 of them.

## `bench` and its signature

`bench [depth D] [nodes N] [--expect S]` searches each of `bench.hpp`'s positions in its order on an **engine of its own**, so that the loop's engine, its options, table and position, is not touched: one thread, Hash 64 MiB (its least, so the table its division gives: 1,049,854 entries), the net the loop's engine uses (its `EvalFile`), and the loop's clock seam. For each position: the position, a fresh engine state (`Engine::new_game`: every slot of the table empty, its generation 0, every evaluator cache empty), then one `go` limited to N nodes (5,000 by default) and, when `depth` is given, to D turns, waited for. One thread under a node limit with no limit in milliseconds is the path on which the engine reads no clock (engine.hpp, "The clock is not read"), so what `bench` writes depends on nothing but the positions, the net, the limits and the search. It writes, one line each, i from 1:

```
bench position <i> nodes <n> depth <d> [score <score>] [bestmove <turn>] name <name>
bench nodes <total>
bench signature <s>
```

n, d and the score are the end record's nodes, depth and result (the main thread's outcome, which may be that of an iteration the node limit cut short, hence the bounds below), the score as the `info` line writes it and the turn as `bestmove` writes it. With `--expect S` a last line follows: `bench expect <S> ok` when S is the signature; otherwise `bench expect <S> differs from the signature <s>`, and the exit status becomes 1. The arguments are strict, since a bench is a check: each is a word and its value, and a value that is not an integer in range (depth 1 .. 255, nodes 1 or more, S 0 or more) or a word `bench` does not know is reported in an `info string`, nothing is searched and the exit status becomes 1; so does a position refused or not ending in a search that ran, and an option the bench's engine refuses. `bench` is refused while a search runs (with `--expect`, the exit status then becomes 1: the check asked for was not made), and writes no time.

**The signature** is FNV-1a, 64 bits (offset 14695981039346656037, prime 1099511628211), over the trace of the run: for each position in order, `position <i>`, then for each complete iteration `iteration <depth> nodes <nodes> score <score> pv <line>` from the engine's iteration record, then `end <kind> ` and the position's bench line, each followed by a newline. So it moves with any count, score, line or turn of any iteration, and it is the same on every target, compiler and kernel path as long as the search is (NE4).

**The positions** are held in `src/bench.cpp` as the arguments of `position`, each with its name and source. The sixteen set-ups' starts were written by `write_position` from `t5d::variants()`. The eight game positions are from the repository's t0database (`data/t0database`, MIT, "Copyright (c) 2022 MageOChicken"): each record written by `python3.12 -I data/t0database/to_5dpgn.py build/t0db`, replayed by the rules engine's 5dpgn reader (`t5d::PgnReplay`) for the turns given, and written by `write_position`, by a scratch program outside the tree that does what `fractal-notation` does with a record. Every position is a turn start.

| # | Position | Source | Timelines |
| ---: | --- | --- | ---: |
| 1 to 16 | Standard; Standard - Turn Zero; Standard - Two Timelines; Standard - Half Reflected; Standard - Defended Pawn; Standard - Reversed Royalty; Very Small - Open; Very Small; Small; Focused - Just Kings; Focused - Just Pawns; Focused - Just Brawns; Misc - Timeline Battleground; Misc - Timeline Tactician; Misc - Timeline Strategos; Misc - Timeline Formations | the set-up's start (`t5d/variants.hpp`) | 1 to 3 |
| 17 | Standard - Turn Zero | `t0db-0191.5dpgn` (GameNum 191), after 25 turns (Black to move) | 1 |
| 18 | Standard - Turn Zero | `t0db-0381.5dpgn` (GameNum 381), after 40 turns | 2 |
| 19 | Standard - Turn Zero | `t0db-0286.5dpgn` (GameNum 286), after 24 turns | 4 |
| 20 | Standard - Turn Zero | `t0db-0666.5dpgn` (GameNum 666), after 24 turns | 3 |
| 21 | Standard - Turn Zero | `t0db-0476.5dpgn` (GameNum 476), after 40 turns | 2 |
| 22 | Standard - Defended Pawn | `t0db-0124.5dpgn` (GameNum 124), after 16 turns | 1 |
| 23 | Standard | `t0db-0115.5dpgn` (GameNum 115), after 16 turns | 2 |
| 24 | Standard - Two Timelines | `t0db-0344.5dpgn` (GameNum 344), after 24 turns | 3 |

`fractal bench` here, the default limits:

```
bench position 1 nodes 5000 depth 5 score cp 0 lowerbound bestmove (0T1)b1a3 name Standard
bench position 2 nodes 5000 depth 5 score cp 0 lowerbound bestmove (0T1)b1a3 name Standard - Turn Zero
bench position 3 nodes 5000 depth 3 score cp 0 lowerbound bestmove (-1T1)b1a3 (0T1)b1a3 name Standard - Two Timelines
bench position 4 nodes 5000 depth 5 score cp 0 lowerbound bestmove (0T1)b1a3 name Standard - Half Reflected
bench position 5 nodes 5000 depth 4 score cp 0 bestmove (0T1)d1c3 name Standard - Defended Pawn
bench position 6 nodes 5000 depth 5 score cp 0 lowerbound bestmove (0T1)b1a3 name Standard - Reversed Royalty
bench position 7 nodes 5000 depth 5 score cp 300 bestmove (0T1)b1b4 name Very Small - Open
bench position 8 nodes 5000 depth 7 score cp 450 lowerbound bestmove (0T1)b2c3 name Very Small
bench position 9 nodes 5000 depth 5 score cp 100 bestmove (0T1)e2e3 name Small
bench position 10 nodes 5000 depth 8 score cp 0 bestmove (0T1)a1a2 name Focused - Just Kings
bench position 11 nodes 5000 depth 5 score cp 0 bestmove (0T1)a1a2 name Focused - Just Pawns
bench position 12 nodes 5000 depth 5 score cp 0 bestmove (0T1)a1a2 name Focused - Just Brawns
bench position 13 nodes 5000 depth 2 score cp -115 lowerbound bestmove (0T1)a1b3 (1T1)c2(-1T1)c4 name Misc - Timeline Battleground
bench position 14 nodes 5000 depth 3 score cp 686 bestmove (0T1)c1(-1T1)c3 name Misc - Timeline Tactician
bench position 15 nodes 5000 depth 3 score cp 608 lowerbound bestmove (0T1)b1(-1T1)a2 name Misc - Timeline Strategos
bench position 16 nodes 5000 depth 2 score cp 0 bestmove (0T1)a1a2 (-1T1)c1(0T1)c2 name Misc - Timeline Formations
bench position 17 nodes 5000 depth 3 score cp 0 lowerbound bestmove (0T13)d7b6 name Standard - Turn Zero, t0db-0191
bench position 18 nodes 5000 depth 2 score cp -863 bestmove (-1T18)e1d1 (0T20)e2e5 name Standard - Turn Zero, t0db-0381
bench position 19 nodes 5000 depth 2 score cp -543 lowerbound bestmove (2T6)a3b4 name Standard - Turn Zero, t0db-0286
bench position 20 nodes 5000 depth 1 score cp 790 lowerbound bestmove (0T7)f3f6 (-1T7)g1(0T7)g3 (1T7)e1(0T7)d1 name Standard - Turn Zero, t0db-0666
bench position 21 nodes 5000 depth 1 score cp 772 lowerbound bestmove (0T18)f6(0T17)e6 (-1T18)g3(0T18)g4 name Standard - Turn Zero, t0db-0476
bench position 22 nodes 5000 depth 2 score cp -450 bestmove (0T9)c1(0T7)e1 name Standard - Defended Pawn, t0db-0124
bench position 23 nodes 5000 depth 2 score cp 392 lowerbound bestmove (0T8)e1(0T7)e2 (1T8)e1(0T8)d1 name Standard, t0db-0115
bench position 24 nodes 5000 depth 1 score cp 358 lowerbound bestmove (-1T11)a1b1 (1T11)g5(1T10)e5 (0T11)e1(1T11)d1 name Standard - Two Timelines, t0db-0344
bench nodes 120000
bench signature 5910712389654120484
```

**The pin.** `tools/inventory/bench-signature.txt` holds the signature, recorded by `python tools/check_bench.py --exe build/engine/fractal --record`, outside `.github/`. `python tools/check_bench.py --exe build/engine/fractal` runs `fractal bench --expect <pin>` and passes only when the engine says `bench expect <pin> ok`, exits 0, and printed the pin as its signature; otherwise it prints the bench's lines and both numbers and exits 1 (2 on an error: no pin, an engine that cannot run or prints no signature). **Every later change to the search, the net, the bench's positions or its limits moves the signature, and it is then recorded again on purpose, by that one command, with the reason in the gate report.** The search in this worktree will change before this piece merges (the session is changing it in the main tree), so the session records the pin again at the merge.

**What it costs here:** `fractal bench` took 1.8 s on the NEON path and 2.4 s on the scalar path (`FRACTAL_SIMD=scalar`), Release, with the same signature on both.

## `eval`

`eval` evaluates the position as it stands with an evaluator (`include/fractal/evaluator.hpp`) of the loop's engine's net, made for the command with the options the engine's searches use (their relation scope and kernels' path) and a cache of 4,096 entries. It writes the parts the evaluation holds, one line each, and computes nothing of its own:

```
eval mover white|black
eval score <v>          the evaluation, clamped, the mover's (cp units)
eval output <v>         the head's output
eval material <v>       the material term
eval countclass <c>     the active timelines' count class (net.hpp)
eval stack <k>          the stack whose weights served
eval royal white <yes|no> black <yes|no>
eval scope <name>       the relations read (relations.hpp's scope_name)
```

`royal` is whether a royal of each colour is attacked, read from the facts and not by the net. The evaluator exposes every part the brief names; `eval` leaves out the head's input (2,944 values), its two hidden layers and the clip counters, which `Evaluation` also holds. A position that ends in the middle of a turn has no evaluation, since the net reads turn starts: an `info string` says so, with the moves made since the last `submit`, and nothing else is written. `eval` may run while a search runs; it reads the net and the position, which no search changes. At the start it printed `eval score 0`, `output 0`, `material 0`, `countclass 0`, `stack 0`, `royal white no black no`, `scope attacks and defences`.

## What was read

- **The draft.** "5D Universal Chess Interface (5DUCI) (Draft)", version 0.3.3, `docs/5duci.md` in ftxi/5dchess_engine at `e6cf82403c3580ebad4b385f24d610a87438d322` (the oracle pin's checkout; its last change, 20 September 2026, "change the behavior of isready"): its "Commands", "Syntax", "Engine States", "Notes" and "Example" sections. The session's reading notes are `maps/5duci-draft.md`. No ftxi source file was opened.
- **The UCI specification.** "Description of the universal chess interface (UCI)", April 2006, by Rudolf Huber and Stefan Meyer-Kahlen, `engine-interface.txt` in https://www.shredderchess.com/download/div/uci.zip (fetched 4 December 2026, SHA-256 966de351d34302ad1c0ab7c148bd365b26c5ece7eed7a75a7ca08b5925e6343e), read in full outside the repository for what the draft leaves out (delegate B1). Also opened, for their links only: https://www.chessprogramming.org/UCI, https://www.shredderchess.com/chess-features/uci-universal-chess-interface.html and https://www.shredderchess.com/download.html; https://www.wbec-ridderkerk.nl/html/UCIProtocol.html returned 404. Notes: `maps/5duci-extensions.md`, part 2.
- **Kairos's documents** (delegate B2, documents only), at the harness's pin `8bfea4a6e8d1cec2cc27cafa387b1bd78c0c94e0`, the local checkout: `README.md` lines 10 to 57, `docs/mate_verification_design.md` lines 56 to 60, 68 to 72 and 102 to 106, and `docs/search_audit.md` lines 126 to 128. Lines 10 to 12 and 51 to 57 of the README, 105 and 106 of the mate design and 126 and 128 of the audit describe search, evaluation, skill levels or time spent; they fell inside the windows, were seen and are unused. A first `grep` scanned every file under `docs/`, two code files under `docs/performance_audit/` (`probe.rs`, `instrument.py`) among them; its output went to a file that was never opened and only a 2 KB preview of file names and five matching lines of the README and the mate design was seen, no line of the two code files. A second `grep`, limited to `README.md` and the `.md` and `.txt` files under `docs/`, printed one-line hits that were read no further. Nothing under `src/`, `tests/`, `scripts/` or `data/` was opened, no GitHub page, and commit `194e426` was not consulted. Notes: `maps/5duci-extensions.md`, part 1, and the session's record of the reading pass of 4 December. The harness's copy check holds `8bfea4a`; `tools/copy_check.toml` names neither commit.
- **Fractal's own:** spec §11 and §12.1, the headers of the engine object, the notation, the search, the evaluator, the evaluation and the relations, the gate reports of the engine object and the notation.

No other engine's code was opened, and nothing from `docs/gates/ideas-2026-12-01.md` was used.

## How it was made

From the brief's sections 6 to 9, the engine header's section "For a caller with a reader thread", the engine report's rulings 9 to 12, 17, 18 and 23, delegate decisions B1 to B4, the draft's and the UCI text's notes, spec §11 and §12.1. The first builder built the loop, `fractal` and their tests; the second built `bench`, `eval`, the bench's positions, `tools/check_bench.py` with its pin and unit tests, CI's steps, two more cases for the first builder's loop, and this report. Each source file carries the header comment of the files beside it. Nothing was changed for this machine's compiler.

## Tests

**`tests/test_protocol.cpp`, 38 cases, starts threads** (its loops' engines search on threads of their own), so it runs in the thread-sanitiser job and is never left out of it. Every case talks to the loop through text alone, as a match tool would, is isolated, holds a watchdog, prints one line of what it compared and ends with a check that it exercised what it guards. Every session starts with one thread and Hash 64 MiB; four cases change that (`protocol_setoption` searches with Hash 128, `protocol_crlf` with Hash 96, `protocol_isready` sets Threads 8 and searches no more, `protocol_bench_engine` sets Threads 2 and Hash 128 on loops that only bench). Every search is node-limited, depth-limited or stopped, so that the suite stays cheap under the sanitiser. Since the review round no wait in the suite can reach the watchdog on a protocol fault: a wait for an end mark ends as soon as the engine has ended its go, a `stop` must take effect within 20 s, and the unbounded end-of-input runs are held to the same bound.

| Case | What it holds |
| --- | --- |
| `protocol_handshake` | `5duci`'s eight lines exactly |
| `protocol_isready` | `readyok` idle (the table built by it) and while thinking; the memory note before it |
| `protocol_setoption` | names in any case, a value with spaces, `<empty>`, refusals that change nothing |
| `protocol_newgame` | the caches emptied; refused while thinking |
| `protocol_position` | read; refused with the token's index and the position unchanged; refused while thinking; a missing start |
| `protocol_go_tokens` | every token of `go` read into the limits through the `on_go` seam; bad values reported, the next token read on its own; `depth` clamped |
| `protocol_unknown` | unknown commands and tokens ignored; empty lines |
| `protocol_go_while_thinking` | a second `go` refused with one `info string`; one end mark for the two |
| `protocol_refused_go_keeps_the_bound` | a bounded `go`, then `go infinite` refused, then the end of input: the first is waited for to its depth, not stopped (the search's thread held at its start by the engine's seam until the refused `go` was read) |
| `protocol_stop` | `stop` when idle writes nothing |
| `protocol_quit` | no end mark after `quit`, `bye` last, nothing read after it |
| `protocol_end_of_input_bounded` | `depth`, `nodes`, `movetime` and the clocks each waited for |
| `protocol_end_of_input_clock` | a `go` bounded by the mover's clock alone waited for at the end of input: with a clock that advances 1 ms a read, the same nodes (729) and turn as the same `go` waited for by the test |
| `protocol_end_of_input_unbounded` | a bare `go`, `go infinite`, `go btime 100` while White moves and `go infinite depth 1` stopped, each run held to 20 s on a thread of its own |
| `protocol_crlf` | CR LF input read as LF |
| `protocol_determinism_nodes` | NE4: the same script of three node-limited `go`s twice, byte for byte, no `time` or `nps`, the clock seam (which throws) read 0 times |
| `protocol_determinism_nodestime` | NE4 under `Nodestime` with clocks: byte for byte, `time` = nodes / n, the clock read 0 times |
| `protocol_info_lines_and_pv` | every `info` line read by the strict reader, every pv replayed legally from the root, every `bestmove` legal |
| `protocol_mate_scores` | `score mate 1` on a mate in one; `score mate 0` then `nobestmove` on a mated root; `score cp 0` then `nobestmove` on a stalemate |
| `protocol_mid_turn` | the reason, then `nobestmove`; under `infinite` only after `stop` |
| `protocol_scripted_game` | twenty turns against itself through the text alone, each `bestmove` legal and fed back as `position ... moves ... submit` |
| `protocol_go_after_bestmove` | a `go` (and a `position`) sent while the end mark is still being written, 200 times: none refused, all 200 in that window |
| `protocol_score_text` | the score's text on 17 built results, the unproven mate range included, and the `info` line's field order |
| `protocol_run_main` | the program's two forms |
| `protocol_whole_lines` | 60 `isready` while a search writes: every line of the raw stream whole |
| `protocol_bench` | `bench depth 2 nodes 40` in a loop whose clock throws if read (read 0 times) and on the command line: the same text byte for byte; each line's index, nodes and depth within the limits and name; the total; the loop's own engine untouched (no table built, its position kept); position 2's nodes and turn equal to the loop's own `go` with the same limits after a new game; `--expect` in the command-line form exits 0 on the signature and 1 on another number, naming both |
| `protocol_bench_refusals` | seven bad argument lists each refused with one `info string`, nothing searched, exit status 1; refused while a search runs, the exit status 0 without `--expect` and 1 with it |
| `protocol_eval` | on four positions (`startpos`, Black to move, the hand-built checkmate, Misc - Timeline Tactician), all eight lines equal to the evaluation from scratch (`eval.hpp`) part for part, a royal attacked among them; the mid-turn answer; answered while a search runs |
| `protocol_every_line_flushed` | (review) a stream buffer that records each flush: no write begins while a whole line is unflushed, and all is flushed at the end, over `5duci`, `isready`, a search and `eval` |
| `protocol_failed_search` | (review) a search that throws: `info string the search failed: planted failure`, then `nobestmove`, no `info` line |
| `protocol_no_turn` | (review) NoTurn through the loop: the end record's `info` line (1 node, no score, no pv), `info string the search was cut short before a legal turn was found or proven absent`, `nobestmove`; made by the engine's search-options seam |
| `protocol_run_main_go` | (review) `fractal go depth 1` in the command-line form writes its `bestmove`, last |
| `protocol_negative_depth` | (review) `go depth -3` gives the limits depth 0 |
| `protocol_bench_engine` | (review) bench's own engine, seen through `ProtocolSeams::on_bench_engine`, on a default loop and on one with every option changed: one thread, Hash 64, Nodestime 0, MoveOverhead 30, the loop's EvalFile; the loop's own options untouched |
| `protocol_bench_follows_evalfile` | (review) another net (test net 1 from a file), another signature |
| `protocol_bench_depth_max` | (review) `bench depth 255 nodes 1` accepted |
| `protocol_eval_moved_stack_map` | (review) `eval` on test net 1 with the stack map 2, 0, 4, 1, 3: `countclass` and `stack` each as the evaluation gives them, and different on all four positions (the guard) |
| `protocol_end_of_input_waits_for_the_end_mark` | (review) the end sink held on its first line until the test has read the output: when `run()` returns, `bestmove` is the last line |

**`tools/tests/test_check_bench.py`, 16 tests**, with a stand-in for the engine written in the test (a Python program whose answers an environment variable sets): the pin written and read back with its header; comments and blank lines ignored; an empty pin, two signature lines, a value that is not a count, and a missing pin refused; one printed signature read, none or two refused; the pinned signature passes; another fails naming both; a bench that ignores `--expect`, or says `ok` to another signature, or prints nothing, or says `ok` and exits nonzero fails (review); a pin line with trailing text refused (review); an engine that cannot run and a missing pin are errors (exit 2); `--record` writes the signature, and refuses a run that printed none, printed two or exited nonzero, leaving the pin as it was.

**Under ThreadSanitizer** (`build/tsan`, Apple clang 15.0.0, RelWithDebInfo, `-DFRACTAL_SANITIZE=thread`, `TSAN_OPTIONS=halt_on_error=1`) the whole protocol suite took 12.8 s with no report: about 5 s more than the first builder's 23 cases, nearly all of it `protocol_bench`'s three runs of the bench, each of which builds a 40 MiB table and empties it 23 times. The engine and thread suites ran there too. After the review round the 38 cases took 28 s there, with no report: the ten new cases add `protocol_end_of_input_waits_for_the_end_mark`'s two-second hold and five more runs of the bench (Checks).

## Faults planted

**The first builder's 26**, each planted alone in `src/protocol.cpp` on its commit `23b1d80`, the suite rebuilt and the protocol cases run, the file restored byte for byte (SHA-256 `df7f01be...3aa3700`), by a scratch script outside the tree. All 26 were caught by a failing case, none by a hang.

| # | Fault | Caught by |
| ---: | --- | --- |
| 1 | a won mate printed negative | `protocol_score_text`, `protocol_mate_scores` |
| 2 | the mate range not clamped | `protocol_score_text` |
| 3 | a bound NONE printed as a score | `protocol_score_text` |
| 4 | `lowerbound` and `upperbound` swapped on `cp` | `protocol_score_text` |
| 5 | `time` and `nps` in the wrong order | `protocol_score_text`, `protocol_determinism_nodestime` |
| 6 | no `info` line before the end mark | `protocol_mate_scores`, `protocol_end_of_input_bounded` |
| 7 | a mated root answered as no turn found | `protocol_mate_scores` |
| 8 | an end mark written after `quit` | `protocol_quit` |
| 9 | no `bye` | `protocol_quit`, `protocol_run_main` |
| 10 | CR kept in the line | `protocol_crlf` |
| 11 | an unknown command answered | `protocol_unknown` |
| 12 | `isready` builds nothing | `protocol_isready` |
| 13 | `readyok` only when idle | `protocol_isready`, `protocol_whole_lines` |
| 14 | the memory note not reported | `protocol_isready` |
| 15 | a value's spaces lost | `protocol_setoption` |
| 16 | `<empty>` not the empty value | `protocol_setoption` |
| 17 | a position that does not read not reported | `protocol_position` |
| 18 | `wdelay` read as Black's | `protocol_go_tokens` |
| 19 | a bad value swallows the next token | `protocol_go_tokens` |
| 20 | `depth` not clamped | `protocol_go_tokens` |
| 21 | every search stopped at the end of input | `protocol_end_of_input_bounded` |
| 22 | a refused `go` not reported | `protocol_go_while_thinking` |
| 23 | the end of input not handled | `protocol_end_of_input_bounded` |
| 24 | `stop` answered as `quit` | `protocol_stop` |
| 25 | the arguments joined without spaces | `protocol_run_main` |
| 26 | the arguments ignored, the input read | `protocol_run_main` |

**The second builder's 22 (B1 to B22)**, each planted alone in `src/protocol.cpp` or `tools/check_bench.py` on the code as committed, then for the loop the program rebuilt and the named cases run, `check_bench.py` against the pin ("pin"), and for the tool its unit tests ("unit"); the file restored byte for byte and its SHA-256 checked after the run, by a scratch script outside the tree. B16 and B17 are planted in the first builder's code, where a ruling of the loop had no case: `protocol_end_of_input_clock` and `protocol_refused_go_keeps_the_bound` were written for them, then the faults planted. In a first run B4 was caught by its case but passed the pin check, since the engine's own `--expect` compared the right number while it printed the wrong one; `check_bench.py` now also requires the printed signature to be the pin (B20 plants the old rule).

| # | File | Fault | Caught by |
| --- | --- | --- | --- |
| B1 | `src/protocol.cpp` | `bench` reads the wall clock (a `movetime` among its limits) | `protocol_bench` (the clock seam read) |
| B2 | `src/protocol.cpp` | no fresh engine state for each position (`new_game` left out) | **not caught**: no output changes, since no table entry of one position serves another (ruling 22) |
| B3 | `src/protocol.cpp` | `bench` searches with two threads | `protocol_bench`, pin |
| B4 | `src/protocol.cpp` | the signature printed as the total of the nodes (the design's first form) | `protocol_bench`, pin |
| B5 | `src/protocol.cpp` | the signature leaves out the iterations (the end lines alone) | pin |
| B6 | `src/protocol.cpp` | `--expect` compared with the total, not the signature | `protocol_bench`, pin |
| B7 | `src/protocol.cpp` | a signature that differs leaves the exit status 0 | `protocol_bench` |
| B8 | `src/protocol.cpp` | `bench nodes 0` accepted | `protocol_bench_refusals` |
| B9 | `src/protocol.cpp` | a word `bench` does not know skipped silently | `protocol_bench_refusals` |
| B10 | `src/protocol.cpp` | `bench` not refused while a search runs | `protocol_bench_refusals` |
| B11 | `src/protocol.cpp` | `bench`'s `depth` ignored | `protocol_bench` |
| B12 | `src/protocol.cpp` | `eval` writes the head's output as the score | `protocol_eval` |
| B13 | `src/protocol.cpp` | `eval`'s royal flags swapped | `protocol_eval` |
| B14 | `src/protocol.cpp` | `eval` evaluates a mid-turn position | `protocol_eval` |
| B15 | `src/protocol.cpp` | `eval` refused while a search runs | `protocol_eval` |
| B16 | `src/protocol.cpp` | (the first builder's code) the mover's clock does not bound a search at the end of input | `protocol_end_of_input_clock` |
| B17 | `src/protocol.cpp` | (the first builder's code) a refused `go` overwrites the running search's bound | `protocol_refused_go_keeps_the_bound` (not `protocol_go_while_thinking` or `protocol_end_of_input_unbounded`) |
| B18 | `tools/check_bench.py` | the check passes on exit status 0 alone | unit |
| B19 | `tools/check_bench.py` | `--record` writes the pin from a bench that exited nonzero | unit |
| B20 | `tools/check_bench.py` | the check trusts the engine's `ok` without reading the printed signature | unit |
| B21 | `tools/check_bench.py` | the pin's last of several signature lines read | unit |
| B22 | `tools/check_bench.py` | the first of two printed signatures read | unit |

21 of 22 caught, each by a failing check, none by a hang. The table is the last run, all 22 in one pass, on the code as committed. In the first run B16 did not build as first written (an unused variable under warnings as errors) and was rewritten, and B4 passed the pin, as above. The files were restored byte for byte: `src/protocol.cpp` SHA-256 `0896ec2e...3fe8c0f055`, `tools/check_bench.py` `4ef34483...877ad8302a`.

**The review round's 24**, each planted alone on the code of this round, the targets rebuilt, the named cases run (all the `protocol_` cases for the loop's faults, which are the tests reviewer's R numbers), the file restored byte for byte and its SHA-256 checked, by a scratch script outside the tree (`fixB/plant.py`). E1 to E6 are in the engine object (`src/engine.cpp`) and listed in the engine report too; B1 is this round's change to `bench`; R36 is checked by CI's new lines, run locally under `bash -e` as the workflow runs them; T3 and T5 by the tool's unit tests.

| # | File | Fault | Caught by | Seconds |
| --- | --- | --- | --- | ---: |
| E1 | `src/engine.cpp` | the hard limit tested by the main thread alone (the old rule) | `threads_the_hard_limit_seen_by_a_helper` | 5 |
| E2 | `src/engine.cpp` | the helper-start loop ignores `stop()` and `halt` | `threads_stop_before_the_helpers_start` | 5 |
| E3 | `src/engine.cpp` | a helper searches though `stop()` came before its search | `threads_stop_before_the_helpers_start` | 5 |
| E4 | `src/engine.cpp` | the end record's time read outside the try | `engine_failures_at_the_end_of_a_go` (the program ends: an uncaught exception) | 0.3 |
| E5 | `src/engine.cpp` | `on_thread_end(0)` outside the try | `engine_failures_at_the_end_of_a_go` (the same) | 0.3 |
| E6 | `src/engine.cpp` | the search-options seam not applied | `engine_no_turn_when_stopped_in_the_roots_retries`, `protocol_no_turn` | 3 |
| B1 | `src/protocol.cpp` | `bench --expect` refused while a search runs exits 0 | `protocol_bench_refusals` | 7 |
| R6 | `src/protocol.cpp` | `write_line` does not flush | `protocol_every_line_flushed` | 6 |
| R7 | `src/protocol.cpp` | `write_lines` does not flush | `protocol_every_line_flushed` | 8 |
| R12 | `src/protocol.cpp` | `stop` ignored | 10 cases, each by `stop_and_wait`'s 20-second bound or a REQUIRE on an empty result: `protocol_isready`, `_setoption`, `_newgame`, `_position`, `_go_tokens`, `_go_while_thinking`, `_stop`, `_mid_turn`, `_bench_refusals`, `_eval` | 206 |
| R14 | `src/protocol.cpp` | no `bestmove` for a turn | 26 cases, each as soon as the search had ended without its mark (`protocol_stop`, `_end_of_input_bounded` and `_run_main_go` among them) | 8 |
| R15 | `src/protocol.cpp` | the wrong side's clock bounds the search | `protocol_end_of_input_unbounded` (`run_within`'s bound) | 26 |
| R17 | `src/protocol.cpp` | `depth` not clamped below | `protocol_negative_depth` | 6 |
| R20 | `src/protocol.cpp` | the end of input does not wait for the end mark | `protocol_end_of_input_waits_for_the_end_mark` | 4 |
| R22 | `include/fractal/protocol.hpp` | bench's Hash 128 | `protocol_bench_engine` | 6 |
| R23 | `src/protocol.cpp` | bench ignores the loop's EvalFile | `protocol_bench_engine`, `protocol_bench_follows_evalfile` | 6 |
| R26 | `src/protocol.cpp` | `bench depth 255` refused | `protocol_bench_depth_max` | 6 |
| R29 | `src/protocol.cpp` | `eval countclass` prints the stack | `protocol_eval_moved_stack_map` | 6 |
| R31 | `src/protocol.cpp` | NoTurn: no reason before `nobestmove` | `protocol_no_turn` | 8 |
| R32 | `src/protocol.cpp` | Failed: `nobestmove` without its reason | `protocol_failed_search` | 6 |
| R34 | `src/protocol.cpp` | the command-line form skips the end of input | `protocol_run_main_go` | 6 |
| R36 | `src/main.cpp` | `main` returns 0 whatever `run_main` returns | CI's new lines: "exit status 0", the step fails | |
| T3 | `tools/check_bench.py` | the check ignores the exit status | unit (`test_a_bench_that_exits_nonzero_fails`) | |
| T5 | `tools/check_bench.py` | a pin line with trailing text accepted | unit (`test_a_bad_pin_is_an_error`, two texts) | |

All 24 caught, each by a failing check and none by the watchdog. The seconds are the whole run of the named cases with the fault in place (Release, this machine). In a first pass R12 and R14 ended the run with a crash: `protocol_stop` read `got.back()` of an empty result after a CHECK that did not stop the case; it is now a REQUIRE, and the table is the second pass. R36 first passed locally because the scratch script ran without `-e`; CI runs every step under `bash -e`, as the table's run did. Two of the engine's existing thread cases asserted that every helper of every go starts; E1's first pass showed that a go under a node cap, or stopped at once, now starts fewer (184 threads against 244), as the engine's finding 4 intends, and the two checks were brought to the new rule (the engine report says how).

## Review

Two independent reviews read this piece on 5 December 2026, at `a2c9e3c`, each in a copy of the tree of its own on the MacBook Air, under Apple clang 15.0.0 (clang-1500.1.0.2.5), Release with warnings as errors and a ThreadSanitizer build; a third, of the engine object's concurrency, read `c134025` beneath it (its findings are the engine report's). None changed a file in the repository. Every finding was accepted, and each is closed below, in the code, a case or a ruling, but the two that lie in the search (conformance 1 and 2), which stand as rulings 38 and 39.

- **Correctness and conformance.** It drove the program through pipes: 440 random sessions with up to 4 threads (every command and `go` token, bad values, empty, tab, CR and NUL lines, `stop` idle, `quit` mid-script, the end of input mid-search), hostile input (a 2 MB line, 20,000 moves, invalid UTF-8, values at the 64-bit limits), `quit` while thinking, 150 `position` and `go` pairs sent at once after each `bestmove`, self-play through the text alone on all 24 bench starts and 16 more set-ups (746 turns, 1,493 pvs replayed), the mate scores, determinism three times (once scalar), the bench after other commands, and 120 sessions under ThreadSanitizer: no hang outside findings 1 and 2, no report, one end mark for every accepted `go`. It found seven things.
  1. **On two positions reached by self-play the root found no turn,** so `nobestmove` came out where spec §11 means "no legal turn", and a `nodes` or `depth` go did not end for ten minutes. In the search, not the loop: ruling 38, with the session's probe of the two positions.
  2. **A node limit does not bound the time inside one generator** (43 s for `go nodes 300` on Timeline Battleground after 13 turns). In the search: ruling 39.
  3. **`Hash 65536` then `isready` got the process killed** on the 16 GB machine. In the engine's option range: a ruling of the engine report (accept, the operator's setting).
  4. **`bench --expect S` refused while a search runs left the exit status 0.** Closed: it is now 1 (`src/protocol.cpp`), held by `protocol_bench_refusals` (fault B1 below).
  5. **A piped script cannot run two searches in a row**, since a `go` that arrives while one runs is refused. Closed in the header comment and "The end of input" above: one search a script, or wait for each end mark (ruling 40).
  6. **Under `Nodestime`, `time 0` comes with `nps` = nodes × 1,000.** The engine's `nodes_per_second`; a note in the engine report.
  7. **"No clock is read" holds for the engine's clock, not the process:** the copied rules engine's search records a start time it never uses here. A note in the engine report.
- **The tests, with faults planted afresh.** It planted 46 faults, each alone (R1 to R38 in the loop and the program, T1 to T8 in the tool), and wrote 7 probe cases. 13 faults were caught by no case. It found nine things.
  1. **No case held "every line is flushed"** (R6, R7). Closed: `protocol_every_line_flushed`, a stream buffer that records each flush.
  2. **No case reached the Failed or the NoTurn end path** (R32, R31). Closed: `protocol_failed_search`, and `protocol_no_turn`, which a new test seam of the engine makes possible (`EngineSeams::search_options`: the generator's and the detector's budgets at one node, the search stopped before the root's first retry).
  3. **The command-line form was tested only with commands that need no search** (R34). Closed: `protocol_run_main_go`.
  4. **`bench` ignoring the loop's EvalFile was caught by nothing** (R23). Closed: `protocol_bench_follows_evalfile` (two nets, two signatures) and `protocol_bench_engine`.
  5. **`eval countclass` printing the stack could not be caught** with the bootstrap net, whose stack map is the identity (R29). Closed: `protocol_eval_moved_stack_map`, on test net 1 with the stack map 2, 0, 4, 1, 3 saved as a net file, with a guard that the two differ on every position it reads.
  6. **The range edges were not tested** (R17, R26). Closed: `protocol_negative_depth`, `protocol_bench_depth_max`.
  7. **Three faults were caught only by the 300-second watchdog** (R12 `stop` ignored, R14 no `bestmove`, R15 the wrong side's clock). Closed: the session's waits in the suite now end as soon as the engine has ended its go (an end mark that will never come fails at once), a `stop` must take effect within 20 s (`kStopBound`) or the case fails and the engine is stopped directly, and the unbounded end-of-input runs run on a thread of their own held to the same bound. Each of the three now fails by a check (table below).
  8. **Not caught, harmless as the code stands:** R21 (no `new_game` in bench) stands, as ruling 22 says. R22 (bench's Hash 128) is now held by `protocol_bench_engine`, through a new seam that sees bench's own engine (`ProtocolSeams::on_bench_engine`), against the literal values of ruling 19. R36 (`main` returning 0) is held by CI: each build job's scripted-session step now runs `fractal bench nodes 50 --expect 1` and requires a nonzero exit status and the `differs` line; in the suite, `protocol_bench` already holds `run_main`'s 1 for a differing `--expect`. R20 (the end of input without the engine's wait) is now caught every time by `protocol_end_of_input_waits_for_the_end_mark`, whose line seam holds the end sink on its first line until the test has read what the loop wrote. R9 and R30 stand: no input tells them apart. T3 and T5 are now caught by the tool's unit tests.
  9. **Two slips:** `protocol_score_text` printed "6 mates proven" where it holds 5, now corrected; the Tests section said every engine has one thread and Hash 64 MiB, now corrected (four cases change them).

## Checks

Rerun after the review round, 5 December 2026, in the worktree, on the code of this round, on a MacBook Air (Apple M4, 10 cores, 16 GB), Apple clang 15.0.0 (clang-1500.1.0.2.5), `build/engine`, Release, warnings as errors (`-DFRACTAL_WERROR=ON`).

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | exit 0, "ninja: no work to do." after the last build, which built with warnings as errors and printed only the linker's note "ignoring duplicate libraries: 'libt5d_core.a'" |
| The copied suite, with its inventory | "total 366 0 3 (369 selected, 21.3 s)"; "inventory: 29 suites as recorded (t5d-tests.tsv)", exit 0 |
| Fractal's suite, without `--inventory` (the session records the inventories) | "test_engine.cpp 20 0 0", "test_protocol.cpp 38 0 0", "test_threads.cpp 14 0 0", "test_timeman.cpp 9 0 0"; "total 370 0 0 (370 selected, 105.4 s)", exit 0 |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "210 files of this repository ..."; "0 match(es) to settle, 3 waived", exit 0 |
| `tools/check_search_calls.py` | "11 search sources, 0 findings" |
| `python3.12 -m unittest discover -s tools/tests` | "Ran 52 tests", "OK" |
| `python3.12 tools/check_bench.py --exe build/engine/fractal`, and with `FRACTAL_SIMD=scalar` | "check_bench: the signature is 5910712389654120484, as pinned (bench-signature.txt)", exit 0, both: the pin did not move |
| CI's scripted-session step, run under `bash -e` | the session's lines, `bestmove (0T1)b1a3` last; then `fractal bench nodes 50 --expect 1`: "bench expect 1 differs from the signature 14819082559522348104", exit status 1, the step passes |
| `fractal-searchcheck --records build/t0db --depth 2 --nodes 1000 --stride 50 --net test:1 --driver plain` | "findings: 0"; checksum 10077710911993804378, the base's |
| ThreadSanitizer, `build/tsan` (`-DFRACTAL_SANITIZE=thread`, RelWithDebInfo), `TSAN_OPTIONS=halt_on_error=1:second_deadlock_stack=1`, each group alone | `fractal-tests protocol_`: "38 passed, 0 failed, 38 run" in 28 s; `engine_`: "22 passed, 0 failed, 22 run" in 20 s; `threads_`: "19 passed, 0 failed, 19 run" in 19 s; `timeman_`: "9 passed, 0 failed, 9 run" in under 1 s (a name fragment selects every case whose name holds it); no report in any. CI's g++ job is the check of record |

The records were the main tree's `build/t0db` (761 records), read by absolute path.

- **Not run here:** `harness.py verify` and `gate --tier commit` (the oracles' builds exist only in the main tree, and the harness cannot run in this worktree); the nightly tier; `fractal-legality --verify` (no copied code changed).
- **Not built here:** g++ 13.3, clang 18.1 and MSYS2's g++ 16.2, which CI builds with; the x86 kernel paths; Windows.
- **The inventories are not recorded.** `tests/test_protocol.cpp` (38 cases), `tests/test_engine.cpp` (20) and `tests/test_threads.cpp` (14) all start threads: `tools/inventory/fractal-tests.tsv` and `tools/inventory/fractal-tests-thread.tsv` both need them, by their own commands, and the thread job must never skip them. The session records both when it merges.
- **No pin moved.** The bench's signature is unchanged by this round.

## CI

`.github/workflows/ci.yml`, in the worktree, for the session to carry over:

- **The four build jobs** (linux gcc, linux clang, windows, linux arm64) each run `python tools/check_bench.py --exe build/engine/fractal` twice: on the widest kernel path the runner has (the engine's own choice) and with `FRACTAL_SIMD=scalar`, the variable the engine reads to choose its path and the one the address and undefined-behaviour job sets for its scalar run. The `fractal-searchcheck` steps select no path, so the bench names both. Then one scripted session piped into `fractal` (`5duci`, `isready`, `position startpos`, `go depth 2`, the end of input), printed, whose output must hold `5duciok` and a `bestmove` line. Since the review round the same step also runs `fractal bench nodes 50 --expect 1`, prints its output and exit status, and requires a nonzero exit status and the line `bench expect 1 differs from the signature ...`: the program's exit status (`src/main.cpp`), which no case of the suite reaches (fault R36).
- **Not added to the two sanitiser jobs.** The address and undefined-behaviour job runs the protocol suite, `bench` and `eval` included, in its two runs of Fractal's suite; the thread job does too.
- **The thread-sanitiser job needed no new step:** it runs every suite of Fractal's that `--skip-suite` does not name (only `test_search_driver.cpp` and `test_tt.cpp`), so `test_protocol.cpp` runs there with the engine and thread suites; its comment now names it with them, never to be skipped.
- **The tool's unit tests** run in the copy-check job's `python -m unittest discover -s tools/tests`, with the others.

**CI on the merged commit** (`a38bf25`, run 47475686175, 5 December 2026; a table of the branch's runs is in `G1c-driver.md`, "CI"). It was the first build of the 5DUCI code by any compiler but Apple clang, and nothing had to change.

- **Seven jobs passed:** linux gcc 13.3 (7 min 16 s), linux clang 18 (7 min 28 s), Windows MSYS2 g++ 16.2 (9 min 26 s), arm64 (5 min 12 s), the gate's commit tier, the copy check with the tools' unit tests, and address and undefined behaviour (30 min 40 s). Each build job printed "test_protocol.cpp 38 0 0", "total 378 0 0" and "inventory: 21 suites as recorded (fractal-tests.tsv)"; the address and undefined-behaviour job ran the 378 cases on the widest path and again on the scalar path, the suite's `bench` and `eval` cases among them.
- **The thread sanitiser on g++ passed the whole suite,** this piece's 38 cases with the engine's and Lazy SMP's: "total 378 0 0 (378 selected, 3164.5 s)", no ThreadSanitizer report. It ran under the workflow as pushed, which runs every suite, and the job's cap of 60 minutes cancelled it before the copied suite's step, so the job does not show green.
- **Not run in CI:** the steps this section lists (the bench's check on both kernel paths, the scripted session, the differing `--expect`). They are in the commit that changes the workflow, which the session's token may not push ("At the merge", below). So the bench's signature has been printed by Apple clang on NEON only, on the widest and the scalar path.
- **Those steps ran in CI later that day,** in the run of the workflow's own commit (`ec8ae40`, run 47517225206, all eight jobs passed; the code is `a38bf25`'s). `tools/check_bench.py` printed "the signature is 5910712389654120484, as pinned" twice in each build job, on the widest path and with `FRACTAL_SIMD=scalar`: linux gcc 13.3 (AVX2 on that runner), linux clang 18 and Windows MSYS2 g++ 16.2 (AVX-512), and arm64 (NEON). So NE4's pinned count is the same on every CI target and on Apple clang. The scripted session printed "5duciok" and "bestmove (0T1)b1a3" on all four, and `bench nodes 50 --expect 1` printed "bench expect 1 differs from the signature 14819082559522348104" with exit status 1 on all four. The thread sanitiser's job ran this piece's 38 cases in its `--skip-suite` line ("total 326 0 52", no report) and showed green for the first time.

## At the merge

By the session, on 5 December 2026. The piece's three commits in the worktree (`23b1d80`, the command loop; `a2c9e3c`, `bench`, `eval`, the pin, CI's steps and this report; `66971e2`, the reviews' findings closed) were carried onto `phase-1c-search` on top of `a076a97`. Every file is the worktree's, byte for byte (each file's blob hash compared with `66971e2`'s), but for this report, where the session filled in "Delegate decisions", brought ruling 38 up to date and added this section.

- **The bench's pin was not recorded again.** The main tree's search holds two changes the worktree's did not (the correction to the proof typing and the root's retries made an option, `G1c-driver.md`), and the signature is the same there: 5910712389654120484. Neither change reaches the bench's 24 searches of 5,000 nodes.
- **Both inventories were recorded again by their commands:** `tools/inventory/fractal-tests.tsv` from 20 suites and 336 cases to 21 and 378 (`test_protocol.cpp` 38, `test_engine.cpp` 18 to 20, `test_threads.cpp` 12 to 14); `tools/inventory/fractal-tests-thread.tsv` to 326 run and 52 left out. `test_protocol.cpp` starts threads and runs in the thread-sanitiser job.
- **CI's new steps are in the commit that changes the workflow,** which the session's token may not push (`G1c-driver.md`, "CI"): the bench's check on both kernel paths, the scripted session and the differing `--expect` have not run in CI. Here they print what the table says.
- **The engine object's part of this commit** (the concurrency review's findings) is reported in `G1c-engine.md`, "The concurrency review".

**Checks on the merged tree,** MacBook Air (Apple M4, 10 cores, 16 GB), Apple clang 15.0.0 (clang-1500.1.0.2.5), Release, warnings as errors:

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | Built, warnings as errors |
| The copied suite | "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "test_protocol.cpp 38 0 0", "test_engine.cpp 20 0 0", "test_threads.cpp 14 0 0", "test_timeman.cpp 9 0 0", "total 378 0 0"; "inventory: 21 suites as recorded (fractal-tests.tsv)" |
| The thread job's line, without the sanitiser | "total 326 0 52"; "left out test_search_driver.cpp: 37 tests", "left out test_tt.cpp: 15 tests"; "inventory: 21 suites as recorded (fractal-tests-thread.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "210 files of this repository"; "0 match(es) to settle, 3 waived" |
| `tools/check_search_calls.py` | "11 search sources, 0 findings" |
| `python -m unittest discover -s tools/tests` | "Ran 52 tests", "OK" |
| `harness.py verify` | All eight sections "ok" |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-searchcheck`, CI's two lines | `--driver plain` 10077710911993804378, the full driver 1885327506247645378; "findings: 0" each |
| `fractal-notation --records build/t0db --games 733` | "differences: 0" |
| `tools/check_bench.py --exe build/engine/fractal`, and with `FRACTAL_SIMD=scalar` | "the signature is 5910712389654120484, as pinned (bench-signature.txt)", exit 0, both |
| The scripted session, as CI's step runs it | `5duciok`; `bestmove (0T1)b1a3` last; `fractal bench nodes 50 --expect 1`: "bench expect 1 differs from the signature 14819082559522348104", exit status 1 |
| ThreadSanitizer (`build/tsan`, `-DFRACTAL_SANITIZE=thread`, RelWithDebInfo; `TSAN_OPTIONS=halt_on_error=1:second_deadlock_stack=1 fractal-tests protocol_ engine_ threads_ timeman_`) | "88 passed, 0 failed, 88 run", no report, exit 0 |

- **Not run:** the nightly tier; `fractal-legality --verify` (no copied code changed); g++, MSYS2 and the address and undefined-behaviour sanitisers, which CI runs; the whole suite under ThreadSanitizer.

**Changed since, with step 10's self-play piece** (6 December 2026; `G1c-selfplay.md`, "The reviews"). That piece's verifications ran the whole test program under load and beside a second copy of itself, and four cases of this piece could fail at random there. No assertion was removed.

- **`protocol_mate_scores`:** the session whose two info lines are compared whole has a clock that never moves (`still_clock()`), since their time and nps came from the real clock.
- **`protocol_bench_engine`, `protocol_bench_follows_evalfile` and `protocol_eval_moved_stack_map`:** each writes its net in a directory of the test's own (`tests/own_dir.hpp`), and `saved_net` takes the directory. `protocol_bench_engine` failed when another test program removed the net of the same name.
- **The faults these cases exist to catch still fail them** (`G1c-selfplay.md`, faults W1 to W4: the bench's Hash, the bench ignoring EvalFile, countclass printing the stack, EvalFile read and the bootstrap kept).

**Changed since, with the quiescence piece** (6 December 2026; `G1c-quiescence.md`). No file of the protocol changed. Two things a user of `fractal` sees did:

- **The bench's signature moved, from 5910712389654120484 to 15630643317106850130,** recorded again by its command (`tools/check_bench.py --record`). The engine builds its searches from `SearchOptions`' defaults, which now hold quiescence of two turns, so the bench's 24 searches of 5,000 nodes are other trees (117,377 nodes in all where there were 120,000). Where this report gives the old number it is the search's before that piece.
- **A depth above the search's greatest is searched to the greatest.** The protocol's own ranges are as they were: `go depth N` is still read from 0 to `kMaxPly` and `bench depth` refused above it. The engine clamps beyond that (`G1c-engine.md`, "At the merge"), so `go depth 255` and a bare `go` search to 253 with quiescence at its default.

## Delegate decisions

The owner's instruction of 4 December 2026 ("continue with using a fable agent to answer questions you would normally ask me and when updating the spec doc") puts to a delegated agent each question the session would have asked him; the first, third and fourth delegates' decisions are in `G1c-driver.md`, "Delegate decisions". For this piece the second delegate decided four things about 5DUCI beyond the draft, on 4 December 2026, before the piece was built. It changed no file and opened no other engine's file. Each decision is the owner's to confirm or reverse.

1. **The UCI words are written from the published UCI specification's text** (B1), read from somewhere that is not an engine's repository, cited by title, date and URL, and not pasted into the tree: it is a specification, not an engine, and the draft says it derives from it. Spec §11 says which words exist and governs where it differs from UCI (turns, `submit`, one-word names). `infinite` is accepted as the bare `go` the draft's example already runs until `stop`. Nothing else is built, and unknown tokens are skipped.
2. **A reading pass of Kairos's documents was allowed, documents only** (B2), for the protocol's words: the README and `docs/` at the harness's pin, the passages that match protocol words, reported in prose with file and line; nothing on search, evaluation or how time is spent; nothing under `src/`, `tests/` or `scripts/`. If the pin's documents had lacked the delay tokens, the README at the yardstick's commit on GitHub's pages; if neither named them, no token and a question to the owner. Reading the source that parses `go` was refused (ruling 11 of `G1b.md` forbids protocol code, and a read cannot be undone), and so was inventing tokens (an invented token works with nothing and fails silently). `bestmove` and the principal variation are built as spec §11 words them; a difference in Kairos's documents is reported as a ruling, not followed (rulings 31 to 37).
3. **`info`, and `id name`, `id author` and one `option` line for each option of NE2, all before `5duciok`** (B3): spec §11 lists `info`, which already needs a tool that skips lines it does not know, and no tool can discover the options otherwise. The alternative recorded is a bare `5duciok`.
4. **Three points are the owner's** (B4), built as the delegate decided and listed among the rulings:
    - a position that ends in the middle of a turn: Fractal searches turn starts only, so `go` there answers an `info string` with the reason, then `nobestmove`, and every `go` gets its end mark. Completing the turn is owed, and his to schedule;
    - as a verdict, `nobestmove` is sent only on a proof (ruling 1 of the base), for mate and stalemate alike; the `info` score tells them apart;
    - no new option, since NE2 is Committed: a `fen` start is read under the default ruleset with every timeline initial, and takes a named set-up's rule family where its boards equal that set-up in the rules engine's table.

**What the reading pass opened,** on 4 December 2026 (`AGENTS.md`: a reading pass's commit of an engine the harness pins is listed in the gate report, and `tools/copy_check.toml` names neither commit):

- **Kairos at `8bfea4a6e8d1cec2cc27cafa387b1bd78c0c94e0`,** the harness's pin, in the local checkout: `README.md` lines 10 to 57 (lines 10 to 12 and 51 to 57 describe search, evaluation and skill levels; they fell inside the window, were seen and are unused); `docs/mate_verification_design.md` lines 56 to 60, 68 to 72 and 102 to 106 (lines 105 and 106 are about time spent; seen, unused); `docs/search_audit.md` lines 126 to 128. A first search for protocol words also scanned two code files under `docs/performance_audit/` and the data files; its output went to a file the agent did not open, and the 2 KB preview that reached it held no line of those files. A second search showed one-line hits from the other documents under `docs/`, none read further. Nothing under `src/`, `tests/`, `scripts/` or `data/` was opened, no GitHub page, and the yardstick's commit `194e426` was not consulted (not needed).
- **The UCI text:** "Description of the universal chess interface (UCI)", April 2006, `engine-interface.txt` in `uci.zip` from shredderchess.com/download/div/uci.zip (SHA-256 beginning `966de351` and ending `6343e`), read in full; found through chessprogramming.org/UCI (for its links only) and shredderchess.com's pages.
- **What it found** is in "What was read", above, and in rulings 31 to 37: the delay tokens `wdelay`, `bdelay`, `wtldelay` and `btldelay`, in milliseconds; `bestmove` with every move of the turn and no `submit`; `submit` after every turn of a principal variation; and what Kairos's documents leave unsaid (how the two delays add, whether depth and mate count turns, `nobestmove`).

The second delegate also noted, for the owner: spec §11 needs sentences for the sources beyond the draft, for the `id` and `option` lines, and for the second meaning of `nobestmove`.

A fifth delegate, asked on 5 December about step 10's self-play (its record goes with that step's report), noted two things that bear on this piece, for the owner: spec §12.3 has no rule for an unproven `nobestmove` in a match, and spec §11 still says `nobestmove` "says the mover has no legal turn", so another engine's match tool will read it as the game's end (ruling 38); and a timed `go` at a root that keeps asking its detector can answer up to about one hard limit late, since with doubling the call in flight is as large as all the calls before it together (its arithmetic, not a measurement).

## Rulings needed

Rulings 1 to 18 are the first builder's choices in the loop; 19 to 30 the second builder's, in `bench`, `eval`, the pin and CI; 31 to 37 the differences from spec §11, from UCI and from Kairos's documents that the reading pass listed. 38 to 40 come from the review round (Review, above). Each says what was built, the alternative and a recommendation.

1. **`id author Silicon Spider`.** The only notice in the repository naming the copyright holder is the register's NE5 row ("copyright the owner's", `docs/DECISIONS.md`). The alternative: no `id author` line until a fuller notice exists. **Recommended:** confirm, or give the name to write.
2. **`id name Fractal 0.1.0`,** the version CMake's `PROJECT_VERSION`, passed to the library as `FRACTAL_VERSION`. The alternative: a version string in the source. **Recommended:** accept.
3. **An unknown first word ignores the whole line** (the draft's Notes 2). The alternative: UCI's rule, skipping unknown words until a known command ("joho debug on"). **Recommended:** accept; the draft governs here.
4. **Command words and `go` tokens match exactly, in lower case;** option names in any case. The alternative: commands in any case. **Recommended:** accept.
5. **`setoption`:** the key is the words between `name` and `value`; the value is the rest of the line, its inner spaces kept; `<empty>` or no value is the empty value. The alternative: one-token values, with `<empty>` taken literally. **Recommended:** accept (a path may hold spaces; UCI writes the empty string `<empty>`).
6. **Refusals are `info string` lines carrying the engine's or the reader's own text,** with `position`'s token index (0 the first), and nothing changes. The alternative: silence, as the draft says nothing of errors. **Recommended:** accept.
7. **A `go` value that is not an integer** is reported and its token ignored, the next token read on its own, and the `go` still runs, possibly unbounded; negative times are handed on for the time manager to clamp; the loop clamps `depth` to 0 .. 255. The alternative: refuse such a `go` with an `info string` and `nobestmove`. **Recommended:** accept.
8. **`position`'s arguments are strict** (`parse_position`'s rule): an unknown token is an error. The alternative: UCI's skip. **Recommended:** accept; a position half read is worse than one refused.
9. **Mate distance in turns from the root, and the bounds.** `mate n` counts every turn from the root to the mated node, positive when the mover mates, negative when it is mated, `mate 0` when it is mated now; UCI counts the mover's moves, so UCI's "mate n" is Fractal's `mate 2n - 1` and UCI's "mate -n" Fractal's `mate -2n`. A proven lower-bound win prints `mate p lowerbound`, a proven upper-bound loss `mate -p upperbound`; every other result `cp`, clamped to ±32,000, with its bound word; bound NONE no score. The alternatives: the mover's turns, as UCI; print NONE as a bare `cp` (which reads as exact); abort on an unproven mate value. **Recommended:** confirm (spec §11's "mate distance count turns").
10. **One `cp` is one evaluation unit as it is** (NL5's logistic over 400; the bootstrap net's pawn is 100). The alternative: rescale to a pawn of 100 for every net. **Recommended:** accept until a trained net makes the difference real.
11. **An `info` line before every end mark of a search that ran,** from the end record, repeating the last iteration's line when that is the outcome; MidTurn and Failed get an `info string` and `nobestmove` only. The alternative: no repeated line. **Recommended:** accept (UCI asks for a final `info` with the statistics before `bestmove`).
12. **`nps` and `time` only when the record carries a time; `pv` only when the line holds a turn.** The alternative: `time 0 nps 0` where no clock was read. **Recommended:** accept (NE4: the line is then the same on every run).
13. **The end of input waits for a search bounded by `depth`, `nodes`, `movetime` or the mover's clock,** and not `infinite`; any other is stopped; the state is polled every millisecond. The design named `depth`, `nodes` and `movetime`; the mover's clock was added because the engine treats it as bounding (a case now holds it). The alternative: the design's list, which stops a clocked search at once. **Recommended:** accept.
14. **`quit` silences the sinks:** no `info` line or end mark after it is read, then `bye`; the end of input writes no `bye`. The alternative: the stopped search's `bestmove` before `bye`. **Recommended:** accept (the draft's `quit` asks for `bye` alone).
15. **`isready` runs `prepare()` and writes the memory note at every `isready` while idle.** The alternative: the note once per change of Threads or Hash. **Recommended:** accept.
16. **CR and LF anywhere in a line are read as spaces.** The alternative: CR only at the end. **Recommended:** accept.
17. **A refused `go` (a search running) gets an `info string` and no end mark** (engine ruling 17), and leaves the running search's bound as it was. The alternative: an immediate `nobestmove`, which a GUI would read as the running search's. **Recommended:** confirm.
18. **All the program's logic is in `run_main`,** so the suite reaches it, and no test runs the binary as a subprocess; CI's scripted session does. The alternative: a test that runs the binary. **Recommended:** accept.
19. **`bench` runs on an engine of its own:** one thread, Hash 64 MiB, the loop's net and clock seam, a new game before each position; the loop's engine is untouched. The alternative: the loop's engine, after setting Threads 1, which would lose the user's table and options. **Recommended:** accept.
20. **The bench's positions:** the sixteen set-ups' starts and eight t0database positions (1 to 4 timelines, three set-ups among them), held in the source. The alternatives: more game positions (each costs about 0.08 s at 5,000 nodes) or positions chosen by a rule. **Recommended:** accept; widen it when the search is faster.
21. **The default limit is 5,000 nodes a position and no depth limit:** 120,000 nodes, about 2 s here. The alternative: a depth limit with a node cap, which leaves the counts free to move but whose cost varies by orders of magnitude between positions (at depth 3, from 21 nodes on Focused - Just Kings to over a million on four positions). **Recommended:** accept.
22. **A fresh engine state for each position** (`new_game`: the table emptied, its generation 0, every cache emptied), so that each position's numbers are its own whatever the order. Planting its removal (B2) changed no output: no entry of one position serves another today. The alternative: one state for the whole run. **Recommended:** accept.
23. **The signature is a hash of the whole trace, not the total of the nodes** (spec §11's "node-count signature"; NM16's "the `bench` node count is equal on every CI target"; the design's "the SIGNATURE: the total node count"). Under a node limit the total is the limit times the positions, whatever the search does, so it would hold nothing. The trace holds every iteration's node count, which is what NM16 asks to be equal, and its scores, lines and turns. The total is still printed. The alternative: the total of the nodes under a depth limit (ruling 21's alternative). **Recommended:** accept, and reword spec §11 and NM16 to "a signature over the node counts and results".
24. **`bench`'s arguments are strict:** an unknown word or a bad value refuses the run with exit status 1, unlike `go`. The alternative: `go`'s rule, skipping and reporting. **Recommended:** accept; a mistyped CI line must not pass.
25. **`bench`'s lines start with `bench`,** not `info string`, since `bench` is a command a person or CI types, not a GUI. The alternative: `info string bench ...`, which a GUI would show. **Recommended:** accept.
26. **The pin's file and tool:** `tools/inventory/bench-signature.txt`, read and recorded by `tools/check_bench.py`, outside `.github/`; the check needs both the engine's `ok` and the printed signature equal to the pin. The alternative: the number in the workflow, as `fractal bench --expect N`. **Recommended:** accept; one command records it again.
27. **CI runs the bench on the widest path and on the scalar path in each build job,** `FRACTAL_SIMD` choosing the path; not in the sanitiser jobs, which run the suite's bench cases. The alternative: the widest path only. **Recommended:** accept (spec §8.4: every path gives the same result).
28. **`eval` writes eight lines,** `mover` among them; the head's input, hidden layers and clip counters are left out. The alternative: every field of `Evaluation`. **Recommended:** accept; a later piece may add `eval full`.
29. **`eval` on a mid-turn position writes an `info string` and nothing else;** while a search runs it answers. The alternatives: evaluate the turn start; refuse while thinking. **Recommended:** accept.
30. **The protocol suite's bench cases cost about 5 s under ThreadSanitizer here,** most of it the bench's table built 3 times and emptied 69 times. The alternative: one bench run in the suite, the command-line form untested. **Recommended:** accept.
31. **The two delays** are Kairos's tokens `wdelay` / `bdelay` (a turn) and `wtldelay` / `btldelay` (an active timeline), in milliseconds, which spec §11 names without tokens; how they combine (engine ruling 7) is Fractal's. **Recommended:** adopt the tokens in spec §11.
32. **`depth`, `nodes` and `infinite`** are UCI's, which Kairos's documents do not list; a bare `go` waits for `stop`, as the draft's example. **Recommended:** confirm.
33. **The increment is a turn's** (`winc` / `binc`); UCI's is a move's, Kairos's unstated. **Recommended:** confirm, and say so in spec §11.
34. **`nobestmove`** is the draft's and spec §11's; Kairos's documents do not name it, and UCI has `0000` for a null move. Its second meaning (a mid-turn position, no turn found) is delegate B4's. **Recommended:** confirm, and add the second meaning to spec §11.
35. **No `wdl`, `roots` or `multipv` in `info`,** which Kairos adds; no `MultiPV`, `Skill Level`, `OwnBook` or `MateVerify` option. A reader of Kairos's form must tolerate their absence, as UCI says. **Recommended:** accept; NE2 is committed.
36. **`id` and `option` lines before `5duciok`** (delegate B3), which the draft does not define and Kairos's documents do not show; a draft-strict GUI ignores them as unknown lines. The score is the side to move's, as Kairos's documents and UCI say and spec §11 does not. **Recommended:** add both to spec §11.
37. **The draft version.** Spec §11 says Kairos speaks draft 0.3.3; Kairos's documents name no version. **Recommended:** keep the claim only once it is checked over the wire, in a match.

38. **What `nobestmove` means when the root found no turn and proved none absent** (the conformance review's finding 1; ruling 34's second meaning). On two positions the review reached by self-play through the text alone, the root's generator yielded nothing within its budget and the detector did not answer, so the root asked its detector again with doubled budgets, up to forty times (base ruling 2): `go nodes 300`, `go nodes 1500` and `go depth 1` had not ended after ten minutes, `stop` ended them in 0.5 to 0.9 s, and a timed go answered `info string the search was cut short before a legal turn was found or proven absent` and `nobestmove` after the hard limit plus one detector call (3.8 s for `movetime 3000`; 2.5 s for `wtime 10000 btime 10000`). A match tool reads that `nobestmove` as a claim that the mover has no legal turn. The session's probe of the two positions (a scratch program outside the tree that asks the rules engine's own detector, `t5d::detect_mate` with the hypercuboid method, under node budgets of 100,000 × 4^k; on the MacBook Air, seconds for scale only):

    | Position | Reached by | Timelines | Boards | Playable by the mover | In check | The detector |
    | --- | --- | ---: | ---: | ---: | --- | --- |
    | the review's `hang3.txt` | the Small set-up, 39 turns of self-play at 300 nodes | 107 | 517 | 103 | yes | undecided at every budget up to 409,600,000 nodes (325 s for the last call); 189 positions held at most; never the memory ceiling |
    | the review's `hang2.txt` | t0database record 0381 after 40 turns, then 18 turns of self-play | 89 | 430 | 74 | yes | undecided up to 409,600,000 nodes (280 s); 121 positions held at most |

    So whether they are checkmates is not known, and nothing in the tree can find a turn there: the search is not at fault for finding none. Both lie beyond the cap ND13 gives self-play and match games, 200 turns or 400 boards: a fifth delegate decided on 5 December that the cap is that row's, whichever a game reaches first (`G1c-driver.md`, "Delegate decisions"). The engine's own play made them: 300 nodes a turn with the bootstrap net took a 5 × 5 game from one timeline to 107 in 39 turns. What the protocol prints is as rulings 11 and 34 say: an `info string` with the reason, then `nobestmove`. Since this piece was built the count of the root's retries has become an option of the search (`G1c-driver.md`, ruling 41, a delegate's decision): 40 by default, so 5DUCI play is unchanged and a `nodes` or `depth` go at such a root still does not answer; self-play sets it lower. The alternatives: a lower default for play, so that a `nodes` or `depth` go ends there with this answer; hand the detector a time budget in timed play, so that a timed go ends at its hard limit; print a resignation or a null move instead of `nobestmove` in these cases, which a match tool would not misread as a mate claim. **Recommended:** decide with base ruling 2 and ruling 41 of `G1c-driver.md` after step 10's measurements; meanwhile, a match tool that stops games at ND13's cap never reaches either position.
39. **A node limit does not bound the time inside one generator** (the conformance review's finding 2). On Timeline Battleground after 13 turns of self-play (53 timelines, 266 boards, 53 playable by the mover; the session's probe), `go nodes 300` took 43 s, 89 nodes at 2 s, its time in `TurnGenerator::Impl::next`; `stop` ended it in 0.1 s. A node is counted when it is entered, and one node's generator may spend up to its own budget (spec 5.4) before the next poll. The bench's 24 positions do not reach it, so the bench and its pin are unaffected. It is the generator budget's sizing, owed before G1c closes (ruling 9 of 4 December). The alternatives: poll the stop predicate inside the generator (a rules-engine interface change); a smaller generator budget for nodes below the root. **Recommended:** settle it with the generator budget's sizing, as ruled on 4 December.
40. **A piped script runs one search** (the conformance review's finding 5). A `go` or `position` that arrives while a search runs is refused with an `info string` (ruling 17), so a script piped in with several `go`s gets output that depends on timing. Built: the header comment and "The end of input" say so: one search a script, or the script waits for each end mark before its next command, as a GUI does; CI's scripted session has one `go`. The alternative: queue a `go` or `position` that arrives while a search runs until its end mark, which UCI does not ask for and which a GUI that sends `stop` then `go` would not expect. **Recommended:** accept.

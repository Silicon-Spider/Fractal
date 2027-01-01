// Fractal - tools/bench/selfplay.hpp
//
// NM16's self-play games (docs/SPEC.md 12.1, NM16: "1,000 self-play games end in a verdict or
// the cap with no illegal turn"; 9.2, ND13's cap; 9.4, never a held-out game; 11, NE4): the
// library of the tool `fractal-selfplay` (tools/bench/fractal_selfplay.cpp), linked by the tool
// and by Fractal's suite (tests/test_selfplay.cpp). It is NM16's test and nothing else (G1b.md
// ruling 11): not spec 9.2's opening generator, not Phase 2's self-play, and nothing of its games
// is kept as data. The settings are the fifth delegate's of 5 December 2026 (the cap, an
// undecided end, the root's retries, the games), recorded in docs/gates/G1c-selfplay.md.
//
// New code written for Fractal, from the spec's text, the delegate's decisions and the session's
// design brief. It drives the engine object (include/fractal/engine.hpp) through its public
// interface, one engine for each thread that plays games (one unless --jobs says more: JOBS, below),
// each search on one thread, `nodes N` a turn; it implements no rule. Every turn
// the engine returns is checked APART from the search, through the rules engine's state machine
// (t5d::generate_moves, GameState::apply, GameState::submission_status and GameState::submit
// under the engine's check ruling), never through the search's replay. Every detector call it
// makes has a node budget. It calls neither per-move exact legality nor an unbudgeted verdict
// function (tools/check_search_calls.py holds these files to that). No floating point; no wall
// clock in any decision (the seconds a game took are read through a seam, printed for scale and
// kept out of every checksum).
//
// THE DEFINITIONS, in this file's words.
//
// THE GENERATOR OF DRAWS is splitmix64, in unsigned 64-bit arithmetic (wrapping):
//   state = state + 0x9E3779B97F4A7C15
//   z = state
//   z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9
//   z = (z ^ (z >> 27)) * 0x94D049BB133111EB
//   return z ^ (z >> 31)
// A DRAW in 0 .. n-1 is next() % n. Its bias is below n / 2^64: no draw here has n above 1,000,
// so no value is more likely than another by more than about 5 x 10^-17. GAME g's STREAM is the
// generator whose state starts at seed XOR (0xD1B54A32D192ED03 * (g + 1)) (wrapping), seed the
// run's seed: a function of the seed and g alone, so that game g is the same whether a run plays
// one game or a thousand, in any order, in any process. No standard-library distribution, shuffle
// or random engine is used.
//
// THE GAMES, g = 0 .. 999 (kGames). The SET-UPS are the sixteen named set-ups' starts in the
// order of the bench's table (include/fractal/bench.hpp: its first sixteen positions, read with
// parse_position; not retyped here).
//   g in 0 .. 15     set-up g's start, no opening turn, exactly `nodes` nodes a turn.
//   g in 16 .. 799   set-up g mod 16. Draws in this order: r in 0 .. 30, the game's NODES A TURN
//                    N = nodes x (85 + r) / 100 (integer division; 255 .. 345 for 300); k in
//                    1 .. 8, the OPENING TURNS wanted; then one draw a turn: the turn is drawn
//                    uniformly among the first min(32, as many as it yields) turns that a turn
//                    generator yields for the position, scored by the search's own option scorer
//                    (OptionScorer, ScoreRole::Root, no hint, and BRANCHES LAST and NEUTRAL BOARDS
//                    off whatever the engine's options say, so that the starts of the games stay where
//                    they are when the search's order moves) under the search's generator budget
//                    (SearchOptions::generator_nodes plus the position's move count, nodes;
//                    generator_stored, positions held; the engine's options). A generator that
//                    yields none ends the opening there, and the game records it. An opening turn
//                    is legal because a generator yielded it, and it is checked as the engine's
//                    turns are.
//   g in 800 .. 999  a t0database start. Draws: a game uniformly among the RECORD GAMES (below);
//                    then one of its turn starts uniformly, its start position included and its
//                    final position excluded (the game ended there); then r and N as above.
// THE RECORD GAMES are the START games of data/splits/t0database-nd8.tsv marked `usable`, less the
// games data/t0database/variants.tsv lists (played on another set-up than Standard - Turn Zero),
// whose record t0db-NNNN.5dpgn (NNNN the game's number, four digits) is in the records directory
// and replays to its end under the engine's check ruling (t5d::PgnReplay, as fractal-notation
// reads them), with at least one turn; in the order of their numbers. A held-out game is never
// one: spec 9.4, "never supplying a start for self-play".
// A START REFUSED: a start at or past the cap, or one where the engine's first answer is a verdict
// (mated or stalemated at the start), is not a game. A verdict at a start is first cross-checked
// as a verdict that ends a game is (below, "Mated, Stalemated"): agreeing, or undecided within the
// cross-check's budget (counted), the start is refused; contradicted (a turn found, or the other
// verdict), the game is a FAULT and is kept as that game, never drawn again. A start refused is
// counted by its reason, and the game's next draws are taken from the same stream (the whole start
// drawn again: r, then k and the opening, or the record, its turn start and r), at most
// kMostRefusals times; then the run stops with an error. For g in 0 .. 15 a refusal is an error at
// once. An undecided first answer is a game.
//
// A TURN. Before each start is tried the engine's new_game() empties its table and caches. At each
// turn start, BEFORE the engine is asked: THE CAP, T >= cap_turns (200) or B >= cap_boards (400),
// ends the game "cap" with its arm, turns first when both hold, and no verdict is asked. T is
// every turn of the game from its own start position (each side's turn one; a t0database start's
// human turns and the opening turns count); B is every board of the multiverse (every board of
// every timeline). Then `go nodes N` and its end record:
//   Turn        checked through the state machine (above): each move must be one of
//               t5d::generate_moves' moves for the state as it stands, and is applied; then the
//               submission must be neither ObligationsUnmet nor Unsafe, and is made. An illegal
//               turn is a FAULT. The game goes on from the state reached.
//   Mated, Stalemated
//               the game ends "mate" or "stalemate", and the position is put to t5d::detect_mate
//               (the hypercuboid detector) under cross_check_nodes nodes: agreeing (checkmate for
//               mated, stalemate for stalemated), undecided (counted), or contradicting (a turn
//               found, or the other verdict): a FAULT. It is then put to a second detector (THE
//               SECOND CHECK, below), whose contradiction is a fault text.
//   NoTurn      the game ends "undecided", a third kind. Its cause must be the root's detector
//               stopped by its budget on the last root search's last call, read from the end
//               record (EndRecord::root_detector): not stopped, the last root search asked its
//               detector, and either its last call was stopped by nodes or positions after
//               retries + 1 calls, or by the memory ceiling. Any other cause is a FAULT. Unless
//               `recheck` is off the position is then rechecked ONCE (THE RECHECK, below), and
//               the answer recorded. That answer is outside the checksum.
//   MidTurn, Failed
//               FAULTS.
//
// A FAULT AND A FAULT TEXT. A game that ends in a FAULT ends "fault" (EndKind::Fault), in its
// record, and holds the reason as its fault text (GameSummary::fault). A check that is outside the
// record finds a fault without ending the game: it leaves the end and the record as they are, so
// it moves no checksum, and puts its reason in the same fault text. Such are THE SEARCH'S OWN
// COUNTERS, THE SECOND CHECK and a recheck's illegal turn. A game that holds a fault text counts as
// a fault in NM16's line, and only there, whatever its end: the tables count ends. With several
// faults in one game the text holds each, in the order found (past four, the first three, how
// many more, and the last, which is the one that ended the game if one did).
//
// THE SEARCH'S OWN COUNTERS. After each search, one at a start that is then refused included, the
// end record's counters (EndRecord::counters) are read. A generator that threw (generators_failed),
// a detector's or finder's turn that failed the search's replay (witnesses_rejected), a hint an
// exhausted generator never yielded (hints_unmatched) or a step of the turn finder after its first that
// threw (finder_failed) is a fault text naming the turn and the counters. The search goes on past each of
// them, so nothing else shows them. (layouts_unfit is not one: it is the search's documented way
// past 4,095 playable boards, which the cap of boards excludes.) THE STOPS BY THE MEMORY CEILING are
// counted for each game: the generators' (the turn finder's own among them) and the detector's calls' in
// the search, and those of the tool's own two checks of a verdict. The ceiling is an estimate in bytes that may differ between
// machines, so a game that counts one may differ too; a run prints the totals, and 0 is what is
// expected of every one.
//
// WHAT AN UNDECIDED ROOT AND A FORCED TURN SAY. For an undecided end the line of data holds what
// stopped the last detector call of the last root search (nodes, positions or memory), how many
// calls that root search made, and what stopped its generator (nodes, positions or memory, or that
// it threw or did not fit), which is known when the search entered no node but the root: its
// counters are then the root's alone. An engine's turn is FORCED when its search asked its root's
// detector, or searched the turn finder's turn, at a root whose generator had yielded nothing: the
// one turn found was the only one such a root search had, so the engine chose among none. (A root
// that had a turn from the table to replay asks nobody when its generator yields nothing, and the
// end record does not say so: such a turn is not counted.) A root
// THE FINDER ANSWERED (settings below) is counted apart, and not among the calls at which the
// detector answered.
//
// THE SECOND CHECK. The cross-check above is the hypercuboid detector, whose elimination of boxes
// the turn generator shares (t5d/turngen.hpp): a turn wrongly dropped there would be missed by both.
// So each verdict, at a start as in a game, is also put to t5d::Detector::Naive, the rules engine's
// other algorithm, under second_check_nodes nodes and kSecondCheckStored positions held. It agrees
// (counted), is undecided (counted apart: it is exponential in the boards, so wide positions mostly
// are), or contradicts, which is a fault text and does not change the end. What it checks is that
// no legal turn exists. THE SPLIT BETWEEN MATE AND STALEMATE RESTS ON t5d::in_check ALONE: the
// search and both detectors read it there, and nothing here checks it apart.
// The positions held are kept to 5,000 so that they, and never the memory ceiling, stop it: a
// held position costs at most about 320 kB by the rules engine's estimate at a turn start below
// 400 boards (399 playable boards), and 2 GiB of those are more than 6,700. So the two counts are
// the same on every machine. On the 153 verdicts of every third game of the default seed to 60
// boards it agreed at 99 in 1.5 s, against 106 at 20,000 held (6 s) and 120 with none (92 s, the
// ceiling stopping 9); it contradicted none.
//
// THE RECHECK of a position no turn was found at (recheck_position, a function of the position
// and a budget alone): the turn finder first (turn_finder.hpp: each single move as a whole turn,
// then its clause search, then a generator that moves on as few optional boards as it can, under
// kRecheckFinderNodes nodes and the position's moves, and kRecheckFinderStored positions held, then
// new timelines one after another), then, when it answered
// nothing, the hypercuboid detector under recheck_nodes nodes. Its text begins "a turn exists",
// "none, proven, in check" or "none, proven, not in check", "stopped too, by" what stopped the
// detector, or "failed: " and the reason when anything threw (which loses nothing of the game); it
// says which of the two answered, and by which step, what it spent and the turn found. A turn found is replayed
// through the state machine on a copy; one that fails is said so in the text and is a fault text.
//
// THE RECORD OF A GAME is one line: "game G nodes N | source S | opening <the opening's turns,
// each closed by submit> | turns <the engine's turns, each closed by submit> | end <kind>", the
// kind "cap turns", "cap boards", "mate", "stalemate", "undecided" or "fault". Turns are written
// by notation.hpp's write_turn. No seconds and no recheck answer. THE CHECKSUM is FNV-1a 64
// (offset 0xCBF29CE484222325, prime 0x100000001B3) over each game's record and a newline, in game
// order; THE SLICE'S CHECKSUM the same over the games with g mod 25 == 0 (40 games: each set-up
// twice, eight t0database starts; the delegate's condition 12). DISTINCT GAMES are counted by
// the record from "source" on.
//
// EXIT STATUS of a run: 0 only when every game played ended in a verdict or at the cap and no game
// had a fault; an undecided end or a fault is 1, and no setting changes that (condition 11).
//
// THE TABLES (the delegate's condition 17), by set-up and by source: games; ends by kind, the cap
// by arm; T, B and timelines at the end (median and most); completed depth of a search (median);
// searches whose root asked its detector, asked it again, and the call at which it answered (the
// most calls one root search of the search made before its detector answered: exact where one root
// search of the search asked, as in every search the first run saw, since a root that ends with no
// turn ends the deepening and a root whose witness was searched replays it as the next iteration's
// hint), or that its retries ran out (the search ended NoTurn, its last root search stopped); starts refused by reason; distinct games; and the share of the engine's turns that
// create a timeline, by the active timelines at the turn's start in spec 8's stacks (1, 2, 3 to 4,
// 5 to 8, 9 or more). A MEDIAN is the lower median: the element at (n - 1) / 2 of the sorted
// values. A share is printed as "created/turns" and a whole percent rounded down. TABLE 5 is what
// the lines of data say since they hold it (the games counted under "said"): the engine's turns that
// were forced, the roots the turn finder answered, the undecided ends by what stopped the root's
// detector, the second check's agreed and undecided verdicts, and the stops by the memory ceiling;
// "-" where no game of the row says.
//
// THE NET'S HASH is FNV-1a 64 over bytes: for a net file (--evalfile), the file's bytes; for the
// bootstrap net, the bytes of the net file `fractal-net bootstrap` writes for it (write_net_file
// with the gen-1 kind mask and bootstrap_provenance(): net_file.hpp), so that the bootstrap written
// to a file and named by --evalfile has the same hash.
//
// A RUN'S OUTPUT (the program, run_program): the header for people; then THE SETTINGS, one line
// `setting KEY VALUE` each, in this order: commit, net (the hash alone), seed, cap_turns,
// cap_boards, nodes, jitter, openings, retries (the engine's), generator_budget, detector_budget,
// threads, hash (MiB), cross_check_nodes, recheck (its budget, or "off"), second_check (its two
// budgets, or "off"), search (every option of the search that shapes play, `name=value` each,
// spaces between: search_options_text), records ("none", or the record games' count and FNV-1a 64
// of their numbers, each written in decimal and closed by a newline, in their order); then
// THE RANGE LINE, `range A B all`, `range 0 999 slice` or `range list 6..7,22..23,40` (THE GAMES A RUN
// NAMES, below); for each game its line for people and its line of data;
// the tables; the checksums; the second check's and the memory ceiling's totals; NM16's lines; and
// last, THE CLOSING LINE `complete N games`, printed only when every game of the range was played
// and the run had no error. The output is flushed after the settings, after each game's two lines
// and at the end, and a write that failed is an error of the run. EXIT STATUS of a run: 0, 1
// (above) or 2 for an error of the run (a setting refused, a file that cannot be read, output that
// cannot be written, a set-up start refused, more than kMostRefusals starts of one game refused, or
// anything that threw while a game was played, the game named; of several, on several threads, each
// is said). NM16's line says how many of the
// 1,000 games the run played; a line `undecided: game G ...` follows for each undecided end, with
// what stopped its root, its recheck's answer, and "the same game as G" when its text from "source"
// on is an earlier game's.
//
// THE GAMES A RUN NAMES (--games): ranges A..B, B included, and single games, commas between, in
// ascending order with no game twice (`6..7,22..23,40`). What is written back is a function of the
// games alone (GameRange): each stretch of consecutive games one range, a stretch of one game its
// number; one stretch gives the line `range A B all`, several give `range list` and the text. So a run
// may leave out the game that would not end, and its output combines with the others'.
//
// JOBS (--jobs J, 1 unless given). J threads play, each with a Player (an engine, its table and its
// caches) of its own over the same Sources, and each takes the next game when it ends one. A game is
// a function of the settings and its number, so the output is the same bytes for every J but for the
// seconds: it is written in game order, a game that ends ahead of an earlier one waiting for it, and
// J is in no setting line. The output, the journal, the progress and the tests' seams are used under
// one lock. Games are given out in their order; but with J > 1 and a journal, those whose set-up
// starts with more pieces first (a t0database start counted with the record games' own set-up), in game
// order among equals, so that the last games given out are short ones: in a whole run they are the 350
// of the seven set-ups that start with 16 pieces or fewer, and none of those reached 400 boards on 25
// December 2026, where 262 of the others did. (Without a journal, the games that wait for an earlier one
// are lost with a process that is stopped, so as few are made to wait as may be.) What throws while a
// game is played ends the run (exit 2, the game named): no thread takes another game, and each game then
// being played is played to its end, and journalled. That holds when what threw was the journal itself:
// a line that could not be written whole is taken back out of it, and the games still being played are
// tried in it as they end (where it cannot be taken back, nothing more is written: the file ends in a cut
// line, which the next run drops).
//
// THE JOURNAL (--journal FILE) is a run's games as they end, so that a run stopped by anything goes on
// from there. It is the run's setting lines, then each game's line of data in the order the games
// ended, each written out as its game ends and before the output has it; nothing else. If FILE is
// there the run goes on: the journal's settings must be this run's, key for key, and each of its games
// one of this run's, once, its line written exactly as a run writes it, held as a line of a run's
// output is ("Combined runs") and its record replayed. A last line that no newline ends was cut by the
// stop: it is dropped, and its game played again. (A journal cut in its settings holds no game and is
// begun again; a file whose cut line is not the start of the setting that would come next is no
// journal, and is left alone.) Anything else is an error, and nothing is written. The run then plays
// only the games the journal lacks. Its output is the whole run's, the same bytes as a run that was
// never stopped but for the seconds, so --combine reads it as any other; how many games came from the
// journal is said on the error stream alone. "Written out" is to the operating system: what stops the
// process loses the games being played, and what stops the machine may lose more. One process at a
// time may use a journal: nothing locks it, and a game two processes wrote is refused as a game twice.
// The settings name the search's options and not its code: only --commit says which build played, so give
// it, or a tool built anew goes on with the old build's journal.
//
// PROGRESS (--progress): lines for people on the error stream alone, each flushed: `progress: game G`
// and that it starts (its source, N, T, boards and timelines), that a start was refused, each turn of
// the engine's (T, boards, timelines), that a cross-check, a second check or a recheck begins, and its
// end; each with the seconds since the game's start was drawn. The output is the same with and without.
//
// RECHECKS FROM FILES (--recheck FILE ...). Each file is a run's whole output, or a journal (its first
// line is a setting), read as above. Each undecided game (of those --games names, when it is given; a
// game it names that is in no file is passed over) has
// its last position rebuilt from its record and its line held to the replay ("Each record is
// replayed"), all before the first is rechecked; a t0database start needs --records. Then each is
// rechecked (THE RECHECK, above) under --recheck-nodes, by --jobs threads, and gives one line, in the
// files' order: the game, its file, T, boards and timelines there, the answer, the seconds, what had
// stopped the root, and what the file itself says of a recheck. A game that is another's turn for turn
// has the same last position, so it is given that one's answer. The last line counts the answers. EXIT
// STATUS: 0 when each had an answer (a turn, or none proven; no game to recheck included), 1 when the
// recheck of one was stopped too or failed, 2 for an error. The flags that shape a run are refused with
// it: its files say what was played. A game's line waits for those of the games before it; with
// --progress each answer is on the error stream as soon as it is there.
//
// THE SEARCH'S SETTINGS a run may change: the turn finder (Settings::turn_finder: off, after the
// detector's first call has stopped, or before it) and a quiescence node's generator budget
// (Settings::quiescence_generator_nodes; 0: the generator's). The defaults, after
// the detector and 0, are the search as `fractal` plays it.
//
// WHAT WAS ADDED LATER, AND OLDER FILES. The settings second_check and search, and the fields
// forced, finder, root_stop, second_check and memory_stops of a line of data, are optional when
// read: a file written before them reads as it always did, and they are printed as not said.
//
// COMBINED RUNS (`--combine FILE ...`). It plays nothing: the flags that say what to play or how are
// refused with it, and a run's settings are not read. Each file must be one run's whole output: its settings
// (each key once), one range line, the lines of data of exactly the games its range names, its
// checksum lines equal to those its own lines of data give, and its closing line last, with that
// count. Each line of data's record must agree with the fields it repeats: it starts
// `game <game> nodes <nodes> | ` and ends `| end <end>`, its only end marker, the line's own game,
// nodes and end (else the game and both values are named). Each game's nodes must be a budget
// the file's own settings give that game (game_budgets: the setting nodes for games 0 to 15, the
// jitter its seed draws for the others; else the game and both numbers are named), and a game of
// 0 to 15 counts no start refused (a set-up start refused is an error of the run). The setting
// "records" is "none" or a load's form, `N record games, FNV-1a 64 H of their numbers`, as a run
// prints it; a file whose range holds a game of 800 or more must have the load's form. Each
// line's kind and set-up are those its game's number gives. The
// files' settings must be equal, key for key, except
// that "records" is compared only between files that loaded records, and a setting that is
// optional when read only between the files that hold it (one line names each such setting that
// some file lacks); the common settings are printed, then the tables (table 3's columns sized by
// the common retries), the checksums, the checks' totals and NM16's lines.
// EACH RECORD IS REPLAYED (replay_record): its start rebuilt from the set-up and the written
// opening, or from the record game and the turn it names (given --records, whose games must be
// those the files' setting names; without it those games are counted as not replayed), and every
// turn of its text played through the state machine as the engine's turns were. The file is
// refused when a turn is illegal, when the record is not written as a run writes that game, or when
// its line's fields contradict what the replay shows (hold_replay): the opening turns, T at the
// start and at the end, the engine's turns, boards, timelines, table 4's two rows; an end at a cap
// that is not there, or that some earlier turn start had reached, or another end past a cap; a mate
// not in check, or a stalemate in check. A replay does not show that the engine would play the
// turns, that a verdict is right, or the fields it has no part in (the opening turns wanted, the
// depths, the roots, the refusals, the seconds, the checks' answers): those stay the file's own account.
// It is an error (exit status 2) when a file cannot be read or is not such an output, when two
// files' settings differ (the key and both values named), when a game appears twice, or when the
// output cannot be written.
// Otherwise the exit status is 0 only when the games are THE WHOLE RUN (every game 0 to 999 once)
// and every one ended in a verdict or at the cap with no fault; a set of games that is not the
// whole run exits 1 and says so, whatever its games.

#ifndef FRACTAL_TOOLS_SELFPLAY_HPP
#define FRACTAL_TOOLS_SELFPLAY_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fractal/engine.hpp"
#include "fractal/notation.hpp"
#include "fractal/search.hpp"
#include "fractal/turn_finder.hpp"
#include "t5d/move.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"

namespace fractal::selfplay {

// ==== A. The generator of draws (header comment) ======================================

inline constexpr std::uint64_t kGolden = 0x9E3779B97F4A7C15ull;
inline constexpr std::uint64_t kMixA = 0xBF58476D1CE4E5B9ull;
inline constexpr std::uint64_t kMixB = 0x94D049BB133111EBull;
inline constexpr std::uint64_t kGameSeedFactor = 0xD1B54A32D192ED03ull;

/// splitmix64 (header comment).
class Draws {
 public:
  explicit Draws(std::uint64_t state) noexcept : state_(state) {}
  std::uint64_t next() noexcept;
  /// A draw in 0 .. n - 1: next() % n. Throws std::invalid_argument for n = 0.
  std::uint64_t below(std::uint64_t n);
  std::uint64_t state() const noexcept { return state_; }

 private:
  std::uint64_t state_;
};

/// The state game g's stream starts at (header comment).
std::uint64_t game_seed(std::uint64_t run_seed, std::uint64_t game) noexcept;

// ==== B. The games ===================================================================

inline constexpr std::uint64_t kGames = 1000;
inline constexpr std::uint64_t kPlainGames = 16;
inline constexpr std::uint64_t kSetUpGames = 800;
inline constexpr std::uint64_t kSliceEvery = 25;
inline constexpr std::uint64_t kJitterBase = 85;
inline constexpr std::uint64_t kJitterDraws = 31;  // r in 0 .. 30
inline constexpr std::uint64_t kOpeningLeast = 1;
inline constexpr std::uint64_t kOpeningMost = 8;
inline constexpr std::size_t kOpeningPool = 32;
inline constexpr int kMostRefusals = 64;
inline constexpr int kSetUps = 16;

/// The most positions the second check may hold at once (header comment, "The second check").
inline constexpr std::size_t kSecondCheckStored = 5000;
/// What a recheck's turn finder may spend (header comment, "The recheck"): its generator's nodes,
/// on top of the position's moves, and the positions it may hold.
inline constexpr std::uint64_t kRecheckFinderNodes = 100000;
inline constexpr std::size_t kRecheckFinderStored = 100000;

enum class SourceKind : std::uint8_t { Plain = 0, Opening, Record };
const char* source_kind_name(SourceKind k) noexcept;
SourceKind source_kind(std::uint64_t game) noexcept;
/// g mod 25 == 0.
bool in_slice(std::uint64_t game) noexcept;
/// N for a draw r: nodes x (85 + r) / 100.
std::uint64_t jittered_nodes(std::uint64_t nodes, std::uint64_t r) noexcept;
/// The node budgets a run of seed `run_seed` and setting `nodes` can have given game g, whose
/// line counts `refused` starts refused, ascending: `nodes` itself for games 0 to 15; for the
/// others the jitter drawn at the start played, found by following the game's stream through the
/// refused starts in draw_start's order. One value when no start was refused, or for a record
/// start; for an opening start refused, each count of opening turns its k allows is followed (a
/// refused start's line does not say how many it played), so a few. Throws std::invalid_argument
/// above kMostRefusals refusals.
std::vector<std::uint64_t> game_budgets(std::uint64_t run_seed, std::uint64_t nodes, std::uint64_t game, std::uint64_t refused);

/// The settings of a run (header comment; the delegate's condition 8). Printed in the header.
struct Settings {
  std::uint64_t seed = 20261205;
  int cap_turns = 200;
  int cap_boards = 400;
  std::uint64_t nodes = 300;
  int retries = 4;
  std::int64_t hash_mib = 64;
  std::string eval_file;  // empty: the bootstrap net
  std::uint64_t cross_check_nodes = 1000000;
  std::uint64_t recheck_nodes = 102400000;
  bool recheck = true;
  std::uint64_t second_check_nodes = 1000000;  // 0: no second check
  /// The search's settings a run may change (header comment, "The search's settings").
  TurnFinderUse turn_finder = SearchOptions{}.turn_finder;
  std::uint64_t quiescence_generator_nodes = 0;
};

/// One t0database record game (header comment, "The record games"): its number, its start and
/// its turns' moves as the replay resolved them.
struct RecordGame {
  int number = 0;
  std::string name;  // t0db-NNNN
  t5d::GameState start;
  std::vector<std::vector<t5d::Move>> turns;
};

/// Where the starts come from.
struct Sources {
  /// The sixteen set-ups' starts, in the bench's order.
  std::vector<std::string> setup_names;
  std::vector<GamePosition> setups;
  /// The record games, in the order of their numbers.
  std::vector<RecordGame> records;
  /// The held-out games' numbers and the start games' numbers, as the split lists them.
  std::set<int> held_out;
  std::set<int> start_set;
  /// What loading found: start games listed, usable, on another set-up, absent or not replaying.
  std::size_t listed_start = 0;
  std::size_t listed_usable = 0;
  std::size_t other_setup = 0;
  std::size_t absent = 0;
  std::size_t not_replayed = 0;
};

/// The set-ups' starts (the bench's first sixteen positions). Throws if one cannot be read.
Sources setup_sources();
/// Reads the record games into `sources` (header comment). Throws std::runtime_error when a
/// file cannot be read or holds a line it does not understand.
void load_records(Sources& sources, const std::string& records_dir, const std::string& split_tsv,
                  const std::string& variants_tsv);

// ==== C. A game ======================================================================

enum class EndKind : std::uint8_t { CapTurns = 0, CapBoards, Mate, Stalemate, Undecided, Fault };
const char* end_name(EndKind k) noexcept;
/// A verdict or the cap.
bool end_meets_nm16(EndKind k) noexcept;

/// Refusals by reason (header comment, "A start refused").
enum Refusal : std::size_t { kRefusedAtCap = 0, kRefusedMated, kRefusedStalemated, kRefusalReasons };
const char* refusal_name(std::size_t r) noexcept;

/// The active-timeline stacks of spec 8: 1, 2, 3 to 4, 5 to 8, 9 or more.
inline constexpr std::size_t kStacks = 5;
std::size_t stack_of(int active_timelines) noexcept;
const char* stack_name(std::size_t s) noexcept;

/// What stopped a root's generator, as far as its search's counters say (header comment, "What an
/// undecided root and a forced turn say").
enum class GeneratorStop : std::uint8_t { Unknown = 0, Nodes, Positions, Memory, Failed, Unfit };
const char* generator_stop_name(GeneratorStop s) noexcept;
/// The root's generator's stop read from its search's counters: Unknown unless the search entered
/// the root alone.
GeneratorStop root_generator_stop(const SearchCounters& c) noexcept;

/// What stopped the root of an undecided end: its last detector call, how many calls the last root
/// search made, and its generator.
struct RootStop {
  BudgetStop detector = BudgetStop::None;
  std::uint64_t calls = 0;
  GeneratorStop generator = GeneratorStop::Unknown;

  friend bool operator==(const RootStop&, const RootStop&) noexcept = default;
};

/// The second check's answers over a game's verdicts, one at a refused start included.
struct SecondCheck {
  std::uint64_t agreed = 0;
  std::uint64_t undecided = 0;

  friend bool operator==(const SecondCheck&, const SecondCheck&) noexcept = default;
};

/// What the memory ceiling stopped in a game (header comment, "The search's own counters"): the
/// search's generators and detector calls, and the tool's own checks of a verdict.
struct MemoryStops {
  std::uint64_t generators = 0;
  std::uint64_t detectors = 0;
  std::uint64_t checks = 0;

  friend bool operator==(const MemoryStops&, const MemoryStops&) noexcept = default;
};

/// What one game was, as its line of data holds it: everything the tables and the checksums read.
struct GameSummary {
  std::uint64_t game = 0;
  SourceKind kind = SourceKind::Plain;
  int setup = -1;  // the set-up's index, or -1 for a t0database start
  std::uint64_t nodes = 0;
  std::uint64_t opening_wanted = 0;
  std::uint64_t opening_played = 0;
  bool opening_short = false;  // a generator yielded none
  std::uint64_t engine_turns = 0;
  int start_turns = 0;  // T at the start
  int turns = 0;        // T at the end
  int boards = 0;       // B at the end
  int timelines = 0;    // every timeline at the end
  EndKind end = EndKind::Fault;
  std::vector<int> depths;  // each search's completed depth
  std::uint64_t searches = 0;
  std::uint64_t roots_asked = 0;  // searches whose root asked its detector
  std::uint64_t roots_again = 0;  // of them, those whose root asked more than once
  /// For each search whose root asked: the calls after which its detector answered (the most
  /// one root search of the search made), 0 when its retries ran out (header comment).
  std::vector<std::uint64_t> answered_at;
  std::array<std::uint64_t, kRefusalReasons> refused{};
  std::array<std::uint64_t, kStacks> stack_turns{};
  std::array<std::uint64_t, kStacks> stack_created{};
  std::uint64_t cross_check_undecided = 0;
  std::uint64_t unchecked_submissions = 0;
  std::string recheck;  // the recheck's answer (undecided ends), or empty
  std::string fault;    // the fault text (header comment, "A fault and a fault text"), or empty
  /// What a line of data written before them does not hold (header comment, "What was added
  /// later"): the engine's turns that were forced; the searches whose root the turn finder answered;
  /// what stopped an undecided root (undecided ends only); the second check (none when it is off);
  /// the stops by the memory ceiling.
  std::optional<std::uint64_t> forced;
  std::optional<std::uint64_t> finder;
  std::optional<RootStop> root_stop;
  std::optional<SecondCheck> second_check;
  std::optional<MemoryStops> memory_stops;
  std::int64_t milliseconds = 0;
  std::string record;   // the record (header comment)
};

/// Test seams; the defaults are the tool's own. A run calls each under one lock, whatever the thread
/// (header comment, "Jobs"); a Player used alone calls them as they are.
struct Seams {
  /// Passed to the engine (its clock and its search options, for the tests).
  EngineSeams engine;
  /// Called with each turn the engine returned, before it is checked; it may change it.
  std::function<void(std::uint64_t game, std::vector<t5d::Move>& turn)> engine_turn;
  /// Called with whether an engine turn's submission was Unchecked, after the turn passed the
  /// state machine's check and before it is counted; it may change it. (The engine's check
  /// ruling never answers Unknown, so no real turn is Unchecked: only this seam reaches the count.)
  std::function<void(std::uint64_t game, bool& unchecked)> submission;
  /// Called with the cross-check's answer at a verdict; it may change it.
  std::function<void(std::uint64_t game, t5d::MateResult& answer)> cross_check;
  /// Called with the second check's answer at a verdict; it may change it.
  std::function<void(std::uint64_t game, t5d::MateResult& answer)> second_check;
  /// Called with the answers of a recheck's two steps (RecheckSeams); each may change its own.
  std::function<void(std::uint64_t game, FoundTurn& answer)> recheck_finder;
  std::function<void(std::uint64_t game, t5d::MateResult& answer)> recheck_detector;
  /// Called with a run's journal before a game's line is added to it; it may change its state.
  std::function<void(std::uint64_t game, std::ostream& journal)> journal;
  /// Called with each end record before the tool reads it; it may change it.
  std::function<void(std::uint64_t game, fractal::EndRecord& end)> end_record;
  /// The tool's clock in milliseconds, for the seconds printed; empty: steady_clock.
  std::function<std::int64_t()> clock_ms;
};

/// Whether `turn` is legal from the turn start `state` by the state machine (header comment, "A
/// turn"): nothing, and `state` is the state after it; or why not (and `state` is unspecified).
/// `unchecked` is set when the submission was Unchecked (royal safety not tested).
std::optional<std::string> play_checked(t5d::GameState& state, const std::vector<t5d::Move>& turn, bool& unchecked);

/// What a recheck found (header comment, "The recheck").
enum class RecheckAnswer : std::uint8_t { TurnExists = 0, None, Stopped, Failed };
struct Recheck {
  RecheckAnswer answer = RecheckAnswer::Failed;
  /// What GameSummary::recheck holds.
  std::string text;
  /// Why the turn found is illegal, when it is (the answer is then Failed), or empty.
  std::string fault;
};
/// The tests' seams of a recheck: called with each step's answer; each may change it, or throw.
struct RecheckSeams {
  std::function<void(FoundTurn& answer)> finder;
  std::function<void(t5d::MateResult& answer)> detector;
};
/// Rechecks the turn start `position`, its detector under `detector_nodes` nodes (header comment,
/// "The recheck"). A function of its arguments: it needs no game, engine or net. Whatever throws
/// inside it is in the text.
Recheck recheck_position(const t5d::GameState& position, std::uint64_t detector_nodes, const RecheckSeams& seams = {});

/// The first `most` turns a generator yields for `state` under the search's option scorer, with BRANCHES LAST and
/// NEUTRAL BOARDS off whatever `options` says, and generator budget (header comment, "The games").
std::vector<std::vector<t5d::Move>> first_turns(const t5d::GameState& state, const Net& net, const SearchOptions& options,
                                                std::size_t most);

/// A start as drawn from a game's stream (header comment, "The games"), before the engine is
/// asked. `fault` is set when an opening turn failed the state machine's check; `state` is then
/// the state before that turn.
struct StartDraw {
  explicit StartDraw(t5d::GameState start) : state(std::move(start)) {}

  SourceKind kind = SourceKind::Plain;
  int setup = -1;               // the set-up's index, or -1
  std::size_t record = 0;       // the record game's index in Sources::records (kind Record)
  int record_number = 0;        // its game number
  std::uint64_t nodes = 0;      // N
  std::uint64_t opening_wanted = 0;
  std::vector<std::vector<t5d::Move>> opening;
  bool opening_short = false;   // a generator yielded none
  int start_turns = 0;          // T at the start
  t5d::GameState state;
  std::string source;
  std::string fault;
};

/// Draws game g's next start from `draws` (header comment): the set-up or the record game and its
/// turn start, N, and the opening. Throws std::runtime_error for a t0database start with no
/// record games, or a record turn that does not replay.
StartDraw draw_start(std::uint64_t game, Draws& draws, const Sources& sources, const Settings& settings, const Net& net,
                     const SearchOptions& options);

/// Every board of the multiverse, and the timelines and the active ones.
int count_boards(const t5d::GameState& state) noexcept;
int count_timelines(const t5d::GameState& state) noexcept;
int count_active(const t5d::GameState& state) noexcept;

/// FNV-1a 64 of `bytes` (kFnvOffset, kFnvPrime).
std::uint64_t fnv1a(std::string_view bytes) noexcept;
/// The bootstrap net's hash (header comment, "The net's hash"): FNV-1a 64 of the gen-1 net file
/// of `net` with the bootstrap's provenance. Throws as write_net_file does.
std::uint64_t bootstrap_net_hash(const Net& net);

/// Called with each line of progress (header comment, "Progress"), without `progress: ` and without a
/// newline.
using Progress = std::function<void(const std::string& line)>;

/// One engine and the games it plays, for one thread at a time (header comment, "Jobs"). Construct
/// once, then play games.
class Player {
 public:
  /// Builds the engine with the settings (Threads 1, Hash, EvalFile, the retries). Throws
  /// std::runtime_error when the engine refuses one. `progress` empty: no progress is said, and no
  /// clock is read for it.
  Player(const Settings& settings, const Sources& sources, Seams seams = {}, Progress progress = {});
  ~Player();
  Player(const Player&) = delete;
  Player& operator=(const Player&) = delete;

  /// Plays game g (0 .. kGames - 1). Throws std::runtime_error for an error of the run (a
  /// refusal for g < 16, too many refusals, a t0database start with no record games loaded, or
  /// anything that threw on the way), its text naming the game.
  GameSummary play(std::uint64_t game);

  const Engine& engine() const noexcept { return *engine_; }
  /// The net's hash (header comment, "The net's hash"), worked out at the first call and kept.
  std::uint64_t net_hash() const;
  /// The net's identity for people: what it is and its hash.
  std::string net_identity() const;

 private:
  GameSummary play_game(std::uint64_t game);
  fractal::EndRecord ask(const t5d::GameState& state, std::uint64_t nodes, std::uint64_t game);
  /// The cross-check of a verdict at `state` (header comment, "Mated, Stalemated"): nothing when
  /// the detector agrees or is undecided (counted in `g`), else the contradiction.
  std::optional<std::string> cross_check(const t5d::GameState& state, bool mated, std::uint64_t game, GameSummary& g);
  /// The same by the naive detector (header comment, "The second check"), its answers counted in
  /// `g`; nothing when it is off.
  std::optional<std::string> second_check(const t5d::GameState& state, bool mated, std::uint64_t game, GameSummary& g);
  std::int64_t now_ms() const;

  Settings settings_;
  const Sources& sources_;
  Seams seams_;
  Progress progress_;
  std::unique_ptr<Engine> engine_;
  mutable std::optional<std::uint64_t> net_hash_;
};

// ==== D. Records, checksums, lines and tables =========================================

inline constexpr std::uint64_t kFnvOffset = 0xCBF29CE484222325ull;
inline constexpr std::uint64_t kFnvPrime = 0x100000001B3ull;

/// FNV-1a 64 of each selected game's record and a newline, in the order given (header comment).
std::uint64_t checksum(const std::vector<GameSummary>& games, bool slice_only);

/// The record of a game (header comment, "The record of a game").
std::string record_text(std::uint64_t game, std::uint64_t nodes, const std::string& source,
                        const std::vector<std::vector<t5d::Move>>& opening, const std::vector<std::vector<t5d::Move>>& turns, EndKind end);

/// The record from "source" on: what distinct games are counted by.
std::string_view game_text(const std::string& record) noexcept;

/// The game's line of data ("data ..."), which parse_data reads back exactly.
std::string data_line(const GameSummary& g);
/// Reads a line of data; nothing if the line is not one. Throws std::runtime_error for a line
/// that starts as one and cannot be read, and for one whose record disagrees with the fields it
/// repeats (its game, nodes and end; header comment, "Combined runs"), naming the game and both
/// values.
std::optional<GameSummary> parse_data(std::string_view line);

/// A game played again from its record's text (header comment, "Each record is replayed").
struct Replay {
  explicit Replay(t5d::GameState start) : last(std::move(start)) {}

  /// The position the record ends at: the last turn start.
  t5d::GameState last;
  std::vector<std::vector<t5d::Move>> opening;
  std::vector<std::vector<t5d::Move>> turns;  // the engine's
  int start_turns = 0;                        // T at the start
  /// B at the start and after each of the engine's turns: at each turn start the caps were tested at.
  std::vector<int> boards;
  int timelines = 0;  // every timeline at the end
  std::array<std::uint64_t, kStacks> stack_turns{};
  std::array<std::uint64_t, kStacks> stack_created{};
};

/// Whether the start of g's record can be rebuilt from `sources`: a t0database start needs the
/// record games loaded.
bool can_replay(const GameSummary& g, const Sources& sources) noexcept;

/// Plays g's record from its start through the state machine. Reads g's game, nodes, end and
/// record alone. Throws std::runtime_error, saying why, when the text cannot be read, names another
/// start than the game's, holds an illegal turn, or is not written as a run writes that game.
Replay replay_record(const GameSummary& g, const Sources& sources);

/// Holds g's fields and its end to what its replay shows, under the run's caps (header comment,
/// "Each record is replayed"): nothing, or the first contradiction.
std::optional<std::string> hold_replay(const GameSummary& g, const Replay& r, int cap_turns, int cap_boards);

/// Milliseconds as seconds: "12.345".
std::string seconds_text(std::int64_t ms);

/// The game's line for people ("game ...").
std::string game_line(const GameSummary& g, const std::vector<std::string>& setup_names);

/// The tables of condition 17 (header comment), every line ending in a newline.
std::string tables(const std::vector<GameSummary>& games, const std::vector<std::string>& setup_names, int retries);

/// The checksum lines: the games' checksum, and the slice's when every game of the slice is among
/// them (`games` in game order, each game once).
std::string checksum_lines(const std::vector<GameSummary>& games);

/// The totals of the second check and of the stops by the memory ceiling, a line each.
std::string check_lines(const std::vector<GameSummary>& games);

/// The exit status of a run (header comment): 0 or 1.
int exit_status(const std::vector<GameSummary>& games) noexcept;

/// The games in `games` with game numbers sorted; throws std::runtime_error when one appears
/// twice.
std::vector<GameSummary> in_game_order(std::vector<GameSummary> games);

// ==== E. A run's output, combined runs, and the program ================================

/// One `setting KEY VALUE` line (header comment, "A run's output").
struct Setting {
  std::string key;
  std::string value;
  friend bool operator==(const Setting&, const Setting&) = default;
};

/// The keys of the settings, in the order a run prints them; and whether a file may lack one, being
/// written before it was (header comment, "What was added later, and older files").
const std::vector<std::string>& setting_keys();
bool setting_optional(std::string_view key) noexcept;

/// The options of a search that shape play, `name=value` each, a space between: every member of
/// SearchOptions but those that change no value and no turn (the evaluator's cache, path and
/// counting) and those the engine sets for each search or for its threads (the node limit, the
/// table's generation).
std::string search_options_text(const SearchOptions& options);

/// The settings of a run by `player` (header comment, "A run's output"): `records_loaded` when the
/// run loaded the record games of `sources`.
std::vector<Setting> run_settings(const Player& player, const Settings& settings, const std::string& commit, const Sources& sources,
                                  bool records_loaded);

/// The text of a `setting` line, and of the range and closing lines.
std::string setting_line(const Setting& s);
std::string range_line(std::uint64_t first, std::uint64_t last, bool slice);
std::string closing_line(std::size_t games);

/// The games a range names, in order: first .. last, and with `slice` those with g mod 25 == 0.
std::vector<std::uint64_t> range_games(std::uint64_t first, std::uint64_t last, bool slice);

/// The games a run plays (header comment, "The games a run names").
struct GameRange {
  std::vector<std::uint64_t> games;  // in order, each once
  std::string words;                 // for people: "0..999", "every 25th of 0..999", "6..7,22..23,40"
  std::string line;                  // its range line
};
/// first .. last, or the slice's games of them.
GameRange game_range(std::uint64_t first, std::uint64_t last, bool slice);
/// The games `text` names, as --games takes them ("6..7,22..23,40"). Throws std::invalid_argument, its
/// text for people, when it is none.
GameRange game_list(std::string_view text);

/// One run's output, read (header comment, "Combined runs"): its settings in setting_keys' order,
/// the optional ones it lacks left out.
struct RunOutput {
  std::string name;
  std::vector<Setting> settings;
  GameRange range;
  std::vector<GameSummary> games;
};

/// Reads one run's output named `name`. Throws std::runtime_error, naming it, when the text is
/// not one whole run's output (header comment, "Combined runs").
RunOutput read_run_output(const std::string& name, std::string_view text);

/// What combined runs give: the common settings (an optional one that any run holds is among
/// them), the optional settings that some run lacks with how many runs hold each, the games in game
/// order, and the retries.
struct Combined {
  std::vector<Setting> settings;
  std::vector<std::pair<std::string, std::size_t>> partly_held;
  std::vector<GameSummary> games;
  int retries = 0;
};

/// Combines runs (header comment, "Combined runs"). Throws std::runtime_error when there is none,
/// when two runs' settings differ (naming the key, both values and both files) or when a game
/// appears twice.
Combined combine_runs(const std::vector<RunOutput>& runs);

/// Whether `games` (in game order) are the whole run: every game 0 .. kGames - 1 once.
bool whole_run(const std::vector<GameSummary>& games) noexcept;

/// NM16's lines: the counts by end, "N of 1000" and, for combined runs, whether the games are the
/// whole run; then a line for each fault and each undecided end. A game that holds a fault text
/// counts as a fault and not by its end, and has the fault's line alone (which says its end).
std::string nm16_lines(const std::vector<GameSummary>& games, bool combined);

/// The exit status of combined runs (header comment, "Combined runs"): 0 or 1.
int combined_exit_status(const std::vector<GameSummary>& games) noexcept;

/// The program `fractal-selfplay` (tools/bench/fractal_selfplay.cpp; its usage is kUsage in
/// tools/bench/selfplay_run.cpp): `args` without the program's name, its text written to `out` and its errors to `err`;
/// returns the exit status (0, 1 or 2). `seams` are the tests'.
int run_program(const std::vector<std::string>& args, std::ostream& out, std::ostream& err, const Seams& seams = {});

/// Called by the program first: where standard input, output or the error stream is closed, its place is
/// taken by /dev/null opened to be read alone. Else the next file opened would have the place, and a
/// journal the output's text in it. What is written to a closed stream is lost as before, and lost
/// output is an error of the run. (Nothing on Windows.)
void hold_standard_streams();

}  // namespace fractal::selfplay

#endif  // FRACTAL_TOOLS_SELFPLAY_HPP

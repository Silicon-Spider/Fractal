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
// interface, one engine a process, one thread, `nodes N` a turn; it implements no rule. Every turn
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
//               found, or the other verdict): a FAULT.
//   NoTurn      the game ends "undecided", a third kind. Its cause must be the root's detector
//               stopped by its budget on the last root search's last call, read from the end
//               record (EndRecord::root_detector): not stopped, the last root search asked its
//               detector, and either its last call was stopped by nodes or positions after
//               retries + 1 calls, or by the memory ceiling. Any other cause is a FAULT. Unless
//               `recheck` is off the position is then put ONCE to the detector under
//               recheck_nodes nodes, and the answer recorded: "a turn exists", "none, proven"
//               (in check or not) or "stopped too" (by what). That answer is outside the
//               checksum.
//   MidTurn, Failed
//               FAULTS.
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
// values. A share is printed as "created/turns" and a whole percent rounded down.
//
// THE NET'S HASH is FNV-1a 64 over bytes: for a net file (--evalfile), the file's bytes; for the
// bootstrap net, the bytes of the net file `fractal-net bootstrap` writes for it (write_net_file
// with the gen-1 kind mask and bootstrap_provenance(): net_file.hpp), so that the bootstrap written
// to a file and named by --evalfile has the same hash.
//
// A RUN'S OUTPUT (the program, run_program): the header for people; then THE SETTINGS, one line
// `setting KEY VALUE` each, in this order: commit, net (the hash alone), seed, cap_turns,
// cap_boards, nodes, jitter, openings, retries (the engine's), generator_budget, detector_budget,
// threads, hash (MiB), cross_check_nodes, recheck (its budget, or "off"), records ("none", or the
// record games' count and FNV-1a 64 of their numbers, each written in decimal and closed by a
// newline, in their order); then `range A B all` or `range 0 999 slice`; for each game its line
// for people and its line of data; the tables; the checksums; NM16's lines; and last, THE CLOSING
// LINE `complete N games`, printed only when every game of the range was played and the run had
// no error. EXIT STATUS of a run: 0, 1 (above) or 2 for an error of the run (a setting refused, a
// file that cannot be read, a set-up start refused, more than kMostRefusals starts of one game
// refused). NM16's line says how many of the 1,000 games the run played.
//
// COMBINED RUNS (`--combine FILE ...`). Each file must be one run's whole output: its settings
// (each key once), one range line, the lines of data of exactly the games its range names, its
// checksum lines equal to those its own lines of data give, and its closing line last, with that
// count. Each line of data's record must agree with the fields it repeats: it starts
// `game <game> nodes <nodes> | ` and ends `| end <end>`, its only end marker, the line's own game,
// nodes and end (else the game and both values are named). Each game's nodes must be a budget
// the file's own settings give that game (game_budgets: the setting nodes for games 0 to 15, the
// jitter its seed draws for the others; else the game and both numbers are named), and a game of
// 0 to 15 counts no start refused (a set-up start refused is an error of the run). The setting
// "records" is "none" or a load's form, `N record games, FNV-1a 64 H of their numbers`, as a run
// prints it; a file whose range holds a game of 800 or more must have the load's form. The
// files' settings must be equal, key for key, except
// that "records" is compared only between files that loaded records; the common settings are
// printed, then the tables (table 3's columns sized by the common retries), the checksums and
// NM16's lines. It is an error (exit status 2) when a file cannot be read or is not such an output,
// when two files' settings differ (the key and both values named), or when a game appears twice.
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
  std::string fault;    // the first fault, or empty
  std::int64_t milliseconds = 0;
  std::string record;   // the record (header comment)
};

/// Test seams; the defaults are the tool's own.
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
  /// Called with each end record before the tool reads it; it may change it.
  std::function<void(std::uint64_t game, fractal::EndRecord& end)> end_record;
  /// The tool's clock in milliseconds, for the seconds printed; empty: steady_clock.
  std::function<std::int64_t()> clock_ms;
};

/// Whether `turn` is legal from the turn start `state` by the state machine (header comment, "A
/// turn"): nothing, and `state` is the state after it; or why not (and `state` is unspecified).
/// `unchecked` is set when the submission was Unchecked (royal safety not tested).
std::optional<std::string> play_checked(t5d::GameState& state, const std::vector<t5d::Move>& turn, bool& unchecked);

/// The first `most` turns a generator yields for `state` under the search's option scorer, with BRANCHES LAST and
/// NEUTRAL BOARDS off whatever `options` says, and generator budget (header comment, "The games").
std::vector<std::vector<t5d::Move>> first_turns(const t5d::GameState& state, const Net& net, const SearchOptions& options,
                                                std::size_t most);

/// A start as drawn from a game's stream (header comment, "The games"), before the engine is
/// asked. `fault` is set when an opening turn failed the state machine's check.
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

/// One engine a process (header comment). Construct once, then play games.
class Player {
 public:
  /// Builds the engine with the settings (Threads 1, Hash, EvalFile, the retries). Throws
  /// std::runtime_error when the engine refuses one.
  Player(const Settings& settings, const Sources& sources, Seams seams = {});
  ~Player();
  Player(const Player&) = delete;
  Player& operator=(const Player&) = delete;

  /// Plays game g (0 .. kGames - 1). Throws std::runtime_error for an error of the run (a
  /// refusal for g < 16, too many refusals, a t0database start with no record games loaded).
  GameSummary play(std::uint64_t game);

  const Engine& engine() const noexcept { return *engine_; }
  /// The net's hash (header comment, "The net's hash").
  std::uint64_t net_hash() const;
  /// The net's identity for people: what it is and its hash.
  std::string net_identity() const;

 private:
  fractal::EndRecord ask(const t5d::GameState& state, std::uint64_t nodes, std::uint64_t game);
  /// The cross-check of a verdict at `state` (header comment, "Mated, Stalemated"): nothing when
  /// the detector agrees or is undecided (counted in `g`), else the contradiction.
  std::optional<std::string> cross_check(const t5d::GameState& state, bool mated, std::uint64_t game, GameSummary& g);
  std::int64_t now_ms() const;

  Settings settings_;
  const Sources& sources_;
  Seams seams_;
  std::unique_ptr<Engine> engine_;
};

// ==== D. Records, checksums, lines and tables =========================================

inline constexpr std::uint64_t kFnvOffset = 0xCBF29CE484222325ull;
inline constexpr std::uint64_t kFnvPrime = 0x100000001B3ull;

/// FNV-1a 64 of each selected game's record and a newline, in the order given (header comment).
std::uint64_t checksum(const std::vector<GameSummary>& games, bool slice_only);

/// The record from "source" on: what distinct games are counted by.
std::string_view game_text(const std::string& record) noexcept;

/// The game's line of data ("data ..."), which parse_data reads back exactly.
std::string data_line(const GameSummary& g);
/// Reads a line of data; nothing if the line is not one. Throws std::runtime_error for a line
/// that starts as one and cannot be read, and for one whose record disagrees with the fields it
/// repeats (its game, nodes and end; header comment, "Combined runs"), naming the game and both
/// values.
std::optional<GameSummary> parse_data(std::string_view line);

/// The game's line for people ("game ...").
std::string game_line(const GameSummary& g, const std::vector<std::string>& setup_names);

/// The tables of condition 17 (header comment), every line ending in a newline.
std::string tables(const std::vector<GameSummary>& games, const std::vector<std::string>& setup_names, int retries);

/// The checksum lines: the games' checksum, and the slice's when every game of the slice is among
/// them (`games` in game order, each game once).
std::string checksum_lines(const std::vector<GameSummary>& games);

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

/// The keys of the settings, in the order a run prints them.
const std::vector<std::string>& setting_keys();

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

/// One run's output, read (header comment, "Combined runs").
struct RunOutput {
  std::string name;
  std::vector<Setting> settings;
  std::uint64_t first = 0;
  std::uint64_t last = 0;
  bool slice = false;
  std::vector<GameSummary> games;
};

/// Reads one run's output named `name`. Throws std::runtime_error, naming it, when the text is
/// not one whole run's output (header comment, "Combined runs").
RunOutput read_run_output(const std::string& name, std::string_view text);

/// What combined runs give: the common settings, the games in game order, and the retries.
struct Combined {
  std::vector<Setting> settings;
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
/// whole run; then a line for each fault and each undecided end.
std::string nm16_lines(const std::vector<GameSummary>& games, bool combined);

/// The exit status of combined runs (header comment, "Combined runs"): 0 or 1.
int combined_exit_status(const std::vector<GameSummary>& games) noexcept;

/// The program `fractal-selfplay` (tools/bench/fractal_selfplay.cpp; its usage is kUsage there and
/// here): `args` without the program's name, its text written to `out` and its errors to `err`;
/// returns the exit status (0, 1 or 2). `seams` are the tests'.
int run_program(const std::vector<std::string>& args, std::ostream& out, std::ostream& err, const Seams& seams = {});

}  // namespace fractal::selfplay

#endif  // FRACTAL_TOOLS_SELFPLAY_HPP

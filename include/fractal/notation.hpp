// Fractal - include/fractal/notation.hpp
//
// The text of 5DUCI (docs/SPEC.md 11, NE1; step 9 of spec 14.2, its first piece): the reader
// and the writer of moves, turns, lines and the arguments of `position`, and the mapping of
// timeline labels in even-start games. The protocol is ftxi's 5DUCI draft 0.3.3 (docs/5duci.md
// in ftxi/5dchess_engine): its "Syntax" section 1 (5DFEN) and section 2 (the move format), and
// its "Commands" row for `position`. The command loop, `go`, `info`, the options, `bench` and
// `eval` are a later piece and are not here. Pure functions over text and the rules engine's
// states.
//
// New code written for Fractal, from the draft's text, spec 11 and the rulebook
// (docs/rules/README.md). It reads the rules engine copied from Temporal-5D only through its
// public headers and implements no rule: a move read from the wire is always one that
// t5d::generate_moves produced for the state as it stands, and `submit` is the state machine's
// GameState::submit under the engine's check ruling. No copied file changes: the copied move
// writer (t5d/move.hpp) writes another dialect, 5dpgn's export form.
//
// THE DEFINITIONS, in this file's words, with the draft's sections.
//
// A BOARD ON THE WIRE (Syntax 2.1.1, 2.1.2) is "(<l>T<t>)". <l> is a plain integer, and it is
// the engine's own timeline position p (t5d/timeline.hpp) in odd and even games alike: in an
// even game the draft's 0 is +0 and its -1 is -0, which is exactly the engine's numbering ("+0"
// is 0, "-0" is -1, "-n" is -(n+1)). So the mapping of timeline labels the spec asks for is
// the identity on moves; it does work only in the 5DFEN blocks of a fen start, whose engine
// reader takes 5dpgn's labels (below). <t> is the turn as displayed. The board's colour is
// never written: it is the MOVER's half of turn t, half-turn 2t + (1 if Black moves), because
// a piece starts on a playable board of the mover's colour and travels only to boards of that
// colour (rulebook L4, L5).
//
// A MOVE ON THE WIRE (Syntax 2.1) is "(<l>T<t>)<file><rank>", then for a move to another board
// "(<l>T<t>)" again, then "<file><rank>", then an optional promotion letter. Files are a to h
// and ranks 1 to 8. The word `submit` is a token of its own and ends the mover's turn (2.2).
// No piece letter, no capture, check or branching mark: castling is the king's own
// two-square move and en passant the capturing pawn's diagonal move, and whether a jump
// branches follows from the state when it is made (rulebook J3, J6), so the ORDER of a turn's
// moves can decide what they do.
//
// THE WRITER. A move within one board is written SHORT, "(0T1)e2e3"; a move to another board
// LONG, "(0T1)e2(1T0)e2" (spec 11's two examples). A promotion always carries its letter, upper
// case, the queen's included. Timelines are plain integers, never with '+'. A TURN is its moves
// in the order given, separated by single spaces, without `submit` (what `bestmove` carries,
// spec 11). A LINE is its turns, each followed by `submit` (spec 11's principal variation).
//
// THE READER, in two steps kept apart. parse_move is syntax only: it accepts the short and the
// long form of a move within one board, a promotion letter in either case, and integers with an
// optional '+' on a positive; it refuses "-0" and "+0" (in an even game -1 already means -0),
// leading zeros, anything outside the grammar and anything left over. resolve finds the one
// move of a state the parsed text names: same source board (the timeline's board at the
// mover's half of the turn written), same squares, same destination board, and where the moves
// so found promote, the kind written or the queen if none was written. Branching, castling,
// en passant and the double step are read from the move found. No match, or more than one, is
// an error. Neither throws on any input: each returns a value or an error that names the token
// and what was wrong.
//
// `position` (Commands; Syntax 1). parse_position reads what follows the word:
//   [[size <W>x<H>] [odd|even] fen <5dfen-string> | startpos] [moves <move>*]
// Tokens are separated by any run of spaces and tabs. `startpos` is Standard - Turn Zero
// (spec 11). A missing start is `startpos`. A fen start is one or more BLOCKS
// "[<pieces>:<timeline>:<turn>:<colour>]", which may be separated by spaces, up to `moves` or
// the end; `size` is files x ranks as the engine's Size header reads it, the board strings' own
// size when absent and they give one, else 8x8; `odd` unless `even` is given. The blocks are a
// set-up's INITIAL boards (spec 11: 5DFEN is for initial boards only), so every timeline they
// hold is initial, created by neither player (rulebook R10).
//
// THE LABEL MAPPING. A block's timeline field is the draft's integer p. The engine's 5DFEN
// reader (t5d/fen.hpp) takes 5dpgn's labels instead ("-0", "+0", and "-1" meaning label -1,
// p = -2 in an even game) and refuses whitespace; the reader hands it each block with the
// field rewritten to the label of p for the game's parity (t5d::timeline_label_string), and the
// writer writes p from the engine's boards.
//
// THE RULESET of a fen start. The wire carries boards and no rules. When the blocks are
// exactly the initial boards of one of the engine's named set-ups (t5d/variants.hpp: the same
// size, parity and boards, compared in their canonical text), the game is played under that
// set-up's rules - its rule family, as t5d::variant_start sets it; otherwise under the rules
// given (by default the standard rules). No two set-ups of the table share their boards.
//
// THE MOVES of a `position` are applied in order: each token resolved against the state as it
// stands and applied, `submit` submitted under the check ruling. A TURN LEFT UNSUBMITTED at the
// end is kept: the position holds the turn start (the state after the last `submit`), the moves
// made since, and the state as it stands. Nothing is guessed: a move that is not the mover's,
// such as the opponent's move after a missing `submit`, is an error naming the token and its
// index. Every error is a value, with the index of the token at fault; nothing the engine
// throws on bad input escapes.
//
// write_position writes the arguments back: `startpos` for Standard - Turn Zero's boards,
// else "[size WxH] odd|even fen <blocks>" with the size only when it is not 8x8 and the blocks
// written one after another with no space, then "moves" and every turn closed by `submit`, a
// trailing unsubmitted turn left open. Reading what it wrote gives the same position.

#ifndef FRACTAL_NOTATION_HPP
#define FRACTAL_NOTATION_HPP

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "t5d/board.hpp"
#include "t5d/move.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"

namespace fractal {

/// The word that ends a turn on the wire (Syntax 2.2).
inline constexpr std::string_view kSubmitWord = "submit";

/// A value read from text, or why it could not be read. Exactly one of `value` and `error` is
/// set. `token` is the index, from 0, of the token at fault among the tokens read (always 0
/// for a single token).
template <class T>
struct ReadResult {
  std::optional<T> value;
  std::string error;
  std::size_t token = 0;

  bool ok() const noexcept { return value.has_value(); }
};

// ==== A. Moves, turns and lines ==================================================================

/// A move as written, before it is matched against a state: syntax only.
struct ParsedMove {
  int from_timeline = 0;
  int from_turn = 0;
  int from_square = t5d::kNoSquare;
  int to_timeline = 0;
  int to_turn = 0;
  int to_square = t5d::kNoSquare;
  /// The kind a promotion letter names, if one was written.
  std::optional<t5d::PieceKind> promotion;
  /// Whether the destination board was written (the long form).
  bool second_board = false;

  friend bool operator==(const ParsedMove&, const ParsedMove&) noexcept = default;
};

/// "(<p>T<t>)": a board on the wire, for the mover whose board it is.
std::string write_board(int timeline, int half_turn);

/// The move on the wire: short within one board, long otherwise; a promotion's letter always.
std::string write_move(const t5d::Move& move);
/// A turn: its moves in the order given, single spaces, no `submit`.
std::string write_turn(std::span<const t5d::Move> moves);
/// A line: its turns, each followed by `submit`.
std::string write_line(std::span<const std::vector<t5d::Move>> turns);

/// Reads one move token. Never throws.
ReadResult<ParsedMove> parse_move(std::string_view token);

/// The one move of `state` that `move` names, among t5d::generate_moves' moves for the state as
/// it stands (mid-turn included). Never throws.
ReadResult<t5d::Move> resolve(const t5d::GameState& state, const ParsedMove& move);

/// parse_move, then resolve. Never throws.
ReadResult<t5d::Move> read_move(const t5d::GameState& state, std::string_view token);

// ==== B. Positions ===============================================================================

/// The start of a game as `position` sends it.
struct PositionStart {
  t5d::BoardSize size{};
  bool even = false;
  /// The initial boards as 5DUCI blocks, canonical (t5d::fen_pieces' piece field, the draft's
  /// integer timeline), in the order of timeline, then half-turn.
  std::vector<std::string> blocks;
  /// The named set-up these are the initial boards of, or nullptr.
  const t5d::Variant* variant = nullptr;

  /// Whether the boards are Standard - Turn Zero's: what `startpos` means.
  bool startpos() const noexcept;
};

/// A named set-up's start.
PositionStart start_of(const t5d::Variant& variant);
/// Every board of `multiverse` written as an initial board, and the named set-up whose boards
/// they are, if any.
PositionStart start_of(const t5d::Multiverse& multiverse);

/// A block: "[<pieces>:<p>:<turn>:<colour>]" with the draft's integer timeline.
std::string write_block(const t5d::Board& board, int timeline, int half_turn);

/// A block of the draft's rewritten for the engine's 5DFEN reader: its timeline field read as
/// the draft's integer and written as the label of that position in an odd or even game. The
/// rest is handed on unread. Never throws.
ReadResult<std::string> engine_board_string(std::string_view block, bool even);

/// A game as `position` gives it.
struct GamePosition {
  PositionStart start;
  /// The tokens after `moves`, as given.
  std::vector<std::string> tokens;
  /// The state at the start, before any move.
  t5d::GameState initial;
  /// Every turn closed by `submit`, its moves as resolved.
  std::vector<std::vector<t5d::Move>> turns;
  /// The moves made since the last `submit` (or the start): a turn left unsubmitted.
  std::vector<t5d::Move> partial;
  /// The state after the last `submit` (or the start).
  t5d::GameState turn_start;
  /// The state as it stands: turn_start with `partial` applied.
  t5d::GameState state;
};

/// Reads the arguments of `position` (the text after the word). The game is played under
/// `rules`, or under a named set-up's rule family when the start is its boards; `submit` is
/// tested under `ruling`. Never throws; an error carries the index of the token at fault among
/// the arguments' tokens.
ReadResult<GamePosition> parse_position(std::string_view arguments, const t5d::RuleOptions& rules = {},
                                        const t5d::CheckRuling& ruling = t5d::standard_check_ruling());

/// The arguments of `position` for a start and its turns, a trailing unsubmitted turn left
/// open.
std::string write_position(const PositionStart& start, std::span<const std::vector<t5d::Move>> turns,
                           std::span<const t5d::Move> partial = {});
/// The same, of a position read.
std::string write_position(const GamePosition& position);

}  // namespace fractal

#endif  // FRACTAL_NOTATION_HPP

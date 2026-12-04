// Fractal - src/notation.cpp
//
// The text of 5DUCI of include/fractal/notation.hpp (docs/SPEC.md 11; ftxi's 5DUCI draft 0.3.3,
// "Syntax" sections 1 and 2 and the "Commands" row for `position`): the writer and the reader
// of moves, turns, lines and `position`, and the 5DFEN blocks' timeline labels.
//
// New code written for Fractal, from the draft's text, spec 11 and the rulebook. It calls the
// rules engine copied from Temporal-5D through its public headers only and implements no rule:
// a move it reads is one t5d::generate_moves produced for the state as it stands, and a
// `submit` is GameState::submit under the check ruling it is given. Nothing it is handed throws
// out of it: every engine call that can throw on bad input is caught and becomes an error.

#include "fractal/notation.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "t5d/board.hpp"
#include "t5d/fen.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/timeline.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"

namespace fractal {

namespace {

using t5d::Colour;
using t5d::GameState;
using t5d::Move;
using t5d::PieceKind;

// The largest magnitude a timeline integer on the wire may have: an even game's lowest
// position is -(kMaxTimelineMagnitude + 1) (t5d/timeline.hpp).
constexpr int kMostTimeline = t5d::kMaxTimelineMagnitude + 1;

constexpr std::string_view kTurnZero = "Standard - Turn Zero";

const char* colour_name(Colour c) noexcept { return c == Colour::White ? "White" : "Black"; }

// The text quoted for a message: printable ASCII kept, anything else as \xHH, and at most 60
// characters of it.
std::string quoted(std::string_view text) {
  constexpr std::size_t kMost = 60;
  constexpr char kHex[] = "0123456789ABCDEF";
  std::string out = "\"";
  for (std::size_t i = 0; i < text.size() && i < kMost; ++i) {
    const char c = text[i];
    if (c >= ' ' && c <= '~') {
      out += c;
    } else {
      const auto byte = static_cast<unsigned char>(c);
      out += "\\x";
      out += kHex[byte >> 4];
      out += kHex[byte & 15];
    }
  }
  if (text.size() > kMost) out += "...";
  out += '"';
  return out;
}

template <class T>
ReadResult<T> failure(std::string message, std::size_t token = 0) {
  ReadResult<T> r;
  r.error = std::move(message);
  r.token = token;
  return r;
}

template <class T>
ReadResult<T> success(T value) {
  ReadResult<T> r;
  r.value = std::move(value);
  return r;
}

// ---- reading characters ------------------------------------------------------------------------

class Cursor {
 public:
  explicit Cursor(std::string_view text) noexcept : text_(text) {}
  bool done() const noexcept { return at_ >= text_.size(); }
  char peek() const noexcept { return done() ? '\0' : text_[at_]; }
  void skip() noexcept { ++at_; }
  bool eat(char c) noexcept {
    if (done() || text_[at_] != c) return false;
    ++at_;
    return true;
  }
  std::string_view rest() const noexcept { return done() ? std::string_view{} : text_.substr(at_); }

 private:
  std::string_view text_;
  std::size_t at_ = 0;
};

constexpr bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

// What the cursor is at, for a message: the end only when it really is at the end, else the
// character quoted (a NUL byte of the text is "\x00", not the end).
std::string shown(const Cursor& c) {
  if (c.done()) return "the end";
  const char ch = c.peek();
  return quoted(std::string_view(&ch, 1));
}

// An integer at the cursor: with `signed_ok`, an optional '-' or '+' (never on zero), then
// decimal digits with no leading zero, at most `most` in magnitude. nullopt with `why` set.
std::optional<int> read_integer(Cursor& c, bool signed_ok, int most, const char* what, std::string& why) {
  bool negative = false;
  bool sign = false;
  if (c.peek() == '-' || c.peek() == '+') {
    if (!signed_ok) {
      why = std::string("the ") + what + " is an unsigned integer, and " + shown(c) + " is no digit";
      return std::nullopt;
    }
    negative = c.peek() == '-';
    sign = true;
    c.skip();
  }
  if (!is_digit(c.peek())) {
    why = std::string("expected the ") + what + "'s digits, found " + shown(c);
    return std::nullopt;
  }
  const bool zero_first = c.peek() == '0';
  std::int64_t value = 0;
  int digits = 0;
  while (is_digit(c.peek())) {
    if (digits == 1 && zero_first) {
      why = std::string("the ") + what + " has a leading zero";
      return std::nullopt;
    }
    value = value * 10 + (c.peek() - '0');
    ++digits;
    c.skip();
    if (value > most) {
      why = std::string("the ") + what + " is larger than " + std::to_string(most);
      return std::nullopt;
    }
  }
  if (sign && value == 0) {
    why = std::string("the ") + what + " " + (negative ? "\"-0\"" : "\"+0\"") +
          " is not an integer of the wire (in an even game -1 is -0 and 0 is +0)";
    return std::nullopt;
  }
  const int v = static_cast<int>(value);
  return negative ? -v : v;
}

// "(<l>T<t>)" at the cursor.
bool read_board(Cursor& c, int& timeline, int& turn, std::string& why) {
  if (!c.eat('(')) {
    why = "expected '(' to open a board, found " + shown(c);
    return false;
  }
  const std::optional<int> l = read_integer(c, true, kMostTimeline, "timeline", why);
  if (!l) return false;
  if (!c.eat('T')) {
    why = "expected 'T' after the timeline, found " + shown(c);
    return false;
  }
  const std::optional<int> t = read_integer(c, false, t5d::kMaxTurn, "turn", why);
  if (!t) return false;
  if (!c.eat(')')) {
    why = "expected ')' to close a board, found " + shown(c);
    return false;
  }
  timeline = *l;
  turn = *t;
  return true;
}

// "<file><rank>" at the cursor: a to h, 1 to 8 (Syntax 2.1.3, 2.1.4).
bool read_square(Cursor& c, int& square, std::string& why) {
  const char f = c.peek();
  if (f < 'a' || f > 'h') {
    why = "expected a file from 'a' to 'h', found " + shown(c);
    return false;
  }
  c.skip();
  const char r = c.peek();
  if (r < '1' || r > '8') {
    why = "expected a rank from '1' to '8', found " + shown(c);
    return false;
  }
  c.skip();
  square = t5d::make_square(f - 'a', r - '1');
  return true;
}

// ---- the 5DFEN blocks ------------------------------------------------------------------------------

std::vector<std::string> blocks_of(const t5d::Multiverse& mv) {
  std::vector<std::string> out;
  for (int p = mv.min_timeline(); p <= mv.max_timeline(); ++p) {
    const t5d::Timeline* tl = mv.timeline(p);
    if (tl == nullptr) continue;
    int h = tl->first_half_turn();
    for (const t5d::BoardRef& b : tl->boards()) {
      out.push_back(write_block(*b, p, h));
      ++h;
    }
  }
  return out;
}

// The start of every named set-up, in the table's order: built once.
const std::vector<PositionStart>& named_starts() {
  static const std::vector<PositionStart> starts = [] {
    std::vector<PositionStart> out;
    for (const t5d::Variant& v : t5d::variants()) out.push_back(start_of(v));
    return out;
  }();
  return starts;
}

const t5d::Variant* named_set_up(const t5d::BoardSize& size, bool even, const std::vector<std::string>& blocks) {
  for (const PositionStart& s : named_starts()) {
    if (s.size == size && s.even == even && s.blocks == blocks) return s.variant;
  }
  return nullptr;
}

// ---- resolve -------------------------------------------------------------------------------------

std::string board_and_square(int timeline, int half_turn, int square) {
  return write_board(timeline, half_turn) + t5d::square_name(square);
}

// Why no move of the mover's starts on the board the text names.
std::string no_source(const GameState& s, const ParsedMove& pm, int from_h) {
  const Colour mover = s.to_move();
  const t5d::Multiverse& mv = s.multiverse();
  const std::string board = write_board(pm.from_timeline, from_h);
  const t5d::Timeline* tl = mv.has_timeline(pm.from_timeline) ? mv.timeline(pm.from_timeline) : nullptr;
  if (tl == nullptr) return "there is no timeline " + std::to_string(pm.from_timeline);
  if (tl->last_half_turn() != from_h) {
    std::string why = std::string(colour_name(mover)) + " is to move, and " + board + " is not a playable board of " +
                      colour_name(mover) + "'s: timeline " + std::to_string(pm.from_timeline) +
                      "'s latest board is at turn " + std::to_string(t5d::turn_of(tl->last_half_turn())) + " with " +
                      colour_name(t5d::to_move_at(tl->last_half_turn())) + " to move";
    if (tl->last_half_turn() == t5d::half_turn(pm.from_turn, t5d::opposite(mover))) {
      why += std::string(" (a move of ") + colour_name(t5d::opposite(mover)) + "'s: is a `submit` missing?)";
    }
    return why;
  }
  return std::string(colour_name(mover)) + " has no move from " + board_and_square(pm.from_timeline, from_h, pm.from_square);
}

std::string allowed_letters(const std::vector<const Move*>& moves) {
  std::string out;
  for (const Move* m : moves) {
    if (!out.empty()) out += ' ';
    out += t5d::letter_of(m->promotion);
  }
  return out;
}

ReadResult<Move> resolve_unguarded(const GameState& s, const ParsedMove& pm, const std::string& text) {
  const Colour mover = s.to_move();
  const std::string where = "move " + quoted(text) + ": ";
  if (!s.may_move()) {
    return failure<Move>(where + "no move may be made now: the turn's obligations are met, and these rules offer no move after "
                                 "the present's shift (submit)");
  }
  const int from_h = t5d::half_turn(pm.from_turn, mover);
  const int to_h = t5d::half_turn(pm.to_turn, mover);
  t5d::MoveList list;
  t5d::generate_moves(s, list);
  // A move of generate_moves is fixed by its source board and square, its destination board and
  // square and its promotion kind: every other field is a function of those and the state - the
  // piece is the one on the source square, the capture the destination's content (or, en
  // passant, the pawn the board's en-passant square passed), the branching whether the
  // destination board is a history board when the move is made (J3, J6), castling the king's
  // two-square step (S1), the double step a pawn's or brawn's two-square advance - and the
  // generator yields each pseudo-legal move once. So at most one move matches. The suite holds
  // it: no two moves of any state it visits write the same text.
  std::vector<const Move*> from;
  for (const Move& m : list) {
    if (m.from_timeline == pm.from_timeline && m.from_half_turn == from_h && m.from_square == pm.from_square) from.push_back(&m);
  }
  if (from.empty()) return failure<Move>(where + no_source(s, pm, from_h));
  std::vector<const Move*> to;
  for (const Move* m : from) {
    if (m->to_timeline == pm.to_timeline && m->to_half_turn == to_h && m->to_square == pm.to_square) to.push_back(m);
  }
  if (to.empty()) {
    return failure<Move>(where + colour_name(mover) + " has no move from " +
                         board_and_square(pm.from_timeline, from_h, pm.from_square) + " to " +
                         board_and_square(pm.to_timeline, to_h, pm.to_square));
  }
  if (!to.front()->promotes()) {
    if (pm.promotion) return failure<Move>(where + "a promotion letter on a move that does not promote");
    if (to.size() != 1) return failure<Move>(where + "names " + std::to_string(to.size()) + " moves of the state");
    return success(*to.front());
  }
  const PieceKind want = pm.promotion.value_or(PieceKind::Queen);
  std::vector<const Move*> kind;
  for (const Move* m : to) {
    if (!m->promotes()) return failure<Move>(where + "names a promotion and a move that does not promote");
    if (m->promotion == want) kind.push_back(m);
  }
  if (kind.empty()) {
    return failure<Move>(where + "the rules allow no promotion to " + std::string(1, t5d::letter_of(want)) +
                         (pm.promotion ? "" : " (no letter was written, which means a queen)") + "; allowed: " +
                         allowed_letters(to));
  }
  if (kind.size() != 1) return failure<Move>(where + "names " + std::to_string(kind.size()) + " moves of the state");
  return success(*kind.front());
}

// ---- position ------------------------------------------------------------------------------------

constexpr bool is_separator(char c) noexcept { return c == ' ' || c == '\t'; }

std::vector<std::string_view> tokens_of(std::string_view text) {
  std::vector<std::string_view> out;
  std::size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && is_separator(text[i])) ++i;
    const std::size_t start = i;
    while (i < text.size() && !is_separator(text[i])) ++i;
    if (i > start) out.push_back(text.substr(start, i - start));
  }
  return out;
}

std::string at_token(std::size_t index, const std::vector<std::string_view>& tokens) {
  if (index >= tokens.size()) return "token " + std::to_string(index) + " (the end): ";
  return "token " + std::to_string(index) + ", " + quoted(tokens[index]) + ": ";
}

std::string mandatory_boards(const GameState& s) {
  std::string out;
  for (const int p : s.mandatory_timelines()) {
    if (!out.empty()) out += ", ";
    const t5d::Timeline* tl = s.multiverse().timeline(p);
    out += write_board(p, tl == nullptr ? 0 : tl->last_half_turn());
  }
  return out;
}

struct Block {
  std::string engine;  // the engine's 5DFEN board string
  std::size_t token = 0;
};

ReadResult<GamePosition> parse_position_unguarded(std::string_view arguments, const t5d::RuleOptions& rules,
                                                  const t5d::CheckRuling& ruling) {
  const std::vector<std::string_view> tok = tokens_of(arguments);
  const std::size_t n = tok.size();
  auto fail = [&](std::size_t index, const std::string& what) {
    return failure<GamePosition>(at_token(index, tok) + what, index);
  };
  std::size_t i = 0;
  std::optional<PositionStart> start;
  std::optional<GameState> initial;
  const t5d::Variant* turn_zero = t5d::find_variant(kTurnZero);
  if (turn_zero == nullptr) return fail(0, "the engine has no set-up named Standard - Turn Zero");

  if (i < n && tok[i] == "startpos") {
    start = start_of(*turn_zero);
    ++i;
  } else if (i < n && (tok[i] == "size" || tok[i] == "odd" || tok[i] == "even" || tok[i] == "fen")) {
    t5d::BoardSize size{};
    bool size_given = false;
    bool even = false;
    if (tok[i] == "size") {
      ++i;
      if (i >= n) return fail(i, "`size` wants WxH, files by ranks, each 1 to 8");
      const std::optional<t5d::BoardSize> s = t5d::parse_board_size(tok[i]);
      if (!s) return fail(i, "not a board size: `size` wants WxH, files by ranks, each 1 to 8");
      size = *s;
      size_given = true;
      ++i;
    }
    if (i < n && (tok[i] == "odd" || tok[i] == "even")) {
      even = tok[i] == "even";
      ++i;
    }
    if (i >= n || tok[i] != "fen") return fail(i, "expected `fen` and the start's boards");
    const std::size_t fen_at = i;
    ++i;
    std::vector<Block> blocks;
    for (; i < n && tok[i] != "moves"; ++i) {
      const std::string_view t = tok[i];
      std::size_t at = 0;
      while (at < t.size()) {
        if (t[at] != '[') return fail(i, "a 5DFEN block starts with '['");
        const std::size_t close = t.find(']', at);
        if (close == std::string_view::npos) {
          return fail(i, "a 5DFEN block is not closed by ']' within the token (a block holds no space)");
        }
        const std::size_t open = t.find('[', at + 1);
        if (open != std::string_view::npos && open < close) return fail(i, "a 5DFEN block is not closed before the next '['");
        const ReadResult<std::string> e = engine_board_string(t.substr(at, close + 1 - at), even);
        if (!e.ok()) return fail(i, e.error);
        blocks.push_back({*e.value, i});
        at = close + 1;
      }
    }
    if (blocks.empty()) return fail(fen_at, "`fen` gives no 5DFEN block");
    if (!size_given) {
      try {
        size = t5d::infer_fen_board_size(blocks.front().engine);
      } catch (const std::exception&) {
        size = t5d::BoardSize{};  // the reader below says what is wrong with the block
      }
    }
    std::vector<std::string> strings;
    for (const Block& b : blocks) {
      try {
        (void)t5d::parse_fen_board(b.engine, size);
      } catch (const std::exception& e) {
        return fail(b.token, e.what());
      }
      strings.push_back(b.engine);
    }
    try {
      GameState built = t5d::game_from_fen(strings, size, even ? t5d::Parity::Even : t5d::Parity::Odd, rules, std::nullopt,
                                           /*all_initial=*/true);
      start = start_of(built.multiverse());
      if (start->variant != nullptr) {
        initial = t5d::variant_start(*start->variant, rules);
      } else {
        initial = std::move(built);
      }
    } catch (const std::exception& e) {
      return fail(fen_at, std::string("the boards are no start: ") + e.what());
    }
  } else if (i < n && tok[i] != "moves") {
    return fail(i, "expected startpos, size, odd, even, fen or moves");
  } else {
    start = start_of(*turn_zero);  // a missing start is startpos
  }
  if (!initial) {
    try {
      initial = t5d::variant_start(*turn_zero, rules);
    } catch (const std::exception& e) {
      return fail(0, std::string("the rules are refused: ") + e.what());
    }
  }

  if (i < n) {
    if (tok[i] != "moves") return fail(i, "expected `moves` or the end");
    ++i;
  }
  std::vector<std::string> tokens;
  std::vector<std::vector<Move>> turns;
  std::vector<Move> partial;
  GameState turn_start = *initial;
  GameState state = *initial;
  for (; i < n; ++i) {
    tokens.emplace_back(tok[i]);
    if (tok[i] == kSubmitWord) {
      const t5d::SubmitStatus status = state.submission_status(ruling);
      const char* mover = colour_name(state.to_move());
      if (status == t5d::SubmitStatus::ObligationsUnmet) {
        return fail(i, std::string("the turn's obligations are unmet: ") + mover + " must still move on " + mandatory_boards(state));
      }
      if (status == t5d::SubmitStatus::Unsafe) {
        return fail(i, std::string("the turn leaves a royal piece of ") + mover + "'s capturable (rulebook C4)");
      }
      try {
        state.submit(ruling);
      } catch (const std::exception& e) {
        return fail(i, std::string("the submission is refused: ") + e.what());
      }
      turns.push_back(std::move(partial));
      partial.clear();
      turn_start = state;
      continue;
    }
    const ReadResult<ParsedMove> parsed = parse_move(tok[i]);
    if (!parsed.ok()) return fail(i, parsed.error);
    const ReadResult<Move> m = resolve(state, *parsed.value);
    if (!m.ok()) return fail(i, m.error);
    try {
      state.apply(*m.value);
    } catch (const std::exception& e) {
      return fail(i, std::string("the move is refused: ") + e.what());
    }
    partial.push_back(*m.value);
  }
  return success(GamePosition{std::move(*start), std::move(tokens), std::move(*initial), std::move(turns), std::move(partial),
                              std::move(turn_start), std::move(state)});
}

}  // namespace

// ==== A. Moves, turns and lines ==================================================================

std::string write_board(int timeline, int half_turn) {
  return "(" + std::to_string(timeline) + "T" + std::to_string(t5d::turn_of(half_turn)) + ")";
}

std::string write_move(const Move& move) {
  std::string s = board_and_square(move.from_timeline, move.from_half_turn, move.from_square);
  if (!move.physical()) s += write_board(move.to_timeline, move.to_half_turn);
  s += t5d::square_name(move.to_square);
  if (move.promotes()) s += t5d::letter_of(move.promotion);
  return s;
}

std::string write_turn(std::span<const Move> moves) {
  std::string s;
  for (const Move& m : moves) {
    if (!s.empty()) s += ' ';
    s += write_move(m);
  }
  return s;
}

std::string write_line(std::span<const std::vector<Move>> turns) {
  std::string s;
  for (const std::vector<Move>& t : turns) {
    for (const Move& m : t) {
      if (!s.empty()) s += ' ';
      s += write_move(m);
    }
    if (!s.empty()) s += ' ';
    s += kSubmitWord;
  }
  return s;
}

ReadResult<ParsedMove> parse_move(std::string_view token) {
  const std::string where = "move " + quoted(token) + ": ";
  if (token.empty()) return failure<ParsedMove>(where + "an empty token");
  Cursor c(token);
  ParsedMove pm;
  std::string why;
  if (!read_board(c, pm.from_timeline, pm.from_turn, why)) return failure<ParsedMove>(where + why);
  if (!read_square(c, pm.from_square, why)) return failure<ParsedMove>(where + why);
  if (c.peek() == '(') {
    if (!read_board(c, pm.to_timeline, pm.to_turn, why)) return failure<ParsedMove>(where + why);
    pm.second_board = true;
  } else {
    pm.to_timeline = pm.from_timeline;
    pm.to_turn = pm.from_turn;
  }
  if (!read_square(c, pm.to_square, why)) return failure<ParsedMove>(where + why);
  if (!c.done()) {
    const std::optional<PieceKind> k = t5d::kind_from_letter(c.peek());
    if (!k) return failure<ParsedMove>(where + "unexpected " + quoted(c.rest()) + " after the move (a promotion letter names a piece)");
    pm.promotion = k;
    c.skip();
    if (!c.done()) return failure<ParsedMove>(where + "unexpected " + quoted(c.rest()) + " after the promotion letter");
  }
  return success(pm);
}

ReadResult<Move> resolve(const GameState& state, const ParsedMove& move) {
  // The move as written, for messages.
  auto square_text = [](int sq) { return t5d::BoardSize{}.contains_square(sq) ? t5d::square_name(sq) : std::string("?"); };
  auto board_text = [](int l, int t) { return "(" + std::to_string(l) + "T" + std::to_string(t) + ")"; };
  std::string text;
  try {
    text = board_text(move.from_timeline, move.from_turn) + square_text(move.from_square);
    if (move.second_board) text += board_text(move.to_timeline, move.to_turn);
    text += square_text(move.to_square);
    if (move.promotion) text += t5d::letter_of(*move.promotion);
    if (move.from_turn < 0 || move.from_turn > t5d::kMaxTurn || move.to_turn < 0 || move.to_turn > t5d::kMaxTurn) {
      return failure<Move>("move " + quoted(text) + ": a turn outside 0 to " + std::to_string(t5d::kMaxTurn));
    }
    if (!t5d::BoardSize{}.contains_square(move.from_square) || !t5d::BoardSize{}.contains_square(move.to_square)) {
      return failure<Move>("move " + quoted(text) + ": a square outside the board");
    }
    return resolve_unguarded(state, move, text);
  } catch (const std::exception& e) {
    return failure<Move>("move " + quoted(text) + ": " + e.what());
  }
}

ReadResult<Move> read_move(const GameState& state, std::string_view token) {
  const ReadResult<ParsedMove> parsed = parse_move(token);
  if (!parsed.ok()) return failure<Move>(parsed.error);
  return resolve(state, *parsed.value);
}

// ==== B. Positions ===============================================================================

bool PositionStart::startpos() const noexcept { return variant != nullptr && variant->name == kTurnZero; }

PositionStart start_of(const t5d::Variant& variant) {
  const GameState s = t5d::variant_start(variant);
  PositionStart out;
  out.size = variant.size;
  out.even = variant.parity == t5d::Parity::Even;
  out.blocks = blocks_of(s.multiverse());
  out.variant = &variant;
  return out;
}

PositionStart start_of(const t5d::Multiverse& multiverse) {
  PositionStart out;
  out.size = multiverse.board_size();
  out.even = multiverse.even();
  out.blocks = blocks_of(multiverse);
  out.variant = named_set_up(out.size, out.even, out.blocks);
  return out;
}

std::string write_block(const t5d::Board& board, int timeline, int half_turn) {
  return "[" + t5d::fen_pieces(board) + ":" + std::to_string(timeline) + ":" + std::to_string(t5d::turn_of(half_turn)) + ":" +
         t5d::colour_letter(t5d::to_move_at(half_turn)) + "]";
}

ReadResult<std::string> engine_board_string(std::string_view block, bool even) {
  const std::string where = "block " + quoted(block) + ": ";
  if (block.size() < 2 || block.front() != '[' || block.back() != ']') {
    return failure<std::string>(where + "a 5DFEN block is \"[<pieces>:<timeline>:<turn>:<colour>]\"");
  }
  const std::string_view inner = block.substr(1, block.size() - 2);
  std::vector<std::string_view> fields;
  std::size_t at = 0;
  while (true) {
    const std::size_t colon = inner.find(':', at);
    if (colon == std::string_view::npos) {
      fields.push_back(inner.substr(at));
      break;
    }
    fields.push_back(inner.substr(at, colon - at));
    at = colon + 1;
  }
  if (fields.size() != 4) {
    return failure<std::string>(where + "a 5DFEN block has four fields separated by ':', not " + std::to_string(fields.size()));
  }
  Cursor c(fields[1]);
  std::string why;
  const std::optional<int> p = read_integer(c, true, kMostTimeline, "timeline", why);
  if (!p) return failure<std::string>(where + why);
  if (!c.done()) return failure<std::string>(where + "unexpected " + quoted(c.rest()) + " after the timeline");
  if (*p < t5d::min_timeline_position(even) || *p > t5d::kMaxTimelinePosition) {
    return failure<std::string>(where + "the timeline " + std::to_string(*p) + " is outside the labels the engine reads");
  }
  return success("[" + std::string(fields[0]) + ":" + t5d::timeline_label_string(*p, even) + ":" + std::string(fields[2]) +
                 ":" + std::string(fields[3]) + "]");
}

ReadResult<GamePosition> parse_position(std::string_view arguments, const t5d::RuleOptions& rules,
                                        const t5d::CheckRuling& ruling) {
  try {
    return parse_position_unguarded(arguments, rules, ruling);
  } catch (const std::exception& e) {
    return failure<GamePosition>(std::string("position: ") + e.what());
  }
}

std::string write_position(const PositionStart& start, std::span<const std::vector<Move>> turns, std::span<const Move> partial) {
  std::string s;
  if (start.startpos()) {
    s = "startpos";
  } else {
    if (!(start.size == t5d::BoardSize{})) s += "size " + t5d::to_string(start.size) + " ";
    s += start.even ? "even fen " : "odd fen ";
    for (const std::string& b : start.blocks) s += b;
  }
  if (turns.empty() && partial.empty()) return s;
  s += " moves";
  for (const std::vector<Move>& t : turns) {
    for (const Move& m : t) s += " " + write_move(m);
    s += " ";
    s += kSubmitWord;
  }
  for (const Move& m : partial) s += " " + write_move(m);
  return s;
}

std::string write_position(const GamePosition& position) {
  return write_position(position.start, position.turns, position.partial);
}

}  // namespace fractal

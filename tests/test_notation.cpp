// tests/test_notation.cpp - the text of 5DUCI (include/fractal/notation.hpp; docs/SPEC.md 11, NE1;
// ftxi's 5DUCI draft 0.3.3, "Syntax" sections 1 and 2 and the "Commands" row for `position`).
//
// New code, written for Fractal from the draft's text, spec 11 and the rulebook. It reads the
// copied engine through its public headers, implements no rule, and takes no position or test
// from any other implementation or engine: its positions are the engine's own set-ups, games
// the turn generator plays from them under a seed, and boards written here from the rulebook's
// rows (S1 castling, S7 en passant, S8 promotion, J3 to J6 jumps, L7 and L8 timelines).
//
// The cases, each isolated:
//  1. The draft's own examples and spec 11's two, read and written back; the writer on numbers
//     of two digits and more; the draft's session example without its missing `submit` refused
//     at Black's move, and read with it.
//  2. Every move of every state of a seeded game of each of the engine's sixteen set-ups,
//     mid-turn included, written and read back to the same move field for field, in the short
//     form and the long; no two moves of one state write the same text.
//  3. Each special move by a position built for it: castling on both sides for both colours, a
//     double step and en passant, a promotion to every kind and a capturing one, a jump back in
//     time that branches, a jump between two playable boards, and the same jump made after its
//     destination was played (J6), the same text twice.
//  4. An even start: -0 and +0 written -1 and 0, Black's first timeline written -2, and the
//     5DFEN blocks of every even set-up written and read back.
//  5. `position`: startpos and a missing start; Turn Zero's boards sent as a fen start, read as
//     `startpos`; every set-up as a fen start, read under its own rules; a seeded game of each written and read to the same turn start and state, with a
//     turn left unsubmitted; a start that is no set-up.
//  6. Refusals, each with its message: 47 malformed tokens (a NUL byte among them); moves that
//     are no move of the state; promotion letters, one with no letter where the rules allow no
//     queen; submissions the state machine refuses; bad sizes, blocks and starts.
//  7. No input throws: 20,000 random strings and 20,000 valid commands damaged one character
//     each, through parse_move and parse_position; every fourth character of either is any of
//     the 256 byte values.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fractal/notation.hpp"
#include "t5d/fen.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/rules.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/timeline.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using fractal::GamePosition;
using fractal::ParsedMove;
using fractal::PositionStart;
using fractal::ReadResult;
using t5d::GameState;
using t5d::Move;
using t5d::PieceKind;

namespace {

std::uint64_t mix(std::uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

bool contains(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

const t5d::Variant& variant_named(std::string_view name) {
  const t5d::Variant* v = t5d::find_variant(name);
  if (v == nullptr) throw std::runtime_error("no set-up named " + std::string(name));
  return *v;
}

// The position `arguments` give, or a failure recorded and nullopt.
std::optional<GamePosition> position(const std::string& arguments, const t5d::RuleOptions& rules = {}) {
  ReadResult<GamePosition> r = fractal::parse_position(arguments, rules);
  if (!r.ok()) {
    t5d_test::record_failure(__FILE__, __LINE__, "position " + arguments + ": " + r.error);
    return std::nullopt;
  }
  return std::move(r.value);
}

// The error `arguments` give, or a failure recorded when they read.
std::string refusal(const std::string& arguments, const t5d::RuleOptions& rules = {}) {
  const ReadResult<GamePosition> r = fractal::parse_position(arguments, rules);
  if (r.ok()) {
    t5d_test::record_failure(__FILE__, __LINE__, "position " + arguments + ": read, where it should be refused");
    return {};
  }
  return r.error;
}

std::string described(const Move& m) { return t5d::to_string(m, false) + " flags " + std::to_string(int{m.flags}); }

// Reads `text` in `s` and requires the move `m`.
bool reads_as(const GameState& s, const std::string& text, const Move& m, const std::string& where) {
  const ReadResult<Move> r = fractal::read_move(s, text);
  if (!r.ok()) {
    t5d_test::record_failure(__FILE__, __LINE__, where + ": " + text + " refused: " + r.error);
    return false;
  }
  if (!(*r.value == m)) {
    t5d_test::record_failure(__FILE__, __LINE__, where + ": " + text + " read as " + described(*r.value) + ", not " + described(m));
    return false;
  }
  return true;
}

// The long form of a move within one board: both boards written (the draft's grammar, A1).
std::string long_form(const Move& m) {
  const std::string b = fractal::write_board(m.from_timeline, m.from_half_turn);
  std::string s = b + t5d::square_name(m.from_square) + b + t5d::square_name(m.to_square);
  if (m.promotes()) s += t5d::letter_of(m.promotion);
  return s;
}

// ---- seeded games ------------------------------------------------------------------------------------

class SeededScorer final : public t5d::TurnScorer {
 public:
  explicit SeededScorer(std::uint64_t seed) : seed_(seed) {}
  double leave(int timeline) const override {
    return -static_cast<double>(mix(seed_ ^ static_cast<std::uint64_t>(timeline + 4096)) % 4);
  }
  double move(const Move& m, int timeline) const override {
    std::uint64_t h = seed_;
    for (const int x : {m.from_timeline, m.from_half_turn, int{m.from_square}, m.to_timeline, m.to_half_turn, int{m.to_square}, timeline}) {
      h = mix(h ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)));
    }
    return static_cast<double>(h % 8);
  }

 private:
  std::uint64_t seed_;
};

struct Game {
  GameState start;
  std::vector<std::vector<Move>> turns;
  std::vector<GameState> turn_starts;  // turn_starts[k]: before turns[k]; one more at the end
};

// A game of up to `turns` turns from `start`: each turn one of the first four a seeded turn
// generator yields, replayed move by move and submitted under the engine's check ruling.
Game seeded_game(const GameState& start, std::uint64_t seed, int turns) {
  Game g{start, {}, {start}};
  GameState s = start;
  for (int t = 0; t < turns; ++t) {
    const SeededScorer scorer(seed * 1000 + static_cast<std::uint64_t>(t));
    t5d::TurnGenerator gen(s, scorer, t5d::TurnUnit::Successors, t5d::SearchBudget::nodes(200000));
    std::vector<t5d::GeneratedTurn> first;
    while (first.size() < 4) {
      std::optional<t5d::GeneratedTurn> x = gen.next();
      if (!x) break;
      first.push_back(std::move(*x));
    }
    if (first.empty()) break;
    const t5d::GeneratedTurn& pick = first[mix(seed + static_cast<std::uint64_t>(t)) % first.size()];
    for (const Move& m : pick.moves) s.apply(m);
    s.submit();
    CHECK(t5d::same_position(s, pick.result));
    g.turns.push_back(pick.moves);
    g.turn_starts.push_back(s);
  }
  return g;
}

// The one move of `s` that `text` names, its text written back the same.
std::optional<Move> the_move(const GameState& s, const std::string& text) {
  const ReadResult<Move> r = fractal::read_move(s, text);
  if (!r.ok()) {
    t5d_test::record_failure(__FILE__, __LINE__, text + ": " + r.error);
    return std::nullopt;
  }
  CHECK_EQ(fractal::write_move(*r.value), text);
  return r.value;
}

}  // namespace

// ==== 1. The draft's examples and spec 11's ==========================================================

TEST(notation_draft_and_spec_examples_read_and_written_back) {
  const GameState start = t5d::variant_start(variant_named("Standard - Turn Zero"));
  int read = 0;
  // The draft's examples: White's first moves of its session, and Black's reply after White's.
  for (const char* text : {"(0T1)e2e3", "(0T1)g1f3"}) {
    const ReadResult<Move> m = fractal::read_move(start, text);
    REQUIRE(m.ok());
    const std::string back = fractal::write_move(*m.value);
    CHECK_EQ(back, std::string(text));
    if (back == text) ++read;  // counted when the move read is written back as the text it came from
  }
  GameState after = start;
  after.apply(*fractal::read_move(start, "(0T1)e2e3").value);
  after.submit();
  const ReadResult<Move> reply = fractal::read_move(after, "(0T1)g8f6");
  REQUIRE(reply.ok());
  CHECK(reply.value->piece == t5d::Piece(PieceKind::Knight, t5d::Colour::Black));
  CHECK_EQ(reply.value->from_half_turn, 3);  // the Black half of turn 1
  CHECK_EQ(fractal::write_move(*reply.value), std::string("(0T1)g8f6"));
  if (reply.value->piece == t5d::Piece(PieceKind::Knight, t5d::Colour::Black) && reply.value->from_half_turn == 3 &&
      fractal::write_move(*reply.value) == "(0T1)g8f6") {
    ++read;
  }

  // Spec 11's jump, as text: both boards written, and written back from the move it names.
  const ReadResult<ParsedMove> jump = fractal::parse_move("(0T1)e2(1T0)e2");
  REQUIRE(jump.ok());
  CHECK(jump.value->second_board);
  CHECK_EQ(jump.value->from_timeline, 0);
  CHECK_EQ(jump.value->from_turn, 1);
  CHECK_EQ(jump.value->to_timeline, 1);
  CHECK_EQ(jump.value->to_turn, 0);
  CHECK_EQ(jump.value->from_square, t5d::make_square(4, 1));
  CHECK_EQ(jump.value->to_square, t5d::make_square(4, 1));
  Move m;
  m.from_timeline = 0;
  m.from_half_turn = 2;
  m.to_timeline = 1;
  m.to_half_turn = 0;
  m.from_square = static_cast<std::int8_t>(t5d::make_square(4, 1));
  m.to_square = m.from_square;
  CHECK_EQ(fractal::write_move(m), std::string("(0T1)e2(1T0)e2"));
  // The writer on numbers of two digits and more: a jump between boards whose timelines and
  // turns have two digits (Black moves from the board of turn 30, White arrives at turn 11), and
  // a move within one board at turn 123 on timeline 45, written short.
  Move wide;
  wide.from_timeline = -12;
  wide.from_half_turn = 2 * 30 + 1;
  wide.to_timeline = 10;
  wide.to_half_turn = 2 * 11 + 1;
  wide.from_square = static_cast<std::int8_t>(t5d::make_square(0, 1));  // a2
  wide.to_square = static_cast<std::int8_t>(t5d::make_square(7, 7));    // h8
  CHECK_EQ(fractal::write_move(wide), std::string("(-12T30)a2(10T11)h8"));
  Move deep;
  deep.from_timeline = 45;
  deep.from_half_turn = 2 * 123;
  deep.to_timeline = 45;
  deep.to_half_turn = 2 * 123;
  deep.from_square = static_cast<std::int8_t>(t5d::make_square(4, 1));  // e2
  deep.to_square = static_cast<std::int8_t>(t5d::make_square(4, 3));    // e4
  CHECK_EQ(fractal::write_move(deep), std::string("(45T123)e2e4"));
  // Read leniently, never written: '+' on a positive timeline, and the long form of a move
  // within one board (choices A2 and A1).
  const ReadResult<ParsedMove> plus = fractal::parse_move("(+1T3)a2(-12T30)h8");
  REQUIRE(plus.ok());
  CHECK_EQ(plus.value->from_timeline, 1);
  CHECK_EQ(plus.value->from_turn, 3);
  CHECK_EQ(plus.value->to_timeline, -12);
  CHECK_EQ(plus.value->to_turn, 30);
  CHECK(!plus.value->promotion.has_value());
  const ReadResult<Move> long_e3 = fractal::read_move(start, "(0T1)e2(0T1)e3");
  REQUIRE(long_e3.ok());
  CHECK_EQ(fractal::write_move(*long_e3.value), std::string("(0T1)e2e3"));

  // The draft's session sends White's and Black's moves with no `submit` between them: refused
  // at Black's move, token 3, and read once the `submit` is put in.
  const std::string missing = refusal("startpos moves (0T1)e2e3 (0T1)g8f6 submit");
  const ReadResult<GamePosition> strict = fractal::parse_position("startpos moves (0T1)e2e3 (0T1)g8f6 submit");
  CHECK_EQ(strict.token, std::size_t{3});
  CHECK(contains(missing, "token 3, \"(0T1)g8f6\""));
  CHECK(contains(missing, "White is to move"));
  CHECK(contains(missing, "is a `submit` missing?"));
  const std::optional<GamePosition> full = position("startpos moves (0T1)e2e3 submit (0T1)g8f6 submit");
  REQUIRE(full.has_value());
  CHECK_EQ(full->turns.size(), std::size_t{2});
  CHECK(full->partial.empty());
  CHECK(full->state.to_move() == t5d::Colour::White);
  CHECK_EQ(fractal::write_position(*full), std::string("startpos moves (0T1)e2e3 submit (0T1)g8f6 submit"));
  std::printf("  %d of the draft's moves read and written back; spec 11's jump as text; the session refused at token 3\n", read);
  CHECK_EQ(read, 3);
}

// ==== 2. Every move of every state ==================================================================

TEST(notation_every_generated_move_round_trips_on_seeded_games_of_every_set_up) {
  std::size_t states = 0;
  std::size_t moves = 0;
  std::size_t long_forms = 0;
  std::size_t jumps = 0;
  std::size_t branching = 0;
  std::size_t set_ups = 0;
  t5d::MoveList list;
  for (const t5d::Variant& v : t5d::variants()) {
    ++set_ups;
    const Game g = seeded_game(t5d::variant_start(v), 31 + set_ups, 6);
    for (std::size_t k = 0; k < g.turns.size(); ++k) {
      GameState s = g.turn_starts[k];
      for (std::size_t j = 0; j <= g.turns[k].size(); ++j) {
        ++states;
        const std::string where = std::string(v.name) + ", turn " + std::to_string(k) + ", move " + std::to_string(j);
        t5d::generate_moves(s, list);
        std::set<std::string> texts;
        for (const Move& m : list) {
          const std::string text = fractal::write_move(m);
          if (!texts.insert(text).second) t5d_test::record_failure(__FILE__, __LINE__, where + ": two moves write " + text);
          if (text.find('+') != std::string::npos) t5d_test::record_failure(__FILE__, __LINE__, where + ": '+' written: " + text);
          if (reads_as(s, text, m, where)) ++moves;
          const ReadResult<ParsedMove> p = fractal::parse_move(text);
          CHECK(p.ok() && p.value->second_board == m.jump());
          if (m.physical()) {
            if (reads_as(s, long_form(m), m, where)) ++long_forms;
          } else {
            ++jumps;
            if (m.branching()) ++branching;
          }
        }
        if (j < g.turns[k].size()) s.apply(g.turns[k][j]);
      }
    }
  }
  std::printf("  %zu set-ups, %zu states (mid-turn included): %zu moves read back from their text, %zu in the long form too; "
              "%zu jumps, %zu branching\n",
              set_ups, states, moves, long_forms, jumps, branching);
  CHECK_EQ(set_ups, std::size_t{16});
  CHECK(moves > 10000);
  CHECK(long_forms > 0 && jumps > 0 && branching > 0);
}

// ==== 3. Special moves ===============================================================================

TEST(notation_special_moves_by_positions_built_for_them) {
  int checked = 0;
  // Castling (S1): the king's two-square move, on both sides, for both colours.
  {
    const std::optional<GamePosition> p = position("fen [r*3k*2r*/8/8/8/8/8/8/R*3K*2R*:0:1:w]");
    REQUIRE(p.has_value());
    for (const auto& [text, rook] : {std::pair{"(0T1)e1g1", "h1"}, std::pair{"(0T1)e1c1", "a1"}}) {
      const std::optional<Move> m = the_move(p->state, text);
      REQUIRE(m.has_value());
      CHECK(m->castle());
      CHECK_EQ(t5d::square_name(m->aux_square), std::string(rook));
      if (m->castle() && t5d::square_name(m->aux_square) == rook) ++checked;
    }
    const std::optional<GamePosition> b = position("fen [r*3k*2r*/8/8/8/8/8/8/R*3K*2R*:0:1:w] moves (0T1)a1a2 submit");
    REQUIRE(b.has_value());
    for (const auto& [text, rook] : {std::pair{"(0T1)e8g8", "h8"}, std::pair{"(0T1)e8c8", "a8"}}) {
      const std::optional<Move> m = the_move(b->state, text);
      REQUIRE(m.has_value());
      CHECK(m->castle());
      CHECK_EQ(t5d::square_name(m->aux_square), std::string(rook));
      if (m->castle() && t5d::square_name(m->aux_square) == rook) ++checked;
    }
  }
  // A double step, and en passant (S7): Black's d7-d5 beside White's pawn on e5, then exd6.
  {
    const std::optional<GamePosition> p = position("fen [4k3/3p*4/8/4P3/8/8/8/4K3:0:1:b] moves (0T1)d7d5 submit (0T2)e5d6");
    REQUIRE(p.has_value());
    REQUIRE_EQ(p->turns.size(), std::size_t{1});
    REQUIRE_EQ(p->partial.size(), std::size_t{1});
    CHECK(p->turns[0][0].double_step());
    if (p->turns[0][0].double_step()) ++checked;
    const Move& ep = p->partial[0];
    CHECK(ep.en_passant() && ep.capture());
    CHECK_EQ(t5d::square_name(ep.aux_square), std::string("d5"));
    CHECK_EQ(fractal::write_move(ep), std::string("(0T2)e5d6"));
    if (ep.en_passant() && ep.capture() && t5d::square_name(ep.aux_square) == "d5") ++checked;
    CHECK_EQ(fractal::write_position(*p), std::string("odd fen [4k3/3p*4/8/4P3/8/8/8/4K3:0:1:b] moves (0T1)d7d5 submit (0T2)e5d6"));
    const std::optional<GamePosition> start = position("startpos");
    REQUIRE(start.has_value());
    const std::optional<Move> e4 = the_move(start->state, "(0T1)e2e4");
    CHECK(e4.has_value() && e4->double_step());
  }
  // Promotion (S8) to every kind the rules allow, quiet and capturing; either case read.
  {
    t5d::RuleOptions every;
    every.promotions = t5d::PromotionSet::of({});
    for (const PieceKind k : t5d::PromotionSet::kOrder) every.promotions.insert(k);
    const std::optional<GamePosition> p = position("fen [r6k/1P6/8/8/8/8/8/K7:0:1:w]", every);
    REQUIRE(p.has_value());
    for (const PieceKind k : t5d::PromotionSet::kOrder) {
      const char letter = t5d::letter_of(k);
      for (const char* to : {"b8", "a8"}) {
        const std::string text = std::string("(0T1)b7") + to + letter;
        const std::optional<Move> m = the_move(p->state, text);
        REQUIRE(m.has_value());
        CHECK(m->promotes() && m->promotion == k);
        CHECK_EQ(m->capture(), std::string(to) == "a8");
        const std::string lower = text.substr(0, text.size() - 1) + static_cast<char>(letter - 'A' + 'a');
        const bool lower_read = reads_as(p->state, lower, *m, "lower case");
        if (m->promotes() && m->promotion == k && m->capture() == (std::string(to) == "a8") && lower_read) ++checked;
      }
    }
    const std::optional<Move> bare = the_move(p->state, "(0T1)b7b8Q");
    REQUIRE(bare.has_value());
    CHECK(reads_as(p->state, "(0T1)b7b8", *bare, "no letter is a queen"));
  }
  // A jump back in time that branches (J3, J5): the knight from (0T2)f3 to (0T1)h3.
  {
    const std::optional<GamePosition> p = position("startpos moves (0T1)g1f3 submit (0T1)g8f6 submit");
    REQUIRE(p.has_value());
    const std::optional<Move> m = the_move(p->state, "(0T2)f3(0T1)h3");
    REQUIRE(m.has_value());
    CHECK(m->branching() && m->to_timeline == 0 && m->to_half_turn == 2);
    GameState after = p->state;
    after.apply(*m);
    CHECK_EQ(after.multiverse().max_timeline(), 1);  // White's first timeline, +1 (L7)
    if (m->branching() && m->to_timeline == 0 && m->to_half_turn == 2 && after.multiverse().max_timeline() == 1) ++checked;
  }
  // A jump between two playable boards (J4), and the same jump after its destination was played
  // in the turn, which branches (J6): the same text, and the order of the tokens decides.
  {
    const std::string two = fractal::write_position(fractal::start_of(variant_named("Standard - Two Timelines")), {});
    const std::optional<GamePosition> first = position(two + " moves (0T1)g1(-1T1)g3");
    const std::optional<GamePosition> second = position(two + " moves (-1T1)e2e4 (0T1)g1(-1T1)g3");
    REQUIRE(first.has_value() && second.has_value());
    const Move& a = first->partial.back();
    const Move& b = second->partial.back();
    CHECK(a.jump() && !a.branching());
    CHECK(b.jump() && b.branching());
    CHECK_EQ(fractal::write_move(a), fractal::write_move(b));
    CHECK_EQ(fractal::write_move(a), std::string("(0T1)g1(-1T1)g3"));
    CHECK_EQ(first->state.multiverse().timeline_count(), 2);
    CHECK_EQ(second->state.multiverse().timeline_count(), 3);
    if (a.jump() && !a.branching() && first->state.multiverse().timeline_count() == 2) ++checked;
    if (b.jump() && b.branching() && second->state.multiverse().timeline_count() == 3) ++checked;
  }
  std::printf("  %d special moves read from positions built for them and written back\n", checked);
  CHECK_EQ(checked, 4 + 2 + 20 + 1 + 2);
}

// ==== 4. Even starts ====================================================================================

TEST(notation_even_start_timelines_and_blocks) {
  const t5d::Variant& two = variant_named("Standard - Two Timelines");
  const std::string start = fractal::write_position(fractal::start_of(two), {});
  CHECK(contains(start, ":-1:1:w]") && contains(start, ":0:1:w]"));
  // -0 and +0 are written -1 and 0.
  const GameState s = t5d::variant_start(two);
  t5d::MoveList list;
  t5d::generate_moves(s, list);
  int minus_zero = 0;
  int plus_zero = 0;
  for (const Move& m : list) {
    const std::string text = fractal::write_move(m);
    if (m.from_timeline == -1) {
      CHECK_EQ(t5d::timeline_label_string(m.from_timeline, true), std::string("-0"));
      CHECK(text.starts_with("(-1T1)"));
      ++minus_zero;
    } else {
      CHECK_EQ(t5d::timeline_label_string(m.from_timeline, true), std::string("+0"));
      CHECK(text.starts_with("(0T1)"));
      ++plus_zero;
    }
  }
  // Black's first timeline, label -1, is p = -2 and written -2.
  const std::optional<GamePosition> p =
      position(start + " moves (-1T1)e2e4 (0T1)e2e4 submit (0T1)e7e6 (-1T1)g8(0T1)g6 submit");
  REQUIRE(p.has_value());
  // A turn is its moves without `submit`; a line closes every turn with it.
  REQUIRE_EQ(p->turns.size(), std::size_t{2});
  CHECK_EQ(fractal::write_turn(p->turns[0]), std::string("(-1T1)e2e4 (0T1)e2e4"));
  CHECK_EQ(fractal::write_line(p->turns), std::string("(-1T1)e2e4 (0T1)e2e4 submit (0T1)e7e6 (-1T1)g8(0T1)g6 submit"));
  const t5d::Multiverse& mv = p->state.multiverse();
  REQUIRE_EQ(mv.min_timeline(), -2);
  CHECK(mv.timeline(-2)->creator() == t5d::Colour::Black);
  CHECK_EQ(t5d::timeline_label_string(-2, true), std::string("-1"));
  t5d::generate_moves(p->state, list);
  int on_new = 0;
  for (const Move& m : list) {
    if (m.from_timeline != -2) continue;
    CHECK(fractal::write_move(m).starts_with("(-2T2)"));
    CHECK(reads_as(p->state, fractal::write_move(m), m, "Black's new timeline"));
    ++on_new;
  }
  // The blocks' labels: the draft's integer to the engine's label and back, for each even set-up.
  int blocks = 0;
  int even_set_ups = 0;
  for (const t5d::Variant& v : t5d::variants()) {
    if (v.parity != t5d::Parity::Even) continue;
    ++even_set_ups;
    const PositionStart st = fractal::start_of(v);
    REQUIRE_EQ(st.blocks.size(), v.boards.size());
    for (std::size_t k = 0; k < st.blocks.size(); ++k) {
      const ReadResult<std::string> e = fractal::engine_board_string(st.blocks[k], true);
      REQUIRE(e.ok());
      CHECK_EQ(*e.value, std::string(v.boards[k]));
      ++blocks;
    }
    CHECK(st.blocks.front().find(":-1:") != std::string::npos);
    CHECK(st.blocks.back().find(":0:") != std::string::npos);
    const std::optional<GamePosition> back = position(fractal::write_position(st, {}));
    REQUIRE(back.has_value());
    CHECK(back->initial == t5d::variant_start(v));
    CHECK(back->start.variant == &v);
  }
  const ReadResult<std::string> minus_one = fractal::engine_board_string("[8/8/8/8/8/8/8/8:-2:1:w]", true);
  CHECK(minus_one.ok() && *minus_one.value == "[8/8/8/8/8/8/8/8:-1:1:w]");
  const ReadResult<std::string> odd = fractal::engine_board_string("[8/8/8/8/8/8/8/8:-2:1:w]", false);
  CHECK(odd.ok() && *odd.value == "[8/8/8/8/8/8/8/8:-2:1:w]");
  std::printf("  %d moves on -0 written -1, %d on +0 written 0; %d on Black's first timeline written -2; %d blocks of %d even "
              "set-ups\n",
              minus_zero, plus_zero, on_new, blocks, even_set_ups);
  CHECK(minus_zero > 0 && plus_zero > 0 && on_new > 0);
  CHECK_EQ(even_set_ups, 4);
}

// ==== 5. position =========================================================================================

TEST(notation_position_starts_set_ups_games_and_partial_turns) {
  const t5d::Variant& turn_zero = variant_named("Standard - Turn Zero");
  const GameState tz = t5d::variant_start(turn_zero);
  for (const char* text : {"startpos", "", "moves", "startpos moves", " \t startpos\t"}) {
    const std::optional<GamePosition> p = position(text);
    REQUIRE(p.has_value());
    CHECK(p->state == tz && p->turn_start == tz && p->start.startpos());
    CHECK_EQ(fractal::write_position(*p), std::string("startpos"));
  }
  // Standard - Turn Zero's boards sent as a fen start (the loop below writes it as `startpos`, so
  // this is the one set-up it never reads as boards): read as Turn Zero under its rules, the same
  // position `startpos` gives, and written back as `startpos`.
  {
    std::string boards = "odd fen ";
    for (const std::string& b : fractal::start_of(turn_zero).blocks) boards += b;
    const std::optional<GamePosition> as_fen = position(boards);
    const std::optional<GamePosition> as_word = position("startpos");
    REQUIRE(as_fen.has_value() && as_word.has_value());
    CHECK(as_fen->start.variant == &turn_zero);
    CHECK(as_fen->start.startpos());
    CHECK(t5d::same_position(as_fen->initial, as_word->initial));
    CHECK(as_fen->initial.zobrist() == as_word->initial.zobrist());
    CHECK(as_fen->initial == tz);
    CHECK_EQ(fractal::write_position(*as_fen), std::string("startpos"));
  }
  int set_ups = 0;
  int games = 0;
  std::size_t turns = 0;
  std::size_t partial = 0;
  for (const t5d::Variant& v : t5d::variants()) {
    ++set_ups;
    const GameState vs = t5d::variant_start(v);
    const PositionStart st = fractal::start_of(v);
    const std::string text = fractal::write_position(st, {});
    if (&v == &turn_zero) {
      CHECK_EQ(text, std::string("startpos"));
    } else {
      const std::string head = (v.size == t5d::BoardSize{} ? std::string() : "size " + t5d::to_string(v.size) + " ") +
                               (v.parity == t5d::Parity::Even ? "even fen [" : "odd fen [");
      CHECK(text.starts_with(head));
    }
    const std::optional<GamePosition> p = position(text);
    REQUIRE(p.has_value());
    CHECK(p->initial == vs);  // the same boards under the set-up's own rules
    CHECK(p->start.variant == &v);
    CHECK(p->initial.rules().family == v.family);

    // A seeded game, every turn submitted, then the first moves of one more turn left open.
    const Game g = seeded_game(vs, 700 + static_cast<std::uint64_t>(set_ups), 7);
    if (g.turns.size() < 2) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(v.name) + ": the seeded game is too short");
      continue;
    }
    const std::vector<std::vector<Move>> closed(g.turns.begin(), g.turns.end() - 1);
    const std::vector<Move>& last = g.turns.back();
    const std::vector<Move> open(last.begin(), last.begin() + static_cast<std::ptrdiff_t>((last.size() + 1) / 2));
    const std::string game = fractal::write_position(st, closed, open);
    const std::optional<GamePosition> q = position(game);
    REQUIRE(q.has_value());
    GameState expect = g.turn_starts[g.turns.size() - 1];
    CHECK(q->turn_start == expect);
    for (const Move& m : open) expect.apply(m);
    CHECK(q->state == expect);
    CHECK(q->turns == closed);
    CHECK(q->partial == open);
    CHECK_EQ(fractal::write_position(*q), game);
    // The whole game, the last turn closed.
    const std::optional<GamePosition> w = position(fractal::write_position(st, g.turns));
    REQUIRE(w.has_value());
    CHECK(w->turn_start == g.turn_starts.back() && w->state == g.turn_starts.back() && w->partial.empty());
    CHECK(t5d::same_position(w->turn_start, g.turn_starts.back()));
    ++games;
    turns += g.turns.size();
    partial += open.size();
  }
  // A start that is no set-up: the default rules, and its text written back the same.
  const std::string custom = "size 4x4 odd fen [k3/4/4/K3:0:1:w]";
  const std::optional<GamePosition> c = position(custom);
  REQUIRE(c.has_value());
  CHECK(c->start.variant == nullptr);
  CHECK(c->initial.rules() == t5d::RuleOptions{});
  CHECK_EQ(fractal::write_position(*c), custom);
  // Blocks may be separated by spaces, and the size inferred from them.
  const std::optional<GamePosition> spaced = position("even fen [k*bnr*/p*p*p*p*/4/4:-1:1:w]\t [4/4/P*P*P*P*/K*BNR*:0:1:w] moves");
  REQUIRE(spaced.has_value());
  CHECK(spaced->start.variant == t5d::find_variant("Misc - Timeline Tactician"));
  std::printf("  %d set-ups read back as fen starts under their own rules; %d games of %zu turns read back, and %zu moves of "
              "turns left open\n",
              set_ups, games, turns, partial);
  CHECK_EQ(set_ups, 16);
  CHECK_EQ(games, 16);
  CHECK(partial > 0);
}

// ==== 6. Refusals =========================================================================================

TEST(notation_refusals_each_with_its_message) {
  struct Bad {
    std::string_view token;
    const char* says;
  };
  const Bad kBad[] = {
      {"", "an empty token"},
      {"0T1)e2e3", "expected '(' to open a board"},
      {"(0T1e2e3", "expected ')' to close a board"},
      {"(0 T1)e2e3", "expected 'T' after the timeline"},
      {"(0t1)e2e3", "expected 'T' after the timeline"},
      {"(T1)e2e3", "expected the timeline's digits"},
      {"(0T)e2e3", "expected the turn's digits"},
      {"(-0T1)e2e3", "\"-0\" is not an integer of the wire"},
      {"(+0T1)e2e3", "\"+0\" is not an integer of the wire"},
      {"(01T1)e2e3", "the timeline has a leading zero"},
      {"(0T01)e2e3", "the turn has a leading zero"},
      {"(0T-1)e2e3", "the turn is an unsigned integer"},
      {"(0T+1)e2e3", "the turn is an unsigned integer"},
      {"(--1T1)e2e3", "expected the timeline's digits"},
      {"(0T1)i2e3", "expected a file from 'a' to 'h'"},
      {"(0T1)E2e3", "expected a file from 'a' to 'h'"},
      {"(0T1)e9e3", "expected a rank from '1' to '8'"},
      {"(0T1)e0e3", "expected a rank from '1' to '8'"},
      {"(0T1)e2e", "expected a rank from '1' to '8', found the end"},
      {"(0T1)e2", "expected a file from 'a' to 'h', found the end"},
      {"(0T1)", "expected a file from 'a' to 'h', found the end"},
      {"(0T1)e2e3x", "after the move"},
      {"(0T1)e2e3Q+", "after the promotion letter"},
      {"(0T1)e2e3QQ", "after the promotion letter"},
      {"(0T1)e2e3=Q", "after the move"},
      {"(0T1)e2e3X", "after the move"},
      {"(0T1)e2e3#", "after the move"},
      {"(0T1)e2(0T1)", "expected a file from 'a' to 'h', found the end"},
      {"(0T1)e2(0T1e3", "expected ')' to close a board"},
      {"(0T1)e2(0x1)e3", "expected 'T' after the timeline"},
      {"(0T1)e2(T1)e3", "expected the timeline's digits"},
      {"(0T1)e2(-0T1)e3", "\"-0\" is not an integer of the wire"},
      {"(99999999T1)e2e3", "the timeline is larger than"},
      {"(0T99999999)e2e3", "the turn is larger than"},
      {"(0T1)e2e3 ", "after the move"},
      {"e2e4", "expected '(' to open a board"},
      {"Ng1f3", "expected '(' to open a board"},
      {"(0T1)Ng1f3", "expected a file from 'a' to 'h'"},
      {"(L0T1)e2e3", "expected the timeline's digits"},
      {"(0T1)e2>(0T1)e3", "expected a file from 'a' to 'h'"},
      {"(0T1)e2e3\t", "after the move"},
      {"submit2", "expected '(' to open a board"},
      {"(0T1)e2e3q1", "after the promotion letter"},
      {"(0T1)e2e3z", "after the move"},
      {"((0T1)e2e3", "expected the timeline's digits"},
      {"(0T1))e2e3", "expected a file from 'a' to 'h'"},
      // A NUL byte inside the token is a character, not the end: quoted, and the end not named.
      {std::string_view("(0T1)e2\0e3", 10), "expected a file from 'a' to 'h', found \"\\x00\""},
  };
  int tokens = 0;
  for (const Bad& b : kBad) {
    const ReadResult<ParsedMove> r = fractal::parse_move(b.token);
    if (r.ok()) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(b.token) + ": read, where it should be refused");
      continue;
    }
    if (!contains(r.error, b.says) || !contains(r.error, "move \"")) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(b.token) + ": the message \"" + r.error + "\" lacks \"" + b.says + "\"");
    }
    // The end is named exactly where the token ends: a row that does not say "the end" is not
    // answered with it (a NUL byte read as the end was the fault).
    if (contains(r.error, "the end") != contains(b.says, "the end")) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(b.token) + ": the message \"" + r.error + "\" and \"" + b.says +
                                                       "\" disagree on naming the end");
    }
    ++tokens;
  }

  // Moves that are no move of the state, and promotion letters.
  struct Refused {
    const char* arguments;
    std::size_t token;
    const char* says;
  };
  const Refused kGames[] = {
      {"startpos moves (0T1)e2e5", 2, "White has no move from (0T1)e2 to (0T1)e5"},
      {"startpos moves (0T1)e3e4", 2, "White has no move from (0T1)e3"},
      {"startpos moves (5T1)e2e3", 2, "there is no timeline 5"},
      {"startpos moves (0T2)e2e3", 2, "(0T2) is not a playable board of White's"},
      {"startpos moves (0T1)e2e3Q", 2, "a promotion letter on a move that does not promote"},
      {"fen [r6k/1P6/8/8/8/8/8/K7:0:1:w] moves (0T1)b7b8N", 3, "the rules allow no promotion to N; allowed: Q"},
      {"fen [r6k/1P6/8/8/8/8/8/K7:0:1:w] moves (0T1)b7a8P", 3, "the rules allow no promotion to P"},
      {"startpos moves submit", 2, "the turn's obligations are unmet: White must still move on (0T1)"},
      {"startpos moves (0T1)e2e3 submit submit", 4, "Black must still move on (0T1)"},
      {"fen [4r2k/8/8/8/8/8/4R3/4K3:0:1:w] moves (0T1)e2d2 submit", 4, "leaves a royal piece of White's capturable"},
      {"startpos moves (0T1)e2e3 (0T1)d2d3", 3, "(0T1) is not a playable board of White's"},
      {"startpos moves (0T1)e2e3 submit (0T1)g8f6 submit (0T1)g1f3", 6, "(0T1) is not a playable board of White's"},
      {"startpos (0T1)e2e3", 1, "expected `moves` or the end"},
      {"startpos fen", 1, "expected `moves` or the end"},
      {"position startpos", 0, "expected startpos, size, odd, even, fen or moves"},
      {"Startpos", 0, "expected startpos, size, odd, even, fen or moves"},
      {"size 9x9 fen [8/8/8/8/8/8/8/8:0:1:w]", 1, "not a board size"},
      {"size 8by8 fen [8/8/8/8/8/8/8/8:0:1:w]", 1, "not a board size"},
      {"size", 1, "`size` wants WxH"},
      {"size 8x8 odd", 3, "expected `fen`"},
      {"odd [8/8/8/8/8/8/8/8:0:1:w]", 1, "expected `fen`"},
      {"even odd fen [8/8/8/8/8/8/8/8:0:1:w]", 1, "expected `fen`"},
      {"fen", 0, "`fen` gives no 5DFEN block"},
      {"fen moves", 0, "`fen` gives no 5DFEN block"},
      {"fen [8/8/8/8 /8/8/8/8:0:1:w]", 1, "not closed by ']'"},
      {"fen 8/8/8/8/8/8/8/8:0:1:w", 1, "a 5DFEN block starts with '['"},
      {"fen [8/8/8/8/8/8/8/K6k:0:1:w]x", 1, "a 5DFEN block starts with '['"},
      {"fen [[8/8/8/8/8/8/8/K6k:0:1:w]", 1, "not closed before the next '['"},
      {"fen [8/8/8/8/8/8/8/K6k:0:1]", 1, "four fields"},
      {"fen [8/8/8/8/8/8/8/K6k:-0:1:w]", 1, "\"-0\" is not an integer of the wire"},
      {"fen [8/8/8/8/8/8/8/K6k:+1x:1:w]", 1, "after the timeline"},
      {"fen [7/8/8/8/8/8/8/K6k:0:1:w]", 1, "5DFEN board string"},
      {"fen [8/8/8/8/8/8/8/K6Z:0:1:w]", 1, "5DFEN board string"},
      {"fen [8/8/8/8/8/8/8/K6k:0:1:g]", 1, "5DFEN board string"},
      {"fen [8/8/8/8/8/8/8/K6k:1:1:w]", 0, "the boards are no start"},
      {"fen [8/8/8/8/8/8/8/K6k:0:1:w][8/8/8/8/8/8/8/K6k:0:1:w]", 0, "the boards are no start"},
      {"even fen [8/8/8/8/8/8/8/K6k:0:1:w]", 1, "the boards are no start"},
  };
  int games = 0;
  for (const Refused& g : kGames) {
    const ReadResult<GamePosition> r = fractal::parse_position(g.arguments);
    if (r.ok()) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(g.arguments) + ": read, where it should be refused");
      continue;
    }
    if (!contains(r.error, g.says) || r.token != g.token || !contains(r.error, "token " + std::to_string(g.token))) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(g.arguments) + ": the message \"" + r.error + "\", token " +
                                                       std::to_string(r.token) + ", not \"" + g.says + "\" at token " +
                                                       std::to_string(g.token));
    }
    ++games;
  }

  // A promotion written with no letter under rules that allow no queen: refused at the move's
  // token with the reason, and the same move with the knight's letter read.
  {
    t5d::RuleOptions knights;
    knights.promotions = t5d::PromotionSet::of({PieceKind::Knight});
    const std::string head = "fen [r6k/1P6/8/8/8/8/8/K7:0:1:w] moves ";
    const ReadResult<GamePosition> bare = fractal::parse_position(head + "(0T1)b7b8", knights);
    if (bare.ok()) {
      t5d_test::record_failure(__FILE__, __LINE__, "a promotion with no letter was read where the rules allow no queen");
    } else {
      CHECK_EQ(bare.token, std::size_t{3});
      CHECK(contains(bare.error, "no letter was written"));
      CHECK(contains(bare.error, "allowed: N"));
      ++games;
    }
    const std::optional<GamePosition> lettered = position(head + "(0T1)b7b8N", knights);
    REQUIRE(lettered.has_value());
    REQUIRE_EQ(lettered->partial.size(), std::size_t{1});
    CHECK(lettered->partial[0].promotes() && lettered->partial[0].promotion == PieceKind::Knight);
  }
  std::printf("  %d malformed tokens and %d refused positions, each with its message\n", tokens, games);
  CHECK(tokens >= 40);
  CHECK_EQ(tokens, static_cast<int>(sizeof kBad / sizeof kBad[0]));
  CHECK_EQ(games, static_cast<int>(sizeof kGames / sizeof kGames[0]) + 1);
}

// ==== 7. No input throws ==================================================================================

TEST(notation_no_input_throws) {
  constexpr std::string_view kAlphabet = "()T0123456789-+abcdefghiQRBNKPYqrnkxz []:/*wsubmitovenfz\t";
  t5d_test::Rng rng(20261204);
  // Every fourth character drawn, the random strings' and the damages' alike, is any of the 256
  // byte values (NUL, CR, LF and 0x80 to 0xFF included), the rest the grammar's alphabet. The
  // byte goes through unsigned char, so the strings are the same where char is signed (x86) and
  // where it is unsigned (ARM).
  std::size_t drawn = 0;
  auto next_char = [&] {
    ++drawn;
    if (drawn % 4 == 0) return static_cast<char>(static_cast<unsigned char>(rng.below(256)));
    return kAlphabet[static_cast<std::size_t>(rng.below(static_cast<int>(kAlphabet.size())))];
  };
  std::size_t thrown = 0;
  std::size_t values = 0;
  std::size_t errors = 0;
  std::size_t with_nul = 0;
  std::size_t with_high = 0;
  auto run = [&](const std::string& text) {
    bool nul = false;
    bool high = false;
    for (const char c : text) {
      nul = nul || c == '\0';
      high = high || static_cast<unsigned char>(c) >= 0x80;
    }
    if (nul) ++with_nul;
    if (high) ++with_high;
    try {
      const ReadResult<ParsedMove> m = fractal::parse_move(text);
      (m.ok() ? values : errors) += 1;
      if (m.ok() == !m.error.empty()) ++thrown;  // exactly one of a value and an error
      const ReadResult<GamePosition> p = fractal::parse_position(text);
      (p.ok() ? values : errors) += 1;
      if (p.ok() == !p.error.empty()) ++thrown;
    } catch (...) {
      ++thrown;
      t5d_test::record_failure(__FILE__, __LINE__, "threw on " + text);
    }
  };
  for (int i = 0; i < 20000; ++i) {
    std::string text;
    const int length = rng.below(41);
    for (int k = 0; k < length; ++k) text += next_char();
    run(text);
  }
  const std::size_t random_values = values;

  // Valid commands, each damaged by one character replaced, inserted or removed.
  std::vector<std::string> valid;
  int seed = 0;
  for (const char* name : {"Standard - Turn Zero", "Standard - Two Timelines", "Very Small", "Misc - Timeline Battleground"}) {
    const t5d::Variant& v = variant_named(name);
    const Game g = seeded_game(t5d::variant_start(v), 9000 + static_cast<std::uint64_t>(++seed), 5);
    const std::vector<Move> open = g.turns.empty() ? std::vector<Move>{} : std::vector<Move>{g.turns.back().front()};
    const std::vector<std::vector<Move>> closed(g.turns.begin(), g.turns.empty() ? g.turns.begin() : g.turns.end() - 1);
    valid.push_back(fractal::write_position(fractal::start_of(v), closed, open));
    valid.push_back(fractal::write_position(fractal::start_of(v), g.turns));
  }
  valid.push_back("fen [r*3k*2r*/8/8/8/8/8/8/R*3K*2R*:0:1:w] moves (0T1)e1g1 submit (0T1)e8c8");
  for (const std::string& v : valid) REQUIRE(fractal::parse_position(v).ok());
  std::size_t damaged_values = values;
  for (int i = 0; i < 20000; ++i) {
    std::string text = valid[static_cast<std::size_t>(i) % valid.size()];
    const std::size_t at = static_cast<std::size_t>(rng.below(static_cast<int>(text.size())));
    switch (rng.below(3)) {
      case 0: text[at] = next_char(); break;
      case 1: text.insert(at, 1, next_char()); break;
      default: text.erase(at, 1); break;
    }
    run(text);
  }
  damaged_values = values - damaged_values;
  std::printf("  40,000 strings through parse_move and parse_position: %zu values, %zu errors, %zu thrown; %zu values from the "
              "damaged commands; %zu strings hold a NUL byte and %zu a byte from 0x80 up\n",
              values, errors, thrown, damaged_values, with_nul, with_high);
  CHECK_EQ(thrown, std::size_t{0});
  CHECK(random_values > 0 && damaged_values > 0 && errors > 0);
  CHECK(with_nul > 0 && with_high > 0);
}

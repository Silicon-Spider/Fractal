// tests/test_tt.cpp - the tests of the transposition table and the packed sub-move
// (include/fractal/tt.hpp; docs/SPEC.md 6, NA2; 6.1 steps 1 and 10; ruling 3 of
// docs/gates/G1c-base-search.md).
//
// New code, written for Fractal from the spec's text and the rulebook. It reads the copied
// engine through its public headers, the random games of tests/relation_games.hpp and the
// positions of tests/search_reference.hpp; it implements no rule, and takes no position or
// test from any other implementation or engine.
//
// THE STATES the packing is held on: the search's 82 positions (tests/search_reference.hpp),
// every turn start of the 27 random games of tests/relation_games.hpp (four gen-1 set-ups and
// five others, under the default rules and four alternatives, two of them with four promotion
// kinds), and, from each turn start, the states in the middle of a turn reached by playing
// up to three sub-moves the move generator gives, each on a board not yet played; and states
// built here so that every flag the move generator sets occurs: castling, en passant, a double
// step, promotions to several kinds, a branching jump, and a jump between two playable boards
// together with the same jump after its destination board was played in the turn.
//
// The cases, each isolated:
//  1. The packing (spec 6, NA2): every move of every state packs, matches itself, and unpacks
//     to itself; no two moves of one state share a word (the property the scheme rests on);
//     every flag occurs; the jump and its branching twin differ by the flag alone and each
//     unpacks only where it is a move.
//  2. A move out of range refuses to pack; the edges of each range pack.
//  3. Words that are not moves: 10,000 seeded random words and 10,000 packed moves with bits
//     flipped unpack to nothing or to a move the generator produces, never a throw; unpack
//     clears its scratch.
//  4. The table's fields round-trip at their extremes.
//  5. The check word: one word altered, words of two stores of one key or of two keys, a pair
//     whose plain XOR differences cancel, an entry probed under another key of its slot.
//  6. A cleared table misses every key, key 0 and the key a zero slot's check word names
//     included.
//  7. Replacement, generations and their wrap.
//  8. The form checks refuse; the table's size and bytes; the constructor refuses.
//  9. The tag: equal tags bind, another net or other value-shaping options are refused, and
//     clear() frees the table.
// 10. Mate scores re-based by ply, the kMaxPly edge, and through the table.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "mate_positions.hpp"
#include "relation_games.hpp"
#include "search_reference.hpp"
#include "t5d/board.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using namespace t5d;
using fractal::Bound;
using fractal::PackedMove;
using fractal::StoreResult;
using fractal::TableEntry;
using fractal::TableTag;
using fractal::TranspositionTable;
using fractal::Value;

namespace {

// ---- the states ------------------------------------------------------------------------------

struct Named {
  std::string name;
  GameState state;
};

// White's rook on a1 of timeline -1 (Black's first branch, its head at half-turn 2 with White
// to move) and White's king on h1 of timeline 0 (half-turn 2): both boards are White's
// playable boards in the present. The rook's step along the timelines onto a1 of 0 is a jump
// onto a playable board; once the king has moved on 0, the same step lands on a history board
// and branches (rulebook J6).
GameState jump_between_playable_boards() {
  using fractal_search_test::pc;
  constexpr Colour W = Colour::White;
  constexpr Colour B = Colour::Black;
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {fractal_test::board_of({{"h1", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}})},
                              std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 2, {fractal_test::board_of({{"a1", pc(PieceKind::Rook, W)}, {"e1", pc(PieceKind::King, W)}, {"e8", pc(PieceKind::King, B)}})},
                              B, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// A White pawn on b7 of one board, White to move, under rules with four promotion kinds: the
// pawn's promotions differ by their kind alone.
GameState promotion_position() {
  using fractal_search_test::pc;
  RuleOptions rules = fractal_test::numbered_rules(2);
  return fractal_test::single_line(
      2, {fractal_test::board_of({{"b7", pc(PieceKind::Pawn, Colour::White)}, {"e1", pc(PieceKind::King, Colour::White)}, {"h5", pc(PieceKind::King, Colour::Black)}})},
      rules);
}

std::vector<Named> hand_built_states() {
  std::vector<Named> out;
  out.push_back({"Standard, castling", fractal_test::standard_after({{"e2", "e4"}, {"e7", "e5"}, {"g1", "f3"}, {"b8", "c6"}, {"f1", "c4"}, {"g8", "f6"}})});
  out.push_back({"Standard, en passant", fractal_test::standard_after({{"e2", "e4"}, {"a7", "a6"}, {"e4", "e5"}, {"d7", "d5"}})});
  out.push_back({"Standard, a branching jump", fractal_test::standard_after({{"g1", "f3"}, {"g8", "f6"}})});
  out.push_back({"a promotion to four kinds", promotion_position()});
  GameState jump = jump_between_playable_boards();
  out.push_back({"a jump between playable boards", jump});
  fractal_test::play_on(jump, 0, "h1", "h2");
  out.push_back({"the same jump after its destination was played", jump});
  return out;
}

// The turn starts the packing is held on, and up to three mid-turn states from each.
const std::vector<Named>& states() {
  static const std::vector<Named> all = [] {
    std::vector<Named> starts;
    for (const fractal_search_test::Pos& p : fractal_search_test::positions()) starts.push_back({p.name, p.state});
    for (const fractal_test::Played& g : fractal_test::games()) {
      for (std::size_t t = 0; t < g.turn_starts.size(); ++t) starts.push_back({g.name + ", turn " + std::to_string(t), g.turn_starts[t]});
    }
    std::vector<Named> out = hand_built_states();
    MoveList moves;
    std::uint64_t seed = 1;
    for (const Named& n : starts) {
      out.push_back(n);
      // The middle of a turn: up to three sub-moves, each on a board not played before in the
      // turn (the generator's moves leave only from playable boards), chosen by a seeded hash.
      GameState s = n.state;
      for (int k = 0; k < 3; ++k) {
        generate_moves(s, moves);
        if (moves.empty()) break;
        const Move m = moves[fractal_search_test::mix(seed++) % moves.size()];
        try {
          s.apply(m);
        } catch (const std::exception&) {
          break;
        }
        out.push_back({n.name + ", after " + std::to_string(k + 1) + " sub-move(s)", s});
      }
    }
    return out;
  }();
  return all;
}

const Move* find_move(const MoveList& moves, int from_timeline, int from_square, int to_timeline, int to_half_turn, int to_square) {
  for (const Move& m : moves) {
    if (m.from_timeline == from_timeline && m.from_square == from_square && m.to_timeline == to_timeline && m.to_half_turn == to_half_turn &&
        m.to_square == to_square) {
      return &m;
    }
  }
  return nullptr;
}

// ---- entries ---------------------------------------------------------------------------------

PackedMove packed_word(std::uint64_t from_square, std::uint64_t to_square) {
  return PackedMove{1u | (from_square << 6) | (to_square << 12)};
}

TableEntry entry(Value v, Bound b, bool proven, int depth, std::vector<PackedMove> moves = {}, bool whole = false,
                 std::optional<Value> eval = std::nullopt) {
  TableEntry e;
  e.value = v;
  e.bound = b;
  e.proven = proven;
  e.depth = depth;
  e.static_eval = eval;
  e.whole = whole;
  e.moves_held = static_cast<int>(moves.size());
  for (std::size_t i = 0; i < moves.size(); ++i) e.moves[i] = moves[i];
  return e;
}

// What a probe returns for an entry stored at `generation`.
TableEntry as_stored(TableEntry e, std::uint8_t generation) {
  e.generation = generation;
  return e;
}

TableTag tag_of(const fractal::Net& net) {
  TableTag t;
  t.net = fractal::net_identity(net);
  t.candidate_limit = true;
  t.generator_nodes = 100000;
  t.generator_stored = 100000;
  t.detector_nodes = 100000;
  t.detector_stored = 100000;
  t.relation_scope = 0;
  return t;
}

}  // namespace

// ==== 1. The packing ===========================================================================

TEST(tt_every_move_packs_and_unpacks_to_itself_and_no_two_moves_of_a_state_share_a_word) {
  std::size_t moves_seen = 0;
  std::map<std::string, std::size_t> flags;
  MoveList moves;
  MoveList scratch;
  for (const Named& n : states()) {
    generate_moves(n.state, moves);
    std::map<std::uint64_t, std::size_t> by_word;
    for (std::size_t i = 0; i < moves.size(); ++i) {
      const Move& m = moves[i];
      const std::optional<PackedMove> p = fractal::pack(m);
      if (!p) {
        t5d_test::record_failure(__FILE__, __LINE__, n.name + ": " + to_string(m, n.state.multiverse().even()) + " does not pack");
        continue;
      }
      ++moves_seen;
      if (!p->holds() || !fractal::matches(*p, m)) t5d_test::record_failure(__FILE__, __LINE__, n.name + ": a packed move that does not match itself");
      const auto [it, fresh] = by_word.emplace(p->word, i);
      if (!fresh) {
        t5d_test::record_failure(__FILE__, __LINE__,
                                 n.name + ": " + to_string(m, n.state.multiverse().even()) + " and " +
                                     to_string(moves[it->second], n.state.multiverse().even()) + " share a word");
      }
      const std::optional<Move> back = fractal::unpack(*p, n.state, scratch);
      if (!back || !(*back == m)) {
        t5d_test::record_failure(__FILE__, __LINE__, n.name + ": " + to_string(m, n.state.multiverse().even()) + " does not unpack to itself");
      }
      if (m.castle()) ++flags["castling"];
      if (m.en_passant()) ++flags["en passant"];
      if (m.double_step()) ++flags["double step"];
      if (m.promotes()) ++flags["promotion"];
      if (m.promotes() && m.promotion != PieceKind::Queen) ++flags["promotion to another kind"];
      if (m.capture()) ++flags["capture"];
      if (m.branching()) ++flags["branching"];
      if (m.jump() && !m.branching()) ++flags["jump onto a playable board"];
    }
  }
  for (const char* f : {"castling", "en passant", "double step", "promotion", "promotion to another kind", "capture", "branching",
                        "jump onto a playable board"}) {
    if (flags[f] == 0) t5d_test::record_failure(__FILE__, __LINE__, std::string("no move with ") + f);
  }
  std::printf("  packing: %zu moves of %zu states, injective; castling %zu, en passant %zu, promotions %zu, branching %zu\n", moves_seen,
              states().size(), flags["castling"], flags["en passant"], flags["promotion"], flags["branching"]);
}

TEST(tt_a_jump_and_its_branching_twin_differ_by_the_flag_and_each_unpacks_only_where_it_is_a_move) {
  const GameState before = jump_between_playable_boards();
  GameState after = before;
  fractal_test::play_on(after, 0, "h1", "h2");
  MoveList a;
  MoveList b;
  generate_moves(before, a);
  generate_moves(after, b);
  const Move* onto = find_move(a, -1, fractal_test::sq("a1"), 0, 2, fractal_test::sq("a1"));
  const Move* branching = find_move(b, -1, fractal_test::sq("a1"), 0, 2, fractal_test::sq("a1"));
  REQUIRE(onto != nullptr);
  REQUIRE(branching != nullptr);
  CHECK(onto->jump() && !onto->branching());
  CHECK(branching->branching());
  const std::optional<PackedMove> p = fractal::pack(*onto);
  const std::optional<PackedMove> q = fractal::pack(*branching);
  REQUIRE(p.has_value() && q.has_value());
  CHECK_EQ(p->word ^ q->word, std::uint64_t{2});  // the branching flag alone
  MoveList scratch;
  CHECK(fractal::unpack(*p, before, scratch) == std::optional<Move>(*onto));
  CHECK(fractal::unpack(*q, after, scratch) == std::optional<Move>(*branching));
  CHECK(!fractal::unpack(*p, after, scratch).has_value());
  CHECK(!fractal::unpack(*q, before, scratch).has_value());
  // Its source is the rook's playable board in both: the board played on 0 is no source.
  CHECK(!fractal::unpack(fractal::pack(*find_move(a, 0, fractal_test::sq("h1"), 0, 2, fractal_test::sq("h2"))).value(), after, scratch));
}

// ==== 2. Ranges ================================================================================

TEST(tt_a_move_out_of_range_refuses_to_pack_and_the_edges_pack) {
  Move base;
  base.from_timeline = 0;
  base.from_half_turn = 2;
  base.to_timeline = 0;
  base.to_half_turn = 2;
  base.from_square = 8;
  base.to_square = 16;
  base.piece = Piece(PieceKind::Pawn, Colour::White);
  REQUIRE(fractal::pack(base).has_value());
  const auto refuses = [&](auto edit, const char* what) {
    Move m = base;
    edit(m);
    if (fractal::pack(m).has_value()) t5d_test::record_failure(__FILE__, __LINE__, std::string("packs: ") + what);
  };
  refuses([](Move& m) { m.from_square = -1; }, "source square -1");
  refuses([](Move& m) { m.from_square = 64; }, "source square 64");
  refuses([](Move& m) { m.to_square = kNoSquare; }, "no destination square");
  refuses([](Move& m) { m.to_square = 64; }, "destination square 64");
  refuses([](Move& m) { m.from_timeline = fractal::kPackedTimelineMax + 1; }, "source timeline above the range");
  refuses([](Move& m) { m.from_timeline = fractal::kPackedTimelineMin - 1; }, "source timeline below the range");
  refuses([](Move& m) { m.to_timeline = fractal::kPackedTimelineMax + 1; }, "destination timeline above the range");
  refuses([](Move& m) { m.to_timeline = fractal::kPackedTimelineMin - 1; }, "destination timeline below the range");
  refuses([](Move& m) { m.to_half_turn = fractal::kPackedHalfTurnMax + 1; }, "half-turn above the range");
  refuses([](Move& m) { m.to_half_turn = fractal::kPackedHalfTurnMin - 1; }, "half-turn below the range");
  refuses(
      [](Move& m) {
        m.flags = Move::kPromotion;
        m.promotion = static_cast<PieceKind>(kPieceKindCount);
      },
      "a promotion kind that is none");
  // The edges pack, and each field tells its moves apart.
  std::vector<Move> edges;
  for (const int tl : {fractal::kPackedTimelineMin, -1, 0, fractal::kPackedTimelineMax}) {
    for (const int ht : {fractal::kPackedHalfTurnMin, 0, 1, fractal::kPackedHalfTurnMax}) {
      for (const int s : {0, 63}) {
        Move m = base;
        m.from_timeline = tl;
        m.to_timeline = -tl - 1 < fractal::kPackedTimelineMin ? tl : -tl - 1;
        m.to_half_turn = ht;
        m.from_square = static_cast<std::int8_t>(s);
        m.to_square = static_cast<std::int8_t>(63 - s);
        edges.push_back(m);
      }
    }
  }
  for (int k = 0; k < kPieceKindCount; ++k) {
    Move m = base;
    m.flags = Move::kPromotion;
    m.promotion = static_cast<PieceKind>(k);
    edges.push_back(m);
  }
  Move branching = base;
  branching.flags = Move::kBranching;
  edges.push_back(branching);
  std::map<std::uint64_t, std::size_t> words;
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const std::optional<PackedMove> p = fractal::pack(edges[i]);
    REQUIRE(p.has_value());
    CHECK(fractal::matches(*p, edges[i]));
    if (!words.emplace(p->word, i).second) t5d_test::record_failure(__FILE__, __LINE__, "two edge moves share a word: " + std::to_string(i));
  }
  // Flags the packing does not keep do not change the word: they are read from the position.
  Move capture = base;
  capture.flags = Move::kCapture | Move::kDoubleStep;
  capture.captured = Piece(PieceKind::Knight, Colour::Black);
  capture.aux_square = 3;
  CHECK(fractal::pack(capture) == fractal::pack(base));
  std::printf("  ranges: 12 refusals, %zu edge moves packed apart\n", edges.size());
}

// ==== 3. Words that are not moves ================================================================

TEST(tt_random_words_unpack_to_nothing_or_to_a_generated_move_and_never_throw) {
  // Every 97th state: turn starts, the middle of turns, the hand-built ones.
  std::vector<const Named*> chosen;
  for (std::size_t i = 0; i < states().size(); i += 97) chosen.push_back(&states()[i]);
  for (std::size_t i = 0; i < 6; ++i) chosen.push_back(&states()[i]);
  // Real words from those states, to flip bits in.
  std::vector<std::pair<const Named*, PackedMove>> real;
  MoveList moves;
  for (const Named* n : chosen) {
    generate_moves(n->state, moves);
    for (std::size_t i = 0; i < moves.size(); i += 7) real.push_back({n, fractal::pack(moves[i]).value()});
  }
  REQUIRE(!real.empty());
  t5d_test::Rng rng(20261204);
  MoveList scratch;
  std::size_t moves_found = 0;
  std::size_t tried = 0;
  const auto try_word = [&](const Named& n, PackedMove p) {
    ++tried;
    try {
      const std::optional<Move> m = fractal::unpack(p, n.state, scratch);
      if (m) {
        ++moves_found;
        if (!fractal::matches(p, *m) || !is_pseudo_legal(n.state, *m)) {
          t5d_test::record_failure(__FILE__, __LINE__, n.name + ": word " + std::to_string(p.word) + " unpacks to a move the generator does not make");
        }
      }
    } catch (const std::exception& e) {
      t5d_test::record_failure(__FILE__, __LINE__, n.name + ": word " + std::to_string(p.word) + " throws: " + e.what());
    }
  };
  for (int i = 0; i < 10000; ++i) {
    const Named& n = *chosen[static_cast<std::size_t>(rng.below(static_cast<int>(chosen.size())))];
    try_word(n, PackedMove{rng.next() | (rng.chance(90) ? 1u : 0u)});
  }
  for (int i = 0; i < 10000; ++i) {
    const auto& [n, p] = real[static_cast<std::size_t>(rng.below(static_cast<int>(real.size())))];
    std::uint64_t w = p.word;
    const int flips = 1 + rng.below(2);
    for (int f = 0; f < flips; ++f) w ^= std::uint64_t{1} << rng.below(64);
    // Against the state it came from, and against another.
    try_word(*n, PackedMove{w});
    try_word(*chosen[static_cast<std::size_t>(rng.below(static_cast<int>(chosen.size())))], PackedMove{w});
  }
  CHECK(moves_found > 0);
  std::printf("  random words: %zu unpacked, %zu to a generated move, none threw\n", tried, moves_found);
}

TEST(tt_unpack_clears_its_scratch_and_reads_only_the_state_it_is_given) {
  const GameState s = fractal_search_test::start_of("Very Small");
  MoveList moves;
  generate_moves(s, moves);
  REQUIRE(!moves.empty());
  for (const Move& m : moves) {
    const PackedMove p = fractal::pack(m).value();
    // After the move is played and the turn submitted, its source square holds no piece of the
    // player to move: the word names nothing there, though the scratch held the very move.
    GameState other = s;
    other.apply(m);
    other.submit(CheckRuling::none());
    MoveList scratch = moves;
    CHECK(!fractal::unpack(p, other, scratch).has_value());
    CHECK(scratch.empty());
  }
  // A word that holds no move unpacks to nothing and leaves the scratch empty.
  MoveList scratch = moves;
  CHECK(!fractal::unpack(PackedMove{fractal::pack(moves.front()).value().word & ~std::uint64_t{1}}, s, scratch).has_value());
  CHECK(scratch.empty());
  // Unpacked, the scratch holds the moves of the one piece.
  const std::optional<Move> m = fractal::unpack(fractal::pack(moves.back()).value(), s, scratch);
  REQUIRE(m.has_value());
  for (const Move& x : scratch) CHECK(x.from_timeline == m->from_timeline && x.from_square == m->from_square);
}

// ==== 4. The table's fields =====================================================================

TEST(tt_every_field_round_trips_at_its_extremes) {
  TranspositionTable t(64);
  const std::vector<PackedMove> three = {packed_word(0, 63), packed_word(63, 0), PackedMove{~std::uint64_t{0}}};
  std::size_t stored = 0;
  std::uint64_t key = 1;
  for (const Value v : {-fractal::kMate, -fractal::kMateLeast, -fractal::kScoreClamp, -1, 0, 1, fractal::kScoreClamp, fractal::kMateLeast,
                        fractal::kMate}) {
    for (const Bound b : {Bound::None, Bound::Lower, Bound::Upper, Bound::Exact}) {
      for (const bool proven : {false, true}) {
        if (proven && b == Bound::None) continue;
        if (fractal::is_mate_score(v) && !proven) continue;
        for (const int depth : {0, 1, 254, 255}) {
          for (const std::optional<Value> eval : {std::optional<Value>(), std::optional<Value>(-fractal::kScoreClamp),
                                                  std::optional<Value>(0), std::optional<Value>(fractal::kScoreClamp)}) {
            for (int held = 0; held <= 3; ++held) {
              for (const bool whole : {false, true}) {
                if (whole && held == 0) continue;
                const TableEntry e =
                    entry(v, b, proven, depth, std::vector<PackedMove>(three.begin(), three.begin() + held), whole, eval);
                ++key;
                CHECK(t.store(key, e) == StoreResult::Written);
                const std::optional<TableEntry> got = t.probe(key);
                if (!got || !(*got == as_stored(e, t.generation()))) {
                  t5d_test::record_failure(__FILE__, __LINE__, "an entry does not round-trip: value " + std::to_string(v) + " depth " + std::to_string(depth));
                }
                ++stored;
              }
            }
          }
        }
      }
    }
  }
  // The generation, through every value.
  for (int g = 0; g < 256; ++g) {
    CHECK_EQ(static_cast<int>(t.generation()), g);
    t.store(7, entry(5, Bound::Lower, false, 3));
    CHECK_EQ(static_cast<int>(t.probe(7).value().generation), g);
    t.new_search();
  }
  CHECK_EQ(static_cast<int>(t.generation()), 0);
  // Keys at the extremes, 0 included.
  for (const std::uint64_t k : {std::uint64_t{0}, std::uint64_t{63}, std::uint64_t{64}, std::numeric_limits<std::uint64_t>::max()}) {
    t.store(k, entry(-3, Bound::Upper, true, 9));
    CHECK(t.probe(k).has_value());
  }
  std::printf("  fields: %zu entries round-tripped, 256 generations\n", stored);
}

// ==== 5. The check word =========================================================================

TEST(tt_the_check_word_refuses_any_altered_word_and_words_of_two_stores) {
  const std::uint64_t key = 0x0123456789ABCDEFull;
  TranspositionTable a(1);
  TranspositionTable b(1);
  a.store(key, entry(117, Bound::Lower, true, 6, {packed_word(1, 2), packed_word(3, 4), packed_word(5, 6)}, true, 40));
  b.store(key, entry(-250, Bound::Upper, false, 4, {packed_word(7, 8), packed_word(9, 10), packed_word(11, 12)}, false, -41));
  const TranspositionTable::Words wa = a.words(0);
  const TranspositionTable::Words wb = b.words(0);
  for (std::size_t i = 0; i < wa.size(); ++i) REQUIRE(wa[i] != wb[i]);
  TranspositionTable t(1);
  std::size_t refused = 0;
  // Any one word altered, any bit.
  for (std::size_t i = 0; i < wa.size(); ++i) {
    for (int bit = 0; bit < 64; ++bit) {
      TranspositionTable::Words w = wa;
      w[i] ^= std::uint64_t{1} << bit;
      t.set_words(0, w);
      if (t.probe(key)) t5d_test::record_failure(__FILE__, __LINE__, "word " + std::to_string(i) + " bit " + std::to_string(bit) + " altered passes");
      ++refused;
    }
  }
  // Words taken from two stores of the same key: every mixture but the two whole entries.
  for (int mask = 1; mask < 31; ++mask) {
    TranspositionTable::Words w{};
    for (std::size_t i = 0; i < w.size(); ++i) w[i] = ((mask >> i) & 1) != 0 ? wb[i] : wa[i];
    t.set_words(0, w);
    if (t.probe(key)) t5d_test::record_failure(__FILE__, __LINE__, "a mixture of two stores passes: mask " + std::to_string(mask));
    ++refused;
  }
  // And of two keys.
  const std::uint64_t other = key ^ 0x5555u;
  TranspositionTable c(1);
  c.store(other, entry(-250, Bound::Upper, false, 4, {packed_word(7, 8), packed_word(9, 10), packed_word(11, 12)}, false, -41));
  const TranspositionTable::Words wc = c.words(0);
  for (int mask = 1; mask < 31; ++mask) {
    TranspositionTable::Words w{};
    for (std::size_t i = 0; i < w.size(); ++i) w[i] = ((mask >> i) & 1) != 0 ? wc[i] : wa[i];
    t.set_words(0, w);
    if (t.probe(key) || t.probe(other)) t5d_test::record_failure(__FILE__, __LINE__, "a mixture of two keys passes: mask " + std::to_string(mask));
    ++refused;
  }
  // Both whole entries pass, each under its own key only.
  t.set_words(0, wa);
  CHECK(t.probe(key).has_value());
  CHECK(!t.probe(other).has_value());
  t.set_words(0, wc);
  CHECK(t.probe(other).has_value());
  CHECK(!t.probe(key).has_value());
  std::printf("  check word: %zu altered or mixed entries refused\n", refused);
}

TEST(tt_the_check_word_refuses_pairs_whose_plain_xor_differences_cancel) {
  // Two stores of one key whose differences cancel under a plain XOR of the words: the meta
  // words differ in the value (0 and 64) exactly as the first moves differ in their source
  // square (0 and 1, bit 6 of the word); and two whose second and third moves differ alike.
  // With a check word that XORs the words, the mixtures below would pass.
  const std::uint64_t key = 0xFEDCBA9876543210ull;
  struct Pair {
    TableEntry x;
    TableEntry y;
    int mask;  // the words taken from y: bit 0 the check word, 1 meta, 2-4 the moves
  };
  const std::vector<Pair> pairs = {
      {entry(0, Bound::Lower, false, 3, {packed_word(0, 5)}), entry(64, Bound::Lower, false, 3, {packed_word(1, 5)}), 0b00110},
      {entry(9, Bound::Exact, false, 3, {packed_word(4, 5), packed_word(0, 1), packed_word(2, 1)}, true),
       entry(9, Bound::Exact, false, 3, {packed_word(4, 5), packed_word(1, 1), packed_word(3, 1)}, true), 0b11000},
  };
  for (const Pair& p : pairs) {
    TranspositionTable tx(1);
    TranspositionTable ty(1);
    tx.store(key, p.x);
    ty.store(key, p.y);
    const TranspositionTable::Words wx = tx.words(0);
    const TranspositionTable::Words wy = ty.words(0);
    // The pair is the kind it is meant to be: the XOR of the words taken from y equals the XOR
    // of the words they replace, so a plain XOR could not tell the mixture from x.
    std::uint64_t dx = 0;
    std::uint64_t dy = 0;
    for (std::size_t i = 0; i < wx.size(); ++i) {
      if (((p.mask >> i) & 1) != 0) {
        dx ^= wx[i];
        dy ^= wy[i];
      }
    }
    REQUIRE_EQ(dx, dy);
    TranspositionTable::Words w{};
    for (std::size_t i = 0; i < w.size(); ++i) w[i] = ((p.mask >> i) & 1) != 0 ? wy[i] : wx[i];
    REQUIRE(w != wx && w != wy);
    tx.set_words(0, w);
    CHECK(!tx.probe(key).has_value());
  }
}

TEST(tt_an_entry_is_not_found_under_another_key_of_its_slot) {
  TranspositionTable t(7);
  t.store(3, entry(11, Bound::Exact, true, 2));
  CHECK(t.probe(3).has_value());
  for (const std::uint64_t k : {std::uint64_t{10}, std::uint64_t{17}, std::uint64_t{3} + 7 * 1000003}) {
    CHECK_EQ(t.slot_of(k), t.slot_of(3));
    CHECK(!t.probe(k).has_value());
  }
  CHECK_EQ(t.slot_of(15), std::size_t{1});
  TranspositionTable one(1);
  one.store(0, entry(1, Bound::Lower, false, 1));
  CHECK(one.probe(0).has_value());
  CHECK(!one.probe(1).has_value());
}

// ==== 6. A cleared table ========================================================================

TEST(tt_a_cleared_table_misses_every_key_key_zero_included) {
  // The key a slot of five zero words would name, were the occupied bit not read.
  const std::uint64_t zero_key = TranspositionTable::check_word(0, 0, 0, 0, 0);
  std::vector<std::uint64_t> keys = {0, 1, zero_key, std::numeric_limits<std::uint64_t>::max()};
  t5d_test::Rng rng(77);
  for (int i = 0; i < 200; ++i) keys.push_back(rng.next());
  TranspositionTable t(16);
  const std::uint64_t empty_hash = t.contents_hash();
  for (const std::uint64_t k : keys) CHECK(!t.probe(k).has_value());
  CHECK_EQ(t.occupied(), std::size_t{0});
  for (const std::uint64_t k : keys) t.store(k, entry(2, Bound::Lower, false, 1));
  CHECK(t.occupied() > 0);
  t.clear();
  for (const std::uint64_t k : keys) CHECK(!t.probe(k).has_value());
  CHECK_EQ(t.occupied(), std::size_t{0});
  CHECK_EQ(t.contents_hash(), empty_hash);
  // A slot of zero words, written as such, is a miss for that key too.
  t.set_words(t.slot_of(zero_key), TranspositionTable::Words{});
  CHECK(!t.probe(zero_key).has_value());
}

// ==== 7. Replacement and generations ==============================================================

TEST(tt_replacement_keeps_a_deeper_entry_of_this_search_unless_the_new_one_is_exact) {
  const std::vector<PackedMove> t1 = {packed_word(1, 2), packed_word(3, 4)};
  const std::vector<PackedMove> t2 = {packed_word(5, 6)};
  const std::uint64_t k = 42;
  {
    TranspositionTable t(4);
    const TableEntry deep = entry(30, Bound::Lower, true, 5, t1, true);
    CHECK(t.store(k, deep) == StoreResult::Written);
    CHECK(t.store(k, entry(10, Bound::Lower, false, 3, t2, true)) == StoreResult::Kept);
    CHECK(t.probe(k) == std::optional<TableEntry>(as_stored(deep, 0)));
    CHECK(t.store(k, entry(10, Bound::Upper, true, 4, t2)) == StoreResult::Kept);
    CHECK(t.store(k, entry(10, Bound::None, false, 4)) == StoreResult::Kept);
    CHECK(t.probe(k) == std::optional<TableEntry>(as_stored(deep, 0)));
    // EXACT replaces, shallower or not.
    const TableEntry exact = entry(12, Bound::Exact, true, 2, t2, true);
    CHECK(t.store(k, exact) == StoreResult::Written);
    CHECK(t.probe(k) == std::optional<TableEntry>(as_stored(exact, 0)));
    // Equal depth replaces; deeper replaces.
    const TableEntry same_depth = entry(13, Bound::Lower, false, 2, t1, false);
    CHECK(t.store(k, same_depth) == StoreResult::Written);
    CHECK(t.probe(k) == std::optional<TableEntry>(as_stored(same_depth, 0)));
    const TableEntry deeper = entry(14, Bound::Lower, false, 9);
    CHECK(t.store(k, deeper) == StoreResult::Written);
    CHECK(t.probe(k) == std::optional<TableEntry>(as_stored(deeper, 0)));
  }
  {
    // Another key in the slot is replaced whatever its depth.
    TranspositionTable t(1);
    t.store(1, entry(1, Bound::Lower, false, 200));
    CHECK(t.store(2, entry(2, Bound::Lower, false, 1)) == StoreResult::Written);
    CHECK(!t.probe(1).has_value());
    CHECK(t.probe(2).has_value());
  }
  {
    // An entry of an earlier search is replaced whatever its depth.
    TranspositionTable t(4);
    t.store(k, entry(30, Bound::Lower, true, 5, t1, true));
    t.new_search();
    const TableEntry shallow = entry(10, Bound::Lower, false, 3, t2, true);
    CHECK(t.store(k, shallow) == StoreResult::Written);
    CHECK(t.probe(k) == std::optional<TableEntry>(as_stored(shallow, 1)));
  }
  {
    // The generation wraps: 256 searches later the old entry counts as this search's again
    // (the wrap changes only replacement); 255 later it does not.
    TranspositionTable t(4);
    t.store(k, entry(30, Bound::Lower, true, 5, t1, true));
    for (int i = 0; i < 255; ++i) t.new_search();
    CHECK_EQ(static_cast<int>(t.generation()), 255);
    TranspositionTable u(4);
    u.store(k, entry(30, Bound::Lower, true, 5, t1, true));
    for (int i = 0; i < 256; ++i) u.new_search();
    CHECK_EQ(static_cast<int>(u.generation()), 0);
    CHECK(t.store(k, entry(10, Bound::Lower, false, 3)) == StoreResult::Written);
    CHECK(u.store(k, entry(10, Bound::Lower, false, 3)) == StoreResult::Kept);
  }
}

TEST(tt_an_upper_bound_keeps_the_slots_turn_of_its_key) {
  const std::vector<PackedMove> t1 = {packed_word(1, 2), packed_word(3, 4)};
  const std::vector<PackedMove> t2 = {packed_word(5, 6)};
  const std::uint64_t k = 9;
  {
    TranspositionTable t(4);
    t.store(k, entry(30, Bound::Lower, true, 2, t1, true));
    CHECK(t.store(k, entry(-5, Bound::Upper, true, 4, t2, true)) == StoreResult::TurnKept);
    const TableEntry got = t.probe(k).value();
    CHECK_EQ(got.value, -5);
    CHECK(got.bound == Bound::Upper);
    CHECK_EQ(got.depth, 4);
    CHECK(got.proven);
    CHECK_EQ(got.moves_held, 2);
    CHECK(got.moves[0] == t1[0] && got.moves[1] == t1[1]);
    CHECK(got.whole);
    // The same with an UPPER of no turn.
    CHECK(t.store(k, entry(-6, Bound::Upper, false, 5)) == StoreResult::TurnKept);
    const int held = t.probe(k).value().moves_held;
    CHECK_EQ(held, 2);
  }
  {
    // A slot of the key with no turn: the new entry's own turn is written.
    TranspositionTable t(4);
    t.store(k, entry(30, Bound::None, false, 2));
    CHECK(t.store(k, entry(-5, Bound::Upper, true, 4, t2, false)) == StoreResult::Written);
    CHECK(t.probe(k).value().moves[0] == t2[0]);
  }
  {
    // A slot of another key with a turn: not carried.
    TranspositionTable t(1);
    t.store(1, entry(30, Bound::Lower, true, 2, t1, true));
    CHECK(t.store(2, entry(-5, Bound::Upper, true, 4, t2, false)) == StoreResult::Written);
    const TableEntry got = t.probe(2).value();
    CHECK_EQ(got.moves_held, 1);
    CHECK(!got.whole);
  }
  {
    // A LOWER or EXACT entry writes its own turn.
    TranspositionTable t(4);
    t.store(k, entry(30, Bound::Lower, true, 2, t1, true));
    CHECK(t.store(k, entry(31, Bound::Lower, true, 2, t2, false)) == StoreResult::Written);
    const int held = t.probe(k).value().moves_held;
    CHECK_EQ(held, 1);
  }
}

// ==== 8. Form checks and size ====================================================================

TEST(tt_the_form_checks_refuse_and_the_size_is_as_asked) {
  TranspositionTable t(5);
  const auto refused = [&](TableEntry e, const char* what) {
    bool threw = false;
    try {
      t.store(1, e);
    } catch (const std::logic_error&) {
      threw = true;
    }
    if (!threw) t5d_test::record_failure(__FILE__, __LINE__, std::string("stored: ") + what);
  };
  refused(entry(fractal::kMateLeast, Bound::Lower, false, 1), "a mating score not proven");
  refused(entry(-fractal::kMate, Bound::Exact, false, 1), "a mated score not proven");
  refused(entry(fractal::kMate + 1, Bound::Lower, true, 1), "a value above kMate");
  refused(entry(-fractal::kMate - 1, Bound::Upper, true, 1), "a value below -kMate");
  refused(entry(3, Bound::None, true, 1), "proven with no bound");
  refused(entry(3, Bound::Lower, false, 1, {}, false, fractal::kScoreClamp + 1), "an evaluation outside the clamp");
  refused(entry(3, Bound::Lower, false, 256), "depth 256");
  refused(entry(3, Bound::Lower, false, -1), "depth -1");
  refused(entry(3, Bound::Lower, false, 1, {}, true), "a whole turn of no move");
  TableEntry bad_move = entry(3, Bound::Lower, false, 1, {packed_word(1, 2)});
  bad_move.moves[0] = PackedMove{};
  refused(bad_move, "a held move that holds none");
  TableEntry four = entry(3, Bound::Lower, false, 1);
  four.moves_held = 4;
  refused(four, "four moves held");
  TableEntry negative = entry(3, Bound::Lower, false, 1);
  negative.moves_held = -1;
  refused(negative, "a negative count of moves");
  TableEntry bound = entry(3, Bound::Lower, false, 1);
  bound.bound = static_cast<Bound>(4);
  refused(bound, "a bound that is none of the four");
  CHECK_EQ(t.occupied(), std::size_t{0});
  // Moves past the count are not kept.
  TableEntry extra = entry(3, Bound::Lower, false, 1, {packed_word(1, 2)});
  extra.moves[2] = packed_word(7, 7);
  t.store(1, extra);
  CHECK(t.probe(1).value().moves[2] == PackedMove{});
  // Size.
  CHECK_EQ(t.entries(), std::size_t{5});
  CHECK_EQ(TranspositionTable::entry_bytes(), 5 * sizeof(std::atomic<std::uint64_t>));
  CHECK_EQ(t.bytes(), 5 * TranspositionTable::entry_bytes());
  CHECK_EQ(TranspositionTable(1).bytes(), TranspositionTable::entry_bytes());
  CHECK_THROWS_AS(TranspositionTable(0), std::invalid_argument);
  CHECK_THROWS_AS(TranspositionTable(std::numeric_limits<std::size_t>::max()), std::invalid_argument);
  CHECK_THROWS_AS(TranspositionTable(std::numeric_limits<std::size_t>::max() / TranspositionTable::entry_bytes() + 1), std::invalid_argument);
  CHECK_THROWS_AS((void)t.words(5), std::out_of_range);
}

// ==== 9. The tag =================================================================================

TEST(tt_a_table_is_shared_only_by_searches_of_one_net_and_one_set_of_value_shaping_options) {
  const fractal::Net& boot = fractal_search_test::boot();
  const fractal::Net& net1 = fractal_search_test::net1();
  CHECK(fractal::net_identity(boot) != fractal::net_identity(net1));
  CHECK_EQ(fractal::net_identity(fractal::test_net(1)), fractal::net_identity(net1));
  CHECK(fractal::net_identity(fractal::test_net(2)) != fractal::net_identity(net1));
  fractal::Net edited = net1;
  edited.edit().score_scale += 1;
  CHECK(fractal::net_identity(edited) != fractal::net_identity(net1));
  edited = net1;
  edited.edit().heads[4].b3 += 1;
  CHECK(fractal::net_identity(edited) != fractal::net_identity(net1));

  TranspositionTable t(8);
  CHECK(!t.tag().has_value());
  const TableTag a = tag_of(boot);
  t.bind(a);
  CHECK_NOTHROW(t.bind(a));
  CHECK(t.tag() == std::optional<TableTag>(a));
  std::vector<TableTag> others;
  others.push_back(tag_of(net1));
  // Every field of the tag but the net, each in turn (the net is the first of `others`).
  for (int f = 0; f < 15; ++f) {
    TableTag o = a;
    switch (f) {
      case 0: o.candidate_limit = false; break;
      case 1: o.generator_nodes += 1; break;
      case 2: o.generator_stored += 1; break;
      case 3: o.detector_nodes += 1; break;
      case 4: o.detector_stored += 1; break;
      case 5: o.root_detector_retries = static_cast<std::uint8_t>(o.root_detector_retries - 1); break;
      case 6: o.relation_scope = 2; break;
      case 7: o.quiescence_turns += 1; break;
      case 8: o.quiescence_captures += 1; break;
      case 9: o.quiescence_evasions += 1; break;
      case 10: o.turn_finder = 1; break;
      case 11: o.turn_finder_nodes += 1; break;
      case 12: o.quiescence_generator_nodes += 1; break;
      case 13: o.turn_finder_conflicts += 1; break;
      default: o.exchange_test = !o.exchange_test; break;
    }
    CHECK(!(o == a));
    others.push_back(o);
  }
  CHECK_EQ(others.size(), std::size_t{16});
  for (const TableTag& o : others) CHECK_THROWS_AS(t.bind(o), std::invalid_argument);
  CHECK(t.tag() == std::optional<TableTag>(a));
  t.store(3, entry(1, Bound::Lower, false, 1));
  t.clear();
  CHECK(!t.tag().has_value());
  CHECK(!t.probe(3).has_value());
  CHECK_NOTHROW(t.bind(others.front()));
}

// ==== 10. Mate scores re-based by ply ==============================================================

TEST(tt_a_mate_found_at_one_ply_and_probed_at_another_reads_its_distance_from_the_probe) {
  using fractal::kMate;
  using fractal::kMateLeast;
  using fractal::kMaxPly;
  std::size_t compared = 0;
  std::size_t unusable = 0;
  for (int p = 0; p <= kMaxPly; p += (p < 4 || p > kMaxPly - 4) ? 1 : 17) {
    for (int d = p; d <= kMaxPly; d += (d - p < 4 || d > kMaxPly - 4) ? 1 : 13) {
      // A mated node at distance d from the root, seen from a node at ply p: mated if d has
      // p's parity of the side to move, mating otherwise; both are tried.
      for (const Value v : {fractal::mated_at(d), d > p ? fractal::mating_at(d) : fractal::mated_at(d)}) {
        const Value stored = fractal::value_to_table(v, p);
        CHECK(stored <= kMate && stored >= -kMate);
        CHECK_EQ(fractal::mate_distance(stored), d - p);  // the distance from the node
        CHECK_EQ(stored > 0, v > 0);
        for (int q = 0; q <= kMaxPly; q += (q < 4 || q > kMaxPly - 4) ? 1 : 11) {
          const std::optional<Value> read = fractal::value_from_table(stored, q);
          const int distance = d - p + q;
          if (distance > kMaxPly) {
            ++unusable;
            if (read) t5d_test::record_failure(__FILE__, __LINE__, "a mate past kMaxPly read as " + std::to_string(*read));
          } else {
            ++compared;
            const Value want = v > 0 ? fractal::mating_at(distance) : fractal::mated_at(distance);
            if (read != std::optional<Value>(want)) {
              t5d_test::record_failure(__FILE__, __LINE__, "found at ply " + std::to_string(p) + " distance " + std::to_string(d) + ", probed at ply " +
                                                               std::to_string(q) + ": read " + (read ? std::to_string(*read) : "nothing"));
            }
          }
        }
      }
    }
  }
  // At p == q the value comes back as it was.
  for (const Value v : {fractal::mated_at(0), fractal::mating_at(1), fractal::mating_at(kMaxPly), fractal::mated_at(kMaxPly)}) {
    for (int p = 0; p <= fractal::mate_distance(v); ++p) {
      if (fractal::value_from_table(fractal::value_to_table(v, p), p) != std::optional<Value>(v)) {
        t5d_test::record_failure(__FILE__, __LINE__, "not the same value at the same ply");
      }
    }
  }
  // Values that are not mate scores are stored and read as they are.
  for (const Value v : {-fractal::kScoreClamp, -1, 0, 1, fractal::kScoreClamp}) {
    for (const int p : {0, 1, 100, kMaxPly}) {
      CHECK_EQ(fractal::value_to_table(v, p), v);
      CHECK(fractal::value_from_table(v, p) == std::optional<Value>(v));
    }
  }
  // The kMaxPly edge: a mate in one turn from its node, probed at kMaxPly - 1, is a mate at
  // distance kMaxPly (the least mate score); at kMaxPly it would lie past it.
  const Value one = fractal::value_to_table(fractal::mating_at(1), 0);
  CHECK_EQ(one, kMate - 1);
  CHECK(fractal::value_from_table(one, kMaxPly - 1) == std::optional<Value>(kMateLeast));
  CHECK(!fractal::value_from_table(one, kMaxPly).has_value());
  const Value mated_here = fractal::value_to_table(fractal::mated_at(7), 7);
  CHECK_EQ(mated_here, -kMate);
  CHECK(fractal::value_from_table(mated_here, kMaxPly) == std::optional<Value>(-kMateLeast));
  const Value mated_two = fractal::value_to_table(fractal::mated_at(9), 7);
  CHECK(!fractal::value_from_table(mated_two, kMaxPly - 1).has_value());
  CHECK(fractal::value_from_table(mated_two, kMaxPly - 2) == std::optional<Value>(-kMateLeast));
  // What the functions refuse.
  CHECK_THROWS_AS(fractal::value_to_table(0, -1), std::logic_error);
  CHECK_THROWS_AS(fractal::value_to_table(0, kMaxPly + 1), std::logic_error);
  CHECK_THROWS_AS(fractal::value_to_table(kMate + 1, 0), std::logic_error);
  CHECK_THROWS_AS(fractal::value_to_table(fractal::mating_at(3), 4), std::logic_error);
  CHECK_THROWS_AS(fractal::value_to_table(fractal::mated_at(3), 4), std::logic_error);
  CHECK_THROWS_AS((void)fractal::value_from_table(0, -1), std::logic_error);
  CHECK_THROWS_AS((void)fractal::value_from_table(-kMate - 1, 0), std::logic_error);
  // Through the table: stored at ply 3 as a mate in two turns from its node (distance 5 from
  // that search's root), read at ply 6 as distance 8.
  TranspositionTable t(16);
  t.store(5, entry(fractal::value_to_table(fractal::mating_at(5), 3), Bound::Lower, true, 2));
  const TableEntry got = t.probe(5).value();
  CHECK_EQ(got.value, kMate - 2);
  CHECK(fractal::value_from_table(got.value, 6) == std::optional<Value>(fractal::mating_at(8)));
  // A verdict stored at its own ply reads, at any ply, as mated there.
  t.store(6, entry(fractal::value_to_table(fractal::mated_at(4), 4), Bound::Exact, true, fractal::kMaxPly));
  CHECK(fractal::value_from_table(t.probe(6).value().value, 11) == std::optional<Value>(fractal::mated_at(11)));
  std::printf("  re-basing: %zu reads compared, %zu past kMaxPly refused\n", compared, unusable);
}

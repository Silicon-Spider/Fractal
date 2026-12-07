// tests/relation_games.hpp - the seeded random games that tests/test_relations.cpp,
// tests/test_features.cpp and tests/test_eval.cpp read, and the helpers they share
// (spec 3.6).
//
// New code, written for Fractal: moved here unchanged from tests/test_relations.cpp,
// where it was first written, so that the suites read the same games and helpers
// without a second copy; the colour swap at the end likewise from tests/test_features.cpp. It plays the copied synthetic player (engine/tools/synthetic.hpp)
// through the engine's public headers and implements no rule. The games are built once
// per run of the test program, on first use, and shared by every suite.

#ifndef FRACTAL_TESTS_RELATION_GAMES_HPP
#define FRACTAL_TESTS_RELATION_GAMES_HPP

#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fractal/relations.hpp"
#include "synthetic.hpp"
#include "t5d/board.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"

namespace fractal_test {

inline const t5d::Variant& variant_named(const char* name) {
  const t5d::Variant* v = t5d::find_variant(name);
  if (v == nullptr) throw std::runtime_error(std::string("the engine does not set up ") + name);
  return *v;
}

// ---- reading facts ----------------------------------------------------------------------------

inline std::vector<fractal::RelationFact> facts_of(const t5d::GameState& s) {
  std::vector<fractal::RelationFact> out;
  fractal::RelationScratch scratch;
  fractal::relation_facts(s, out, scratch);
  return out;
}

inline int sq(const char* name) { return t5d::make_square(name[0] - 'a', name[1] - '1'); }

// "Qd1-Bc1": the attacker and the victim, by letter (White upper case) and square.
inline std::string brief(const fractal::RelationFact& f) {
  return std::string(1, f.attacker.letter()) + t5d::square_name(f.attacker_square) + "-" +
         std::string(1, f.victim.letter()) + t5d::square_name(f.victim_square);
}

// ---- playing moves through the engine ----------------------------------------------------------

// The player to move's one move of the piece on `from` of (from_timeline, from_half_turn)
// to `to` of (to_timeline, to_half_turn), taken from generate_moves; a promotion to a queen.
inline void play(t5d::GameState& s, int from_timeline, int from_half_turn, const char* from, int to_timeline,
                 int to_half_turn, const char* to) {
  t5d::MoveList moves;
  t5d::generate_moves(s, moves);
  std::vector<t5d::Move> found;
  for (const t5d::Move& m : moves) {
    if (m.from_timeline == from_timeline && m.from_half_turn == from_half_turn && m.from_square == sq(from) &&
        m.to_timeline == to_timeline && m.to_half_turn == to_half_turn && m.to_square == sq(to) &&
        (!m.promotes() || m.promotion == t5d::PieceKind::Queen)) {
      found.push_back(m);
    }
  }
  REQUIRE_EQ(found.size(), std::size_t{1});
  s.apply(found.front());
}

// A move within timeline p's playable board.
inline void play_on(t5d::GameState& s, int timeline, const char* from, const char* to) {
  const int h = s.multiverse().timeline(timeline)->last_half_turn();
  play(s, timeline, h, from, timeline, h, to);
}

// Standard's start with the given moves on timeline 0, one action each, alternately.
inline t5d::GameState standard_after(std::initializer_list<std::pair<const char*, const char*>> moves,
                                     const t5d::RuleOptions& rules = {}) {
  t5d::GameState s = t5d::variant_start(variant_named("Standard"), rules);
  for (const auto& [from, to] : moves) {
    play_on(s, 0, from, to);
    s.submit();
  }
  return s;
}

// ---- the pins' hash: FNV-1a over the eight bytes of each value, low byte first -----------------

struct Fnv {
  std::uint64_t h = 0xCBF29CE484222325ull;
  void feed(long long v) noexcept {
    const auto u = static_cast<std::uint64_t>(v);
    for (int i = 0; i < 8; ++i) {
      h ^= (u >> (8 * i)) & 0xFFu;
      h *= 0x100000001B3ull;
    }
  }
};

// ---- boards built by hand ----------------------------------------------------------------------

inline t5d::BoardRef board_of(std::initializer_list<std::pair<const char*, t5d::Piece>> pieces,
                              const char* en_passant = nullptr) {
  t5d::BoardBuilder b(t5d::BoardSize{8, 8});
  for (const auto& [square, piece] : pieces) b.put(sq(square), piece);
  if (en_passant != nullptr) b.set_en_passant(sq(en_passant));
  return b.publish();
}

// ---- the random games --------------------------------------------------------------------------

struct Played {
  std::string name;
  std::vector<t5d::GameState> turn_starts;
};

inline t5d::RuleOptions numbered_rules(int k) {
  using t5d::PieceKind;
  using t5d::PromotionSet;
  t5d::RuleOptions r;
  switch (k) {
    case 1:  // Q20's alternative: no landing on an inactive timeline's history
      r.inactive_history_is_destination = false;
      break;
    case 2:  // four promotion pieces, so movegen repeats a promoting capture four times
      r.promotions = PromotionSet::of({PieceKind::Queen, PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight});
      break;
    case 3:  // Q8's alternative: no landing on a turn-zero history board
      r.turn_zero_reachable = false;
      break;
    case 4:
      r.promotions = PromotionSet::of({PieceKind::Queen, PieceKind::Knight});
      r.inactive_history_is_destination = false;
      break;
    default:
      break;
  }
  return r;
}

// Every turn start of 27 seeded pseudo-legal games (the copied synthetic player): the four
// gen-1 variants and five others - a second royal kind, brawns, 5x5 boards, two and more
// starting timelines - under the default rules and four alternatives. Odd games may create
// inactive timelines.
inline const std::vector<Played>& games() {
  static const std::vector<Played> all = [] {
    struct Row {
      const char* variant;
      int rules;
    };
    const Row rows[] = {
        {"Standard", 0},                    {"Standard", 2},                    {"Standard", 1},
        {"Standard - Turn Zero", 0},        {"Standard - Turn Zero", 3},        {"Standard - Turn Zero", 1},
        {"Standard - Defended Pawn", 0},    {"Standard - Defended Pawn", 1},    {"Standard - Defended Pawn", 2},
        {"Standard - Half Reflected", 0},   {"Standard - Half Reflected", 1},   {"Standard - Half Reflected", 2},
        {"Standard - Two Timelines", 0},    {"Standard - Two Timelines", 1},    {"Standard - Two Timelines", 2},
        {"Standard - Reversed Royalty", 0}, {"Standard - Reversed Royalty", 2}, {"Standard - Reversed Royalty", 1},
        {"Focused - Just Brawns", 2},       {"Focused - Just Brawns", 4},       {"Focused - Just Brawns", 0},
        {"Misc - Timeline Formations", 0},  {"Misc - Timeline Formations", 1},  {"Misc - Timeline Formations", 2},
        {"Small", 2},                       {"Small", 4},                       {"Small", 0},
    };
    std::vector<Played> out;
    int index = 0;
    for (const Row& row : rows) {
      (void)variant_named(row.variant);
      t5d::synthetic::Spec spec;
      spec.variant = row.variant;
      spec.rules = numbered_rules(row.rules);
      spec.seed = 9100 + 37 * static_cast<std::uint64_t>(index);
      spec.target_active = 1 + index % 4;
      spec.branch_percent = 30;
      spec.active_branches_only = index % 2 == 0;
      spec.target_boards = 60;
      spec.max_actions = 400;
      const t5d::synthetic::Game game = t5d::synthetic::play_until_reached(spec, 8);
      Played p;
      p.name = std::string(row.variant) + " rules " + std::to_string(row.rules) + " seed " +
               std::to_string(game.seed);
      t5d::GameState s = game.start;
      p.turn_starts.push_back(s);
      for (const std::vector<t5d::Move>& action : game.actions) {
        for (const t5d::Move& m : action) s.apply(m);
        s.submit(t5d::CheckRuling::none());
        p.turn_starts.push_back(s);
      }
      if (game.stop == t5d::synthetic::Stop::Target && !(s == game.state)) {
        throw std::runtime_error("the replay of " + p.name + " is not the game played");
      }
      out.push_back(std::move(p));
      ++index;
    }
    return out;
  }();
  return all;
}

inline void fail_at(const char* file, int line, const Played& game, std::size_t turn, const std::string& what) {
  t5d_test::record_failure(file, line, game.name + ", turn start " + std::to_string(turn) + ": " + what);
}

// ---- the colour swap (spec 12.1, "The colour swap") ---------------------------------------------
//
// Moved here unchanged from tests/test_features.cpp, where it was first written, so that the
// feature tests and the evaluation tests share one copy.

// Timeline p's position in the swapped game: negated, -0 and +0 exchanged in an even one.
inline int swapped_position(int p, bool even) { return even ? -p - 1 : -p; }

// The board with every piece's colour exchanged and the ranks mirrored within its height.
inline t5d::BoardRef swapped_board(const t5d::Board& b) {
  using namespace t5d;
  BoardBuilder nb(b.size());
  const int h = b.height();
  for (std::uint64_t bits = b.occupied(); bits != 0; bits &= bits - 1) {
    const int s = std::countr_zero(bits);
    const Piece p = b.at(s);
    nb.put(make_square(file_of(s), h - 1 - rank_of(s)), Piece(p.kind(), opposite(p.colour()), p.unmoved()));
  }
  if (b.en_passant() != kNoSquare) {
    nb.set_en_passant(make_square(file_of(b.en_passant()), h - 1 - rank_of(b.en_passant())));
  }
  return nb.publish();
}

// The game with the colours exchanged: every board swapped and one half-turn later (so
// that it keeps its mover's colour), every timeline negated with its creator exchanged,
// the other player to move. The timelines go in so that positions stay contiguous and
// every origin is there before the timeline that emanated from it.
inline t5d::GameState colour_swapped(const t5d::GameState& s) {
  using namespace t5d;
  const Multiverse& mv = s.multiverse();
  const bool even = mv.even();
  Multiverse out(mv.board_size(), even);
  out.set_to_move(opposite(mv.to_move()));
  const auto add = [&](int p) {
    const Timeline& t = *mv.timeline(p);
    NewTimeline nt;
    nt.position = swapped_position(p, even);
    nt.first_half_turn = t.first_half_turn() + 1;
    for (const BoardRef& b : t.boards()) nt.boards.push_back(swapped_board(*b));
    if (t.creator()) {
      nt.creator = opposite(*t.creator());
      nt.creation_order = t.creation_order();
    }
    if (t.origin()) nt.origin = BoardCoord{swapped_position(t.origin()->timeline, even), t.origin()->half_turn + 1};
    out.add_timeline(std::move(nt));
  };
  int lo = mv.min_timeline();
  for (const TimelineRef& t : mv.timelines()) {
    if (!t->creator()) {
      lo = t->position();
      break;
    }
  }
  int hi = lo;
  add(lo);
  const auto ready = [&](int p) {
    if (!mv.has_timeline(p)) return false;
    const std::optional<BoardCoord> origin = mv.timeline(p)->origin();
    return !origin || (origin->timeline >= lo && origin->timeline <= hi);
  };
  while (out.timeline_count() < mv.timeline_count()) {
    if (ready(hi + 1)) {
      add(++hi);
    } else if (ready(lo - 1)) {
      add(--lo);
    } else {
      throw std::runtime_error("no order of the timelines keeps them contiguous with their origins");
    }
  }
  return GameState(std::move(out), s.rules());
}

}  // namespace fractal_test

#endif  // FRACTAL_TESTS_RELATION_GAMES_HPP

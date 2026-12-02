// tests/test_features.cpp - the tests of Fractal's feature index
// (include/fractal/features.hpp; spec 7, NI1-NI6).
//
// New code, written for Fractal. It reads the copied engine through its public headers,
// the copied test helpers (the framework, the test Rng, random boards) and the random
// games of tests/relation_games.hpp; it implements no rule, and takes no test position or
// test from any other implementation.
//
//  - The counts are the spec's (7.2; 7.3, "Size"; MEASUREMENTS entry 2; docs/gates/G0.md,
//    "Relation features after trimming"), each its own check.
//  - What each kind reaches is G0's table ("What the probe reaches, by kind"), derived
//    here by a route of the test's own - generate_moves on game states of nine
//    timelines: quiet moves on empty boards for the kinds that capture as they move, with
//    a lone enemy on one destination of each class to confirm it is captured there (J7),
//    and captures among enemies everywhere for pawns and brawns, which do not (4.6, 4.7)
//    - and held equal to the library's map.
//  - Views: a position and its colour swap (colours exchanged, ranks mirrored, timelines
//    negated, every board one half-turn later so that each keeps its mover's colour)
//    give the same rows, roles and placement with the views exchanged.
//  - Hand-worked rows for Standard's start, 1. e4 d5 and the relation tests' two-timeline
//    position, every row worked out in the comment beside it.
//  - Every input fact of the random games lands on a live row or on the dropped half of
//    a symmetric pair whose other half is live.
//  - Roles and placement on hand-built multiverses that take every value.
//  - The pins at the end are recorded from this implementation.

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "fractal/features.hpp"
#include "fractal/relations.hpp"
#include "relation_games.hpp"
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
using fractal::CentreDistance;
using fractal::Displacement;
using fractal::FactOutcome;
using fractal::HeadRole;
using fractal::LiveRowMap;
using fractal::Owner;
using fractal::PastRole;
using fractal::Placement;
using fractal::Playable;
using fractal::PresentDelta;
using fractal::RelationFact;
using fractal::RelationReach;
using fractal::RelationRow;
using fractal::RowFate;
using fractal::Side;
using fractal::TimelineState;
using fractal_test::brief;
using fractal_test::facts_of;
using fractal_test::fail_at;
using fractal_test::Fnv;
using fractal_test::games;
using fractal_test::play;
using fractal_test::play_on;
using fractal_test::Played;
using fractal_test::sq;
using fractal_test::standard_after;
using fractal_test::variant_named;

namespace {

const LiveRowMap& the_map() { return fractal::live_row_map(); }

constexpr std::size_t kKinds = static_cast<std::size_t>(kPieceKindCount);

std::string hex(std::uint64_t v) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string s;
  do {
    s.insert(s.begin(), kDigits[v & 15U]);
    v >>= 4;
  } while (v != 0);
  return "0x" + s;
}

// "Pw": a kind's letter and a colour's.
std::string label(PieceKind k, Colour c) { return std::string(1, letter_of(k)) + colour_letter(c); }

template <class T>
std::string text(const std::vector<T>& v) {
  std::string s;
  for (const T& x : v) s += (s.empty() ? "" : " ") + std::to_string(x);
  return s;
}

std::vector<std::int32_t> rows_of(const Board& b, Colour view) {
  std::vector<std::int32_t> out;
  fractal::piece_rows(b, view, out);
  return out;
}

// The rows of inclusive runs, ascending.
struct Run {
  int first;
  int last;
};
std::vector<std::int32_t> runs(std::initializer_list<Run> list) {
  std::vector<std::int32_t> v;
  for (const Run& r : list) {
    for (int i = r.first; i <= r.last; ++i) v.push_back(i);
  }
  std::sort(v.begin(), v.end());
  return v;
}

// The one fact `name` ("Qd1-Bc1") from timeline `tl` with displacement (dl, dt), a copy.
RelationFact the_fact(const std::vector<RelationFact>& facts, const std::string& name, int tl = 0, int dl = 0,
                      int dt = 0) {
  const RelationFact* found = nullptr;
  int n = 0;
  for (const RelationFact& f : facts) {
    if (brief(f) == name && f.attacker_timeline == tl && f.dl == dl && f.dt == dt) {
      found = &f;
      ++n;
    }
  }
  if (n != 1) throw std::runtime_error("expected one fact " + name + ", found " + std::to_string(n));
  return *found;
}

std::string outcome_text(const RelationRow& r) {
  const char* o = r.outcome == FactOutcome::Live ? "live" : r.outcome == FactOutcome::NotAnInput ? "not an input" : "symmetric half";
  return std::string(o) + " full " + std::to_string(r.full) + " live " + std::to_string(r.live);
}

RelationRow live(std::int32_t full, std::int32_t compact) { return RelationRow{FactOutcome::Live, full, compact}; }

// The fact's row in a view of an 8x8 game, as text (so that a failure prints both).
std::string row_text(const RelationFact& f, Colour view) { return outcome_text(fractal::relation_row(f, view, 8)); }

// ---- the test's own route to what each kind reaches ----------------------------------------

// The class of a displacement, written here from spec 7.3 ("Displacement class"), apart
// from the library's.
int class_by_hand(int dl, int dt) {
  const int l = std::abs(dl);
  const int t = std::abs(dt);
  if (l == 0 && t == 0) return 0;
  if (t == 0) return std::min(l, 3);      // timeline only: 1, 2, 3+
  if (l == 0) return 3 + std::min(t, 3);  // time only: 4, 5, 6
  return std::max(l, t) == 1 ? 7 : 8;     // both: 1, 2+
}

constexpr int kHeadTurn = 5;
constexpr int kFarTurn = 9;
constexpr int kOutward = 4;

// A game state of timelines -4..+4, all initial (so all active), c to move: timeline 0
// from T1 (White to move) to T5 with c to move, the others to T9 with c to move.
// board_at(timeline, half-turn) gives each board.
template <class F>
GameState nine_timelines(Colour c, F board_at) {
  Multiverse mv(BoardSize{}, false);
  std::vector<int> order{0};
  for (int k = 1; k <= kOutward; ++k) {
    order.push_back(k);
    order.push_back(-k);
  }
  for (const int tl : order) {
    NewTimeline nt;
    nt.position = tl;
    nt.first_half_turn = half_turn(1, Colour::White);
    const int last = half_turn(tl == 0 ? kHeadTurn : kFarTurn, c);
    for (int h = nt.first_half_turn; h <= last; ++h) nt.boards.push_back(board_at(tl, h));
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(c);
  return GameState(std::move(mv));
}

struct Reach {
  std::uint64_t same = 0;
  unsigned classes = 0;
};

bool captures_unlike_it_moves(PieceKind k) { return k == PieceKind::Pawn || k == PieceKind::Brawn; }

// A kind's reach for colour c, from every square of timeline 0's head. `confirmed` counts
// the lone-victim confirmations.
Reach reach_by_own_route(Colour c, PieceKind k, int& confirmed) {
  const Piece piece(k, c);
  const Piece victim(PieceKind::Knight, opposite(c));
  const BoardRef empty = BoardBuilder(BoardSize{}).publish();
  BoardBuilder fill(BoardSize{});
  for (int s = 0; s < kSquareCount; ++s) fill.put(s, victim);
  const BoardRef full = fill.publish();
  const bool among_enemies = captures_unlike_it_moves(k);
  const BoardRef& ground = among_enemies ? full : empty;
  const int head = half_turn(kHeadTurn, c);
  Reach r;
  MoveList moves;
  for (int square = 0; square < kSquareCount; ++square) {
    BoardBuilder hb(*ground);
    hb.put(square, piece);
    const BoardRef hboard = hb.publish();
    const GameState s = nine_timelines(c, [&](int tl, int h) { return tl == 0 && h == head ? hboard : ground; });
    generate_moves(s, moves);
    std::map<int, Move> one_per_class;
    for (const Move& m : moves) {
      if (m.from_timeline != 0 || m.from_square != square || m.castle()) continue;
      if (m.capture() != among_enemies) continue;
      const int cls = class_by_hand(m.to_timeline, (m.to_half_turn - head) / 2);
      if (cls == 0) {
        r.same |= square_bit(m.to_square);
      } else {
        r.classes |= 1U << cls;
      }
      one_per_class.emplace(cls, m);
    }
    if (among_enemies || square != sq("d4")) continue;
    // From d4: a lone enemy on one destination of each class is captured there.
    for (const auto& [cls, m] : one_per_class) {
      const GameState with = nine_timelines(c, [&](int tl, int h) {
        BoardRef b = tl == 0 && h == head ? hboard : empty;
        if (tl == m.to_timeline && h == m.to_half_turn) {
          BoardBuilder vb(*b);
          vb.put(m.to_square, victim);
          b = vb.publish();
        }
        return b;
      });
      MoveList again;
      generate_moves(with, again);
      bool captured = false;
      for (const Move& x : again) {
        if (x.capture() && x.from_square == square && x.to_timeline == m.to_timeline &&
            x.to_half_turn == m.to_half_turn && x.to_square == m.to_square) {
          captured = true;
        }
      }
      CHECK_EQ(label(k, c) + " class " + std::to_string(cls) + (captured ? " captured" : " not captured"),
               label(k, c) + " class " + std::to_string(cls) + " captured");
      ++confirmed;
    }
  }
  return r;
}

// G0's table ("What the probe reaches, by kind"), as class bits 1 to 8.
unsigned g0_classes(PieceKind k) {
  constexpr unsigned every = 0x1FEU;
  switch (k) {
    case PieceKind::Pawn:  // both 1
      return 1U << 7;
    case PieceKind::Knight:  // timeline and time 1-2, both 2+ (never both 1)
      return (1U << 1) | (1U << 2) | (1U << 4) | (1U << 5) | (1U << 8);
    case PieceKind::Rook:  // every class except both
      return (1U << 1) | (1U << 2) | (1U << 3) | (1U << 4) | (1U << 5) | (1U << 6);
    case PieceKind::King:  // timeline 1, time 1, both 1
    case PieceKind::CommonKing:
    case PieceKind::Brawn:
      return (1U << 1) | (1U << 4) | (1U << 7);
    case PieceKind::Dragon:  // both 1 and both 2+ only
      return (1U << 7) | (1U << 8);
    case PieceKind::Unicorn:  // every class except same board
    case PieceKind::Bishop:   // every class
    case PieceKind::Queen:
    case PieceKind::Princess:
    case PieceKind::RoyalQueen:
      return every;
  }
  return 0;
}

// The squares a kind of colour c captures onto on its own board, from G0: none for the
// unicorn and dragon, which never move within a board; never its own first rank for a
// pawn or brawn; every square otherwise.
std::uint64_t g0_same(PieceKind k, Colour c) {
  if (k == PieceKind::Unicorn || k == PieceKind::Dragon) return 0;
  if (captures_unlike_it_moves(k)) return c == Colour::White ? ~std::uint64_t{0xFF} : ~(std::uint64_t{0xFF} << 56);
  return ~std::uint64_t{0};
}

// ---- the colour swap -----------------------------------------------------------------------

// Timeline p's position in the swapped game: negated, -0 and +0 exchanged in an even one.
int swapped_position(int p, bool even) { return even ? -p - 1 : -p; }

// The board with every piece's colour exchanged and the ranks mirrored within its height.
BoardRef swapped_board(const Board& b) {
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
GameState colour_swapped(const GameState& s) {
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

// Everything the index says of a position in one view, keyed by the coordinates of the
// unswapped position (for a swapped one: its timelines mapped back, half-turns one less).
struct Indexed {
  std::map<std::pair<int, int>, std::vector<std::int32_t>> pieces;   // every board
  std::map<int, std::vector<std::array<int, 3>>> relations;          // by the attacker's timeline
  std::map<int, std::array<int, 6>> heads;                           // role and the five features
  std::map<std::pair<int, int>, int> past;                           // past boards with a role
  std::size_t facts = 0;
};

Indexed indexed(const GameState& s, Colour view, bool swapped) {
  const Multiverse& mv = s.multiverse();
  const bool even = mv.even();
  const int height = mv.board_size().height;
  const auto tl_key = [&](int p) { return swapped ? swapped_position(p, even) : p; };
  const auto h_key = [&](int h) { return swapped ? h - 1 : h; };
  Indexed out;
  std::vector<std::int32_t> rows;
  mv.for_each_board([&](int p, int h, const Board& b) {
    fractal::piece_rows(b, view, rows);
    out.pieces[{tl_key(p), h_key(h)}] = rows;
  });
  for (const RelationFact& f : facts_of(s)) {
    // Any fact, input or not: the full row, and the fate the map gives it.
    const int full = fractal::relation_full_row(f, view, height);
    out.relations[tl_key(f.attacker_timeline)].push_back(
        {fractal::is_input(f) ? 1 : 0, full, static_cast<int>(the_map().fate(full))});
    ++out.facts;
  }
  for (auto& [tl, v] : out.relations) std::sort(v.begin(), v.end());
  for (const TimelineRef& t : mv.timelines()) {
    const int p = t->position();
    const Placement pl = fractal::placement(s, p, view);
    out.heads[tl_key(p)] = {static_cast<int>(fractal::head_role(s, p)), static_cast<int>(pl.playable),
                            static_cast<int>(pl.owner),                  static_cast<int>(pl.distance),
                            static_cast<int>(pl.state),                  static_cast<int>(pl.delta)};
    for (int h = t->first_half_turn(); h <= t->last_half_turn(); ++h) {
      const PastRole r = fractal::past_role(s, p, h);
      if (r != PastRole::None) out.past[{tl_key(p), h_key(h)}] = static_cast<int>(r);
    }
  }
  return out;
}

// What differs between two indexings, or "".
std::string difference(const Indexed& a, const Indexed& b) {
  if (a.pieces != b.pieces) return "piece rows";
  if (a.relations != b.relations) return "relation rows";
  if (a.heads != b.heads) return "roles or placement";
  if (a.past != b.past) return "past roles";
  return "";
}

// ---- hand-built multiverses ----------------------------------------------------------------

struct LineSpec {
  int position = 0;
  std::optional<Colour> creator;
  int order = 0;
  int first_half_turn = 2;
  int last_half_turn = 2;
};

// A game state of the given timelines (listed so that each extends the range by one),
// every board from board_for(position, half-turn).
template <class F>
GameState hand_built(bool even, Colour to_move, const std::vector<LineSpec>& lines, F board_for) {
  Multiverse mv(BoardSize{}, even);
  for (const LineSpec& l : lines) {
    NewTimeline nt;
    nt.position = l.position;
    nt.first_half_turn = l.first_half_turn;
    for (int h = l.first_half_turn; h <= l.last_half_turn; ++h) nt.boards.push_back(board_for(l.position, h));
    nt.creator = l.creator;
    nt.creation_order = l.order;
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(to_move);
  return GameState(std::move(mv));
}

// Multiverse A, odd, White to move (the placement table in features_head_roles_and_
// placement_take_every_value says what each timeline is for):
//   pos  creator   boards     head: to move
//    0   initial   2..10      10: White  (the present)
//   +1   White 1   10..11     11: Black
//   -1   Black 1    8..12     12: White
//   +2   White 2   12..13     13: Black
//   -2   Black 2   13..14     14: White
//   +3   White 3   14..15     15: Black
//   -3   Black 3   17..18     18: White
//   +4   White 4   19..19     19: Black
//   +5   White 5    8..9       9: Black  (inactive: Black made 3 < 4)
//   +6   White 6   10..10     10: White  (inactive)
const std::vector<LineSpec>& multiverse_a() {
  static const std::vector<LineSpec> lines = {
      {0, std::nullopt, 0, 2, 10},          {1, Colour::White, 1, 10, 11},  {-1, Colour::Black, 1, 8, 12},
      {2, Colour::White, 2, 12, 13},        {-2, Colour::Black, 2, 13, 14}, {3, Colour::White, 3, 14, 15},
      {-3, Colour::Black, 3, 17, 18},       {4, Colour::White, 4, 19, 19},  {5, Colour::White, 5, 8, 9},
      {6, Colour::White, 6, 10, 10},
  };
  return lines;
}

GameState empty_multiverse_a() {
  const BoardRef empty = BoardBuilder(BoardSize{}).publish();
  return hand_built(false, Colour::White, multiverse_a(), [&](int, int) { return empty; });
}

}  // namespace

// ==== 1. the counts the spec states ============================================================

TEST(features_relation_row_counts_are_the_specs) {
  // Spec 7.3, "Size", and MEASUREMENTS entry 2, "Live relation rows with defences kept
  // only onto head boards"; G0's split of the 32,832 dead rows.
  const LiveRowMap& m = the_map();
  CHECK_EQ(fractal::kRelationRows, 110592);
  CHECK_EQ(fractal::kRelationSlots, 192);
  CHECK_EQ(m.live_count(), 68304);
  CHECK_EQ(m.live_on_own_board(), 28752);
  CHECK_EQ(m.live_count() - m.live_on_own_board(), 39552);
  CHECK_EQ(m.count(RowFate::Unreached) + m.count(RowFate::PromotionRank), 32832);
  CHECK_EQ(m.count(RowFate::TimeOnlyDefence), 8832);
  CHECK_EQ(m.count(RowFate::SymmetricHalf), 624);
  CHECK_EQ(m.count(RowFate::Live), m.live_count());
  // G0.md: 25,344 rows a kind can never reach across boards, 6,912 squares it can never
  // capture on its own board, 576 pawn or brawn victims on their promotion rank.
  int unreached_across = 0;
  int unreached_same = 0;
  for (int row = 0; row < fractal::kRelationRows; ++row) {
    if (m.fate(row) != RowFate::Unreached) continue;
    if (fractal::relation_row_parts(row).slot < 64) {
      ++unreached_same;
    } else {
      ++unreached_across;
    }
  }
  CHECK_EQ(unreached_across, 25344);
  CHECK_EQ(unreached_same, 6912);
  CHECK_EQ(m.count(RowFate::PromotionRank), 576);
}

TEST(features_gen1_relation_row_counts_are_the_specs) {
  // Spec 7.3, "Size": 18,072 live rows among the six gen-1 kinds, 8,472 on the attacker's
  // own board; entry 2: 9,600 across boards, and 2,304 time-only defence rows dropped.
  const LiveRowMap& m = the_map();
  CHECK_EQ(static_cast<int>(m.gen1_rows().size()), 18072);
  CHECK_EQ(m.gen1_on_own_board(), 8472);
  CHECK_EQ(static_cast<int>(m.gen1_rows().size()) - m.gen1_on_own_board(), 9600);
  int gen1_time_only_defences = 0;
  int gen1_live_by_scan = 0;
  for (int row = 0; row < fractal::kRelationRows; ++row) {
    const fractal::RelationRowParts p = fractal::relation_row_parts(row);
    if (!fractal::is_gen1_kind(p.attacker) || !fractal::is_gen1_kind(p.victim)) continue;
    if (m.fate(row) == RowFate::TimeOnlyDefence) ++gen1_time_only_defences;
    if (m.fate(row) == RowFate::Live) ++gen1_live_by_scan;
  }
  CHECK_EQ(gen1_time_only_defences, 2304);
  CHECK_EQ(gen1_live_by_scan, 18072);
  // The subset is ascending compact rows, each of two gen-1 kinds.
  CHECK(std::is_sorted(m.gen1_rows().begin(), m.gen1_rows().end()));
  for (const std::int32_t r : m.gen1_rows()) {
    const fractal::RelationRowParts p = fractal::relation_row_parts(m.full_row(r));
    CHECK(fractal::is_gen1_kind(p.attacker) && fractal::is_gen1_kind(p.victim));
  }
}

TEST(features_the_live_rows_are_numbered_in_full_row_order) {
  // The compact numbers follow ascending full rows, and map back and forth.
  const LiveRowMap& m = the_map();
  int next = 0;
  for (int row = 0; row < fractal::kRelationRows; ++row) {
    if (m.fate(row) == RowFate::Live) {
      CHECK_EQ(m.live_row(row), next);
      CHECK_EQ(m.full_row(next), row);
      ++next;
    } else {
      CHECK_EQ(m.live_row(row), -1);
    }
  }
  CHECK_EQ(next, 68304);
  // A row taken apart and put together again.
  for (int row = 0; row < fractal::kRelationRows; row += 7) {
    const fractal::RelationRowParts p = fractal::relation_row_parts(row);
    CHECK_EQ(fractal::relation_row(p.attacker, p.attacker_side, p.victim, p.victim_side, p.slot), row);
  }
}

TEST(features_piece_row_counts_are_the_specs) {
  // Spec 7.2: 2,048 rows, 1,536 of kind x side x square and 512 unmoved flags; the gen-1
  // kinds use 1,152. Every row is one (kind, side, square) or one unmoved flag of the
  // four kinds, exactly once.
  CHECK_EQ(fractal::kPieceRows, 2048);
  CHECK_EQ(fractal::kPieceKindRows, 1536);
  std::vector<int> seen(static_cast<std::size_t>(fractal::kPieceRows), 0);
  int unmoved_rows = 0;
  for (std::size_t k = 0; k < kKinds; ++k) {
    const auto kind = static_cast<PieceKind>(k);
    for (const Side side : {Side::Own, Side::Enemy}) {
      for (int s = 0; s < kSquareCount; ++s) {
        ++seen[static_cast<std::size_t>(fractal::piece_row(kind, side, s))];
        const int u = fractal::unmoved_row(kind, side, s);
        CHECK_EQ(u >= 0, tracks_unmoved(kind));  // the engine's own list of the four kinds
        if (u >= 0) {
          ++seen[static_cast<std::size_t>(u)];
          ++unmoved_rows;
        }
      }
    }
  }
  CHECK_EQ(unmoved_rows, 512);
  CHECK(std::all_of(seen.begin(), seen.end(), [](int n) { return n == 1; }));
  int gen1 = 0;
  for (int row = 0; row < fractal::kPieceRows; ++row) gen1 += fractal::is_gen1_piece_row(row) ? 1 : 0;
  CHECK_EQ(gen1, 1152);
  CHECK_EQ(fractal::kGen1PieceRows, 1152);
}

// ==== 2. what each kind reaches ================================================================

TEST(features_each_kind_reaches_what_g0_found_by_the_tests_own_route) {
  // G0's table, from game states of nine timelines (above), for both colours, and the
  // library's map in White's view (own = White's pieces, enemy = Black's, no mirror)
  // saying the same, square by square and class by class. G0 also found that every class
  // a kind reaches, it reaches in every zone.
  int confirmed = 0;
  std::array<std::array<Reach, kKinds>, 2> by_colour{};
  for (const Colour c : {Colour::White, Colour::Black}) {
    for (std::size_t k = 0; k < kKinds; ++k) {
      const auto kind = static_cast<PieceKind>(k);
      const Reach r = reach_by_own_route(c, kind, confirmed);
      by_colour[static_cast<std::size_t>(index_of(c))][k] = r;
      CHECK_EQ(label(kind, c) + " " + hex(r.classes), label(kind, c) + " " + hex(g0_classes(kind)));
      CHECK_EQ(label(kind, c) + " " + hex(r.same), label(kind, c) + " " + hex(g0_same(kind, c)));
    }
  }
  // One confirmation per class reached from d4 by each kind that captures as it moves,
  // same board included: from G0's table, knight 6, bishop, queen, princess and royal
  // queen 9 each, rook 7, unicorn 8, king and common king 4 each, dragon 2 - 67 a colour.
  CHECK_EQ(confirmed, 134);
  const RelationReach& reach = the_map().reach();
  for (std::size_t k = 0; k < kKinds; ++k) {
    const auto kind = static_cast<PieceKind>(k);
    for (std::size_t side = 0; side < 2; ++side) {
      const Colour c = side == 0 ? Colour::White : Colour::Black;
      const Reach& own_route = by_colour[side][k];
      CHECK_EQ(label(kind, c) + " " + hex(reach.same_board[k][side]), label(kind, c) + " " + hex(own_route.same));
      CHECK_EQ(label(kind, c) + " " + hex(reach.across[k][side]), label(kind, c) + " " + hex(own_route.classes));
      for (std::size_t x = 1; x < static_cast<std::size_t>(fractal::kDisplacementClasses); ++x) {
        const bool reached = ((own_route.classes >> x) & 1U) != 0;
        CHECK_EQ(label(kind, c) + " " + hex(reach.zones[k][side][x]), label(kind, c) + " " + hex(reached ? 0xFFFFU : 0U));
      }
    }
  }
}

TEST(features_promotion_ranks_are_the_engines) {
  // The map's promotion ranks: a pawn or brawn promotes on its last rank, view rank 7 for
  // an own piece and 0 for an enemy one; no other kind ever does. And by the test's own
  // route: on a single board of each colour, empty and full of enemies, every move of a
  // pawn or brawn onto its last rank promotes and no move onto another rank does.
  const RelationReach& reach = the_map().reach();
  for (std::size_t k = 0; k < kKinds; ++k) {
    const auto kind = static_cast<PieceKind>(k);
    const bool promotes = captures_unlike_it_moves(kind);
    CHECK_EQ(label(kind, Colour::White) + " " + std::to_string(reach.promotion_rank[k][0]),
             label(kind, Colour::White) + " " + std::to_string(promotes ? 7 : -1));
    CHECK_EQ(label(kind, Colour::Black) + " " + std::to_string(reach.promotion_rank[k][1]),
             label(kind, Colour::Black) + " " + std::to_string(promotes ? 0 : -1));
  }
  int promoting = 0;
  int plain = 0;
  MoveList moves;
  for (const Colour c : {Colour::White, Colour::Black}) {
    const int last = c == Colour::White ? 7 : 0;
    BoardBuilder fill(BoardSize{});
    for (int s = 0; s < kSquareCount; ++s) fill.put(s, Piece(PieceKind::Knight, opposite(c)));
    const BoardRef full = fill.publish();
    const BoardRef empty = BoardBuilder(BoardSize{}).publish();
    for (const PieceKind kind : {PieceKind::Pawn, PieceKind::Brawn}) {
      for (const BoardRef& ground : {empty, full}) {
        for (int s = 0; s < kSquareCount; ++s) {
          BoardBuilder b(*ground);
          b.put(s, Piece(kind, c));
          Multiverse mv(BoardSize{}, false);
          NewTimeline nt;
          nt.position = 0;
          nt.first_half_turn = half_turn(1, c);
          nt.boards.push_back(b.publish());
          mv.add_timeline(std::move(nt));
          mv.set_to_move(c);
          generate_moves(GameState(std::move(mv)), moves);
          for (const Move& m : moves) {
            CHECK_EQ(m.promotes(), rank_of(m.to_square) == last);
            ++(m.promotes() ? promoting : plain);
          }
        }
      }
    }
  }
  // Worked out: a piece without its unmoved flag has no double step. Per kind and colour,
  // on the empty board one push from each square of the six ranks before the last (48
  // plain) and from the rank before it (8 promoting); among enemies two captures from each
  // square but the edge files' one (6 x 14 = 84 plain, 14 promoting): 132 and 22. Two
  // kinds, two colours.
  CHECK_EQ(promoting, 88);
  CHECK_EQ(plain, 528);
}

TEST(features_one_reach_serves_both_views) {
  // The reach read in White's view equals the reach read in Black's: own and enemy, view
  // squares after the mirror, promotion ranks in view ranks. So one map serves both views.
  const RelationReach from_white = fractal::derive_reach(Colour::White);
  const RelationReach from_black = fractal::derive_reach(Colour::Black);
  CHECK(from_white == from_black);
  CHECK(from_white == the_map().reach());
  // Not by accident of symmetry: in absolute terms a white and a black pawn reach
  // different squares (G0: never their own first rank), which the views make one.
  CHECK(g0_same(PieceKind::Pawn, Colour::White) != g0_same(PieceKind::Pawn, Colour::Black));
  CHECK_EQ(hex(from_black.same_board[0][0]), hex(g0_same(PieceKind::Pawn, Colour::White)));
}

// ==== 3. views ==================================================================================

TEST(features_a_hand_built_position_and_its_colour_swap_exchange_views) {
  // Multiverse A's timelines (ten of them: branches of both players, two inactive, one
  // behind the present) with seeded random boards of all twelve kinds, and its colour
  // swap. The swap is built through the engine's own set-up (Multiverse::add_timeline,
  // GameState): colours exchanged, ranks mirrored, timelines negated with their creators
  // exchanged, every board one half-turn later so that it keeps its mover's colour, the
  // other player to move. In White's view the position must index exactly as its swap
  // does in Black's view, and the other way round: piece rows of every board, the row
  // and fate of every relation (input or not) by attacker's timeline, every head's role
  // and placement, every past board's role.
  t5d_test::Rng rng(7707);
  std::map<std::pair<int, int>, BoardRef> boards;
  const GameState s = hand_built(false, Colour::White, multiverse_a(), [&](int p, int h) {
    BoardRef b = t5d_test::random_board(rng, BoardSize{}, 30);
    boards[{p, h}] = b;
    return b;
  });
  const GameState swapped = colour_swapped(s);
  REQUIRE(swapped.to_move() == Colour::Black);
  REQUIRE_EQ(swapped.present(), s.present() + 1);
  REQUIRE(s.inactive_timelines() == std::vector<int>({5, 6}));
  REQUIRE(swapped.inactive_timelines() == std::vector<int>({-6, -5}));
  // The swap itself, on one board: a1's piece is on a8 of (0, 3) with its colour exchanged.
  const Board& before = *boards.at({0, 2});
  const Board& after = *swapped.multiverse().board_at(0, 3);
  for (int s0 = 0; s0 < kSquareCount; ++s0) {
    const Piece p = before.at(s0);
    const Piece q = after.at(make_square(file_of(s0), 7 - rank_of(s0)));
    CHECK_EQ(p.empty(), q.empty());
    if (!p.empty() && !q.empty()) CHECK(q == Piece(p.kind(), opposite(p.colour()), p.unmoved()));
  }
  for (const Colour v : {Colour::White, Colour::Black}) {
    const Indexed a = indexed(s, v, false);
    const Indexed b = indexed(swapped, opposite(v), true);
    CHECK_EQ(difference(a, b), std::string());
    CHECK(a.facts > 800);  // as recorded, 917
  }
  // And the two views of one position differ, so the comparison can fail.
  CHECK(indexed(s, Colour::White, false).pieces != indexed(s, Colour::Black, false).pieces);
}

TEST(features_every_random_turn_start_and_its_colour_swap_exchange_views) {
  // The same over every turn start of the random games, except those played under Q8's
  // alternative (turn_zero_reachable = false), the one rule here that reads absolute
  // turns: a swap moves a turn-zero board to turn one.
  std::size_t compared = 0;
  std::size_t facts = 0;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      if (!s.rules().turn_zero_reachable) continue;
      const GameState swapped = colour_swapped(s);
      if (swapped.present() != s.present() + 1) fail_at(__FILE__, __LINE__, game, turn, "the swap moved the present");
      for (const Colour v : {Colour::White, Colour::Black}) {
        const Indexed a = indexed(s, v, false);
        const std::string what = difference(a, indexed(swapped, opposite(v), true));
        if (!what.empty()) {
          fail_at(__FILE__, __LINE__, game, turn,
                  std::string(v == Colour::White ? "White" : "Black") + "'s view differs from the swap's in " + what);
        }
        facts += a.facts;
      }
      ++compared;
    }
  }
  CHECK(compared > 700);    // as recorded, 753 of the 812 (59 are under Q8's alternative)
  CHECK(facts > 400000);    // as recorded, 517,602 facts in the two views
}

// ==== 4. hand-worked rows =======================================================================

TEST(features_hand_worked_standard_start) {
  // Standard's start, both views (7, "Views"; 7.2). Kind rows are (kind x 2 + side) x 64 +
  // view square; unmoved rows 1,536 + (u x 2 + side) x 64 + view square, u = 0 king,
  // 1 rook, 2 pawn. In White's view (no mirror):
  //   own pawns a2..h2 (8..15)                  -> 0 + 8..15          = 8..15
  //   own knights b1, g1 (1, 6)                 -> 128 + 1, 6         = 129, 134
  //   own bishops c1, f1 (2, 5)                 -> 256 + 2, 5         = 258, 261
  //   own rooks a1, h1 (0, 7)                   -> 384 + 0, 7         = 384, 391
  //   own queen d1 (3)                          -> 512 + 3            = 515
  //   own king e1 (4)                           -> 640 + 4            = 644
  //   enemy pawns a7..h7 (48..55)               -> 64 + 48..55        = 112..119
  //   enemy knights b8, g8 (57, 62)             -> 192 + 57, 62       = 249, 254
  //   enemy bishops c8, f8 (58, 61)             -> 320 + 58, 61       = 378, 381
  //   enemy rooks a8, h8 (56, 63)               -> 448 + 56, 63       = 504, 511
  //   enemy queen d8 (59)                       -> 576 + 59           = 635
  //   enemy king e8 (60)                        -> 704 + 60           = 764
  //   unmoved: own king 1,536 + 4 = 1,540; enemy king 1,600 + 60 = 1,660;
  //            own rooks 1,664 + 0, 7; enemy rooks 1,728 + 56, 63 = 1,784, 1,791;
  //            own pawns 1,792 + 8..15 = 1,800..1,807; enemy pawns 1,856 + 48..55 = 1,904..1,911.
  // 54 rows. Black's view is the same: the start is the same position with the colours
  // exchanged and the ranks mirrored.
  const GameState s = variant_start(variant_named("Standard"));
  const Board& board = *s.multiverse().head(0);
  const std::vector<std::int32_t> expected =
      runs({{8, 15}, {112, 119}, {129, 129}, {134, 134}, {249, 249}, {254, 254}, {258, 258}, {261, 261},
            {378, 378}, {381, 381}, {384, 384}, {391, 391}, {504, 504}, {511, 511}, {515, 515}, {635, 635},
            {644, 644}, {764, 764}, {1540, 1540}, {1660, 1660}, {1664, 1664}, {1671, 1671}, {1784, 1784},
            {1791, 1791}, {1800, 1807}, {1904, 1911}});
  CHECK_EQ(expected.size(), std::size_t{54});
  CHECK_EQ(text(rows_of(board, Colour::White)), text(expected));
  CHECK_EQ(text(rows_of(board, Colour::Black)), text(expected));

  // Relations (row = (((attacker kind x 2 + side) x 12 + victim kind) x 2 + side) x 192 +
  // slot). Ra1-Pa2, own rook defends own pawn on a2 (8), same board: ((6 x 12 + 0) x 2 + 0)
  // x 192 + 8 = 27,656. Its compact number, counted by hand: the attacker blocks before
  // the own rook's hold 1,712 (own pawn: same board 48 + 56 + 48 + 56 + 20 x 56, and 24 x
  // 16 for both 1), 1,656 (enemy pawn: its own-pawn victims dropped as symmetric halves),
  // 3,040 and 2,976 (own and enemy knight), 4,000 and 3,936 (bishops): 17,320. Within the
  // own rook's block, own pawn victims come first, squares 0..55 live (rank 7 is the
  // promotion rank): a2 is the ninth, so 17,328. In Black's view ra8-pa7 is the same row.
  const std::vector<RelationFact> facts = facts_of(s);
  CHECK_EQ(row_text(the_fact(facts, "Ra1-Pa2"), Colour::White), outcome_text(live(27656, 17328)));
  CHECK_EQ(row_text(the_fact(facts, "ra8-pa7"), Colour::Black), outcome_text(live(27656, 17328)));
  // ra8-pa7 in White's view: enemy rook defends enemy pawn on a7 (48):
  // ((7 x 12 + 0) x 2 + 1) x 192 + 48 = 32,496.
  CHECK_EQ(fractal::relation_row(the_fact(facts, "ra8-pa7"), Colour::White, 8).full, 32496);
  // Qd1-Ke1: own queen defends own king on e1 (4): ((8 x 12 + 5) x 2 + 0) x 192 + 4 = 38,788.
  CHECK_EQ(fractal::relation_row(the_fact(facts, "Qd1-Ke1"), Colour::White, 8).full, 38788);
  CHECK(the_map().fate(38788) == RowFate::Live);
  // Every fact is a live input in both views, and White's in White's view are Black's in
  // Black's view, row for row.
  std::vector<std::int32_t> white_in_white;
  std::vector<std::int32_t> black_in_black;
  for (const RelationFact& f : facts) {
    for (const Colour v : {Colour::White, Colour::Black}) {
      const RelationRow r = fractal::relation_row(f, v, 8);
      CHECK(r.outcome == FactOutcome::Live);
      if (f.attacker.colour() == v) (v == Colour::White ? white_in_white : black_in_black).push_back(r.live);
    }
  }
  std::sort(white_in_white.begin(), white_in_white.end());
  std::sort(black_in_black.begin(), black_in_black.end());
  CHECK_EQ(white_in_white.size(), std::size_t{20});
  CHECK_EQ(text(white_in_white), text(black_in_black));
}

TEST(features_hand_worked_e4_d5) {
  // 1. e4 d5, White to move at (0, 4) (tests/test_relations.cpp works out its facts).
  const GameState s = standard_after({{"e2", "e4"}, {"d7", "d5"}});
  const Board& board = *s.multiverse().head(0);
  // White's view: as at the start, but the e-pawn on e4 (28) without its flag, Black's
  // d-pawn on d5 (35) without its flag:
  //   own pawns 8..11, 13..15, 28; enemy pawns 64 + 48..50, 52..55 = 112..114, 116..119,
  //   and 64 + 35 = 99; own pawns' flags 1,800..1,803, 1,805..1,807; enemy pawns' flags
  //   1,904..1,906, 1,908..1,911.
  const std::vector<std::int32_t> pieces_but_pawns =
      runs({{129, 129}, {134, 134}, {249, 249}, {254, 254}, {258, 258}, {261, 261}, {378, 378}, {381, 381},
            {384, 384}, {391, 391}, {504, 504}, {511, 511}, {515, 515}, {635, 635}, {644, 644}, {764, 764},
            {1540, 1540}, {1660, 1660}, {1664, 1664}, {1671, 1671}, {1784, 1784}, {1791, 1791}});
  std::vector<std::int32_t> white = pieces_but_pawns;
  for (const std::int32_t r : runs({{8, 11}, {13, 15}, {28, 28}, {99, 99}, {112, 114}, {116, 119}, {1800, 1803},
                                    {1805, 1807}, {1904, 1906}, {1908, 1911}})) {
    white.push_back(r);
  }
  std::sort(white.begin(), white.end());
  CHECK_EQ(text(rows_of(board, Colour::White)), text(white));
  // Black's view: Black's pieces own and mirrored, so its d-pawn's d7 is d2 (11, gone) and
  // d5 is d4 (27); White's pawns enemy and mirrored, e2 being e7 (52, gone) and e4 e5
  // (36): own pawns 8..10, 12..15, 27; enemy pawns 112..115, 117..119, 64 + 36 = 100;
  // own flags 1,800..1,802, 1,804..1,807; enemy flags 1,904..1,907, 1,909..1,911.
  std::vector<std::int32_t> black = pieces_but_pawns;
  for (const std::int32_t r : runs({{8, 10}, {12, 15}, {27, 27}, {100, 100}, {112, 115}, {117, 119}, {1800, 1802},
                                    {1804, 1807}, {1904, 1907}, {1909, 1911}})) {
    black.push_back(r);
  }
  std::sort(black.begin(), black.end());
  CHECK_EQ(text(rows_of(board, Colour::Black)), text(black));

  const std::vector<RelationFact> facts = facts_of(s);
  // Pe4-pd5, own pawn attacks enemy pawn on d5 (35), White's view:
  // ((0 x 12 + 0) x 2 + 1) x 192 + 35 = 227. Compact: own pawn onto own pawn holds 48
  // same-board rows (squares 8..55) and 16 of both 1; then own pawn onto enemy pawn,
  // squares 8..63: d5 is the 28th, so 64 + 27 = 91.
  // In Black's view it is enemy pawn attacks own pawn on d4 (27), the dropped half:
  // ((1 x 12 + 0) x 2 + 0) x 192 + 27 = 4,635.
  const RelationFact& e4_takes = the_fact(facts, "Pe4-pd5");
  CHECK_EQ(row_text(e4_takes, Colour::White), outcome_text(live(227, 91)));
  CHECK_EQ(row_text(e4_takes, Colour::Black), outcome_text(RelationRow{FactOutcome::SymmetricHalf, 4635, -1}));
  // pd5-Pe4: White's view, the dropped half, enemy pawn onto own pawn on e4 (28): 4,636.
  // Black's view, own pawn onto enemy pawn on view e5 (36): 192 + 36 = 228, compact 92.
  const RelationFact& d5_takes = the_fact(facts, "pd5-Pe4");
  CHECK_EQ(row_text(d5_takes, Colour::White), outcome_text(RelationRow{FactOutcome::SymmetricHalf, 4636, -1}));
  CHECK_EQ(row_text(d5_takes, Colour::Black), outcome_text(live(228, 92)));
  // qd8-pd5, Black's defence from the copy, same board, an input: White's view, enemy
  // queen onto enemy pawn on d5: ((9 x 12 + 0) x 2 + 1) x 192 + 35 = 41,699; Black's view,
  // own queen onto own pawn on d4: ((8 x 12 + 0) x 2 + 0) x 192 + 27 = 36,891.
  const RelationFact& queen_d5 = the_fact(facts, "qd8-pd5");
  CHECK_EQ(fractal::relation_row(queen_d5, Colour::White, 8).full, 41699);
  CHECK_EQ(fractal::relation_row(queen_d5, Colour::Black, 8).full, 36891);
  CHECK(fractal::relation_row(queen_d5, Colour::White, 8).outcome == FactOutcome::Live);
  CHECK(fractal::relation_row(queen_d5, Colour::Black, 8).outcome == FactOutcome::Live);
  // Qd1-Qd1, the queen defending its own earlier self one turn back: time only 1 (class
  // 4), not an input. White's view: own queen onto own queen, zone of d1 = 0 x 4 + 1 = 1,
  // slot 64 + 48 + 1 = 113: ((8 x 12 + 4) x 2 + 0) x 192 + 113 = 38,513, a time-only
  // defence row. Black's view: enemy onto enemy, d1 mirrored to d8, zone 3 x 4 + 1 = 13,
  // slot 125: ((9 x 12 + 4) x 2 + 1) x 192 + 125 = 43,325.
  const RelationFact& queen_self = the_fact(facts, "Qd1-Qd1", 0, 0, -1);
  CHECK_EQ(row_text(queen_self, Colour::White), outcome_text(RelationRow{FactOutcome::NotAnInput, 38513, -1}));
  CHECK_EQ(row_text(queen_self, Colour::Black), outcome_text(RelationRow{FactOutcome::NotAnInput, 43325, -1}));
  CHECK(the_map().fate(38513) == RowFate::TimeOnlyDefence);
  CHECK(the_map().fate(43325) == RowFate::TimeOnlyDefence);
}

TEST(features_hand_worked_two_timelines) {
  // The relation tests' two-timeline position: 1. Nf3 Nf6 2. (0T2)Nf3>>(0T1)f5 (+1T1)e6,
  // White to move; heads (0, 5) and (+1, 4). Rows across boards, zones after the mirror.
  GameState s = standard_after({{"g1", "f3"}, {"g8", "f6"}});
  play(s, 0, 4, "f3", 0, 2, "f5");
  s.submit();
  play_on(s, 1, "e7", "e6");
  s.submit();
  const std::vector<RelationFact> facts = facts_of(s);
  // Nf5-pf7, from +1 onto (0, 4) f7, timeline only 1 (class 1), an attack. White's view:
  // own knight onto enemy pawn, f7's zone 3 x 4 + 2 = 14, slot 78:
  // ((2 x 12 + 0) x 2 + 1) x 192 + 78 = 9,486. Black's view: enemy knight onto own pawn,
  // f7 mirrored to f2, zone 0 x 4 + 2 = 2, slot 66: ((3 x 12 + 0) x 2 + 0) x 192 + 66 = 13,890.
  const RelationFact& knight = the_fact(facts, "Nf5-pf7", 1, -1, 0);
  CHECK_EQ(fractal::relation_row(knight, Colour::White, 8).full, 9486);
  CHECK_EQ(fractal::relation_row(knight, Colour::Black, 8).full, 13890);
  CHECK(fractal::relation_row(knight, Colour::White, 8).outcome == FactOutcome::Live);
  CHECK(fractal::relation_row(knight, Colour::Black, 8).outcome == FactOutcome::Live);
  // Nf5-Nf3, onto its own earlier self on a history board: not an input. White's view:
  // own onto own knight, f3's zone 1 x 4 + 2 = 6, slot 70: ((2 x 12 + 1) x 2 + 0) x 192 +
  // 70 = 9,670.
  CHECK_EQ(row_text(the_fact(facts, "Nf5-Nf3", 1, -1, 0), Colour::White),
           outcome_text(RelationRow{FactOutcome::NotAnInput, 9670, -1}));
  // ra8-ra8 from timeline 0 onto +1's head (through its copy), timeline only 1, a defence
  // onto a head, so an input. White's view: enemy rook onto enemy rook, a8's zone 3 x 4 +
  // 0 = 12, slot 76: ((7 x 12 + 3) x 2 + 1) x 192 + 76 = 33,676. Black's view: own onto
  // own, a8 mirrored to a1, zone 0, slot 64: ((6 x 12 + 3) x 2 + 0) x 192 + 64 = 28,864.
  const RelationFact& rook = the_fact(facts, "ra8-ra8", 0, 1, 0);
  CHECK_EQ(fractal::relation_row(rook, Colour::White, 8).full, 33676);
  CHECK_EQ(fractal::relation_row(rook, Colour::Black, 8).full, 28864);
  CHECK(fractal::relation_row(rook, Colour::White, 8).outcome == FactOutcome::Live);
  CHECK(fractal::relation_row(rook, Colour::Black, 8).outcome == FactOutcome::Live);
  // pa7-pa7 from timeline 0 onto (+1, 3), both 1 (class 7), onto history: not an input.
  // Black's view: own pawn onto own pawn, a7 mirrored to a2, zone 0, slot 64 + 96 = 160:
  // full row 160. White's view: enemy onto enemy, a7's zone 12, slot 172:
  // ((1 x 12 + 0) x 2 + 1) x 192 + 172 = 4,972.
  const RelationFact& pawn = the_fact(facts, "pa7-pa7", 0, 1, -1);
  CHECK_EQ(row_text(pawn, Colour::Black), outcome_text(RelationRow{FactOutcome::NotAnInput, 160, -1}));
  CHECK_EQ(row_text(pawn, Colour::White), outcome_text(RelationRow{FactOutcome::NotAnInput, 4972, -1}));
  // Qd1-Ke1 from timeline 0's copy onto +1's head, both 1, a defence onto a head: an
  // input. White's view: own onto own king, e1's zone 0 x 4 + 2 = 2, slot 162:
  // ((8 x 12 + 5) x 2 + 0) x 192 + 162 = 38,946. Black's view: enemy onto enemy, e1
  // mirrored to e8, zone 14, slot 174: ((9 x 12 + 5) x 2 + 1) x 192 + 174 = 43,758.
  const RelationFact& queen = the_fact(facts, "Qd1-Ke1", 0, 1, -1);
  CHECK_EQ(fractal::relation_row(queen, Colour::White, 8).full, 38946);
  CHECK_EQ(fractal::relation_row(queen, Colour::Black, 8).full, 43758);
  CHECK(fractal::relation_row(queen, Colour::White, 8).outcome == FactOutcome::Live);
  // pe6-Nf5 on +1, same board, an attack. White's view: enemy pawn onto own knight on f5
  // (37): ((1 x 12 + 1) x 2 + 0) x 192 + 37 = 5,029. Black's view: own pawn onto enemy
  // knight on view f4 (29): ((0 x 12 + 1) x 2 + 1) x 192 + 29 = 605.
  const RelationFact& pawn_takes = the_fact(facts, "pe6-Nf5", 1, 0, 0);
  CHECK_EQ(row_text(pawn_takes, Colour::White), outcome_text(live(5029, the_map().live_row(5029))));
  CHECK_EQ(row_text(pawn_takes, Colour::Black), outcome_text(live(605, the_map().live_row(605))));
  CHECK(the_map().live_row(5029) >= 0);
  CHECK(the_map().live_row(605) >= 0);
}

// ==== 5. every input fact of real play has a row ================================================

TEST(features_every_input_fact_of_the_random_games_lands_on_a_live_row_or_a_dropped_half) {
  // Every fact of every turn start of the random games, in both views: an input lands on a
  // live row (relation_row would throw on a dead one), or on the dropped half of a
  // symmetric pair - and then the pair's other half, the same two pieces the other way
  // round on the same board, is a fact too, and live (but for en passant, which is not
  // mutual); a fact that is not an input has no row.
  std::size_t live_facts = 0;
  std::size_t halves = 0;
  std::size_t partners = 0;
  std::size_t en_passant_halves = 0;
  std::size_t not_inputs = 0;
  std::set<std::int32_t> fired;
  for (const Played& game : games()) {
    for (std::size_t turn = 0; turn < game.turn_starts.size(); ++turn) {
      const GameState& s = game.turn_starts[turn];
      const int height = s.multiverse().board_size().height;
      const std::vector<RelationFact> facts = facts_of(s);
      // Same-board attacks by (timeline, attacker square, victim square).
      std::map<std::array<int, 3>, const RelationFact*> attacks;
      for (const RelationFact& f : facts) {
        if (!f.defence() && f.dl == 0 && f.dt == 0) {
          attacks[{f.attacker_timeline, f.attacker_square, f.victim_square}] = &f;
        }
      }
      for (const Colour v : {Colour::White, Colour::Black}) {
        for (const RelationFact& f : facts) {
          const RelationRow r = fractal::relation_row(f, v, height);
          CHECK_EQ(r.full, fractal::relation_full_row(f, v, height));
          if (!fractal::is_input(f)) {
            CHECK(r.outcome == FactOutcome::NotAnInput);
            ++not_inputs;
            continue;
          }
          if (r.outcome == FactOutcome::Live) {
            CHECK_EQ(the_map().full_row(r.live), r.full);
            fired.insert(r.live);
            ++live_facts;
            continue;
          }
          REQUIRE(r.outcome == FactOutcome::SymmetricHalf);
          ++halves;
          if (f.en_passant) {
            ++en_passant_halves;
            continue;
          }
          const auto other = attacks.find({f.attacker_timeline, f.victim_square, f.attacker_square});
          if (other == attacks.end() || other->second->victim != f.attacker || other->second->attacker != f.victim) {
            fail_at(__FILE__, __LINE__, game, turn, "a dropped half without its other half: " + fractal::describe(f));
            continue;
          }
          CHECK(fractal::relation_row(*other->second, v, height).outcome == FactOutcome::Live);
          ++partners;
        }
      }
    }
  }
  // As recorded, over the two views: 293,308 facts on live rows, 4,985 live rows fired;
  // 1,902 on a dropped half, 1,894 of them with their other half and 8 en passant;
  // 232,550 not inputs.
  CHECK(live_facts > 200000);
  CHECK(fired.size() > 4000);
  CHECK(halves > 1000);
  CHECK(en_passant_halves > 0);
  CHECK_EQ(partners + en_passant_halves, halves);
  CHECK(not_inputs > 200000);
}

TEST(features_a_fact_that_contradicts_the_engines_reach_throws) {
  // Facts movegen never makes, built by hand: an input on a row dead by (1), (2) or (3)
  // throws std::logic_error naming the fact; one that is not an input does not.
  const auto fact = [](Piece a, const char* from, int ah, Piece v, const char* to, int vh, int dl, int dt,
                       bool on_head) {
    RelationFact f;
    f.attacker = a;
    f.attacker_square = static_cast<std::int8_t>(sq(from));
    f.attacker_half_turn = ah;
    f.victim = v;
    f.victim_square = static_cast<std::int8_t>(sq(to));
    f.victim_half_turn = vh;
    f.victim_timeline = dl;
    f.victim_on_head = on_head;
    f.dl = dl;
    f.dt = dt;
    return f;
  };
  const Piece white_unicorn(PieceKind::Unicorn, Colour::White);
  const Piece black_knight(PieceKind::Knight, Colour::Black);
  const Piece white_pawn(PieceKind::Pawn, Colour::White);
  const Piece white_rook(PieceKind::Rook, Colour::White);
  const Piece black_rook(PieceKind::Rook, Colour::Black);
  // (1) A unicorn capturing on its own board.
  const RelationFact unicorn = fact(white_unicorn, "a1", 4, black_knight, "b2", 4, 0, 0, true);
  CHECK_THROWS_WITH(fractal::relation_row(unicorn, Colour::White, 8), std::logic_error, "unreached");
  CHECK_THROWS_WITH(fractal::relation_row(unicorn, Colour::Black, 8), std::logic_error, "Ua1 (0,4) -> nb2");
  // (2) A white pawn on e8, its promotion rank, attacked by a knight: in White's view an
  // own pawn on view rank 7, in Black's an enemy pawn on view rank 0.
  const RelationFact on_last_rank = fact(black_knight, "f6", 4, white_pawn, "e8", 4, 0, 0, true);
  CHECK_THROWS_WITH(fractal::relation_row(on_last_rank, Colour::White, 8), std::logic_error, "promotion rank");
  CHECK_THROWS_WITH(fractal::relation_row(on_last_rank, Colour::Black, 8), std::logic_error, "promotion rank");
  // (3) A time-only defence onto a head board.
  const RelationFact time_defence = fact(white_rook, "a1", 4, white_rook, "a1", 2, 0, -1, true);
  CHECK_THROWS_WITH(fractal::relation_row(time_defence, Colour::White, 8), std::logic_error, "time-only defence");
  // The same onto a history board is not an input: no row, no throw. Its full row: own
  // rook onto own rook, time 1, a1's zone 0, slot 112: ((6 x 12 + 3) x 2 + 0) x 192 + 112.
  RelationFact history = time_defence;
  history.victim_on_head = false;
  CHECK_EQ(outcome_text(fractal::relation_row(history, Colour::White, 8)),
           outcome_text(RelationRow{FactOutcome::NotAnInput, 28912, -1}));
  // (4) The dropped half is no contradiction: enemy rook onto own rook on its board.
  const RelationFact half = fact(black_rook, "a8", 4, white_rook, "a1", 4, 0, 0, true);
  CHECK(fractal::relation_row(half, Colour::White, 8).outcome == FactOutcome::SymmetricHalf);
  CHECK(fractal::relation_row(half, Colour::Black, 8).outcome == FactOutcome::Live);
  // Displacements that contradict their boards, and facts no board holds.
  CHECK_THROWS_WITH(fractal::relation_full_row(fact(white_rook, "a1", 4, black_rook, "a8", 2, 0, 0, true),
                                               Colour::White, 8),
                    std::logic_error, "contradicts its boards");
  CHECK_THROWS_WITH(fractal::relation_full_row(fact(white_rook, "a1", 4, black_rook, "a8", 4, 0, -1, true),
                                               Colour::White, 8),
                    std::logic_error, "contradicts its boards");
  CHECK_THROWS_WITH(fractal::relation_full_row(fact(white_rook, "a1", 4, Piece{}, "a8", 4, 0, 0, true),
                                               Colour::White, 8),
                    std::invalid_argument, "without a piece");
  CHECK_THROWS_WITH(fractal::relation_full_row(on_last_rank, Colour::White, 5), std::invalid_argument, "off a board");
  CHECK_THROWS_WITH(fractal::relation_full_row(half, Colour::White, 9), std::invalid_argument, "board height");
}

// ==== 6. roles and placement =====================================================================

TEST(features_displacement_class_edges) {
  // Spec 7.3, "Displacement class": each family's edges, both signs.
  struct Case {
    int dl;
    int dt;
    Displacement d;
  };
  const Case cases[] = {
      {0, 0, Displacement::SameBoard},      {1, 0, Displacement::Timeline1},     {-1, 0, Displacement::Timeline1},
      {2, 0, Displacement::Timeline2},      {-2, 0, Displacement::Timeline2},    {3, 0, Displacement::Timeline3Plus},
      {-3, 0, Displacement::Timeline3Plus}, {7, 0, Displacement::Timeline3Plus}, {0, -1, Displacement::Time1},
      {0, 1, Displacement::Time1},          {0, -2, Displacement::Time2},        {0, -3, Displacement::Time3Plus},
      {0, -6, Displacement::Time3Plus},     {1, -1, Displacement::Both1},        {-1, 1, Displacement::Both1},
      {1, 1, Displacement::Both1},          {2, -1, Displacement::Both2Plus},    {-1, -2, Displacement::Both2Plus},
      {2, 2, Displacement::Both2Plus},      {-5, 3, Displacement::Both2Plus},
  };
  for (const Case& c : cases) {
    CHECK_EQ(std::to_string(c.dl) + "," + std::to_string(c.dt) + " -> " +
                 std::to_string(fractal::class_index(fractal::displacement_class(c.dl, c.dt))),
             std::to_string(c.dl) + "," + std::to_string(c.dt) + " -> " + std::to_string(fractal::class_index(c.d)));
  }
  // The slot: the view square on the same board; 64 + 16 x (class - 1) + zone otherwise.
  CHECK_EQ(fractal::relation_slot(Displacement::SameBoard, 63), 63);
  CHECK_EQ(fractal::relation_slot(Displacement::Timeline1, 0), 64);
  CHECK_EQ(fractal::relation_slot(Displacement::Time1, sq("h8")), 64 + 48 + 15);
  CHECK_EQ(fractal::relation_slot(Displacement::Both2Plus, sq("c3")), 64 + 112 + 5);
}

TEST(features_delta_t_buckets_at_every_edge) {
  // Spec 7.4: the head's half-turn minus the present's; behind when negative; otherwise
  // whole turns rounded up: 0; 1; 2; 3-4; 5+.
  const std::array<PresentDelta, 16> expected = {
      PresentDelta::Behind,      PresentDelta::Behind,      PresentDelta::Behind,      PresentDelta::Zero,
      PresentDelta::One,         PresentDelta::One,         PresentDelta::Two,         PresentDelta::Two,
      PresentDelta::ThreeToFour, PresentDelta::ThreeToFour, PresentDelta::ThreeToFour, PresentDelta::ThreeToFour,
      PresentDelta::FivePlus,    PresentDelta::FivePlus,    PresentDelta::FivePlus,    PresentDelta::FivePlus};
  for (int d = -3; d <= 12; ++d) {
    const PresentDelta got = fractal::present_delta(10 + d, 10);
    CHECK_EQ("d " + std::to_string(d) + " -> " + std::to_string(static_cast<int>(got)),
             "d " + std::to_string(d) + " -> " +
                 std::to_string(static_cast<int>(expected[static_cast<std::size_t>(d + 3)])));
  }
}

TEST(features_head_roles_and_placement_take_every_value) {
  // Multiverse A (above): White to move, the present at half-turn 10.
  //   pos  role       playable   owner (White's view)  distance  state     d  delta t
  //    0   mandatory  mandatory  initial               0         active    0  0
  //   +1   opponent   no         mine                  1         active    1  1  (rounded up)
  //   -1   optional   optional   theirs                1         active    2  1
  //   +2   opponent   no         mine                  2         active    3  2
  //   -2   optional   optional   theirs                2         active    4  2
  //   +3   opponent   no         mine                  3+        active    5  3-4
  //   -3   optional   optional   theirs                3+        active    8  3-4
  //   +4   opponent   no         mine                  3+        active    9  5+
  //   +5   inactive   no         mine                  3+        inactive -1  behind
  //   +6   inactive   optional   mine                  3+        inactive  0  0
  // +6 is the mover's to move, in the present: inactive comes first, and it is optional,
  // not mandatory. In Black's view "mine" and "theirs" exchange; nothing else changes.
  const GameState s = empty_multiverse_a();
  REQUIRE_EQ(s.present(), 10);
  REQUIRE(s.to_move() == Colour::White);
  REQUIRE(s.inactive_timelines() == std::vector<int>({5, 6}));
  struct Row {
    int position;
    HeadRole role;
    Playable playable;
    Owner owner;
    CentreDistance distance;
    TimelineState state;
    PresentDelta delta;
  };
  const Row rows[] = {
      {0, HeadRole::Mandatory, Playable::Mandatory, Owner::Initial, CentreDistance::Zero, TimelineState::Active,
       PresentDelta::Zero},
      {1, HeadRole::Opponent, Playable::No, Owner::Mine, CentreDistance::One, TimelineState::Active, PresentDelta::One},
      {-1, HeadRole::Optional, Playable::Optional, Owner::Theirs, CentreDistance::One, TimelineState::Active,
       PresentDelta::One},
      {2, HeadRole::Opponent, Playable::No, Owner::Mine, CentreDistance::Two, TimelineState::Active, PresentDelta::Two},
      {-2, HeadRole::Optional, Playable::Optional, Owner::Theirs, CentreDistance::Two, TimelineState::Active,
       PresentDelta::Two},
      {3, HeadRole::Opponent, Playable::No, Owner::Mine, CentreDistance::ThreePlus, TimelineState::Active,
       PresentDelta::ThreeToFour},
      {-3, HeadRole::Optional, Playable::Optional, Owner::Theirs, CentreDistance::ThreePlus, TimelineState::Active,
       PresentDelta::ThreeToFour},
      {4, HeadRole::Opponent, Playable::No, Owner::Mine, CentreDistance::ThreePlus, TimelineState::Active,
       PresentDelta::FivePlus},
      {5, HeadRole::Inactive, Playable::No, Owner::Mine, CentreDistance::ThreePlus, TimelineState::Inactive,
       PresentDelta::Behind},
      {6, HeadRole::Inactive, Playable::Optional, Owner::Mine, CentreDistance::ThreePlus, TimelineState::Inactive,
       PresentDelta::Zero},
  };
  std::set<std::pair<int, int>> values;  // (feature, value) seen
  std::set<int> roles;
  for (const Row& r : rows) {
    const std::string at = "timeline " + std::to_string(r.position) + ": ";
    CHECK_EQ(at + std::to_string(static_cast<int>(fractal::head_role(s, r.position))),
             at + std::to_string(static_cast<int>(r.role)));
    roles.insert(static_cast<int>(r.role));
    for (const Colour v : {Colour::White, Colour::Black}) {
      Placement want;
      want.playable = r.playable;
      want.owner = r.owner == Owner::Initial || v == Colour::White ? r.owner
                   : r.owner == Owner::Mine                         ? Owner::Theirs
                                                                    : Owner::Mine;
      want.distance = r.distance;
      want.state = r.state;
      want.delta = r.delta;
      const std::array<int, 5> got = fractal::placement(s, r.position, v).features();
      const std::array<int, 5> wanted = want.features();
      CHECK_EQ(at + text(std::vector<int>(got.begin(), got.end())),
               at + text(std::vector<int>(wanted.begin(), wanted.end())));
      for (const int f : got) values.insert({f < 3 ? 0 : f < 6 ? 1 : f < 10 ? 2 : f < 12 ? 3 : 4, f});
    }
  }
  // Every one of the 18 values and the 4 roles, and the five features one from each group.
  CHECK_EQ(values.size(), std::size_t{18});
  CHECK_EQ(roles.size(), std::size_t{4});
  Placement p;
  p.playable = Playable::Optional;
  p.owner = Owner::Theirs;
  p.distance = CentreDistance::ThreePlus;
  p.state = TimelineState::Inactive;
  p.delta = PresentDelta::FivePlus;
  const std::array<int, 5> offsets = p.features();
  CHECK_EQ(text(std::vector<int>(offsets.begin(), offsets.end())), std::string("2 5 9 11 17"));
  CHECK_THROWS_AS(fractal::placement(s, 7, Colour::White), std::invalid_argument);
  CHECK_THROWS_AS(fractal::head_role(s, -4), std::invalid_argument);
}

TEST(features_past_roles_near_far_and_a_short_branch) {
  // Multiverse A: timeline 0 holds boards 2..10, so 9 and 8 are near (1-2 half-turns
  // behind its head), 7 and 6 far (3-4), 5 and earlier none, and the head itself none.
  // +1, a branch from half-turn 10, has one past board, 10 (near): timeline 0's board at
  // 9 is not +1's past. -1 holds 8..12: 11, 10 near, 9, 8 far. +5 is inactive: none.
  const GameState s = empty_multiverse_a();
  const auto role = [&](int p, int h) { return static_cast<int>(fractal::past_role(s, p, h)); };
  const int none = static_cast<int>(PastRole::None);
  const int near = static_cast<int>(PastRole::Near);
  const int far = static_cast<int>(PastRole::Far);
  // Half-turns 0..11: no board at 0 and 1; 2..5 too far back; 6, 7 far; 8, 9 near; 10 the
  // head; 11 past the head.
  const std::array<int, 12> timeline0 = {none, none, none, none, none, none, far, far, near, near, none, none};
  for (int h = 0; h < 12; ++h) CHECK_EQ("0," + std::to_string(h) + " " + std::to_string(role(0, h)),
                                        "0," + std::to_string(h) + " " + std::to_string(timeline0[static_cast<std::size_t>(h)]));
  CHECK_EQ(role(1, 10), near);
  CHECK_EQ(role(1, 11), none);
  CHECK_EQ(role(1, 9), none);
  CHECK_EQ(role(1, 8), none);
  CHECK_EQ(role(-1, 11), near);
  CHECK_EQ(role(-1, 10), near);
  CHECK_EQ(role(-1, 9), far);
  CHECK_EQ(role(-1, 8), far);
  CHECK_EQ(role(-1, 7), none);
  CHECK_EQ(role(5, 8), none);
  CHECK_EQ(role(6, 10), none);
  CHECK_THROWS_AS(fractal::past_role(s, 9, 2), std::invalid_argument);
}

TEST(features_distance_where_the_game_starts_on_two_timelines) {
  // Spec 7.4: where the game starts on two timelines, -0 and +0 both count 0 and the rest
  // outward. Positions in such a game (t5d/timeline.hpp): -0 is -1, +0 is 0, -1 is -2,
  // +1 is 1, and so on. A hand-built even multiverse of seven timelines, White to move,
  // every head at half-turn 2: -0, +0 at 0; +1, -1 at 1; +2, -2 at 2; +3 at 3+.
  const BoardRef empty = BoardBuilder(BoardSize{}).publish();
  const GameState s = hand_built(true, Colour::White,
                                 {{-1, std::nullopt, 0, 2, 2},
                                  {0, std::nullopt, 0, 2, 2},
                                  {1, Colour::White, 1, 2, 2},
                                  {-2, Colour::Black, 1, 2, 2},
                                  {2, Colour::White, 2, 2, 2},
                                  {-3, Colour::Black, 2, 2, 2},
                                  {3, Colour::White, 3, 2, 2}},
                                 [&](int, int) { return empty; });
  const std::map<int, CentreDistance> expected = {
      {-3, CentreDistance::Two}, {-2, CentreDistance::One}, {-1, CentreDistance::Zero},     {0, CentreDistance::Zero},
      {1, CentreDistance::One},  {2, CentreDistance::Two},  {3, CentreDistance::ThreePlus},
  };
  for (const auto& [p, d] : expected) {
    CHECK_EQ(std::to_string(p) + " " + std::to_string(static_cast<int>(fractal::placement(s, p, Colour::White).distance)),
             std::to_string(p) + " " + std::to_string(static_cast<int>(d)));
  }
  // The engine's Two Timelines start: both central timelines at 0.
  const GameState two = variant_start(variant_named("Standard - Two Timelines"));
  REQUIRE(two.multiverse().even());
  CHECK(fractal::placement(two, -1, Colour::White).distance == CentreDistance::Zero);
  CHECK(fractal::placement(two, 0, Colour::Black).distance == CentreDistance::Zero);
  // And an odd game counts |L|.
  for (int p = -5; p <= 5; ++p) {
    const int expected_bucket = std::abs(p) < 3 ? std::abs(p) : 3;
    CHECK_EQ(static_cast<int>(fractal::centre_distance(p, false)), expected_bucket);
  }
}

// ==== 7. pins ====================================================================================

TEST(features_pin_the_live_row_map) {
  // A hash of the live-row map: every full row's fate in order, then the full row of each
  // compact row, then the gen-1 subset. RECORDED FROM THIS IMPLEMENTATION
  // (src/features.cpp as first written, 3 December 2026), not worked out: the map is part
  // of the feature set (spec 7.3), and a change that moves this changes which rows are
  // live. Record it again only on purpose, with the reason in the gate report.
  const LiveRowMap& m = the_map();
  Fnv f;
  for (int row = 0; row < fractal::kRelationRows; ++row) f.feed(static_cast<long long>(m.fate(row)));
  for (int r = 0; r < m.live_count(); ++r) f.feed(m.full_row(r));
  for (const std::int32_t r : m.gen1_rows()) f.feed(r);
  CHECK_EQ(f.h, std::uint64_t{33311638296166437ull});
}

TEST(features_pin_the_rows_of_the_random_games) {
  // Every fact of every turn start of the random games, in White's view then Black's: its
  // outcome, full row and compact row, hashed in the facts' order, and the totals.
  // RECORDED FROM THIS IMPLEMENTATION (3 December 2026), not worked out; it holds a later,
  // faster featuriser equal to this one. Record it again only on purpose.
  Fnv f;
  std::array<std::size_t, 3> outcomes{};
  std::size_t gen1_live = 0;
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) {
      const int height = s.multiverse().board_size().height;
      const std::vector<RelationFact> facts = facts_of(s);
      for (const Colour v : {Colour::White, Colour::Black}) {
        f.feed(static_cast<long long>(facts.size()));
        for (const RelationFact& x : facts) {
          const RelationRow r = fractal::relation_row(x, v, height);
          f.feed(static_cast<long long>(r.outcome));
          f.feed(r.full);
          f.feed(r.live);
          ++outcomes[static_cast<std::size_t>(r.outcome)];
          if (r.outcome == FactOutcome::Live && fractal::is_gen1_kind(x.attacker.kind()) &&
              fractal::is_gen1_kind(x.victim.kind())) {
            ++gen1_live;
          }
        }
      }
    }
  }
  // Both views together: 293,308 facts on live rows (268,302 of them between gen-1
  // kinds), 232,550 that are not inputs, 1,902 on the dropped half of a symmetric pair.
  CHECK_EQ(outcomes[static_cast<std::size_t>(FactOutcome::Live)], std::size_t{293308});
  CHECK_EQ(outcomes[static_cast<std::size_t>(FactOutcome::NotAnInput)], std::size_t{232550});
  CHECK_EQ(outcomes[static_cast<std::size_t>(FactOutcome::SymmetricHalf)], std::size_t{1902});
  CHECK_EQ(gen1_live, std::size_t{268302});
  CHECK_EQ(f.h, std::uint64_t{128716736352702987ull});
}

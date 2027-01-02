// Fractal provenance: copied from Temporal-5D (https://github.com/Silicon-Spider/temporal-5d)
//   source: engine/src/movegen.cpp
//   commit: c8a9c490bfde650466609531f8083d69513c6036
//   copied: 2026-11-08 (Fractal spec 3.1 and 3.4; decisions NR1, NR5)
//   state:  changed: a board's moves are listed from its surroundings, read once (class BoardList); the copied
//           functions stay as the reference (generate_moves_plainly; see PROVENANCE.md, "Changes since the copy")
// Pseudo-legal move generation (see t5d/movegen.hpp). Rule IDs refer to the
// rules reference, docs/rules/README.md. Written from that reference and the
// design spec; no other implementation was consulted.

#include "t5d/movegen.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <new>
#include <span>
#include <type_traits>

#include "t5d/geometry.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"

namespace t5d {

namespace {

// ---- in-board attack patterns (for castling's S2 test) ---------------------------

struct Step2 {
  int x;
  int y;
};

constexpr std::array<Step2, 4> kOrthogonal = {{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
constexpr std::array<Step2, 4> kDiagonal = {{{-1, -1}, {-1, 1}, {1, -1}, {1, 1}}};
constexpr std::array<Step2, 8> kKnight2D = {
    {{-2, -1}, {-2, 1}, {2, -1}, {2, 1}, {-1, -2}, {1, -2}, {-1, 2}, {1, 2}}};
constexpr std::array<Step2, 8> kKing2D = {
    {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, -1}, {1, 0}, {1, 1}}};

constexpr bool slides_orthogonally(PieceKind k) noexcept {
  return k == PieceKind::Rook || k == PieceKind::Queen || k == PieceKind::RoyalQueen ||
         k == PieceKind::Princess;
}
constexpr bool slides_diagonally(PieceKind k) noexcept {
  return k == PieceKind::Bishop || k == PieceKind::Queen || k == PieceKind::RoyalQueen ||
         k == PieceKind::Princess;
}

// ---- the generator's context ---------------------------------------------------------

// Bounds of every board in the multiverse: a slide that leaves them can never
// meet a board again (timelines are contiguous; half-turns are >= 0). O(1):
// the multiverse keeps its latest half-turn.
struct Bounds {
  int min_timeline = 0;
  int max_timeline = -1;
  int max_half_turn = -1;
};

Bounds bounds_of(const Multiverse& mv) noexcept {
  Bounds b;
  if (mv.empty()) return b;
  b.min_timeline = mv.min_timeline();
  b.max_timeline = mv.max_timeline();
  b.max_half_turn = mv.latest_half_turn();
  return b;
}

// The board at a place, and whether it is a history board (L5: not the
// latest of its timeline).
struct Place {
  const Board* board = nullptr;  // nullptr: void (L6)
  bool history = false;
  int half_turn = 0;
};

struct Gen {
  // The state whose action the moves belong to; nullptr for append_moves_of
  // (no action: the optional-board castling option is not applied).
  const GameState* state;
  const Multiverse& mv;
  const RuleOptions& rules;
  MoveList& out;
  Colour mover;
  BoardSize size;
  Bounds bounds;
  // The inactive timelines, ascending: read only under
  // inactive_history_is_destination = false (Q20).
  std::span<const int> inactive;
  // Whether the ruleset leaves every landing, branching and cross-board
  // promotion option at its default (plain_rules): then the hot functions'
  // kPlain instantiation runs, which reads none of them.
  bool plain = true;
  // The source: timeline p's playable board, at half-turn h.
  int p = 0;
  int h = 0;
  const Board* board = nullptr;
  // The geometric relations to collect, if any (the functions' kRel
  // instantiation; t5d/movegen.hpp, GeometricRelation).
  RelationList* relations = nullptr;
  bool want_defence = false;
  bool want_xray = false;
  bool want_pin = false;
};

inline Place place_at(const Gen& g, int timeline, int half_turn) noexcept {
  if (timeline < g.bounds.min_timeline || timeline > g.bounds.max_timeline) return Place{};
  const Timeline* t = g.mv.timeline(timeline);
  if (!t->contains(half_turn)) return Place{};
  return Place{t->board_at(half_turn), half_turn != t->last_half_turn(), half_turn};
}

inline Place place_after(const Gen& g, Vec4 v) noexcept {
  if (v.physical()) return Place{g.board, false, g.h};
  return place_at(g, g.p + v.l, g.h + 2 * v.t);
}

// The functions below that probe places are compiled twice. kPlain = true is
// for a ruleset that leaves the options read per probe at their defaults -
// turn_zero_reachable (Q8), inactive_history_is_destination (Q20),
// earlier_playable_jump_branches (J3) and brawn_cross_board_promotion (Q17) -
// as the standard rules do: that instantiation reads none of them, so they
// cost the standard rules nothing. kPlain = false reads them.
constexpr bool plain_rules(const RuleOptions& r) noexcept {
  return r.turn_zero_reachable && r.inactive_history_is_destination &&
         !r.earlier_playable_jump_branches && r.brawn_cross_board_promotion;
}

// Whether a piece may land on the board at `place` on `timeline`: any board
// but, under the ruleset's alternatives, a turn-zero history board (Q8) or a
// history board of an inactive timeline (Q20).
template <bool kPlain>
inline bool landable([[maybe_unused]] const Gen& g, [[maybe_unused]] const Place& place,
                     [[maybe_unused]] int timeline) noexcept {
  if constexpr (kPlain) {
    return true;
  } else {
    if (!place.history) return true;
    if (!g.rules.turn_zero_reachable && turn_of(place.half_turn) == 0) return false;
    if (!g.rules.inactive_history_is_destination &&
        std::binary_search(g.inactive.begin(), g.inactive.end(), timeline)) {
      return false;
    }
    return true;
  }
}

template <bool kPlain>
inline Move make_move(const Gen& g, int from, Piece piece, const Place& place, int timeline,
                      int to, Piece captured) noexcept {
  Move m;
  m.from_timeline = g.p;
  m.from_half_turn = g.h;
  m.to_timeline = timeline;
  m.to_half_turn = place.half_turn;
  m.from_square = static_cast<std::int8_t>(from);
  m.to_square = static_cast<std::int8_t>(to);
  m.piece = piece;
  m.captured = captured;
  // J3: a move branches iff it lands on a history board - or, under the Quick
  // Rules' literal reading (earlier_playable_jump_branches), at any earlier
  // turn than it started.
  bool branches = place.history;
  if constexpr (!kPlain) {
    branches = branches || (g.rules.earlier_playable_jump_branches && place.half_turn < g.h);
  }
  m.flags = static_cast<std::uint8_t>((captured.empty() ? 0 : Move::kCapture) |
                                      (branches ? Move::kBranching : 0));
  return m;
}

// A geometric relation of the piece on `from` (the source board) to square
// `to` of the board at `place` on `timeline`.
inline void push_relation(Gen& g, int from, const Place& place, int timeline, int to,
                          GeometricRelation::Kind kind) {
  GeometricRelation r;
  r.from_timeline = g.p;
  r.from_half_turn = g.h;
  r.to_timeline = timeline;
  r.to_half_turn = place.half_turn;
  r.from_square = static_cast<std::int8_t>(from);
  r.to_square = static_cast<std::int8_t>(to);
  r.kind = kind;
  g.relations->push_back(r);
}

// The first piece a slide stopped on, when it is a pin's candidate (an enemy
// that is not royal - t5d/movegen.hpp, GeometricRelation::Kind::Pin): where it
// stands.
struct PinFirst {
  int timeline = 0;
  int half_turn = 0;
  int square = kNoSquare;
};

// A pawn's or brawn's move: one per promotion piece when it promotes (S8),
// else one.
inline void push_pawnlike(Gen& g, Move m, bool promotes) {
  if (!promotes) {
    g.out.push_back(m);
    return;
  }
  m.flags = static_cast<std::uint8_t>(m.flags | Move::kPromotion);
  for (const PieceKind k : PromotionSet::kOrder) {
    if (!g.rules.promotions.contains(k)) continue;
    m.promotion = k;
    g.out.push_back(m);
  }
}

// ---- sliders (J7, J8; Q18, Q19) --------------------------------------------------------

// X-ray (t5d/movegen.hpp, GeometricRelation): a slide along `d` from the
// source square `from` has stopped on a piece at (x, y, l, ht); the ray goes on
// past it as if it were empty, under the slide's own rules, to the next piece.
// With `pin` (the first piece a pin's candidate) the next piece also decides
// the pin: an enemy royal piece there, landable, pins the first.
template <bool kPlain>
void xray(Gen& g, int from, Piece piece, Vec4 d, int x, int y, int l, int ht,
          const PinFirst* pin) {
  const bool physical = d.physical();
  const bool past_self_passes = !g.rules.past_self_blocks && d.x == 0 && d.y == 0 && d.l == 0;
  for (;;) {
    x += d.x;
    y += d.y;
    l += d.l;
    ht += 2 * d.t;
    if (!g.size.contains(x, y)) return;
    Place place{g.board, false, g.h};
    if (!physical) {
      if (l < g.bounds.min_timeline || l > g.bounds.max_timeline || ht < 0 ||
          ht > g.bounds.max_half_turn) {
        return;
      }
      place = place_at(g, l, ht);
      if (place.board == nullptr) {
        if (g.rules.sliders_cross_void) continue;
        return;
      }
    }
    const int to = make_square(x, y);
    const Piece occupant = place.board->at(to);
    if (occupant.empty()) continue;
    if (past_self_passes && occupant.colour() == g.mover && occupant.kind() == piece.kind()) {
      continue;  // Q19's alternative: a past self is never in the way
    }
    if (landable<kPlain>(g, place, l)) {
      if (g.want_xray) push_relation(g, from, place, l, to, GeometricRelation::Kind::XRay);
      if (pin != nullptr && occupant.colour() != g.mover && occupant.royal()) {
        push_relation(g, from, Place{nullptr, false, pin->half_turn}, pin->timeline, pin->square,
                      GeometricRelation::Kind::Pin);
      }
    }
    return;
  }
}

template <bool kPlain, bool kRel>
void slide(Gen& g, int from, Piece piece, Vec4 d) {
  const bool physical = d.physical();
  // Q19: only a slide straight back in time on its own square and timeline can
  // meet the piece's own earlier self.
  const bool past_self_passes = !g.rules.past_self_blocks && d.x == 0 && d.y == 0 && d.l == 0;
  int x = file_of(from);
  int y = rank_of(from);
  int l = g.p;
  int ht = g.h;
  for (;;) {
    x += d.x;
    y += d.y;
    l += d.l;
    ht += 2 * d.t;
    if (!g.size.contains(x, y)) return;
    Place place{g.board, false, g.h};
    if (!physical) {
      if (l < g.bounds.min_timeline || l > g.bounds.max_timeline || ht < 0 ||
          ht > g.bounds.max_half_turn) {
        return;  // beyond every board
      }
      place = place_at(g, l, ht);
      if (place.board == nullptr) {
        if (g.rules.sliders_cross_void) continue;  // Q18's dissent
        return;                                    // J8: void blocks
      }
    }
    const int to = make_square(x, y);
    const Piece occupant = place.board->at(to);
    if (occupant.empty()) {
      if (landable<kPlain>(g, place, l)) {
        g.out.push_back(make_move<kPlain>(g, from, piece, place, l, to, Piece{}));
      }
      continue;
    }
    if (occupant.colour() == g.mover) {
      if (past_self_passes && occupant.kind() == piece.kind()) continue;
      if constexpr (kRel) {
        if (g.want_defence && landable<kPlain>(g, place, l)) {
          push_relation(g, from, place, l, to, GeometricRelation::Kind::Defence);
        }
        if (g.want_xray) xray<kPlain>(g, from, piece, d, x, y, l, ht, nullptr);
      }
      return;
    }
    if (landable<kPlain>(g, place, l)) {
      g.out.push_back(make_move<kPlain>(g, from, piece, place, l, to, occupant));
    }
    if constexpr (kRel) {
      // An enemy that is not royal may be pinned: the ray goes on to decide it.
      const bool pin = g.want_pin && !occupant.royal();
      if (g.want_xray || pin) {
        const PinFirst first{l, place.half_turn, to};
        xray<kPlain>(g, from, piece, d, x, y, l, ht, pin ? &first : nullptr);
      }
    }
    return;
  }
}

// ---- leapers and steppers (4.4, 4.5, 4.12) ------------------------------------------

template <bool kPlain, bool kRel>
void leap(Gen& g, int from, Piece piece, Vec4 d) {
  const int x = file_of(from) + d.x;
  const int y = rank_of(from) + d.y;
  if (!g.size.contains(x, y)) return;
  const Place place = place_after(g, d);
  // J2, L6: no landing on void.
  if (place.board == nullptr || !landable<kPlain>(g, place, g.p + d.l)) return;
  const int to = make_square(x, y);
  const Piece occupant = place.board->at(to);
  if (!occupant.empty() && occupant.colour() == g.mover) {
    if constexpr (kRel) {
      if (g.want_defence) {
        push_relation(g, from, place, g.p + d.l, to, GeometricRelation::Kind::Defence);
      }
    }
    return;
  }
  g.out.push_back(make_move<kPlain>(g, from, piece, place, g.p + d.l, to, occupant));
}

// ---- pawns and brawns (4.6, 4.7, S7, S8; Q14-Q17) ------------------------------------

inline bool takes_part_in_en_passant(const RuleOptions& r, PieceKind k) noexcept {
  return k == PieceKind::Pawn || (r.en_passant_brawns && k == PieceKind::Brawn);
}

template <bool kPlain, bool kRel>
void pawnlike(Gen& g, int from, Piece piece) {
  const bool brawn = piece.kind() == PieceKind::Brawn;
  const int fy = geometry::forward_rank(g.mover);
  const int fl = geometry::forward_timeline(g.mover);
  const int x0 = file_of(from);
  const int y0 = rank_of(from);
  const int last = g.mover == Colour::White ? g.size.height - 1 : 0;
  const bool can_promote = !brawn || g.rules.brawns_promote;
  // S8: on reaching the last rank (Q17: a brawn arriving there from another
  // board only under brawn_cross_board_promotion).
  const auto promotes = [&](int y, [[maybe_unused]] bool across) {
    if constexpr (kPlain) {
      return can_promote && y == last;
    } else {
      return can_promote && y == last &&
             (!across || !brawn || g.rules.brawn_cross_board_promotion);
    }
  };
  const int home = g.mover == Colour::White ? 1 : g.size.height - 2;
  const bool double_right = g.rules.double_step_right == DoubleStepRight::UnmovedFlag
                                ? piece.unmoved()
                                : y0 == home;

  // Forward along the rank, within the board: one step, or two (4.6).
  if (g.size.contains(x0, y0 + fy) && g.board->at(x0, y0 + fy).empty()) {
    const Place here{g.board, false, g.h};
    const int to1 = make_square(x0, y0 + fy);
    push_pawnlike(g, make_move<kPlain>(g, from, piece, here, g.p, to1, Piece{}),
                  promotes(y0 + fy, false));
    if (double_right && g.size.contains(x0, y0 + 2 * fy) &&
        g.board->at(x0, y0 + 2 * fy).empty()) {
      Move m = make_move<kPlain>(g, from, piece, here, g.p, make_square(x0, y0 + 2 * fy), Piece{});
      m.flags = static_cast<std::uint8_t>(m.flags | Move::kDoubleStep);
      push_pawnlike(g, m, promotes(y0 + 2 * fy, false));
    }
  }

  // Forward along the timeline: the same square and half-turn on the
  // forward-adjacent timeline (one step), or the next one (two steps, through
  // the in-between timeline's board). Branches when the board is history (J3).
  const Place one = place_at(g, g.p + fl, g.h);
  const bool one_empty = one.board != nullptr && one.board->at(from).empty();
  if (one_empty && landable<kPlain>(g, one, g.p + fl)) {
    push_pawnlike(g, make_move<kPlain>(g, from, piece, one, g.p + fl, from, Piece{}),
                  promotes(y0, true));
  }
  if (double_right && g.rules.timeline_double_step) {
    const bool passable = one.board != nullptr ? one_empty : g.rules.double_step_over_void;
    if (passable) {
      const Place two = place_at(g, g.p + 2 * fl, g.h);
      if (two.board != nullptr && landable<kPlain>(g, two, g.p + 2 * fl) &&
          two.board->at(from).empty()) {
        Move m = make_move<kPlain>(g, from, piece, two, g.p + 2 * fl, from, Piece{});
        m.flags = static_cast<std::uint8_t>(m.flags | Move::kDoubleStep);
        push_pawnlike(g, m, promotes(y0, true));
      }
    }
  }

  // Captures: only onto an enemy piece. (A piece of the mover's there is
  // defended: the capture the pawn would make if it were an enemy.)
  const auto capture = [&](Vec4 v) {
    const int x = x0 + v.x;
    const int y = y0 + v.y;
    if (!g.size.contains(x, y)) return;
    const Place place = place_after(g, v);
    if (place.board == nullptr || !landable<kPlain>(g, place, g.p + v.l)) return;
    const int to = make_square(x, y);
    const Piece occupant = place.board->at(to);
    if (occupant.empty()) return;
    if (occupant.colour() == g.mover) {
      if constexpr (kRel) {
        if (g.want_defence) {
          push_relation(g, from, place, g.p + v.l, to, GeometricRelation::Kind::Defence);
        }
      }
      return;
    }
    push_pawnlike(g, make_move<kPlain>(g, from, piece, place, g.p + v.l, to, occupant),
                  promotes(y, !v.physical()));
  };
  const auto v4 = [](int x, int y, int l, int t) {
    return Vec4{static_cast<std::int8_t>(x), static_cast<std::int8_t>(y),
                static_cast<std::int8_t>(l), static_cast<std::int8_t>(t)};
  };
  // Pawn and brawn alike: forward rank and +-1 file; forward timeline and +-1 turn.
  capture(v4(-1, fy, 0, 0));
  capture(v4(1, fy, 0, 0));
  capture(v4(0, 0, fl, -1));
  capture(v4(0, 0, fl, 1));
  if (brawn) {
    // 4.7: forward rank and +-1 turn; forward timeline and +-1 file.
    capture(v4(0, fy, 0, -1));
    capture(v4(0, fy, 0, 1));
    capture(v4(-1, 0, fl, 0));
    capture(v4(1, 0, fl, 0));
    // Q14: forward rank and forward timeline together (the Guide's literal
    // reading, the default).
    if (g.rules.brawn_rank_timeline_capture) capture(v4(0, fy, fl, 0));
  }

  // En passant (S7): within this board only, onto the square a double step
  // passed on the move that created this board.
  const int ep = g.board->en_passant();
  if (ep != kNoSquare && takes_part_in_en_passant(g.rules, piece.kind()) &&
      rank_of(ep) == y0 + fy && (file_of(ep) == x0 - 1 || file_of(ep) == x0 + 1) &&
      g.board->at(ep).empty()) {
    const int victim_square = make_square(file_of(ep), rank_of(ep) - fy);
    const Piece victim = g.board->at(victim_square);
    if (!victim.empty() && victim.colour() != g.mover &&
        takes_part_in_en_passant(g.rules, victim.kind())) {
      Move m = make_move<kPlain>(g, from, piece, Place{g.board, false, g.h}, g.p, ep, victim);
      m.flags = static_cast<std::uint8_t>(m.flags | Move::kEnPassant);
      m.aux_square = static_cast<std::int8_t>(victim_square);
      push_pawnlike(g, m, promotes(rank_of(ep), false));
    }
  }
}

// ---- castling (S1-S5; Q21) ----------------------------------------------------------------

template <bool kPlain>
void castling(Gen& g, int from, Piece king) {
  // S4: only a royal king castles - never a common king (which, besides, never
  // carries the unmoved flag: 5DFEN tracks it on pawns, rooks, kings and
  // brawns only) and never a royal queen.
  if (king.kind() != PieceKind::King) return;
  if (!king.unmoved()) return;  // S2: the king has not moved
  if (!g.rules.castling_on_optional_boards && g.state != nullptr && !g.state->mandatory(g.p)) {
    return;
  }
  const int kx = file_of(from);
  const int ky = rank_of(from);
  if (!g.rules.castling_any_rank && ky != (g.mover == Colour::White ? 0 : g.size.height - 1)) {
    return;  // S5's alternative
  }
  const Colour enemy = opposite(g.mover);
  if (attacked_on_board(*g.board, from, enemy)) return;  // S2: the king's square
  const int min_distance = g.rules.castling_rook_two_away ? 2 : 3;
  for (const int dir : {-1, 1}) {
    // The rook: an unmoved rook of the mover's on the king's rank, at least
    // two squares away (S5); with the squares between required empty (S2), the
    // first piece in that direction.
    int rook_x = -1;
    for (int x = kx + dir; x >= 0 && x < g.size.width; x += dir) {
      const Piece q = g.board->at(x, ky);
      if (q.empty()) continue;
      if (q.kind() == PieceKind::Rook && q.colour() == g.mover && q.unmoved() &&
          (x - kx) * dir >= min_distance) {
        rook_x = x;
        break;
      }
      if (g.rules.castling_empty_between) break;  // a piece between king and rook
    }
    if (rook_x < 0) continue;
    // The king moves two squares towards the rook; the rook to the square the
    // king crossed (S1). A rook two squares away is landed on (S5, inferred).
    const int king_to = kx + 2 * dir;
    const int rook_to = kx + dir;
    if (!g.board->at(rook_to, ky).empty()) continue;
    if (king_to != rook_x && !g.board->at(king_to, ky).empty()) continue;
    // S2: the square the king crosses.
    if (attacked_on_board(*g.board, make_square(rook_to, ky), enemy)) continue;
    // S3's alternative: the king's destination.
    if (g.rules.castling_destination_test &&
        attacked_on_board(*g.board, make_square(king_to, ky), enemy)) {
      continue;
    }
    // Q21's alternative: the squares the rook crosses.
    if (g.rules.castling_rook_path_test) {
      bool attacked = false;
      for (int x = rook_x - dir; x != rook_to; x -= dir) {
        if (attacked_on_board(*g.board, make_square(x, ky), enemy)) attacked = true;
      }
      if (attacked) continue;
    }
    Move m = make_move<kPlain>(g, from, king, Place{g.board, false, g.h}, g.p,
                       make_square(king_to, ky), Piece{});
    m.flags = static_cast<std::uint8_t>(m.flags | Move::kCastle);
    m.aux_square = static_cast<std::int8_t>(make_square(rook_x, ky));
    g.out.push_back(m);
  }
}

// ---- dispatch ------------------------------------------------------------------------------

template <bool kPlain, bool kRel>
void piece_moves(Gen& g, int square, Piece piece) {
  switch (piece.kind()) {
    case PieceKind::Pawn:
    case PieceKind::Brawn:
      pawnlike<kPlain, kRel>(g, square, piece);
      break;
    case PieceKind::Knight:
      for (const Vec4 v : geometry::knight_leaps()) leap<kPlain, kRel>(g, square, piece, v);
      break;
    case PieceKind::King:
      for (const Vec4 v : geometry::all_directions()) leap<kPlain, kRel>(g, square, piece, v);
      castling<kPlain>(g, square, piece);
      break;
    case PieceKind::CommonKing:
      for (const Vec4 v : geometry::all_directions()) leap<kPlain, kRel>(g, square, piece, v);
      break;
    default:
      for (const Vec4 v : geometry::slider_directions(piece.kind())) {
        slide<kPlain, kRel>(g, square, piece, v);
      }
      break;
  }
}

// ---- a board's moves, its surroundings read once (Fractal) -------------------------------------
//
// The functions above ask, for every piece and every direction it has, whether a board lies there and which. The answer
// is the same for every piece of the board, and most directions lead to none. So the boards around the source are looked
// up once; the directions that lead to no board are struck out of every piece's set together, as those that leave the
// board from the piece's square are; and what stands on a square is read from the boards' bitboards. The moves are the
// same ones in the same order (tests/test_fast_listing.cpp holds the two equal). For a ruleset that plain_rules() and
// the two options of slide() leave at their defaults (quick_rules); any other goes the way of the functions above.

// A set of directions: bits by their place in kUnitDirections or kKnightLeaps.
using Directions = std::array<std::uint64_t, 2>;

// The places around a board, by timelines and turns away, -2 to 2 each.
constexpr std::size_t kAround = 25;
constexpr std::size_t around(int l, int t) noexcept {
  return static_cast<std::size_t>((l + 2) * 5 + t + 2);
}
constexpr std::size_t kHere = around(0, 0);

struct Step {
  std::uint8_t place = 0;  // around(l, t)
  std::uint8_t ray = 0;    // the same among the nine nearest, for a slide's places further on
  std::int8_t x = 0;
  std::int8_t y = 0;
  std::int8_t squares = 0;  // what it adds to a square's index
};

template <std::size_t N>
constexpr std::array<Step, N> steps_of(const std::array<Vec4, N>& vectors) noexcept {
  std::array<Step, N> out{};
  for (std::size_t i = 0; i < N; ++i) {
    const Vec4 v = vectors[i];
    out[i] = Step{static_cast<std::uint8_t>(around(v.l, v.t)),
                  static_cast<std::uint8_t>((v.l + 1) * 3 + v.t + 1), v.x, v.y,
                  static_cast<std::int8_t>(v.x + 8 * v.y)};
  }
  return out;
}

template <std::size_t N, class Keep>
constexpr Directions directions_where(const std::array<Vec4, N>& vectors, Keep keep) noexcept {
  Directions out{};
  for (std::size_t i = 0; i < N; ++i) {
    if (keep(vectors[i])) out[i / 64] |= std::uint64_t{1} << (i % 64);
  }
  return out;
}

// One kind of steps (the 80 unit directions, or the 48 knight leaps), and which of them lead to a place, and stay on the
// board from a square with so much room on each side (a room of more than two counts as two).
template <std::size_t N>
struct StepTable {
  std::array<Step, N> steps{};
  std::array<Directions, kAround> to{};
  std::array<Directions, 9> file{};  // by 3 x the room below + the room above
  std::array<Directions, 9> rank{};

  constexpr explicit StepTable(const std::array<Vec4, N>& vectors) noexcept : steps(steps_of(vectors)) {
    for (std::size_t p = 0; p < kAround; ++p) {
      to[p] = directions_where(vectors, [&](Vec4 v) { return around(v.l, v.t) == p; });
    }
    for (int r = 0; r < 9; ++r) {
      const auto fits = [&](int d) { return -d <= r / 3 && d <= r % 3; };
      file[static_cast<std::size_t>(r)] = directions_where(vectors, [&](Vec4 v) { return fits(v.x); });
      rank[static_cast<std::size_t>(r)] = directions_where(vectors, [&](Vec4 v) { return fits(v.y); });
    }
  }
};
constexpr StepTable<geometry::kUnitCount> kUnits(geometry::kUnitDirections);
constexpr StepTable<geometry::kKnightCount> kLeaps(geometry::kKnightLeaps);

constexpr bool quick_rules(const RuleOptions& r) noexcept {
  return plain_rules(r) && !r.sliders_cross_void && r.past_self_blocks;
}

class BoardList {
 public:
  explicit BoardList(Gen& g) noexcept
      : g_(g), fy_(geometry::forward_rank(g.mover)), fl_(geometry::forward_timeline(g.mover)) {}

  // Every move of the source g_ holds, in board_moves_of's order.
  void list() {
    look_around();
    const std::uint64_t own = here().own;
    for (std::uint64_t bits = own; bits != 0; bits &= bits - 1) {
      const int square = std::countr_zero(bits);
      const Piece piece = g_.board->at(square);
      base_.from_square = static_cast<std::int8_t>(square);
      base_.piece = piece;
      switch (piece.kind()) {
        case PieceKind::Pawn:
        case PieceKind::Brawn: pawnlike(square, piece); break;
        case PieceKind::Knight: leaps(square, inside(kLeaps, square, leads_[1]), kLeaps.steps.data()); break;
        case PieceKind::King:
          leaps(square, inside(kUnits, square, leads_[0]), kUnits.steps.data());
          if (may_castle(square, piece)) {
            hand_over();
            castling<true>(g_, square, piece);
          }
          break;
        case PieceKind::CommonKing:
          leaps(square, inside(kUnits, square, leads_[0]), kUnits.steps.data());
          break;
        default: {
          Directions open = inside(kUnits, square, leads_[0]);
          const Directions kind = slides_along(piece.kind());
          open[0] &= kind[0];
          open[1] &= kind[1];
          slides(square, open);
          break;
        }
      }
    }
    hand_over();
  }

 private:
  // A board around the source. No board there: null, and the rest is not set. (None of these has a value before it is
  // looked up: three kilobytes to clear for each list, otherwise.)
  struct Near {
    const Board* board;
    std::uint64_t own;  // the mover's pieces
    std::uint64_t occupied;
    int timeline;
    int half_turn;
    std::uint8_t flags;  // a move that lands there: branching on a history board (J3)
  };
  // A slide's places from the second on, each looked up when a slide first comes so far.
  struct Ray {
    int known;
    bool ended;
    std::array<Near, 6> at;
  };

  static constexpr Directions slides_along(PieceKind k) noexcept {
    // The unit directions stand by the axes they move along: 8, 24, 32 and 16 of them (t5d/geometry.hpp).
    constexpr std::uint64_t rook = 0xFF;
    constexpr std::uint64_t bishop = 0xFFFFFF00;
    constexpr std::uint64_t unicorn = 0xFFFFFFFF00000000;
    constexpr std::uint64_t dragon = 0xFFFF;
    switch (k) {
      case PieceKind::Rook: return {rook, 0};
      case PieceKind::Bishop: return {bishop, 0};
      case PieceKind::Unicorn: return {unicorn, 0};
      case PieceKind::Dragon: return {0, dragon};
      case PieceKind::Princess: return {rook | bishop, 0};
      case PieceKind::Queen:
      case PieceKind::RoyalQueen: return {rook | bishop | unicorn, dragon};
      default: return {0, 0};
    }
  }

  const Near& here() const noexcept { return near_[kHere]; }

  void set(Near& n, const Board* board, int timeline, int half_turn, bool history) const noexcept {
    n.board = board;
    n.own = board->pieces(g_.mover);
    n.occupied = board->occupied();
    n.timeline = timeline;
    n.half_turn = half_turn;
    n.flags = history ? Move::kBranching : 0;
  }
  bool set(Near& n, int timeline, int half_turn) const noexcept {
    const Place place = place_at(g_, timeline, half_turn);
    if (place.board == nullptr) return false;
    set(n, place.board, timeline, half_turn, place.history);
    return true;
  }

  void look_around() noexcept {
    base_.from_timeline = g_.p;
    base_.from_half_turn = g_.h;
    leads_ = {};
    two_known_ = false;
    for (Ray& r : rays_) {
      r.known = 0;
      r.ended = false;
    }
    // Two away only a knight leaps (and a pawn's double step on the timeline axis, two()).
    const int far = g_.board->pieces(g_.mover, PieceKind::Knight) != 0 ? 2 : 1;
    for (int l = -far; l <= far; ++l) {
      const int timeline = g_.p + l;
      const bool there = timeline >= g_.bounds.min_timeline && timeline <= g_.bounds.max_timeline;
      const Timeline* t = there ? g_.mv.timeline(timeline) : nullptr;
      const int first = there ? t->first_half_turn() : 0;
      const int last = there ? t->last_half_turn() : -1;
      for (int turns = -far; turns <= far; ++turns) {
        const std::size_t at = around(l, turns);
        const int half_turn = g_.h + 2 * turns;
        if (half_turn < first || half_turn > last) {
          near_[at].board = nullptr;
          continue;
        }
        set(near_[at], t->board_at(half_turn), timeline, half_turn, half_turn != last);
        leads_[0][0] |= kUnits.to[at][0];
        leads_[0][1] |= kUnits.to[at][1];
        leads_[1][0] |= kLeaps.to[at][0];
      }
    }
  }

  // Those of `leads` that stay on the board from `square`.
  template <std::size_t N>
  Directions inside(const StepTable<N>& table, int square, const Directions& leads) const noexcept {
    const int x = file_of(square);
    const int y = rank_of(square);
    const auto room = [](int below, int above) {
      return static_cast<std::size_t>(std::min(below, 2) * 3 + std::min(above, 2));
    };
    const Directions& f = table.file[room(x, g_.size.width - 1 - x)];
    const Directions& r = table.rank[room(y, g_.size.height - 1 - y)];
    return {leads[0] & f[0] & r[0], leads[1] & f[1] & r[1]};
  }

  Move& slot() {
    if (held_ == kRoom) hand_over();
    return moves()[held_++];
  }
  void hand_over() {
    g_.out.insert(g_.out.end(), moves(), moves() + held_);
    held_ = 0;
  }
  Move& put(const Near& at, int to, Piece captured) {
    Move& m = slot();
    m = base_;
    m.to_timeline = at.timeline;
    m.to_half_turn = at.half_turn;
    m.to_square = static_cast<std::int8_t>(to);
    m.captured = captured;
    m.flags = static_cast<std::uint8_t>(at.flags | (captured.empty() ? 0 : Move::kCapture));
    return m;
  }

  void leaps(int from, const Directions& open, const Step* steps) {
    for (std::size_t w = 0; w < open.size(); ++w) {
      for (std::uint64_t bits = open[w]; bits != 0; bits &= bits - 1) {
        const Step& s = steps[w * 64 + static_cast<std::size_t>(std::countr_zero(bits))];
        const Near& at = near_[s.place];
        const int to = from + s.squares;
        if (((at.own >> to) & 1) != 0) continue;
        put(at, to, at.board->at(to));
      }
    }
  }

  void slides(int from, const Directions& open) {
    constexpr int kEndless = std::numeric_limits<int>::max();
    const int x = file_of(from);
    const int y = rank_of(from);
    const std::array<int, 3> files{x, kEndless, g_.size.width - 1 - x};
    const std::array<int, 3> ranks{y, kEndless, g_.size.height - 1 - y};
    for (std::size_t w = 0; w < open.size(); ++w) {
      for (std::uint64_t bits = open[w]; bits != 0; bits &= bits - 1) {
        const Step& s = kUnits.steps[w * 64 + static_cast<std::size_t>(std::countr_zero(bits))];
        const int room = std::min(files[static_cast<std::size_t>(s.x + 1)], ranks[static_cast<std::size_t>(s.y + 1)]);
        const Near* at = &near_[s.place];
        int to = from;
        for (int steps = 1;;) {
          to += s.squares;
          if (((at->occupied >> to) & 1) != 0) {
            if (((at->own >> to) & 1) == 0) put(*at, to, at->board->at(to));
            break;
          }
          put(*at, to, Piece{});
          if (steps == room) break;
          ++steps;
          if (s.place == kHere) continue;
          at = along(s, steps);
          if (at == nullptr) break;  // J8: void blocks
        }
      }
    }
  }

  // The place `steps` (two or more) steps along, or null.
  const Near* along(const Step& s, int steps) {
    const int l = s.ray / 3 - 1;
    const int t = s.ray % 3 - 1;
    Ray& ray = rays_[s.ray];
    const int at = steps - 2;
    if (at >= static_cast<int>(ray.at.size())) {  // only a slide that stays on its square goes so far
      return set(further_, g_.p + steps * l, g_.h + 2 * steps * t) ? &further_ : nullptr;
    }
    if (at < ray.known) return &ray.at[static_cast<std::size_t>(at)];
    if (ray.ended) return nullptr;
    // One step at a time: a slide asks for a place only from the one before it.
    if (!set(ray.at[static_cast<std::size_t>(at)], g_.p + steps * l, g_.h + 2 * steps * t)) {
      ray.ended = true;
      return nullptr;
    }
    ray.known = at + 1;
    return &ray.at[static_cast<std::size_t>(at)];
  }

  // A pawn's or brawn's move: one for each promotion piece when it promotes (S8), else one.
  void put_pawnlike(const Near& at, int to, Piece captured, int flags, bool promotes, int aux = kNoSquare) {
    if (!promotes) {
      Move& m = put(at, to, captured);
      m.flags = static_cast<std::uint8_t>(m.flags | flags);
      m.aux_square = static_cast<std::int8_t>(aux);
      return;
    }
    for (const PieceKind k : PromotionSet::kOrder) {
      if (!g_.rules.promotions.contains(k)) continue;
      Move& m = put(at, to, captured);
      m.flags = static_cast<std::uint8_t>(m.flags | flags | Move::kPromotion);
      m.aux_square = static_cast<std::int8_t>(aux);
      m.promotion = k;
    }
  }

  // The board two timelines forward at the same half-turn: looked up by the first pawn that could step there.
  const Near& two() noexcept {
    if (!two_known_) {
      two_known_ = true;
      if (!set(two_, g_.p + 2 * fl_, g_.h)) two_.board = nullptr;
    }
    return two_;
  }

  // The copied pawnlike(), step for step, with the places read from near_.
  void pawnlike(int from, Piece piece) {
    const RuleOptions& rules = g_.rules;
    const bool brawn = piece.kind() == PieceKind::Brawn;
    const int x0 = file_of(from);
    const int y0 = rank_of(from);
    const int last = g_.mover == Colour::White ? g_.size.height - 1 : 0;
    const int home = g_.mover == Colour::White ? 1 : g_.size.height - 2;
    const bool can_promote = !brawn || rules.brawns_promote;
    const auto promotes = [&](int y) { return can_promote && y == last; };
    const auto on_board = [&](int y) { return y >= 0 && y < g_.size.height; };
    const auto holds = [](std::uint64_t set, int square) { return ((set >> square) & 1) != 0; };
    const bool double_right = rules.double_step_right == DoubleStepRight::UnmovedFlag ? piece.unmoved() : y0 == home;

    const int up = 8 * fy_;
    if (on_board(y0 + fy_) && !holds(here().occupied, from + up)) {
      put_pawnlike(here(), from + up, Piece{}, 0, promotes(y0 + fy_));
      if (double_right && on_board(y0 + 2 * fy_) && !holds(here().occupied, from + 2 * up)) {
        put_pawnlike(here(), from + 2 * up, Piece{}, Move::kDoubleStep, promotes(y0 + 2 * fy_));
      }
    }

    const Near& one = near_[around(fl_, 0)];
    const bool one_empty = one.board != nullptr && !holds(one.occupied, from);
    if (one_empty) put_pawnlike(one, from, Piece{}, 0, promotes(y0));
    if (double_right && rules.timeline_double_step &&
        (one.board != nullptr ? one_empty : rules.double_step_over_void)) {
      const Near& next = two();
      if (next.board != nullptr && !holds(next.occupied, from)) {
        put_pawnlike(next, from, Piece{}, Move::kDoubleStep, promotes(y0));
      }
    }

    const auto capture = [&](int x, int y, const Near& at) {
      if (at.board == nullptr || !g_.size.contains(x0 + x, y0 + y)) return;
      const int to = from + x + 8 * y;
      if (holds(at.occupied & ~at.own, to)) put_pawnlike(at, to, at.board->at(to), 0, promotes(y0 + y));
    };
    capture(-1, fy_, here());
    capture(1, fy_, here());
    capture(0, 0, near_[around(fl_, -1)]);
    capture(0, 0, near_[around(fl_, 1)]);
    if (brawn) {
      capture(0, fy_, near_[around(0, -1)]);
      capture(0, fy_, near_[around(0, 1)]);
      capture(-1, 0, one);
      capture(1, 0, one);
      if (rules.brawn_rank_timeline_capture) capture(0, fy_, one);
    }

    const int ep = g_.board->en_passant();
    if (ep != kNoSquare && takes_part_in_en_passant(rules, piece.kind()) && rank_of(ep) == y0 + fy_ &&
        (file_of(ep) == x0 - 1 || file_of(ep) == x0 + 1) && g_.board->at(ep).empty()) {
      const int victim_square = make_square(file_of(ep), rank_of(ep) - fy_);
      const Piece victim = g_.board->at(victim_square);
      if (!victim.empty() && victim.colour() != g_.mover && takes_part_in_en_passant(rules, victim.kind())) {
        put_pawnlike(here(), ep, victim, Move::kEnPassant, promotes(rank_of(ep)), victim_square);
      }
    }
  }

  // False only where castling() lists nothing: the king has moved, or - with the squares between required empty - the
  // first piece on neither side of it is an unmoved rook of the mover's. castling() tests the king's square first.
  bool may_castle(int from, Piece king) const noexcept {
    if (!king.unmoved()) return false;
    if (!g_.rules.castling_empty_between) return true;
    const int shift = 8 * rank_of(from);
    const auto row = [&](std::uint64_t set) { return static_cast<unsigned>((set >> shift) & 0xFF); };
    const unsigned pieces = row(here().occupied);
    const unsigned rooks = row(g_.board->pieces(g_.mover, PieceKind::Rook) & g_.board->unmoved());
    const unsigned king_bit = 1u << file_of(from);
    const unsigned below = pieces & (king_bit - 1);
    const unsigned above = pieces & ~(king_bit | (king_bit - 1));
    return (std::bit_floor(below) & rooks) != 0 || (above & (~above + 1) & rooks) != 0;
  }

  // Room for the moves on their way to the list: bytes, so that no move is made there before put() sets it.
  static constexpr std::size_t kRoom = 128;
  static_assert(std::is_trivially_copyable_v<Move> && std::is_trivially_destructible_v<Move>);
  Move* moves() noexcept { return std::launder(reinterpret_cast<Move*>(buffer_.data())); }

  Gen& g_;
  const int fy_;
  const int fl_;
  Move base_{};
  std::array<Directions, 2> leads_{};  // the unit directions, and the leaps, that lead to a board
  std::array<Near, kAround> near_;
  std::array<Ray, 9> rays_;
  Near further_;
  Near two_;
  bool two_known_ = false;
  std::size_t held_ = 0;
  alignas(Move) std::array<std::byte, kRoom * sizeof(Move)> buffer_;
};

void any_piece_moves(Gen& g, int square, Piece piece) {
  if (g.plain) {
    piece_moves<true, false>(g, square, piece);
  } else {
    piece_moves<false, false>(g, square, piece);
  }
}

// Fills `g`'s source fields for timeline p; false if p's playable board is not
// the mover's.
bool set_source(Gen& g, const Timeline* t) noexcept {
  if (t == nullptr || to_move_at(t->last_half_turn()) != g.mover) return false;
  g.p = t->position();
  g.h = t->last_half_turn();
  g.board = t->head().get();
  return true;
}

template <bool kPlain, bool kRel>
void board_moves_of(Gen& g) {
  for (std::uint64_t bits = g.board->pieces(g.mover); bits != 0; bits &= bits - 1) {
    const int square = std::countr_zero(bits);
    piece_moves<kPlain, kRel>(g, square, g.board->at(square));
  }
}

void board_moves(Gen& g) {
  if (g.relations != nullptr) {
    if (g.plain) {
      board_moves_of<true, true>(g);
    } else {
      board_moves_of<false, true>(g);
    }
  } else if (g.plain) {
    board_moves_of<true, false>(g);
  } else {
    board_moves_of<false, false>(g);
  }
}

Gen make_gen(const GameState* state, const Multiverse& mv, const RuleOptions& rules,
             Colour mover, std::span<const int> inactive, MoveList& out) {
  return Gen{state,
             mv,
             rules,
             out,
             mover,
             mv.board_size(),
             bounds_of(mv),
             inactive,
             plain_rules(rules),
             0,
             0,
             nullptr,
             nullptr,
             false,
             false,
             false};
}

Gen make_gen(const GameState& state, MoveList& out) {
  return make_gen(&state, state.multiverse(), state.rules(), state.to_move(),
                  state.inactive_timelines(), out);
}

}  // namespace

// ---- public ----------------------------------------------------------------------------------

void generate_moves(const GameState& state, MoveList& out) {
  if (!quick_rules(state.rules())) {
    generate_moves_plainly(state, out);
    return;
  }
  out.clear();
  if (!state.may_move()) return;
  Gen g = make_gen(state, out);
  BoardList quick(g);
  for (const TimelineRef& t : g.mv.timelines()) {
    if (set_source(g, t.get())) quick.list();
  }
}

void generate_moves_plainly(const GameState& state, MoveList& out) {
  out.clear();
  if (!state.may_move()) return;
  Gen g = make_gen(state, out);
  for (const TimelineRef& t : g.mv.timelines()) {
    if (set_source(g, t.get())) board_moves(g);
  }
}

void generate_moves(const GameState& state, MoveList& out, RelationList& relations,
                    RelationKinds kinds) {
  out.clear();
  relations.clear();
  if (!state.may_move()) return;
  Gen g = make_gen(state, out);
  if (kinds.defence || kinds.xray || kinds.pin) {
    g.relations = &relations;
    g.want_defence = kinds.defence;
    g.want_xray = kinds.xray;
    g.want_pin = kinds.pin;
  }
  for (const TimelineRef& t : g.mv.timelines()) {
    if (set_source(g, t.get())) board_moves(g);
  }
}

void append_board_moves(const GameState& state, int timeline, MoveList& out) {
  if (!state.may_move()) return;
  Gen g = make_gen(state, out);
  if (!set_source(g, g.mv.timeline(timeline))) return;
  if (quick_rules(g.rules)) {
    BoardList(g).list();
  } else {
    board_moves(g);
  }
}

void append_piece_moves(const GameState& state, int timeline, int square, MoveList& out) {
  if (!state.may_move()) return;
  Gen g = make_gen(state, out);
  if (!set_source(g, g.mv.timeline(timeline)) || !g.size.contains_square(square)) return;
  const Piece piece = g.board->at(square);
  if (piece.empty() || piece.colour() != g.mover) return;
  any_piece_moves(g, square, piece);
}

void append_moves_of(const Multiverse& multiverse, const RuleOptions& rules, Colour colour,
                     int timeline, MoveList& out, std::span<const int> inactive_timelines) {
  if (multiverse.empty()) return;
  Gen g = make_gen(nullptr, multiverse, rules, colour, inactive_timelines, out);
  if (!set_source(g, multiverse.timeline(timeline))) return;
  if (quick_rules(rules)) {
    BoardList(g).list();
  } else {
    board_moves(g);
  }
}

void append_moves_of(const Multiverse& multiverse, const RuleOptions& rules, Colour colour,
                     int timeline, MoveList& out, RelationList& relations, RelationKinds kinds,
                     std::span<const int> inactive_timelines) {
  if (multiverse.empty()) return;
  Gen g = make_gen(nullptr, multiverse, rules, colour, inactive_timelines, out);
  if (kinds.defence || kinds.xray || kinds.pin) {
    g.relations = &relations;
    g.want_defence = kinds.defence;
    g.want_xray = kinds.xray;
    g.want_pin = kinds.pin;
  }
  if (set_source(g, multiverse.timeline(timeline))) board_moves(g);
}

void append_moves_from(const Multiverse& multiverse, const RuleOptions& rules, int timeline,
                       int half_turn, const Board& board, int square, MoveList& out,
                       std::span<const int> inactive_timelines) {
  if (multiverse.empty() || board.size() != multiverse.board_size() ||
      !board.size().contains_square(square)) {
    return;
  }
  const Piece piece = board.at(square);
  if (piece.empty()) return;
  Gen g = make_gen(nullptr, multiverse, rules, piece.colour(), inactive_timelines, out);
  g.p = timeline;
  g.h = half_turn;
  g.board = &board;
  any_piece_moves(g, square, piece);
}

bool is_pseudo_legal(const GameState& state, const Move& move, MoveList& scratch) {
  scratch.clear();
  append_piece_moves(state, move.from_timeline, move.from_square, scratch);
  return std::find(scratch.begin(), scratch.end(), move) != scratch.end();
}

bool is_pseudo_legal(const GameState& state, const Move& move) {
  MoveList scratch;
  scratch.reserve(128);
  return is_pseudo_legal(state, move, scratch);
}

std::size_t count_moves(const GameState& state, MoveList& scratch) {
  generate_moves(state, scratch);
  return scratch.size();
}

std::size_t count_moves(const GameState& state) {
  MoveList scratch;
  scratch.reserve(512);
  return count_moves(state, scratch);
}

bool attacked_on_board(const Board& board, int square, Colour by) {
  const int x0 = file_of(square);
  const int y0 = rank_of(square);
  const auto holds = [&](int x, int y, auto&& kind_ok) {
    const Piece q = board.at(x, y);  // empty off the board
    return !q.empty() && q.colour() == by && kind_ok(q.kind());
  };
  // Pawns and brawns capture one step forward (theirs) and one file sideways
  // within a board (4.6, 4.7), so an attacker stands one rank behind.
  const int fy = geometry::forward_rank(by);
  for (const int dx : {-1, 1}) {
    if (holds(x0 + dx, y0 - fy, [](PieceKind k) {
          return k == PieceKind::Pawn || k == PieceKind::Brawn;
        })) {
      return true;
    }
  }
  for (const Step2 s : kKnight2D) {
    if (holds(x0 + s.x, y0 + s.y, [](PieceKind k) { return k == PieceKind::Knight; })) return true;
  }
  for (const Step2 s : kKing2D) {
    if (holds(x0 + s.x, y0 + s.y, [](PieceKind k) {
          return k == PieceKind::King || k == PieceKind::CommonKing;
        })) {
      return true;
    }
  }
  const BoardSize size = board.size();
  const auto ray = [&](Step2 s, bool (*kind_ok)(PieceKind) noexcept) {
    for (int x = x0 + s.x, y = y0 + s.y; size.contains(x, y); x += s.x, y += s.y) {
      const Piece q = board.at(x, y);
      if (q.empty()) continue;
      return q.colour() == by && kind_ok(q.kind());
    }
    return false;
  };
  for (const Step2 s : kOrthogonal) {
    if (ray(s, &slides_orthogonally)) return true;
  }
  for (const Step2 s : kDiagonal) {
    if (ray(s, &slides_diagonally)) return true;
  }
  return false;
}

}  // namespace t5d

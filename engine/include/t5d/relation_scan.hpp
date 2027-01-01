// engine/include/t5d/relation_scan.hpp - Fractal's own (spec 3.3 item 4); not copied.
//
// Every relation of a turn start - each capture either side could make there, the side not to move as if it had passed, and
// each piece of its own that a piece guards on a head board - read from the boards' bit sets, all the parallel lines of a
// board at once. No move is generated and no passed multiverse is built.
//
// How it holds together (written for Fractal from docs/rules/README.md's movement rules and the spec's wording; the note is
// docs/gates/ideas-2026-12-31-ray-scan.md, part A):
//
//  * Lines. A slider's rays towards one neighbouring timeline and turn, or along its own board, run in step: step k of every
//    ray of a direction lies on one board. So the set of ray ends is moved as one word a step, what stands there is the hits,
//    and what is empty goes on. A king is a slider of one step.
//  * Leaps and pawns are single moves of a word.
//  * Whose turn a board is. A piece moves from its timeline's last board, or, where that board is the other side's to move,
//    from the copy of it that a pass would append a half-turn later; it lands on real boards and on such copies.
//
// It is the fast source of the relations fractal/relations.hpp defines, and holds to them by test alone: relation_facts()
// there, over the unchanged move generator, stays the reference (tests/test_relation_scan.cpp), as the line scan of check.cpp
// does for the set scan. Rules it does not read for are refused by relation_scan_covers(); the reference serves those.
#ifndef T5D_RELATION_SCAN_HPP
#define T5D_RELATION_SCAN_HPP

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "t5d/board.hpp"
#include "t5d/geometry.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/types.hpp"

namespace t5d {

/// Whether the scan reads for these rules: the move generator's plain ones, with Q18 and Q19 at their defaults.
inline bool relation_scan_covers(const RuleOptions& r) noexcept {
  return r.turn_zero_reachable && r.inactive_history_is_destination && !r.earlier_playable_jump_branches &&
         r.brawn_cross_board_promotion && !r.sliders_cross_void && r.past_self_blocks;
}

namespace relation_scan {

using u64 = std::uint64_t;

inline constexpr u64 kFileA = 0x0101010101010101ULL;
inline constexpr u64 kFileH = 0x8080808080808080ULL;

// Every square of `b` moved by (dx, dy); what would leave the 8x8 grid is dropped.
template <int DX, int DY>
constexpr u64 shift(u64 b) noexcept {
  static_assert(DX >= -2 && DX <= 2);
  if constexpr (DX == 1) b &= ~kFileH;
  if constexpr (DX == 2) b &= ~(kFileH | (kFileH >> 1));
  if constexpr (DX == -1) b &= ~kFileA;
  if constexpr (DX == -2) b &= ~(kFileA | (kFileA << 1));
  constexpr int d = DY * 8 + DX;
  if constexpr (d > 0) return b << d;
  else if constexpr (d < 0) return b >> -d;
  else return b;
}

}  // namespace relation_scan

/// One relation as the scan finds it: a piece that captures, or that would if the piece there were the other side's. Read as
/// fractal::RelationFact is: the half-turns are those of real boards, and a board read through a passed copy is named by the
/// real one.
struct RelationHit {
  Piece attacker;
  Piece victim;
  int attacker_square = 0;
  int attacker_timeline = 0;
  int attacker_half_turn = 0;
  int victim_square = 0;
  int victim_timeline = 0;
  int victim_half_turn = 0;
  int dl = 0;  // timelines from the attacker's board to the victim's
  int dt = 0;  // and turns
  bool attacker_on_copy = false;
  bool victim_on_copy = false;
  bool victim_on_head = false;
  bool en_passant = false;
  bool passed = false;
};

class RelationScan {
 public:
  /// Calls sink(const RelationHit&) once for every capture that either side could make at the turn start `real` of `mover`, the
  /// side not to move as if it had passed, and, with `defences`, for every piece of its own that one guards on a head board.
  /// In no particular order. Only under rules that covers() accepts.
  template <class Sink>
  void run(const Multiverse& real, const RuleOptions& rules, Colour mover, bool defences, Sink&& sink) {
    if (real.empty()) return;
    mv_ = &real;
    rules_ = &rules;
    defences_ = defences;
    const BoardSize size = real.board_size();
    height_ = size.height;
    region_ = 0;
    for (int y = 0; y < size.height; ++y) region_ |= ((u64{1} << size.width) - 1) << (8 * y);
    for (const Colour c : {Colour::White, Colour::Black}) {
      c_ = c;
      for (const TimelineRef& t : real.timelines()) {
        const Board& head = *t->head();
        if (head.pieces(c) == 0) continue;
        const int last = t->last_half_turn();
        const bool here = to_move_at(last) == c;
        on_copy_ = !here;
        passed_ = !(here && c == mover);
        tl_ = t->position();
        last_ = last;
        s_ = last + (here ? 0 : 1);
        src_ = &head;
        board(sink);
      }
    }
  }

 private:
  using u64 = relation_scan::u64;
  template <int DX, int DY>
  static constexpr u64 shift(u64 b) noexcept {
    return relation_scan::shift<DX, DY>(b);
  }
  struct Target {
    const Board* board = nullptr;
    bool head = false;  // its timeline's latest board, or the passed copy of it
    bool copy = false;
    int half_turn = 0;  // the real board's
    int tl = 0;
    int dl = 0;
    int dt = 0;
  };
  // The board at `ht` on `tl` as c reads it: a real one, or the copy of a head c is not to move on.
  Target at(int dl, int dt) const noexcept {
    Target r;
    r.tl = tl_ + dl;
    r.dl = dl;
    r.dt = dt;
    const Timeline* t = mv_->timeline(r.tl);
    if (t == nullptr) return r;
    const int ht = s_ + 2 * dt;
    const int last = t->last_half_turn();
    if (ht > last) {
      if (!passed_ || ht != last + 1) return r;
      r.board = t->head().get();
      r.head = r.copy = true;
      r.half_turn = last;
      return r;
    }
    r.board = t->board_at(ht);
    r.head = ht == last;
    r.half_turn = ht;
    return r;
  }

  template <class Sink>
  void hits(u64 h, int back, const Target& t, Sink& sink) {
    if (!(t.head && defences_)) h &= ~t.board->pieces(c_);  // a defence onto history protects nothing
    for (; h != 0; h &= h - 1) {
      const int to = std::countr_zero(h);
      emit(to - back, to, t, sink);
    }
  }
  template <class Sink>
  void emit(int from, int to, const Target& t, Sink& sink, bool en_passant = false) {
    RelationHit f;
    f.attacker = src_->at(from);
    f.victim = t.board->at(to);
    f.attacker_square = from;
    f.attacker_timeline = tl_;
    f.attacker_half_turn = last_;
    f.victim_square = to;
    f.victim_timeline = t.tl;
    f.victim_half_turn = t.half_turn;
    f.dl = t.dl;
    f.dt = t.dt;
    f.attacker_on_copy = on_copy_;
    f.victim_on_copy = t.copy;
    f.victim_on_head = t.head;
    f.en_passant = en_passant;
    f.passed = passed_;
    sink(f);
  }

  // The nine ways a ray's square moves at each step, in lockstep over the boards of one line.
  struct Nine {
    std::array<u64, 9> r{};
  };
  template <int I>
  static constexpr int kX = I % 3 - 1;
  template <int I>
  static constexpr int kY = I / 3 - 1;

  template <class Sink>
  void line(int dl, int dt, Sink& sink) {
    const int base = (dl != 0) + (dt != 0);
    const std::array<u64, 3> start = {sliders_[static_cast<std::size_t>(base)], sliders_[static_cast<std::size_t>(base) + 1],
                                      sliders_[static_cast<std::size_t>(base) + 2]};
    if ((start[0] | start[1] | start[2] | kings_) == 0) return;
    Target t = at(dl, dt);
    if (t.board == nullptr) return;
    Nine live;
    u64 occ = t.board->occupied();
    const auto first = [&]<std::size_t I>() {
      constexpr int X = kX<static_cast<int>(I)>, Y = kY<static_cast<int>(I)>;
      const u64 s = start[static_cast<std::size_t>((X != 0) + (Y != 0))];
      const u64 moved = shift<X, Y>(s | kings_);
      live.r[I] = shift<X, Y>(s) & region_ & ~occ;
      if (const u64 h = moved & occ; h != 0) hits(h, Y * 8 + X, t, sink);
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) { (first.template operator()<I>(), ...); }
    (std::make_index_sequence<9>{});
    for (int k = 2;; ++k) {
      u64 any = 0;
      for (const u64 r : live.r) any |= r;
      if (any == 0) return;
      t = at(k * dl, k * dt);
      if (t.board == nullptr) return;
      occ = t.board->occupied();
      const auto next = [&]<std::size_t I>() {
        if (live.r[I] == 0) return;
        constexpr int X = kX<static_cast<int>(I)>, Y = kY<static_cast<int>(I)>;
        const u64 moved = shift<X, Y>(live.r[I]) & region_;
        live.r[I] = moved & ~occ;
        if (const u64 h = moved & occ; h != 0) hits(h, k * (Y * 8 + X), t, sink);
      };
      [&]<std::size_t... I>(std::index_sequence<I...>) { (next.template operator()<I>(), ...); }
      (std::make_index_sequence<9>{});
    }
  }

  template <class Sink>
  void same_board(const Target& t, Sink& sink) {
    const u64 occ = src_->occupied();
    const auto ray = [&]<std::size_t I>() {
      constexpr int X = kX<static_cast<int>(I)>, Y = kY<static_cast<int>(I)>;
      if constexpr (X != 0 || Y != 0) {
        const u64 s = sliders_[static_cast<std::size_t>((X != 0) + (Y != 0))];
        u64 h = shift<X, Y>(kings_) & occ;
        if (h != 0) hits(h, Y * 8 + X, t, sink);
        u64 r = s;
        for (int k = 1; r != 0; ++k) {
          r = shift<X, Y>(r) & region_;
          if (const u64 g = r & occ; g != 0) {
            hits(g, k * (Y * 8 + X), t, sink);
            r &= ~occ;
          }
        }
      }
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) { (ray.template operator()<I>(), ...); }
    (std::make_index_sequence<9>{});
  }

  template <int DX, int DY, class Sink>
  void hop(u64 from, const Target& t, Sink& sink) {
    if (const u64 h = shift<DX, DY>(from) & t.board->occupied(); h != 0) hits(h, DY * 8 + DX, t, sink);
  }

  template <class Sink>
  void board(Sink& sink) {
    const Board& b = *src_;
    const u64 mine = b.pieces(c_);
    const u64 queens = b.pieces(PieceKind::Queen) | b.pieces(PieceKind::RoyalQueen);
    const u64 princess = b.pieces(PieceKind::Princess);
    sliders_[0] = 0;
    sliders_[1] = mine & (b.pieces(PieceKind::Rook) | princess | queens);
    sliders_[2] = mine & (b.pieces(PieceKind::Bishop) | princess | queens);
    sliders_[3] = mine & (b.pieces(PieceKind::Unicorn) | queens);
    sliders_[4] = mine & (b.pieces(PieceKind::Dragon) | queens);
    kings_ = mine & (b.pieces(PieceKind::King) | b.pieces(PieceKind::CommonKing));
    const u64 knights = mine & b.pieces(PieceKind::Knight);
    const u64 brawns = mine & b.pieces(PieceKind::Brawn);
    const u64 pawns = (mine & b.pieces(PieceKind::Pawn)) | brawns;
    Target home;
    home.board = src_;
    home.head = true;
    home.copy = on_copy_;
    home.half_turn = last_;
    home.tl = tl_;

    same_board(home, sink);
    for (int dl = -1; dl <= 1; ++dl) {
      for (int dt = -1; dt <= 1; ++dt) {
        if (dl != 0 || dt != 0) line(dl, dt, sink);
      }
    }
    if (knights != 0) {
      hop<1, 2>(knights, home, sink);
      hop<2, 1>(knights, home, sink);
      hop<-1, 2>(knights, home, sink);
      hop<-2, 1>(knights, home, sink);
      hop<1, -2>(knights, home, sink);
      hop<2, -1>(knights, home, sink);
      hop<-1, -2>(knights, home, sink);
      hop<-2, -1>(knights, home, sink);
      for (const auto& [dl, dt] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        if (const Target t = at(dl, dt); t.board != nullptr) {
          hop<2, 0>(knights, t, sink);
          hop<-2, 0>(knights, t, sink);
          hop<0, 2>(knights, t, sink);
          hop<0, -2>(knights, t, sink);
        }
        if (const Target t = at(2 * dl, 2 * dt); t.board != nullptr) {
          hop<1, 0>(knights, t, sink);
          hop<-1, 0>(knights, t, sink);
          hop<0, 1>(knights, t, sink);
          hop<0, -1>(knights, t, sink);
        }
      }
      for (const auto& [dl, dt] : {std::pair{1, 2}, {1, -2}, {-1, 2}, {-1, -2}, {2, 1}, {2, -1}, {-2, 1}, {-2, -1}}) {
        if (const Target t = at(dl, dt); t.board != nullptr) hop<0, 0>(knights, t, sink);
      }
    }
    if (pawns != 0) {
      if (c_ == Colour::White) pawnlike<1>(pawns, brawns, home, sink);
      else pawnlike<-1>(pawns, brawns, home, sink);
    }
  }

  template <int FY, class Sink>
  void pawnlike(u64 pawns, u64 brawns, const Target& home, Sink& sink) {
    const int fl = geometry::forward_timeline(c_);
    hop<-1, FY>(pawns, home, sink);
    hop<1, FY>(pawns, home, sink);
    for (const int dt : {-1, 1}) {
      if (const Target t = at(fl, dt); t.board != nullptr) hop<0, 0>(pawns, t, sink);
    }
    if (brawns != 0) {
      for (const int dt : {-1, 1}) {
        if (const Target t = at(0, dt); t.board != nullptr) hop<0, FY>(brawns, t, sink);
      }
      if (const Target t = at(fl, 0); t.board != nullptr) {
        hop<-1, 0>(brawns, t, sink);
        hop<1, 0>(brawns, t, sink);
        if (rules_->brawn_rank_timeline_capture) hop<0, FY>(brawns, t, sink);
      }
    }
    // En passant: on the board itself only; a passed copy has no en-passant square.
    const int ep = on_copy_ ? kNoSquare : src_->en_passant();
    if (ep == kNoSquare || !src_->at(ep).empty()) return;
    const auto takes_part = [&](PieceKind k) {
      return k == PieceKind::Pawn || (rules_->en_passant_brawns && k == PieceKind::Brawn);
    };
    const int y = rank_of(ep) - FY;
    if (y < 0 || y >= height_) return;
    const int victim = make_square(file_of(ep), y);
    const Piece v = src_->at(victim);
    if (v.empty() || v.colour() == c_ || !takes_part(v.kind())) return;
    for (const int x : {file_of(ep) - 1, file_of(ep) + 1}) {
      if (!src_->size().contains(x, y)) continue;
      const int from = make_square(x, y);
      const Piece p = src_->at(from);
      if (p.empty() || p.colour() != c_ || !takes_part(p.kind())) continue;
      emit(from, victim, home, sink, true);
    }
  }

  const Multiverse* mv_ = nullptr;
  const RuleOptions* rules_ = nullptr;
  bool defences_ = true;
  int height_ = 8;
  u64 region_ = 0;
  Colour c_ = Colour::White;
  bool on_copy_ = false;
  bool passed_ = false;
  int tl_ = 0;
  int last_ = 0;
  int s_ = 0;
  const Board* src_ = nullptr;
  std::array<u64, 5> sliders_{};
  u64 kings_ = 0;
};
}  // namespace t5d

#endif  // T5D_RELATION_SCAN_HPP

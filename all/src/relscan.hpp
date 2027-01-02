// Scratch prototype (not part of Fractal): a set-wise relation scan. It lists the same input relations as
// src/relations.cpp - every capture, and every defence onto a head board - straight from the bitboards,
// all of a head's parallel rays at once, without generating a move or building a passed multiverse.
// Written from docs/rules/README.md's movement rules as movegen.cpp and check.cpp state them.
#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "fractal/features.hpp"
#include "fractal/relations.hpp"
#include "t5d/board.hpp"
#include "t5d/geometry.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"

// The faults of the two broken copies that the test of the kept lines must catch (src/keptlines.hpp;
// tools/reuse/facts_check.cpp): 1, the place a walk stopped at for want of a board is not counted as read; 2, the place one
// half-turn past a latest board, where that board is read again, is taken for empty. 0 in every other build.
#ifndef FRACTAL_KEPT_FAULT
#define FRACTAL_KEPT_FAULT 0
#endif

namespace relscan {
using t5d::Board;
using t5d::Colour;
using t5d::Multiverse;
using t5d::Piece;
using t5d::PieceKind;
using t5d::Timeline;
using u64 = std::uint64_t;

struct Options {
  bool on = false;       // the evaluator reads its relations from this scan
  bool check = false;    // and compares every reading with the copied path
};
extern Options options;

// The rules this scan covers: movegen's plain rules, Q18 and Q19 at their defaults.
inline bool covers(const t5d::RuleOptions& r) noexcept {
  return r.turn_zero_reachable && r.inactive_history_is_destination && !r.earlier_playable_jump_branches &&
         r.brawn_cross_board_promotion && !r.sliders_cross_void && r.past_self_blocks;
}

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

// One reading's result: per head and view, the live rows on the board itself and leaving it; the facts;
// which colour's royals are attacked.
struct Rows {
  std::array<std::int32_t, 512> at{};
  std::uint32_t n = 0;
  std::vector<std::int32_t> more;  // only past 512
  void clear() noexcept { n = 0; more.clear(); }
  void add(std::int32_t r) {
    if (n < at.size()) at[n] = r;
    else more.push_back(r);
    ++n;
  }
};

// fractal::live_row_map() in a seventh of the room, so that a scan finds its rows in the nearer caches: for an attacker and a
// victim, each a kind and a side, the live rows of a displacement are 16 in a row or none, and those on the board itself are
// numbered in the order of their squares. Making it checks that, and every row of it, against the map.
class PairRows {
 public:
  struct alignas(64) Pair {
    std::array<std::int32_t, fractal::kDisplacementClasses - 1> across{};  // the first row of each displacement; -1: none live
    std::int32_t own = 0;                                                  // the first row on the board itself
    std::array<std::uint8_t, 64> rank{};                                   // and how far from it each square's is; 255: not live
  };
  static constexpr int kPairs = fractal::kRelationRows / fractal::kRelationSlots;

  PairRows() : pairs_(static_cast<std::size_t>(kPairs)) {
    const fractal::LiveRowMap& map = fractal::live_row_map();
    for (int n = 0; n < kPairs; ++n) {
      Pair& p = pairs_[static_cast<std::size_t>(n)];
      const int full = n * fractal::kRelationSlots;
      p.rank.fill(255);
      int live = 0;
      for (int sq = 0; sq < 64; ++sq) {
        const std::int32_t row = map.live_row(full + sq);
        if (row < 0) continue;
        if (live == 0) p.own = row;
        p.rank[static_cast<std::size_t>(sq)] = static_cast<std::uint8_t>(live++);
      }
      for (std::size_t d = 0; d < p.across.size(); ++d) p.across[d] = map.live_row(full + 64 + fractal::kZones * static_cast<int>(d));
      for (int slot = 0; slot < fractal::kRelationSlots; ++slot) {
        const std::int32_t row = slot < 64 ? on_board(n, slot) : leaving(n, (slot - 64) / fractal::kZones, (slot - 64) % fractal::kZones);
        if (row != map.live_row(full + slot)) throw std::logic_error("relation rows: the compact map differs from the live row map");
      }
    }
  }
  std::int32_t on_board(int pair, int square) const noexcept {
    const Pair& p = pairs_[static_cast<std::size_t>(pair)];
    const std::uint8_t rank = p.rank[static_cast<std::size_t>(square)];
    return rank == 255 ? -1 : p.own + rank;
  }
  std::int32_t leaving(int pair, int displacement, int zone) const noexcept {
    const std::int32_t first = pairs_[static_cast<std::size_t>(pair)].across[static_cast<std::size_t>(displacement)];
    return first < 0 ? -1 : first + zone;
  }

 private:
  std::vector<Pair> pairs_;
};
inline const PairRows& pair_rows() {
  static const PairRows rows;
  return rows;
}

// In place of the vector of facts: a scan that lists none.
struct NoFacts {
  static constexpr bool kTakesSquares = false;
  void clear() noexcept {}
};

// A scan's hits taken a bitboard at a time, in place of a list of facts: take(hits, target, c, passed) is told each set of
// pieces that walks of colour c meet on the target's board, whosever they are. No fact is written and no row is looked up.
template <class F>
concept TakesSquares = requires { requires F::kTakesSquares; };

// Whether some attack is read on the real multiverse: a fact that is no defence and not `passed`.
struct AnyAttack {
  static constexpr bool kTakesSquares = true;
  bool found = false;
  template <class Target>
  void take(u64 hits, const Target& t, Colour c, bool passed) noexcept {
    if (!passed && (hits & ~t.board->pieces(c)) != 0) found = true;
  }
};

// The squares of the heads that hold a defended piece of the colour scanned, by timeline from the lowest: the victims of the
// facts that are defences onto a head (a passed copy counting as its head).
struct Defended {
  static constexpr bool kTakesSquares = true;
  std::span<fractal::HeadSquares> heads;
  int lowest = 0;
  template <class Target>
  void take(u64 hits, const Target& t, Colour c, bool) noexcept {
    if (t.head) heads[static_cast<std::size_t>(t.tl - lowest)].squares |= hits & t.board->pieces(c);
  }
};

// Which of a head's walks a scan takes: every one, those inside its own board, those that leave it, or of those the ones
// towards one side: down the timelines (-1), along its own (0) or up (1).
enum class Walks : std::uint8_t { All, OwnBoard, Leaving, OneSide };

// The places a scan of one side (Walks::OneSide) looked at, for one colour: every place whose board, or lack of one, had a say
// in what it found. The place a walk stopped at counts, whether or not a board stands there: one that comes to stand there
// changes the walk.
struct Reads {
  // Along the steps of -1, 0 and 1 turns for each timeline towards the side: how many places. Along the head's own timeline,
  // where a walk goes back only, the first is that walk and the others are none.
  std::array<std::uint16_t, 3> walk{};
  // And the four places a knight alone reads: 1 timeline and 2 turns away, 2 timelines and 1 turn.
  bool leaps = false;
};

class Scan {
 public:
  // Reads every relation of `mover`'s turn start in `real`. facts: attacks and defences onto heads, in no
  // particular order. sink(head index, on_board, white row, black row) for each fact (rows -1: not live).
  template <Walks W = Walks::All, class Facts, class Sink>
  void run(const Multiverse& real, const t5d::RuleOptions& rules, Colour mover, bool defences, Facts& facts,
           std::array<bool, 2>& royal, Sink&& sink) {
    facts.clear();
    royal = {false, false};
    if (real.empty()) return;
    begin(real, rules, mover, defences);
    for (const Colour c : {Colour::White, Colour::Black}) {
      for (const t5d::TimelineRef& t : real.timelines()) head<W>(*t, c, facts, royal, sink);
    }
  }

  // The same a head at a time: begin() once for a position, then head() for any of its timelines and either colour (`side`:
  // for Walks::OneSide). The multiverse and the rules must outlive the calls of head().
  void begin(const Multiverse& real, const t5d::RuleOptions& rules, Colour mover, bool defences) noexcept {
    mv_ = &real;
    rules_ = &rules;
    mover_ = mover;
    defences_ = defences;
    lowest_ = real.min_timeline();
    const t5d::BoardSize size = real.board_size();
    height_ = size.height;
    region_ = 0;
    for (int y = 0; y < size.height; ++y) region_ |= ((u64{1} << size.width) - 1) << (8 * y);
  }
  template <Walks W, class Facts, class Sink>
  void head(const Timeline& t, Colour c, Facts& facts, std::array<bool, 2>& royal, Sink& sink, int side = 0) {
    c_ = c;
    const Board& head = *t.head();
    const int last = t.last_half_turn();
    const bool here = t5d::to_move_at(last) == c;
    if constexpr (W == Walks::OneSide) {
      side_ = side;
      reads_ = Reads{};
    }
    if (head.pieces(c) == 0) return;
    on_copy_ = !here;
    passed_ = !(here && c == mover_);
    tl_ = t.position();
    last_ = last;
    s_ = last + (here ? 0 : 1);
    src_ = &head;
    board<W>(facts, royal, sink);
  }
  // Where the last head<Walks::OneSide>() looked.
  const Reads& reads() const noexcept { return reads_; }

 private:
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

  template <class Facts, class Sink>
  void hits(u64 h, int back, const Target& t, int slots, Facts& facts, std::array<bool, 2>& royal, Sink& sink) {
    if constexpr (TakesSquares<Facts>) {
      facts.take(h, t, c_, passed_);
      return;
    }
    if (!(t.head && defences_)) h &= ~t.board->pieces(c_);  // a defence onto history protects nothing
    for (; h != 0; h &= h - 1) {
      const int to = std::countr_zero(h);
      emit(to - back, to, t, slots, facts, royal, sink);
    }
  }
  template <class Facts, class Sink>
  void emit(int from, int to, const Target& t, int slots, Facts& facts, std::array<bool, 2>& royal, Sink& sink,
            [[maybe_unused]] bool en_passant = false) {
    if constexpr (TakesSquares<Facts>) {
      facts.take(u64{1} << to, t, c_, passed_);
      return;
    }
    const Piece a = src_->at(from);
    const Piece v = t.board->at(to);
    if constexpr (!std::is_same_v<Facts, NoFacts> && !TakesSquares<Facts>) {
      facts.emplace_back();
      fractal::RelationFact& f = facts.back();
      f.attacker = a;
      f.attacker_square = static_cast<std::int8_t>(from);
      f.attacker_timeline = tl_;
      f.attacker_half_turn = last_;
      f.attacker_on_copy = on_copy_;
      f.victim = v;
      f.victim_square = static_cast<std::int8_t>(to);
      f.victim_timeline = t.tl;
      f.victim_half_turn = t.half_turn;
      f.victim_on_copy = t.copy;
      f.victim_on_head = t.head;
      f.en_passant = en_passant;
      f.dl = t.dl;
      f.dt = t.dt;
      f.passed = passed_;
    }
    if (v.colour() != c_ && v.royal()) royal[static_cast<std::size_t>(t5d::index_of(v.colour()))] = true;
    // The rows, in White's view and in Black's (features.hpp's layout).
    const int ac = a.code() - 1, vc = v.code() - 1;
    const int ak = ac >> 2, vk = vc >> 2, as = (ac >> 1) & 1, vs = (vc >> 1) & 1;
    const int black = (height_ - 1 - (to >> 3)) * 8 + (to & 7);
    const int pw = ((ak * 2 + as) * t5d::kPieceKindCount + vk) * 2 + vs;
    const int pb = ((ak * 2 + (as ^ 1)) * t5d::kPieceKindCount + vk) * 2 + (vs ^ 1);
    const auto head = static_cast<std::size_t>(tl_ - lowest_);
    if (slots < 0) {
      sink(head, true, rows_.on_board(pw, to), rows_.on_board(pb, black));
    } else {
      const int d = (slots - 64) / fractal::kZones;
      sink(head, false, rows_.leaving(pw, d, fractal::zone_of(to)), rows_.leaving(pb, d, fractal::zone_of(black)));
    }
  }

  static int slots_of(int dl, int dt) noexcept {
    const fractal::Displacement d = fractal::displacement_class(dl, dt);
    return d == fractal::Displacement::SameBoard ? -1 : 64 + fractal::kZones * (static_cast<int>(d) - 1);
  }

  // The nine ways a ray's square moves at each step, in lockstep over the boards of one line.
  struct Nine {
    std::array<u64, 9> r{};
  };
  template <int I>
  static constexpr int kX = I % 3 - 1;
  template <int I>
  static constexpr int kY = I / 3 - 1;

  // Every slider's and king's walk along one board step; the places it read, the one it stopped at counted.
  template <class Facts, class Sink>
  int line(int dl, int dt, Facts& facts, std::array<bool, 2>& royal, Sink& sink) {
    const int base = (dl != 0) + (dt != 0);
    const std::array<u64, 3> start = {sliders_[static_cast<std::size_t>(base)], sliders_[static_cast<std::size_t>(base) + 1],
                                      sliders_[static_cast<std::size_t>(base) + 2]};
    if ((start[0] | start[1] | start[2] | kings_) == 0) return 0;
    Target t = at(dl, dt);
    if (t.board == nullptr) return FRACTAL_KEPT_FAULT == 1 ? 0 : 1;
    Nine live;
    u64 occ = t.board->occupied();
    int slots = slots_of(dl, dt);
    const auto first = [&]<std::size_t I>() {
      constexpr int X = kX<static_cast<int>(I)>, Y = kY<static_cast<int>(I)>;
      const u64 s = start[static_cast<std::size_t>((X != 0) + (Y != 0))];
      const u64 moved = shift<X, Y>(s | kings_);
      live.r[I] = shift<X, Y>(s) & region_ & ~occ;
      if (const u64 h = moved & occ; h != 0) hits(h, Y * 8 + X, t, slots, facts, royal, sink);
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) { (first.template operator()<I>(), ...); }
    (std::make_index_sequence<9>{});
    for (int k = 2;; ++k) {
      u64 any = 0;
      for (const u64 r : live.r) any |= r;
      if (any == 0) return k - 1;
      t = at(k * dl, k * dt);
      if (t.board == nullptr) return FRACTAL_KEPT_FAULT == 1 ? k - 1 : k;
      occ = t.board->occupied();
      slots = slots_of(k * dl, k * dt);
      const auto next = [&]<std::size_t I>() {
        if (live.r[I] == 0) return;
        constexpr int X = kX<static_cast<int>(I)>, Y = kY<static_cast<int>(I)>;
        const u64 moved = shift<X, Y>(live.r[I]) & region_;
        live.r[I] = moved & ~occ;
        if (const u64 h = moved & occ; h != 0) hits(h, k * (Y * 8 + X), t, slots, facts, royal, sink);
      };
      [&]<std::size_t... I>(std::index_sequence<I...>) { (next.template operator()<I>(), ...); }
      (std::make_index_sequence<9>{});
    }
  }

  template <class Facts, class Sink>
  void same_board(const Target& t, Facts& facts, std::array<bool, 2>& royal, Sink& sink) {
    const u64 occ = src_->occupied();
    const auto ray = [&]<std::size_t I>() {
      constexpr int X = kX<static_cast<int>(I)>, Y = kY<static_cast<int>(I)>;
      if constexpr (X != 0 || Y != 0) {
        const u64 s = sliders_[static_cast<std::size_t>((X != 0) + (Y != 0))];
        u64 h = shift<X, Y>(kings_) & occ;
        if (h != 0) hits(h, Y * 8 + X, t, -1, facts, royal, sink);
        u64 r = s;
        for (int k = 1; r != 0; ++k) {
          r = shift<X, Y>(r) & region_;
          if (const u64 g = r & occ; g != 0) {
            hits(g, k * (Y * 8 + X), t, -1, facts, royal, sink);
            r &= ~occ;
          }
        }
      }
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) { (ray.template operator()<I>(), ...); }
    (std::make_index_sequence<9>{});
  }

  template <int DX, int DY, class Facts, class Sink>
  void hop(u64 from, const Target& t, int slots, Facts& facts, std::array<bool, 2>& royal, Sink& sink) {
    if (const u64 h = shift<DX, DY>(from) & t.board->occupied(); h != 0) hits(h, DY * 8 + DX, t, slots, facts, royal, sink);
  }

  template <Walks W, class Facts, class Sink>
  void board(Facts& facts, std::array<bool, 2>& royal, Sink& sink) {
    constexpr bool kOwn = W == Walks::All || W == Walks::OwnBoard;
    constexpr bool kLeaving = W != Walks::OwnBoard;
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

    if constexpr (kOwn) same_board(home, facts, royal, sink);
    if constexpr (kLeaving) {
      for (int dl = -1; dl <= 1; ++dl) {
        if (elsewhere<W>(dl)) continue;
        for (int dt = -1; dt <= 1; ++dt) {
          if (dl == 0 && dt == 0) continue;
          const int read = line(dl, dt, facts, royal, sink);
          if constexpr (W == Walks::OneSide) looked(dl, dt, read);
        }
      }
    }
    if constexpr (kOwn) {
      if (knights != 0) {
        hop<1, 2>(knights, home, -1, facts, royal, sink);
        hop<2, 1>(knights, home, -1, facts, royal, sink);
        hop<-1, 2>(knights, home, -1, facts, royal, sink);
        hop<-2, 1>(knights, home, -1, facts, royal, sink);
        hop<1, -2>(knights, home, -1, facts, royal, sink);
        hop<2, -1>(knights, home, -1, facts, royal, sink);
        hop<-1, -2>(knights, home, -1, facts, royal, sink);
        hop<-2, -1>(knights, home, -1, facts, royal, sink);
      }
    }
    if (kLeaving && knights != 0) {
      if constexpr (W == Walks::OneSide) {
        looked(side_, side_ != 0 ? 0 : -1, 2);
        reads_.leaps = side_ != 0;
      }
      for (const auto [dl, dt] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        if (elsewhere<W>(dl)) continue;
        if (const Target t = at(dl, dt); t.board != nullptr) {
          const int slots = slots_of(dl, dt);
          hop<2, 0>(knights, t, slots, facts, royal, sink);
          hop<-2, 0>(knights, t, slots, facts, royal, sink);
          hop<0, 2>(knights, t, slots, facts, royal, sink);
          hop<0, -2>(knights, t, slots, facts, royal, sink);
        }
        if (const Target t = at(2 * dl, 2 * dt); t.board != nullptr) {
          const int slots = slots_of(2 * dl, 2 * dt);
          hop<1, 0>(knights, t, slots, facts, royal, sink);
          hop<-1, 0>(knights, t, slots, facts, royal, sink);
          hop<0, 1>(knights, t, slots, facts, royal, sink);
          hop<0, -1>(knights, t, slots, facts, royal, sink);
        }
      }
      for (const auto [dl, dt] : {std::pair{1, 2}, {1, -2}, {-1, 2}, {-1, -2}, {2, 1}, {2, -1}, {-2, 1}, {-2, -1}}) {
        if (elsewhere<W>(dl)) continue;
        if (const Target t = at(dl, dt); t.board != nullptr) hop<0, 0>(knights, t, slots_of(dl, dt), facts, royal, sink);
      }
    }
    if (pawns != 0) {
      if (c_ == Colour::White) pawnlike<W, 1>(pawns, brawns, home, facts, royal, sink);
      else pawnlike<W, -1>(pawns, brawns, home, facts, royal, sink);
    }
  }

  // Whether a step of dl timelines leads away from the one side a scan takes.
  template <Walks W>
  bool elsewhere(int dl) const noexcept {
    if constexpr (W != Walks::OneSide) return false;
    return side_ == 0 ? dl != 0 : dl * side_ <= 0;
  }
  // Notes that `places` places along the step (dl, dt) were looked at. (Nothing ever stands ahead on the head's own timeline.)
  void looked(int dl, int dt, int places) noexcept {
    if (dl == 0 && dt > 0) return;
    std::uint16_t& n = reads_.walk[static_cast<std::size_t>(dt + 1)];
    n = std::max(n, static_cast<std::uint16_t>(places));
  }

  template <Walks W, int FY, class Facts, class Sink>
  void pawnlike(u64 pawns, u64 brawns, const Target& home, Facts& facts, std::array<bool, 2>& royal, Sink& sink) {
    constexpr bool kOwn = W == Walks::All || W == Walks::OwnBoard;
    constexpr bool kLeaving = W != Walks::OwnBoard;
    const int fl = t5d::geometry::forward_timeline(c_);
    if constexpr (kOwn) {
      hop<-1, FY>(pawns, home, -1, facts, royal, sink);
      hop<1, FY>(pawns, home, -1, facts, royal, sink);
    }
    if (kLeaving && !elsewhere<W>(fl)) {
      for (const int dt : {-1, 1}) {
        if constexpr (W == Walks::OneSide) looked(fl, dt, 1);
        if (const Target t = at(fl, dt); t.board != nullptr) hop<0, 0>(pawns, t, slots_of(fl, dt), facts, royal, sink);
      }
    }
    if (kLeaving && brawns != 0 && !elsewhere<W>(0)) {
      if constexpr (W == Walks::OneSide) looked(0, -1, 1);
      for (const int dt : {-1, 1}) {
        if (const Target t = at(0, dt); t.board != nullptr) hop<0, FY>(brawns, t, slots_of(0, dt), facts, royal, sink);
      }
    }
    if (kLeaving && brawns != 0 && !elsewhere<W>(fl)) {
      if constexpr (W == Walks::OneSide) looked(fl, 0, 1);
      if (const Target t = at(fl, 0); t.board != nullptr) {
        const int slots = slots_of(fl, 0);
        hop<-1, 0>(brawns, t, slots, facts, royal, sink);
        hop<1, 0>(brawns, t, slots, facts, royal, sink);
        if (rules_->brawn_rank_timeline_capture) hop<0, FY>(brawns, t, slots, facts, royal, sink);
      }
    }
    if constexpr (!kOwn) return;
    // En passant: on the board itself only; a passed copy has no en-passant square.
    const int ep = on_copy_ ? t5d::kNoSquare : src_->en_passant();
    if (ep == t5d::kNoSquare || !src_->at(ep).empty()) return;
    const auto takes_part = [&](PieceKind k) {
      return k == PieceKind::Pawn || (rules_->en_passant_brawns && k == PieceKind::Brawn);
    };
    const int y = t5d::rank_of(ep) - FY;
    if (y < 0 || y >= height_) return;
    const int victim = t5d::make_square(t5d::file_of(ep), y);
    const Piece v = src_->at(victim);
    if (v.empty() || v.colour() == c_ || !takes_part(v.kind())) return;
    for (const int x : {t5d::file_of(ep) - 1, t5d::file_of(ep) + 1}) {
      if (!src_->size().contains(x, y)) continue;
      const int from = t5d::make_square(x, y);
      const Piece p = src_->at(from);
      if (p.empty() || p.colour() != c_ || !takes_part(p.kind())) continue;
      emit(from, victim, home, -1, facts, royal, sink, true);
    }
  }

  const PairRows& rows_ = pair_rows();
  const Multiverse* mv_ = nullptr;
  const t5d::RuleOptions* rules_ = nullptr;
  Colour mover_ = Colour::White;
  bool defences_ = true;
  int lowest_ = 0;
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
  int side_ = 0;  // with reads_, for Walks::OneSide
  Reads reads_;
};
}  // namespace relscan

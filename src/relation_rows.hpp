// src/relation_rows.hpp - the live relation rows by attacker, victim, displacement and square, laid out for the relation scan
// (t5d/relation_scan.hpp). The evaluator's own; features.hpp's map is the reference, and making the table checks every row.
#ifndef FRACTAL_RELATION_ROWS_HPP
#define FRACTAL_RELATION_ROWS_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "fractal/features.hpp"
#include "t5d/relation_scan.hpp"

namespace fractal {

// live_row_map() (features.hpp) in a seventh of the room, so that a scan finds its rows in the nearer caches: for an attacker and a
// victim, each a kind and a side, the live rows of a displacement are 16 in a row or none, and those on the board itself are
// numbered in the order of their squares. Making it checks that, and every row of it, against the map.
class PairRows {
 public:
  struct alignas(64) Pair {
    std::array<std::int32_t, kDisplacementClasses - 1> across{};  // the first row of each displacement; -1: none live
    std::int32_t own = 0;                                                  // the first row on the board itself
    std::array<std::uint8_t, 64> rank{};                                   // and how far from it each square's is; 255: not live
  };
  static constexpr int kPairs = kRelationRows / kRelationSlots;

  PairRows() : pairs_(static_cast<std::size_t>(kPairs)) {
    const LiveRowMap& map = live_row_map();
    for (int n = 0; n < kPairs; ++n) {
      Pair& p = pairs_[static_cast<std::size_t>(n)];
      const int full = n * kRelationSlots;
      p.rank.fill(255);
      int live = 0;
      for (int sq = 0; sq < 64; ++sq) {
        const std::int32_t row = map.live_row(full + sq);
        if (row < 0) continue;
        if (live == 0) p.own = row;
        p.rank[static_cast<std::size_t>(sq)] = static_cast<std::uint8_t>(live++);
      }
      for (std::size_t d = 0; d < p.across.size(); ++d) p.across[d] = map.live_row(full + 64 + kZones * static_cast<int>(d));
      for (int slot = 0; slot < kRelationSlots; ++slot) {
        const std::int32_t row = slot < 64 ? on_board(n, slot) : leaving(n, (slot - 64) / kZones, (slot - 64) % kZones);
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

/// The live rows of a relation in White's view and in Black's (spec 7.3); -1: not live.
struct ViewRows {
  std::int32_t white = -1;
  std::int32_t black = -1;
};
inline ViewRows rows_of(const PairRows& rows, const t5d::RelationHit& f, int height) noexcept {
  const int ac = f.attacker.code() - 1, vc = f.victim.code() - 1;  // a piece's code less one: its kind, its side, whether it moved
  const int ak = ac >> 2, vk = vc >> 2, as = (ac >> 1) & 1, vs = (vc >> 1) & 1;
  const int to = f.victim_square;
  const int black = (height - 1 - (to >> 3)) * 8 + (to & 7);  // Black's view turns the board over
  const int pw = ((ak * 2 + as) * t5d::kPieceKindCount + vk) * 2 + vs;
  const int pb = ((ak * 2 + (as ^ 1)) * t5d::kPieceKindCount + vk) * 2 + (vs ^ 1);
  const Displacement d = displacement_class(f.dl, f.dt);
  if (d == Displacement::SameBoard) return {rows.on_board(pw, to), rows.on_board(pb, black)};
  const int n = static_cast<int>(d) - 1;
  return {rows.leaving(pw, n, zone_of(to)), rows.leaving(pb, n, zone_of(black))};
}

}  // namespace fractal

#endif  // FRACTAL_RELATION_ROWS_HPP

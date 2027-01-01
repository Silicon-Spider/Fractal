// Fractal - include/fractal/features.hpp
//
// The feature index of the net's inputs (docs/SPEC.md 7; NI1-NI6): views, the piece rows
// of a board, the relation rows with their live-row map, the roles of head and past
// boards, and the placement features of a head board. Step 5 of spec 14.2, its first
// part. Indices only: no weights, no arithmetic on them, no evaluation of any kind.
//
// New code written for Fractal. It calls the rules engine copied from Temporal-5D
// (engine/, namespace t5d) through its public headers, unchanged, and implements no rule
// of its own: what a piece reaches, and the rank where a pawn or brawn promotes, are read
// from the engine's movegen (P2); activity, the present and which boards are mandatory
// are the engine's GameState's. Not here: listing a whole position's features, a cap on
// relations per board, accumulators, the feature-set hash, the net file.
//
// THE DEFINITIONS, in this file's words, with the spec's sections.
//
// Views (7, "Views"). Every input is built twice, once in each colour's view. In a view
// a piece is OWN (the view's colour, side 0) or ENEMY (side 1). Black's view mirrors
// ranks within the board's height: rank r becomes H - 1 - r. Files are never mirrored.
// The VIEW SQUARE is view rank x 8 + file, anchored at a1 on every board size: the
// engine numbers squares the same way (t5d/types.hpp: index = rank x 8 + file on every
// board size, a1 = 0, a W x H board using files 0..W-1 and ranks 0..H-1), so on a board
// smaller than 8x8 a square keeps its 8x8 index and only the mirror needs H. Every
// index taken from a square - piece rows, relation squares and zones - is taken from
// the view square, after the mirror.
//
// Piece rows (7.2): 2,048 per board and view.
//  - Rows 0 to 1,535: kind x side x 64 view squares, the kinds in the engine's own
//    order (pawn, knight, bishop, rook, queen, king, unicorn, dragon, princess, brawn,
//    common king, royal queen): row = (kind x 2 + side) x 64 + view square.
//  - Rows 1,536 to 2,047: the unmoved flag of the four kinds whose moves depend on it -
//    king, rook, pawn and brawn, in that order (u = 0..3) - x side x 64:
//    row = 1,536 + (u x 2 + side) x 64 + view square. These are exactly the kinds the
//    engine keeps the flag on (t5d::tracks_unmoved); a piece of any other kind never
//    carries it.
//  - A board's active rows in a view: one kind row per piece, and one unmoved row per
//    piece whose flag is set. The gen-1 kinds (pawn to king) use 1,152 of the 2,048.
//
// Relation rows (7.3, "Index", "Displacement class", "Size").
//  - The DISPLACEMENT CLASS of a relation, from dl (timelines) and dt (whole turns) as a
//    RelationFact carries them, nine in this order: 0 same board (dl = dt = 0);
//    timeline only (dt = 0) with |dl| = 1, 2, 3+ (1, 2, 3); time only (dl = 0) with
//    |dt| = 1, 2, 3+ (4, 5, 6); both with max(|dl|, |dt|) = 1, 2+ (7, 8).
//  - A SLOT: on the attacker's own board (class 0) the victim's view square, 0 to 63;
//    for the eight classes that leave it, 64 + 16 x (class - 1) + zone, the zone being
//    (view rank >> 1) x 4 + (file >> 1) of the victim's view square. 192 slots.
//  - The FULL ROW: attacker kind x attacker side x victim kind x victim side x slot,
//    row = (((attacker kind x 2 + attacker side) x 12 + victim kind) x 2 + victim side)
//    x 192 + slot: 110,592 rows.
//  - The LIVE-ROW MAP numbers the full rows that can fire, compactly, in ascending full-
//    row order. A row is dead, by the first of these that applies:
//     (1) unreached: the engine's movegen never makes it. On the attacker's own board, no
//         piece of that kind and side captures onto that view square from any square;
//         across boards, the kind and side reaches that class from no square at all.
//     (2) promotion rank: a same-board row whose victim stands on the rank where the
//         victim's kind and side promotes - the rank every move of that kind and side
//         onto which promotes, as the engine shows it. (A zone always holds a second
//         rank, so no cross-board row dies this way.)
//     (3) time-only defence: a time-only class with the attacker and victim on one side.
//         A time-only relation always lands on a history board of the attacker's own
//         timeline, and a defence there is not an input (7.3, "Which relations").
//     (4) symmetric half: on the attacker's own board, an ENEMY piece attacking an OWN
//         piece of the same kind. Each view records such a pair once, as own attacks
//         enemy.
//  - The reach behind (1) and (2) is read from movegen once, under the default rules, on
//    8x8 boards (derive_reach). It is expressed in view coordinates, sides and view
//    squares, and the engine gives the same map from either colour's view; one map
//    serves both (live_row_map checks the two are equal).
//  - The GEN-1 SUBSET: the live rows whose attacker and victim kinds are both gen-1
//    kinds.
//  - A FACT'S ROW (relation_row): a fact that is not an input (a defence onto a history
//    board) has no row; an input on a row dead by (4) is the dropped half of a symmetric
//    pair; an input on a row dead by (1), (2) or (3) contradicts the engine's reach or
//    the reading of 7.3, and throws std::logic_error naming the fact.
//
// Roles (7.1), read at a turn start. A head board's role is the first that applies:
// INACTIVE (its timeline is inactive); MANDATORY (the engine's GameState::mandatory:
// under the default rules, an active timeline whose head is in the present with the
// mover to move); OPTIONAL (the mover is to move on it - under the default rules, ahead
// of the present); OPPONENT (the opponent moves next there). A board behind the head of
// an ACTIVE timeline, on that timeline, is NEAR when 1 or 2 half-turns behind the head,
// FAR when 3 or 4, and has no role otherwise. A timeline's past is its own boards only:
// a new branch's is not read from the timeline it left, so a branch has fewer.
//
// Placement (7.4): five features of a head board, 18 values in one block.
//  - Playable for the side to move (offset 0, 3 values): no (the opponent moves next
//    there), mandatory, optional - for the player to move, the same in both views. An
//    inactive head the mover is to move on is optional.
//  - Timeline owner by view (offset 3, 3 values): initial (created by neither player),
//    mine (by the view's colour), theirs.
//  - Distance from the centre (offset 6, 4 values): 0, 1, 2, 3+. It is the magnitude of
//    the timeline's label (t5d::timeline_label): |L| where the game starts on one
//    timeline; where it starts on two, -0 and +0 both count 0 and the rest outward.
//  - Timeline state (offset 10, 2 values): active, inactive.
//  - Delta t to the present (offset 12, 6 values): d = the head's half-turn minus the
//    present's (GameState::present()). Behind when d < 0. Otherwise in whole turns
//    rounded up, ceil(d / 2): 0; 1; 2; 3-4; 5+.

#ifndef FRACTAL_FEATURES_HPP
#define FRACTAL_FEATURES_HPP

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "fractal/relations.hpp"
#include "t5d/board.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"

namespace fractal {

// ==== A. Views =====================================================================

/// A piece's side in a view: own (the view's colour) or enemy.
enum class Side : std::uint8_t { Own = 0, Enemy = 1 };

constexpr int side_index(Side s) noexcept { return static_cast<int>(s); }

constexpr Side side_in_view(t5d::Colour piece_colour, t5d::Colour view) noexcept {
  return piece_colour == view ? Side::Own : Side::Enemy;
}

/// The view rank of `rank` on a board of height `height`: Black's view mirrors it.
constexpr int view_rank(int rank, t5d::Colour view, int height) noexcept {
  return view == t5d::Colour::White ? rank : height - 1 - rank;
}

/// The view square of `square` (the engine's index, rank x 8 + file) on a board of
/// height `height`: view rank x 8 + file.
constexpr int view_square(int square, t5d::Colour view, int height) noexcept {
  return view_rank(t5d::rank_of(square), view, height) * 8 + t5d::file_of(square);
}

/// The 2x2 zone of a view square, 0 to 15: (view rank >> 1) x 4 + (file >> 1).
constexpr int zone_of(int view_sq) noexcept {
  return (t5d::rank_of(view_sq) >> 1) * 4 + (t5d::file_of(view_sq) >> 1);
}

// ==== B. Piece rows ================================================================

inline constexpr int kPieceRows = 2048;
/// Rows 0 .. kPieceKindRows - 1 are the kind rows; the unmoved rows follow.
inline constexpr int kPieceKindRows = t5d::kPieceKindCount * 2 * 64;  // 1,536
inline constexpr int kGen1PieceRows = 1152;

/// The four kinds with unmoved rows, in their order.
inline constexpr std::array<t5d::PieceKind, 4> kUnmovedRowKinds = {
    t5d::PieceKind::King, t5d::PieceKind::Rook, t5d::PieceKind::Pawn, t5d::PieceKind::Brawn};

/// The six kinds of the gen-1 variants: pawn, knight, bishop, rook, queen, king.
constexpr bool is_gen1_kind(t5d::PieceKind k) noexcept {
  switch (k) {
    case t5d::PieceKind::Pawn:
    case t5d::PieceKind::Knight:
    case t5d::PieceKind::Bishop:
    case t5d::PieceKind::Rook:
    case t5d::PieceKind::Queen:
    case t5d::PieceKind::King:
      return true;
    default:
      return false;
  }
}

constexpr int piece_row(t5d::PieceKind kind, Side side, int view_sq) noexcept {
  return (t5d::index_of(kind) * 2 + side_index(side)) * 64 + view_sq;
}

/// The kind's place among kUnmovedRowKinds, or -1.
constexpr int unmoved_slot(t5d::PieceKind kind) noexcept {
  for (int u = 0; u < static_cast<int>(kUnmovedRowKinds.size()); ++u) {
    if (kUnmovedRowKinds[static_cast<std::size_t>(u)] == kind) return u;
  }
  return -1;
}

/// The unmoved row of a piece of `kind`, or -1 for a kind without one.
constexpr int unmoved_row(t5d::PieceKind kind, Side side, int view_sq) noexcept {
  const int u = unmoved_slot(kind);
  return u < 0 ? -1 : kPieceKindRows + (u * 2 + side_index(side)) * 64 + view_sq;
}

/// Whether a piece row is one of the 1,152 the gen-1 kinds use.
bool is_gen1_piece_row(int row) noexcept;

/// The active piece rows of `board` in `view`, ascending. Clears `out` first.
void piece_rows(const t5d::Board& board, t5d::Colour view, std::vector<std::int32_t>& out);

// ==== C. Relation rows =============================================================

/// The nine displacement classes, in index order.
enum class Displacement : std::uint8_t {
  SameBoard = 0,
  Timeline1,
  Timeline2,
  Timeline3Plus,
  Time1,
  Time2,
  Time3Plus,
  Both1,
  Both2Plus,
};

inline constexpr int kDisplacementClasses = 9;

constexpr int class_index(Displacement d) noexcept { return static_cast<int>(d); }

/// The class of a relation `dl` timelines and `dt` whole turns away.
constexpr Displacement displacement_class(int dl, int dt) noexcept {
  const int al = dl < 0 ? -dl : dl;
  const int at = dt < 0 ? -dt : dt;
  if (al == 0 && at == 0) return Displacement::SameBoard;
  if (at == 0) return al == 1 ? Displacement::Timeline1 : al == 2 ? Displacement::Timeline2 : Displacement::Timeline3Plus;
  if (al == 0) return at == 1 ? Displacement::Time1 : at == 2 ? Displacement::Time2 : Displacement::Time3Plus;
  return (al > at ? al : at) == 1 ? Displacement::Both1 : Displacement::Both2Plus;
}

constexpr bool is_time_only(Displacement d) noexcept {
  return d == Displacement::Time1 || d == Displacement::Time2 || d == Displacement::Time3Plus;
}

inline constexpr int kZones = 16;
inline constexpr int kRelationSlots = 64 + kZones * (kDisplacementClasses - 1);  // 192
inline constexpr int kRelationRows = t5d::kPieceKindCount * 2 * t5d::kPieceKindCount * 2 * kRelationSlots;

/// The slot of a victim on view square `view_sq` in class `d`.
constexpr int relation_slot(Displacement d, int view_sq) noexcept {
  return d == Displacement::SameBoard ? view_sq : 64 + kZones * (class_index(d) - 1) + zone_of(view_sq);
}

constexpr int relation_row(t5d::PieceKind attacker, Side attacker_side, t5d::PieceKind victim,
                           Side victim_side, int slot) noexcept {
  return (((t5d::index_of(attacker) * 2 + side_index(attacker_side)) * t5d::kPieceKindCount +
           t5d::index_of(victim)) * 2 + side_index(victim_side)) * kRelationSlots + slot;
}

/// A full row taken apart.
struct RelationRowParts {
  t5d::PieceKind attacker = t5d::PieceKind::Pawn;
  Side attacker_side = Side::Own;
  t5d::PieceKind victim = t5d::PieceKind::Pawn;
  Side victim_side = Side::Own;
  int slot = 0;
  Displacement displacement = Displacement::SameBoard;
  /// The view square for the same board, the zone otherwise.
  int square_or_zone = 0;
};

/// Precondition: 0 <= row < kRelationRows.
RelationRowParts relation_row_parts(int row) noexcept;

/// What the engine's movegen reaches, in view coordinates: per kind (the engine's index)
/// and side (own 0, enemy 1).
struct RelationReach {
  /// The view squares a piece of that kind and side captures onto on its own board,
  /// from some square.
  std::array<std::array<std::uint64_t, 2>, t5d::kPieceKindCount> same_board{};
  /// Bit c (1 to 8): the class c across boards is reached from some square.
  std::array<std::array<std::uint16_t, 2>, t5d::kPieceKindCount> across{};
  /// Per class (index 1 to 8), the zones of the view squares captured onto. The map
  /// does not read it (a reached class keeps every zone); the tests hold G0's finding
  /// that every reached class reaches all 16.
  std::array<std::array<std::array<std::uint16_t, kDisplacementClasses>, 2>, t5d::kPieceKindCount> zones{};
  /// The view rank where that kind and side promotes - every move of it onto that rank
  /// promotes - or -1 for a kind that never does.
  std::array<std::array<std::int8_t, 2>, t5d::kPieceKindCount> promotion_rank{};

  friend bool operator==(const RelationReach&, const RelationReach&) noexcept = default;
};

/// The reach, read from the engine's movegen in `view`'s coordinates under the default
/// rules, on 8x8 boards. For each colour, kind and square: the piece on an 8x8 board
/// whose every other square holds an enemy knight (its captures there), the same piece
/// on an empty board (its quiet moves, for promotion), and the piece alone on the head
/// of a nine-timeline multiverse whose boards of its colour in one class, every square,
/// hold enemy knights and whose other boards are empty, once per class (its captures
/// across boards: a slide's intermediate boards lie in a lower class of the same family,
/// so it ends in the class asked for). Throws std::logic_error if a kind has two
/// promotion ranks.
RelationReach derive_reach(t5d::Colour view);

/// Why a full row is live or dead, in the order the map applies them.
enum class RowFate : std::uint8_t {
  Live = 0,
  Unreached,        // (1)
  PromotionRank,    // (2)
  TimeOnlyDefence,  // (3)
  SymmetricHalf,    // (4)
};

inline constexpr int kRowFates = 5;

const char* fate_name(RowFate f) noexcept;

/// The live-row map of a reach.
class LiveRowMap {
 public:
  explicit LiveRowMap(const RelationReach& reach);

  const RelationReach& reach() const noexcept { return reach_; }
  /// Preconditions: 0 <= full_row < kRelationRows; 0 <= live_row < live_count().
  RowFate fate(int full_row) const noexcept { return fate_[static_cast<std::size_t>(full_row)]; }
  /// The compact number of a full row, or -1 for a dead one.
  std::int32_t live_row(int full_row) const noexcept { return live_[static_cast<std::size_t>(full_row)]; }
  std::int32_t full_row(int live_row) const noexcept { return full_[static_cast<std::size_t>(live_row)]; }
  int live_count() const noexcept { return static_cast<int>(full_.size()); }
  /// Rows of each fate.
  int count(RowFate f) const noexcept { return counts_[static_cast<std::size_t>(f)]; }
  /// The live rows on the attacker's own board (slot < 64).
  int live_on_own_board() const noexcept { return own_board_; }
  /// The gen-1 subset: compact numbers, ascending.
  const std::vector<std::int32_t>& gen1_rows() const noexcept { return gen1_; }
  /// Of them, on the attacker's own board.
  int gen1_on_own_board() const noexcept { return gen1_own_board_; }

 private:
  RelationReach reach_;
  std::vector<RowFate> fate_;
  std::vector<std::int32_t> live_;
  std::vector<std::int32_t> full_;
  std::vector<std::int32_t> gen1_;
  std::array<int, kRowFates> counts_{};
  int own_board_ = 0;
  int gen1_own_board_ = 0;
};

/// The map, derived from the engine on the first call (thread-safe) and kept: the reach
/// is read once for each colour, and the map derived for White's view must equal the
/// one derived for Black's (std::logic_error otherwise).
const LiveRowMap& live_row_map();

/// What became of a fact.
enum class FactOutcome : std::uint8_t {
  Live = 0,       // an input on a live row
  NotAnInput,     // a defence onto a history board (is_input false)
  SymmetricHalf,  // an input on the dropped half of a symmetric pair
};

struct RelationRow {
  FactOutcome outcome = FactOutcome::Live;
  /// The fact's full row in the view (for every fact, input or not).
  std::int32_t full = -1;
  /// The compact row; -1 unless the outcome is Live.
  std::int32_t live = -1;

  friend bool operator==(const RelationRow&, const RelationRow&) noexcept = default;
};

/// "Ra1 (0,4) -> Pa2 (0,4) dl 0 dt 0": a fact, for messages.
std::string describe(const RelationFact& fact);

/// A fact's full row in `view`, its boards `board_height` ranks high (the game's board
/// size). Throws std::invalid_argument for a fact with no piece on either end or a
/// victim square off such a board, and std::logic_error for a displacement that
/// contradicts its boards (zero onto another board, or not zero onto its own).
std::int32_t relation_full_row(const RelationFact& fact, t5d::Colour view, int board_height);

/// A fact's row in `view`: see "A FACT'S ROW" above. Throws as relation_full_row, and
/// std::logic_error, naming the fact, for an input on a row dead by (1), (2) or (3).
RelationRow relation_row(const RelationFact& fact, t5d::Colour view, int board_height,
                         const LiveRowMap& map = live_row_map());

// ==== D. Roles and placement =======================================================

enum class HeadRole : std::uint8_t { Inactive = 0, Mandatory, Optional, Opponent };
enum class PastRole : std::uint8_t { None = 0, Near, Far };

/// The role of timeline `timeline`'s head at the turn start `s`. Throws
/// std::invalid_argument for a timeline the multiverse lacks.
HeadRole head_role(const t5d::GameState& s, int timeline);

/// The role of the board at (timeline, half_turn): Near or Far for a board of an active
/// timeline 1-2 or 3-4 half-turns behind its head, None for anything else (the head, a
/// board further back, a half-turn the timeline holds no board at - before a branch's
/// first board included - or any board of an inactive timeline). Throws
/// std::invalid_argument for a timeline the multiverse lacks.
PastRole past_role(const t5d::GameState& s, int timeline, int half_turn);

/// The same for a board an active timeline holds, `behind` half-turns before its head.
constexpr PastRole past_role_behind(int behind) noexcept {
  return behind >= 1 && behind <= 2 ? PastRole::Near : behind >= 3 && behind <= 4 ? PastRole::Far : PastRole::None;
}

enum class Playable : std::uint8_t { No = 0, Mandatory, Optional };
enum class Owner : std::uint8_t { Initial = 0, Mine, Theirs };
enum class CentreDistance : std::uint8_t { Zero = 0, One, Two, ThreePlus };
enum class TimelineState : std::uint8_t { Active = 0, Inactive };
enum class PresentDelta : std::uint8_t { Behind = 0, Zero, One, Two, ThreeToFour, FivePlus };

inline constexpr int kPlayableOffset = 0;
inline constexpr int kOwnerOffset = 3;
inline constexpr int kDistanceOffset = 6;
inline constexpr int kStateOffset = 10;
inline constexpr int kDeltaOffset = 12;
inline constexpr int kPlacementFeatures = 18;

/// The distance bucket of timeline position `position` in a game that starts on an even
/// (two) or odd (one) number of timelines: the magnitude of its label, 3+ at 3.
CentreDistance centre_distance(int position, bool even) noexcept;

/// The Delta t bucket of a head at `head_half_turn` with the present at
/// `present_half_turn`.
constexpr PresentDelta present_delta(int head_half_turn, int present_half_turn) noexcept {
  const int d = head_half_turn - present_half_turn;
  if (d < 0) return PresentDelta::Behind;
  const int turns = (d + 1) / 2;  // whole turns, rounded up
  if (turns == 0) return PresentDelta::Zero;
  if (turns == 1) return PresentDelta::One;
  if (turns == 2) return PresentDelta::Two;
  if (turns <= 4) return PresentDelta::ThreeToFour;
  return PresentDelta::FivePlus;
}

/// The five placement features of a head board in a view.
struct Placement {
  Playable playable = Playable::No;
  Owner owner = Owner::Initial;
  CentreDistance distance = CentreDistance::Zero;
  TimelineState state = TimelineState::Active;
  PresentDelta delta = PresentDelta::Zero;

  /// The five active features, offsets into the block of 18, ascending.
  std::array<int, 5> features() const noexcept;

  friend bool operator==(const Placement&, const Placement&) noexcept = default;
};

/// The placement of timeline `timeline`'s head at the turn start `s`, in `view`.
/// Throws std::invalid_argument for a timeline the multiverse lacks.
Placement placement(const t5d::GameState& s, int timeline, t5d::Colour view);

/// A head's role and its placement in both views, White's first, from one reading of the state: equal to head_role() and
/// placement(). Throws as they do.
struct HeadPlace {
  HeadRole role = HeadRole::Opponent;
  std::array<Placement, 2> placement{};
};
HeadPlace head_place(const t5d::GameState& s, int timeline);

/// How many placements there are, and a placement's number below that.
inline constexpr int kPlacements = 3 * 3 * 4 * 2 * 6;
constexpr int placement_index(const Placement& p) noexcept {
  return (((static_cast<int>(p.playable) * 3 + static_cast<int>(p.owner)) * 4 + static_cast<int>(p.distance)) * 2 +
          static_cast<int>(p.state)) * 6 + static_cast<int>(p.delta);
}

}  // namespace fractal

#endif  // FRACTAL_FEATURES_HPP

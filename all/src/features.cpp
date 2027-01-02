// Fractal - src/features.cpp
//
// The feature index of include/fractal/features.hpp (docs/SPEC.md 7; NI1-NI6): views,
// piece rows, relation rows and their live-row map, roles and placement, as defined
// there.
//
// New code written for Fractal. The reach behind the live-row map is read from the rules
// engine's movegen, copied from Temporal-5D, through its public headers; activity, the
// present, the mandatory boards and the timelines' labels are the engine's own. It
// implements no rule: no movement table, no promotion rank written down. The approach of
// the reach (each kind on every square of an 8x8 board and of a nine-timeline
// multiverse, movegen asked what it captures) is Phase 0's probe in fractal-relhist,
// Fractal's own tool. Indices only: no evaluation of any kind.

#include "fractal/features.hpp"

#include <algorithm>
#include <bit>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/timeline.hpp"

namespace fractal {

namespace {

using t5d::Board;
using t5d::BoardBuilder;
using t5d::BoardRef;
using t5d::BoardSize;
using t5d::Colour;
using t5d::GameState;
using t5d::Move;
using t5d::MoveList;
using t5d::Multiverse;
using t5d::NewTimeline;
using t5d::Piece;
using t5d::PieceKind;
using t5d::Timeline;

constexpr std::size_t kKinds = static_cast<std::size_t>(t5d::kPieceKindCount);

// ---- the reach, in absolute coordinates, one colour at a time -----------------------

// The probe's multiverse: timelines -4..+4, all initial (so all active), every board of
// both colours present. Timeline 0 runs from T1 (White to move) to the attacker's head
// at T5 with the attacker's colour to move; the others run on to T9. So from the head
// every displacement with |dl| <= 4 and |dt| <= 4 whole turns that a destination can
// have exists: the open classes (3+, 2+) start well inside it.
constexpr int kProbeHeadTurn = 5;
constexpr int kProbeFarTurn = 9;
constexpr int kProbeTimelines = 4;

struct ColourProbe {
  /// Squares captured onto on the piece's own board.
  std::array<std::uint64_t, kKinds> same{};
  /// Per class (index 1 to 8), squares captured onto on another board.
  std::array<std::array<std::uint64_t, kDisplacementClasses>, kKinds> across{};
  /// Bit r: some move lands on rank r; some move lands there without promoting.
  std::array<std::uint8_t, kKinds> ranks_reached{};
  std::array<std::uint8_t, kKinds> ranks_plain{};
};

[[noreturn]] void probe_broken(const std::string& what) {
  throw std::logic_error("feature rows: the reach probe met what movegen never does: " + what);
}

/// The probe's multiverse for colour c, with every board of c's colour whose
/// displacement from the head falls in class `filled` full of `filler` (every square),
/// every other board empty (the head too). `filled` 0 fills nothing.
Multiverse probe_multiverse(Colour c, int filled, const BoardRef& empty, const BoardRef& full) {
  Multiverse mv(BoardSize{}, false);
  const int head = t5d::half_turn(kProbeHeadTurn, c);
  std::vector<int> order{0};
  for (int k = 1; k <= kProbeTimelines; ++k) {
    order.push_back(k);
    order.push_back(-k);
  }
  for (const int tl : order) {
    NewTimeline nt;
    nt.position = tl;
    nt.first_half_turn = t5d::half_turn(1, Colour::White);
    const int last = tl == 0 ? head : t5d::half_turn(kProbeFarTurn, c);
    for (int h = nt.first_half_turn; h <= last; ++h) {
      bool fill = false;
      if (filled != 0 && t5d::to_move_at(h) == c && !(tl == 0 && h == head)) {
        fill = class_index(displacement_class(tl, (h - head) / 2)) == filled;
      }
      nt.boards.push_back(fill ? full : empty);
    }
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(c);
  return mv;
}

ColourProbe probe_colour(Colour c) {
  const t5d::RuleOptions rules{};
  const int head = t5d::half_turn(kProbeHeadTurn, c);
  const Piece filler(PieceKind::Knight, t5d::opposite(c));
  BoardBuilder fill(BoardSize{});
  for (int sq = 0; sq < t5d::kSquareCount; ++sq) fill.put(sq, filler);
  const BoardRef full = fill.publish();
  const BoardRef empty = BoardBuilder(BoardSize{}).publish();

  // The piece's own board alone, at the head's half-turn (nothing to travel to).
  Multiverse single(BoardSize{}, false);
  {
    NewTimeline nt;
    nt.position = 0;
    nt.first_half_turn = head;
    nt.boards.push_back(empty);
    single.add_timeline(std::move(nt));
    single.set_to_move(c);
  }
  std::vector<Multiverse> layered;
  for (int x = 0; x < kDisplacementClasses; ++x) layered.push_back(probe_multiverse(c, x, empty, full));

  ColourProbe out;
  MoveList moves;
  for (std::size_t k = 0; k < kKinds; ++k) {
    const Piece piece(static_cast<PieceKind>(k), c);
    const auto note_rank = [&](const Move& m) {
      const auto bit = static_cast<std::uint8_t>(1U << t5d::rank_of(m.to_square));
      out.ranks_reached[k] = static_cast<std::uint8_t>(out.ranks_reached[k] | bit);
      if (!m.promotes()) out.ranks_plain[k] = static_cast<std::uint8_t>(out.ranks_plain[k] | bit);
    };
    for (int sq = 0; sq < t5d::kSquareCount; ++sq) {
      // Its captures on its own board: every other square an enemy.
      BoardBuilder crowded(*full);
      crowded.put(sq, piece);
      const BoardRef on_full = crowded.publish();
      moves.clear();
      t5d::append_moves_from(single, rules, 0, head, *on_full, sq, moves);
      for (const Move& m : moves) {
        note_rank(m);
        if (!m.physical()) probe_broken("a move off the only board");
        if (m.capture()) out.same[k] |= t5d::square_bit(m.en_passant() ? m.aux_square : m.to_square);
      }
      // Alone: its quiet moves on its own board, and across boards, class by class.
      BoardBuilder lone(*empty);
      lone.put(sq, piece);
      const BoardRef alone = lone.publish();
      for (int x = 0; x < kDisplacementClasses; ++x) {
        moves.clear();
        t5d::append_moves_from(layered[static_cast<std::size_t>(x)], rules, 0, head, *alone, sq, moves);
        for (const Move& m : moves) {
          note_rank(m);
          if (!m.capture()) continue;
          if (m.physical()) probe_broken("a capture on an empty board");
          const int step = m.to_half_turn - head;
          if (step % 2 != 0) probe_broken("an odd half-turn step");
          const int cls = class_index(displacement_class(m.to_timeline, step / 2));
          if (cls != x) probe_broken("a capture on an empty board of another class");
          out.across[k][static_cast<std::size_t>(cls)] |= t5d::square_bit(m.to_square);
        }
      }
    }
  }
  return out;
}

/// An 8x8 square set in a view.
std::uint64_t in_view(std::uint64_t squares, Colour view) {
  std::uint64_t out = 0;
  for (; squares != 0; squares &= squares - 1) {
    out |= t5d::square_bit(view_square(std::countr_zero(squares), view, 8));
  }
  return out;
}

std::uint16_t zones_of(std::uint64_t view_squares) {
  unsigned out = 0;
  for (; view_squares != 0; view_squares &= view_squares - 1) out |= 1U << zone_of(std::countr_zero(view_squares));
  return static_cast<std::uint16_t>(out);
}

/// The one rank where every move landing there promotes, or -1. Throws if two are.
int promotion_rank_of(std::uint8_t reached, std::uint8_t plain, PieceKind kind) {
  const unsigned only = static_cast<unsigned>(reached) & ~static_cast<unsigned>(plain) & 0xFFU;
  if (only == 0) return -1;
  if (std::popcount(only) != 1) {
    throw std::logic_error(std::string("feature rows: the engine promotes a ") + t5d::letter_of(kind) +
                           " on more than one rank");
  }
  return std::countr_zero(only);
}

RelationReach assemble(const ColourProbe& white, const ColourProbe& black, Colour view) {
  RelationReach r;
  for (const Colour c : {Colour::White, Colour::Black}) {
    const ColourProbe& p = c == Colour::White ? white : black;
    const auto side = static_cast<std::size_t>(side_index(side_in_view(c, view)));
    for (std::size_t k = 0; k < kKinds; ++k) {
      r.same_board[k][side] = in_view(p.same[k], view);
      for (int x = 1; x < kDisplacementClasses; ++x) {
        const std::uint64_t squares = p.across[k][static_cast<std::size_t>(x)];
        if (squares == 0) continue;
        r.across[k][side] = static_cast<std::uint16_t>(r.across[k][side] | (1U << x));
        r.zones[k][side][static_cast<std::size_t>(x)] = zones_of(in_view(squares, view));
      }
      const int rank = promotion_rank_of(p.ranks_reached[k], p.ranks_plain[k], static_cast<PieceKind>(k));
      r.promotion_rank[k][side] = static_cast<std::int8_t>(rank < 0 ? -1 : view_rank(rank, view, 8));
    }
  }
  return r;
}

// ---- messages ---------------------------------------------------------------------------

std::string square_text(int square) {
  return square >= 0 && square < t5d::kSquareCount ? t5d::square_name(square) : "?" + std::to_string(square);
}

const char* view_name(Colour view) { return view == Colour::White ? "White" : "Black"; }

const Timeline& timeline_of(const GameState& s, int timeline) {
  const Timeline* t = s.multiverse().timeline(timeline);
  if (t == nullptr) {
    throw std::invalid_argument("feature placement: no timeline " + std::to_string(timeline) + " in the multiverse");
  }
  return *t;
}

}  // namespace

// ==== B. Piece rows =================================================================

bool is_gen1_piece_row(int row) noexcept {
  if (row < 0 || row >= kPieceRows) return false;
  if (row < kPieceKindRows) return is_gen1_kind(static_cast<PieceKind>(row / 128));
  return is_gen1_kind(kUnmovedRowKinds[static_cast<std::size_t>((row - kPieceKindRows) / 128)]);
}

void piece_rows(const Board& board, Colour view, std::vector<std::int32_t>& out) {
  out.clear();
  const int height = board.height();
  for (std::uint64_t bits = board.occupied(); bits != 0; bits &= bits - 1) {
    const int square = std::countr_zero(bits);
    const Piece p = board.at(square);
    const int vsq = view_square(square, view, height);
    const Side side = side_in_view(p.colour(), view);
    out.push_back(piece_row(p.kind(), side, vsq));
    if (p.unmoved()) {
      const int u = unmoved_row(p.kind(), side, vsq);
      if (u < 0) {
        throw std::logic_error(std::string("piece rows: an unmoved flag on a ") + t5d::letter_of(p.kind()) +
                               ", a kind the engine never flags");
      }
      out.push_back(u);
    }
  }
  std::sort(out.begin(), out.end());
}

// ==== C. Relation rows ==============================================================

RelationRowParts relation_row_parts(int row) noexcept {
  RelationRowParts p;
  p.slot = row % kRelationSlots;
  int rest = row / kRelationSlots;
  p.victim_side = static_cast<Side>(rest % 2);
  rest /= 2;
  p.victim = static_cast<PieceKind>(rest % t5d::kPieceKindCount);
  rest /= t5d::kPieceKindCount;
  p.attacker_side = static_cast<Side>(rest % 2);
  p.attacker = static_cast<PieceKind>(rest / 2);
  if (p.slot < 64) {
    p.displacement = Displacement::SameBoard;
    p.square_or_zone = p.slot;
  } else {
    p.displacement = static_cast<Displacement>(1 + (p.slot - 64) / kZones);
    p.square_or_zone = (p.slot - 64) % kZones;
  }
  return p;
}

RelationReach derive_reach(Colour view) {
  return assemble(probe_colour(Colour::White), probe_colour(Colour::Black), view);
}

const char* fate_name(RowFate f) noexcept {
  switch (f) {
    case RowFate::Live: return "live";
    case RowFate::Unreached: return "unreached by the engine's movegen";
    case RowFate::PromotionRank: return "a victim on its promotion rank";
    case RowFate::TimeOnlyDefence: return "a time-only defence";
    case RowFate::SymmetricHalf: return "the dropped half of a symmetric pair";
  }
  return "?";
}

LiveRowMap::LiveRowMap(const RelationReach& reach)
    : reach_(reach),
      fate_(static_cast<std::size_t>(kRelationRows), RowFate::Live),
      live_(static_cast<std::size_t>(kRelationRows), -1) {
  for (int row = 0; row < kRelationRows; ++row) {
    const RelationRowParts p = relation_row_parts(row);
    const auto ak = static_cast<std::size_t>(t5d::index_of(p.attacker));
    const auto as = static_cast<std::size_t>(side_index(p.attacker_side));
    const auto vk = static_cast<std::size_t>(t5d::index_of(p.victim));
    const auto vs = static_cast<std::size_t>(side_index(p.victim_side));
    RowFate f = RowFate::Live;
    if (p.displacement == Displacement::SameBoard) {
      const int promotion = reach.promotion_rank[vk][vs];
      if (((reach.same_board[ak][as] >> p.square_or_zone) & 1U) == 0) {
        f = RowFate::Unreached;
      } else if (promotion >= 0 && t5d::rank_of(p.square_or_zone) == promotion) {
        f = RowFate::PromotionRank;
      } else if (p.attacker == p.victim && p.attacker_side == Side::Enemy && p.victim_side == Side::Own) {
        f = RowFate::SymmetricHalf;
      }
    } else {
      if (((static_cast<unsigned>(reach.across[ak][as]) >> class_index(p.displacement)) & 1U) == 0) {
        f = RowFate::Unreached;
      } else if (is_time_only(p.displacement) && p.attacker_side == p.victim_side) {
        f = RowFate::TimeOnlyDefence;
      }
    }
    fate_[static_cast<std::size_t>(row)] = f;
    ++counts_[static_cast<std::size_t>(f)];
    if (f != RowFate::Live) continue;
    const auto compact = static_cast<std::int32_t>(full_.size());
    live_[static_cast<std::size_t>(row)] = compact;
    full_.push_back(row);
    const bool own_board = p.slot < 64;
    if (own_board) ++own_board_;
    if (is_gen1_kind(p.attacker) && is_gen1_kind(p.victim)) {
      gen1_.push_back(compact);
      if (own_board) ++gen1_own_board_;
    }
  }
}

const LiveRowMap& live_row_map() {
  static const LiveRowMap map = [] {
    const ColourProbe white = probe_colour(Colour::White);
    const ColourProbe black = probe_colour(Colour::Black);
    const RelationReach from_white = assemble(white, black, Colour::White);
    const RelationReach from_black = assemble(white, black, Colour::Black);
    if (!(from_white == from_black)) {
      throw std::logic_error(
          "feature rows: the engine's reach in White's view differs from its reach in Black's view");
    }
    return LiveRowMap(from_white);
  }();
  return map;
}

std::string describe(const RelationFact& f) {
  std::string s(1, f.attacker.letter());
  s += square_text(f.attacker_square) + " (" + std::to_string(f.attacker_timeline) + "," +
       std::to_string(f.attacker_half_turn) + (f.attacker_on_copy ? " copy" : "") + ") -> ";
  s += std::string(1, f.victim.letter()) + square_text(f.victim_square) + " (" +
       std::to_string(f.victim_timeline) + "," + std::to_string(f.victim_half_turn) +
       (f.victim_on_copy ? " copy" : "") + (f.victim_on_head ? " head" : "") + ")";
  s += " dl " + std::to_string(f.dl) + " dt " + std::to_string(f.dt);
  if (f.en_passant) s += " en passant";
  if (f.passed) s += " passed";
  return s;
}

std::int32_t relation_full_row(const RelationFact& f, Colour view, int board_height) {
  if (f.attacker.empty() || f.victim.empty()) {
    throw std::invalid_argument("feature rows: a fact without a piece on one end: " + describe(f));
  }
  if (board_height < BoardSize::kMin || board_height > BoardSize::kMax) {
    throw std::invalid_argument("feature rows: a board height of " + std::to_string(board_height));
  }
  if (f.victim_square < 0 || f.victim_square >= t5d::kSquareCount || t5d::rank_of(f.victim_square) >= board_height) {
    throw std::invalid_argument("feature rows: a victim square off a board " + std::to_string(board_height) +
                                " ranks high: " + describe(f));
  }
  const Displacement d = displacement_class(f.dl, f.dt);
  const bool own_board = f.victim_timeline == f.attacker_timeline && f.victim_half_turn == f.attacker_half_turn;
  if ((d == Displacement::SameBoard) != own_board) {
    throw std::logic_error("feature rows: a displacement that contradicts its boards: " + describe(f));
  }
  return relation_row(f.attacker.kind(), side_in_view(f.attacker.colour(), view), f.victim.kind(),
                      side_in_view(f.victim.colour(), view),
                      relation_slot(d, view_square(f.victim_square, view, board_height)));
}

RelationRow relation_row(const RelationFact& f, Colour view, int board_height, const LiveRowMap& map) {
  RelationRow r;
  r.full = relation_full_row(f, view, board_height);
  if (!is_input(f)) {
    r.outcome = FactOutcome::NotAnInput;
    return r;
  }
  const RowFate fate = map.fate(r.full);
  switch (fate) {
    case RowFate::Live:
      r.outcome = FactOutcome::Live;
      r.live = map.live_row(r.full);
      return r;
    case RowFate::SymmetricHalf:
      r.outcome = FactOutcome::SymmetricHalf;
      return r;
    default:
      throw std::logic_error(std::string("feature rows: an input fact on a row that can never fire (") +
                             fate_name(fate) + "): " + describe(f) + ", in " + view_name(view) +
                             "'s view, full row " + std::to_string(r.full));
  }
}

// ==== D. Roles and placement ========================================================

HeadRole head_role(const GameState& s, int timeline) {
  (void)timeline_of(s, timeline);
  if (!s.active(timeline)) return HeadRole::Inactive;
  if (s.mandatory(timeline)) return HeadRole::Mandatory;
  if (s.playable_by_mover(timeline)) return HeadRole::Optional;
  return HeadRole::Opponent;
}

PastRole past_role(const GameState& s, int timeline, int half_turn) {
  const Timeline& t = timeline_of(s, timeline);
  if (!s.active(timeline) || !t.contains(half_turn)) return PastRole::None;
  return past_role_behind(t.last_half_turn() - half_turn);
}

CentreDistance centre_distance(int position, bool even) noexcept {
  const int m = t5d::timeline_label(position, even).magnitude;
  return m >= 3 ? CentreDistance::ThreePlus : static_cast<CentreDistance>(m);
}

std::array<int, 5> Placement::features() const noexcept {
  return {kPlayableOffset + static_cast<int>(playable), kOwnerOffset + static_cast<int>(owner),
          kDistanceOffset + static_cast<int>(distance), kStateOffset + static_cast<int>(state),
          kDeltaOffset + static_cast<int>(delta)};
}

Placement placement(const GameState& s, int timeline, Colour view) {
  const Timeline& t = timeline_of(s, timeline);
  Placement p;
  if (!s.playable_by_mover(timeline)) {
    p.playable = Playable::No;
  } else {
    p.playable = s.mandatory(timeline) ? Playable::Mandatory : Playable::Optional;
  }
  const std::optional<Colour> creator = t.creator();
  p.owner = !creator ? Owner::Initial : *creator == view ? Owner::Mine : Owner::Theirs;
  p.distance = centre_distance(timeline, s.multiverse().even());
  p.state = s.active(timeline) ? TimelineState::Active : TimelineState::Inactive;
  p.delta = present_delta(t.last_half_turn(), s.present());
  return p;
}

HeadPlace head_place(const GameState& s, int timeline) {
  const Timeline& t = timeline_of(s, timeline);
  const bool active = s.active(timeline);
  const bool playable = s.playable_by_mover(timeline);
  const bool mandatory = s.mandatory(timeline);
  HeadPlace h;
  h.role = !active ? HeadRole::Inactive : mandatory ? HeadRole::Mandatory : playable ? HeadRole::Optional : HeadRole::Opponent;
  Placement p;
  p.playable = !playable ? Playable::No : mandatory ? Playable::Mandatory : Playable::Optional;
  p.distance = centre_distance(timeline, s.multiverse().even());
  p.state = active ? TimelineState::Active : TimelineState::Inactive;
  p.delta = present_delta(t.last_half_turn(), s.present());
  const std::optional<Colour> creator = t.creator();
  for (const Colour view : {Colour::White, Colour::Black}) {
    p.owner = !creator ? Owner::Initial : *creator == view ? Owner::Mine : Owner::Theirs;
    h.placement[static_cast<std::size_t>(t5d::index_of(view))] = p;
  }
  return h;
}

}  // namespace fractal

// Fractal - src/relations.cpp
//
// The relation-fact source of include/fractal/relations.hpp (docs/SPEC.md 3.3 item 4,
// 7.3): the reading described there, over the rules engine's unchanged movegen API.
//
// New code written for Fractal: the library form of the reading tools/relhist reads for
// its histograms (Phase 0), returning facts instead of counting them. It calls the rules
// engine copied from Temporal-5D through its public headers and implements no rule of its
// own: captures are movegen's capture moves, defences movegen's Defence relations (P2).
// No evaluation of any kind.

#include "fractal/relations.hpp"

#include <optional>
#include <stdexcept>
#include <string>

#include "t5d/board.hpp"

namespace fractal {

namespace {

using t5d::Board;
using t5d::BoardBuilder;
using t5d::Colour;
using t5d::GeometricRelation;
using t5d::Move;
using t5d::Multiverse;
using t5d::Piece;
using t5d::Timeline;
using t5d::TimelineRef;

[[noreturn]] void broken(const std::string& what) {
  throw std::logic_error("relation facts: movegen broke its contract: " + what);
}

[[noreturn]] void misread(const std::string& what) {
  throw std::logic_error("relation facts: a reading the source never makes: " + what);
}

/// Colour c's passed multiverse: the real one, with an unchanged copy of the head, its
/// en-passant square cleared, appended to every timeline whose head c is not to move on.
Multiverse passed_multiverse(const Multiverse& real, Colour c) {
  Multiverse mv = real;  // shares every timeline until one is appended to
  for (const TimelineRef& t : real.timelines()) {
    if (t5d::to_move_at(t->last_half_turn()) == c) continue;
    BoardBuilder copy(*t->head());
    copy.set_en_passant(t5d::kNoSquare);
    mv.append_board(t->position(), copy.publish());
  }
  return mv;
}

/// Where a victim reached at (timeline, half_turn) stands in the real multiverse.
struct VictimBoard {
  const Board* board = nullptr;
  int half_turn = 0;
  bool on_copy = false;
  bool on_head = false;
};

VictimBoard victim_board(const Multiverse& real, const detail::HeadReading& reading, int timeline,
                         int half_turn) {
  const Timeline* t = real.timeline(timeline);
  if (t == nullptr) broken("a target on timeline " + std::to_string(timeline) + ", which the real multiverse lacks");
  VictimBoard v;
  // A passed copy stands one half-turn after its head; nothing else can.
  v.on_copy = half_turn == t->last_half_turn() + 1;
  if (v.on_copy && !reading.passed) {
    broken("a target beyond its timeline's head in a reading of the real multiverse");
  }
  v.half_turn = v.on_copy ? half_turn - 1 : half_turn;
  v.board = t->board_at(v.half_turn);
  if (v.board == nullptr) {
    broken("a target board (" + std::to_string(timeline) + ", " + std::to_string(half_turn) +
           ") that is neither in the real multiverse nor a passed copy");
  }
  v.on_head = v.half_turn == t->last_half_turn();
  return v;
}

/// dt in whole turns from the half-turns movegen gave; an odd difference breaks L4.
std::int32_t whole_turns(int from_half_turn, int to_half_turn) {
  const int step = to_half_turn - from_half_turn;
  if (step % 2 != 0) {
    broken("an odd half-turn difference (" + std::to_string(from_half_turn) + " to " +
           std::to_string(to_half_turn) + ")");
  }
  return static_cast<std::int32_t>(step / 2);
}

/// The same capture but for the promotion piece: what movegen repeats once per
/// promotion piece.
bool same_capture(const Move& a, const Move& b) noexcept {
  return a.from_timeline == b.from_timeline && a.from_half_turn == b.from_half_turn &&
         a.from_square == b.from_square && a.to_timeline == b.to_timeline &&
         a.to_half_turn == b.to_half_turn && a.to_square == b.to_square &&
         a.aux_square == b.aux_square && a.piece == b.piece && a.captured == b.captured &&
         a.flags == b.flags;
}

}  // namespace

namespace detail {

void append_head_facts(const Multiverse& real, const HeadReading& reading,
                       std::span<const Move> moves, std::span<const GeometricRelation> relations,
                       std::vector<RelationFact>& out) {
  const Timeline* line = real.timeline(reading.timeline);
  if (line == nullptr || line->last_half_turn() != reading.half_turn) {
    misread("a reading of (" + std::to_string(reading.timeline) + ", " +
            std::to_string(reading.half_turn) + "), which is no head board of the real multiverse");
  }
  if (reading.on_copy && !reading.passed) misread("a reading from a passed copy on the real multiverse");
  const Board& head = *line->head();
  // The board the pieces were read from: the head, or its passed copy one half-turn on.
  const int source_half_turn = reading.half_turn + (reading.on_copy ? 1 : 0);

  const auto fact_base = [&](Piece attacker, int from_square) {
    RelationFact f;
    f.attacker = attacker;
    f.attacker_square = static_cast<std::int8_t>(from_square);
    f.attacker_timeline = static_cast<std::int32_t>(reading.timeline);
    f.attacker_half_turn = static_cast<std::int32_t>(reading.half_turn);
    f.attacker_on_copy = reading.on_copy;
    f.passed = reading.passed;
    return f;
  };

  // Attacks: the capture moves. movegen lists a promoting capture once per promotion
  // piece, one after another; the first of the run stands for it.
  const Move* previous = nullptr;
  for (const Move& m : moves) {
    if (!m.capture()) {
      if (!m.captured.empty()) broken("a move that takes a piece without the capture flag");
      continue;
    }
    if (previous != nullptr && same_capture(*previous, m)) {
      if (!m.promotes() || m.promotion == previous->promotion) {
        broken("a capture repeated that is not the next promotion piece of a promoting capture");
      }
      previous = &m;
      continue;
    }
    previous = &m;
    if (m.from_timeline != reading.timeline || m.from_half_turn != source_half_turn) {
      broken("a capture from (" + std::to_string(m.from_timeline) + ", " +
             std::to_string(m.from_half_turn) + "), not the board read (" +
             std::to_string(reading.timeline) + ", " + std::to_string(source_half_turn) + ")");
    }
    if (m.piece.empty() || m.piece.colour() != reading.colour || head.at(m.from_square) != m.piece) {
      broken("a capturing piece that is not the reading colour's piece on its square of the head");
    }
    if (m.captured.empty()) broken("a capture with no captured piece");
    if (m.captured.colour() == reading.colour) broken("a capture of a piece of the capturing colour");
    if (m.en_passant() && !m.physical()) broken("an en-passant capture between boards");
    const int victim_square = m.en_passant() ? m.aux_square : m.to_square;
    const VictimBoard v = victim_board(real, reading, m.to_timeline, m.to_half_turn);
    if (v.board->at(victim_square) != m.captured) {
      broken("a captured piece that is not the piece on its square of the real board");
    }
    RelationFact f = fact_base(m.piece, m.from_square);
    f.victim = m.captured;
    f.victim_square = static_cast<std::int8_t>(victim_square);
    f.victim_timeline = m.to_timeline;
    f.victim_half_turn = static_cast<std::int32_t>(v.half_turn);
    f.victim_on_copy = v.on_copy;
    f.victim_on_head = v.on_head;
    f.en_passant = m.en_passant();
    f.dl = m.to_timeline - m.from_timeline;
    f.dt = whole_turns(m.from_half_turn, m.to_half_turn);
    out.push_back(f);
  }

  // Defences: the Defence relations. They carry no pieces: the defender is the head's
  // piece (a copy holds the head's pieces), the defended one the real board's.
  for (const GeometricRelation& r : relations) {
    if (r.kind != GeometricRelation::Kind::Defence) broken("a geometric relation of a kind not asked for");
    if (r.from_timeline != reading.timeline || r.from_half_turn != source_half_turn) {
      broken("a defence from (" + std::to_string(r.from_timeline) + ", " +
             std::to_string(r.from_half_turn) + "), not the board read (" +
             std::to_string(reading.timeline) + ", " + std::to_string(source_half_turn) + ")");
    }
    const Piece defender = head.at(r.from_square);
    if (defender.empty() || defender.colour() != reading.colour) {
      broken("a defending square that holds no piece of the reading colour on the head");
    }
    const VictimBoard v = victim_board(real, reading, r.to_timeline, r.to_half_turn);
    const Piece defended = v.board->at(r.to_square);
    if (defended.empty()) broken("a defence onto a square that is empty on the real board");
    if (defended.colour() != reading.colour) broken("a defence onto a piece of the other colour");
    RelationFact f = fact_base(defender, r.from_square);
    f.victim = defended;
    f.victim_square = r.to_square;
    f.victim_timeline = r.to_timeline;
    f.victim_half_turn = static_cast<std::int32_t>(v.half_turn);
    f.victim_on_copy = v.on_copy;
    f.victim_on_head = v.on_head;
    f.dl = r.to_timeline - r.from_timeline;
    f.dt = whole_turns(r.from_half_turn, r.to_half_turn);
    out.push_back(f);
  }
}

}  // namespace detail

const char* scope_name(RelationScope scope) noexcept {
  switch (scope) {
    case RelationScope::AttacksAndDefences: return "attacks and defences";
    case RelationScope::AttacksAlone: return "attacks alone";
    case RelationScope::None: return "none";
  }
  return "unknown";
}

void relation_facts(const Multiverse& real, const t5d::RuleOptions& rules, Colour mover,
                    std::span<const int> inactive_timelines, std::vector<RelationFact>& out,
                    RelationScratch& scratch, RelationScope scope) {
  if (scope != RelationScope::AttacksAndDefences && scope != RelationScope::AttacksAlone &&
      scope != RelationScope::None) {
    throw std::invalid_argument("relation facts: a relation scope that is none of the three");
  }
  out.clear();
  ++scratch.counts.readings;
  if (scope == RelationScope::None || real.empty()) return;
  // Defences only: x-rays and pins are not relations (spec 7.3). With attacks alone,
  // movegen is asked for no geometric relation at all; its moves are the same.
  const bool defences = scope == RelationScope::AttacksAndDefences;
  constexpr t5d::RelationKinds kDefences{/*defence=*/true, /*xray=*/false, /*pin=*/false};
  for (const Colour c : {Colour::White, Colour::Black}) {
    std::optional<Multiverse> passed;  // c's passed multiverse, built when first read
    for (const TimelineRef& t : real.timelines()) {
      const Board& head = *t->head();
      if (head.pieces(c) == 0) continue;
      detail::HeadReading reading;
      reading.colour = c;
      reading.timeline = t->position();
      reading.half_turn = t->last_half_turn();
      const bool to_move_here = t5d::to_move_at(reading.half_turn) == c;
      reading.on_copy = !to_move_here;
      reading.passed = !(to_move_here && c == mover);
      const Multiverse* read_on = &real;
      if (reading.passed) {
        if (!passed) {
          passed.emplace(passed_multiverse(real, c));
          ++scratch.counts.passed_multiverses;
        }
        read_on = &*passed;
      }
      scratch.moves.clear();
      scratch.geo.clear();  // append_moves_of appends to both lists
      ++scratch.counts.calls;
      if (defences) {
        ++scratch.counts.defence_requests;
        t5d::append_moves_of(*read_on, rules, c, reading.timeline, scratch.moves, scratch.geo,
                             kDefences, inactive_timelines);
      } else {
        t5d::append_moves_of(*read_on, rules, c, reading.timeline, scratch.moves, inactive_timelines);
      }
      // What came back, whichever call was made: the list is cleared before each.
      scratch.counts.defence_records += scratch.geo.size();
      detail::append_head_facts(real, reading, scratch.moves, scratch.geo, out);
    }
  }
}

void relation_facts(const t5d::GameState& turn_start, std::vector<RelationFact>& out,
                    RelationScratch& scratch, RelationScope scope) {
  relation_facts(turn_start.multiverse(), turn_start.rules(), turn_start.to_move(),
                 turn_start.inactive_timelines(), out, scratch, scope);
}

}  // namespace fractal

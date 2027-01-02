// Fractal - include/fractal/relations.hpp
//
// The relation-fact source (docs/SPEC.md 3.3 item 4 and 7.3; docs/gates/G0.md, item 4):
// every attack relation of a turn start, as facts, read from the rules engine's move
// generator. It is the from-scratch reference that the net's relation inputs (NI3) and
// any faster scan written later are held equal to.
//
// New code written for Fractal. It calls the rules engine copied from Temporal-5D
// (engine/, namespace t5d) through its public headers, unchanged, and implements no rule
// of its own: every capture and every defence below is the engine's movegen output (P2).
// No evaluation of any kind, and no feature index: the featuriser maps facts to rows.
//
// THE READING (spec 7.3, G0's "semantics B"), in this file's words.
//
// A relation is one capture geometry of a piece on a head board (the latest board of its
// timeline). It is an attack when the piece reached is an enemy: a pseudo-legal capture,
// pins and the attacker's own royal safety not asked. It is a defence when the piece
// reached is the attacker's own: the capture it would be if that piece were an enemy,
// which movegen reports as a GeometricRelation of kind Defence. X-rays and pins are not
// relations, and a promoting capture, which movegen lists once per promotion piece, is
// one relation.
//
// Both colours are read from every head board, whoever moves there next. Colour c's
// PASSED multiverse is the real one plus, on every timeline whose head has c NOT to
// move, an unchanged copy of that head, with no en-passant square, appended after it:
// as if c's opponent passed there. On it c is to move on every head. Then, for each head
// holding a piece of c:
//
//  - if c is to move on that head and c is the player to move, c's pieces there are read
//    on the REAL multiverse, from the head: they are c's captures this turn;
//  - otherwise they are read on c's passed multiverse: from the head where c is to move
//    there, from the copy where c is not.
//
// A victim that movegen reaches on a passed copy stands on that timeline's real head,
// and is reported there. The displacement (dl timelines, dt whole turns) is movegen's:
// from the board the attacker is read on, copy or head, to the board the victim is
// reached on, copy or not.
//
// Which relations are inputs (spec 7.3, "Which relations"): every attack, wherever its
// victim stands; a defence only when its victim stands on a head board, a copy counting
// as its head. A defence onto a history board protects nothing (no enemy can land there)
// and is reported, but it is not an input.
//
// Anything movegen's contract rules out (a capture with no captured piece, an attacker
// square that does not hold the colour's piece on the head, a defence onto a square that
// is empty on the real board, a move or relation from another board than the one read,
// an odd half-turn difference, ...) throws std::logic_error naming it. Nothing is
// skipped silently.
//
// THE SCOPE (RelationScope; spec 8.5 and NM6, which measure the channel with attacks alone
// and with defences, and arm NX4, which drops defences). A reading is made under one:
//  - ATTACKS AND DEFENCES, the default everywhere: the reading above, whole.
//  - ATTACKS ALONE: the same heads read on the same multiverses, but movegen is asked for
//    no geometric relation, so it returns no defence record. The facts are exactly the
//    attacks of the full reading, in the same order: movegen's moves do not depend on what
//    relations it is asked for (tests/test_relations.cpp holds both).
//  - NONE: no reading. Movegen is not called, no passed multiverse is built, and there are
//    no facts.
// The scratch counts what each reading asks of movegen (MovegenCounts), so that the work
// a scope saves, which its facts alone do not show, can be read.

#ifndef FRACTAL_RELATIONS_HPP
#define FRACTAL_RELATIONS_HPP

#include <cstdint>
#include <span>
#include <vector>

#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"

namespace fractal {

/// One relation: a piece on a head board reaching a piece by a capture geometry.
struct RelationFact {
  // -- the attacker: a piece on a head board -----------------------------------------
  t5d::Piece attacker;
  std::int8_t attacker_square = t5d::kNoSquare;
  std::int32_t attacker_timeline = 0;
  /// The half-turn of the attacker's head board, as the REAL multiverse has it.
  std::int32_t attacker_half_turn = 0;
  /// Read from the passed copy of that head (at attacker_half_turn + 1).
  bool attacker_on_copy = false;

  // -- the victim -------------------------------------------------------------------
  t5d::Piece victim;
  /// For an en-passant capture, the captured pawn's square (not the square moved to).
  std::int8_t victim_square = t5d::kNoSquare;
  std::int32_t victim_timeline = 0;
  /// The half-turn of the REAL board the victim stands on (a copy's is its head's).
  std::int32_t victim_half_turn = 0;
  /// Movegen reached the victim on a passed copy.
  bool victim_on_copy = false;
  /// That real board is its timeline's head.
  bool victim_on_head = false;

  bool en_passant = false;
  /// From the board the attacker is read on to the board the victim is reached on, as
  /// movegen gave them: timelines, and whole turns (negative is back in time).
  std::int32_t dl = 0;
  std::int32_t dt = 0;
  /// Read on the attacker colour's passed multiverse (not the real one).
  bool passed = false;

  /// The victim is the attacker's own colour.
  constexpr bool defence() const noexcept { return victim.colour() == attacker.colour(); }

  friend constexpr bool operator==(const RelationFact&, const RelationFact&) noexcept = default;
};

/// Some squares of a timeline's latest board, which stands at `half_turn`.
struct HeadSquares {
  std::int32_t timeline = 0;
  std::int32_t half_turn = 0;
  std::uint64_t squares = 0;

  friend constexpr bool operator==(const HeadSquares&, const HeadSquares&) noexcept = default;
};

/// Spec 7.3, "Which relations": every attack; a defence only onto a head board (a
/// passed copy counts as its head).
constexpr bool is_input(const RelationFact& fact) noexcept {
  return !fact.defence() || fact.victim_on_head;
}

/// Which relations a reading asks movegen for (header comment, "The scope").
enum class RelationScope : std::uint8_t {
  AttacksAndDefences = 0,  // the whole reading: the default
  AttacksAlone = 1,        // no defence record asked for: the full reading's attacks
  None = 2,                // movegen not called: no facts
};

/// "attacks and defences", "attacks alone", "none"; "unknown" for any other value.
const char* scope_name(RelationScope scope) noexcept;

/// What readings have asked of movegen. relation_facts adds to its scratch's counts at
/// every call and never resets them.
struct MovegenCounts {
  /// Calls of relation_facts.
  std::uint64_t readings = 0;
  /// Head readings: calls of append_moves_of, one per colour and head holding its pieces.
  std::uint64_t calls = 0;
  /// Of those calls, the ones that asked for defence records.
  std::uint64_t defence_requests = 0;
  /// Defence records movegen returned.
  std::uint64_t defence_records = 0;
  /// Passed multiverses built: at most one per colour and reading.
  std::uint64_t passed_multiverses = 0;

  void add(const MovegenCounts& other) noexcept {
    readings += other.readings;
    calls += other.calls;
    defence_requests += other.defence_requests;
    defence_records += other.defence_records;
    passed_multiverses += other.passed_multiverses;
  }
  friend constexpr bool operator==(const MovegenCounts&, const MovegenCounts&) noexcept = default;
};

/// Working memory reused across calls, and what the calls asked of movegen.
struct RelationScratch {
  t5d::MoveList moves;
  t5d::RelationList geo;
  MovegenCounts counts;
};

/// Every relation of the turn start of `mover` in `real` under `rules`, inputs and
/// history defences alike, as `scope` asks (header comment). Clears `out`, then appends in
/// this fixed order: White's, then Black's; within a colour by ascending timeline of the
/// attacker's head; within a head, the attacks in movegen's order, then the defences in
/// movegen's order. `inactive_timelines` (ascending) is what Q20's alternative reads (a
/// GameState's inactive_timelines()). Adds to scratch.counts. Throws std::logic_error
/// where movegen breaks its contract, and std::invalid_argument for a scope that is none
/// of the three.
void relation_facts(const t5d::Multiverse& real, const t5d::RuleOptions& rules, t5d::Colour mover,
                    std::span<const int> inactive_timelines, std::vector<RelationFact>& out,
                    RelationScratch& scratch, RelationScope scope = RelationScope::AttacksAndDefences);

/// The same for a turn start held as a GameState: its multiverse, rules, player to move
/// and inactive timelines.
void relation_facts(const t5d::GameState& turn_start, std::vector<RelationFact>& out,
                    RelationScratch& scratch, RelationScope scope = RelationScope::AttacksAndDefences);

namespace detail {

/// One colour's pieces on one head board, and where they are read.
struct HeadReading {
  t5d::Colour colour = t5d::Colour::White;
  int timeline = 0;
  /// The head's half-turn in the real multiverse.
  int half_turn = 0;
  /// Read from the passed copy of the head, at half_turn + 1.
  bool on_copy = false;
  /// Read on the colour's passed multiverse.
  bool passed = false;
};

/// The facts of one head reading, from movegen's output for it: the captures among
/// `moves` (a promoting capture once), then the Defence relations of `relations`,
/// appended to `out` in that order. `real` is the real multiverse. Checks every move and
/// relation against movegen's contract and throws std::logic_error, naming what failed,
/// where one breaks it. relation_facts calls it once per head; it is public so that the
/// tests can hand it what movegen never produces.
void append_head_facts(const t5d::Multiverse& real, const HeadReading& reading,
                       std::span<const t5d::Move> moves,
                       std::span<const t5d::GeometricRelation> relations,
                       std::vector<RelationFact>& out);

}  // namespace detail

}  // namespace fractal

#endif  // FRACTAL_RELATIONS_HPP

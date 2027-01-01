// Fractal - include/fractal/tt.hpp
//
// The transposition table and what it keeps of a turn (docs/SPEC.md 6, rows NA1 and NA2 and
// the paragraph under the table; 6.1 steps 1 and 10; 6.3; 5.3's hint band; ruling 3 of
// docs/gates/G1c-base-search.md; step 8 of spec 14.2, its second piece): the packed sub-move,
// the table's entries, how a store replaces what a slot holds, the tag that says which
// searches may share a table, and the re-basing of mate scores by ply.
//
// New code written for Fractal, from the spec's text. It reads the rules engine copied from
// Temporal-5D only through its public headers and implements no rule: a packed sub-move is
// found again among the moves the engine's move generator produces for one piece
// (t5d::append_piece_moves), and nothing the table holds is trusted as a move until then. It
// calls neither per-move exact legality nor the unbudgeted verdict functions (CLAUDE.md;
// spec 6.3, NF13); tools/check_search_calls.py holds these files to that. No floating point.
//
// THE DEFINITIONS, in this file's words, with the spec's sections.
//
// A PACKED SUB-MOVE (6, NA2: "up to three sub-moves"). What the table keeps of a sub-move: one
// 64-bit word holding its source timeline and square, its destination timeline, half-turn and
// square, the promotion kind when it promotes, the branching flag, and a bit that says the
// word holds a move (so that no packed move is the zero word). It does not keep the source's
// half-turn (the source is its timeline's playable board), the piece, the captured piece, the
// rook's or the captured pawn's square, or the other flags: they are read from the position
// again. A move whose fields do not fit the word does not pack, and is not stored.
//  - UNPACKING a word against a state generates the moves of the piece on its source square
//    of its source timeline's playable board and takes the one whose packing is the word; a
//    word that matches none, or (which the property below rules out) more than one, unpacks
//    to nothing. So an unpacked move is one the move generator produces for that state,
//    field for field: pseudo-legal by construction, whatever the word held.
//  - THE PROPERTY the scheme rests on, and which the tests hold: among the moves the move
//    generator produces for one state, no two that pack have the same word. A jump and its
//    branching twin (rulebook J6) never occur together among one state's moves - whether the
//    destination board has been played decides which of the two a state has - but the flag is
//    packed all the same, because the scorer is shown both.
//
// AN ENTRY (6, NA2). Five 64-bit words, each a std::atomic read and written with relaxed
// ordering and no lock: a CHECK WORD, a META WORD and three packed sub-moves. The meta word
// holds the value (16 bits, signed), the static evaluation (16 bits, signed) and a bit that
// says it is held, the depth (0..255), the bound, the proven bit, the WHOLE bit (the moves are
// the whole turn, in an order in which it can be played), the number of moves held (0..3),
// the generation of the store, and an OCCUPIED bit that every store sets, so that a cleared
// slot - five zero words - is a miss for every key, key 0 included.
//  - THE CHECK WORD is the key XORed with a 64-bit MIX of the other four words: each word is
//    passed through a bijective multiply-and-shift with its own odd constants and its position
//    in the entry, and the four are chained, each into a bijective mix of what came before. A
//    probe reads the five words and accepts them only when the check reproduces the key it
//    asks for, and the words read are of a form a store writes. With a plain XOR of the words,
//    words from two different stores of one key could pass together whenever their differences
//    cancel, and the fields are structured enough for that; with the mix they pass together
//    only by 64-bit chance.
//  - THE GUARANTEE, in these words: the meta word is one atomic word, so the value, bound,
//    proven bit and depth a probe returns were written together by one store; the moves a
//    probe returns are trusted only after they are unpacked against the position, applied, and
//    the turn submitted under the engine's check ruling (the submission test).
//  - The table trusts the 64-bit key for a cut-off: a false hit needs two positions with one
//    key in one slot (ruling 2 of the driver's report).
//
// THE TABLE. One entry a slot; a key's slot is key modulo the number of entries, which may be
// any count from 1. A store replaces whatever its slot holds, with two exceptions:
//  - an entry of the same key, of the current generation and deeper than the new one is kept
//    whole, moves included, when the new one's bound is not EXACT;
//  - when the new entry's bound is UPPER and the slot holds the same key with a turn, the new
//    entry is written with the stored turn in place of its own (a fail-low node's best turn is
//    the least informed, and must not displace one from a better search).
// No rule of replacement is needed for correctness: every entry is a claim some node
// established. A new search advances the generation (eight bits; a wrap changes only which
// entries replacement keeps). The table stores what it is given and checks only its form: it
// refuses (std::logic_error: these are the search's own invariants) a mate score with the
// proven bit clear, a value outside +-kMate, a proven result with bound NONE, a static
// evaluation outside the evaluation's clamp, a depth outside 0..255, and moves that are not
// packed sub-moves or a whole turn of none. It knows nothing of plies: the search re-bases.
//
// MATE SCORES IN THE TABLE (ruling 3). A mate score is stored relative to the node: at a store
// from a node at ply p, a mating score v >= kMateLeast is stored as v + p and a mated score v
// <= -kMateLeast as v - p (its distance from the node, not from the root); other values are
// stored as they are. At a probe at ply p, a stored s >= kMateLeast reads s - p and s <=
// -kMateLeast reads s + p; if that is no longer a mate score (the mated node would lie past
// kMaxPly) the entry gives no bound, and value_from_table says so with nullopt.
//
// WHO MAY SHARE A TABLE (6, NA2). A proven claim that is not a mate depends on the net and on
// the options that shape the full-width tree, its evaluation and its horizon: the net, the
// candidate limit, the generator's and the detector's budgets, the turn finder's use and its two
// limits, the relation scope, quiescence's turns, capture cap, evasion cap, exchange test and own
// generator budget, and every switch and number of
// the heuristics (TableTag lists them, the heuristics' in TableTag::HeuristicsTag; the node
// limit, the windows and the cache shape no value and are not in it; nor are the switch and the
// numbers of the root's mate check, which stores nothing and which one thread alone runs of those
// that share a table, so that a tag that held them would refuse the others). A table carries a TAG: the
// first search given the table binds it, and a table bound to another tag refuses the bind
// (std::invalid_argument). clear() drops the entries and the tag, and is REQUIRED before a
// table serves another net or other value-shaping options. A search that makes its own table
// needs no tag.
//
// THREADS. probe() and store() may be called from any number of threads at once (relaxed
// atomics; a torn entry fails its check word). The constructor, clear(), new_search(), bind()
// and the test seams are not to run concurrently with anything else on the same table.

#ifndef FRACTAL_TT_HPP
#define FRACTAL_TT_HPP

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include "fractal/net.hpp"
#include "t5d/move.hpp"
#include "t5d/state.hpp"

namespace fractal {

// The search's value and bound (include/fractal/search.hpp), declared here again so that
// search.hpp may include this header: the alias names the same type, and the enumeration's
// declaration is opaque (its enumerators are search.hpp's).
using Value = int;
enum class Bound : std::uint8_t;

// ==== A. The packed sub-move ===========================================================

/// One sub-move as the table keeps it (header comment, "A packed sub-move").
struct PackedMove {
  std::uint64_t word = 0;

  /// Whether the word holds a move (every packed move does; the zero word does not).
  constexpr bool holds() const noexcept { return (word & 1u) != 0; }

  friend constexpr bool operator==(const PackedMove&, const PackedMove&) noexcept = default;
};

/// The ranges a move must lie in to pack: timelines in a signed 15-bit field, the destination
/// half-turn in a signed 16-bit field, squares 0..63.
inline constexpr int kPackedTimelineMin = -(1 << 14);
inline constexpr int kPackedTimelineMax = (1 << 14) - 1;
inline constexpr int kPackedHalfTurnMin = -(1 << 15);
inline constexpr int kPackedHalfTurnMax = (1 << 15) - 1;

/// The word of `m`, or nullopt when a field does not fit.
std::optional<PackedMove> pack(const t5d::Move& m) noexcept;

/// Whether packing `m` gives `p`.
bool matches(PackedMove p, const t5d::Move& m) noexcept;

/// The move of `g` that `p` names: `scratch` is cleared, the moves of the piece on p's source
/// square of p's source timeline's playable board are generated into it, and the one that
/// matches is returned; nullopt when none does, when more than one does, or when `p` holds no
/// move. Never throws for any word (the tests hold it to that over random words).
std::optional<t5d::Move> unpack(PackedMove p, const t5d::GameState& g, t5d::MoveList& scratch);

// ==== B. Mate scores in the table (ruling 3) ==========================================

/// The value a node at `ply` stores for its result value `v` (header comment, "Mate scores in
/// the table"). Throws std::logic_error for a ply outside 0..kMaxPly, a value outside
/// +-kMate, or a mate score whose distance is less than `ply` (no node below the root at
/// `ply` can report one).
Value value_to_table(Value v, int ply);

/// What a stored value `s` says at a node at `ply`: the value, re-based; nullopt when `s` is a
/// mate score that, re-based, is no longer one (the mated node would lie past kMaxPly), so
/// that the entry gives no bound. Throws std::logic_error for a ply outside 0..kMaxPly or a
/// value outside +-kMate.
std::optional<Value> value_from_table(Value s, int ply);

// ==== C. The table ===================================================================

/// The most sub-moves an entry holds (search.hpp's kMaxHintMoves; tt.cpp checks they agree).
inline constexpr int kTableMoves = 3;

/// An entry as a probe decodes it and as a store is given it.
struct TableEntry {
  /// As stored: a mate score relative to the node (value_to_table, value_from_table).
  Value value = 0;
  Bound bound{};  // Bound::None
  bool proven = false;
  int depth = 0;  // 0..255
  /// The node's static evaluation, when held.
  std::optional<Value> static_eval;
  /// The moves are the whole turn, in an order in which it can be played.
  bool whole = false;
  int moves_held = 0;  // 0..kTableMoves; the first moves_held of `moves` hold a move
  std::array<PackedMove, kTableMoves> moves{};
  /// The generation of the store that wrote it (set by store(); ignored in what it is given).
  std::uint8_t generation = 0;

  /// The moves held.
  std::span<const PackedMove> turn() const noexcept {
    return {moves.data(), static_cast<std::size_t>(moves_held < 0 ? 0 : moves_held)};
  }

  friend bool operator==(const TableEntry&, const TableEntry&) noexcept = default;
};

/// What a store did (header comment, "The table").
enum class StoreResult : std::uint8_t {
  Written = 0,  // the new entry was written as given
  TurnKept,     // the new entry was written, the slot's turn in place of its own (UPPER)
  Kept,         // the slot's deeper entry of the same key and generation was kept
};

/// The identity of the searches that may share a table (header comment, "Who may share a
/// table"): the net's, and the options that change a value - the candidate limit, the four
/// budgets of the generator and the detector, how often the root asks its detector again (it
/// changes what a root stores), whether and when the turn finder is asked and its two limits (they
/// decide what a node whose generator yielded nothing stores), the evaluator's relation scope, and
/// the five options of quiescence (the turns, the capture cap and the exchange test define the
/// horizon's value; the evasion cap decides where a q-node skips, as the candidate limit does, and
/// so does its generators' own budget), and every switch
/// and number of the heuristics (HeuristicsTag: they decide where a node skips, reduces, cuts
/// without searching or orders its turns, and so which claims it stores), the order's four switches
/// (search.hpp, BRANCHES LAST and NEUTRAL BOARDS) among them. The search fills it from its own net and options.
struct TableTag {
  /// The heuristics' switches and numbers (search.hpp, SearchOptions, "The heuristics"), each by
  /// its own name: no digest.
  struct HeuristicsTag {
    bool history = false;
    bool killers = false;
    bool reverse_futility = false;
    bool null_move = false;
    bool iir = false;
    bool late_move_caps = false;
    bool lmr = false;
    bool rank_pruning = false;
    bool branches_last_root = false;
    bool branches_last_below = false;
    bool neutral_landing = false;
    bool neutral_optional = false;
    std::int32_t history_max = 0;
    std::int32_t killer_moves = 0;
    std::int32_t rfp_depth = 0;
    std::int32_t rfp_margin = 0;
    std::int32_t null_min_depth = 0;
    std::int32_t null_base = 0;
    std::int32_t null_divisor = 0;
    std::int32_t null_min_pieces = 0;
    std::int32_t iir_min_depth = 0;
    std::array<std::int32_t, 4> late_move_cap{};
    std::int32_t late_move_cap_pv_factor = 0;
    std::int32_t rank_after = 0;
    std::int32_t rank_base = 0;
    std::int32_t rank_min_moves = 0;
    std::int32_t lmr_min_depth = 0;
    std::int32_t lmr_after = 0;
    std::int32_t lmr_deep_depth = 0;
    std::int32_t lmr_deep_after = 0;
    std::int32_t lmr_r = 0;
    std::int32_t lmr_deep_r = 0;
    std::int32_t lmr_pv_less = 0;

    friend bool operator==(const HeuristicsTag&, const HeuristicsTag&) noexcept = default;
  };

  std::uint64_t net = 0;  // net_identity
  bool candidate_limit = true;
  std::uint64_t generator_nodes = 0;
  std::uint64_t generator_stored = 0;
  std::uint64_t detector_nodes = 0;
  std::uint64_t detector_stored = 0;
  std::uint8_t root_detector_retries = 0;
  std::uint8_t turn_finder = 0;  // TurnFinderUse, as its integer
  std::uint64_t turn_finder_conflicts = 0;
  std::uint64_t turn_finder_nodes = 0;
  std::uint64_t quiescence_generator_nodes = 0;
  std::uint8_t relation_scope = 0;  // RelationScope, as its integer
  std::int32_t quiescence_turns = 0;
  std::int32_t quiescence_captures = 0;
  std::int32_t quiescence_evasions = 0;
  bool exchange_test = true;
  HeuristicsTag heuristics;

  friend bool operator==(const TableTag&, const TableTag&) noexcept = default;
};

/// A 64-bit hash of every weight, bias, shift and scale of `net`, in a fixed order: equal nets
/// give equal identities on every platform. (A hash: two different nets share one only by
/// chance.)
std::uint64_t net_identity(const Net& net);

class TranspositionTable {
 public:
  /// A table of `entries` slots, every one empty. Throws std::invalid_argument for 0 or for a
  /// count whose bytes overflow a std::size_t.
  explicit TranspositionTable(std::size_t entries);
  ~TranspositionTable();
  TranspositionTable(const TranspositionTable&) = delete;
  TranspositionTable& operator=(const TranspositionTable&) = delete;

  /// Every slot empty, the generation 0, the tag dropped. Required before the table serves
  /// another net or other value-shaping options.
  void clear() noexcept;
  /// Advances the generation (a new search); 255 wraps to 0.
  void new_search() noexcept;
  std::uint8_t generation() const noexcept { return generation_; }

  /// The entry of `key`, decoded; nullopt for a miss: an empty slot, an entry of another key,
  /// or words that fail the check or are of no form a store writes.
  std::optional<TableEntry> probe(std::uint64_t key) const noexcept;

  /// Writes `entry` under `key` by the replacement rules (header comment), its generation the
  /// table's. Throws std::logic_error for an entry of a form the table refuses.
  StoreResult store(std::uint64_t key, const TableEntry& entry);

  std::size_t entries() const noexcept { return entries_; }
  /// The bytes the entries take: entries() x the size of one entry.
  std::size_t bytes() const noexcept;
  /// The bytes of one entry (five 64-bit words).
  static std::size_t entry_bytes() noexcept;

  /// Binds the table to `tag`, or checks that it is bound to it already. Throws
  /// std::invalid_argument for a table bound to another tag.
  void bind(const TableTag& tag);
  const std::optional<TableTag>& tag() const noexcept { return tag_; }

  /// The slot of `key`.
  std::size_t slot_of(std::uint64_t key) const noexcept { return static_cast<std::size_t>(key % entries_); }

  // ---- for the tests: what no search calls ----------------------------------------

  /// The slots that hold an occupied entry.
  std::size_t occupied() const noexcept;
  /// A 64-bit hash of every word of every slot, in slot order (equal contents, equal hash).
  std::uint64_t contents_hash() const noexcept;
  /// The five words of a slot: check, meta, the three moves.
  using Words = std::array<std::uint64_t, 5>;
  Words words(std::size_t slot) const;
  /// Writes the five words of a slot as given (to build torn and forged entries).
  void set_words(std::size_t slot, const Words& w);
  /// The check word a store writes for `key` and the four other words.
  static std::uint64_t check_word(std::uint64_t key, std::uint64_t meta, std::uint64_t m0, std::uint64_t m1,
                                  std::uint64_t m2) noexcept;
  /// The meta word a store writes for `entry` at `generation` (the entry's form unchecked).
  static std::uint64_t meta_word(const TableEntry& entry, std::uint8_t generation) noexcept;

 private:
  struct Slot {
    std::array<std::atomic<std::uint64_t>, 5> w;
  };

  std::size_t entries_ = 0;
  std::unique_ptr<Slot[]> slots_;
  std::uint8_t generation_ = 0;
  std::optional<TableTag> tag_;
};

}  // namespace fractal

#endif  // FRACTAL_TT_HPP

// Fractal - include/fractal/evaluator.hpp
//
// The evaluator (docs/SPEC.md 8.2 and 8.3; NN9, NN10, NM2): the evaluation of
// fractal/eval.hpp, computed with per-board records kept in a bounded content cache and
// built from the lineage parent. Step 5 of spec 14.2, its third part. It computes exactly
// what fractal::evaluate(net, state) computes - the same score, output, material term,
// stack, head input, hidden layers, royal flags and counters - and is held equal to it at
// every node by tests/test_evaluator.cpp.
//
// New code written for Fractal, from the spec's text and ordinary integer arithmetic. It
// calls the rules engine copied from Temporal-5D only through its public headers and
// relations.hpp, features.hpp and eval.hpp, and implements no rule. It is no hand-crafted
// evaluation: every number comes from the net's weights. Its arithmetic on vectors runs in
// the kernels of fractal/kernels.hpp, through one path's table (below); the rest is scalar.
// No floating point; no signed overflow; every narrowing explicit.
//
// THE DEFINITIONS, in this file's words, with the spec's sections.
//
// A board's CONTENT: its size, the 64 square codes (a piece with its unmoved flag, or
// empty) and its en-passant square. Its CONTENT HASH is the engine's (t5d::Board::
// content_hash, spec 4 "Hash"): it covers the squares and the en-passant square, not the
// size and not where the board stands.
//
// Its PER-BOARD RECORD (8.2; PerBoardRecord), in each view (White's, then Black's):
//  - the piece part: the piece ACCUMULATOR (256, 16-bit, the piece bias included), the
//    MATERIAL (5, one per stack) and the EMBEDDING (32), exactly eval.hpp's BoardRecord of
//    the board's piece rows; and the clips met computing that embedding (eval.hpp's
//    counters for the piece activation and the embedding, below and above);
//  - the ON-BOARD RELATION PART, filled only when the board is first read as a head: its
//    relation rows on the board itself (same-board displacement class), cut as
//    eval.hpp's bound cuts them - ascending, at most 250 - summed with 16-bit wrapping
//    arithmetic WITHOUT the relation bias; the number of rows that sum holds; and how many
//    on-board rows the cut left out.
// The record holds no royal flag: whether a royal is attacked comes from the facts read
// at every evaluation (eval.hpp, "Whether a royal is attacked"), where spec 8.2 puts it in
// the record (a ruling).
//
// The on-board part depends on the board's content alone (7.3, "What each part depends
// on"), with two qualifications this file keys on. (1) An en-passant square is read by
// the colour to move on the board and not by the other, which reads a passed copy without
// it (relations.hpp): a part computed on a board WITH an en-passant square remembers the
// colour to move on it then, and serves only that colour; on a board without one it
// serves both. (2) The rules are an input of movegen: the part remembers the rule options
// it was read under (t5d::RuleOptions::encode) and serves only those (en_passant_brawns
// alone changes a content's on-board facts among the boolean options; the tests show the
// claim holds within each option). A part that does not serve the reading asked for is
// computed again from that reading's facts. The part is not scanned from the board alone:
// it is taken from the position's facts, which are read whole at every call anyway (spec
// 8.2 says the same-board sum is "rescanned from the board itself"; a ruling).
//
// The LINEAGE PARENT of the board at (timeline, half-turn) (8.2): the board at the
// half-turn before on the same timeline; for a timeline's first board, the board it
// branched from (t5d::Timeline::origin); none for a first board with no origin.
//
// A record BUILT FROM A RECORD of another board of the same size (record_from_parent):
// the two boards' 64 square codes are compared, and on each square that differs the
// rows of the piece that stood there come off and the rows of the piece that stands there
// now go on - its kind row, then its unmoved row if flagged - in both views, the
// accumulator with 16-bit wrapping arithmetic (8.4, "Accumulators wrap": any order of
// adds and removes equals the sum from scratch) and the material in 32 bits (every
// partial sum holds at most 3 x 128 rows of 16 bits, inside 32 bits); then each view's
// embedding is computed again from its accumulator. The relation part is not carried
// over. Any board's record serves, so a parent is a matter of speed only; the parent is
// the board most likely to be cached and to differ least.
//
// THE CONTENT CACHE (8.3; Evaluator): per evaluator, so per thread and per net. It holds
// `capacity` entries in SETS of four (fewer only when the capacity is under four, one set
// of that many); a board's set is its hash modulo the number of sets. An entry is keyed
// by the hash and the board's size. A lookup scans the board's set; an entry whose key
// matches is CONFIRMED against the board's 64 square codes and en-passant square, and a
// confirmed entry is a HIT. An entry whose key matches but which fails confirmation is a
// FAILED CONFIRMATION, and the scan goes on; no confirmed entry is a MISS. On a miss the
// record is built - from the lineage parent's record when the parent's own lookup (the
// same scan, which builds nothing) hits, from scratch otherwise - into the set's empty
// entry if it has one, else into its LEAST RECENTLY USED entry (an EVICTION). Every hit
// and every build marks the entry used. The hash is a seam (BoardHash): the content hash
// as shipped; a test may replace it to put every board in one set or give different
// boards one hash, so that confirmation alone keeps the cache right. The net is not part
// of the key: an evaluator serves one net.
//
// AN EVALUATION (evaluate), at a turn start, in four phases:
//  1. FACTS: relations.hpp's facts of the position under the evaluator's scope, every
//     call (none, and movegen not called, with no relations); the royal flags from them;
//     the facts grouped by the attacker's head, on the board itself or leaving it.
//  2. RECORDS: for each timeline in ascending order, its past boards with a role
//     (ascending half-turn), then its head: each board's record from the cache (a hit, or
//     built on a miss as above); for a head whose record has no on-board part that serves
//     this reading, the part is computed from this position's on-board facts of that head
//     and stored with the record. What the evaluation needs from each record is copied
//     out at once, so a later build that evicts it does no harm.
//  3. LEAVING ROWS: for each head and view, the live rows of its facts that leave the
//     board, ascending, up to what the on-board part left of 250; the relation
//     accumulator is the relation bias plus the on-board sum plus these rows, 16-bit
//     wrapping. The overflow is the on-board part's plus the leaving rows cut.
//  4. POOLING AND HEAD: placement read again, vectors, pooling, the head, the material
//     term and the score, as eval.hpp defines them.
//
// THE KERNELS (8.4; fractal/kernels.hpp). An evaluator runs one PATH's kernels, chosen when
// it is made: by default default_path() (FRACTAL_SIMD if set, else the widest the machine
// runs); a path that is not supported is refused. They do: a record's parent update (the
// piece rows that come off and go on, piece_update) and its build from scratch (the piece
// bias plus its rows), each view's embedding (clip16_256, dense_256_32, clip32_32); the
// on-board relation sum and the leaving rows (relation_add) and the relation clip
// (clip16_128); pooling (pool, into the head input itself, each role's sums saturating in
// 16 bits and capped at 8,191 afterwards); the head (head1, which skips blocks of 32 zero
// inputs, clip32_32, dense_32_32, dense_32_1). Placement (5 rows of 16), the material, the
// past boards' sums (32 values) and the score stay scalar. Every path gives the same
// result, so an evaluator's result does not depend on its path.
//
// THE RELATION SCOPE (relations.hpp, RelationScope; spec 8.5, NM6, arm NX4) is fixed when
// the evaluator is made (EvaluatorOptions::scope; the full reading by default). Every
// evaluation reads its facts under it, so every on-board relation part the cache holds was
// computed from that scope's facts; the cache is the evaluator's own, so a part read under
// another scope can never be in it, and the part's key need not name the scope. An
// evaluator equals fractal::evaluate(net, s, its scope) in every field, the royal flags
// included (false, both, with no relations: eval.hpp, "The relation scope"). Its stats
// count what its readings asked of movegen (EvaluatorStats::movegen).
//
// THE FACTS OF THE LAST EVALUATION (Evaluator::last_facts; for quiescence, spec 6.2, which
// reads the mover's captures and the defences of the exchange test from them). Phase 1 reads
// the facts afresh at every evaluation, whether its records then come from the cache or not,
// into memory the evaluator reuses; the accessor shows them as they stand: exactly
// fractal::relation_facts of the last state evaluated under the evaluator's scope, until the
// next evaluation overwrites them. An evaluation that throws leaves them unspecified.
//
// WHAT IS KEPT FROM ONE EVALUATION TO THE NEXT (a prototype; switches of t5d/reuse.hpp, read as an evaluation begins; where
// the relation scan from bitboards serves the rules). Every result is what it is without them:
//  - `ask`: an evaluation does not list the facts unless its caller says so (FactList::Now, the default, which then takes
//    them from relation_facts itself). A search says Later, and asks facts_of() for them at the few nodes that read them. It
//    hands the position over again for that, so nothing is read of a position that may be gone.
//  - `own`: a cached record remembers, with its on-board relation part, which colours' royals are attacked on the board
//    itself, so that where the part serves, the head's own board is not walked.
//  - `lines`: what leaves the heads, kept a colour and a side at a time with what stood at the places it was read from
//    (src/keptlines.hpp), so that only what reads something else is walked. That is part of phase 3 then. Boards are told
//    apart by numbers that go with the content cache's entries, so every comparison is exact. It holds the timelines of the
//    last position with each side to move, and lasts until release().
//
// THE COUNTERS (EvalCounters) depend on a switch, COUNTING, fixed when the evaluator is
// made (a record keeps its clips only when it is built with counting on):
//  - Counting on: every counter equals the reference's. A record keeps the piece-activation
//    and embedding clips its views met when it was built, and they are added each time the
//    record is read; the relation, placement and head clips, the pooled caps and the
//    relation overflow are counted at each call. A clip is counted from the value the
//    kernels clip - the accumulator, or the 32-bit sum - before the clip kernel runs, and a
//    pooled cap from the role's saturated sum before the cap, which is above 8,191 exactly
//    when the true sum is; so counting works on every path.
//  - Counting off (the default): the clip counters and pooled_capped are zero; the relation
//    overflow is counted as with counting on. Every other field equals the reference's.

#ifndef FRACTAL_EVALUATOR_HPP
#define FRACTAL_EVALUATOR_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "fractal/eval.hpp"
#include "fractal/features.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "t5d/board.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/reuse.hpp"
#include "t5d/state.hpp"

namespace fractal {

// ==== A. The per-board record ======================================================

/// A head board's relation rows on the board itself, in one view (header comment).
struct OnBoardRelations {
  /// The kept rows' sum, 16-bit wrapping, the relation bias NOT included.
  std::array<std::int16_t, kRelationWidth> sum{};
  /// Rows the sum holds: at most 250.
  std::int32_t rows = 0;
  /// On-board rows the bound cut.
  std::int32_t overflow = 0;

  friend bool operator==(const OnBoardRelations&, const OnBoardRelations&) noexcept = default;
};

/// The clips met computing a view's embedding (eval.hpp's counters for PieceActivation
/// and Embedding).
struct RecordClips {
  std::uint16_t piece_below = 0;
  std::uint16_t piece_above = 0;
  std::uint16_t embedding_below = 0;
  std::uint16_t embedding_above = 0;

  friend bool operator==(const RecordClips&, const RecordClips&) noexcept = default;
};

/// The relation part serves both colours: its board has no en-passant square.
inline constexpr std::uint8_t kServesBothColours = 2;

/// A board's per-board record in both views (8.2; header comment).
struct PerBoardRecord {
  /// The piece part, White's view then Black's.
  std::array<BoardRecord, 2> views{};
  std::array<RecordClips, 2> clips{};
  /// The on-board relation part, once the board has been read as a head.
  bool has_relations = false;
  /// The rule options it was read under (t5d::RuleOptions::encode).
  std::uint64_t relation_rules = 0;
  /// The colour to move on the board it was read with (t5d::index_of), if the board
  /// has an en-passant square; kServesBothColours otherwise.
  std::uint8_t relation_colour = kServesBothColours;
  std::array<OnBoardRelations, 2> on_board{};

  friend bool operator==(const PerBoardRecord&, const PerBoardRecord&) noexcept = default;
};

/// The piece part of `board`'s record from scratch (eval.hpp's board_record in each view),
/// with no relation part. Throws std::logic_error for a net not validated.
void record_from_scratch(const Net& net, const t5d::Board& board, PerBoardRecord& out);

/// `record`, the record of `parent`, made the record of `board` (header comment): the
/// squares that differ come off and go on, the embeddings are computed again, the relation
/// part is dropped. Returns how many squares differed (0 to 64). Through `path`'s kernels,
/// with the clips counted. Throws std::logic_error for a net not validated and
/// std::invalid_argument for boards of different sizes or a path not supported.
int record_from_parent(const Net& net, const t5d::Board& parent, const t5d::Board& board, PerBoardRecord& record,
                       Path path = Path::Scalar);

/// The lineage parent of the board at (timeline, half_turn) of `mv` (header comment), or
/// nullptr. Throws std::invalid_argument for a place `mv` holds no board at.
const t5d::Board* lineage_parent(const t5d::Multiverse& mv, int timeline, int half_turn);

// ==== B. The evaluator ============================================================

/// What an evaluator has done since it was made or its stats were reset.
struct EvaluatorStats {
  std::uint64_t evaluations = 0;
  /// Records asked for: one per board read (a head or a past board with a role) per
  /// evaluation, and one per call of record(). Each is a hit or a miss.
  std::uint64_t lookups = 0;
  std::uint64_t hits = 0;
  std::uint64_t misses = 0;
  /// Entries whose key matched a board they did not hold, in lookups and parent probes.
  std::uint64_t failed_confirmations = 0;
  /// Misses built from the lineage parent's record, and from scratch: for want of a
  /// parent, or because the parent had no record in the cache.
  std::uint64_t built_from_parent = 0;
  std::uint64_t built_from_scratch = 0;
  std::uint64_t scratch_no_parent = 0;
  std::uint64_t scratch_parent_not_cached = 0;
  /// Records built from a parent, by the number of squares that differed (0 to 64).
  std::array<std::uint64_t, 65> squares_changed{};
  /// On-board relation parts computed (a head's record had none, or one that did not
  /// serve the reading) and reused. Of those computed: for a record that held one that
  /// did not serve; for a record the cache held without one (read before only as a past
  /// board, or through record()).
  std::uint64_t relations_computed = 0;
  std::uint64_t relations_reused = 0;
  std::uint64_t relations_not_serving = 0;
  std::uint64_t relations_on_a_hit = 0;
  /// Entries replaced while they held a record.
  std::uint64_t evictions = 0;
  /// Under the switch `lines`: parts (a head's leaving rows for one colour towards one side) found and scanned; heads
  /// scanned once more because their rows had to be cut to the bound.
  std::uint64_t lines_kept = 0;
  std::uint64_t lines_scanned = 0;
  std::uint64_t lines_cut = 0;
  std::uint64_t readings_kept = 0;
  /// What the evaluations' readings of the facts asked of movegen (relations.hpp).
  MovegenCounts movegen;
};

/// Where an evaluation's time went, in nanoseconds, summed over the evaluations made with
/// timing on (Evaluator::set_timing): the four phases of the header comment.
struct EvaluatorTimes {
  std::uint64_t facts = 0;
  std::uint64_t records = 0;
  std::uint64_t leaving = 0;
  std::uint64_t head = 0;
  std::uint64_t sum() const noexcept { return facts + records + leaving + head; }

  /// The evaluations and their whole time by how many timelines the position has: from each of these up to the next.
  static constexpr std::array<int, 9> kTimelines = {1, 2, 4, 6, 8, 12, 20, 40, 80};
  static std::size_t width_of(int timelines) noexcept {
    return static_cast<std::size_t>(std::upper_bound(kTimelines.begin(), kTimelines.end(), timelines) - kTimelines.begin()) - 1;
  }
  std::array<std::uint64_t, 9> evaluations{};
  std::array<std::uint64_t, 9> evaluating{};
};

/// How an evaluator computes (header comment, "The kernels" and "The counters").
struct EvaluatorOptions {
  /// The kernels' path; none: default_path() (FRACTAL_SIMD if set, else best_path()).
  std::optional<Path> path;
  /// Count clips and pooled caps, so that every counter equals the reference's.
  bool counting = false;
  /// The relations every evaluation reads (header comment, "The relation scope").
  RelationScope scope = RelationScope::AttacksAndDefences;
};

/// Whether an evaluation lists the position's facts (header comment, "What is kept from one evaluation to the next"; with
/// the switch `ask` off every evaluation does).
enum class FactList : std::uint8_t {
  Now = 0,  // last_facts() holds them when evaluate() returns
  Later,    // last_facts() is empty: the caller asks facts_of() if it needs them
};

/// What a search reads of an evaluation.
struct EvaluationReading {
  int score = 0;
  std::array<bool, 2> royal_attacked{};

  friend bool operator==(const EvaluationReading&, const EvaluationReading&) noexcept = default;
};

/// The evaluator: one per thread, not thread-safe (it keeps its cache and working memory
/// in itself). It keeps a REFERENCE to its net, not a copy: a net is about 10 MB, every
/// search thread would otherwise hold its own, and the net does not change while a search
/// runs. The net must outlive the evaluator, and must not be edited while the evaluator
/// holds records made with it (clear() drops them).
class Evaluator {
 public:
  /// The hash a board is cached by: the board's content hash as shipped (a test seam).
  using BoardHash = std::uint64_t (*)(const t5d::Board&);
  static std::uint64_t content_hash_of(const t5d::Board& board) { return board.content_hash(); }

  /// An evaluator of `net` with a content cache of `capacity` entries: rounded down to a
  /// multiple of four, or one set of `capacity` entries below four. Throws
  /// std::logic_error for a net not validated, and std::invalid_argument for a capacity of
  /// zero, a null hash, a path not supported, a FRACTAL_SIMD that names no path, or a
  /// scope that is none of the three.
  Evaluator(const Net& net, std::size_t capacity, BoardHash hash = &content_hash_of, EvaluatorOptions options = {});
  Evaluator(const Net& net, std::size_t capacity, EvaluatorOptions options);
  ~Evaluator();
  Evaluator(Evaluator&&) noexcept;

  /// The evaluation of the turn start `s`: equal to fractal::evaluate(net, s, scope()) in
  /// every field, the counters as the header comment says (all of them with counting on).
  /// Throws as that does, and std::logic_error if the net has been edited since it was
  /// validated.
  Evaluation evaluate(const t5d::GameState& s, FactList list = FactList::Now) { return evaluate_under(t5d::reuse::on, s, list); }

  /// The facts of the last evaluation (header comment, "The facts of the last evaluation"):
  /// fractal::relation_facts of its state under scope(), in that function's order; empty
  /// under scope NONE and before any evaluation. Valid until the next call of evaluate().
  /// (That is so with the switch `ask`. Without it, and with the relation scan from bitboards in use, as both are by default in
  /// this prototype, they are the inputs alone, in the scan's order: what facts_of() gives.)
  std::span<const RelationFact> last_facts() const noexcept { return facts_; }

  /// The score and the royal flags of evaluate(s), which is asked only for a position none was made of lately (the reuse
  /// switch `evals`): each is kept by the position's key, a later one in the place of an earlier. The whole key is compared, as
  /// the transposition table's is, so a position is taken for another only where the table would take it so; the key holds
  /// the rules too (spec I9). An evaluation is a function of the position, the rules, the net and the scope alone, so what is
  /// kept is no part of an answer, only of its cost; clear() drops it. One that is found is counted among the evaluations,
  /// and in `readings_kept`. last_facts() says nothing after it. In the checking mode what is kept is made again and compared.
  EvaluationReading read(const t5d::GameState& s);

  /// The facts of `s` that are inputs (attacks, and defences onto heads) under scope(), in no particular order: what an
  /// evaluation that was told FactList::Later left out. Valid until the next call of this or of evaluate().
  std::span<const RelationFact> facts_of(const t5d::GameState& s);

  /// Of the same facts, only what a quiescence node reads of them, without the list (the switch `masks`): whether the side to
  /// move has a capture (an attack of its own read on the real multiverse), and which pieces of `colour` on the latest boards
  /// one of its own defends, a timeline each in `out`, in order. What facts_of() gives is their reference. Only where
  /// reads_squares(s): the scan serves the position's rules and the evaluator reads relations.
  bool reads_squares(const t5d::GameState& s) const noexcept;
  bool has_capture(const t5d::GameState& s);
  void defended_on_heads(const t5d::GameState& s, t5d::Colour colour, std::vector<HeadSquares>& out);

  /// The kernels' path, whether it counts, and the relations it reads.
  Path path() const noexcept { return kernels_->path; }
  bool counting() const noexcept { return counting_; }
  RelationScope scope() const noexcept { return scope_; }

  /// The record of `board` through the cache, as an evaluation reads it: a hit, or built
  /// on a miss from `parent`'s record if that is cached (parent may be null). Valid until
  /// the next call that may build a record.
  const PerBoardRecord& record(const t5d::Board& board, const t5d::Board* parent = nullptr);

  /// The cached record of `board`, confirmed, or nullptr: no build, no stats, no use mark.
  const PerBoardRecord* find(const t5d::Board& board) const noexcept;

  /// Empties the cache, and releases what is kept beside it. The stats are kept.
  void clear() noexcept;

  /// Drops what is kept of the heads' leaving relations, and lets go of the timelines held for it (the switch `lines`): the
  /// next evaluation scans everything. A search does so when its run ends.
  void release() noexcept;

  /// Holds each evaluation that follows equal to that of a fresh evaluator with every switch off - every head's sums and all of
  /// the Evaluation - and the list facts_of() gives equal to the inputs among relation_facts, fact by fact in any order; throws
  /// std::logic_error naming what differs. For tests: slow. Off by default, and then one branch an evaluation. checked() is how
  /// many have been held equal. (A net whose relation weights are zero, as the bootstrap net's are, shows no wrong sum: check
  /// with fractal::test_net.)
  void set_checking(bool on) noexcept { checking_ = on; }
  std::uint64_t checked() const noexcept { return checked_; }

  std::size_t capacity() const noexcept { return slots_.size(); }
  std::size_t sets() const noexcept { return sets_; }
  std::size_t ways() const noexcept { return ways_; }
  /// Entries holding a record.
  std::size_t occupied() const noexcept;

  const EvaluatorStats& stats() const noexcept { return stats_; }
  /// Zeroes the stats and the times.
  void reset_stats() noexcept {
    stats_ = EvaluatorStats{};
    times_ = EvaluatorTimes{};
  }

  /// Times the four phases of each evaluation (steady clock, integer nanoseconds).
  void set_timing(bool on) noexcept { timing_ = on; }
  const EvaluatorTimes& times() const noexcept { return times_; }

  const Net& net() const noexcept { return net_; }

 private:
  struct Entry {
    std::uint64_t key = 0;
    std::uint64_t used = 0;  // the use mark: 0 for an empty entry
    std::array<std::uint8_t, t5d::kSquareCount> codes{};
    std::int8_t en_passant = t5d::kNoSquare;
    std::uint8_t width = 0;
    std::uint8_t height = 0;
    // With the record's on-board relation part: bit c, a royal of colour c is attacked on the board itself (the switch `own`);
    // kRoyalsUnread where that part was stored without it.
    std::uint8_t royals = kRoyalsUnread;
    PerBoardRecord record;
  };
  static constexpr std::uint8_t kRoyalsUnread = 4;

  // A head board's share of phases 2 to 4.
  struct HeadWork {
    int timeline = 0;
    HeadRole role = HeadRole::Opponent;
    std::array<std::array<std::uint8_t, kEmbeddingWidth>, 2> embedding{};
    std::array<std::int32_t, 2> material{};
    std::array<std::array<std::int16_t, kRelationWidth>, 2> relation{};
    std::array<std::int32_t, 2> on_rows{};
    std::array<std::int32_t, 2> on_overflow{};
    std::array<Placement, 2> placement{};
  };
  struct PastWork {
    PastRole role = PastRole::None;
    std::array<std::array<std::uint8_t, kEmbeddingWidth>, 2> embedding{};
  };

  struct KeptLines;  // src/keptlines.hpp

  Evaluation evaluate_under(const t5d::reuse::Switches& on, const t5d::GameState& s, FactList list);
  void list_inputs(const t5d::GameState& s, std::vector<RelationFact>& out);
  void check(const t5d::GameState& s, const Evaluation& e);
  Entry* lookup(const t5d::Board& board, std::uint64_t key, bool count);
  // `parent_of`: gives the board's lineage parent, or nullptr. Asked only where the board has no entry. (src/evaluator.cpp alone)
  template <class ParentOf>
  Entry& obtain(const t5d::Board& board, const ParentOf& parent_of);
  std::size_t place_of(const Entry& e) const noexcept { return static_cast<std::size_t>(&e - slots_.data()); }
  void add_clips(const PerBoardRecord& r, EvalCounters& counters) const noexcept;

  const Net& net_;
  BoardHash hash_;
  const Kernels* kernels_;
  bool counting_ = false;
  RelationScope scope_ = RelationScope::AttacksAndDefences;
  std::size_t sets_ = 1;
  std::size_t ways_ = 1;
  std::vector<Entry> slots_;
  std::uint64_t clock_ = 0;
  bool last_hit_ = false;  // the last obtain() was a hit
  EvaluatorStats stats_;
  bool timing_ = false;
  EvaluatorTimes times_;
  bool checking_ = false;
  std::uint64_t checked_ = 0;
  std::unique_ptr<KeptLines> kept_;  // null until the switch `lines` is on, when it is made or when it evaluates
  bool numbering_ = false;           // `lines` serves the evaluation under way: the records it builds take over numbers

  // Working memory reused across evaluations.
  std::vector<RelationFact> facts_;
  struct Kept {
    std::uint64_t key = 0;
    std::int32_t score = 0;
    bool held = false;
    std::array<bool, 2> royal_attacked{};
  };
  static constexpr std::size_t kKeptReadings = std::size_t{1} << 14;
  std::vector<Kept> readings_;  // empty until read() is first called
  RelationScratch relation_scratch_;
  std::vector<std::uint32_t> fact_order_;    // fact indices grouped by (head, on board or leaving)
  std::vector<std::uint32_t> group_start_;   // 2 x heads + 1 offsets into fact_order_
  std::vector<std::int32_t> rows_;
  std::vector<HeadWork> heads_;
  std::vector<PastWork> pasts_;
  // Every placement's 16 components as they stand in a board's vector, by placement_index(): what the placement table's five
  // rows, the bias, the shift and the clip give. Made by the first evaluation, and by the first after a clear(): until then the
  // net may be edited.
  void make_placements() noexcept;
  bool placed_ = false;
  std::array<std::array<std::uint8_t, kPlacementWidth>, kPlacements> placements_{};
};

}  // namespace fractal

#endif  // FRACTAL_EVALUATOR_HPP

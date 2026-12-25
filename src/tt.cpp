// Fractal - src/tt.cpp
//
// The transposition table of include/fractal/tt.hpp (docs/SPEC.md 6, NA2; 6.1 steps 1 and
// 10; 6.3; ruling 3 of docs/gates/G1c-base-search.md): the packed sub-move and its unpacking,
// the entry's words and its check word, replacement, the form checks, the tag, and the
// re-basing of mate scores, as defined there.
//
// New code written for Fractal, from the spec's text. It calls the rules engine copied from
// Temporal-5D through its public headers only, and implements no rule: unpack takes its move
// from t5d::append_piece_moves, the move generator's own moves for one piece. No floating
// point.

#include "fractal/tt.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "fractal/search.hpp"
#include "t5d/movegen.hpp"
#include "t5d/types.hpp"

namespace fractal {

static_assert(kTableMoves == kMaxHintMoves, "an entry holds as many sub-moves as a hint");
static_assert(kMate <= std::numeric_limits<std::int16_t>::max(), "every value fits the meta word's 16 bits");
static_assert(kScoreClamp <= std::numeric_limits<std::int16_t>::max(), "every evaluation fits the meta word's 16 bits");
static_assert(kMaxPly <= 255, "every depth fits the meta word's 8 bits");
static_assert(t5d::kSquareCount == 64, "a square fits six bits");
static_assert(t5d::kPieceKindCount < 16, "a promotion kind, plus one, fits four bits");

namespace {

// ---- bit fields --------------------------------------------------------------------------

constexpr std::uint64_t field_mask(int bits) noexcept { return (std::uint64_t{1} << bits) - 1; }

constexpr std::uint64_t put(std::uint64_t value, int shift, int bits) noexcept { return (value & field_mask(bits)) << shift; }

constexpr std::uint64_t get(std::uint64_t word, int shift, int bits) noexcept { return (word >> shift) & field_mask(bits); }

// A signed field: two's complement in `bits` bits.
constexpr std::uint64_t put_signed(std::int64_t value, int shift, int bits) noexcept {
  return put(static_cast<std::uint64_t>(value), shift, bits);
}

constexpr std::int64_t get_signed(std::uint64_t word, int shift, int bits) noexcept {
  const std::uint64_t raw = get(word, shift, bits);
  const std::uint64_t sign = std::uint64_t{1} << (bits - 1);
  return (raw & sign) != 0 ? static_cast<std::int64_t>(raw) - static_cast<std::int64_t>(sign << 1) : static_cast<std::int64_t>(raw);
}

// The packed sub-move's fields: bit 0 holds a move, 1 the branching flag, 2-5 the promotion
// kind plus one (0: no promotion), 6-11 the source square, 12-17 the destination square, 18-32
// the source timeline, 33-47 the destination timeline, 48-63 the destination half-turn.
constexpr int kMoveBranching = 1;
constexpr int kMovePromotion = 2;
constexpr int kMoveFromSquare = 6;
constexpr int kMoveToSquare = 12;
constexpr int kMoveFromTimeline = 18;
constexpr int kMoveToTimeline = 33;
constexpr int kMoveToHalfTurn = 48;
constexpr int kTimelineBits = 15;
constexpr int kHalfTurnBits = 16;

static_assert(kMoveToHalfTurn + kHalfTurnBits == 64, "the packed sub-move fills its word");
static_assert(kPackedTimelineMax == (1 << (kTimelineBits - 1)) - 1 && kPackedHalfTurnMax == (1 << (kHalfTurnBits - 1)) - 1,
              "the ranges are the fields'");

// The meta word's fields: 0-15 the value, 16-31 the static evaluation, 32 the evaluation held,
// 33-40 the depth, 41-42 the bound, 43 proven, 44 whole, 45-46 the moves held, 47-54 the
// generation, 55 occupied; 56-63 zero.
constexpr int kMetaValue = 0;
constexpr int kMetaEval = 16;
constexpr int kMetaEvalHeld = 32;
constexpr int kMetaDepth = 33;
constexpr int kMetaBound = 41;
constexpr int kMetaProven = 43;
constexpr int kMetaWhole = 44;
constexpr int kMetaMoves = 45;
constexpr int kMetaGeneration = 47;
constexpr int kMetaOccupied = 55;
constexpr int kMetaUsedBits = 56;

// ---- the check word's mix ----------------------------------------------------------------

// A bijection of 64-bit words: xor-shifts and multiplications by odd constants.
constexpr std::uint64_t scramble(std::uint64_t x, std::uint64_t a, std::uint64_t b) noexcept {
  x ^= x >> 32;
  x *= a;
  x ^= x >> 29;
  x *= b;
  x ^= x >> 32;
  return x;
}

// Each word's own odd constants and the offset of its position.
constexpr std::array<std::array<std::uint64_t, 3>, 4> kWordMix = {{
    {0xD6E8FEB86659FD93ull, 0xA0761D6478BD642Full, 0x9E3779B97F4A7C15ull},
    {0xE7037ED1A0B428DBull, 0x8EBC6AF09C88C6E3ull, 0x3C6EF372FE94F82Aull},
    {0x589965CC75374CC3ull, 0x1D8E4E27C47D124Full, 0xDAA66D2C7DDF743Full},
    {0xC2B2AE3D27D4EB4Full, 0x165667B19E3779F9ull, 0x78DDE6E5FD29F054ull},
}};
constexpr std::uint64_t kChainA = 0xFF51AFD7ED558CCDull;
constexpr std::uint64_t kChainB = 0xC4CEB9FE1A85EC53ull;
constexpr std::uint64_t kChainSeed = 0x2545F4914F6CDD1Dull;

// The four words chained: each scrambled with its own constants and position, folded into the
// scramble of what came before.
constexpr std::uint64_t mix(const std::array<std::uint64_t, 4>& w) noexcept {
  std::uint64_t h = kChainSeed;
  for (std::size_t i = 0; i < w.size(); ++i) {
    const std::uint64_t own = scramble(w[i] + kWordMix[i][2], kWordMix[i][0], kWordMix[i][1]);
    h = scramble(h ^ own, kChainA, kChainB);
  }
  return h;
}

// ---- the entry's form ---------------------------------------------------------------------

int bound_bits(Bound b) noexcept { return static_cast<int>(static_cast<std::uint8_t>(b)); }

void refuse(const std::string& what) { throw std::logic_error("transposition table: " + what); }

// The checks a store makes of what it is given (tt.hpp, "The table").
void check_form(const TableEntry& e) {
  const int b = bound_bits(e.bound);
  if (b < 0 || b > 3) refuse("a bound that is none of the four");
  if (e.value > kMate || e.value < -kMate) refuse("a value outside +-kMate: " + std::to_string(e.value));
  if (is_mate_score(e.value) && !e.proven) refuse("a mate score with the proven bit clear: " + std::to_string(e.value));
  if (e.proven && e.bound == Bound::None) refuse("a proven result with no bound");
  if (e.static_eval && (*e.static_eval > kScoreClamp || *e.static_eval < -kScoreClamp)) refuse("a static evaluation outside the clamp");
  if (e.depth < 0 || e.depth > 255) refuse("a depth outside 0..255: " + std::to_string(e.depth));
  if (e.moves_held < 0 || e.moves_held > kTableMoves) refuse("a count of moves outside 0..3");
  for (int i = 0; i < e.moves_held; ++i) {
    if (!e.moves[static_cast<std::size_t>(i)].holds()) refuse("a held move that is not a packed sub-move");
  }
  if (e.whole && e.moves_held == 0) refuse("a whole turn of no move");
}

// The entry of `key` in five words, or nullopt when they are not one a store writes for it.
std::optional<TableEntry> decode(std::uint64_t key, const TranspositionTable::Words& w) noexcept {
  const std::uint64_t meta = w[1];
  if (get(meta, kMetaOccupied, 1) == 0) return std::nullopt;
  if ((meta >> kMetaUsedBits) != 0) return std::nullopt;
  if (TranspositionTable::check_word(key, meta, w[2], w[3], w[4]) != w[0]) return std::nullopt;
  TableEntry e;
  e.value = static_cast<Value>(get_signed(meta, kMetaValue, 16));
  const bool eval_held = get(meta, kMetaEvalHeld, 1) != 0;
  const auto eval = static_cast<Value>(get_signed(meta, kMetaEval, 16));
  if (eval_held) {
    e.static_eval = eval;
  } else if (eval != 0) {
    return std::nullopt;
  }
  e.depth = static_cast<int>(get(meta, kMetaDepth, 8));
  e.bound = static_cast<Bound>(static_cast<std::uint8_t>(get(meta, kMetaBound, 2)));
  e.proven = get(meta, kMetaProven, 1) != 0;
  e.whole = get(meta, kMetaWhole, 1) != 0;
  e.moves_held = static_cast<int>(get(meta, kMetaMoves, 2));
  e.generation = static_cast<std::uint8_t>(get(meta, kMetaGeneration, 8));
  for (std::size_t i = 0; i < e.moves.size(); ++i) {
    e.moves[i] = PackedMove{w[2 + i]};
    const bool held = static_cast<int>(i) < e.moves_held;
    if (held != e.moves[i].holds() || (!held && e.moves[i].word != 0)) return std::nullopt;
  }
  // The form a store checks (check_form), read back: anything else is not a store's.
  if (e.value > kMate || e.value < -kMate) return std::nullopt;
  if (is_mate_score(e.value) && !e.proven) return std::nullopt;
  if (e.proven && e.bound == Bound::None) return std::nullopt;
  if (e.static_eval && (*e.static_eval > kScoreClamp || *e.static_eval < -kScoreClamp)) return std::nullopt;
  if (e.whole && e.moves_held == 0) return std::nullopt;
  return e;
}

// ---- the net's identity -------------------------------------------------------------------

class Hasher {
 public:
  template <typename T>
  void add(T x) noexcept {
    fold(static_cast<std::uint64_t>(static_cast<std::int64_t>(x)));
  }
  template <typename C>
  void add_all(const C& c) noexcept {
    fold(static_cast<std::uint64_t>(c.size()) + kWordMix[1][2]);
    for (const auto x : c) add(x);
  }
  std::uint64_t value() const noexcept { return h_; }

 private:
  void fold(std::uint64_t x) noexcept { h_ = scramble(h_ ^ (x + kWordMix[0][2]), kChainA, kChainB); }

  std::uint64_t h_ = kChainSeed;
};

}  // namespace

// ==== A. The packed sub-move ===========================================================

std::optional<PackedMove> pack(const t5d::Move& m) noexcept {
  if (m.from_square < 0 || m.from_square >= t5d::kSquareCount || m.to_square < 0 || m.to_square >= t5d::kSquareCount) {
    return std::nullopt;
  }
  if (m.from_timeline < kPackedTimelineMin || m.from_timeline > kPackedTimelineMax || m.to_timeline < kPackedTimelineMin ||
      m.to_timeline > kPackedTimelineMax || m.to_half_turn < kPackedHalfTurnMin || m.to_half_turn > kPackedHalfTurnMax) {
    return std::nullopt;
  }
  std::uint64_t promotion = 0;
  if (m.promotes()) {
    const int k = t5d::index_of(m.promotion);
    if (k < 0 || k >= t5d::kPieceKindCount) return std::nullopt;
    promotion = static_cast<std::uint64_t>(k + 1);
  }
  std::uint64_t w = 1;
  w |= put(m.branching() ? 1u : 0u, kMoveBranching, 1);
  w |= put(promotion, kMovePromotion, 4);
  w |= put(static_cast<std::uint64_t>(m.from_square), kMoveFromSquare, 6);
  w |= put(static_cast<std::uint64_t>(m.to_square), kMoveToSquare, 6);
  w |= put_signed(m.from_timeline, kMoveFromTimeline, kTimelineBits);
  w |= put_signed(m.to_timeline, kMoveToTimeline, kTimelineBits);
  w |= put_signed(m.to_half_turn, kMoveToHalfTurn, kHalfTurnBits);
  return PackedMove{w};
}

bool matches(PackedMove p, const t5d::Move& m) noexcept {
  const std::optional<PackedMove> q = pack(m);
  return q.has_value() && *q == p;
}

std::optional<t5d::Move> unpack(PackedMove p, const t5d::GameState& g, t5d::MoveList& scratch) {
  scratch.clear();
  if (!p.holds()) return std::nullopt;
  // The source timeline and square; append_piece_moves yields nothing for a timeline the state
  // lacks, a board that is not the mover's playable board, a square off the board, and an
  // empty or enemy square. The square is 0..63 by its field's width.
  const auto timeline = static_cast<int>(get_signed(p.word, kMoveFromTimeline, kTimelineBits));
  const auto square = static_cast<int>(get(p.word, kMoveFromSquare, 6));
  if (!g.multiverse().has_timeline(timeline)) return std::nullopt;
  t5d::append_piece_moves(g, timeline, square, scratch);
  std::optional<t5d::Move> found;
  for (const t5d::Move& m : scratch) {
    if (!matches(p, m)) continue;
    if (found) return std::nullopt;  // more than one: the property says it cannot happen
    found = m;
  }
  return found;
}

// ==== B. Mate scores in the table =====================================================

namespace {

void check_ply_and_value(Value v, int ply) {
  if (ply < 0 || ply > kMaxPly) refuse("a ply outside 0..kMaxPly: " + std::to_string(ply));
  if (v > kMate || v < -kMate) refuse("a value outside +-kMate: " + std::to_string(v));
}

}  // namespace

Value value_to_table(Value v, int ply) {
  check_ply_and_value(v, ply);
  if (!is_mate_score(v)) return v;
  if (mate_distance(v) < ply) refuse("a mate score nearer the root than its node: " + std::to_string(v) + " at ply " + std::to_string(ply));
  return v >= kMateLeast ? v + ply : v - ply;
}

std::optional<Value> value_from_table(Value s, int ply) {
  check_ply_and_value(s, ply);
  if (s >= kMateLeast) {
    const Value r = s - ply;
    if (r < kMateLeast) return std::nullopt;
    return r;
  }
  if (s <= -kMateLeast) {
    const Value r = s + ply;
    if (r > -kMateLeast) return std::nullopt;
    return r;
  }
  return s;
}

// ==== C. The table ===================================================================

std::uint64_t net_identity(const Net& net) {
  const NetParams& p = net.params();
  Hasher h;
  h.add_all(p.piece);
  h.add_all(p.piece_bias);
  h.add_all(p.material);
  h.add_all(p.embedding);
  h.add_all(p.embedding_bias);
  h.add_all(p.relation);
  h.add_all(p.relation_bias);
  h.add_all(p.placement);
  h.add_all(p.placement_bias);
  for (const HeadWeights& hw : p.heads) {
    h.add_all(hw.w1);
    h.add_all(hw.b1);
    h.add_all(hw.w2);
    h.add_all(hw.b2);
    h.add_all(hw.w3);
    h.add(hw.b3);
  }
  for (const auto& roles : p.role_weights) h.add_all(roles);
  for (const int s : {p.shifts.piece, p.shifts.embedding, p.shifts.relation, p.shifts.placement, p.shifts.hidden1, p.shifts.hidden2,
                      p.shifts.output, p.shifts.role}) {
    h.add(s);
  }
  h.add_all(p.stack_map);
  h.add(p.score_scale);
  return h.value();
}

TranspositionTable::TranspositionTable(std::size_t entries) {
  if (entries == 0) throw std::invalid_argument("transposition table: no entries");
  if (entries > std::numeric_limits<std::size_t>::max() / sizeof(Slot)) {
    throw std::invalid_argument("transposition table: " + std::to_string(entries) + " entries overflow a byte count");
  }
  entries_ = entries;
  slots_ = std::make_unique<Slot[]>(entries);
  clear();
}

TranspositionTable::~TranspositionTable() = default;

void TranspositionTable::clear() noexcept {
  for (std::size_t i = 0; i < entries_; ++i) {
    for (std::atomic<std::uint64_t>& w : slots_[i].w) w.store(0, std::memory_order_relaxed);
  }
  generation_ = 0;
  tag_.reset();
}

void TranspositionTable::new_search() noexcept { generation_ = static_cast<std::uint8_t>(generation_ + 1u); }

std::size_t TranspositionTable::bytes() const noexcept { return entries_ * sizeof(Slot); }

std::size_t TranspositionTable::entry_bytes() noexcept { return sizeof(Slot); }

std::uint64_t TranspositionTable::check_word(std::uint64_t key, std::uint64_t meta, std::uint64_t m0, std::uint64_t m1,
                                             std::uint64_t m2) noexcept {
  return key ^ mix({meta, m0, m1, m2});
}

std::uint64_t TranspositionTable::meta_word(const TableEntry& e, std::uint8_t generation) noexcept {
  std::uint64_t m = 0;
  m |= put_signed(e.value, kMetaValue, 16);
  if (e.static_eval) {
    m |= put_signed(*e.static_eval, kMetaEval, 16);
    m |= put(1, kMetaEvalHeld, 1);
  }
  m |= put(static_cast<std::uint64_t>(e.depth), kMetaDepth, 8);
  m |= put(static_cast<std::uint64_t>(bound_bits(e.bound)), kMetaBound, 2);
  m |= put(e.proven ? 1u : 0u, kMetaProven, 1);
  m |= put(e.whole ? 1u : 0u, kMetaWhole, 1);
  m |= put(static_cast<std::uint64_t>(e.moves_held), kMetaMoves, 2);
  m |= put(generation, kMetaGeneration, 8);
  m |= put(1, kMetaOccupied, 1);
  return m;
}

TranspositionTable::Words TranspositionTable::words(std::size_t slot) const {
  if (slot >= entries_) throw std::out_of_range("transposition table: no slot " + std::to_string(slot));
  Words w{};
  for (std::size_t i = 0; i < w.size(); ++i) w[i] = slots_[slot].w[i].load(std::memory_order_relaxed);
  return w;
}

void TranspositionTable::set_words(std::size_t slot, const Words& w) {
  if (slot >= entries_) throw std::out_of_range("transposition table: no slot " + std::to_string(slot));
  for (std::size_t i = 0; i < w.size(); ++i) slots_[slot].w[i].store(w[i], std::memory_order_relaxed);
}

std::optional<TableEntry> TranspositionTable::probe(std::uint64_t key) const noexcept {
  const Slot& s = slots_[slot_of(key)];
  Words w{};
  for (std::size_t i = 0; i < w.size(); ++i) w[i] = s.w[i].load(std::memory_order_relaxed);
  return decode(key, w);
}

StoreResult TranspositionTable::store(std::uint64_t key, const TableEntry& entry) {
  check_form(entry);
  TableEntry e = entry;
  e.generation = generation_;
  for (std::size_t i = static_cast<std::size_t>(e.moves_held); i < e.moves.size(); ++i) e.moves[i] = PackedMove{};
  StoreResult result = StoreResult::Written;
  if (const std::optional<TableEntry> old = probe(key)) {
    if (old->generation == generation_ && old->depth > e.depth && e.bound != Bound::Exact) return StoreResult::Kept;
    if (e.bound == Bound::Upper && old->moves_held > 0) {
      e.moves = old->moves;
      e.moves_held = old->moves_held;
      e.whole = old->whole;
      result = StoreResult::TurnKept;
    }
  }
  const std::uint64_t meta = meta_word(e, generation_);
  const Words w = {check_word(key, meta, e.moves[0].word, e.moves[1].word, e.moves[2].word), meta, e.moves[0].word,
                   e.moves[1].word, e.moves[2].word};
  Slot& s = slots_[slot_of(key)];
  for (std::size_t i = 0; i < w.size(); ++i) s.w[i].store(w[i], std::memory_order_relaxed);
  return result;
}

void TranspositionTable::bind(const TableTag& tag) {
  if (tag_ && !(*tag_ == tag)) {
    throw std::invalid_argument("transposition table: bound to another net or other value-shaping options (clear() it first)");
  }
  tag_ = tag;
}

std::size_t TranspositionTable::occupied() const noexcept {
  std::size_t n = 0;
  for (std::size_t i = 0; i < entries_; ++i) {
    if (get(slots_[i].w[1].load(std::memory_order_relaxed), kMetaOccupied, 1) != 0) ++n;
  }
  return n;
}

std::uint64_t TranspositionTable::contents_hash() const noexcept {
  std::uint64_t h = 0xCBF29CE484222325ull;
  for (std::size_t i = 0; i < entries_; ++i) {
    for (const std::atomic<std::uint64_t>& w : slots_[i].w) {
      const std::uint64_t x = w.load(std::memory_order_relaxed);
      for (int b = 0; b < 8; ++b) {
        h ^= (x >> (8 * b)) & 0xFFu;
        h *= 0x100000001B3ull;
      }
    }
  }
  return h;
}

}  // namespace fractal

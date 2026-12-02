// Fractal - src/evaluator.cpp
//
// The evaluator of include/fractal/evaluator.hpp (docs/SPEC.md 8.2, 8.3): per-board
// records built from the lineage parent, the content cache that holds them, and the
// evaluation that reads them, as defined there.
//
// New code written for Fractal, from the spec's text and ordinary integer arithmetic. No
// rule: facts are relations.hpp's, rows, roles and placement features.hpp's, a record from
// scratch eval.hpp's board_record. No floating point (the optional timing counts integer
// nanoseconds). The 16-bit accumulators wrap by an explicit step (wrap16), never by an
// implicit narrowing; every 32-bit sum is proven in range by the net's validation, which
// the evaluator requires, as in src/eval.cpp; a right shift of a negative value is C++20's,
// which rounds toward minus infinity.

#include "fractal/evaluator.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>

#include "t5d/types.hpp"

namespace fractal {

namespace {

using t5d::Board;
using t5d::Colour;
using t5d::Piece;

constexpr std::size_t kAccZ = static_cast<std::size_t>(kAccumulatorWidth);
constexpr std::size_t kEmbedZ = static_cast<std::size_t>(kEmbeddingWidth);
constexpr std::size_t kRelZ = static_cast<std::size_t>(kRelationWidth);
constexpr std::size_t kPlaceZ = static_cast<std::size_t>(kPlacementWidth);
constexpr std::size_t kStacksZ = static_cast<std::size_t>(kStacks);
constexpr std::size_t kPooledZ = static_cast<std::size_t>(kPooledWidth);
constexpr std::size_t kInputsZ = static_cast<std::size_t>(kHeadInputs);
constexpr std::size_t kBoundZ = static_cast<std::size_t>(kRelationBound);
constexpr std::size_t kSquaresZ = static_cast<std::size_t>(t5d::kSquareCount);
// Entries per set (8.3: the set size of this cache, a ruling).
constexpr std::size_t kWays = 4;

constexpr Colour colour_of(std::size_t view) noexcept { return view == 0 ? Colour::White : Colour::Black; }

// The low 16 bits of x, read as a two's-complement value (8.4, "Accumulators wrap").
constexpr std::int16_t wrap16(std::int32_t x) noexcept {
  const std::uint32_t low = static_cast<std::uint32_t>(x) & 0xFFFFU;
  const std::int32_t value = low >= 0x8000U ? static_cast<std::int32_t>(low) - 0x10000 : static_cast<std::int32_t>(low);
  return static_cast<std::int16_t>(value);
}

// A rescale (8.4): a right shift, floor(x / 2^s) for a negative x too.
constexpr std::int32_t rescale(std::int32_t x, int s) noexcept { return x >> s; }
constexpr std::int64_t rescale64(std::int64_t x, int s) noexcept { return x >> s; }

// CLIP to 0..127, counting where it acts.
template <class Count>
std::uint8_t clip(std::int32_t x, Count& below, Count& above) noexcept {
  if (x < 0) {
    ++below;
    return 0;
  }
  if (x > kActivationMax) {
    ++above;
    return static_cast<std::uint8_t>(kActivationMax);
  }
  return static_cast<std::uint8_t>(x);
}

std::uint8_t clip_at(std::int32_t x, Clip site, EvalCounters& c) noexcept {
  const auto i = static_cast<std::size_t>(site);
  return clip(x, c.below[i], c.above[i]);
}

void require_validated(const Net& net) {
  if (!net.validated()) throw std::logic_error("evaluator: the net has not passed validation");
}

// One piece row added to (or taken off) a view's record: the accumulator 16-bit
// wrapping, the material in 32 bits.
void apply_row(const NetParams& p, int row, BoardRecord& r, bool add) noexcept {
  const std::size_t base = static_cast<std::size_t>(row) * kAccZ;
  for (std::size_t c = 0; c < kAccZ; ++c) {
    const std::int32_t w = p.piece[base + c];
    r.accumulator[c] = wrap16(add ? std::int32_t{r.accumulator[c]} + w : std::int32_t{r.accumulator[c]} - w);
  }
  const std::size_t mbase = static_cast<std::size_t>(row) * kStacksZ;
  for (std::size_t s = 0; s < kStacksZ; ++s) {
    const std::int32_t m = p.material[mbase + s];
    r.material[s] = add ? r.material[s] + m : r.material[s] - m;
  }
}

// A piece's rows on `square` in a view - its kind row, then its unmoved row if flagged -
// added or taken off.
void apply_piece(const NetParams& p, Piece piece, int square, Colour view, int height, BoardRecord& r, bool add) {
  const int vsq = view_square(square, view, height);
  const Side side = side_in_view(piece.colour(), view);
  apply_row(p, piece_row(piece.kind(), side, vsq), r, add);
  if (piece.unmoved()) {
    const int u = unmoved_row(piece.kind(), side, vsq);
    if (u < 0) throw std::logic_error("evaluator: an unmoved flag on a kind the engine never flags");
    apply_row(p, u, r, add);
  }
}

// A view's embedding from its accumulator (eval.hpp, step 1), and the clips it met.
void embed(const NetParams& p, BoardRecord& r, RecordClips& clips) noexcept {
  clips = RecordClips{};
  std::array<std::uint8_t, kAccumulatorWidth> activation{};
  for (std::size_t c = 0; c < kAccZ; ++c) {
    activation[c] = clip(rescale(r.accumulator[c], p.shifts.piece), clips.piece_below, clips.piece_above);
  }
  for (std::size_t j = 0; j < kEmbedZ; ++j) {
    std::int32_t sum = p.embedding_bias[j];
    const std::size_t base = j * kAccZ;
    for (std::size_t i = 0; i < kAccZ; ++i) sum += std::int32_t{p.embedding[base + i]} * std::int32_t{activation[i]};
    r.embedding[j] = clip(rescale(sum, p.shifts.embedding), clips.embedding_below, clips.embedding_above);
  }
}

std::uint16_t clip_count(std::uint64_t n) noexcept { return static_cast<std::uint16_t>(n); }

// The piece part from scratch: eval.hpp's board_record of each view's piece rows. A view
// meets at most 256 + 32 clips, so each count fits 16 bits.
void scratch_record(const Net& net, const Board& board, std::vector<std::int32_t>& rows, PerBoardRecord& out) {
  for (std::size_t v = 0; v < 2; ++v) {
    piece_rows(board, colour_of(v), rows);
    EvalCounters c;
    out.views[v] = board_record(net, rows, &c);
    const auto piece = static_cast<std::size_t>(Clip::PieceActivation);
    const auto embedding = static_cast<std::size_t>(Clip::Embedding);
    out.clips[v] = RecordClips{clip_count(c.below[piece]), clip_count(c.above[piece]), clip_count(c.below[embedding]),
                               clip_count(c.above[embedding])};
  }
  out.has_relations = false;
  out.relation_rules = 0;
  out.relation_colour = kServesBothColours;
  out.on_board = {};
}

// The record of `parent` made `board`'s (evaluator.hpp, "A record built from a record").
int parent_record(const NetParams& p, const Board& parent, const Board& board, PerBoardRecord& r) {
  const int height = board.height();
  const std::uint8_t* was = parent.codes();
  const std::uint8_t* now = board.codes();
  int changed = 0;
  for (std::size_t word = 0; word < kSquaresZ; word += 8) {
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    std::memcpy(&a, was + word, sizeof a);
    std::memcpy(&b, now + word, sizeof b);
    if (a == b) continue;
    for (std::size_t k = word; k < word + 8; ++k) {
      if (was[k] == now[k]) continue;
      ++changed;
      const int square = static_cast<int>(k);
      const Piece off = Piece::from_code(was[k]);
      const Piece on = Piece::from_code(now[k]);
      for (std::size_t v = 0; v < 2; ++v) {
        if (!off.empty()) apply_piece(p, off, square, colour_of(v), height, r.views[v], false);
        if (!on.empty()) apply_piece(p, on, square, colour_of(v), height, r.views[v], true);
      }
    }
  }
  for (std::size_t v = 0; v < 2; ++v) embed(p, r.views[v], r.clips[v]);
  r.has_relations = false;
  r.relation_rules = 0;
  r.relation_colour = kServesBothColours;
  r.on_board = {};
  return changed;
}

// The lineage parent of the board at `half_turn` of timeline `t` (a place it holds).
const Board* parent_on(const t5d::Multiverse& mv, const t5d::Timeline& t, int half_turn) noexcept {
  if (half_turn > t.first_half_turn()) return t.board_at(half_turn - 1);
  const std::optional<t5d::BoardCoord> origin = t.origin();
  return origin ? mv.board_at(*origin) : nullptr;
}

std::uint64_t nanoseconds_since(std::chrono::steady_clock::time_point& mark) noexcept {
  const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
  const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now - mark).count();
  mark = now;
  return ns > 0 ? static_cast<std::uint64_t>(ns) : 0;
}

}  // namespace

// ==== A. The per-board record =====================================================

void record_from_scratch(const Net& net, const Board& board, PerBoardRecord& out) {
  require_validated(net);
  std::vector<std::int32_t> rows;
  scratch_record(net, board, rows, out);
}

int record_from_parent(const Net& net, const Board& parent, const Board& board, PerBoardRecord& record) {
  require_validated(net);
  if (!(parent.size() == board.size())) throw std::invalid_argument("evaluator: a parent of another board size");
  return parent_record(net.params(), parent, board, record);
}

const Board* lineage_parent(const t5d::Multiverse& mv, int timeline, int half_turn) {
  const t5d::Timeline* t = mv.timeline(timeline);
  if (t == nullptr || !t->contains(half_turn)) {
    throw std::invalid_argument("lineage parent: no board at (" + std::to_string(timeline) + ", " +
                                std::to_string(half_turn) + ")");
  }
  return parent_on(mv, *t, half_turn);
}

// ==== B. The evaluator ============================================================

Evaluator::Evaluator(const Net& net, std::size_t capacity, BoardHash hash) : net_(net), hash_(hash) {
  require_validated(net);
  if (capacity == 0) throw std::invalid_argument("evaluator: a content cache of no entries");
  if (hash == nullptr) throw std::invalid_argument("evaluator: no hash");
  if (capacity < kWays) {
    ways_ = capacity;
    sets_ = 1;
  } else {
    ways_ = kWays;
    sets_ = capacity / kWays;
  }
  slots_.resize(sets_ * ways_);
}

std::size_t Evaluator::occupied() const noexcept {
  std::size_t n = 0;
  for (const Entry& e : slots_) n += e.used != 0 ? std::size_t{1} : std::size_t{0};
  return n;
}

void Evaluator::clear() noexcept {
  for (Entry& e : slots_) e.used = 0;
}

namespace {

// Whether an entry holds `board` under `key`: 0 not its key; 1 its key but another board
// (a failed confirmation); 2 confirmed.
template <class E>
int holds(const E& e, const Board& board, std::uint64_t key) noexcept {
  if (e.used == 0 || e.key != key || int{e.width} != board.width() || int{e.height} != board.height()) return 0;
  if (int{e.en_passant} != board.en_passant()) return 1;
  return std::memcmp(e.codes.data(), board.codes(), kSquaresZ) == 0 ? 2 : 1;
}

}  // namespace

Evaluator::Entry* Evaluator::lookup(const Board& board, std::uint64_t key, bool count) {
  const std::size_t base = static_cast<std::size_t>(key % sets_) * ways_;
  for (std::size_t w = 0; w < ways_; ++w) {
    Entry& e = slots_[base + w];
    const int h = holds(e, board, key);
    if (h == 2) return &e;
    if (h == 1 && count) ++stats_.failed_confirmations;
  }
  return nullptr;
}

const PerBoardRecord* Evaluator::find(const Board& board) const noexcept {
  const std::uint64_t key = hash_(board);
  const std::size_t base = static_cast<std::size_t>(key % sets_) * ways_;
  for (std::size_t w = 0; w < ways_; ++w) {
    if (holds(slots_[base + w], board, key) == 2) return &slots_[base + w].record;
  }
  return nullptr;
}

Evaluator::Entry& Evaluator::obtain(const Board& board, const Board* parent) {
  ++stats_.lookups;
  const std::uint64_t key = hash_(board);
  if (Entry* hit = lookup(board, key, true)) {
    ++stats_.hits;
    last_hit_ = true;
    hit->used = ++clock_;
    return *hit;
  }
  ++stats_.misses;
  last_hit_ = false;
  const Entry* from = nullptr;
  if (parent != nullptr && parent->size() == board.size()) from = lookup(*parent, hash_(*parent), true);

  // The set's empty entry, else its least recently used.
  const std::size_t base = static_cast<std::size_t>(key % sets_) * ways_;
  Entry* slot = &slots_[base];
  for (std::size_t w = 0; w < ways_; ++w) {
    Entry& e = slots_[base + w];
    if (e.used == 0) {
      slot = &e;
      break;
    }
    if (e.used < slot->used) slot = &e;
  }
  if (slot->used != 0) ++stats_.evictions;
  slot->used = 0;  // empty until it is built: a throw leaves no half-built record behind

  if (from != nullptr) {
    if (from != slot) slot->record = from->record;
    const int changed = parent_record(net_.params(), *parent, board, slot->record);
    ++stats_.built_from_parent;
    ++stats_.squares_changed[static_cast<std::size_t>(changed)];
  } else {
    scratch_record(net_, board, rows_, slot->record);
    ++stats_.built_from_scratch;
    ++(parent == nullptr ? stats_.scratch_no_parent : stats_.scratch_parent_not_cached);
  }
  slot->key = key;
  std::memcpy(slot->codes.data(), board.codes(), kSquaresZ);
  slot->en_passant = static_cast<std::int8_t>(board.en_passant());
  slot->width = static_cast<std::uint8_t>(board.width());
  slot->height = static_cast<std::uint8_t>(board.height());
  slot->used = ++clock_;
  return *slot;
}

const PerBoardRecord& Evaluator::record(const Board& board, const Board* parent) {
  return obtain(board, parent).record;
}

void Evaluator::add_clips(const PerBoardRecord& r, EvalCounters& counters) const noexcept {
  const auto piece = static_cast<std::size_t>(Clip::PieceActivation);
  const auto embedding = static_cast<std::size_t>(Clip::Embedding);
  for (const RecordClips& c : r.clips) {
    counters.below[piece] += c.piece_below;
    counters.above[piece] += c.piece_above;
    counters.below[embedding] += c.embedding_below;
    counters.above[embedding] += c.embedding_above;
  }
}

Evaluation Evaluator::evaluate(const t5d::GameState& s) {
  require_validated(net_);
  const NetParams& p = net_.params();
  std::chrono::steady_clock::time_point mark;
  if (timing_) mark = std::chrono::steady_clock::now();
  ++stats_.evaluations;

  const t5d::Multiverse& mv = s.multiverse();
  const int height = mv.board_size().height;
  const int lowest = mv.min_timeline();
  const int count = mv.timeline_count();
  const auto heads = static_cast<std::size_t>(count);
  Evaluation e;
  e.count_class = count_class(count - static_cast<int>(s.inactive_timelines().size()));
  e.stack = p.stack_map[static_cast<std::size_t>(e.count_class)];
  const auto stack = static_cast<std::size_t>(e.stack);
  const auto mover = static_cast<std::size_t>(t5d::index_of(s.to_move()));
  const std::size_t other = 1 - mover;

  // ---- 1. The facts, the royal flags, and the facts grouped by head: group 2i holds head
  // i's facts on the board itself, 2i + 1 those leaving it.
  relation_facts(s, facts_, relation_scratch_);
  e.royal_attacked = royals_attacked(facts_);
  group_start_.assign(2 * heads + 2, 0);
  const auto group_of = [&](const RelationFact& f) {
    const int i = f.attacker_timeline - lowest;
    if (i < 0 || i >= count) {
      throw std::invalid_argument("evaluator: a fact from a timeline the position lacks: " + describe(f));
    }
    const bool leaving = displacement_class(f.dl, f.dt) != Displacement::SameBoard;
    return 2 * static_cast<std::size_t>(i) + (leaving ? std::size_t{1} : std::size_t{0});
  };
  for (const RelationFact& f : facts_) ++group_start_[group_of(f) + 2];
  for (std::size_t g = 2; g < group_start_.size(); ++g) group_start_[g] += group_start_[g - 1];
  fact_order_.resize(facts_.size());
  for (std::size_t k = 0; k < facts_.size(); ++k) {
    fact_order_[group_start_[group_of(facts_[k]) + 1]++] = static_cast<std::uint32_t>(k);
  }
  // group_start_[g] is now where group g begins, group_start_[g + 1] where it ends.
  if (timing_) times_.facts += nanoseconds_since(mark);

  // The live rows of a group's facts in a view, ascending.
  const auto group_rows = [&](std::size_t g, Colour view) {
    rows_.clear();
    for (std::uint32_t k = group_start_[g]; k < group_start_[g + 1]; ++k) {
      const RelationRow r = relation_row(facts_[fact_order_[k]], view, height);
      if (r.outcome == FactOutcome::Live) rows_.push_back(r.live);
    }
    std::sort(rows_.begin(), rows_.end());
  };
  const auto add_rows = [&](std::array<std::int16_t, kRelationWidth>& acc, std::size_t n) {
    for (std::size_t j = 0; j < n; ++j) {
      const std::size_t base = static_cast<std::size_t>(rows_[j]) * kRelZ;
      for (std::size_t c = 0; c < kRelZ; ++c) acc[c] = wrap16(std::int32_t{acc[c]} + std::int32_t{p.relation[base + c]});
    }
  };

  // ---- 2. Records: per timeline, its past boards with a role, then its head.
  heads_.resize(heads);
  pasts_.clear();
  const std::uint64_t rules = s.rules().encode();
  for (std::size_t i = 0; i < heads; ++i) {
    const int position = lowest + static_cast<int>(i);
    const t5d::Timeline& t = *mv.timeline(position);
    const int last = t.last_half_turn();
    for (int ht = last - 4; ht < last; ++ht) {
      const PastRole role = past_role(s, position, ht);
      if (role == PastRole::None) continue;
      const Entry& x = obtain(*t.board_at(ht), parent_on(mv, t, ht));
      add_clips(x.record, e.counters);
      PastWork w;
      w.role = role;
      for (std::size_t v = 0; v < 2; ++v) w.embedding[v] = x.record.views[v].embedding;
      pasts_.push_back(w);
    }
    HeadWork& h = heads_[i];
    h.timeline = position;
    h.role = head_role(s, position);
    const Board& board = *t.head();
    PerBoardRecord& r = obtain(board, parent_on(mv, t, last)).record;
    add_clips(r, e.counters);
    const auto here = static_cast<std::uint8_t>(t5d::index_of(t5d::to_move_at(last)));
    const bool serves = r.has_relations && r.relation_rules == rules &&
                        (r.relation_colour == kServesBothColours || r.relation_colour == here);
    if (serves) {
      ++stats_.relations_reused;
    } else {
      ++stats_.relations_computed;
      if (r.has_relations) {
        ++stats_.relations_not_serving;
      } else if (last_hit_) {
        ++stats_.relations_on_a_hit;
      }
      std::array<OnBoardRelations, 2> part{};
      for (std::size_t v = 0; v < 2; ++v) {
        group_rows(2 * i, colour_of(v));
        const std::size_t keep = std::min(rows_.size(), kBoundZ);
        part[v].rows = static_cast<std::int32_t>(keep);
        part[v].overflow = static_cast<std::int32_t>(rows_.size() - keep);
        add_rows(part[v].sum, keep);
      }
      r.on_board = part;
      r.has_relations = true;
      r.relation_rules = rules;
      r.relation_colour = board.en_passant() != t5d::kNoSquare ? here : kServesBothColours;
    }
    for (std::size_t v = 0; v < 2; ++v) {
      h.embedding[v] = r.views[v].embedding;
      h.material[v] = r.views[v].material[stack];
      h.relation[v] = r.on_board[v].sum;
      h.on_rows[v] = r.on_board[v].rows;
      h.on_overflow[v] = r.on_board[v].overflow;
    }
  }
  if (timing_) times_.records += nanoseconds_since(mark);

  // ---- 3. The rows leaving each head, up to what its on-board part left of 250.
  for (std::size_t i = 0; i < heads; ++i) {
    HeadWork& h = heads_[i];
    for (std::size_t v = 0; v < 2; ++v) {
      group_rows(2 * i + 1, colour_of(v));
      const std::size_t room = kBoundZ - static_cast<std::size_t>(h.on_rows[v]);
      const std::size_t take = std::min(rows_.size(), room);
      e.counters.relation_overflow += static_cast<std::uint64_t>(h.on_overflow[v]) + (rows_.size() - take);
      std::array<std::int16_t, kRelationWidth>& acc = h.relation[v];
      for (std::size_t c = 0; c < kRelZ; ++c) acc[c] = wrap16(std::int32_t{acc[c]} + std::int32_t{p.relation_bias[c]});
      add_rows(acc, take);
    }
  }
  if (timing_) times_.leaving += nanoseconds_since(mark);

  // ---- 4. Vectors, pooling, the head, the material term and the score (eval.hpp, steps
  // 2 to 6). The pooled sums are not yet capped: each component is at most 127, so no sum
  // passes 127 x 4 x (2^21 + 2) < 2^31, as there.
  std::array<std::array<std::int32_t, kPooledWidth>, 2> pooled{};
  std::array<std::int64_t, kHeadRoles> difference{};
  std::array<std::uint8_t, kBoardVectorWidth> vec{};
  for (const HeadWork& h : heads_) {
    const auto pool = static_cast<std::size_t>(pool_index(h.role));
    const auto sum_at = static_cast<std::size_t>(pooled_sum_offset(static_cast<int>(pool)));
    const auto max_at = static_cast<std::size_t>(pooled_max_offset(static_cast<int>(pool)));
    for (std::size_t v = 0; v < 2; ++v) {
      for (std::size_t c = 0; c < kEmbedZ; ++c) vec[c] = h.embedding[v][c];
      for (std::size_t c = 0; c < kRelZ; ++c) {
        vec[kEmbedZ + c] = clip_at(rescale(h.relation[v][c], p.shifts.relation), Clip::Relation, e.counters);
      }
      const std::array<int, 5> features = placement(s, h.timeline, colour_of(v)).features();
      for (std::size_t c = 0; c < kPlaceZ; ++c) {
        std::int32_t sum = p.placement_bias[c];
        for (const int f : features) sum += std::int32_t{p.placement[static_cast<std::size_t>(f) * kPlaceZ + c]};
        vec[kEmbedZ + kRelZ + c] = clip_at(rescale(sum, p.shifts.placement), Clip::Placement, e.counters);
      }
      std::array<std::int32_t, kPooledWidth>& out = pooled[v];
      for (std::size_t c = 0; c < vec.size(); ++c) {
        out[sum_at + c] += std::int32_t{vec[c]};
        out[max_at + c] = std::max(out[max_at + c], std::int32_t{vec[c]});
      }
    }
    difference[pool] += std::int64_t{h.material[mover]} - std::int64_t{h.material[other]};
  }
  for (const PastWork& b : pasts_) {
    const auto at = static_cast<std::size_t>(b.role == PastRole::Near ? kPastOffsetNear : kPastOffsetFar);
    for (std::size_t v = 0; v < 2; ++v) {
      for (std::size_t c = 0; c < kEmbedZ; ++c) pooled[v][at + c] += std::int32_t{b.embedding[v][c]};
    }
  }
  for (std::array<std::int32_t, kPooledWidth>& view : pooled) {
    for (std::size_t c = 0; c < kPooledZ; ++c) {
      if (view[c] > kPooledSumCap) {
        ++e.counters.pooled_capped;
        view[c] = kPooledSumCap;
      }
    }
  }
  for (std::size_t c = 0; c < kPooledZ; ++c) {
    e.head_input[c] = static_cast<std::uint16_t>(pooled[mover][c]);
    e.head_input[kPooledZ + c] = static_cast<std::uint16_t>(pooled[other][c]);
  }
  const HeadWeights& hw = p.heads[stack];
  for (std::size_t j = 0; j < e.hidden1.size(); ++j) {
    std::int32_t sum = hw.b1[j];
    const std::size_t base = j * kInputsZ;
    for (std::size_t c = 0; c < kInputsZ; ++c) sum += std::int32_t{hw.w1[base + c]} * std::int32_t{e.head_input[c]};
    e.hidden1[j] = clip_at(rescale(sum, p.shifts.hidden1), Clip::Hidden1, e.counters);
  }
  for (std::size_t j = 0; j < e.hidden2.size(); ++j) {
    std::int32_t sum = hw.b2[j];
    const std::size_t base = j * e.hidden1.size();
    for (std::size_t c = 0; c < e.hidden1.size(); ++c) sum += std::int32_t{hw.w2[base + c]} * std::int32_t{e.hidden1[c]};
    e.hidden2[j] = clip_at(rescale(sum, p.shifts.hidden2), Clip::Hidden2, e.counters);
  }
  std::int32_t out = hw.b3;
  for (std::size_t c = 0; c < e.hidden2.size(); ++c) out += std::int32_t{hw.w3[c]} * std::int32_t{e.hidden2[c]};
  e.output = rescale(out, p.shifts.output);
  std::int64_t weighted = 0;
  for (std::size_t r = 0; r < difference.size(); ++r) weighted += std::int64_t{p.role_weights[stack][r]} * difference[r];
  e.material = rescale64(weighted, p.shifts.role + 1);
  const std::int64_t score = std::clamp<std::int64_t>(std::int64_t{e.output} + e.material, -kScoreClamp, kScoreClamp);
  e.score = static_cast<int>(score);
  if (timing_) times_.head += nanoseconds_since(mark);
  return e;
}

}  // namespace fractal

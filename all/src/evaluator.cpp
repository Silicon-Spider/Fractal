// Fractal - src/evaluator.cpp
//
// The evaluator of include/fractal/evaluator.hpp (docs/SPEC.md 8.2, 8.3, 8.4): per-board
// records built from the lineage parent, the content cache that holds them, and the
// evaluation that reads them, as defined there, its arithmetic on vectors in one path's
// kernels (include/fractal/kernels.hpp).
//
// New code written for Fractal, from the spec's text and ordinary integer arithmetic. No
// rule: facts are relations.hpp's, rows, roles and placement features.hpp's. No floating
// point (the optional timing counts integer nanoseconds). The 16-bit accumulators wrap, in
// the kernels or here by an explicit step (wrap16), never by an implicit narrowing; every
// 32-bit sum is proven in range by the net's validation, which the evaluator requires, as in
// src/eval.cpp; a right shift of a negative value is C++20's, which rounds toward minus
// infinity, as the kernels' shifts do.

#include "fractal/evaluator.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>

#include "t5d/types.hpp"

#include <cstdlib>
#include <xmmintrin.h>
#include "keptlines.hpp"
#include "relscan.hpp"
relscan::Options relscan::options = [] {
  relscan::Options o;
  const char* e = std::getenv("RELSCAN");
  o.on = e == nullptr || e[0] == '1';  // on unless RELSCAN=0
  o.check = e != nullptr && e[0] == '1' && e[1] == 'c';
  return o;
}();

namespace fractal {
namespace {
// What a call takes, added to one of EvaluatorTimes when the evaluator is timed.
class Timer {
 public:
  Timer(bool on, std::uint64_t& to) : to_(on ? &to : nullptr) {
    if (on) from_ = std::chrono::steady_clock::now();
  }
  ~Timer() {
    if (to_ == nullptr) return;
    *to_ += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - from_).count());
  }
  Timer(const Timer&) = delete;
  Timer& operator=(const Timer&) = delete;

 private:
  std::uint64_t* to_;
  std::chrono::steady_clock::time_point from_;
};

// A head's live rows: [on the board, leaving it] x [White's view, Black's].
struct HeadRows {
  std::array<std::vector<std::int32_t>, 4> list;
};
// A scan's sink for what it reports beside the facts, where only the facts are wanted.
struct NoRows {
  void operator()(std::size_t, bool, std::int32_t, std::int32_t) const noexcept {}
};
}  // namespace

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
constexpr std::size_t kVectorZ = static_cast<std::size_t>(kBoardVectorWidth);
constexpr std::size_t kBoundZ = static_cast<std::size_t>(kRelationBound);
constexpr std::size_t kSquaresZ = static_cast<std::size_t>(t5d::kSquareCount);
// Entries per set (8.3: the set size of this cache, a ruling).
constexpr std::size_t kWays = 4;
// Rows a view's parent update may take off, or put on: a kind row and an unmoved row for
// each of the 64 squares.
constexpr std::size_t kMaxRowChanges = 2 * kSquaresZ;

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

// CLIP to 0..127, counting where it acts when asked.
template <class Count>
std::uint8_t clip(std::int32_t x, Count& below, Count& above, bool counting) noexcept {
  if (x < 0) {
    if (counting) ++below;
    return 0;
  }
  if (x > kActivationMax) {
    if (counting) ++above;
    return static_cast<std::uint8_t>(kActivationMax);
  }
  return static_cast<std::uint8_t>(x);
}

// The clips that clip(x[i] >> shift) meets over n values, counted: the values a clip kernel
// is about to clip, read before it runs.
template <class Value, class Count>
void count_clips(const Value* x, std::size_t n, int shift, Count& below, Count& above) noexcept {
  for (std::size_t i = 0; i < n; ++i) {
    const std::int32_t v = static_cast<std::int32_t>(x[i]) >> shift;
    if (v < 0) {
      ++below;
    } else if (v > kActivationMax) {
      ++above;
    }
  }
}

void require_validated(const Net& net) {
  if (!net.validated()) throw std::logic_error("evaluator: the net has not passed validation");
}

// A view's embedding from its accumulator (eval.hpp, step 1), through the kernels, and the
// clips it met when counting.
void embed(const Kernels& k, bool counting, const NetParams& p, BoardRecord& r, RecordClips& clips) noexcept {
  clips = RecordClips{};
  std::array<std::uint8_t, kAccumulatorWidth> activation;
  std::array<std::int32_t, kEmbeddingWidth> sums;
  if (counting) count_clips(r.accumulator.data(), kAccZ, p.shifts.piece, clips.piece_below, clips.piece_above);
  k.clip16_256(activation.data(), r.accumulator.data(), p.shifts.piece);
  k.dense_256_32(sums.data(), p.embedding.data(), p.embedding_bias.data(), activation.data());
  if (counting) count_clips(sums.data(), kEmbedZ, p.shifts.embedding, clips.embedding_below, clips.embedding_above);
  k.clip32_32(r.embedding.data(), sums.data(), p.shifts.embedding);
}

void drop_relations(PerBoardRecord& r) noexcept {
  r.has_relations = false;
  r.relation_rules = 0;
  r.relation_colour = kServesBothColours;
  r.on_board = {};
}

// The piece part from scratch: each view's accumulator is the piece bias plus its piece
// rows (eval.hpp's board_record), its material their sum, its embedding computed from it.
void scratch_record(const Kernels& k, bool counting, const NetParams& p, const Board& board,
                    std::vector<std::int32_t>& rows, PerBoardRecord& out) {
  for (std::size_t v = 0; v < 2; ++v) {
    piece_rows(board, colour_of(v), rows);
    BoardRecord& r = out.views[v];
    r.accumulator = p.piece_bias;
    k.piece_update(r.accumulator.data(), p.piece.data(), rows.data(), rows.size(), nullptr, 0);
    r.material = {};
    for (const std::int32_t row : rows) {
      const std::size_t base = static_cast<std::size_t>(row) * kStacksZ;
      for (std::size_t s = 0; s < kStacksZ; ++s) r.material[s] += std::int32_t{p.material[base + s]};
    }
    embed(k, counting, p, r, out.clips[v]);
  }
  drop_relations(out);
}

// A view's rows that come off or go on in a parent update.
struct RowList {
  std::array<std::int32_t, kMaxRowChanges> rows;
  std::size_t n = 0;
};

// A piece's rows on `square` in a view - its kind row, then its unmoved row if flagged -
// listed to come off or go on, and its material taken off or added.
void list_piece(const NetParams& p, Piece piece, int square, Colour view, int height, RowList& list,
                std::array<std::int32_t, kStacks>& material, bool add) {
  const int vsq = view_square(square, view, height);
  const Side side = side_in_view(piece.colour(), view);
  std::array<int, 2> rows = {piece_row(piece.kind(), side, vsq), -1};
  if (piece.unmoved()) {
    rows[1] = unmoved_row(piece.kind(), side, vsq);
    if (rows[1] < 0) throw std::logic_error("evaluator: an unmoved flag on a kind the engine never flags");
  }
  for (const int row : rows) {
    if (row < 0) continue;
    list.rows[list.n++] = row;
    const std::size_t mbase = static_cast<std::size_t>(row) * kStacksZ;
    for (std::size_t s = 0; s < kStacksZ; ++s) {
      const std::int32_t m = p.material[mbase + s];
      material[s] = add ? material[s] + m : material[s] - m;
    }
  }
}

// The record of `parent` made `board`'s (evaluator.hpp, "A record built from a record"):
// the rows of the squares that differ are listed, then each view's accumulator takes them
// off and puts them on in one kernel call (wrapping, so in any order), and its embedding is
// computed again.
int parent_record(const Kernels& k, bool counting, const NetParams& p, const Board& parent, const Board& board,
                  PerBoardRecord& r) {
  const int height = board.height();
  const std::uint8_t* was = parent.codes();
  const std::uint8_t* now = board.codes();
  std::array<RowList, 2> off;
  std::array<RowList, 2> on;
  int changed = 0;
  for (std::size_t word = 0; word < kSquaresZ; word += 8) {
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    std::memcpy(&a, was + word, sizeof a);
    std::memcpy(&b, now + word, sizeof b);
    if (a == b) continue;
    for (std::size_t sq = word; sq < word + 8; ++sq) {
      if (was[sq] == now[sq]) continue;
      ++changed;
      const int square = static_cast<int>(sq);
      const Piece leaving = Piece::from_code(was[sq]);
      const Piece arriving = Piece::from_code(now[sq]);
      for (std::size_t v = 0; v < 2; ++v) {
        if (!leaving.empty()) list_piece(p, leaving, square, colour_of(v), height, off[v], r.views[v].material, false);
        if (!arriving.empty()) list_piece(p, arriving, square, colour_of(v), height, on[v], r.views[v].material, true);
      }
    }
  }
  for (std::size_t v = 0; v < 2; ++v) {
    k.piece_update(r.views[v].accumulator.data(), p.piece.data(), on[v].rows.data(), on[v].n, off[v].rows.data(), off[v].n);
    embed(k, counting, p, r.views[v], r.clips[v]);
  }
  drop_relations(r);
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
  for (std::size_t v = 0; v < 2; ++v) {
    piece_rows(board, colour_of(v), rows);
    EvalCounters c;
    out.views[v] = board_record(net, rows, &c);
    const auto piece = static_cast<std::size_t>(Clip::PieceActivation);
    const auto embedding = static_cast<std::size_t>(Clip::Embedding);
    // A view meets at most 256 + 32 clips, so each count fits 16 bits.
    out.clips[v] = RecordClips{static_cast<std::uint16_t>(c.below[piece]), static_cast<std::uint16_t>(c.above[piece]),
                               static_cast<std::uint16_t>(c.below[embedding]),
                               static_cast<std::uint16_t>(c.above[embedding])};
  }
  drop_relations(out);
}

int record_from_parent(const Net& net, const Board& parent, const Board& board, PerBoardRecord& record, Path path) {
  require_validated(net);
  const Kernels& k = kernels(path);
  if (!(parent.size() == board.size())) throw std::invalid_argument("evaluator: a parent of another board size");
  return parent_record(k, true, net.params(), parent, board, record);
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

Evaluator::Evaluator(const Net& net, std::size_t capacity, BoardHash hash, EvaluatorOptions options)
    : net_(net),
      hash_(hash),
      kernels_(&kernels(options.path ? *options.path : default_path())),
      counting_(options.counting),
      scope_(options.scope) {
  require_validated(net);
  if (capacity == 0) throw std::invalid_argument("evaluator: a content cache of no entries");
  if (hash == nullptr) throw std::invalid_argument("evaluator: no hash");
  if (scope_ != RelationScope::AttacksAndDefences && scope_ != RelationScope::AttacksAlone &&
      scope_ != RelationScope::None) {
    throw std::invalid_argument("evaluator: a relation scope that is none of the three");
  }
  if (capacity < kWays) {
    ways_ = capacity;
    sets_ = 1;
  } else {
    ways_ = kWays;
    sets_ = capacity / kWays;
  }
  slots_.resize(sets_ * ways_);
  if (t5d::reuse::on.lines && scope_ != RelationScope::None) kept_ = std::make_unique<KeptLines>(slots_.size());
}

Evaluator::Evaluator(const Net& net, std::size_t capacity, EvaluatorOptions options)
    : Evaluator(net, capacity, &content_hash_of, options) {}

Evaluator::~Evaluator() = default;
Evaluator::Evaluator(Evaluator&&) noexcept = default;

std::size_t Evaluator::occupied() const noexcept {
  std::size_t n = 0;
  for (const Entry& e : slots_) n += e.used != 0 ? std::size_t{1} : std::size_t{0};
  return n;
}

void Evaluator::clear() noexcept {
  for (Entry& e : slots_) e.used = 0;
  readings_.clear();
  release();
  placed_ = false;
}

void Evaluator::make_placements() noexcept {
  const NetParams& p = net_.params();
  Placement at;
  for (int playable = 0; playable < 3; ++playable) {
    at.playable = static_cast<Playable>(playable);
    for (int owner = 0; owner < 3; ++owner) {
      at.owner = static_cast<Owner>(owner);
      for (int distance = 0; distance < 4; ++distance) {
        at.distance = static_cast<CentreDistance>(distance);
        for (int state = 0; state < 2; ++state) {
          at.state = static_cast<TimelineState>(state);
          for (int delta = 0; delta < 6; ++delta) {
            at.delta = static_cast<PresentDelta>(delta);
            std::array<std::uint8_t, kPlacementWidth>& out = placements_[static_cast<std::size_t>(placement_index(at))];
            for (std::size_t c = 0; c < kPlaceZ; ++c) {
              std::int32_t sum = p.placement_bias[c];
              for (const int f : at.features()) sum += std::int32_t{p.placement[static_cast<std::size_t>(f) * kPlaceZ + c]};
              out[c] = static_cast<std::uint8_t>(std::clamp(rescale(sum, p.shifts.placement), 0, kActivationMax));
            }
          }
        }
      }
    }
  }
  placed_ = true;
}

void Evaluator::release() noexcept {
  if (kept_) kept_->drop();
}

namespace {

// Whether one colour has the same pieces on the same squares of both boards.
bool same_pieces(const Board& a, const Board& b, Colour c) noexcept {
  const std::uint64_t mine = a.pieces(c);
  if (mine != b.pieces(c)) return false;
  std::uint64_t differ = 0;
  for (int k = 0; k < t5d::kPieceKindCount; ++k) {
    const auto kind = static_cast<t5d::PieceKind>(k);
    differ |= a.pieces(kind) ^ b.pieces(kind);
  }
  return (differ & mine) == 0;
}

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

template <class ParentOf>
Evaluator::Entry& Evaluator::obtain(const Board& board, const ParentOf& parent_of) {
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
  const Board* const parent = parent_of();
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
  if (kept_) {
    // For the kept lines: it is a board with no number yet. A colour whose pieces stand where the parent has them keeps theirs.
    KeptLines::Numbers numbers;
    if (numbering_ && from != nullptr) {
      KeptLines::Numbers& had = kept_->cached[place_of(*from)];
      for (std::size_t c = 0; c < 2; ++c) {
        if (same_pieces(*parent, board, colour_of(c))) numbers.pieces[c] = kept_->give(had.pieces[c]);
      }
    }
    kept_->cached[place_of(*slot)] = numbers;
  }

  if (from != nullptr) {
    if (from != slot) slot->record = from->record;
    const int changed = parent_record(*kernels_, counting_, net_.params(), *parent, board, slot->record);
    ++stats_.built_from_parent;
    ++stats_.squares_changed[static_cast<std::size_t>(changed)];
  } else {
    scratch_record(*kernels_, counting_, net_.params(), board, rows_, slot->record);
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
  return obtain(board, [parent] { return parent; }).record;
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

void Evaluator::list_inputs(const t5d::GameState& s, std::vector<RelationFact>& out) {
  if (relscan::options.on && scope_ != RelationScope::None && relscan::covers(s.rules())) {
    relscan::Scan scan;
    std::array<bool, 2> royal{};
    scan.run(s.multiverse(), s.rules(), s.to_move(), scope_ == RelationScope::AttacksAndDefences, out, royal, NoRows{});
    return;
  }
  relation_facts(s, out, relation_scratch_, scope_);
  std::erase_if(out, [](const RelationFact& f) { return !is_input(f); });
}

std::span<const RelationFact> Evaluator::facts_of(const t5d::GameState& s) {
  std::chrono::steady_clock::time_point mark;
  if (timing_) mark = std::chrono::steady_clock::now();
  list_inputs(s, facts_);
  if (timing_) times_.facts += nanoseconds_since(mark);
  return facts_;
}

namespace {

// A thread_local object, its address taken here and now and then unknown to the compiler. g++ 16.2 for Windows (MSYS2) gets it
// wrong otherwise: where a function is given the address of a thread_local defined in another unit, as link-time optimisation
// makes them, and a loop reaches an array in it by its counter, it writes to the program's own copy of the variable and not to
// the thread's (MSYS2, MINGW-packages, issue 34789). The scan's record of what it read was lost that way, and kept parts were
// used again that no longer held. tools/check_tls.py finds such an access in a finished program.
template <class T>
T& this_threads(T& object) noexcept {
  T* at = &object;
#if defined(__GNUC__)
  __asm__("" : "+r"(at));
#endif
  return *at;
}

}  // namespace

bool Evaluator::reads_squares(const t5d::GameState& s) const noexcept {
  return relscan::options.on && scope_ != RelationScope::None && relscan::covers(s.rules());
}

bool Evaluator::has_capture(const t5d::GameState& s) {
  const Timer timer(timing_, times_.facts);
  const t5d::Multiverse& mv = s.multiverse();
  const Colour mover = s.to_move();
  relscan::Scan scan;
  relscan::AnyAttack any;
  std::array<bool, 2> royal{};
  NoRows none;
  scan.begin(mv, s.rules(), mover, false);
  for (const t5d::TimelineRef& t : mv.timelines()) {
    // Only what moves now is read on the real multiverse: the latest boards on which it is the mover's turn.
    if (t5d::to_move_at(t->last_half_turn()) != mover) continue;
    scan.head<relscan::Walks::All>(*t, mover, any, royal, none);
    if (any.found) return true;
  }
  return false;
}

void Evaluator::defended_on_heads(const t5d::GameState& s, Colour colour, std::vector<HeadSquares>& out) {
  const Timer timer(timing_, times_.facts);
  const t5d::Multiverse& mv = s.multiverse();
  out.clear();
  for (const t5d::TimelineRef& t : mv.timelines()) out.push_back(HeadSquares{t->position(), t->last_half_turn(), 0});
  relscan::Scan scan;
  relscan::Defended defended{out, mv.min_timeline()};
  std::array<bool, 2> royal{};
  NoRows none;
  scan.begin(mv, s.rules(), s.to_move(), true);
  for (const t5d::TimelineRef& t : mv.timelines()) scan.head<relscan::Walks::All>(*t, colour, defended, royal, none);
}

EvaluationReading Evaluator::read(const t5d::GameState& s) {
  std::chrono::steady_clock::time_point mark;
  if (timing_) mark = std::chrono::steady_clock::now();
  if (readings_.empty()) readings_.resize(kKeptReadings);
  const std::uint64_t key = s.zobrist();
  Kept& kept = readings_[key & (kKeptReadings - 1)];
  const bool known = kept.held && kept.key == key;
  if (!known || checking_) {
    const Evaluation e = evaluate(s, FactList::Later);
    if (known && (kept.score != e.score || kept.royal_attacked != e.royal_attacked)) {
      throw std::logic_error("evaluator: a kept evaluation differs from the one made again");
    }
    kept = Kept{key, e.score, true, e.royal_attacked};
    return EvaluationReading{kept.score, kept.royal_attacked};
  }
  ++stats_.evaluations;
  ++stats_.readings_kept;
  if (timing_) {
    const std::uint64_t spent = nanoseconds_since(mark);
    times_.records += spent;
    const std::size_t width = EvaluatorTimes::width_of(s.multiverse().timeline_count());
    ++times_.evaluations[width];
    times_.evaluating[width] += spent;
  }
  return EvaluationReading{kept.score, kept.royal_attacked};
}

Evaluation Evaluator::evaluate_under(const t5d::reuse::Switches& on, const t5d::GameState& s, FactList list) {
  require_validated(net_);
  const NetParams& p = net_.params();
  const Kernels& k = *kernels_;
  std::chrono::steady_clock::time_point mark;
  if (timing_) mark = std::chrono::steady_clock::now();
  ++stats_.evaluations;

  const t5d::Multiverse& mv = s.multiverse();
  const int height = mv.board_size().height;
  const int lowest = mv.min_timeline();
  const int count = mv.timeline_count();
  const auto heads = static_cast<std::size_t>(count);
  const std::uint64_t before = times_.sum();
  Evaluation e;
  e.count_class = count_class(count - static_cast<int>(s.inactive_timelines().size()));
  e.stack = p.stack_map[static_cast<std::size_t>(e.count_class)];
  const auto stack = static_cast<std::size_t>(e.stack);
  const auto mover = static_cast<std::size_t>(t5d::index_of(s.to_move()));
  const std::size_t other = 1 - mover;
  const auto at = [](Clip c) { return static_cast<std::size_t>(c); };

  // ---- 1. The facts under the evaluator's scope, the royal flags, and the facts grouped by
  // head: group 2i holds head i's facts on the board itself, 2i + 1 those leaving it.
  static thread_local std::vector<HeadRows> head_rows;
  static thread_local relscan::Scan thread_scan;
  relscan::Scan& scan = this_threads(thread_scan);
  const bool scanned = relscan::options.on && scope_ != RelationScope::None && relscan::covers(s.rules());
  // The switches (header comment, "What is kept from one evaluation to the next"). With no list of facts to make, a walk
  // whose rows are at hand can be left out: a head's own board waits for its record (phase 2), and what leaves the heads for
  // the numbers that come with the records (phase 3).
  const bool later = scanned && on.ask;
  const bool own = later && on.own;
  const bool lines = later && on.lines && KeptLines::serves(heads);
  numbering_ = false;
  const auto take_row = [&](std::size_t head, bool on_board, std::int32_t white, std::int32_t black) {
    const auto soon = [table = p.relation.data()](std::int32_t row) {
      const char* bytes = reinterpret_cast<const char*>(table + static_cast<std::size_t>(row) * kRelZ);
      _mm_prefetch(bytes, _MM_HINT_T0);
      _mm_prefetch(bytes + 64, _MM_HINT_T0);
    };
    auto& l = head_rows[head].list;
    const std::size_t part = on_board ? 0 : 2;
    if (white >= 0) { l[part].push_back(white); if (!on_board) soon(white); }
    if (black >= 0) { l[part + 1].push_back(black); if (!on_board) soon(black); }
  };
  if (scanned) {
    if (head_rows.size() < heads) head_rows.resize(heads);
    for (std::size_t i = 0; i < heads; ++i) {
      for (std::vector<std::int32_t>& l : head_rows[i].list) l.clear();
    }
  }
  const bool defences = scope_ == RelationScope::AttacksAndDefences;
  const std::uint64_t rules = s.rules().encode();
  if (later) {
    facts_.clear();
    if (list == FactList::Now) {
      relation_scratch_.counts = MovegenCounts{};
      relation_facts(s, facts_, relation_scratch_, scope_);
      stats_.movegen.add(relation_scratch_.counts);
    }
    relscan::NoFacts none;
    if (!own && !lines) {
      scan.run(mv, s.rules(), s.to_move(), defences, none, e.royal_attacked, take_row);
    } else if (!lines) {
      scan.run<relscan::Walks::Leaving>(mv, s.rules(), s.to_move(), defences, none, e.royal_attacked, take_row);
    } else if (!own) {
      scan.run<relscan::Walks::OwnBoard>(mv, s.rules(), s.to_move(), defences, none, e.royal_attacked, take_row);
    } else {
      scan.begin(mv, s.rules(), s.to_move(), defences);
    }
    if (lines) {
      if (!kept_) kept_ = std::make_unique<KeptLines>(slots_.size());
      kept_->begin(s, rules);
      numbering_ = true;
    }
  } else if (scanned) {
    scan.run(mv, s.rules(), s.to_move(), defences, facts_, e.royal_attacked, take_row);
    if (relscan::options.check) {
      static thread_local std::vector<RelationFact> copied;
      static thread_local RelationScratch scratch;
      relation_facts(s, copied, scratch, scope_);
      const auto inputs = std::count_if(copied.begin(), copied.end(), [](const RelationFact& f) { return is_input(f); });
      if (static_cast<std::size_t>(inputs) != facts_.size() || royals_attacked(copied) != e.royal_attacked) {
        std::fprintf(stderr, "RELSCAN DIFFERS\n");
        std::abort();
      }
    }
  }
  if (!scanned) {
  relation_scratch_.counts = MovegenCounts{};
  relation_facts(s, facts_, relation_scratch_, scope_);
  stats_.movegen.add(relation_scratch_.counts);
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
  for (std::size_t n = 0; n < facts_.size(); ++n) {
    fact_order_[group_start_[group_of(facts_[n]) + 1]++] = static_cast<std::uint32_t>(n);
  }
  }
  // group_start_[g] is now where group g begins, group_start_[g + 1] where it ends.
  if (timing_) times_.facts += nanoseconds_since(mark);

  // The live rows of a group's facts in a view, ascending.
  const auto group_rows = [&](std::size_t g, Colour view, std::size_t room) -> std::span<const std::int32_t> {
    if (scanned) {
      std::vector<std::int32_t>& l = head_rows[g / 2].list[(g % 2) * 2 + (view == Colour::White ? 0 : 1)];
      if (l.size() > room) std::sort(l.begin(), l.end());  // the order matters only where some are cut
      return l;
    }
    rows_.clear();
    for (std::uint32_t n = group_start_[g]; n < group_start_[g + 1]; ++n) {
      const RelationRow r = relation_row(facts_[fact_order_[n]], view, height);
      if (r.outcome == FactOutcome::Live) rows_.push_back(r.live);
    }
    std::sort(rows_.begin(), rows_.end());
    return rows_;
  };

  // ---- 2. Records: per timeline, its past boards with a role, then its head.
  heads_.resize(heads);
  pasts_.clear();
  // The boards it will ask the cache for are fetched ahead, and then the lines of their entries that tell whose they are.
  for (const t5d::TimelineRef& t : mv.timelines()) {
    const t5d::BoardSequence& boards = t->boards();
    for (std::size_t n = boards.size(), b = n > 5 ? n - 5 : 0; b < n; ++b) _mm_prefetch(reinterpret_cast<const char*>(boards[b].get()), _MM_HINT_T0);
  }
  for (const t5d::TimelineRef& t : mv.timelines()) {
    const t5d::BoardSequence& boards = t->boards();
    for (std::size_t n = boards.size(), b = n > 5 ? n - 5 : 0; b < n; ++b) {
      const char* set = reinterpret_cast<const char*>(&slots_[static_cast<std::size_t>(hash_(*boards[b]) % sets_) * ways_]);
      _mm_prefetch(set, _MM_HINT_T0);
      _mm_prefetch(set + sizeof(Entry), _MM_HINT_T0);
    }
  }
  for (std::size_t i = 0; i < heads; ++i) {
    const int position = lowest + static_cast<int>(i);
    const t5d::Timeline& t = *mv.timeline(position);
    const int last = t.last_half_turn();
    for (int ht = s.active(position) ? std::max(last - 4, t.first_half_turn()) : last; ht < last; ++ht) {
      const PastRole role = past_role_behind(last - ht);
      const Entry& x = obtain(*t.board_at(ht), [&] { return parent_on(mv, t, ht); });
      if (counting_) add_clips(x.record, e.counters);
      PastWork w;
      w.role = role;
      for (std::size_t v = 0; v < 2; ++v) w.embedding[v] = x.record.views[v].embedding;
      pasts_.push_back(w);
    }
    HeadWork& h = heads_[i];
    h.timeline = position;
    const HeadPlace place = head_place(s, position);
    h.role = place.role;
    h.placement = place.placement;
    const Board& board = *t.head();
    Entry& held = obtain(board, [&] { return parent_on(mv, t, last); });
    if (lines) kept_->meet(i, place_of(held));
    PerBoardRecord& r = held.record;
    if (counting_) add_clips(r, e.counters);
    const auto here = static_cast<std::uint8_t>(t5d::index_of(t5d::to_move_at(last)));
    const bool serves = r.has_relations && r.relation_rules == rules &&
                        (r.relation_colour == kServesBothColours || r.relation_colour == here) &&
                        (!own || held.royals != kRoyalsUnread);
    if (serves) {
      ++stats_.relations_reused;
    } else {
      ++stats_.relations_computed;
      if (r.has_relations) {
        ++stats_.relations_not_serving;
      } else if (last_hit_) {
        ++stats_.relations_on_a_hit;
      }
      held.royals = kRoyalsUnread;
      if (own) {
        relscan::NoFacts none;
        std::array<bool, 2> royal{};
        scan.head<relscan::Walks::OwnBoard>(t, Colour::White, none, royal, take_row);
        scan.head<relscan::Walks::OwnBoard>(t, Colour::Black, none, royal, take_row);
        held.royals = static_cast<std::uint8_t>((royal[0] ? 1 : 0) | (royal[1] ? 2 : 0));
      }
      std::array<OnBoardRelations, 2> part{};
      for (std::size_t v = 0; v < 2; ++v) {
        const std::span<const std::int32_t> rows = group_rows(2 * i, colour_of(v), kBoundZ);
        const std::size_t keep = std::min(rows.size(), kBoundZ);
        part[v].rows = static_cast<std::int32_t>(keep);
        part[v].overflow = static_cast<std::int32_t>(rows.size() - keep);
        k.relation_add(part[v].sum.data(), p.relation.data(), rows.data(), keep);
      }
      r.on_board = part;
      r.has_relations = true;
      r.relation_rules = rules;
      r.relation_colour = board.en_passant() != t5d::kNoSquare ? here : kServesBothColours;
    }
    if (own) {
      e.royal_attacked[0] = e.royal_attacked[0] || (held.royals & 1) != 0;
      e.royal_attacked[1] = e.royal_attacked[1] || (held.royals & 2) != 0;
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

  // ---- 3. The rows leaving each head, up to what its on-board part left of 250, onto the
  // on-board sum and the relation bias.
  if (lines) {
    const auto number = [&](const Board& older) {
      const Entry* const known = lookup(older, hash_(older), false);
      std::uint32_t none = 0;
      return kept_->give(known != nullptr ? kept_->cached[place_of(*known)].board : none);
    };
    stats_.lines_kept += kept_->read(s, scan, p, on.reread, number);
    stats_.lines_scanned += kept_->scanned.size();
    kept_->add_up(k, p);
  }
  for (std::size_t i = 0; i < heads; ++i) {
    HeadWork& h = heads_[i];
    if (lines) {
      // Its parts are summed already. Which rows stay goes by their order, so where they are too many for the bound the head
      // is scanned once more and its rows cut as below.
      const KeptLines::Head& leaving = kept_->heads[i];
      for (std::size_t c = 0; c < 2; ++c) e.royal_attacked[c] = e.royal_attacked[c] || leaving.royal[c];
      if (h.on_rows[0] + leaving.rows[0] <= kRelationBound && h.on_rows[1] + leaving.rows[1] <= kRelationBound) {
        e.counters.relation_overflow += static_cast<std::uint64_t>(h.on_overflow[0]) + static_cast<std::uint64_t>(h.on_overflow[1]);
        static_assert(sizeof(h.relation) == sizeof(KeptLines::Sums), "the two views' sums lie one after the other");
        kept_->add(k, i, h.relation[0].data());
        continue;
      }
      ++stats_.lines_cut;
      relscan::NoFacts none;
      std::array<bool, 2> royal{};
      scan.head<relscan::Walks::Leaving>(*mv.timeline(h.timeline), Colour::White, none, royal, take_row);
      scan.head<relscan::Walks::Leaving>(*mv.timeline(h.timeline), Colour::Black, none, royal, take_row);
    }
    for (std::size_t v = 0; v < 2; ++v) {
      const std::size_t room = kBoundZ - static_cast<std::size_t>(h.on_rows[v]);
      const std::span<const std::int32_t> rows = group_rows(2 * i + 1, colour_of(v), room);
      const std::size_t take = std::min(rows.size(), room);
      e.counters.relation_overflow += static_cast<std::uint64_t>(h.on_overflow[v]) + (rows.size() - take);
      std::array<std::int16_t, kRelationWidth>& acc = h.relation[v];
      for (std::size_t c = 0; c < kRelZ; ++c) acc[c] = wrap16(std::int32_t{acc[c]} + std::int32_t{p.relation_bias[c]});
      k.relation_add(acc.data(), p.relation.data(), rows.data(), take);
    }
  }
  if (timing_) times_.leaving += nanoseconds_since(mark);

  // ---- 4. Vectors, pooling, the head, the material term and the score (eval.hpp, steps
  // 2 to 6). Each head board's vector is pooled straight into the head input: the mover's
  // view at 0, the other's at 1,472, each role's sums saturating in 16 bits and its maxes
  // from zero (kernels.hpp, pool), the sums capped at 8,191 once every board is in. (The head
  // input starts at zero: an Evaluation's arrays are value-initialised.)
  if (!placed_) make_placements();
  std::array<std::int64_t, kHeadRoles> difference{};
  std::array<std::size_t, kHeadRoles> filled{};  // the boards of each role
  std::array<std::uint8_t, kBoardVectorWidth> vec{};
  const std::array<std::size_t, 2> view_at = {mover == 0 ? 0 : kPooledZ, mover == 1 ? 0 : kPooledZ};
  for (const HeadWork& h : heads_) {
    const auto pool = static_cast<std::size_t>(pool_index(h.role));
    ++filled[pool];
    const auto sum_at = static_cast<std::size_t>(pooled_sum_offset(static_cast<int>(pool)));
    for (std::size_t v = 0; v < 2; ++v) {
      std::memcpy(vec.data(), h.embedding[v].data(), kEmbedZ);
      if (counting_) {
        count_clips(h.relation[v].data(), kRelZ, p.shifts.relation, e.counters.below[at(Clip::Relation)],
                    e.counters.above[at(Clip::Relation)]);
      }
      k.clip16_128(vec.data() + kEmbedZ, h.relation[v].data(), p.shifts.relation);
      if (counting_) {
        const std::array<int, 5> features = h.placement[v].features();
        for (std::size_t c = 0; c < kPlaceZ; ++c) {
          std::int32_t sum = p.placement_bias[c];
          for (const int f : features) sum += std::int32_t{p.placement[static_cast<std::size_t>(f) * kPlaceZ + c]};
          vec[kEmbedZ + kRelZ + c] = clip(rescale(sum, p.shifts.placement), e.counters.below[at(Clip::Placement)],
                                          e.counters.above[at(Clip::Placement)], counting_);
        }
      } else {
        std::memcpy(vec.data() + kEmbedZ + kRelZ, placements_[static_cast<std::size_t>(placement_index(h.placement[v]))].data(), kPlaceZ);
      }
      std::uint16_t* block = e.head_input.data() + view_at[v] + sum_at;
      k.pool(block, block + kVectorZ, vec.data());
    }
    difference[pool] += std::int64_t{h.material[mover]} - std::int64_t{h.material[other]};
  }
  // (A sum of up to 64 boards' components, each at most 127, is at most 8,128: no cap can act on it.)
  constexpr std::size_t kUncapped = static_cast<std::size_t>(kPooledSumCap / kActivationMax);
  std::array<std::array<std::int32_t, 2 * kEmbeddingWidth>, 2> past{};  // near, then far
  const bool few = pasts_.size() <= kUncapped;
  if (few) {
    std::array<std::array<std::uint16_t, kEmbeddingWidth>, 4> sums{};  // White's near and far, then Black's
    for (const PastWork& b : pasts_) {
      const std::size_t far = b.role == PastRole::Near ? 0 : 1;
      for (std::size_t v = 0; v < 2; ++v) {
        const std::array<std::uint8_t, kEmbeddingWidth> x = b.embedding[v];
        std::array<std::uint16_t, kEmbeddingWidth>& sum = sums[2 * v + far];
        for (std::size_t c = 0; c < kEmbedZ; ++c) sum[c] = static_cast<std::uint16_t>(sum[c] + x[c]);
      }
    }
    for (std::size_t v = 0; v < 2; ++v) {
      std::memcpy(e.head_input.data() + view_at[v] + static_cast<std::size_t>(kPastOffsetNear), sums[2 * v].data(), 4 * kEmbedZ);
    }
  } else {
    for (const PastWork& b : pasts_) {
      const std::size_t to = b.role == PastRole::Near ? 0 : kEmbedZ;
      for (std::size_t v = 0; v < 2; ++v) {
        for (std::size_t c = 0; c < kEmbedZ; ++c) past[v][to + c] += std::int32_t{b.embedding[v][c]};
      }
    }
  }
  for (std::size_t v = 0; v < 2; ++v) {
    std::uint16_t* view = e.head_input.data() + view_at[v];
    for (std::size_t pool = 0; pool < filled.size(); ++pool) {
      if (filled[pool] <= kUncapped) continue;  // no sum of so few is over the cap (and a role with no board holds zeros)
      std::uint16_t* sums = view + static_cast<std::size_t>(pooled_sum_offset(static_cast<int>(pool)));
      for (std::size_t c = 0; c < kVectorZ; ++c) {
        if (sums[c] > kPooledSumCap) {
          if (counting_) ++e.counters.pooled_capped;
          sums[c] = static_cast<std::uint16_t>(kPooledSumCap);
        }
      }
    }
    if (few) continue;
    for (std::size_t c = 0; c < past[v].size(); ++c) {
      std::int32_t x = past[v][c];
      if (x > kPooledSumCap) {
        if (counting_) ++e.counters.pooled_capped;
        x = kPooledSumCap;
      }
      view[static_cast<std::size_t>(kPastOffsetNear) + c] = static_cast<std::uint16_t>(x);
    }
  }
  const HeadWeights& hw = p.heads[stack];
  std::array<std::int32_t, kHidden1> sums1;
  std::array<std::int32_t, kHidden2> sums2;
  k.head1(sums1.data(), hw.w1.data(), hw.b1.data(), e.head_input.data());
  if (counting_) {
    count_clips(sums1.data(), sums1.size(), p.shifts.hidden1, e.counters.below[at(Clip::Hidden1)],
                e.counters.above[at(Clip::Hidden1)]);
  }
  k.clip32_32(e.hidden1.data(), sums1.data(), p.shifts.hidden1);
  k.dense_32_32(sums2.data(), hw.w2.data(), hw.b2.data(), e.hidden1.data());
  if (counting_) {
    count_clips(sums2.data(), sums2.size(), p.shifts.hidden2, e.counters.below[at(Clip::Hidden2)],
                e.counters.above[at(Clip::Hidden2)]);
  }
  k.clip32_32(e.hidden2.data(), sums2.data(), p.shifts.hidden2);
  e.output = rescale(k.dense_32_1(hw.w3.data(), hw.b3, e.hidden2.data()), p.shifts.output);
  std::int64_t weighted = 0;
  for (std::size_t r = 0; r < difference.size(); ++r) weighted += std::int64_t{p.role_weights[stack][r]} * difference[r];
  e.material = rescale64(weighted, p.shifts.role + 1);
  const std::int64_t score = std::clamp<std::int64_t>(std::int64_t{e.output} + e.material, -kScoreClamp, kScoreClamp);
  e.score = static_cast<int>(score);
  if (timing_) {
    times_.head += nanoseconds_since(mark);
    const std::size_t width = EvaluatorTimes::width_of(count);
    ++times_.evaluations[width];
    times_.evaluating[width] += times_.sum() - before;
  }
  if (checking_) [[unlikely]] check(s, e);
  return e;
}

void Evaluator::check(const t5d::GameState& s, const Evaluation& e) {
  // A fresh evaluator of the same path, counting and scope: its cache empty, every switch off.
  Evaluator fresh(net_, kWays, hash_, EvaluatorOptions{kernels_->path, counting_, scope_});
  const Evaluation want = fresh.evaluate_under(t5d::reuse::Switches{}, s, FactList::Now);
  const auto same = [](bool equal, const char* what) {
    if (!equal) throw std::logic_error(std::string("evaluator: a checked evaluation differs from a fresh evaluator's in ") + what);
  };
  // The sums themselves too, head by head: a pooled value is clipped and capped, and may hide a wrong one.
  same(std::equal(heads_.begin(), heads_.end(), fresh.heads_.begin(), fresh.heads_.end(),
                  [](const HeadWork& a, const HeadWork& b) {
                    return a.timeline == b.timeline && a.role == b.role && a.embedding == b.embedding && a.material == b.material &&
                           a.relation == b.relation && a.on_rows == b.on_rows && a.on_overflow == b.on_overflow;
                  }),
       "a head's sums");
  same(e.royal_attacked == want.royal_attacked, "its royal flags");
  same(e.counters.relation_overflow == want.counters.relation_overflow, "its relation overflow");
  same(e.head_input == want.head_input, "its head input");
  same(e.hidden1 == want.hidden1 && e.hidden2 == want.hidden2, "its hidden layers");
  same(e.output == want.output && e.material == want.material && e.score == want.score, "its output, material or score");
  same(e.count_class == want.count_class && e.stack == want.stack, "its count class or stack");
  same(e.counters.below == want.counters.below && e.counters.above == want.counters.above &&
           e.counters.pooled_capped == want.counters.pooled_capped,
       "its clip counters");
  // The list a search asks for, against the reference's: relation_facts, less the defences of past boards, which are no inputs.
  // (The fresh evaluator's list would show nothing: where the scan serves the rules, it comes from the same scan; where it does
  // not, it holds those defences too.) The two come in different orders.
  const auto in_order = [](std::vector<RelationFact>& list) {
    const auto key = [](const RelationFact& f) {
      return std::array<int, 15>{f.attacker_timeline, f.attacker_square,  f.attacker.code(), f.attacker_half_turn, f.attacker_on_copy,
                                 f.victim_timeline,   f.victim_half_turn, f.victim_square,   f.victim.code(),      f.victim_on_copy,
                                 f.victim_on_head,    f.en_passant,       f.dl,              f.dt,                 f.passed};
    };
    std::sort(list.begin(), list.end(), [&](const RelationFact& a, const RelationFact& b) { return key(a) < key(b); });
  };
  std::vector<RelationFact> facts;
  std::vector<RelationFact> reference;
  RelationScratch scratch;
  list_inputs(s, facts);
  relation_facts(s, reference, scratch, scope_);
  std::erase_if(reference, [](const RelationFact& f) { return !is_input(f); });
  in_order(facts);
  in_order(reference);
  same(facts == reference, "its facts");
  // And what a quiescence node reads in place of the list (the switch `masks`).
  if (reads_squares(s)) {
    const bool capture = std::any_of(reference.begin(), reference.end(), [&](const RelationFact& f) {
      return f.attacker.colour() == s.to_move() && !f.defence() && !f.passed;
    });
    same(has_capture(s) == capture, "whether there is a capture");
    // Both ways: no defended square left out, and none marked that nothing defends. (Without defences in the scope nobody asks.)
    for (const Colour c : {Colour::White, Colour::Black}) {
      if (scope_ != RelationScope::AttacksAndDefences) break;
      std::vector<HeadSquares> heads, listed;
      defended_on_heads(s, c, heads);
      for (const t5d::TimelineRef& t : s.multiverse().timelines()) listed.push_back(HeadSquares{t->position(), t->last_half_turn(), 0});
      for (const RelationFact& f : reference) {
        if (!f.defence() || f.attacker.colour() != c) continue;
        HeadSquares& h = listed[static_cast<std::size_t>(f.victim_timeline - listed.front().timeline)];
        same(h.half_turn == f.victim_half_turn, "a defended square's board");
        h.squares |= std::uint64_t{1} << f.victim_square;
      }
      same(heads == listed, "the defended squares");
    }
  }
  ++checked_;
}

}  // namespace fractal

// Fractal provenance: copied from Temporal-5D (https://github.com/Silicon-Spider/temporal-5d)
//   source: engine/src/hypercuboid.cpp
//   commit: c8a9c490bfde650466609531f8083d69513c6036
//   copied: 2026-11-08 (Fractal spec 3.1 and 3.4; decisions NR1, NR5)
//   state:  changed: construction reads each candidate's changes from move_edits instead of applying it to a copy; two allocations a turn removed (spec 3.3 item 6); move buffers reserved once and reused within a generator (item 7); bit sets and boxes held inline, the search's working memory kept for the generator's life, and its tables kept per thread in a pool (item 6b); a legal realised state moved into the record (item 6d); see PROVENANCE.md
// The hypercuboid detector (see t5d/search.hpp). Its design is the engine
// README's "The hypercuboid detector: design", implemented from that note.
//
// The method - a turn as one semimove per timeline, "play nothing here" among
// them, searched as a product space - originates in penteract's cwmtt and is
// adapted in ftxi's 5dchess_engine (design spec §11.0 item 3). This
// implementation was designed from the spec's description and the rulebook
// (docs/rules/README.md) alone: neither oracle's source or documentation was
// read for it, so that both stay independent checks of it (AGENTS.md).
//
// In brief: the axes are the mover's playable boards at the turn's start; a
// point gives each axis one value (Pass, a move within the board, one half of
// a jump between two axes, or a branching jump); the unexplored space is a
// stack of disjoint boxes; each step judges one point of a box - through the
// state machine itself - and removes from the box a region (a box) that
// contains the point and provably no legal action. Outside the general
// regime an abstract check first asks whether any point of the box can be
// played in some order at all (feasible()): a box where none can is removed
// whole, and otherwise the check's skeleton picks the point.

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "move_edits.hpp"
#include "t5d/proto.hpp"
#include "t5d/reuse.hpp"
#include "t5d/board.hpp"
#include <cstdlib>
#include <chrono>
#include <cstdio>
#include "search_internal.hpp"
#include "small_words.hpp"
#include "t5d/check.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/turngen.hpp"

namespace t5d::proto {
// PROTO=all in the environment: every switch on from the start (for programs linked as they are).
static Options from_environment() {
  Options o;
  const char* e = std::getenv("PROTO");
  if (e == nullptr) e = "+store+orders+unit+level+range+early+slots+redo";  // the recommended design; PROTO=shipped: none
  if (e != nullptr && std::string(e) == "all") o.on = o.seed = o.unit = o.loss = o.orders = o.calm = o.level = o.range = o.early = o.slots = true;
  if (e != nullptr && std::string(e) == "order") o.on = o.seed = o.unit = o.loss = o.orders = true;
  if (e != nullptr && std::string(e) == "store") o.on = true;
  if (e != nullptr && std::string(e) == "unit") o.on = o.unit = true;
  if (e != nullptr && std::string(e) == "unitloss") o.on = o.unit = o.loss = true;
  if (e != nullptr && std::string(e) == "unitcalm") o.on = o.unit = o.calm = true;
  if (e != nullptr && std::string(e) == "noloss") o.on = o.seed = o.unit = o.orders = o.calm = true;
  if (e != nullptr && std::string(e) == "noseed") o.on = o.loss = o.unit = o.orders = o.calm = true;
  if (e != nullptr && std::string(e) == "redo") o.on = o.seed = o.unit = o.loss = o.orders = o.calm = o.level = o.range = o.early = o.slots = o.redo = true;
  if (e != nullptr && *e == '+') {
    o.redo = std::string(e).find("+redo") != std::string::npos;
    const std::string m = std::string(e) + "+";
    const auto has = [&](const char* part) { return m.find(std::string("+") + part + "+") != std::string::npos; };
    o.on = true;
    if (!has("store")) o.most = 0;
    o.unit = has("unit");
    o.seed = has("seed");
    o.loss = has("loss");
    o.orders = has("orders");
    o.calm = has("calm");
    o.level = has("level");
    o.range = has("range");
    o.early = has("early");
    o.slots = has("slots");
  }
  return o;
}
std::uint64_t cut_budget(std::uint64_t nodes) {
  static const char* e = std::getenv("PROTO_BUDGET");
  static const std::uint64_t n = e != nullptr ? std::strtoull(e, nullptr, 10) : 20000;
  if (n == 0 || n >= 100000 || nodes < 100000 || nodes > 200000) return nodes;
  return nodes - 100000 + n;
}
Options options = from_environment();
Counters counters;
bool watch_repeats = false;
}  // namespace t5d::proto

namespace t5d::detail {

namespace {

// ---- values and axes ---------------------------------------------------------------------

enum class Kind : std::uint8_t { Pass, Physical, Depart, Arrive, Branch };

constexpr std::size_t kMaxChanges = 4;  // castling changes four squares, the most

struct Value {
  Kind kind = Kind::Pass;
  int move = -1;           // into Hyper::moves_
  // Depart/Arrive: the other axis of the jump, and the matching value there.
  // Branch: the axis that must be played first (J6), or -1.
  int partner = -1;
  int partner_value = -1;
  // Branch: whether this creation could be what shifts the present to the
  // opponent with a mandatory board unplayed (T8 rewinding, T12 reactivation)
  // - a superset of the creations that can; see Hyper::build.
  bool rewind_capable = false;
  // Physical: a castling (whose legality can depend on the present, Q21).
  bool castle = false;
  // The board this value leaves on the axis's timeline (its successor), as
  // changes to the axis's playable board. Pass leaves none.
  std::array<std::int8_t, kMaxChanges> squares{};
  std::array<Piece, kMaxChanges> pieces{};
  std::size_t changes = 0;
};

struct Axis {
  int timeline = 0;
  int head = 0;  // the playable board's half-turn
  const Board* board = nullptr;
  bool required = false;  // mandatory at the turn's start (T6, Q5)
  std::vector<Value> values;  // values[0] is Pass
  std::size_t offset = 0;     // its first word in a box
  std::size_t words = 0;
};

// ---- boxes: one subset of values per axis, as bits ------------------------------------------

// Fractal (spec 3.3 item 6b): the words are held inside the object up to a size that
// covers nearly every position, where they were std::vectors (small_words.hpp).
using Box = SmallWords<8>;
using Bits = SmallWords<4>;  // one axis's subset

inline bool has(const Box& box, const Axis& a, int v) {
  const auto u = static_cast<std::size_t>(v);
  return ((box[a.offset + u / 64] >> (u % 64)) & 1u) != 0;
}
inline bool bit(const Bits& bits, int v) {
  const auto u = static_cast<std::size_t>(v);
  return ((bits[u / 64] >> (u % 64)) & 1u) != 0;
}
inline void set_bit(Bits& bits, int v) {
  const auto u = static_cast<std::size_t>(v);
  bits[u / 64] |= std::uint64_t{1} << (u % 64);
}
inline void clear_bit(Bits& bits, std::size_t v) {
  bits[v / 64] &= ~(std::uint64_t{1} << (v % 64));
}

Bits all_values(const Axis& a) {
  Bits out(a.words, 0);
  for (std::size_t v = 0; v < a.values.size(); ++v) out[v / 64] |= std::uint64_t{1} << (v % 64);
  return out;
}
Bits only(const Axis& a, int v) {
  Bits out(a.words, 0);
  set_bit(out, v);
  return out;
}
// The values of `a` that `keep` accepts.
template <class Keep>
Bits values_where(const Axis& a, Keep keep) {
  Bits out(a.words, 0);
  for (std::size_t v = 0; v < a.values.size(); ++v) {
    if (keep(a.values[v])) set_bit(out, static_cast<int>(v));
  }
  return out;
}
std::size_t count_in_box(const Box& box, const Axis& a) {
  std::size_t n = 0;
  for (std::size_t w = 0; w < a.words; ++w) {
    n += static_cast<std::size_t>(std::popcount(box[a.offset + w]));
  }
  return n;
}
std::size_t count_common(const Box& box, const Axis& a, const Bits& bits) {
  std::size_t n = 0;
  for (std::size_t w = 0; w < a.words; ++w) {
    n += static_cast<std::size_t>(std::popcount(box[a.offset + w] & bits[w]));
  }
  return n;
}

// A region: a box given by its constrained axes (every other axis free).
struct Region {
  std::vector<int> axes;
  std::vector<Bits> allowed;

  void restrict(int axis, const Bits& bits) {
    for (std::size_t i = 0; i < axes.size(); ++i) {
      if (axes[i] == axis) {
        for (std::size_t w = 0; w < bits.size(); ++w) allowed[i][w] &= bits[w];
        return;
      }
    }
    axes.push_back(axis);
    allowed.push_back(bits);
  }
  void clear() {
    axes.clear();
    allowed.clear();
  }
};

// The remainder of `box` once `region` is removed: one box per constrained axis
// (the region's subsets on the axes before it, the box's minus the region's on
// it, the box's elsewhere), each pushed if it holds a point.
void subtract(const Box& box, const Region& region, const std::vector<Axis>& axes,
              std::vector<Box>& out) {
  Box prefix = box;
  for (std::size_t i = 0; i < region.axes.size(); ++i) {
    const Axis& a = axes[static_cast<std::size_t>(region.axes[i])];
    const Bits& r = region.allowed[i];
    Box rest = prefix;
    bool rest_empty = true;
    bool inside_empty = true;
    for (std::size_t w = 0; w < a.words; ++w) {
      rest[a.offset + w] = prefix[a.offset + w] & ~r[w];
      prefix[a.offset + w] &= r[w];
      if (rest[a.offset + w] != 0) rest_empty = false;
      if (prefix[a.offset + w] != 0) inside_empty = false;
    }
    if (!rest_empty) out.push_back(std::move(rest));
    if (inside_empty) return;  // the rest of the box lies outside the region
  }
}

constexpr int kNever = std::numeric_limits<int>::max();

// The most steps one abstract check may take (see Hyper::feasible); beyond
// it the check answers "unknown" and the search goes on without it.
constexpr std::size_t kAbstractSteps = 1u << 12;

// How a point's moves may be ordered - which realisation is exact.
enum class Regime : std::uint8_t {
  // Q4's Guide-literal reading (no move once the present has shifted), and
  // activity changed by creations alone, deterministically in their number
  // (count or consecutive activation, Rewinds; T11/T12 reactivation
  // included); castling allowed on optional boards.
  Ordered,
  // Q4's ruled reading (R8, the default: moves after the shift, until
  // submission), otherwise as Ordered - the default rules' regime. Any order
  // J6 allows is valid, so the realisation is one order per creation order
  // and the abstract check's end is the plain moves after the creations.
  FreeOrder,
  // Anything else (Q3's play activation, Q6's deferral, castling on
  // mandatory boards only): every order is searched.
  General,
};

// How many of one point's realisations a step of best-first generation records
// at most (Hyper::step_best_first): it bounds what one step holds. The order
// stays exact (non-increasing, deterministic) and does not depend on it: a
// point the cap stopped is resumed where it stopped (the realisation cursor).
// 32; set_realisations_per_step (t5d/turngen.hpp) lowers it in the tests.
std::atomic<std::size_t> realisations_per_step{32};

// ---- the search -------------------------------------------------------------------------------

class Hyper {
 public:
  explicit Hyper(SearchRun& run)
      : run_(run),
        s0_(run.start),
        rules_(run.start.rules()),
        budget_(run.budget, run.stats, position_bytes(run.start)),
        mover_(run.start.to_move()) {
    borrow_tables();
  }
  ~Hyper() {
    static const double slow = std::getenv("PROTO_LOG") != nullptr ? std::atof(std::getenv("PROTO_LOG")) : 0;
    if (slow > 0 && causes_on_) {
      const double ms = work_s_ * 1e3;
      if (ms >= slow) {
        std::fprintf(stderr, "SLOW %s %.0f ms: nodes %llu boxes %llu judged %llu closed %llu legal %llu | causes %zu of %zu words, axes %zu values %zu | orders %llu nogoods %llu cuts %llu | queue %zu max branches %llu\n",
                     scores_.empty() ? "detector" : "generator", ms, (unsigned long long)run_.stats.nodes, (unsigned long long)my_.boxes, (unsigned long long)my_.judged, (unsigned long long)my_.closed, (unsigned long long)my_.legal,
                     causes_.size(), cause_words_.size(), axes_.size(), moves_.size(), (unsigned long long)my_.orders, (unsigned long long)my_.nogoods, (unsigned long long)my_.cuts, queue_.size(), (unsigned long long)my_.most);
        std::fflush(stderr);
      }
    }
    return_tables();
  }
  struct Mine { std::uint64_t boxes = 0, judged = 0, closed = 0, legal = 0, orders = 0, nogoods = 0, cuts = 0, most = 0; } my_;
  double work_s_ = 0;
  Hyper(const Hyper&) = delete;
  Hyper& operator=(const Hyper&) = delete;

  void search() {
    // A state whose action is over (its obligations met and, under Q4's
    // Guide-literal reading, no move allowed - a search started after the
    // moves of one): its only completion is to stop there.
    if (s0_.obligations_met() && !s0_.may_move()) {
      bool done = budget_.spend();
      if (done) {
        ++run_.stats.actions_tested;
        if (royals_safe(s0_)) done = run_.record(s0_, {});
      }
      run_.stats.exhaustive = done;
      run_.stats.seconds = budget_.seconds();
      return;
    }
    bool stopped = !build();
    if (!stopped && proto_mode()) {
      search_causes();
      return;
    }
    std::vector<Box> stack;
    if (!stopped) stack.push_back(full_box());
    Region region;
    while (!stopped && !stack.empty()) {
      ++proto::counters.boxes;
      if (!budget_.hold(run_.held() + stack.size(), run_.held_bytes())) {
        stopped = true;
        break;
      }
      Box box = std::move(stack.back());
      stack.pop_back();
      if (!propagate(box)) continue;  // no point of it can be an action
      std::vector<int> x;
      if (regime_ != Regime::General) {
        const Feasibility f = feasible(box, abstract_);
        // Its work counts against the budget: a node for the box, and one per
        // step of the check (a step costs a few microseconds at a dozen boards,
        // about what a node of the realisation does).
        proto::counters.abstract_nodes += abstract_.steps;
        if (!budget_.spend_many(1 + abstract_.steps)) {
          stopped = true;
          break;
        }
        if (f == Feasibility::No) {
          ++run_.stats.regions;  // the whole box: no skeleton of it is realisable
          ++run_.stats.unrealisable_boxes;
          continue;
        }
        if (f == Feasibility::Yes) x = from_witness(abstract_);
        if (f == Feasibility::Unknown) ++run_.stats.abstract_gave_up;
      }
      if (x.empty()) x = choose(box);
      region.clear();
      if (!judge(x, box, region)) {
        stopped = true;
        break;
      }
      for (std::size_t i = 0; i < region.axes.size(); ++i) {
        if (!bit(region.allowed[i], x[static_cast<std::size_t>(region.axes[i])])) {
          throw std::logic_error("hypercuboid: a region that does not hold its own point");
        }
      }
      ++run_.stats.regions;
      subtract(box, region, axes_, stack);
    }
    // Exhaustive: every box was searched - no budget stop, no early stop at
    // a legal action (a search for one) or at the cap.
    run_.stats.exhaustive = !stopped && stack.empty();
    run_.stats.seconds = budget_.seconds();
  }

  // -- best-first generation (D2's flat form; t5d/turngen.hpp) --------------------------------
  //
  // The search above with its stack replaced by a queue ordered by each box's
  // bound (the sum of its axes' best scores), and each box's best point judged:
  // the points are judged in non-increasing score. The functions below are
  // new; the depth-first search's own (build, propagate, feasible, judge,
  // subtract) are shared unchanged.

  enum class Step : std::uint8_t { Progress, Done, Stopped };

  // Builds the axes and every value's score (TurnScorer's), and queues the
  // whole space. False if the budget stopped it. Throws std::invalid_argument
  // for a non-finite score.
  bool start_best_first(const TurnScorer& scorer) {
    if (!build()) return false;
    scores_.assign(axes_.size(), {});
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      std::vector<double>& s = scores_[i];
      s.reserve(a.values.size());
      for (const Value& v : a.values) {
        // A Pass leaves the board; any other value is its move, scored on this
        // axis's board (the source's, or - an arrival - the destination's).
        const double score = v.kind == Kind::Pass
                                 ? scorer.leave(a.timeline)
                                 : scorer.move(moves_[static_cast<std::size_t>(v.move)], a.timeline);
        if (!std::isfinite(score)) throw std::invalid_argument("turn generator: a non-finite score");
        s.push_back(score);
      }
    }
    whole_scores_ = std::all_of(scores_.begin(), scores_.end(), [](const std::vector<double>& s) {
      return std::all_of(s.begin(), s.end(), [](double v) { return v == std::floor(v) && std::abs(v) < 1e12; });
    });
    true_scores_.clear();
    if (proto_mode() && proto::options.level && whole_scores_) level_jumps();
    if (proto_mode()) start_causes();
    queue(ranged_box());
    return true;
  }

  // One step: the best box taken, narrowed, and its best point judged (its
  // legal actions recorded in run_ - with scored() their score). Done: nothing
  // is left. Stopped: the budget stopped the search (the box under way queued
  // again, so best_bound() stays an upper bound on what was not emitted).
  Step step_best_first() {
    if (causes_on_) return step_causes();
    ++proto::counters.boxes;
    if (budget_.stopped()) return Step::Stopped;
    if (!pending_ && queue_.empty()) return Step::Done;
    if (!budget_.hold(run_.held() + general_seen_.size() + general_finals_.size(),
                      run_.held_bytes() + queue_bytes())) {
      return Step::Stopped;
    }
    Box box;
    double bound = 0;
    // Fractal (spec 3.3 item 6b): the step's point, region and remainder are the
    // generator's, reused from step to step (a step is not re-entered).
    std::vector<int>& x = step_point_;
    const bool resume = pending_.has_value();
    if (resume) {
      // A point the cap stopped part-way: its bound is still the best (nothing
      // was queued since it was taken), so its judgement goes on at once, from
      // the realisation after the last one visited (the cursor).
      box = std::move(pending_->box);
      bound = pending_->bound;
      x = std::move(pending_->x);
      pending_.reset();
      ++run_.stats.resumed;
    } else {
      std::pop_heap(queue_.begin(), queue_.end(), worse);
      Queued top = std::move(queue_.back());
      queue_.pop_back();
      if (!propagate(top.box)) return Step::Progress;  // no point of it can be an action
      bound = bound_of(top.box);
      // Narrowing lowered the bound below another box's: that one first.
      if (bound < top.bound && !queue_.empty() && bound < queue_.front().bound) {
        queue(std::move(top.box), bound);
        return Step::Progress;
      }
      box = std::move(top.box);
      if (regime_ != Regime::General) {
        const Feasibility f = feasible(box, abstract_);
        proto::counters.abstract_nodes += abstract_.steps;
        if (!budget_.spend_many(1 + abstract_.steps)) {
          queue(std::move(box), bound);
          return Step::Stopped;
        }
        if (f == Feasibility::No) {
          ++run_.stats.regions;  // the whole box: no skeleton of it is realisable
          ++run_.stats.unrealisable_boxes;
          return Step::Progress;
        }
        if (f == Feasibility::Unknown) ++run_.stats.abstract_gave_up;
      }
      best_point(box, x);
    }
    scored_ = score_of(x);
    Region& region = step_region_;
    region.clear();
    // A point's realisations are recorded a few at a time: one creating k
    // timelines has up to k! of them (J9) - 40,320 at k = 8 - every one legal
    // alike, and recording them all at once held them all. Stopped at the cap,
    // the point is kept with its box and bound, and the next step resumes its
    // realisations after the last one visited (realise_*'s cursor): each
    // realisation is walked once, whatever the cap. (Before 2026-10-23's review
    // fixes the point was judged again from its first realisation, so a point
    // of n realisations cost about n^2 / 64 of them.)
    run_.cap = run_.found() + realisations_per_step.load(std::memory_order_relaxed);
    run_.reached_cap = false;
    if (!judge(x, box, region, resume)) {
      if (budget_.stopped()) {
        queue(std::move(box), bound);
        return Step::Stopped;
      }
      if (!run_.reached_cap) throw std::logic_error("hypercuboid: a judgement stopped by neither the cap nor the budget");
      run_.reached_cap = false;
      pending_ = Pending{bound, std::move(box), std::move(x)};
      return Step::Progress;
    }
    for (std::size_t i = 0; i < region.axes.size(); ++i) {
      if (!bit(region.allowed[i], x[static_cast<std::size_t>(region.axes[i])])) {
        throw std::logic_error("hypercuboid: a region that does not hold its own point");
      }
    }
    ++run_.stats.regions;
    std::vector<Box>& rest = step_rest_;
    rest.clear();
    subtract(box, region, axes_, rest);
    for (Box& r : rest) {
      const double bb = bound_of(r);
      queue(std::move(r), bb);
    }
    return Step::Progress;
  }

  // The score of the point judged last.
  double scored() const noexcept { return scored_; }
  // The best bound queued or pending (-infinity: none; +infinity: the budget
  // stopped the search before its boxes were queued - nothing is known).
  double best_bound() const noexcept {
    if (queue_.empty() && !pending_) {
      return budget_.stopped() ? std::numeric_limits<double>::infinity() : -std::numeric_limits<double>::infinity();
    }
    double b = queue_.empty() ? -std::numeric_limits<double>::infinity() : queue_.front().bound;
    if (pending_) b = std::max(b, pending_->bound);
    return b;
  }
  bool stopped() const noexcept { return budget_.stopped(); }
  std::size_t queued() const noexcept { return queue_.size(); }
  // The queue's memory, and the tables', estimated.
  std::size_t queue_bytes() const noexcept {
    return queue_.capacity() * (sizeof(Queued) + words_ * 8 + 32) +
           (pending_ ? sizeof(Pending) + words_ * 8 + axes_.size() * sizeof(int) + resume_.capacity() * 4 : 0);
  }
  std::size_t table_bytes() const noexcept {
    std::size_t b = moves_.capacity() * sizeof(Move);
    for (const Axis& a : axes_) b += a.values.capacity() * sizeof(Value) + sizeof(Axis);
    for (const std::vector<double>& s : scores_) b += s.capacity() * sizeof(double) + 32;
    return b;
  }

 private:
  struct Queued {
    double bound = 0;
    std::uint64_t order = 0;  // the queueing order: ties go to the box queued last
    Box box;
  };
  // A point whose judgement the cap stopped, with its box and bound.
  struct Pending {
    double bound = 0;
    Box box;
    std::vector<int> x;
  };

  // The heap's order: a box is worse than another with a higher bound, or an
  // equal bound queued EARLIER - among equal bounds the newest box first, so
  // that ties are searched depth-first as the detector searches (taken
  // breadth-first, a position whose best scores tie across many boards split
  // into exponentially many equal boxes before any was finished).
  static bool worse(const Queued& a, const Queued& b) noexcept {
    if (a.bound != b.bound) return a.bound < b.bound;
    return a.order < b.order;
  }

  void queue(Box box, double bound) {
    queue_.push_back(Queued{bound, next_order_++, std::move(box)});
    std::push_heap(queue_.begin(), queue_.end(), worse);
  }
  void queue(Box box) {
    const double b = bound_of(box);
    queue(std::move(box), b);
  }

  // The sum, axis by axis in order, of the best score each axis has left in
  // the box: no point of the box scores more.
  double bound_of(const Box& box) const {
    double sum = 0;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      double best = -std::numeric_limits<double>::infinity();
      for (std::size_t v = 0; v < a.values.size(); ++v) {
        if (has(box, a, static_cast<int>(v))) best = std::max(best, scores_[i][v]);
      }
      sum += best;
    }
    return sum;
  }

  // Each axis's best value in the box (the lowest of equal ones): its score is
  // bound_of(box).
  void best_point(const Box& box, std::vector<int>& x) const {
    x.assign(axes_.size(), -1);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      for (std::size_t v = 0; v < a.values.size(); ++v) {
        if (!has(box, a, static_cast<int>(v))) continue;
        if (x[i] < 0 || scores_[i][v] > scores_[i][static_cast<std::size_t>(x[i])]) x[i] = static_cast<int>(v);
      }
    }
  }

  double score_of(const std::vector<int>& x) const {
    double sum = 0;
    for (std::size_t i = 0; i < axes_.size(); ++i) sum += scores_[i][static_cast<std::size_t>(x[i])];
    return sum;
  }

 private:
  // -- set-up --------------------------------------------------------------------------------

  // The axes, their values and the successors' changes. False if the budget
  // stopped it.
  bool build() {
    const Multiverse& mv = s0_.multiverse();
    min_timeline_ = mv.min_timeline();
    max_timeline_ = mv.max_timeline();
    present_ = s0_.present();
    axis_of_.assign(static_cast<std::size_t>(max_timeline_ - min_timeline_ + 1), -1);
    for (const TimelineRef& t : mv.timelines()) {
      if (to_move_at(t->last_half_turn()) != mover_) continue;
      Axis a;
      if (!spare_values_.empty()) {  // Fractal (spec 3.3 item 6b): a list kept from an earlier search
        a.values = std::move(spare_values_.back());
        spare_values_.pop_back();
      }
      a.timeline = t->position();
      a.head = t->last_half_turn();
      a.board = t->head().get();
      a.required = s0_.mandatory(a.timeline);
      a.values.push_back(Value{});  // Pass
      axis_of_[static_cast<std::size_t>(a.timeline - min_timeline_)] =
          static_cast<int>(axes_.size());
      axes_.push_back(std::move(a));
    }
    regime_ = regime();
    in_present_ = rules_.mandatory == MandatoryBoards::InPresent;
    for (const Axis& a : axes_) heads_.push_back(a.head);
    std::sort(heads_.begin(), heads_.end());
    heads_.erase(std::unique(heads_.begin(), heads_.end()), heads_.end());
    // T11: the mover's j-th creation reactivates the opponent's j-th
    // earliest-created timeline still inactive - fixed at the turn's start, as
    // the opponent creates nothing during the mover's action.
    const Colour opponent = opposite(mover_);
    for (const int p : s0_.inactive_timelines()) {
      const Timeline* t = mv.timeline(p);
      if (t->creator() == opponent) reactivated_.push_back(t);
    }
    std::sort(reactivated_.begin(), reactivated_.end(), [](const Timeline* a, const Timeline* b) {
      return a->creation_order() < b->creation_order();
    });
    // A reactivation that could itself put the present on the opponent's colour
    // before the present (T12): a reactivated board of the opponent's there, or
    // one of the mover's there that the mover played first.
    for (const Timeline* t : reactivated_) {
      const int h = t->last_half_turn();
      if ((to_move_at(h) == opponent && h < present_) ||
          (to_move_at(h) == mover_ && h + 1 < present_)) {
        reactivation_threat_ = true;
      }
    }
    // The abstract check's view of the present (T4): from when each axis's
    // timeline counts for it - the start, the r-th creation (T11), or never -
    // and the earliest counting head among the other timelines (all of the
    // opponent's colour) after r creations. (Outside the general regime no
    // timeline is deferred (Q6), so the active ones are the counting ones.)
    counts_from_.assign(axes_.size(), kNever);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      if (s0_.active(axes_[i].timeline)) counts_from_[i] = 0;
    }
    o_base_.assign(reactivated_.size() + 1, kNever);
    for (const TimelineRef& t : mv.timelines()) {
      if (axis_of(t->position()) >= 0 || !s0_.active(t->position())) continue;
      o_base_[0] = std::min(o_base_[0], t->last_half_turn());
    }
    for (std::size_t r = 0; r < reactivated_.size(); ++r) {
      const int ai = axis_of(reactivated_[r]->position());
      o_base_[r + 1] = o_base_[r];
      if (ai >= 0) {
        counts_from_[static_cast<std::size_t>(ai)] = static_cast<int>(r) + 1;
      } else {
        o_base_[r + 1] = std::min(o_base_[r + 1], reactivated_[r]->last_half_turn());
      }
    }
    // The creations that can be active (T10; Q1): the largest number b such
    // that an action's b-th creation is active.
    if (rules_.activation == ActivationRule::Count) {
      max_last_active_ = mv.created_by(opponent) + credit(opponent) - mv.created_by(mover_) -
                         credit(mover_) + 1;
    } else {
      max_last_active_ = s0_.last_creator() == mover_ ? 0 : 1;
    }
    // The candidate moves, the two activity-dependent restrictions lifted (Q21's
    // castling on optional boards, Q20's landing on an inactive timeline's
    // history): whether a move is really allowed when it is played is the
    // state machine's to say, at realisation.
    RuleOptions relaxed = rules_;
    relaxed.castling_on_optional_boards = true;
    relaxed.inactive_history_is_destination = true;
    // Fractal (spec 3.3 item 7): the candidates are listed in the generator's one move
    // buffer, reserved once - realisation's pseudo-legality test reuses it - and the
    // move table and the axis's values are reserved from the list before they are
    // filled: a move adds at most two of each (a jump, and its J6 twin).
    MoveList& list = scratch_;
    list.reserve(kReservedMoves);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      list.clear();
      append_moves_of(mv, relaxed, mover_, axes_[i].timeline, list, s0_.inactive_timelines());
      moves_.reserve(moves_.size() + 2 * list.size());
      axes_[i].values.reserve(axes_[i].values.size() + 2 * list.size());
      for (const Move& m : list) {
        if (!add_move(static_cast<int>(i), m)) return false;
      }
    }
    std::size_t words = 0;
    for (Axis& a : axes_) {
      a.offset = words;
      a.words = (a.values.size() + 63) / 64;
      words += a.words;
    }
    words_ = words;
    return true;
  }

  Regime regime() const {
    if (rules_.play_activates || rules_.reactivation != Reactivation::Rewinds ||
        !rules_.castling_on_optional_boards) {
      return Regime::General;
    }
    return rules_.moves_after_shift ? Regime::FreeOrder : Regime::Ordered;
  }

  // Q2's credit (T10), as the state applies it.
  int credit(Colour c) const {
    return rules_.initial_credit == InitialTimelineCredit::MinusZeroToBlack &&
                   s0_.multiverse().even() && c == Colour::Black
               ? 1
               : 0;
  }

  int axis_of(int timeline) const {
    if (timeline < min_timeline_ || timeline > max_timeline_) return -1;
    return axis_of_[static_cast<std::size_t>(timeline - min_timeline_)];
  }

  // Where a created board at half-turn c lies among the boards of the mover's
  // that can count for the present - every axis's head (a reactivated one's
  // included): the number of them before it. That is all of c the state
  // machine reads: the present is the earliest counting head (T4), on the
  // mover's colour while a head of the mover's precedes every counting one of
  // the opponent's (T5, T8). Under Q5's alternative the obligations do not
  // read the present at all (0).
  int threshold_class(int c) const {
    if (!in_present_) return 0;
    return static_cast<int>(std::lower_bound(heads_.begin(), heads_.end(), c) - heads_.begin());
  }

  // The changes a move makes to an axis's playable board `head`: of the squares
  // it edits (move_edits.hpp: what GameState::apply puts on the board's
  // successor), ascending, those it leaves holding another piece.
  static void set_changes(Value& v, const Board& head, const SquareEdit* edits, std::size_t count) {
    v.changes = 0;
    for (std::size_t i = 0; i < count; ++i) {
      if (head.at(edits[i].square) == edits[i].piece) continue;
      if (v.changes == kMaxChanges) throw std::logic_error("hypercuboid: a move changes too much");
      v.squares[v.changes] = edits[i].square;
      v.pieces[v.changes] = edits[i].piece;
      ++v.changes;
    }
  }

  // A branching move's flag (see Value): its creation's board lies at the
  // half-turn after its destination. Only a creation with its board before
  // the present can rewind it (T8) - and an active one (T10) - unless a
  // reactivation can (T12).
  void set_branch_flags(Value& v, const Move& m) const {
    const int c = m.to_half_turn + 1;
    v.rewind_capable = reactivation_threat_ || (max_last_active_ >= 1 && c < present_);
  }

  bool add_move(int i, const Move& m) {
    Axis& a = axes_[static_cast<std::size_t>(i)];
    const int index = static_cast<int>(moves_.size());
    moves_.push_back(m);
    if (m.branching()) {
      // Plays its source alone (J5): the source loses the piece.
      Value v;
      v.kind = Kind::Branch;
      v.move = index;
      set_branch_flags(v, m);
      v.changes = 1;
      v.squares[0] = static_cast<std::int8_t>(m.from_square);
      v.pieces[0] = Piece{};
      a.values.push_back(v);
      return true;
    }
    // A move within the board, or a jump onto another axis's board: the boards
    // it leaves, as the state machine would build them at the turn's start
    // (read from its edits; until Fractal's change the move was applied to a
    // copy of the turn's start for them - a node of the budget then as now).
    if (!budget_.spend()) return false;
    const MoveEdits edits = move_edits(m, *a.board, rules_);
    if (m.physical()) {
      Value v;
      v.kind = Kind::Physical;
      v.move = index;
      v.castle = m.castle();
      set_changes(v, *a.board, edits.source.data(), edits.source_count);
      a.values.push_back(v);
      return true;
    }
    const int j = axis_of(m.to_timeline);
    if (j < 0) throw std::logic_error("hypercuboid: a jump onto a board that is no axis");
    Axis& b = axes_[static_cast<std::size_t>(j)];
    Value depart;
    depart.kind = Kind::Depart;
    depart.move = index;
    depart.partner = j;
    depart.partner_value = static_cast<int>(b.values.size());
    set_changes(depart, *a.board, edits.source.data(), edits.source_count);
    Value arrive;
    arrive.kind = Kind::Arrive;
    arrive.move = index;
    arrive.partner = i;
    arrive.partner_value = static_cast<int>(a.values.size());
    // J4: the destination board's successor holds the arriving piece.
    const SquareEdit arrival{m.to_square, edits.placed};
    set_changes(arrive, *b.board, &arrival, 1);
    a.values.push_back(depart);
    b.values.push_back(arrive);
    // J6: the same jump, made after axis j's board was played, lands on a
    // history board and branches. Its source loses the piece, as before.
    Move twin = m;
    twin.flags = static_cast<std::uint8_t>(twin.flags | Move::kBranching);
    Value branch = depart;
    branch.kind = Kind::Branch;
    branch.move = static_cast<int>(moves_.size());
    branch.partner = j;
    branch.partner_value = -1;
    set_branch_flags(branch, twin);
    moves_.push_back(twin);
    a.values.push_back(branch);
    return true;
  }

  Box full_box() const {
    Box box(words_, 0);
    for (const Axis& a : axes_) {
      const Bits all = all_values(a);
      for (std::size_t w = 0; w < a.words; ++w) box[a.offset + w] = all[w];
    }
    return box;
  }

  // -- narrowing a box ------------------------------------------------------------------------

  static bool only_pass(const Box& box, const Axis& a) {
    if (!has(box, a, 0)) return false;
    for (std::size_t w = 0; w < a.words; ++w) {
      const std::uint64_t rest = w == 0 ? box[a.offset] & ~std::uint64_t{1} : box[a.offset + w];
      if (rest != 0) return false;
    }
    return true;
  }
  static void drop(Box& box, const Axis& a, std::size_t v) {
    box[a.offset + v / 64] &= ~(std::uint64_t{1} << (v % 64));
  }

  // Removes from `box` the values no valid point of it can take, until none is
  // left to remove; false if the box then holds no point that could be an
  // action. Each removal is a region of the design's kinds: a jump's half
  // whose other half is gone (inconsistent), a J6 branch whose board can no
  // longer be played, and - unless the general regime - Pass on a mandatory
  // board when no value left could shift the present without it (T5, T8, T12;
  // under Q5's alternative, Pass on any active board).
  bool propagate(Box& box) const {
    const std::size_t k = axes_.size();
    for (bool changed = true; changed;) {
      changed = false;
      for (std::size_t i = 0; i < k; ++i) {
        const Axis& a = axes_[i];
        for (std::size_t v = 1; v < a.values.size(); ++v) {
          if (!has(box, a, static_cast<int>(v))) continue;
          const Value& val = a.values[v];
          bool gone = false;
          if (val.kind == Kind::Depart || val.kind == Kind::Arrive) {
            gone = !has(box, axes_[static_cast<std::size_t>(val.partner)], val.partner_value);
          } else if (val.kind == Kind::Branch && val.partner >= 0) {
            gone = only_pass(box, axes_[static_cast<std::size_t>(val.partner)]);
          }
          if (gone) {
            drop(box, a, v);
            changed = true;
          }
        }
      }
      if (regime_ != Regime::General) {
        bool rewind = false;
        if (in_present_) {
          for (std::size_t i = 0; i < k && !rewind; ++i) {
            const Axis& a = axes_[i];
            for (std::size_t v = 1; v < a.values.size() && !rewind; ++v) {
              rewind = a.values[v].rewind_capable && has(box, a, static_cast<int>(v));
            }
          }
        }
        if (!rewind) {
          for (std::size_t i = 0; i < k; ++i) {
            const Axis& a = axes_[i];
            if (!a.required || !has(box, a, 0)) continue;
            drop(box, a, 0);
            changed = true;
          }
        }
      }
      for (std::size_t i = 0; i < k; ++i) {
        if (count_in_box(box, axes_[i]) == 0) return false;
      }
    }
    return true;
  }

  // -- choosing a point -------------------------------------------------------------------------

  // A point of `box`, consistent where the box allows: the halves of a jump
  // together, a J6 branch's board played. Required boards are played if they
  // can be, optional ones left (fewer moves, fewer ways to fail).
  std::vector<int> choose(const Box& box) const {
    const std::size_t k = axes_.size();
    std::vector<int> x(k, -1);
    std::vector<int> forced(k, -1);
    std::vector<char> must_play(k, 0);
    for (std::size_t i = 0; i < k; ++i) {
      const Axis& a = axes_[i];
      if (forced[i] >= 0 && has(box, a, forced[i])) {
        x[i] = forced[i];
        continue;
      }
      const auto fits = [&](int v) {
        if (!has(box, a, v)) return false;
        const Value& val = a.values[static_cast<std::size_t>(v)];
        switch (val.kind) {
          case Kind::Pass:
            return must_play[i] == 0;
          case Kind::Depart:
          case Kind::Arrive: {
            const auto j = static_cast<std::size_t>(val.partner);
            if (j < i) return x[j] == val.partner_value;
            return forced[j] < 0 && has(box, axes_[j], val.partner_value);
          }
          case Kind::Branch:
            if (val.partner >= 0 && static_cast<std::size_t>(val.partner) < i) {
              return x[static_cast<std::size_t>(val.partner)] != 0;
            }
            return true;
          case Kind::Physical:
            return true;
        }
        return true;
      };
      const int n = static_cast<int>(a.values.size());
      int pick = -1;
      const bool play_first = a.required || must_play[i] != 0;
      if (!play_first && fits(0)) pick = 0;
      for (int v = 1; pick < 0 && v < n; ++v) {
        if (fits(v)) pick = v;
      }
      if (pick < 0 && fits(0)) pick = 0;
      for (int v = 0; pick < 0 && v < n; ++v) {
        if (has(box, a, v)) pick = v;  // nothing fits: an inconsistent point
      }
      x[i] = pick;
      const Value& val = a.values[static_cast<std::size_t>(pick)];
      if ((val.kind == Kind::Depart || val.kind == Kind::Arrive) &&
          static_cast<std::size_t>(val.partner) > i) {
        forced[static_cast<std::size_t>(val.partner)] = val.partner_value;
      }
      if (val.kind == Kind::Branch && val.partner >= 0 && static_cast<std::size_t>(val.partner) > i) {
        must_play[static_cast<std::size_t>(val.partner)] = 1;
      }
    }
    return x;
  }

  // -- the abstract check: can any point of a box be realised? ------------------------------------
  //
  // Under the Ordered and FreeOrder regimes whether a point is realisable
  // depends only on its SKELETON: which axes it passes, which it plays with a
  // move that creates no timeline (a plain move), and of each branch its J6
  // target and threshold class (unrealised_region's (e) gives the reasons).
  // feasible() searches the skeletons a box allows, creation by creation, in
  // the normal form the realisation uses - plain moves as late as J6 allows:
  // after every creation (one of them last), or all just before the last
  // creation - reading only the counting heads (T4, T5, T8, T10-T12). It
  // over-approximates: it ignores Q20's activity test, and takes each plain
  // move as playing one board (exact for jumps, the README shows). So "no
  // skeleton" proves the box holds no action, and a skeleton found guides the
  // choice of the point judged.

  enum class Feasibility : std::uint8_t { No, Yes, Unknown };

  struct Assign {
    int axis;
    int value;  // -1: a plain move, chosen when the point is built
  };

  struct Abstract {
    std::vector<char> pass_ok, plain_ok;
    std::vector<int> physical;                            // a Physical value in the box, or -1
    std::vector<std::vector<std::pair<int, int>>> jumps;  // (value, other axis), one per other axis
    std::vector<std::vector<int>> kinds;                  // branch values, one per (target, class)
    std::unordered_set<std::string> failed;               // states searched without success
    // Fractal (spec 3.3 item 6b): scratch kept from check to check. The step's
    // options and memo key are per depth of the recursion. Each depth plays one more
    // axis, so there are at most as many depths as axes plus one; feasible() sizes
    // the lists to that before the recursion starts, so that no step resizes them
    // under a shallower one that holds a reference.
    std::vector<std::pair<int, int>> seen;
    std::vector<int> must, order;
    std::vector<std::vector<std::vector<Assign>>> options_at;
    std::vector<std::size_t> option_count_at;
    std::vector<std::string> key_at;
    std::size_t steps = 0;
    bool unknown = false;
    std::vector<Assign> witness;
  };

  int o_base(int k) const {
    return o_base_[std::min(static_cast<std::size_t>(k), o_base_.size() - 1)];
  }

  // Whether the obligations are met (T5, Q5) with the axes in `played`
  // played, after k creations whose earliest active new board is minc.
  bool met(const Bits& played, int k, int minc) const {
    int min_m = kNever;
    int min_o = std::min(o_base(k), minc);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      if (counts_from_[i] > k) continue;
      if (bit(played, static_cast<int>(i))) {
        min_o = std::min(min_o, axes_[i].head + 1);
      } else {
        min_m = std::min(min_m, axes_[i].head);
      }
    }
    if (!in_present_) return min_m == kNever;  // Q5: every counting board of the mover's played
    return min_o < min_m;                       // T5: the present on the opponent's colour
  }

  Feasibility feasible(const Box& box, Abstract& ab) const {
    const std::size_t k = axes_.size();
    ab.pass_ok.assign(k, 0);
    ab.plain_ok.assign(k, 0);
    ab.physical.assign(k, -1);
    ab.jumps.assign(k, {});
    ab.kinds.assign(k, {});
    ab.failed.clear();
    ab.steps = 0;
    ab.unknown = false;
    ab.witness.clear();
    std::vector<std::pair<int, int>>& seen = ab.seen;  // (target, class) of the branches kept
    for (std::size_t i = 0; i < k; ++i) {
      const Axis& a = axes_[i];
      seen.clear();
      for (std::size_t v = 0; v < a.values.size(); ++v) {
        if (!has(box, a, static_cast<int>(v))) continue;
        const Value& w = a.values[v];
        switch (w.kind) {
          case Kind::Pass: ab.pass_ok[i] = 1; break;
          case Kind::Physical:
            ab.plain_ok[i] = 1;
            if (ab.physical[i] < 0) ab.physical[i] = static_cast<int>(v);
            break;
          case Kind::Depart:
          case Kind::Arrive: {
            ab.plain_ok[i] = 1;
            auto& js = ab.jumps[i];
            if (std::none_of(js.begin(), js.end(), [&](const auto& j) { return j.second == w.partner; })) {
              js.emplace_back(static_cast<int>(v), w.partner);
            }
            break;
          }
          case Kind::Branch: {
            const std::pair<int, int> key{
                w.partner, threshold_class(moves_[static_cast<std::size_t>(w.move)].to_half_turn + 1)};
            if (std::find(seen.begin(), seen.end(), key) == seen.end()) {
              seen.push_back(key);
              ab.kinds[i].push_back(static_cast<int>(v));
            }
            break;
          }
        }
      }
    }
    if (ab.options_at.size() < k + 1) {
      ab.options_at.resize(k + 1);
      ab.option_count_at.resize(k + 1, 0);
      ab.key_at.resize(k + 1);
    }
    Bits played((k + 63) / 64, 0);
    if (abstract_step(ab, played, 0, kNever)) return Feasibility::Yes;
    return ab.unknown ? Feasibility::Unknown : Feasibility::No;
  }

  // From a state the action can go on from (Ordered: obligations unmet):
  // whether some skeleton of the box completes it. On success, ab.witness
  // holds the skeleton's moves.
  bool abstract_step(Abstract& ab, const Bits& played, int k, int minc) const {
    if (++ab.steps > kAbstractSteps) {
      ab.unknown = true;
      return false;
    }
    if (abstract_end(ab, played, k, minc)) return true;
    const bool ordered = regime_ == Regime::Ordered;
    const auto depth = static_cast<std::size_t>(k);
    if (depth >= ab.options_at.size()) throw std::logic_error("hypercuboid: an abstract step deeper than the axes");
    std::vector<std::vector<Assign>>& options = ab.options_at[depth];
    std::size_t& option_count = ab.option_count_at[depth];
    // The i-th option, emptied, made if there was none: the list keeps its vectors.
    const auto next_option = [&]() -> std::vector<Assign>& {
      if (options.size() <= option_count) options.emplace_back();
      std::vector<Assign>& o = options[option_count++];
      o.clear();
      return o;
    };
    for (std::size_t a = 0; a < axes_.size(); ++a) {
      if (bit(played, static_cast<int>(a))) continue;
      for (const int v : ab.kinds[a]) {
        const Value& bv = axes_[a].values[static_cast<std::size_t>(v)];
        const int c = moves_[static_cast<std::size_t>(bv.move)].to_half_turn + 1;
        // J6: the board it lands on played first - by an earlier move, or by
        // a plain move made just before it (one board, or a jump's two).
        option_count = 0;
        if (bv.partner < 0 || bit(played, bv.partner)) {
          next_option();
        } else {
          const auto p = static_cast<std::size_t>(bv.partner);
          if (ab.physical[p] >= 0) next_option().push_back({bv.partner, ab.physical[p]});
          for (const auto& [jv, q] : ab.jumps[p]) {
            if (bit(played, q) || q == static_cast<int>(a)) continue;
            std::vector<Assign>& o = next_option();
            o.push_back({bv.partner, jv});
            o.push_back({q, axes_[p].values[static_cast<std::size_t>(jv)].partner_value});
          }
        }
        for (std::size_t oi = 0; oi < option_count; ++oi) {
          const std::vector<Assign>& early = options[oi];
          Bits before = played;
          for (const Assign& e : early) set_bit(before, e.axis);
          if (ordered && !early.empty() && met(before, k, minc)) continue;
          const int next_minc = k + 1 <= max_last_active_ ? std::min(minc, c) : minc;
          if (ordered && abstract_last(ab, before, k, minc, static_cast<int>(a), next_minc)) {
            ab.witness.insert(ab.witness.end(), early.begin(), early.end());
            ab.witness.push_back({static_cast<int>(a), v});
            return true;
          }
          Bits after = before;
          set_bit(after, static_cast<int>(a));
          if (ordered && met(after, k + 1, next_minc)) continue;  // the action ended: abstract_last's case
          std::string& key = ab.key_at[depth];
          key.assign(reinterpret_cast<const char*>(after.data()), after.size() * sizeof(std::uint64_t));
          key.append(reinterpret_cast<const char*>(&next_minc), sizeof next_minc);
          const int k1 = k + 1;
          key.append(reinterpret_cast<const char*>(&k1), sizeof k1);
          if (ab.failed.count(key) != 0) continue;
          if (abstract_step(ab, after, k + 1, next_minc)) {
            ab.witness.insert(ab.witness.end(), early.begin(), early.end());
            ab.witness.push_back({static_cast<int>(a), v});
            return true;
          }
          if (ab.unknown) return false;
          ab.failed.insert(key);
        }
      }
    }
    return false;
  }

  // The end after the creations (Ordered: plain moves after them, one last).
  bool abstract_end(Abstract& ab, const Bits& played, int k, int minc) const {
    const std::size_t n = axes_.size();
    Bits forced = played;  // with the boards that cannot be passed
    Bits most = played;    // with every board a plain move can play
    std::vector<int>& must = ab.must;
    must.clear();
    for (std::size_t i = 0; i < n; ++i) {
      if (bit(played, static_cast<int>(i))) continue;
      if (ab.pass_ok[i] == 0) {
        if (ab.plain_ok[i] == 0) return false;
        set_bit(forced, static_cast<int>(i));
        must.push_back(static_cast<int>(i));
      }
      if (ab.plain_ok[i] != 0) set_bit(most, static_cast<int>(i));
    }
    if (!met(most, k, minc)) return false;
    const auto plains = [&](const Bits& set) {
      for (std::size_t i = 0; i < n; ++i) {
        if (bit(set, static_cast<int>(i)) && !bit(played, static_cast<int>(i))) {
          ab.witness.push_back({static_cast<int>(i), -1});
        }
      }
    };
    if (regime_ == Regime::FreeOrder) {
      plains(most);
      return true;
    }
    if (!met(forced, k, minc)) {
      // Add boards, the counting ones earliest first, until the obligations
      // are met: the one that met them is the last move.
      std::vector<int>& order = ab.order;
      order.clear();
      for (std::size_t i = 0; i < n; ++i) {
        if (bit(most, static_cast<int>(i)) && !bit(forced, static_cast<int>(i)) &&
            counts_from_[i] <= k) {
          order.push_back(static_cast<int>(i));
        }
      }
      std::sort(order.begin(), order.end(), [&](int x, int y) {
        return axes_[static_cast<std::size_t>(x)].head < axes_[static_cast<std::size_t>(y)].head;
      });
      Bits set = forced;
      for (const int i : order) {
        set_bit(set, i);
        if (met(set, k, minc)) break;
      }
      plains(set);
      return true;
    }
    for (const int u : must) {
      Bits set = forced;
      clear_bit(set, static_cast<std::size_t>(u));
      if (!met(set, k, minc)) {
        plains(forced);
        return true;
      }
    }
    return false;
  }

  // Ordered: whether the next creation, by axis a (the earliest active new
  // board then next_minc), can be the action's last move, every plain move
  // made before it. Of the sets of plain moves after which the obligations
  // are still unmet, every one lies within one of the sets S_z below (z an
  // unplayed counting board of the mover's that keeps them unmet), and
  // meeting them afterwards only gets easier with more boards played.
  bool abstract_last(Abstract& ab, const Bits& before, int k, int minc, int a, int next_minc) const {
    const std::size_t n = axes_.size();
    Bits most((n + 63) / 64, 0);
    std::vector<int>& must = ab.must;
    must.clear();
    for (std::size_t i = 0; i < n; ++i) {
      if (bit(before, static_cast<int>(i)) || static_cast<int>(i) == a) continue;
      if (ab.pass_ok[i] == 0) {
        if (ab.plain_ok[i] == 0) return false;
        must.push_back(static_cast<int>(i));
      }
      if (ab.plain_ok[i] != 0) set_bit(most, static_cast<int>(i));
    }
    for (std::size_t z = 0; z < n; ++z) {
      if (bit(before, static_cast<int>(z)) || counts_from_[z] > k) continue;
      if (static_cast<int>(z) != a && ab.pass_ok[z] == 0) continue;  // must be played
      Bits set = most;
      clear_bit(set, z);
      if (in_present_) {
        for (std::size_t i = 0; i < n; ++i) {
          if (counts_from_[i] <= k && axes_[i].head < axes_[z].head) clear_bit(set, i);
        }
      }
      if (std::any_of(must.begin(), must.end(), [&](int i) { return !bit(set, i); })) continue;
      Bits all = before;
      for (std::size_t w = 0; w < all.size(); ++w) all[w] |= set[w];
      if (met(all, k, minc)) continue;
      set_bit(all, a);
      if (!met(all, k + 1, next_minc)) continue;
      for (std::size_t i = 0; i < n; ++i) {
        if (bit(set, static_cast<int>(i))) ab.witness.push_back({static_cast<int>(i), -1});
      }
      return true;
    }
    return false;
  }

  // The point of the box the witness describes: its branches and early
  // moves as given, a plain move on each of its other played boards (a
  // physical one, else a jump between two of them), Pass elsewhere. Empty if
  // the box has no such point (the check's over-approximation).
  std::vector<int> from_witness(const Abstract& ab) const {
    const std::size_t k = axes_.size();
    std::vector<int> x(k, 0);
    std::vector<char> plain(k, 0);
    for (const Assign& s : ab.witness) {
      if (s.value >= 0) {
        x[static_cast<std::size_t>(s.axis)] = s.value;
      } else {
        plain[static_cast<std::size_t>(s.axis)] = 1;
      }
    }
    for (std::size_t i = 0; i < k; ++i) {
      if (plain[i] == 0 || x[i] != 0) continue;
      if (ab.physical[i] >= 0) {
        x[i] = ab.physical[i];
        continue;
      }
      bool done = false;
      for (const auto& [v, q] : ab.jumps[i]) {
        const auto j = static_cast<std::size_t>(q);
        if (plain[j] == 0 || x[j] != 0) continue;
        x[i] = v;
        x[j] = axes_[i].values[static_cast<std::size_t>(v)].partner_value;
        done = true;
        break;
      }
      if (!done) return {};
    }
    return x;
  }

  // -- judging a point ----------------------------------------------------------------------------

  const Value& value_of(const std::vector<int>& x, std::size_t i) const {
    return axes_[i].values[static_cast<std::size_t>(x[i])];
  }

  void single_point(const std::vector<int>& x, Region& region) const {
    region.clear();
    for (std::size_t i = 0; i < axes_.size(); ++i) region.restrict(static_cast<int>(i), only(axes_[i], x[i]));
  }

  // The share of `box` a region removes (the log of a product of fractions).
  double share(const Box& box, const Region& r) const {
    double s = 0;
    for (std::size_t i = 0; i < r.axes.size(); ++i) {
      const Axis& a = axes_[static_cast<std::size_t>(r.axes[i])];
      const auto in_box = static_cast<double>(count_in_box(box, a));
      const auto common = static_cast<double>(count_common(box, a, r.allowed[i]));
      s += std::log(common / in_box);
    }
    return s;
  }

  // Judges x and sets `region` (it holds x and no legal action). False: stop
  // the search (the budget, or the cap reached - a search for one stops at
  // its first legal action).
  //
  // `resume` (best-first generation only): x's judgement was stopped by the
  // cap after recording a legal action; it goes on from the realisation after
  // the last one visited (resume_), x's legality known.
  bool judge(const std::vector<int>& x, const Box& box, Region& region, bool resume = false) {
    if (!resume) ++run_.stats.points;
    const std::size_t k = axes_.size();
    {
      std::size_t n = 0;
      for (std::size_t i = 0; i < k; ++i) n += value_of(x, i).kind == Kind::Branch ? 1 : 0;
      proto::counters.branches += n;
      std::size_t passed = 0;
      for (std::size_t i = 0; i < k; ++i) passed += (axes_[i].required && x[i] == 0) ? 1 : 0;
      if (passed > 0) ++proto::counters.points_passing;
      std::size_t chained = 0;
      for (std::size_t i = 0; i < k; ++i) {
        const Value& v = value_of(x, i);
        if (v.kind == Kind::Branch && v.partner >= 0 && value_of(x, static_cast<std::size_t>(v.partner)).kind == Kind::Branch) ++chained;
      }
      proto::counters.chained += chained;
      proto::counters.most_branches = std::max<std::uint64_t>(proto::counters.most_branches, n);
      my_.most = std::max<std::uint64_t>(my_.most, n);
      ++proto::counters.points;
    }
    // (1) Consistency: a jump's halves together.
    for (std::size_t i = 0; i < k; ++i) {
      const Value& v = value_of(x, i);
      if (v.kind != Kind::Depart && v.kind != Kind::Arrive) continue;
      const auto j = static_cast<std::size_t>(v.partner);
      if (x[j] == v.partner_value) continue;
      region.restrict(static_cast<int>(i), only(axes_[i], x[i]));
      Bits others = all_values(axes_[j]);
      clear_bit(others, static_cast<std::size_t>(v.partner_value));
      region.restrict(static_cast<int>(j), others);
      return true;
    }
    // (2) J6: a branch onto another axis's board needs that board played.
    for (std::size_t i = 0; i < k; ++i) {
      const Value& v = value_of(x, i);
      if (v.kind != Kind::Branch || v.partner < 0) continue;
      const auto j = static_cast<std::size_t>(v.partner);
      if (x[j] != 0) continue;
      region.restrict(static_cast<int>(i), only(axes_[i], x[i]));
      region.restrict(static_cast<int>(j), only(axes_[j], 0));
      return true;
    }
    // (2b) J6 in a cycle: branches each needing the next one's board played
    // first - no order plays them. Every combination of such branches around
    // the same cycle of boards fails alike.
    if (j6_cycle_region(x, region)) return true;
    if (orders_mode() && !resume && !ranged()) {
      if (!order_possible(x, box, region)) {
        ++proto::counters.closed;
        ++run_.stats.unrealised;
        if (causes_on_) learn(region);
        return true;
      }
    }
    nogoods_.clear();
    nogood_plain_.clear();
    slot_new_ = 0;
    slot_cut_ = false;
    if (slots_on() && !resume) known_slots();
    // (3) Realisation and royal safety (C4).
    bool legal = resume;  // a resumed point recorded a legal action before its cap
    bool stop = false;
    bool eliminated = false;
    bool realised = resume;
    // Where no capture's region holds for every creation order (a capture
    // touching the timelines x creates, when it creates two or more), each
    // order's capture constrains the axes x plays with moves that create no
    // timeline, x's branches and passes kept (order_capture): outside the
    // general regime, and unless Q20's alternative makes a landing depend on
    // activity.
    bool by_order = regime_ != Regime::General && rules_.inactive_history_is_destination;
    Region& order_region = order_region_;
    order_region.clear();
    // Fractal (spec 3.3 item 6d): the realisation is done with final_state when it
    // visits it (reach), so a legal one is moved into the record, not copied. Every
    // other use of it below comes before, or instead of, the move.
    const auto visit = [&](GameState& final_state, const std::vector<Move>& seq) {
      realised = true;
      if (!budget_.spend()) {
        stop = true;
        return false;
      }
      ++run_.stats.actions_tested;
      ++proto::counters.orders;
      if (royals_safe(final_state)) {
        legal = true;
        if (!run_.record(std::move(final_state), seq)) {
          stop = true;
          return false;
        }
        return true;
      }
      if (!legal && !eliminated) {
        if (capture_region(x, box, final_state, seq, region)) {
          eliminated = true;  // every order fails alike: no need to try the others
          return false;
        }
        if (by_order && orders_mode()) by_order = slot_nogoods(x, final_state, order_region);
        else if (by_order) by_order = order_capture(x, box, final_state, order_region);
      }
      return true;
    };
    bool stopped = false;
    trail_.clear();
    seeking_ = resume;
    // By reference, so that the realisation's function object holds a pointer
    // and allocates nothing.
    const Visit visiting = std::ref(visit);
    switch (regime_) {
      case Regime::Ordered: realise_ordered(x, visiting, stopped); break;
      case Regime::FreeOrder:
        if (orders_mode()) realise_slots(x, visiting, stopped);
        else realise_free(x, visiting, stopped);
        break;
      case Regime::General: realise_general(x, visiting, stopped); break;
    }
    const bool lost = seeking_;
    seeking_ = false;
    if (stop || stopped || budget_.stopped()) return false;
    if (lost) throw std::logic_error("hypercuboid: a resumed realisation never reached its cursor");
    // The general regime's tables are the point's: released once it is judged.
    general_seen_ = TaggedPositionSet{};
    general_finals_ = TaggedPositionSet{};
    if (legal) {
      single_point(x, region);
    } else if (realised && !eliminated) {
      // Every order of x was played and left a royal capturable.
      if (by_order && slots_on() && slot_new_ > 0 && !slots_possible(x, region)) {
        ++learned_;  // known now for the whole space: the caller narrows the box and splits it by it
      } else if (by_order) {
        region = order_region;
        if (slots_on() && slot_cut_) slot_conditions(region);  // some orders were not played: why they fail
        keep_skeleton(x, region);
        ++run_.stats.order_regions;
      } else {
        single_point(x, region);
      }
    } else if (!realised && slots_on() && slot_cut_) {
      region.clear();
      slot_conditions(region);
      keep_skeleton(x, region);
    } else if (!realised) {
      ++run_.stats.unrealised;
      unrealised_region(x, box, region);
    }
    if (legal) ++proto::counters.legal;
    if (!realised) ++proto::counters.unrealised;
    if (realised && !legal && !eliminated) ++proto::counters.by_order;
    ++proto::counters.judged;
    if (proto::watch_repeats && !causes_on_ && !legal) note_repeat(region);
    if (!resume && region.axes.size() == k &&
        std::all_of(region.allowed.begin(), region.allowed.end(), [](const Bits& b) {
          std::size_t n = 0;
          for (const std::uint64_t w : b) n += static_cast<std::size_t>(std::popcount(w));
          return n == 1;
        })) {
      ++run_.stats.single_points;
    }
    return true;
  }

  bool j6_cycle_region(const std::vector<int>& x, Region& region) const {
    const std::size_t k = axes_.size();
    for (std::size_t i = 0; i < k; ++i) {
      // No cycle starts on an axis that makes no J6 branch (the walk below
      // would end at once).
      if (value_of(x, i).kind != Kind::Branch || value_of(x, i).partner < 0) continue;
      std::vector<std::size_t> cycle{i};
      std::size_t at = i;
      bool closed = false;
      while (value_of(x, at).kind == Kind::Branch && value_of(x, at).partner >= 0) {
        at = static_cast<std::size_t>(value_of(x, at).partner);
        if (at == i) {
          closed = true;
          break;
        }
        if (std::find(cycle.begin(), cycle.end(), at) != cycle.end()) break;
        cycle.push_back(at);
      }
      if (!closed) continue;
      for (std::size_t c = 0; c < cycle.size(); ++c) {
        const Axis& a = axes_[cycle[c]];
        const int next = static_cast<int>(cycle[(c + 1) % cycle.size()]);
        region.restrict(static_cast<int>(cycle[c]), values_where(a, [&](const Value& v) {
                          return v.kind == Kind::Branch && v.partner == next;
                        }));
      }
      return true;
    }
    return false;
  }

  // The region of a point no order realises - the largest of those that apply:
  //  (e) Ordered and FreeOrder: its skeleton class (see (e) below and
  //      feasible());
  //  (a) every point differing from x only by other physical moves (castling
  //      apart) on the axes where x makes one: such a move plays its own board
  //      alone and no other move reads what it leaves there, so which one is
  //      made changes no order's validity;
  //  (T5) a mandatory board on Pass and no creation that could shift the
  //      present (unless the general regime; under Q5's alternative, an
  //      active board on Pass);
  //  else the single point.
  void unrealised_region(const std::vector<int>& x, const Box& box, Region& out) const {
    const std::size_t k = axes_.size();
    single_point(x, out);
    double best = share(box, out);
    Region r;
    const auto consider = [&]() {
      const double s = share(box, r);
      if (s > best) {
        best = s;
        out = r;
      }
    };
    // (e) Ordered and FreeOrder: whether a point is realisable depends only on
    // which axes are on Pass, which boards its plain moves play (they are made
    // after every creation, or just before the last, unless J6 needs them
    // earlier), and of each branch its J6 target and where its new board lies
    // against the boards of the mover's that can count for the present (the
    // present's, the reactivated ones'): a creation changes the present's
    // colour by those comparisons alone (T4, T8, T12), and its activity by its
    // place in the creation order (T10). So: Pass fixed; each branch axis on
    // the branches of the same target and class (and, under Q20's
    // alternative, destination timeline); each plain axis that no branch of x
    // needs played on any plain value - except where J6 needs it, which keeps
    // its kind of move.
    if (regime_ != Regime::General) {
      const std::vector<char> target = j6_targets(x);
      r.clear();
      for (std::size_t i = 0; i < k; ++i) {
        const Value& v = value_of(x, i);
        const Axis& a = axes_[i];
        const auto plain = [](const Value& w) { return plain_kind(w); };
        if (v.kind == Kind::Branch) {
          const Move& m = moves_[static_cast<std::size_t>(v.move)];
          const int cls = threshold_class(m.to_half_turn + 1);
          r.restrict(static_cast<int>(i), values_where(a, [&](const Value& w) {
                       if (w.kind != Kind::Branch || w.partner != v.partner) return false;
                       const Move& n = moves_[static_cast<std::size_t>(w.move)];
                       if (threshold_class(n.to_half_turn + 1) != cls) return false;
                       return rules_.inactive_history_is_destination || n.to_timeline == m.to_timeline;
                     }));
        } else if (plain(v) && target[i] == 0) {
          r.restrict(static_cast<int>(i), values_where(a, plain));
        } else if (v.kind == Kind::Physical) {
          r.restrict(static_cast<int>(i), values_where(a, [](const Value& w) {
                       return w.kind == Kind::Physical;
                     }));
        } else {
          r.restrict(static_cast<int>(i), only(a, x[i]));
        }
      }
      consider();
    }
    // (a)
    r.clear();
    bool any_physical = false;
    for (std::size_t i = 0; i < k; ++i) {
      const Value& v = value_of(x, i);
      if (v.kind == Kind::Physical && !v.castle) {
        any_physical = true;
        r.restrict(static_cast<int>(i), values_where(axes_[i], [](const Value& w) {
                     return w.kind == Kind::Physical && !w.castle;
                   }));
      } else {
        r.restrict(static_cast<int>(i), only(axes_[i], x[i]));
      }
    }
    if (any_physical) consider();
    std::vector<std::size_t> branch_axes;
    for (std::size_t i = 0; i < k; ++i) {
      if (value_of(x, i).kind == Kind::Branch) branch_axes.push_back(i);
    }
    // Which mandatory axes x leaves on Pass.
    std::vector<std::size_t> passed;
    for (std::size_t i = 0; i < k; ++i) {
      if (axes_[i].required && x[i] == 0) passed.push_back(i);
    }
    // (T5)
    if (regime_ != Regime::General && !passed.empty()) {
      if (!in_present_) {
        r.clear();
        r.restrict(static_cast<int>(passed.front()), only(axes_[passed.front()], 0));
        consider();
      } else if (std::none_of(branch_axes.begin(), branch_axes.end(), [&](std::size_t i) {
                   return value_of(x, i).rewind_capable;
                 })) {
        r.clear();
        r.restrict(static_cast<int>(passed.front()), only(axes_[passed.front()], 0));
        for (std::size_t i = 0; i < k; ++i) {
          const Axis& a = axes_[i];
          const bool any = std::any_of(a.values.begin(), a.values.end(),
                                       [](const Value& w) { return w.rewind_capable; });
          if (any) {
            r.restrict(static_cast<int>(i),
                       values_where(a, [](const Value& w) { return !w.rewind_capable; }));
          }
        }
        consider();
      }
    }
  }

  static bool plain_kind(const Value& w) {
    return w.kind == Kind::Physical || w.kind == Kind::Depart || w.kind == Kind::Arrive;
  }

  // The axes x's branches need played first (J6): their targets, and the
  // other board of a jump that plays one (it is played as early).
  std::vector<char> j6_targets(const std::vector<int>& x) const {
    std::vector<char> target(axes_.size(), 0);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Value& v = value_of(x, i);
      if (v.kind != Kind::Branch || v.partner < 0) continue;
      target[static_cast<std::size_t>(v.partner)] = 1;
      const Value& t = value_of(x, static_cast<std::size_t>(v.partner));
      if ((t.kind == Kind::Depart || t.kind == Kind::Arrive) && t.partner >= 0) {
        target[static_cast<std::size_t>(t.partner)] = 1;
      }
    }
    return target;
  }

  // Restricts `r` to the points with x's skeleton and x's very branches: x's
  // branches and passes kept, every other axis on a move that creates no
  // timeline (a J6 target on its kind of move, as in unrealised_region's
  // (e)). Outside the general regime such a point is played in exactly the
  // orders x is, creating the same boards under the same numbers.
  void keep_skeleton(const std::vector<int>& x, Region& r) const {
    const std::vector<char> target = j6_targets(x);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Value& v = value_of(x, i);
      const Axis& a = axes_[i];
      if (v.kind == Kind::Branch || v.kind == Kind::Pass) {
        r.restrict(static_cast<int>(i), only(a, x[i]));
      } else if (target[i] == 0) {
        r.restrict(static_cast<int>(i), values_where(a, [](const Value& w) { return plain_kind(w); }));
      } else if (v.kind == Kind::Physical) {
        r.restrict(static_cast<int>(i),
                   values_where(a, [](const Value& w) { return w.kind == Kind::Physical; }));
      } else {
        r.restrict(static_cast<int>(i), only(a, x[i]));
      }
    }
  }

  // A capture of a royal in `final_state` - x played in one creation order -
  // as constraints on the axes x plays with moves that create no timeline:
  // the values that leave the capture's pieces in place on their successor
  // boards (as capture_region's). With x's skeleton and branches kept
  // (keep_skeleton), every point that meets them is played in this order with
  // the same new boards, and has the capture. Of the captures, the one that
  // removes most of the box; intersected into `out`. False if none.
  bool order_capture(const std::vector<int>& x, const Box& box, const GameState& final_state,
                     Region& out) const {
    const Multiverse& mv = final_state.multiverse();
    double best = -std::numeric_limits<double>::infinity();
    bool found = false;
    int examined = 0;
    Region r;
    Region chosen;
    for_each_royal_capture(
        mv, rules_, opposite(mover_), final_state.inactive_timelines(), [&](const RoyalCapture& c) {
          if (++examined > 512) return true;
          r.clear();
          const std::vector<CapturePlace> places = capture_places(c);
          for (std::size_t p = 0; p < places.size(); ++p) {
            const CapturePlace& place = places[p];
            // A created board: fixed with x's branches and the order.
            if (place.timeline < min_timeline_ || place.timeline > max_timeline_) continue;
            const int ai = axis_of(place.timeline);
            if (ai < 0) continue;
            const Axis& a = axes_[static_cast<std::size_t>(ai)];
            if (place.half_turn != a.head + 1) continue;
            const int xi = x[static_cast<std::size_t>(ai)];
            if (!plain_kind(a.values[static_cast<std::size_t>(xi)])) continue;  // kept as it is
            const Board* board = mv.board_at(place.timeline, place.half_turn);
            if (board == nullptr || board->at(place.square) != content(a, xi, place.square)) {
              throw std::logic_error("hypercuboid: a successor board differs from its value");
            }
            const bool crossed = p != 0 && p + 1 != places.size();
            const Piece seen = board->at(place.square).as_moved();
            Bits allowed(a.words, 0);
            for (std::size_t v = 0; v < a.values.size(); ++v) {
              if (!plain_kind(a.values[v])) continue;
              const Piece here = content(a, static_cast<int>(v), place.square).as_moved();
              if (crossed ? (here.empty() || here == seen) : here == seen) set_bit(allowed, static_cast<int>(v));
            }
            r.restrict(ai, allowed);
          }
          const double s = share(box, r);
          if (s > best) {
            best = s;
            chosen = r;
            found = true;
          }
          return false;
        });
    if (!found) return false;
    for (std::size_t i = 0; i < chosen.axes.size(); ++i) out.restrict(chosen.axes[i], chosen.allowed[i]);
    return true;
  }

  // -- realisation --------------------------------------------------------------------------------

  // The final state is handed over as the caller's to give away: it is not read after
  // the visit (Fractal, spec 3.3 item 6d).
  using Visit = std::function<bool(GameState&, const std::vector<Move>&)>;

  // THE REALISATION CURSOR (best-first generation). Each realise_* below is a
  // depth-first walk whose choice points loop over their options; trail_
  // holds the option taken at each choice point on the way down. When a visit
  // ends the walk (the cap reached), resume_ keeps the trail at that visit.
  // A resumed walk (seeking_) replays resume_ - each choice point starts its
  // loop at resume_'s option, so the walk goes straight down that path (its
  // moves played again: as many as the realisation has) - passes over the
  // visit at its end, and goes on from there as the stopped walk would have:
  // every realisation is visited once, however often the cap stops the walk.
  // The depth-first detector never resumes (seeking_ stays false): its walks
  // are unchanged.

  // The option a choice point starts its loop at: 0, or on a resumed walk the
  // stopped walk's.
  std::size_t first_choice() const {
    if (!seeking_) return 0;
    if (trail_.size() >= resume_.size()) throw std::logic_error("hypercuboid: a resumed realisation passed its cursor");
    return resume_[trail_.size()];
  }

  // A realisation reached: visited - or, on a resumed walk, the one the
  // stopped walk visited last, passed over (the walk goes on after it).
  // False: the visit ended the walk (its trail kept for a resume).
  bool reach(GameState& s, const std::vector<Move>& seq, const Visit& visit) {
    if (seeking_) return pass_cursor();
    if (visit(s, seq)) return true;
    resume_ = trail_;
    return false;
  }

  // On a resumed walk, the realisation the stopped walk visited last: passed over.
  bool pass_cursor() {
    if (trail_ != resume_) throw std::logic_error("hypercuboid: a resumed realisation left its cursor");
    seeking_ = false;
    return true;
  }

  // Plays move `m` on `s` if the turn rules allow a move now and it is
  // pseudo-legal there, appending it to `seq`. False if not; `stopped` if the
  // budget ran out.
  bool play(GameState& s, const Move& m, std::vector<Move>& seq, bool& stopped) {
    if (!s.may_move() || !is_pseudo_legal(s, m, scratch_)) return false;
    if (!budget_.spend()) {
      stopped = true;
      return false;
    }
    ++proto::counters.plays;
    s.apply(m);
    seq.push_back(m);
    return true;
  }

  // A point's moves: those that create no timeline (in axis order, each with
  // the axes it plays) and its branches.
  // The one or two axes a plain move plays (Fractal, spec 3.3 item 6b: held inline,
  // where each was a std::vector).
  struct PlainAxes {
    std::array<int, 2> axis{};
    std::size_t count = 0;
    const int* begin() const noexcept { return axis.data(); }
    const int* end() const noexcept { return axis.data() + count; }
  };
  struct Plan {
    std::vector<int> plain;              // indices into moves_
    std::vector<PlainAxes> plain_axes;   // the axes each plays
    std::vector<std::size_t> branch_axes;
  };

  // Fills `p` (the generator's, reused from point to point) with x's plan.
  void plan_of(const std::vector<int>& x, Plan& p) const {
    p.plain.clear();
    p.plain_axes.clear();
    p.branch_axes.clear();
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Value& v = value_of(x, i);
      if (v.kind == Kind::Physical) {
        p.plain.push_back(v.move);
        p.plain_axes.push_back(PlainAxes{{static_cast<int>(i), 0}, 1});
      } else if (v.kind == Kind::Depart) {
        p.plain.push_back(v.move);
        p.plain_axes.push_back(PlainAxes{{static_cast<int>(i), v.partner}, 2});
      } else if (v.kind == Kind::Branch) {
        p.branch_axes.push_back(i);
      }
    }
  }

  // Ordered (exact under Regime::Ordered). With the creations' order fixed,
  // whether the obligations are met after some moves depends only on which
  // boards were played and how many creations were made; with that number
  // fixed it can only turn from unmet to met as boards are played. So a move
  // that creates no timeline is best made as late as J6 allows - just before
  // the first branch that needs its board played, else after the last branch
  // (shape B: one of them last), or, when the last branch must be the last
  // move, just before it (shape A). A depth-first search over the creation
  // orders, stopping wherever a move ends the action with moves still to make
  // (Q4's Guide-literal reading), visits each realisable order once.
  void realise_ordered(const std::vector<int>& x, const Visit& visit, bool& stopped) {
    plan_of(x, plan_);
    const Plan& p = plan_;
    std::vector<char>& plain_done = plain_done_;
    plain_done.assign(p.plain.size(), 0);
    std::vector<char>& branch_done = branch_done_;
    branch_done.assign(p.branch_axes.size(), 0);
    std::vector<Move>& seq = seq_;
    seq.clear();
    bool go_on = true;
    ordered_step(x, p, s0_, plain_done, branch_done, p.branch_axes.size(), seq, visit, stopped,
                 go_on);
  }

  // The plain move that plays axis `a`, or -1.
  static int plain_playing(const Plan& p, int a) {
    for (std::size_t q = 0; q < p.plain.size(); ++q) {
      if (std::find(p.plain_axes[q].begin(), p.plain_axes[q].end(), a) != p.plain_axes[q].end()) {
        return static_cast<int>(q);
      }
    }
    return -1;
  }

  // Plays the plain moves not yet made, ascending - all of them, or all but
  // `last` (then `last` after them) - and checks the end: obligations met. On
  // success, visits. Returns whether this shape realised the order.
  bool finish(const Plan& p, const GameState& s, const std::vector<char>& plain_done,
              std::vector<Move>& seq, int last, const Visit& visit, bool& stopped, bool& go_on) {
    GameState t = s;
    const std::size_t mark = seq.size();
    bool ok = true;
    for (std::size_t q = 0; q < p.plain.size() && ok; ++q) {
      if (plain_done[q] != 0 || static_cast<int>(q) == last) continue;
      ok = play(t, moves_[static_cast<std::size_t>(p.plain[q])], seq, stopped);
    }
    if (ok && last >= 0) ok = play(t, moves_[static_cast<std::size_t>(p.plain[static_cast<std::size_t>(last)])], seq, stopped);
    if (ok && !stopped && t.obligations_met()) {
      if (!reach(t, seq, visit)) go_on = false;
      seq.resize(mark);
      return true;
    }
    seq.resize(mark);
    return false;
  }

  // Shape B's end: the plain moves left after the last creation, one of them
  // last. The candidates for the last move: those that play a board the
  // mover must still play, first.
  bool finish_with_last(const Plan& p, const GameState& s, const std::vector<char>& plain_done,
                        std::vector<Move>& seq, const Visit& visit, bool& stopped, bool& go_on) {
    std::vector<int> left;
    for (std::size_t q = 0; q < p.plain.size(); ++q) {
      if (plain_done[q] == 0) left.push_back(static_cast<int>(q));
    }
    if (left.empty()) return false;
    std::stable_sort(left.begin(), left.end(), [&](int a, int b) {
      const auto must = [&](int q) {
        for (const int ax : p.plain_axes[static_cast<std::size_t>(q)]) {
          if (s.mandatory(axes_[static_cast<std::size_t>(ax)].timeline)) return 0;
        }
        return 1;
      };
      return must(a) < must(b);
    });
    for (std::size_t i = first_choice(); i < left.size(); ++i) {
      trail_.push_back(static_cast<std::uint32_t>(i));
      const bool done = finish(p, s, plain_done, seq, left[i], visit, stopped, go_on);
      trail_.pop_back();
      if (done) return true;
      if (stopped || !go_on) return false;
    }
    return false;
  }

  void ordered_step(const std::vector<int>& x, const Plan& p, const GameState& s,
                    std::vector<char>& plain_done, std::vector<char>& branch_done,
                    std::size_t left, std::vector<Move>& seq, const Visit& visit, bool& stopped,
                    bool& go_on) {
    if (left == 0) {  // no branch at all: shape B
      finish_with_last(p, s, plain_done, seq, visit, stopped, go_on);
      return;
    }
    for (std::size_t b = first_choice(); b < p.branch_axes.size() && go_on && !stopped; ++b) {
      if (branch_done[b] != 0) continue;
      const Value& bv = value_of(x, p.branch_axes[b]);
      // J6: the board it lands on played first - by a branch made before it,
      // or by a plain move made just before it.
      int needed = -1;
      if (bv.partner >= 0) {
        const Value& tv = value_of(x, static_cast<std::size_t>(bv.partner));
        if (tv.kind == Kind::Branch) {
          const auto at = std::find(p.branch_axes.begin(), p.branch_axes.end(),
                                    static_cast<std::size_t>(bv.partner));
          if (branch_done[static_cast<std::size_t>(at - p.branch_axes.begin())] == 0) continue;
        } else {
          needed = plain_playing(p, bv.partner);
        }
      }
      trail_.push_back(static_cast<std::uint32_t>(b));
      GameState t = s;
      const std::size_t mark = seq.size();
      bool ok = true;
      bool played_needed = false;
      if (needed >= 0 && plain_done[static_cast<std::size_t>(needed)] == 0) {
        ok = play(t, moves_[static_cast<std::size_t>(p.plain[static_cast<std::size_t>(needed)])],
                  seq, stopped);
        played_needed = ok;
        if (ok) plain_done[static_cast<std::size_t>(needed)] = 1;
      }
      const Move& branch = moves_[static_cast<std::size_t>(bv.move)];
      if (ok && left == 1) {
        // The two shapes are a choice point of the cursor's: 0 tries shape A,
        // then B; a resumed walk whose cursor lies in shape B (1) skips shape
        // A, which realised nothing there.
        const std::size_t shape = first_choice();
        bool done = false;
        if (shape == 0) {
          // Shape A: every plain move left, then this branch last.
          trail_.push_back(0);
          GameState a = t;
          const std::size_t mark_a = seq.size();
          bool ok_a = true;
          for (std::size_t q = 0; q < p.plain.size() && ok_a; ++q) {
            if (plain_done[q] != 0) continue;
            ok_a = play(a, moves_[static_cast<std::size_t>(p.plain[q])], seq, stopped);
          }
          if (ok_a) ok_a = play(a, branch, seq, stopped);
          if (ok_a && !stopped && a.obligations_met()) {
            if (!reach(a, seq, visit)) go_on = false;
            done = true;
          }
          seq.resize(mark_a);
          trail_.pop_back();
        }
        // Shape B: this branch, then the plain moves left, one of them last.
        if (!done && go_on && !stopped) {
          trail_.push_back(1);
          if (play(t, branch, seq, stopped)) {
            branch_done[b] = 1;
            finish_with_last(p, t, plain_done, seq, visit, stopped, go_on);
            branch_done[b] = 0;
          }
          trail_.pop_back();
        }
      } else if (ok && play(t, branch, seq, stopped) && t.may_move()) {
        branch_done[b] = 1;
        ordered_step(x, p, t, plain_done, branch_done, left - 1, seq, visit, stopped, go_on);
        branch_done[b] = 0;
      }
      if (played_needed) plain_done[static_cast<std::size_t>(needed)] = 0;
      seq.resize(mark);
      trail_.pop_back();
    }
  }

  // FreeOrder (exact under Regime::FreeOrder, the default rules'): moves may
  // follow the shift (R8), so any order the J6 needs allow is valid; the plain
  // moves first, then the branches in each creation order.
  void realise_free(const std::vector<int>& x, const Visit& visit, bool& stopped) {
    plan_of(x, plan_);
    const Plan& p = plan_;
    GameState s = s0_;
    std::vector<Move>& seq = seq_;
    seq.clear();
    for (const int q : p.plain) {
      if (!play(s, moves_[static_cast<std::size_t>(q)], seq, stopped)) return;
    }
    std::vector<char>& done = branch_done_;
    done.assign(p.branch_axes.size(), 0);
    bool go_on = true;
    free_step(x, p, s, done, p.branch_axes.size(), seq, visit, stopped, go_on);
  }

  void free_step(const std::vector<int>& x, const Plan& p, GameState& s,
                 std::vector<char>& done, std::size_t left, std::vector<Move>& seq,
                 const Visit& visit, bool& stopped, bool& go_on) {
    if (left == 0) {
      ++proto::counters.leaves;
      if (!s.obligations_met()) ++proto::counters.unmet;
      if (s.obligations_met() && !reach(s, seq, visit)) go_on = false;
      return;
    }
    for (std::size_t b = first_choice(); b < p.branch_axes.size() && go_on && !stopped; ++b) {
      if (done[b] != 0) continue;
      GameState t = s;
      const std::size_t mark = seq.size();
      ++proto::counters.branch_tries;
      if (play(t, moves_[static_cast<std::size_t>(value_of(x, p.branch_axes[b]).move)], seq,
               stopped)) {
        done[b] = 1;
        trail_.push_back(static_cast<std::uint32_t>(b));
        free_step(x, p, t, done, left - 1, seq, visit, stopped, go_on);
        trail_.pop_back();
        done[b] = 0;
      }
      seq.resize(mark);
    }
  }

  // General (exact under any rules): every order of the point's moves,
  // depth-first, with a table of the states reached (each with the creations
  // made, in order). Between two creations the plain moves other than castling
  // commute and the obligations only turn from unmet to met as boards are
  // played, so they are made in ascending order - but for the action's very
  // last move, which may be any. A castling is exempt: under Q21's alternative
  // it is legal only while its board is mandatory, and under Q3 with Q4's
  // ruled reading (R8) a plain move can rewind the present off that board, so a
  // castling may have to precede moves of lower index (found by review,
  // 2026-10-02). Each distinct final (state, creation order) with the
  // obligations met is visited once.
  void realise_general(const std::vector<int>& x, const Visit& visit, bool& stopped) {
    std::vector<Move> moves;
    std::vector<char> plain;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Value& v = value_of(x, i);
      if (v.kind == Kind::Physical || v.kind == Kind::Depart || v.kind == Kind::Branch) {
        moves.push_back(moves_[static_cast<std::size_t>(v.move)]);
        plain.push_back(v.kind == Kind::Branch ? 0 : 1);
      }
    }
    // The tables of the states reached: the point's, kept across a resume (a
    // resumed walk finds its own path's states there already).
    if (!seeking_) {
      general_seen_ = TaggedPositionSet{};
      general_finals_ = TaggedPositionSet{};
    }
    TaggedPositionSet& seen = general_seen_;
    TaggedPositionSet& finals = general_finals_;
    std::vector<char> used(moves.size(), 0);
    std::vector<Move> path;
    std::string tag;
    bool go_on = true;
    std::function<void(const GameState&, std::size_t, int)> dfs = [&](const GameState& s,
                                                                     std::size_t made,
                                                                     int last_plain) {
      if (made == moves.size()) {
        if (seeking_) {
          pass_cursor();
        } else if (s.obligations_met() && finals.insert(s, tag).second) {
          // The walk's state can be s0_, and is not the visit's to keep: a copy, as
          // record() made before (Fractal, spec 3.3 item 6d).
          GameState reached = s;
          if (!reach(reached, path, visit)) go_on = false;
        }
        return;
      }
      if (!s.may_move()) return;
      for (std::size_t m = first_choice(); m < moves.size() && go_on && !stopped; ++m) {
        if (used[m] != 0) continue;
        const bool final_move = made + 1 == moves.size();
        const bool castle = moves[m].castle();
        if (plain[m] != 0 && !castle && static_cast<int>(m) < last_plain && !final_move) continue;
        if (!is_pseudo_legal(s, moves[m], scratch_)) continue;
        if (!budget_.spend()) {
          stopped = true;
          return;
        }
        GameState child = s;
        child.apply(moves[m]);
        const std::size_t tag_size = tag.size();
        if (plain[m] == 0) {
          tag += to_string(moves[m], false);
          tag += '|';
        }
        // On a resumed walk's path the state is in the table already (the
        // stopped walk's): it is followed all the same.
        const bool on_cursor = seeking_;
        if (seen.insert(child, tag).second || on_cursor) {
          if (!budget_.hold(run_.held() + seen.size() + finals.size(), run_.held_bytes())) {
            stopped = true;
            return;
          }
          used[m] = 1;
          path.push_back(moves[m]);
          trail_.push_back(static_cast<std::uint32_t>(m));
          // A castling leaves the ascending order where it was.
          dfs(child, made + 1, plain[m] == 0 ? -1 : (castle ? last_plain : static_cast<int>(m)));
          trail_.pop_back();
          path.pop_back();
          used[m] = 0;
        }
        tag.resize(tag_size);
      }
    };
    dfs(s0_, 0, -1);
  }

  // -- the region of a royal capture ------------------------------------------------------------

  // The piece axis a's value v leaves on `square` of its successor board.
  Piece content(const Axis& a, int v, int square) const {
    const Value& val = a.values[static_cast<std::size_t>(v)];
    for (std::size_t c = 0; c < val.changes; ++c) {
      if (val.squares[c] == square) return val.pieces[c];
    }
    return a.board->at(square);
  }

  // The piece a branching move's new board holds on `square`: the
  // destination board's (J5: a copy of it), or the arriving piece. Compared
  // without the unmoved flag, which no capture reads.
  Piece new_board_piece(const Move& m, int square) const {
    if (square == m.to_square) {
      return m.promotes() ? Piece(m.promotion, mover_) : m.piece.as_moved();
    }
    return s0_.multiverse().board_at(m.to_timeline, m.to_half_turn)->at(square).as_moved();
  }

  // From a capture of a royal in `final_state` (x's realisation by `seq`), the
  // region of the points that share it in every realisation (the README's
  // design): the capture rests on its places; a place on an axis's successor
  // board constrains that axis to the values that leave the same pieces
  // there. A capture made within one board a branch created depends on that
  // board alone (a copy of its destination, and the arriving piece), whatever
  // its timeline's number: it constrains the branching axis to the branches
  // that leave the same pieces there. Any other capture touching a created
  // timeline is used only when x creates exactly one (its number is then
  // fixed). Of the captures, the one removing most of `box`. False if no
  // capture qualifies.
  bool capture_region(const std::vector<int>& x, const Box& box, const GameState& final_state,
                      const std::vector<Move>& seq, Region& out) {
    const std::size_t k = axes_.size();
    int sole_branch = -1;
    int branches = 0;
    for (std::size_t i = 0; i < k; ++i) {
      if (value_of(x, i).kind == Kind::Branch) {
        ++branches;
        sole_branch = static_cast<int>(i);
      }
    }
    if (branches != 1) sole_branch = -1;
    // A single creation's timeline: outermost on the mover's side (L7).
    const int created = mover_ == Colour::White ? max_timeline_ + 1 : min_timeline_ - 1;
    // Which axis's branch created each new timeline, in this realisation: the
    // j-th creation takes the j-th position out from the mover's side (L7, J9).
    std::vector<std::pair<int, int>> creators;  // (timeline, axis)
    for (const Move& m : seq) {
      if (!m.branching()) continue;
      const int j = static_cast<int>(creators.size()) + 1;
      creators.emplace_back(mover_ == Colour::White ? max_timeline_ + j : min_timeline_ - j,
                            axis_of(m.from_timeline));
    }
    const auto creator_axis = [&](int timeline) {
      for (const auto& [t, a] : creators) {
        if (t == timeline) return a;
      }
      return -1;
    };
    const Multiverse& mv = final_state.multiverse();
    double best = -std::numeric_limits<double>::infinity();
    bool found = false;
    int examined = 0;
    int usable = 0;
    Region r;
    for_each_royal_capture(
        mv, rules_, opposite(mover_), final_state.inactive_timelines(),
        [&](const RoyalCapture& c) {
          // Enough to choose from (captures that do not qualify are not
          // counted as usable).
          if (++examined > 512 || usable >= usable_most_) return true;
          // Q20's alternative: landing on a history board depends on activity.
          const Timeline* target = mv.timeline(c.to_timeline);
          if (!rules_.inactive_history_is_destination &&
              (target == nullptr || target->last_half_turn() != c.to_half_turn)) {
            return false;
          }
          r.clear();
          bool touches_new = false;
          std::vector<CapturePlace> places = capture_places(c);
          // Within one new board: its creating axis's branches that leave the
          // same pieces on the capture's squares.
          if (c.step.physical() &&
              (c.from_timeline < min_timeline_ || c.from_timeline > max_timeline_)) {
            const int ai = creator_axis(c.from_timeline);
            if (ai < 0) throw std::logic_error("hypercuboid: a new timeline without its creator");
            const Axis& a = axes_[static_cast<std::size_t>(ai)];
            const Board* board = mv.board_at(c.from_timeline, c.from_half_turn);
            const Move& made = moves_[static_cast<std::size_t>(value_of(x, static_cast<std::size_t>(ai)).move)];
            Bits allowed(a.words, 0);
            for (std::size_t v = 1; v < a.values.size(); ++v) {
              if (a.values[v].kind != Kind::Branch) continue;
              const Move& m = moves_[static_cast<std::size_t>(a.values[v].move)];
              bool ok = true;
              for (std::size_t p = 0; p < places.size() && ok; ++p) {
                const Piece seen = board->at(places[p].square).as_moved();
                if (v == static_cast<std::size_t>(x[static_cast<std::size_t>(ai)]) &&
                    new_board_piece(made, places[p].square) != seen) {
                  throw std::logic_error("hypercuboid: a new board differs from its branch");
                }
                const Piece here = new_board_piece(m, places[p].square);
                const bool crossed = p != 0 && p + 1 != places.size();
                ok = crossed ? (here.empty() || here == seen) : here == seen;
              }
              if (ok) set_bit(allowed, static_cast<int>(v));
            }
            r.restrict(ai, allowed);
            places.clear();
          }
          for (std::size_t p = 0; p < places.size(); ++p) {
            const CapturePlace& place = places[p];
            if (place.timeline < min_timeline_ || place.timeline > max_timeline_) {
              if (sole_branch < 0 || place.timeline != created) return false;
              touches_new = true;
              continue;
            }
            const int ai = axis_of(place.timeline);
            if (ai < 0) continue;  // no axis: its boards never change
            const Axis& a = axes_[static_cast<std::size_t>(ai)];
            if (place.half_turn != a.head + 1) continue;  // not the successor: never changes
            const bool crossed = p != 0 && p + 1 != places.size();
            const Board* board = mv.board_at(place.timeline, place.half_turn);
            const int xi = x[static_cast<std::size_t>(ai)];
            // What x leaves there must be what the capture saw.
            if ((board == nullptr) != (xi == 0) ||
                (board != nullptr && board->at(place.square) != content(a, xi, place.square))) {
              throw std::logic_error("hypercuboid: a successor board differs from its value");
            }
            Bits allowed(a.words, 0);
            const Piece seen = board != nullptr ? board->at(place.square).as_moved() : Piece{};
            for (int v = 0; v < static_cast<int>(a.values.size()); ++v) {
              bool ok = false;
              if (v == 0) {
                ok = crossed && rules_.sliders_cross_void;  // void, crossed (Q18)
              } else {
                const Piece here = content(a, v, place.square).as_moved();
                ok = crossed ? (here.empty() || here == seen) : here == seen;
              }
              if (ok) set_bit(allowed, v);
            }
            r.restrict(ai, allowed);
          }
          if (touches_new) {
            const auto sb = static_cast<std::size_t>(sole_branch);
            r.restrict(sole_branch, only(axes_[sb], x[sb]));
            for (std::size_t j = 0; j < k; ++j) {
              if (j == sb) continue;
              const Axis& a = axes_[j];
              const bool any = std::any_of(a.values.begin(), a.values.end(),
                                           [](const Value& w) { return w.kind == Kind::Branch; });
              if (any) {
                r.restrict(static_cast<int>(j), values_where(a, [](const Value& w) {
                             return w.kind != Kind::Branch;
                           }));
              }
            }
          }
          ++usable;
          if (causes_on_) learn(r);
          const double s = share(box, r);
          if (s > best) {
            best = s;
            out = r;
            found = true;
          }
          return false;
        });
    return found;
  }

  // ==== PROTOTYPE: the causes, kept for the whole space =========================================
  //
  // A CAUSE is a region that holds no legal action whatever box it was found in: a set of axes
  // and, on each, the values under which one royal capture (or one failure of the skeleton)
  // stands. The store is shared by every box of the search. A box all of whose axes but one lie
  // inside a cause loses the cause's values on that one; a box wholly inside it is dead; a point
  // inside it is not judged, its box is split by the cause.

  struct CauseAxis {
    int axis = 0;
    std::size_t at = 0;  // its allowed words in cause_words_
  };
  struct Cause {
    std::size_t first = 0;
    std::size_t count = 0;
  };

  bool proto_mode() const { return proto::options.on && regime_ != Regime::General; }

  void start_causes() {
    causes_on_ = true;
    usable_most_ = proto::options.usable;
    heat_.assign(words_ * 64, 0);
    // The jumps between two axes: which values of each pair them.
    pairs_.assign(axes_.size(), {});
    needs_.assign(axes_.size(), {});
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      for (std::size_t v = 1; v < a.values.size(); ++v) {
        const Value& w = a.values[v];
        if (w.partner < 0) continue;
        auto& list = (w.kind == Kind::Branch) ? needs_[i] : pairs_[i];
        auto it = std::find_if(list.begin(), list.end(), [&](const auto& p) { return p.first == w.partner; });
        if (it == list.end()) {
          list.emplace_back(w.partner, Bits(a.words, 0));
          it = std::prev(list.end());
        }
        set_bit(it->second, static_cast<int>(v));
      }
    }
    build_branch_mask();
    if (redo_less()) build_links();
    if (proto::options.seed) seed_standing();
  }

  const Bits* mask_of(const std::vector<std::pair<int, Bits>>& list, int j) const {
    for (const auto& [p, bits] : list) {
      if (p == j) return &bits;
    }
    return nullptr;
  }

  // Stores a region if it is new. False: it was known, or the store is full.
  bool learn(const Region& r) {
    if (causes_.size() >= proto::options.most) return false;
    std::vector<std::size_t>& order = learn_order_;
    order.clear();
    for (std::size_t i = 0; i < r.axes.size(); ++i) {
      const Axis& a = axes_[static_cast<std::size_t>(r.axes[i])];
      bool whole = true;  // every value allowed: no constraint
      for (std::size_t v = 0; v < a.values.size() && whole; ++v) whole = bit(r.allowed[i], static_cast<int>(v));
      if (!whole) order.push_back(i);
    }
    std::sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return r.axes[x] < r.axes[y]; });
    std::string& key = learn_key_;
    key.clear();
    for (const std::size_t i : order) {
      key.append(reinterpret_cast<const char*>(&r.axes[i]), sizeof(int));
      key.append(reinterpret_cast<const char*>(r.allowed[i].data()), r.allowed[i].size() * sizeof(std::uint64_t));
    }
    if (!cause_keys_.insert(key).second) {
      ++proto::counters.repeated;
      return false;
    }
    Cause c{cause_axes_.size(), order.size()};
    for (const std::size_t i : order) {
      const Axis& a = axes_[static_cast<std::size_t>(r.axes[i])];
      cause_axes_.push_back(CauseAxis{r.axes[i], cause_words_.size()});
      for (std::size_t w = 0; w < a.words; ++w) {
        const std::uint64_t bits = r.allowed[i][w];
        cause_words_.push_back(bits);
        for (std::uint64_t b = bits; b != 0; b &= b - 1) {
          ++heat_[(a.offset + w) * 64 + static_cast<std::size_t>(std::countr_zero(b))];
        }
      }
    }
    if (redo_less()) {
      for (const std::size_t i : order) causes_of_[static_cast<std::size_t>(r.axes[i])].push_back(static_cast<int>(causes_.size()));
    }
    causes_.push_back(c);
    ++learned_;
    ++proto::counters.learned;
    proto::counters.cause_axes += order.size();
    if (order.size() == 1) ++proto::counters.one_axis;
    if (order.size() == 2) ++proto::counters.two_axis;
    if (order.size() >= 5) ++proto::counters.many_axis;
    return true;
  }

  // Old mode only: is this region one a failed point gave before?
  void note_repeat(const Region& r) {
    std::vector<std::size_t> order(r.axes.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return r.axes[x] < r.axes[y]; });
    std::string key;
    for (const std::size_t i : order) {
      key.append(reinterpret_cast<const char*>(&r.axes[i]), sizeof(int));
      key.append(reinterpret_cast<const char*>(r.allowed[i].data()), r.allowed[i].size() * sizeof(std::uint64_t));
    }
    if (cause_keys_.insert(key).second) {
      ++proto::counters.distinct;
    } else {
      ++proto::counters.repeated;
    }
  }

  // The attacks that stand if every one of the mover's boards is advanced unchanged: each is a
  // cause over the axes whose successor boards it rests on (a value that leaves the same pieces
  // on its squares keeps it).
  void seed_standing() {
    Multiverse mv = s0_.multiverse();
    for (const Axis& a : axes_) {
      BoardBuilder b(*mv.head(a.timeline));
      b.set_en_passant(kNoSquare);
      mv.append_board(a.timeline, b.publish());
    }
    int seen = 0;
    Region r;
    const std::size_t before = causes_.size();
    for_each_royal_capture(mv, rules_, opposite(mover_), s0_.inactive_timelines(), [&](const RoyalCapture& c) {
      if (++seen > 4096) return true;
      r.clear();
      const std::vector<CapturePlace> places = capture_places(c);
      for (std::size_t p = 0; p < places.size(); ++p) {
        const CapturePlace& place = places[p];
        const int ai = axis_of(place.timeline);
        if (ai < 0) continue;
        const Axis& a = axes_[static_cast<std::size_t>(ai)];
        if (place.half_turn != a.head + 1) continue;
        const bool crossed = p != 0 && p + 1 != places.size();
        const Board* board = mv.board_at(place.timeline, place.half_turn);
        const Piece was = board != nullptr ? board->at(place.square).as_moved() : Piece{};
        Bits allowed(a.words, 0);
        for (int v = 0; v < static_cast<int>(a.values.size()); ++v) {
          bool ok = false;
          if (v == 0) {
            ok = crossed && rules_.sliders_cross_void;
          } else {
            const Piece here = content(a, v, place.square).as_moved();
            ok = crossed ? (here.empty() || here == was) : here == was;
          }
          if (ok) set_bit(allowed, v);
        }
        r.restrict(ai, allowed);
      }
      learn(r);
      return false;
    });
    proto::counters.seeded += causes_.size() - before;
  }

  // ==== PROTOTYPE: only the boards that changed are looked at again ==============================
  //
  // A box's words after its options and its range: which boards differ from its parent's narrowed state (one bit a
  // board), then how many causes that state had been held against.
  struct Half {
    std::int32_t v;   // a jump's half on this board
    std::int32_t j;   // the other board
    std::int32_t pv;  // the other half there
  };
  bool redo_less() const { return ranged() && proto::options.redo; }
  std::size_t dirty_at() const { return words_ + 1; }
  std::size_t seen_at() const { return words_ + 1 + dirty_words_; }

  void build_links() {
    const std::size_t k = axes_.size();
    dirty_words_ = (k + 63) / 64;
    dirty_.assign(dirty_words_, 0);
    halves_.assign(k, {});
    needed_by_.assign(k, {});
    causes_of_.assign(k, {});
    back_.assign(k, {});
    entry_.assign(words_ * 64, -1);
    rewind_mask_.assign(words_, 0);
    for (std::size_t i = 0; i < k; ++i) {
      const Axis& a = axes_[i];
      for (std::size_t v = 1; v < a.values.size(); ++v) {
        const Value& w = a.values[v];
        if (w.rewind_capable) rewind_mask_[a.offset + v / 64] |= std::uint64_t{1} << (v % 64);
        if (w.partner < 0) continue;
        if (w.kind != Kind::Branch) halves_[i].push_back(Half{static_cast<std::int32_t>(v), w.partner, w.partner_value});
      }
      const auto enter = [&](const std::vector<std::pair<int, Bits>>& list) {
        for (std::size_t e = 0; e < list.size(); ++e) {
          for (std::size_t w = 0; w < a.words; ++w) {
            for (std::uint64_t b = list[e].second[w]; b != 0; b &= b - 1) {
              entry_[(a.offset + w) * 64 + static_cast<std::size_t>(std::countr_zero(b))] = static_cast<std::int32_t>(e);
            }
          }
        }
      };
      enter(pairs_[i]);
      enter(needs_[i]);
      for (const auto& [j, mask] : needs_[i]) needed_by_[static_cast<std::size_t>(j)].emplace_back(static_cast<int>(i), mask);
      back_[i].assign(pairs_[i].size(), -1);
    }
    for (std::size_t i = 0; i < k; ++i) {
      for (std::size_t e = 0; e < pairs_[i].size(); ++e) {
        const auto& other = pairs_[static_cast<std::size_t>(pairs_[i][e].first)];
        for (std::size_t f = 0; f < other.size(); ++f) {
          if (other[f].first == static_cast<int>(i)) back_[i][e] = static_cast<int>(f);
        }
      }
    }
  }

  // Which boards of `child` differ from `parent`, noted in its own words.
  void mark(Box& child, const Box& parent) const {
    for (std::size_t w = 0; w < dirty_words_; ++w) child[dirty_at() + w] = 0;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      std::uint64_t d = 0;
      for (std::size_t w = 0; w < a.words; ++w) d |= child[a.offset + w] ^ parent[a.offset + w];
      if (d != 0) child[dirty_at() + i / 64] |= std::uint64_t{1} << (i % 64);
    }
  }
  void touch(std::size_t i) { dirty_[i / 64] |= std::uint64_t{1} << (i % 64); }

  // One cause against the box. False: the box is wholly inside it.
  bool hold_against(Box& box, const Cause& c) {
    int opens = 0;
    std::size_t open = 0;
    for (std::size_t k = c.first; k < c.first + c.count; ++k) {
      const CauseAxis& ca = cause_axes_[k];
      const Axis& a = axes_[static_cast<std::size_t>(ca.axis)];
      std::uint64_t meets = 0;
      std::uint64_t outside = 0;
      for (std::size_t w = 0; w < a.words; ++w) {
        const std::uint64_t b = box[a.offset + w];
        const std::uint64_t m = cause_words_[ca.at + w];
        meets |= b & m;
        outside |= b & ~m;
      }
      if (meets == 0) return true;
      if (outside != 0) {
        open = k;
        if (++opens > 1) return true;
      }
    }
    if (opens == 0) return false;
    const CauseAxis& ca = cause_axes_[open];
    const Axis& a = axes_[static_cast<std::size_t>(ca.axis)];
    for (std::size_t w = 0; w < a.words; ++w) box[a.offset + w] &= ~cause_words_[ca.at + w];
    ++proto::counters.unit_cuts;
    touch(static_cast<std::size_t>(ca.axis));
    return true;
  }

  bool narrow_changed(Box& box) {
    if (fix_known_) {  // narrowed already since it was popped: what changed since
      std::fill(dirty_.begin(), dirty_.end(), 0);
      for (std::size_t i = 0; i < axes_.size(); ++i) {
        const Axis& a = axes_[i];
        std::uint64_t d = 0;
        for (std::size_t w = 0; w < a.words; ++w) d |= box[a.offset + w] ^ fix_[a.offset + w];
        if (d != 0) touch(i);
      }
    } else {
      for (std::size_t w = 0; w < dirty_words_; ++w) dirty_[w] = box[dirty_at() + w];
    }
    auto seen = static_cast<std::size_t>(box[seen_at()]);
    for (;;) {
      std::size_t i = axes_.size();
      for (std::size_t w = 0; w < dirty_words_; ++w) {
        if (dirty_[w] != 0) {
          i = w * 64 + static_cast<std::size_t>(std::countr_zero(dirty_[w]));
          dirty_[w] &= dirty_[w] - 1;
          break;
        }
      }
      if (i == axes_.size()) {
        if (seen < causes_.size()) {
          if (!hold_against(box, causes_[seen])) return false;
          ++seen;
          continue;
        }
        // No creation left that could shift the present: every required board is played (the copied rule).
        bool rewind = false;
        if (in_present_) {
          for (std::size_t w = 0; w < words_ && !rewind; ++w) rewind = (box[w] & rewind_mask_[w]) != 0;
        }
        if (rewind) break;
        bool changed = false;
        for (std::size_t j = 0; j < axes_.size(); ++j) {
          const Axis& a = axes_[j];
          if (!a.required || !has(box, a, 0)) continue;
          drop(box, a, 0);
          touch(j);
          changed = true;
        }
        if (!changed) break;
        continue;
      }
      const Axis& a = axes_[i];
      std::size_t first = 0;
      bool any = false;
      for (std::size_t w = 0; w < a.words && !any; ++w) {
        if (box[a.offset + w] == 0) continue;
        first = w * 64 + static_cast<std::size_t>(std::countr_zero(box[a.offset + w]));
        any = true;
      }
      if (!any) return false;
      for (const Half& f : halves_[i]) {
        const Axis& b = axes_[static_cast<std::size_t>(f.j)];
        if (has(box, a, f.v) || !has(box, b, f.pv)) continue;
        drop(box, b, static_cast<std::size_t>(f.pv));
        touch(static_cast<std::size_t>(f.j));
      }
      if (!needed_by_[i].empty() && only_pass(box, a)) {
        for (const auto& [m, mask] : needed_by_[i]) {
          const Axis& b = axes_[static_cast<std::size_t>(m)];
          std::uint64_t d = 0;
          for (std::size_t w = 0; w < b.words; ++w) {
            d |= box[b.offset + w] & mask[w];
            box[b.offset + w] &= ~mask[w];
          }
          if (d != 0) touch(static_cast<std::size_t>(m));
        }
      }
      // Every option a jump to or from one board, or a branch off one board's played board.
      const Value& v0 = a.values[first];
      if (v0.partner >= 0) {
        const auto e = static_cast<std::size_t>(entry_[a.offset * 64 + first]);
        const bool branch = v0.kind == Kind::Branch;
        const Bits& mask = branch ? needs_[i][e].second : pairs_[i][e].second;
        bool within = true;
        for (std::size_t w = 0; w < a.words && within; ++w) within = (box[a.offset + w] & ~mask[w]) == 0;
        if (within) {
          const auto j = static_cast<std::size_t>(v0.partner);
          const Axis& b = axes_[j];
          if (branch) {
            if (has(box, b, 0)) {
              drop(box, b, 0);
              touch(j);
            }
          } else {
            const int back = back_[i][e];
            std::uint64_t d = 0;
            for (std::size_t w = 0; w < b.words; ++w) {
              const std::uint64_t now = box[b.offset + w] & (back >= 0 ? pairs_[j][static_cast<std::size_t>(back)].second[w] : 0);
              d |= now ^ box[b.offset + w];
              box[b.offset + w] = now;
            }
            if (d != 0) touch(j);
          }
        }
      }
      for (const int c : causes_of_[i]) {
        if (static_cast<std::size_t>(c) >= seen) break;  // it comes in its turn
        if (!hold_against(box, causes_[static_cast<std::size_t>(c)])) return false;
      }
    }
    for (std::size_t w = 0; w < dirty_words_; ++w) box[dirty_at() + w] = 0;
    box[seen_at()] = seen;
    fix_ = box;
    fix_known_ = true;
    return true;
  }

  // Each board's options by score, best first, the lower of equals first: creations and the others apart.
  void build_ranks() {
    rank_.clear();
    rank_at_.assign(axes_.size() * 2 + 1, 0);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      for (int branch = 0; branch < 2; ++branch) {
        const std::size_t from = rank_.size();
        rank_at_[i * 2 + static_cast<std::size_t>(branch)] = from;
        for (std::size_t v = 0; v < a.values.size(); ++v) {
          if ((a.values[v].kind == Kind::Branch) == (branch == 1)) rank_.push_back(static_cast<std::int32_t>(v));
        }
        const std::vector<double>& sc = scores_[i];
        std::stable_sort(rank_.begin() + static_cast<std::ptrdiff_t>(from), rank_.end(),
                         [&](std::int32_t p, std::int32_t q) { return sc[static_cast<std::size_t>(p)] > sc[static_cast<std::size_t>(q)]; });
      }
    }
    rank_at_[axes_.size() * 2] = rank_.size();
    ranked_ = true;
  }
  int best_ranked(const Box& box, std::size_t i, bool branch) const {
    const Axis& a = axes_[i];
    const std::size_t at = i * 2 + (branch ? 1 : 0);
    for (std::size_t r = rank_at_[at]; r < rank_at_[at + 1]; ++r) {
      if (has(box, a, rank_[r])) return rank_[r];
    }
    return -1;
  }

  std::size_t dirty_words_ = 0;
  std::vector<std::uint64_t> dirty_;
  std::vector<std::vector<Half>> halves_;                      // per board: its jump halves
  std::vector<std::vector<std::pair<int, Bits>>> needed_by_;  // per board: the creations that need it played
  std::vector<std::vector<int>> causes_of_;                    // per board: the causes that name it
  std::vector<std::vector<int>> back_;                         // pairs_[i][e] seen from the other board
  std::vector<std::int32_t> entry_;                            // per option: its entry in its board's pairs_ or needs_
  std::vector<std::uint64_t> rewind_mask_;
  Box fix_;
  bool fix_known_ = false;
  const Box* parent_ = nullptr;
  std::vector<std::int32_t> rank_;
  std::vector<std::size_t> rank_at_;
  bool ranked_ = false;
  std::uint64_t popped_ = 0;

  // Narrows a box by the copied rules, the jumps' pairs and the store, until nothing changes.
  // False: no point of it can be an action.
  bool narrow(Box& box) {
    if (redo_less()) return narrow_changed(box);
    for (;;) {
      if (!propagate(box)) return false;
      if (!proto::options.unit) return true;
      bool changed = false;
      // A board every option of which jumps to or from board j: j's options are the jumps' other
      // halves. A board every option of which branches off j's played board: j is played.
      for (std::size_t i = 0; i < axes_.size(); ++i) {
        const Axis& a = axes_[i];
        const auto within = [&](const Bits& m) {
          for (std::size_t w = 0; w < a.words; ++w) {
            if ((box[a.offset + w] & ~m[w]) != 0) return false;
          }
          return true;
        };
        for (const auto& [j, mask] : pairs_[i]) {
          if (!within(mask)) continue;
          const Axis& b = axes_[static_cast<std::size_t>(j)];
          const Bits* other = mask_of(pairs_[static_cast<std::size_t>(j)], static_cast<int>(i));
          for (std::size_t w = 0; w < b.words; ++w) {
            const std::uint64_t now = box[b.offset + w] & (other != nullptr ? (*other)[w] : 0);
            if (now != box[b.offset + w]) {
              box[b.offset + w] = now;
              changed = true;
            }
          }
          break;
        }
        for (const auto& [j, mask] : needs_[i]) {
          const Axis& b = axes_[static_cast<std::size_t>(j)];
          if (!has(box, b, 0) || !within(mask)) continue;
          drop(box, b, 0);
          changed = true;
          break;
        }
      }
      for (const Cause& c : causes_) {
        int opens = 0;
        std::size_t open = 0;
        bool off = false;
        for (std::size_t k = c.first; k < c.first + c.count; ++k) {
          const CauseAxis& ca = cause_axes_[k];
          const Axis& a = axes_[static_cast<std::size_t>(ca.axis)];
          std::uint64_t meets = 0;
          std::uint64_t outside = 0;
          for (std::size_t w = 0; w < a.words; ++w) {
            const std::uint64_t b = box[a.offset + w];
            const std::uint64_t m = cause_words_[ca.at + w];
            meets |= b & m;
            outside |= b & ~m;
          }
          if (meets == 0) {
            off = true;
            break;
          }
          if (outside != 0) {
            open = k;
            if (++opens > 1) break;
          }
        }
        if (off || opens > 1) continue;
        if (opens == 0) return false;
        const CauseAxis& ca = cause_axes_[open];
        const Axis& a = axes_[static_cast<std::size_t>(ca.axis)];
        for (std::size_t w = 0; w < a.words; ++w) box[a.offset + w] &= ~cause_words_[ca.at + w];
        ++proto::counters.unit_cuts;
        changed = true;
      }
      if (!changed) return true;
    }
  }

  // One failure the point x is inside: a pair of boards whose jump halves do not match, a branch
  // whose board is not played, or a stored cause; as a region over its open axes.
  struct Hit {
    double loss = 0;     // what leaving it must cost the box's bound
    std::size_t left = 0;  // the options its open axes keep outside it, summed
    int kind = 0;        // 0 a cause, 1 a pair, 2 a branch's need, 3 a mismatched pair of halves
    std::size_t at = 0;  // the cause; or the axis i
    int j = -1;
    std::array<int, 6> open{};  // the first open axes
    int opens = 0;
  };

  double best_outside(const Box& box, std::size_t i, const std::uint64_t* mask) const {
    const Axis& a = axes_[i];
    double best = -std::numeric_limits<double>::infinity();
    for (std::size_t w = 0; w < a.words; ++w) {
      for (std::uint64_t b = box[a.offset + w] & ~mask[w]; b != 0; b &= b - 1) {
        best = std::max(best, seen_score(i, w * 64 + static_cast<std::size_t>(std::countr_zero(b))));
      }
    }
    return best;
  }
  double best_inside(const Box& box, std::size_t i, const std::uint64_t* mask) const {
    const Axis& a = axes_[i];
    double best = -std::numeric_limits<double>::infinity();
    for (std::size_t w = 0; w < a.words; ++w) {
      for (std::uint64_t b = box[a.offset + w] & mask[w]; b != 0; b &= b - 1) {
        best = std::max(best, seen_score(i, w * 64 + static_cast<std::size_t>(std::countr_zero(b))));
      }
    }
    return best;
  }
  std::size_t count_outside(const Box& box, std::size_t i, const std::uint64_t* mask) const {
    const Axis& a = axes_[i];
    std::size_t n = 0;
    for (std::size_t w = 0; w < a.words; ++w) n += static_cast<std::size_t>(std::popcount(box[a.offset + w] & ~mask[w]));
    return n;
  }

  // Every failure x is inside. `scored`: also what leaving each costs (best-first).
  void hits_of(const std::vector<int>& x, const Box& box, bool scored, std::vector<Hit>& out) const {
    out.clear();
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Value& v = value_of(x, i);
      if (v.partner < 0) continue;
      const auto j = static_cast<std::size_t>(v.partner);
      if (v.kind == Kind::Branch) {
        if (x[j] != 0) continue;
        const Bits* m = mask_of(needs_[i], v.partner);
        Hit h;
        h.kind = 2;
        h.at = i;
        h.j = v.partner;
        h.open[0] = static_cast<int>(i);
        h.open[1] = v.partner;
        h.opens = 2;
        const std::uint64_t pass_only = 1;
        h.left = count_outside(box, i, m->data()) + count_in_box(box, axes_[j]) - 1;
        if (scored) {
          Bits p(axes_[j].words, 0);
          p[0] = pass_only;
          h.loss = std::min(seen_score(i, static_cast<std::size_t>(x[i])) - best_outside(box, i, m->data()),
                            seen_score(j, 0) - best_outside(box, j, p.data()));
        }
        out.push_back(h);
        continue;
      }
      if (x[j] == v.partner_value) continue;
      const Bits* mine = mask_of(pairs_[i], v.partner);
      const Bits* theirs = mask_of(pairs_[j], static_cast<int>(i));
      Hit h;
      h.at = i;
      h.j = v.partner;
      h.open[0] = static_cast<int>(i);
      h.open[1] = v.partner;
      h.opens = 2;
      if (theirs != nullptr && !bit(*theirs, x[j])) {
        // No half of a jump between the two on j: every jump of i's to or from j fails with it.
        h.kind = 1;
        h.left = count_outside(box, i, mine->data()) + count_common(box, axes_[j], *theirs);
        if (scored) {
          h.loss = std::min(seen_score(i, static_cast<std::size_t>(x[i])) - best_outside(box, i, mine->data()),
                            seen_score(j, static_cast<std::size_t>(x[j])) - best_inside(box, j, theirs->data()));
        }
      } else {
        // Halves of two different jumps between the two boards.
        if (j < i) continue;  // the pair is met once
        h.kind = 3;
        h.left = 2;
        h.loss = 0;
      }
      out.push_back(h);
    }
    for (std::size_t c = 0; c < causes_.size(); ++c) {
      const Cause& cause = causes_[c];
      bool inside = true;
      for (std::size_t k = cause.first; k < cause.first + cause.count && inside; ++k) {
        const CauseAxis& ca = cause_axes_[k];
        const auto v = static_cast<std::size_t>(x[static_cast<std::size_t>(ca.axis)]);
        inside = ((cause_words_[ca.at + v / 64] >> (v % 64)) & 1u) != 0;
      }
      if (!inside) continue;
      Hit h;
      h.at = c;
      h.loss = std::numeric_limits<double>::infinity();
      for (std::size_t k = cause.first; k < cause.first + cause.count; ++k) {
        const CauseAxis& ca = cause_axes_[k];
        const auto i = static_cast<std::size_t>(ca.axis);
        const std::size_t left = count_outside(box, i, &cause_words_[ca.at]);
        if (left == 0) continue;  // inside on this axis: nothing to give
        h.left += left;
        if (h.opens < 6) h.open[static_cast<std::size_t>(h.opens)] = ca.axis;
        ++h.opens;
        if (scored) h.loss = std::min(h.loss, seen_score(i, static_cast<std::size_t>(x[i])) - best_outside(box, i, &cause_words_[ca.at]));
      }
      if (!scored) h.loss = 0;
      out.push_back(h);
    }
  }

  // The region of a hit, its axes ordered so that the child made last (searched first among
  // equals) is the one that leaves by the axis with the most to choose from - or, best-first,
  // the one that costs least.
  void region_of(const Hit& h, const std::vector<int>& x, const Box& box, bool scored, Region& r) const {
    r.clear();
    if (h.kind == 1) {
      const auto j = static_cast<std::size_t>(h.j);
      const Bits* mine = mask_of(pairs_[h.at], h.j);
      Bits others = all_values(axes_[j]);
      const Bits* theirs = mask_of(pairs_[j], static_cast<int>(h.at));
      for (std::size_t w = 0; w < others.size(); ++w) others[w] &= ~(*theirs)[w];
      r.restrict(static_cast<int>(h.at), *mine);
      r.restrict(h.j, others);
      return;
    }
    if (h.kind == 2) {
      r.restrict(static_cast<int>(h.at), *mask_of(needs_[h.at], h.j));
      r.restrict(h.j, only(axes_[static_cast<std::size_t>(h.j)], 0));
      return;
    }
    if (h.kind == 3) {
      const Value& v = value_of(x, h.at);
      const auto j = static_cast<std::size_t>(h.j);
      r.restrict(static_cast<int>(h.at), only(axes_[h.at], x[h.at]));
      Bits others = all_values(axes_[j]);
      clear_bit(others, static_cast<std::size_t>(v.partner_value));
      r.restrict(h.j, others);
      return;
    }
    const Cause& cause = causes_[h.at];
    struct Side {
      std::size_t k;
      double key;
    };
    std::vector<Side> sides;
    for (std::size_t k = cause.first; k < cause.first + cause.count; ++k) {
      const CauseAxis& ca = cause_axes_[k];
      const auto i = static_cast<std::size_t>(ca.axis);
      const std::size_t left = count_outside(box, i, &cause_words_[ca.at]);
      if (left == 0) continue;
      const double key = scored ? best_outside(box, i, &cause_words_[ca.at]) - seen_score(i, static_cast<std::size_t>(x[i]))
                                : static_cast<double>(left);
      sides.push_back(Side{k, key});
    }
    std::stable_sort(sides.begin(), sides.end(), [](const Side& a, const Side& b) { return a.key < b.key; });
    for (const Side& s : sides) {
      const CauseAxis& ca = cause_axes_[s.k];
      const Axis& a = axes_[static_cast<std::size_t>(ca.axis)];
      Bits allowed(a.words, 0);
      for (std::size_t w = 0; w < a.words; ++w) allowed[w] = cause_words_[ca.at + w];
      r.restrict(ca.axis, allowed);
    }
  }

  // The hit that splits the box.
  static std::size_t pick_hit(const std::vector<Hit>& hits, bool scored) {
    if (proto::options.pick == 0) return 0;
    std::size_t best = 0;
    for (std::size_t i = 1; i < hits.size(); ++i) {
      const Hit& a = hits[i];
      const Hit& b = hits[best];
      if (scored && a.loss != b.loss) {
        if (a.loss > b.loss) best = i;
        continue;
      }
      if (a.left != b.left) {
        if (a.left < b.left) best = i;
        continue;
      }
      if (a.opens < b.opens) best = i;
    }
    return best;
  }

  // What the hits must cost together: a set of them that share no open axis, taken greedily,
  // the dearest first. Each needs one of its own open axes to give up its best option.
  double loss_of(std::vector<Hit>& hits) const {
    std::vector<std::size_t> order(hits.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return hits[a].loss > hits[b].loss; });
    std::vector<char> used(axes_.size(), 0);
    double sum = 0;
    for (const std::size_t at : order) {
      const Hit& h = hits[at];
      if (h.loss <= 0) break;
      if (h.opens > 6) continue;  // its open axes are not all listed
      bool clear = true;
      for (int k = 0; k < h.opens && clear; ++k) clear = used[static_cast<std::size_t>(h.open[static_cast<std::size_t>(k)])] == 0;
      if (!clear) continue;
      for (int k = 0; k < h.opens; ++k) used[static_cast<std::size_t>(h.open[static_cast<std::size_t>(k)])] = 1;
      sum += h.loss;
    }
    return sum;
  }

  std::uint32_t heat_of(const Axis& a, std::size_t v) const { return heat_[a.offset * 64 + v]; }

  // choose(), but among the options that fit an axis the one the fewest causes name.
  std::vector<int> choose_calm(const Box& box) const {
    const std::size_t k = axes_.size();
    std::vector<int> x(k, -1);
    std::vector<int> forced(k, -1);
    std::vector<char> must_play(k, 0);
    for (std::size_t i = 0; i < k; ++i) {
      const Axis& a = axes_[i];
      if (forced[i] >= 0 && has(box, a, forced[i])) {
        x[i] = forced[i];
        continue;
      }
      const auto fits = [&](int v) {
        const Value& val = a.values[static_cast<std::size_t>(v)];
        switch (val.kind) {
          case Kind::Pass: return must_play[i] == 0;
          case Kind::Depart:
          case Kind::Arrive: {
            const auto j = static_cast<std::size_t>(val.partner);
            if (j < i) return x[j] == val.partner_value;
            return forced[j] < 0 && has(box, axes_[j], val.partner_value);
          }
          case Kind::Branch:
            if (val.partner >= 0 && static_cast<std::size_t>(val.partner) < i) return x[static_cast<std::size_t>(val.partner)] != 0;
            return true;
          case Kind::Physical: return true;
        }
        return true;
      };
      const bool play_first = a.required || must_play[i] != 0;
      int pick = -1;
      long long best = 0;
      int spare = -1;
      for (std::size_t w = 0; w < a.words; ++w) {
        for (std::uint64_t b = box[a.offset + w]; b != 0; b &= b - 1) {
          const int v = static_cast<int>(w * 64 + static_cast<std::size_t>(std::countr_zero(b)));
          if (spare < 0) spare = v;
          if (!fits(v)) continue;
          // Plain moves before the others at equal heat, a pass before a move on an optional board.
          const Kind kind = a.values[static_cast<std::size_t>(v)].kind;
          long long key = static_cast<long long>(heat_of(a, static_cast<std::size_t>(v))) * 8;
          if (kind == Kind::Pass) key += play_first ? (1LL << 40) : 0;
          else key += kind == Kind::Physical ? 1 : (kind == Kind::Branch ? 3 : 2);
          if (pick < 0 || key < best) {
            pick = v;
            best = key;
          }
        }
      }
      if (pick < 0) pick = spare;
      x[i] = pick;
      const Value& val = a.values[static_cast<std::size_t>(pick)];
      if ((val.kind == Kind::Depart || val.kind == Kind::Arrive) && static_cast<std::size_t>(val.partner) > i) {
        forced[static_cast<std::size_t>(val.partner)] = val.partner_value;
      }
      if (val.kind == Kind::Branch && val.partner >= 0 && static_cast<std::size_t>(val.partner) > i) {
        must_play[static_cast<std::size_t>(val.partner)] = 1;
      }
    }
    return x;
  }

  // best_point(), a tie between equal options going to the one the fewest causes name.
  void best_point_calm(const Box& box, std::vector<int>& x) const {
    x.assign(axes_.size(), -1);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      double best = 0;
      std::uint32_t heat = 0;
      for (std::size_t w = 0; w < a.words; ++w) {
        for (std::uint64_t b = box[a.offset + w]; b != 0; b &= b - 1) {
          const std::size_t v = w * 64 + static_cast<std::size_t>(std::countr_zero(b));
          const double s = scores_[i][v];
          const std::uint32_t h = heat_of(a, v);
          if (x[i] < 0 || s > best || (s == best && h < heat)) {
            x[i] = static_cast<int>(v);
            best = s;
            heat = h;
          }
        }
      }
    }
  }

  // The depth-first search over the same boxes, with the store.
  void search_causes() {
    const auto t0 = std::chrono::steady_clock::now();
    const auto before = proto::counters;
    search_causes_timed();
    note_work(t0, before);
  }
  void search_causes_timed() {
    start_causes();
    bool stopped = false;
    std::vector<Box> stack;
    stack.push_back(ranged_box());
    Region region;
    std::vector<Hit> hits;
    while (!stack.empty()) {
      if (!budget_.hold(run_.held() + stack.size(), run_.held_bytes()) || !budget_.spend()) {
        stopped = true;
        break;
      }
      ++proto::counters.boxes;
      Box box = std::move(stack.back());
      stack.pop_back();
      uncounted_known_ = false;
      fix_known_ = false;
      const std::size_t base = stack.size();
      const auto marked = [&] {
        if (!redo_less()) return;
        for (std::size_t q = base; q < stack.size(); ++q) mark(stack[q], box);
      };
      if (!narrow(box) || (ranged() && !(narrow_range(box) && narrow_slots(box)))) {
        ++proto::counters.dead;
        continue;
      }
      std::vector<int> x = proto::options.calm ? choose_calm(box) : choose(box);
      if (ranged()) into_range(box, x);
      hits_of(x, box, false, hits);
      if (!hits.empty()) {
        ++proto::counters.direct;
        region_of(hits[pick_hit(hits, false)], x, box, false, region);
        subtract(box, region, axes_, stack); marked();
        continue;
      }
      if (ranged()) {
        region.clear();
        if (j6_cycle_region(x, region)) {
          learn(region);
          subtract(box, region, axes_, stack); marked();
          continue;
        }
        unmet_ = Unmet{};
        if (!order_possible(x, box, region)) {
          ++proto::counters.closed;
          ++run_.stats.unrealised;
          if (unmet_.known) split_unmet(box, stack);
          else subtract(box, region, axes_, stack); marked();
          continue;
        }
        if (slots_on() && !slots_possible(x, region)) {
          ++proto::counters.matched;
          split_slots(box, region, stack); marked();
          continue;
        }
      }
      const Feasibility f = orders_mode() ? Feasibility::Unknown : feasible(box, abstract_);
      if (orders_mode()) abstract_.steps = 0;
      proto::counters.abstract_nodes += abstract_.steps;
      if (!budget_.spend_many(abstract_.steps)) {
        stopped = true;
        break;
      }
      if (f == Feasibility::No) continue;
      region.clear();
      learned_ = 0;
      if (!judge(x, box, region)) {
        stopped = true;
        break;
      }
      if (learned_ > 0) {
        stack.push_back(std::move(box));  // narrowed again, now that its failure is known
        continue;
      }
      ++run_.stats.regions;
      subtract(box, region, axes_, stack); marked();
    }
    run_.stats.exhaustive = !stopped && stack.empty();
    run_.stats.seconds = budget_.seconds();
  }

  // One best-first step with the store.
  Step step_causes() {
    const auto t0 = std::chrono::steady_clock::now();
    const auto before = proto::counters;
    const Step s = step_causes_timed();
    note_work(t0, before);
    return s;
  }
  void note_work(std::chrono::steady_clock::time_point t0, const proto::Counters& before) {
    work_s_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const auto& c = proto::counters;
    my_.boxes += c.boxes - before.boxes;
    my_.judged += c.judged - before.judged;
    my_.closed += c.closed - before.closed;
    my_.legal += c.legal - before.legal;
    my_.orders += c.orders - before.orders;
    my_.nogoods += c.nogoods - before.nogoods;
    my_.cuts += c.order_cuts - before.order_cuts;
  }
  Step step_causes_timed() {
    if (budget_.stopped()) return Step::Stopped;
    if (!pending_ && queue_.empty()) return Step::Done;
    if (!budget_.hold(run_.held(), run_.held_bytes() + queue_bytes())) return Step::Stopped;
    Box box;
    double bound = 0;
    std::vector<int>& x = step_point_;
    const bool resume = pending_.has_value();
    if (resume) {
      box = std::move(pending_->box);
      bound = pending_->bound;
      x = std::move(pending_->x);
      pending_.reset();
      ++run_.stats.resumed;
    } else {
      std::pop_heap(queue_.begin(), queue_.end(), worse);
      Queued top = std::move(queue_.back());
      queue_.pop_back();
      if (!budget_.spend()) {
        queue(std::move(top.box), top.bound);
        return Step::Stopped;
      }
      ++proto::counters.boxes;
      uncounted_known_ = false;
      fix_known_ = false;
      if (redo_less() && !ranked_ && ++popped_ > 32) build_ranks();
      if (!narrow(top.box) || (ranged() && !(narrow_range(top.box) && narrow_slots(top.box)))) {
        ++proto::counters.dead;
        return Step::Progress;
      }
      parent_ = &top.box;
      double sum = 0;
      if (ranged()) {
        sum = best_in_range(top.box, &x);
      } else {
        if (proto::options.calm_best) best_point_calm(top.box, x);
        else best_point(top.box, x);
        sum = score_of(x);
      }
      hits_of(x, top.box, true, hits_);
      bound = std::min(top.bound, sum);
      if (proto::options.loss && !hits_.empty() && !(ranged() && early_missed_)) {
        // Exact where every score is an integer (the search's are); else widened by the rounding of the sums.
        const double loss = loss_of(hits_);
        if (loss > 0) bound = std::min(bound, whole_scores_ ? sum - loss : sum - loss + 1e-9 * (std::abs(sum) + loss + 1));
      }
      if (bound < top.bound && !queue_.empty() && bound < queue_.front().bound) {
        ++proto::counters.requeued;
        queue(std::move(top.box), bound);
        return Step::Progress;
      }
      if (!hits_.empty()) {
        ++proto::counters.direct;
        region_of(hits_[pick_hit(hits_, true)], x, top.box, true, step_region_);
        std::vector<Box>& rest = step_rest_;
        rest.clear();
        subtract(top.box, step_region_, axes_, rest);
        for (Box& r : rest) push_child(std::move(r), bound);
        return Step::Progress;
      }
      if (ranged()) {
        // The creation orders: a cycle of branches each needing the next first; then the obligations.
        step_region_.clear();
        std::vector<Box>& rest = step_rest_;
        rest.clear();
        if (j6_cycle_region(x, step_region_)) {
          learn(step_region_);
          subtract(top.box, step_region_, axes_, rest);
        } else {
          unmet_ = Unmet{};
          if (order_possible(x, top.box, step_region_)) {
            if (!slots_on() || slots_possible(x, step_region_)) goto judged;
            ++proto::counters.matched;
            split_slots(top.box, step_region_, rest);
            for (Box& r : rest) push_child(std::move(r), bound);
            return Step::Progress;
          }
          ++proto::counters.closed;
          ++run_.stats.unrealised;
          if (unmet_.known) split_unmet(top.box, rest);
          else subtract(top.box, step_region_, axes_, rest);
        }
        for (Box& r : rest) push_child(std::move(r), bound);
        return Step::Progress;
      }
    judged:
      box = std::move(top.box);
      const Feasibility f = orders_mode() ? Feasibility::Unknown : feasible(box, abstract_);
      if (orders_mode()) abstract_.steps = 0;
      proto::counters.abstract_nodes += abstract_.steps;
      if (!budget_.spend_many(abstract_.steps)) {
        queue(std::move(box), bound);
        return Step::Stopped;
      }
      if (f == Feasibility::No) return Step::Progress;
    }
    parent_ = &box;
    scored_ = true_score_of(x);
    if (!whole_scores_ && !true_scores_.empty()) bound = std::max(bound, scored_);
    Region& region = step_region_;
    region.clear();
    run_.cap = run_.found() + realisations_per_step.load(std::memory_order_relaxed);
    run_.reached_cap = false;
    learned_ = 0;
    if (!judge(x, box, region, resume)) {
      if (budget_.stopped()) {
        queue(std::move(box), bound);
        return Step::Stopped;
      }
      run_.reached_cap = false;
      pending_ = Pending{bound, std::move(box), std::move(x)};
      return Step::Progress;
    }
    if (learned_ > 0) {
      queue(std::move(box), bound);
      return Step::Progress;
    }
    ++run_.stats.regions;
    std::vector<Box>& rest = step_rest_;
    rest.clear();
    subtract(box, region, axes_, rest);
    for (Box& r : rest) push_child(std::move(r), bound);
    return Step::Progress;
  }

  // ==== PROTOTYPE: how many timelines a box's turns create ==============================================
  // One more word at a box's end: the least and the most creations. subtract() copies it with the rest.
  Box ranged_box() const {
    Box box = full_box();
    if (!ranged()) return box;
    Box with(redo_less() ? words_ + 2 + dirty_words_ : words_ + 1, 0);
    for (std::size_t w = 0; w < words_; ++w) with[w] = box[w];
    if (redo_less()) {
      for (std::size_t i = 0; i < axes_.size(); ++i) with[dirty_at() + i / 64] |= std::uint64_t{1} << (i % 64);
    }
    set_range(with, 0, static_cast<int>(axes_.size()));
    set_early(with, kNoEarly);
    return with;
  }
  bool ranged() const { return orders_mode() && proto::options.range; }
  int least_of(const Box& box) const { return static_cast<int>(box[words_] & 0xffffu); }
  int most_of(const Box& box) const { return static_cast<int>((box[words_] >> 16) & 0xffffu); }
  static constexpr int kNoEarly = std::numeric_limits<int>::max();
  // Some board of the box's turns creates a timeline whose first board is before this half-turn (kNoEarly: no such demand).
  int early_of(const Box& box) const {
    const auto e = static_cast<std::uint32_t>(box[words_] >> 32);
    return e == 0xffffffffu ? kNoEarly : static_cast<int>(static_cast<std::int64_t>(e) - (std::int64_t{1} << 30));
  }
  void set_early(Box& box, int h) const {
    const std::uint32_t e = h == kNoEarly ? 0xffffffffu : static_cast<std::uint32_t>(static_cast<std::int64_t>(h) + (std::int64_t{1} << 30));
    box[words_] = (box[words_] & 0xffffffffu) | (static_cast<std::uint64_t>(e) << 32);
  }
  bool is_early(std::size_t i, std::size_t v, int h) const {
    if (axes_[i].values[v].kind != Kind::Branch || created_at(axes_[i].values[v]) >= h) return false;
    return !uncounted_known_ || ((uncounted_[axes_[i].offset + v / 64] >> (v % 64)) & 1) == 0;
  }
  void set_range(Box& box, int least, int most) const { box[words_] = (box[words_] & ~std::uint64_t{0xffffffffu}) | static_cast<std::uint64_t>(static_cast<std::uint32_t>(least)) | (static_cast<std::uint64_t>(static_cast<std::uint32_t>(most)) << 16); }

  double seen_score(std::size_t i, std::size_t v) const {
    return creation_price_ != 0 && axes_[i].values[v].kind == Kind::Branch ? scores_[i][v] - creation_price_ : scores_[i][v];
  }
  void push_child(Box box, double bound) {
    if (redo_less()) mark(box, *parent_);
    const double b = ranged() ? child_bound(box) : bound_of(box);
    if (b == -std::numeric_limits<double>::infinity()) return;
    queue(std::move(box), std::min(bound, b));
  }
  double child_bound(const Box& box) {
    const double keep = creation_price_;
    const double b = best_in_range(box, nullptr);
    creation_price_ = keep;
    return b;
  }

  // The box's best sum with a number of creations in its range, exact: each board's best creation against its
  // best other option, the greatest gains taken. creation_price_ is the gain of the first one refused (or of the
  // last one forced): with it taken off every creation the axes are independent again, which the losses need.
  double best_in_range(const Box& box, std::vector<int>* x) {
    struct Gain {
      double gain;
      std::size_t axis;
      bool lower;  // the creation is the lower option: best_point() would take it on an equal score
    };
    static thread_local std::vector<Gain> gains;
    gains.clear();
    const double none = -std::numeric_limits<double>::infinity();
    if (x == nullptr) x = &range_point_;
    x->assign(axes_.size(), -1);
    range_branch_.assign(axes_.size(), -1);
    int forced = 0;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      double sb = none, sn = none;
      int vb = -1, vn = -1;
      if (ranked_) {
        vn = best_ranked(box, i, false);
        vb = best_ranked(box, i, true);
        if (vn >= 0) sn = scores_[i][static_cast<std::size_t>(vn)];
        if (vb >= 0) sb = scores_[i][static_cast<std::size_t>(vb)];
      }
      for (std::size_t w = 0; w < a.words && !ranked_; ++w) {
        for (std::uint64_t b = box[a.offset + w]; b != 0; b &= b - 1) {
          const auto v = w * 64 + static_cast<std::size_t>(std::countr_zero(b));
          const double s = scores_[i][v];
          if (a.values[v].kind == Kind::Branch) {
            if (vb < 0 || s > sb) { sb = s; vb = static_cast<int>(v); }
          } else if (vn < 0 || s > sn) {
            sn = s;
            vn = static_cast<int>(v);
          }
        }
      }
      if (vb < 0 && vn < 0) return none;
      if (vn < 0) {
        ++forced;
        (*x)[i] = vb;
        continue;
      }
      (*x)[i] = vn;
      if (vb >= 0) {
        range_branch_[i] = vb;
        // An equal gain counts as one where the creation is the lower option, as best_point's ties go.
        gains.push_back(Gain{sb - sn, i, vb < vn});
      }
    }
    creation_price_ = 0;
    early_missed_ = false;
    const int least = least_of(box), most = most_of(box);
    if (forced > most || forced + static_cast<int>(gains.size()) < least) return none;
    if (redo_less() && early_of(box) == kNoEarly) {
      int n = forced;
      for (const Gain& g : gains) n += (g.gain > 0 || (g.gain == 0 && g.lower)) ? 1 : 0;
      if (n >= least && n <= most) {  // the range asks nothing: every creation that gains, in any order
        for (const Gain& g : gains) {
          if (g.gain > 0 || (g.gain == 0 && g.lower)) (*x)[g.axis] = range_branch_[g.axis];
        }
        return score_of(*x);
      }
    }
    std::stable_sort(gains.begin(), gains.end(), [](const Gain& a, const Gain& b) { return a.gain != b.gain ? a.gain > b.gain : a.lower && !b.lower; });
    int taken = 0;
    const auto free = [&gains](int t) {
      const Gain& g = gains[static_cast<std::size_t>(t)];
      return g.gain > 0 || (g.gain == 0 && g.lower);
    };
    while (taken < static_cast<int>(gains.size()) && free(taken)) ++taken;
    if (forced + taken > most) {
      taken = most - forced;
      creation_price_ = gains[static_cast<std::size_t>(taken)].gain;
    } else if (forced + taken < least) {
      taken = least - forced;
      creation_price_ = gains[static_cast<std::size_t>(taken) - 1].gain;
    }
    for (int t = 0; t < taken; ++t) {
      const Gain& g = gains[static_cast<std::size_t>(t)];
      (*x)[g.axis] = range_branch_[g.axis];
    }
    if (const int h = early_of(box); h != kNoEarly && !demand_early(box, h, *x, forced + taken, most, taken > 0 ? gains[static_cast<std::size_t>(taken) - 1].gain : 0,
                                                                    taken > 0 ? static_cast<int>(gains[static_cast<std::size_t>(taken) - 1].axis) : -1)) {
      return none;
    }
    return score_of(*x);  // summed axis by axis, as a turn's score is
  }

  // `x`, the box's best point under its range, changed the least that makes some board create before `h`: an early
  // creation in place of another option, and one creation fewer elsewhere (the last taken) where the range or its gain
  // asks it. Exact: with the early board fixed, the others' best is again the greatest gains. False: no board can.
  bool demand_early(const Box& box, int h, std::vector<int>& x, int count, int most, double last_gain, int last_axis) {
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      if (is_early(i, static_cast<std::size_t>(x[i]), h)) return true;
    }
    early_missed_ = true;
    double least_cost = 0;
    int at = -1, value = -1;
    bool drop = false;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      int ve = -1;
      for (std::size_t w = 0; w < a.words; ++w) {
        for (std::uint64_t b = box[a.offset + w] & branch_mask_[a.offset + w]; b != 0; b &= b - 1) {
          const auto v = w * 64 + static_cast<std::size_t>(std::countr_zero(b));
          if (is_early(i, v, h) && (ve < 0 || scores_[i][v] > scores_[i][static_cast<std::size_t>(ve)])) ve = static_cast<int>(v);
        }
      }
      if (ve < 0) continue;
      double cost = scores_[i][static_cast<std::size_t>(x[i])] - scores_[i][static_cast<std::size_t>(ve)];
      bool remove = false;
      if (value_of(x, i).kind != Kind::Branch) {
        remove = count + 1 > most || (last_axis >= 0 && last_gain < 0);
        if (remove && last_axis < 0) continue;
        if (remove) cost += last_gain;
      }
      if (at < 0 || cost < least_cost) {
        least_cost = cost;
        at = static_cast<int>(i);
        value = ve;
        drop = remove;
      }
    }
    if (at < 0) return false;
    if (drop) {  // the last creation taken goes back to its board's best other option
      const auto j = static_cast<std::size_t>(last_axis);
      const Axis& a = axes_[j];
      int vn = -1;
      for (std::size_t w = 0; w < a.words; ++w) {
        for (std::uint64_t b = box[a.offset + w] & ~branch_mask_[a.offset + w]; b != 0; b &= b - 1) {
          const auto v = w * 64 + static_cast<std::size_t>(std::countr_zero(b));
          if (vn < 0 || scores_[j][v] > scores_[j][static_cast<std::size_t>(vn)]) vn = static_cast<int>(v);
        }
      }
      x[j] = vn;
    }
    x[static_cast<std::size_t>(at)] = value;
    return true;
  }

  // The boards that must create, or cannot, against the range.
  bool narrow_range(Box& box) {
    int forced = 0, able = 0;
    range_kind_.assign(axes_.size(), 0);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      bool branch = false, other = false;
      for (std::size_t w = 0; w < a.words; ++w) {
        const std::uint64_t b = box[a.offset + w];
        const std::uint64_t m = branch_mask_[a.offset + w];
        branch = branch || (b & m) != 0;
        other = other || (b & ~m) != 0;
      }
      if (branch) ++able;
      if (branch && !other) ++forced;
      range_kind_[i] = static_cast<char>((branch ? 1 : 0) | (other ? 2 : 0));
    }
    const int least = least_of(box), most = most_of(box);
    if (forced > most || able < least) return false;
    if (able > forced && (forced == most || able == least)) {
      for (std::size_t i = 0; i < axes_.size(); ++i) {
        if (range_kind_[i] != 3) continue;
        const Axis& a = axes_[i];
        for (std::size_t w = 0; w < a.words; ++w) {
          const std::uint64_t m = branch_mask_[a.offset + w];
          box[a.offset + w] &= forced == most ? ~m : m;
        }
      }
      if (!narrow(box)) return false;
    }
    if (slots_on() && !slot_causes_.empty() && !uncounted_known_) return true;  // narrow_slots() reads the demand
    return early_of(box) == kNoEarly || narrow_early(box);
  }
  // The one board that can create early enough must; a board that can do nothing else meets the demand.
  bool narrow_early(Box& box) {
    const int h = early_of(box);
    std::size_t only = 0;
    int able = 0;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      bool early = false, other = false;
      for (std::size_t w = 0; w < a.words; ++w) {
        for (std::uint64_t b = box[a.offset + w]; b != 0; b &= b - 1) {
          const bool e = is_early(i, w * 64 + static_cast<std::size_t>(std::countr_zero(b)), h);
          early = early || e;
          other = other || !e;
          if (early && other) break;
        }
        if (early && other) break;
      }
      if (!early) continue;
      if (!other) {
        set_early(box, kNoEarly);
        return true;
      }
      ++able;
      only = i;
    }
    if (able == 0) return false;
    if (able > 1) return true;
    const Axis& a = axes_[only];
    for (std::size_t w = 0; w < a.words; ++w) {
      std::uint64_t keep = 0;
      for (std::uint64_t b = box[a.offset + w]; b != 0; b &= b - 1) {
        const auto v = w * 64 + static_cast<std::size_t>(std::countr_zero(b));
        if (is_early(only, v, h)) keep |= std::uint64_t{1} << (v % 64);
      }
      box[a.offset + w] = keep;
    }
    set_early(box, kNoEarly);
    return narrow(box) && narrow_range(box);
  }
  void build_branch_mask() {
    branch_mask_.assign(words_, 0);
    for (const Axis& a : axes_) {
      for (std::size_t v = 0; v < a.values.size(); ++v) {
        if (a.values[v].kind == Kind::Branch) branch_mask_[a.offset + v / 64] |= std::uint64_t{1} << (v % 64);
      }
    }
  }

  // Why no order of a point's creations meets the obligations, as a statement about the whole box: board `last`
  // left, no creation before half-turn h, and a number of creations from r (when `last` counts) to K.
  struct Unmet {
    bool known = false;
    std::size_t last = 0;
    int r = 0;
    int h = 0;
    int K = 0;
  };
  // The box less those turns, as disjoint boxes, the likeliest last.
  void split_unmet(const Box& box, std::vector<Box>& out) const {
    const Unmet& u = unmet_;
    const Axis& last = axes_[u.last];
    const int least = least_of(box), most = most_of(box);
    Box left = box;  // `last` on Pass
    for (std::size_t w = 0; w < last.words; ++w) left[last.offset + w] = 0;
    left[last.offset] = 1;
    if (proto::options.early) {
      // `last` left and from r to K creations: only a creation before h, at a place that counts, meets the obligations.
      const int lo = std::max(least, u.r), hi = std::min(most, u.K);
      if (max_last_active_ >= 1 && lo <= hi) {
        Box early = left;
        set_range(early, lo, hi);
        set_early(early, std::min(early_of(box), u.h));
        out.push_back(std::move(early));
      }
    } else if (max_last_active_ >= 1) {
      for (std::size_t i = 0; i < axes_.size(); ++i) {
        if (i == u.last) continue;
        const Axis& a = axes_[i];
        Box early = left;
        bool any = false, rest = false;
        for (std::size_t w = 0; w < a.words; ++w) {
          std::uint64_t m = 0;
          for (std::uint64_t b = left[a.offset + w] & branch_mask_[a.offset + w]; b != 0; b &= b - 1) {
            const auto v = w * 64 + static_cast<std::size_t>(std::countr_zero(b));
            if (created_at(a.values[v]) < u.h) m |= std::uint64_t{1} << (v % 64);
          }
          early[a.offset + w] = left[a.offset + w] & m;
          left[a.offset + w] &= ~m;
          any = any || early[a.offset + w] != 0;
          rest = rest || left[a.offset + w] != 0;
        }
        if (any) out.push_back(std::move(early));
        if (!rest) {  // every option of this board creates early
          left[last.offset] = 0;
          break;
        }
      }
    }
    if (left[last.offset] != 0) {
      if (std::max(least, u.K + 1) <= most) {
        Box more = left;
        set_range(more, std::max(least, u.K + 1), most);
        out.push_back(std::move(more));
      }
      if (u.r - 1 >= least) {
        Box fewer = left;
        set_range(fewer, least, std::min(most, u.r - 1));
        out.push_back(std::move(fewer));
      }
    }
    Box played = box;
    played[last.offset] &= ~std::uint64_t{1};
    bool any = false;
    for (std::size_t w = 0; w < last.words; ++w) any = any || played[last.offset + w] != 0;
    if (any) out.push_back(std::move(played));
  }

  // A point of the box brought within its range (depth-first).
  void into_range(const Box& box, std::vector<int>& x) const {
    std::size_t kept = axes_.size();
    if (const int h = early_of(box); h != kNoEarly) {
      for (std::size_t i = 0; i < axes_.size() && kept == axes_.size(); ++i) {
        if (is_early(i, static_cast<std::size_t>(x[i]), h)) kept = i;
      }
      if (kept == axes_.size()) {
        int pick = -1;
        std::uint32_t heat = 0;
        for (std::size_t i = 0; i < axes_.size(); ++i) {
          const Axis& a = axes_[i];
          for (std::size_t w = 0; w < a.words; ++w) {
            for (std::uint64_t b = box[a.offset + w] & branch_mask_[a.offset + w]; b != 0; b &= b - 1) {
              const auto v = w * 64 + static_cast<std::size_t>(std::countr_zero(b));
              if (!is_early(i, v, h) || (pick >= 0 && heat_of(a, v) >= heat)) continue;
              pick = static_cast<int>(v);
              heat = heat_of(a, v);
              kept = i;
            }
          }
        }
        if (pick >= 0) x[kept] = pick;
      }
    }
    int n = 0;
    for (std::size_t i = 0; i < axes_.size(); ++i) n += value_of(x, i).kind == Kind::Branch ? 1 : 0;
    const int least = least_of(box), most = most_of(box);
    for (std::size_t i = 0; i < axes_.size() && (n > most || n < least); ++i) {
      if (i == kept) continue;
      const bool is = value_of(x, i).kind == Kind::Branch;
      if (is != (n > most)) continue;
      const Axis& a = axes_[i];
      int pick = -1;
      std::uint32_t heat = 0;
      for (std::size_t w = 0; w < a.words; ++w) {
        const std::uint64_t m = is ? ~branch_mask_[a.offset + w] : branch_mask_[a.offset + w];
        for (std::uint64_t b = box[a.offset + w] & m; b != 0; b &= b - 1) {
          const auto v = w * 64 + static_cast<std::size_t>(std::countr_zero(b));
          if (pick < 0 || heat_of(a, v) < heat) {
            pick = static_cast<int>(v);
            heat = heat_of(a, v);
          }
        }
      }
      if (pick < 0) continue;
      x[i] = pick;
      n += is ? -1 : 1;
    }
  }

  double creation_price_ = 0;
  bool early_missed_ = false;
  // Of the box in hand (and its children): the creations every place that counts is closed to. See narrow_slots().
  std::vector<std::uint64_t> uncounted_;
  bool uncounted_known_ = false;
  std::vector<std::uint64_t> branch_mask_;
  mutable std::vector<char> range_kind_;
  std::vector<int> range_branch_;
  std::vector<int> range_point_;
  Unmet unmet_;

  // ==== PROTOTYPE: the creation orders =============================================================
  bool orders_mode() const { return proto::options.on && proto::options.orders && regime_ == Regime::FreeOrder; }

  // The branch axes that must be created before axis i's branch, i's own included: its J6 chain.
  int chain_of(const std::vector<int>& x, std::size_t i) const {
    int n = 1;
    std::size_t at = i;
    while (n <= static_cast<int>(axes_.size())) {
      const Value& v = value_of(x, at);
      if (v.partner < 0) break;
      const auto p = static_cast<std::size_t>(v.partner);
      if (value_of(x, p).kind != Kind::Branch) break;
      at = p;
      ++n;
    }
    return n;
  }
  int created_at(const Value& v) const { return moves_[static_cast<std::size_t>(v.move)].to_half_turn + 1; }

  // Whether some order of x's creations meets the obligations. All that the order decides is which
  // of the new boards count for the present: those among the first max_last_active_. If none:
  // `region` is the cause - a board that counts left unplayed, enough creations for it to count, and
  // no counting new board before it.
  bool order_possible(const std::vector<int>& x, const Box& box, Region& region) {
    need_rescue_ = false;
    rescuer_.assign(axes_.size(), 0);
    Bits played((axes_.size() + 63) / 64, 0);
    int n = 0;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      if (x[i] != 0) set_bit(played, static_cast<int>(i));
      n += value_of(x, i).kind == Kind::Branch ? 1 : 0;
    }
    if (met(played, n, kNever)) return true;
    if (!in_present_) {
      single_point(x, region);
      unrealised_region(x, box, region);
      return false;
    }
    int h = kNever;
    std::size_t last = axes_.size();
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      if (counts_from_[i] > n || x[i] != 0) continue;
      // The earliest; of equals, the one that needs the fewest creations to count.
      if (axes_[i].head < h || (axes_[i].head == h && counts_from_[i] < counts_from_[last])) {
        h = axes_[i].head;
        last = i;
      }
    }
    bool any = false;
    bool deep = false;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Value& v = value_of(x, i);
      if (max_last_active_ < 1 || !(ranged() && proto::options.early ? is_early(i, static_cast<std::size_t>(x[i]), h) : v.kind == Kind::Branch && created_at(v) < h)) continue;
      if (chain_of(x, i) <= max_last_active_) {
        rescuer_[i] = 1;
        any = true;
      } else {
        deep = true;
      }
    }
    if (any) {
      need_rescue_ = true;
      return true;
    }
    if (last == axes_.size() || deep) {
      unrealised_region(x, box, region);
      return false;
    }
    if (ranged()) {
      int K = n;
      const auto holds = [&](int k) {
        if (o_base(k) < h) return false;
        for (std::size_t i = 0; i < axes_.size(); ++i) {
          if (counts_from_[i] > n && counts_from_[i] <= k && axes_[i].head < h) return false;
        }
        return true;
      };
      while (K < static_cast<int>(axes_.size()) && holds(K + 1)) ++K;
      unmet_ = Unmet{true, last, counts_from_[last], h, K};
      return false;
    }
    // Would more creations than x's bring an earlier board into the present's count?
    bool tight = false;
    for (std::size_t r = static_cast<std::size_t>(n) + 1; r < o_base_.size(); ++r) tight = tight || o_base_[r] < h;
    for (std::size_t i = 0; i < axes_.size(); ++i) tight = tight || (counts_from_[i] > n && counts_from_[i] != kNever && axes_[i].head < h);
    region.clear();
    region.restrict(static_cast<int>(last), only(axes_[last], 0));
    // The creations it needs to count: of x's branches, those with the most branches in the box.
    std::vector<std::size_t> branches;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      if (value_of(x, i).kind == Kind::Branch) branches.push_back(i);
    }
    const auto late = [&](const Value& w) { return w.kind == Kind::Branch && (max_last_active_ < 1 || created_at(w) >= h); };
    std::vector<double> kept(axes_.size(), 0);
    for (const std::size_t i : branches) {
      kept[i] = static_cast<double>(count_common(box, axes_[i], values_where(axes_[i], late))) / static_cast<double>(count_in_box(box, axes_[i]));
    }
    std::stable_sort(branches.begin(), branches.end(), [&](std::size_t a, std::size_t b) { return kept[a] > kept[b]; });
    std::vector<char> needed(axes_.size(), 0);
    for (int r = 0; r < counts_from_[last]; ++r) needed[branches[static_cast<std::size_t>(r)]] = 1;
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      if (i == last) continue;
      const Axis& a = axes_[i];
      const bool branch = value_of(x, i).kind == Kind::Branch;
      if (needed[i] != 0) {
        region.restrict(static_cast<int>(i), values_where(a, late));
        continue;
      }
      Bits allowed = tight && !branch ? values_where(a, [](const Value& w) { return w.kind != Kind::Branch; })
                                      : values_where(a, [&](const Value& w) { return w.kind != Kind::Branch || late(w); });
      bool whole = true;
      for (std::size_t v = 0; v < a.values.size() && whole; ++v) whole = bit(allowed, static_cast<int>(v));
      if (!whole) region.restrict(static_cast<int>(i), allowed);
    }
    return false;
  }

  // A creation order that failed, as placements: the new boards one royal capture touches, each at its
  // slot (the place in the creation order, which is its timeline's number). An order that keeps them
  // there has the capture. With the capture's constraints on the boards x plays with other moves.
  struct NoGood {
    std::array<std::pair<int, int>, 24> at{};  // (axis, slot)
    int n = 0;
  };
  int slot_of_timeline(int t) const { return t > max_timeline_ ? t - max_timeline_ - 1 : (t < min_timeline_ ? min_timeline_ - 1 - t : -1); }

  bool slot_nogoods(const std::vector<int>& x, const GameState& final_state, Region& out) {
    const Multiverse& mv = final_state.multiverse();
    int examined = 0;
    bool found = false;
    Region r;
    for_each_royal_capture(mv, rules_, opposite(mover_), final_state.inactive_timelines(), [&](const RoyalCapture& c) {
      if (++examined > 64) return true;
      r.clear();
      NoGood g;
      bool fits = true;
      const std::vector<CapturePlace> places = capture_places(c);
      if (slots_on()) learn_slot(places, mv, x);
      for (std::size_t p = 0; p < places.size() && fits; ++p) {
        const CapturePlace& place = places[p];
        const int slot = slot_of_timeline(place.timeline);
        if (slot >= 0) {
          if (g.n == 24) {
            fits = false;
            break;
          }
          g.at[static_cast<std::size_t>(g.n++)] = {placed_[static_cast<std::size_t>(slot)], slot};
          continue;
        }
        const int ai = axis_of(place.timeline);
        if (ai < 0) continue;
        const Axis& a = axes_[static_cast<std::size_t>(ai)];
        if (place.half_turn != a.head + 1) continue;
        const int xi = x[static_cast<std::size_t>(ai)];
        if (!plain_kind(a.values[static_cast<std::size_t>(xi)])) continue;
        const Board* board = mv.board_at(place.timeline, place.half_turn);
        const bool crossed = p != 0 && p + 1 != places.size();
        const Piece seen = board->at(place.square).as_moved();
        Bits allowed(a.words, 0);
        for (std::size_t v = 0; v < a.values.size(); ++v) {
          if (!plain_kind(a.values[v])) continue;
          const Piece here = content(a, static_cast<int>(v), place.square).as_moved();
          if (crossed ? (here.empty() || here == seen) : here == seen) set_bit(allowed, static_cast<int>(v));
        }
        r.restrict(ai, allowed);
      }
      if (!fits) return false;
      nogoods_.push_back(g);
      ++proto::counters.nogoods;
      for (std::size_t i = 0; i < r.axes.size(); ++i) out.restrict(r.axes[i], r.allowed[i]);
      found = true;
      return found && examined >= (slots_on() ? 64 : 8);  // a few are enough
    });
    return found;
  }

  bool placement_fails(int axis, int slot) const {
    for (const NoGood& g : nogoods_) {
      bool has_it = false;
      bool all = true;
      for (int k = 0; k < g.n && all; ++k) {
        const auto [a, s] = g.at[static_cast<std::size_t>(k)];
        if (a == axis && s == slot) has_it = true;
        else all = static_cast<std::size_t>(s) < placed_.size() && placed_[static_cast<std::size_t>(s)] == a;
      }
      if (all && (has_it || g.n == 0)) {
        slot_cut_ = true;
        return true;
      }
    }
    return false;
  }

  // ==== PROTOTYPE: failures that name a place in the creation order =======================================
  struct SlotCause {
    int slot = 0;
    std::size_t values = 0;  // words_ words in slot_words_: branches, of any board, that fail at this place
    std::size_t first = 0;   // its conditions on the boards that stay: slot_axes_, their words in slot_words_
    std::size_t count = 0;
  };
  bool slots_on() const { return ranged() && proto::options.slots; }

  void learn_slot(const std::vector<CapturePlace>& places, const Multiverse& mv, const std::vector<int>& x) {
    if (slot_causes_.size() >= proto::options.most) return;
    int slot = -1;
    for (const CapturePlace& p : places) {
      const int at = slot_of_timeline(p.timeline);
      if (at < 0) continue;
      if (slot >= 0 && at != slot) return;  // two new boards: this order's alone
      slot = at;
    }
    if (slot < 0 || (slot_of_timeline(places.front().timeline) < 0 && slot_of_timeline(places.back().timeline) < 0)) return;
    Region& r = slot_region_;
    r.clear();
    const auto seen_at = [&](const CapturePlace& place) {
      const Board* board = mv.board_at(place.timeline, place.half_turn);
      return board != nullptr ? board->at(place.square).as_moved() : Piece{};
    };
    for (std::size_t p = 0; p < places.size(); ++p) {
      const CapturePlace& place = places[p];
      if (slot_of_timeline(place.timeline) >= 0) continue;
      const int ai = axis_of(place.timeline);
      if (ai < 0) continue;
      const Axis& a = axes_[static_cast<std::size_t>(ai)];
      if (place.half_turn != a.head + 1) continue;
      const bool crossed = p != 0 && p + 1 != places.size();
      const Piece seen = seen_at(place);
      Bits allowed(a.words, 0);
      for (int v = 0; v < static_cast<int>(a.values.size()); ++v) {
        bool ok = false;
        if (v == 0) {
          ok = crossed && rules_.sliders_cross_void;
        } else {
          const Piece here = content(a, v, place.square).as_moved();
          ok = crossed ? (here.empty() || here == seen) : here == seen;
        }
        if (ok) set_bit(allowed, v);
      }
      r.restrict(ai, allowed);
    }
    std::vector<std::uint64_t>& values = slot_values_;
    values.assign(words_, 0);
    for (const Axis& a : axes_) {
      for (std::size_t v = 1; v < a.values.size(); ++v) {
        if (a.values[v].kind != Kind::Branch) continue;
        const Move& m = moves_[static_cast<std::size_t>(a.values[v].move)];
        bool ok = true;
        for (std::size_t p = 0; p < places.size() && ok; ++p) {
          const CapturePlace& place = places[p];
          if (slot_of_timeline(place.timeline) < 0) continue;
          const bool crossed = p != 0 && p + 1 != places.size();
          if (m.to_half_turn + 1 != place.half_turn) {
            ok = crossed && rules_.sliders_cross_void;
            continue;
          }
          const Piece here = new_board_piece(m, place.square);
          const Piece seen = seen_at(place);
          ok = crossed ? (here.empty() || here == seen) : here == seen;
        }
        if (ok) values[a.offset + v / 64] |= std::uint64_t{1} << (v % 64);
      }
    }
    std::string& key = learn_key_;
    key.assign(reinterpret_cast<const char*>(&slot), sizeof(int));
    key.append(reinterpret_cast<const char*>(values.data()), values.size() * sizeof(std::uint64_t));
    std::vector<std::size_t>& order = learn_order_;
    order.resize(r.axes.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(), [&](std::size_t p, std::size_t q) { return r.axes[p] < r.axes[q]; });
    for (const std::size_t i : order) {
      key.append(reinterpret_cast<const char*>(&r.axes[i]), sizeof(int));
      key.append(reinterpret_cast<const char*>(r.allowed[i].data()), r.allowed[i].size() * sizeof(std::uint64_t));
    }
    if (!slot_keys_.insert(key).second) return;
    SlotCause c;
    c.slot = slot;
    c.values = slot_words_.size();
    slot_words_.insert(slot_words_.end(), values.begin(), values.end());
    c.first = slot_axes_.size();
    c.count = order.size();
    for (const std::size_t i : order) {
      slot_axes_.push_back(CauseAxis{r.axes[i], slot_words_.size()});
      slot_words_.insert(slot_words_.end(), r.allowed[i].begin(), r.allowed[i].end());
    }
    slot_causes_.push_back(c);
    slot_high_ = std::max(slot_high_, slot);
    ++slot_new_;
    ++proto::counters.slotted;
    // The rest of this point's orders: every creation of x that the failure names stays out of this place.
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const auto v = static_cast<std::size_t>(x[i]);
      if (((values[axes_[i].offset + v / 64] >> (v % 64)) & 1) == 0) continue;
      NoGood g;
      g.at[0] = {static_cast<int>(i), slot};
      g.n = 1;
      nogoods_.push_back(g);
    }
  }

  // The box less the creations that fail at every place they could take, and less the counts that would fill a place
  // where every creation fails.
  bool narrow_slots(Box& box) {
    if (!slots_on() || slot_causes_.empty()) return true;
    for (;;) {
      uncounted_known_ = false;
      const int most = most_of(box);
      const int limit = std::min(most, slot_high_ + 1);
      if (limit <= 0) return early_of(box) == kNoEarly;  // no creation: no demand for one can be met
      slot_refuted_.assign(static_cast<std::size_t>(limit) * words_, 0);
      for (const SlotCause& c : slot_causes_) {
        if (c.slot >= limit) continue;
        std::size_t open = 0;
        int opens = 0;
        for (std::size_t k = c.first; k < c.first + c.count && opens < 2; ++k) {
          const CauseAxis& ca = slot_axes_[k];
          const Axis& a = axes_[static_cast<std::size_t>(ca.axis)];
          for (std::size_t w = 0; w < a.words; ++w) {
            if ((box[a.offset + w] & ~slot_words_[ca.at + w]) != 0) {
              ++opens;
              open = k;
              break;
            }
          }
        }
        if (opens > 1) continue;
        std::uint64_t* out = &slot_refuted_[static_cast<std::size_t>(c.slot) * words_];
        if (opens == 0) {
          for (std::size_t w = 0; w < words_; ++w) out[w] |= slot_words_[c.values + w];
        } else {  // the one open board: its own creations that keep the condition
          const CauseAxis& ca = slot_axes_[open];
          const Axis& a = axes_[static_cast<std::size_t>(ca.axis)];
          for (std::size_t w = 0; w < a.words; ++w) out[a.offset + w] |= slot_words_[c.values + a.offset + w] & slot_words_[ca.at + w];
        }
      }
      bool changed = false;
      for (int at = 0; at < limit && !changed; ++at) {
        const std::uint64_t* no = &slot_refuted_[static_cast<std::size_t>(at) * words_];
        bool any = false;
        for (std::size_t w = 0; w < words_ && !any; ++w) any = (box[w] & branch_mask_[w] & ~no[w]) != 0;
        if (any) continue;
        if (at < least_of(box)) return false;
        set_range(box, least_of(box), at);
        ++proto::counters.slot_cuts;
        changed = true;
      }
      if (!changed && limit == most) {
        for (std::size_t w = 0; w < words_; ++w) {
          std::uint64_t all = box[w] & branch_mask_[w];
          for (int at = 0; at < limit && all != 0; ++at) all &= slot_refuted_[static_cast<std::size_t>(at) * words_ + w];
          if (all == 0) continue;
          box[w] &= ~all;
          ++proto::counters.slot_cuts;
          changed = true;
        }
      }
      if (!changed) {
        // The creations every place that counts is closed to; then the demand, read with that.
        const int counted = std::min(most, max_last_active_);
        uncounted_.assign(words_, counted <= limit ? ~std::uint64_t{0} : 0);
        for (int at = 0; at < counted && counted <= limit; ++at) {
          for (std::size_t w = 0; w < words_; ++w) uncounted_[w] &= slot_refuted_[static_cast<std::size_t>(at) * words_ + w];
        }
        uncounted_known_ = true;
        if (early_of(box) == kNoEarly) return true;
        const Box was = box;
        if (!narrow_early(box)) return false;
        if (box == was) return true;
        continue;
      }
      if (!narrow(box) || !narrow_range(box)) return false;
    }
  }

  // Whether x's creations can take places no known failure forbids. If not, `region`: with at most as many creations as
  // x has, the boards that fail to share too few places (Hall's condition), and why each place is closed to each.
  bool slots_possible(const std::vector<int>& x, Region& region) {
    slot_at_.clear();
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      if (value_of(x, i).kind == Kind::Branch) slot_at_.push_back(i);
    }
    const std::size_t n = slot_at_.size();
    slot_n_ = static_cast<int>(n);
    slot_why_.assign(n * n, -1);
    if (n == 0 || slot_causes_.empty()) return true;
    bool any = false;
    for (std::size_t k = 0; k < slot_causes_.size(); ++k) {
      const SlotCause& c = slot_causes_[k];
      if (c.slot >= slot_n_) continue;
      bool holds = true;
      for (std::size_t q = c.first; q < c.first + c.count && holds; ++q) {
        const CauseAxis& ca = slot_axes_[q];
        const auto v = static_cast<std::size_t>(x[static_cast<std::size_t>(ca.axis)]);
        holds = ((slot_words_[ca.at + v / 64] >> (v % 64)) & 1) != 0;
      }
      if (!holds) continue;
      for (std::size_t c2 = 0; c2 < n; ++c2) {
        const Axis& a = axes_[slot_at_[c2]];
        const auto v = static_cast<std::size_t>(x[slot_at_[c2]]);
        if (((slot_words_[c.values + a.offset + v / 64] >> (v % 64)) & 1) == 0) continue;
        int& why = slot_why_[c2 * n + static_cast<std::size_t>(c.slot)];
        if (why < 0 || c.count < slot_causes_[static_cast<std::size_t>(why)].count) why = static_cast<int>(k);
        any = true;
      }
    }
    if (!any) return true;
    slot_match_.assign(n, -1);
    for (std::size_t c = 0; c < n; ++c) {
      slot_seen_.assign(n, 0);
      if (place(c, n)) continue;
      // The creations reached from c share the places seen, one too few.
      region.clear();
      std::vector<std::size_t> stuck{c};
      for (std::size_t at = 0; at < n; ++at) {
        if (slot_seen_[at] != 0) stuck.push_back(static_cast<std::size_t>(slot_match_[at]));
      }
      for (const std::size_t c2 : stuck) {
        const Axis& a = axes_[slot_at_[c2]];
        Bits values(a.words, 0);
        for (std::size_t w = 0; w < a.words; ++w) values[w] = branch_mask_[a.offset + w];
        for (std::size_t at = 0; at < n; ++at) {
          if (slot_seen_[at] != 0) continue;
          const int why = slot_why_[c2 * n + at];
          if (why < 0) throw std::logic_error("prototype: a free place was not tried");
          const SlotCause& k = slot_causes_[static_cast<std::size_t>(why)];
          for (std::size_t w = 0; w < a.words; ++w) values[w] &= slot_words_[k.values + a.offset + w];
          for (std::size_t q = k.first; q < k.first + k.count; ++q) {
            const CauseAxis& ca = slot_axes_[q];
            const Axis& b = axes_[static_cast<std::size_t>(ca.axis)];
            Bits allowed(b.words, 0);
            for (std::size_t w = 0; w < b.words; ++w) allowed[w] = slot_words_[ca.at + w];
            region.restrict(ca.axis, allowed);
          }
        }
        region.restrict(static_cast<int>(slot_at_[c2]), values);
      }
      return false;
    }
    return true;
  }
  bool place(std::size_t c, std::size_t n) {
    for (std::size_t at = 0; at < n; ++at) {
      if (slot_seen_[at] != 0 || slot_why_[c * n + at] >= 0) continue;
      slot_seen_[at] = 1;
      if (slot_match_[at] < 0 || place(static_cast<std::size_t>(slot_match_[at]), n)) {
        slot_match_[at] = static_cast<int>(c);
        return true;
      }
    }
    return false;
  }
  // The places slots_possible() found closed to x's creations, for the walk over its orders.
  void known_slots() {
    const auto n = static_cast<std::size_t>(slot_n_);
    if (slot_causes_.empty() || slot_why_.size() != n * n) return;
    for (std::size_t c = 0; c < n; ++c) {
      for (std::size_t at = 0; at < n; ++at) {
        if (slot_why_[c * n + at] < 0) continue;
        NoGood g;
        g.at[0] = {static_cast<int>(slot_at_[c]), static_cast<int>(at)};
        g.n = 1;
        nogoods_.push_back(g);
      }
    }
  }
  // What the failures that close places to x's creations ask of the other boards.
  void slot_conditions(Region& region) const {
    for (const int why : slot_why_) {
      if (why < 0) continue;
      const SlotCause& k = slot_causes_[static_cast<std::size_t>(why)];
      for (std::size_t q = k.first; q < k.first + k.count; ++q) {
        const CauseAxis& ca = slot_axes_[q];
        const Axis& b = axes_[static_cast<std::size_t>(ca.axis)];
        Bits allowed(b.words, 0);
        for (std::size_t w = 0; w < b.words; ++w) allowed[w] = slot_words_[ca.at + w];
        region.restrict(ca.axis, allowed);
      }
    }
  }
  // The box less a failure that holds with at most slot_n_ creations.
  void split_slots(const Box& box, const Region& region, std::vector<Box>& out) const {
    const int least = least_of(box), most = most_of(box);
    if (slot_n_ + 1 <= most) {
      Box more = box;
      set_range(more, std::max(least, slot_n_ + 1), most);
      out.push_back(std::move(more));
    }
    Box few = box;
    set_range(few, least, std::min(most, slot_n_));
    subtract(few, region, axes_, out);
  }

  std::vector<SlotCause> slot_causes_;
  std::vector<CauseAxis> slot_axes_;
  std::vector<std::uint64_t> slot_words_;
  std::unordered_set<std::string> slot_keys_;
  std::vector<std::uint64_t> slot_values_;
  std::vector<std::uint64_t> slot_refuted_;
  std::vector<std::size_t> slot_at_;
  std::vector<int> slot_why_;
  std::vector<int> slot_match_;
  std::vector<char> slot_seen_;
  Region slot_region_;
  int slot_high_ = -1;
  int slot_n_ = 0;
  int slot_new_ = 0;
  mutable bool slot_cut_ = false;  // an order of the point judged was cut by a failure known, not by the rules of the order

  // realise_free's walk, but no order is played that the closed form or a failed placement rules out.
  void realise_slots(const std::vector<int>& x, const Visit& visit, bool& stopped) {
    plan_of(x, plan_);
    const Plan& p = plan_;
    GameState s = s0_;
    std::vector<Move>& seq = seq_;
    seq.clear();
    for (const int q : p.plain) {
      if (!play(s, moves_[static_cast<std::size_t>(q)], seq, stopped)) return;
    }
    std::vector<char>& done = branch_done_;
    done.assign(p.branch_axes.size(), 0);
    placed_.assign(p.branch_axes.size(), -1);
    // The boards that rescue the present first, then the others in axis order.
    slot_order_.clear();
    for (std::size_t b = 0; b < p.branch_axes.size(); ++b) {
      if (rescuer_[p.branch_axes[b]] != 0) slot_order_.push_back(b);
    }
    for (std::size_t b = 0; b < p.branch_axes.size(); ++b) {
      if (rescuer_[p.branch_axes[b]] == 0) slot_order_.push_back(b);
    }
    bool go_on = true;
    slot_step(x, p, s, done, 0, false, seq, visit, stopped, go_on);
  }

  void slot_step(const std::vector<int>& x, const Plan& p, GameState& s, std::vector<char>& done, std::size_t at, bool rescued,
                 std::vector<Move>& seq, const Visit& visit, bool& stopped, bool& go_on) {
    if (at == p.branch_axes.size()) {
      ++proto::counters.leaves;
      if (!s.obligations_met()) {
        ++proto::counters.unmet;
        return;
      }
      if (!reach(s, seq, visit)) go_on = false;
      return;
    }
    for (std::size_t o = first_choice(); o < slot_order_.size() && go_on && !stopped; ++o) {
      const std::size_t b = slot_order_[o];
      if (done[b] != 0) continue;
      const auto axis = static_cast<int>(p.branch_axes[b]);
      const bool saves = rescued || rescuer_[static_cast<std::size_t>(axis)] != 0;
      if (need_rescue_ && !saves) {
        // The slots that count, after this one, must hold a rescuing board and what it needs first.
        bool room = false;
        for (std::size_t c = 0; c < p.branch_axes.size() && !room; ++c) {
          if (rescuer_[p.branch_axes[c]] == 0 || done[c] != 0) continue;
          int left = 0;
          for (std::size_t i = p.branch_axes[c];;) {
            const auto bi = static_cast<std::size_t>(std::find(p.branch_axes.begin(), p.branch_axes.end(), i) - p.branch_axes.begin());
            if (done[bi] == 0 && bi != b) ++left;
            const Value& v = value_of(x, i);
            if (v.partner < 0 || value_of(x, static_cast<std::size_t>(v.partner)).kind != Kind::Branch) break;
            i = static_cast<std::size_t>(v.partner);
          }
          room = static_cast<int>(at) + 1 + left <= max_last_active_;
        }
        if (!room) {
          ++proto::counters.order_cuts;
          continue;
        }
      }
      if (placement_fails(axis, static_cast<int>(at))) {
        ++proto::counters.order_cuts;
        continue;
      }
      GameState t = s;
      const std::size_t mark = seq.size();
      ++proto::counters.branch_tries;
      if (play(t, moves_[static_cast<std::size_t>(value_of(x, p.branch_axes[b]).move)], seq, stopped)) {
        done[b] = 1;
        placed_[at] = axis;
        trail_.push_back(static_cast<std::uint32_t>(o));
        slot_step(x, p, t, done, at + 1, saves, seq, visit, stopped, go_on);
        trail_.pop_back();
        placed_[at] = -1;
        done[b] = 0;
      }
      seq.resize(mark);
      // A failure below may rule out the placements above: go back to the last one that stands.
      if (!go_on || stopped) return;
      for (std::size_t k = 0; k < at; ++k) {
        if (placement_fails(placed_[k], static_cast<int>(k))) return;
      }
    }
  }

  std::vector<NoGood> nogoods_;
  std::vector<int> nogood_plain_;
  std::vector<int> placed_;               // per slot: the axis whose branch is created there, or -1
  std::vector<std::size_t> slot_order_;
  std::vector<char> rescuer_;             // per axis: its new board shifts the present if it counts
  bool need_rescue_ = false;

  // A jump's two halves are taken together, so how its score is divided between the two boards changes
  // no turn's sum, but it changes the bound: a board's best option is one half, and the bound counts it
  // though the other board would rather do something else. Each half is set at its board's best option
  // that is no jump, plus half of what the jump gains (or loses) over those two.
  void level_jumps() {
    true_scores_ = scores_;
    Box box = full_box();
    if (!propagate(box)) return;
    std::vector<double> rest(axes_.size(), 0);
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      bool any = false;
      for (std::size_t v = 0; v < a.values.size(); ++v) {
        const Kind kind = a.values[v].kind;
        if (kind == Kind::Depart || kind == Kind::Arrive || !has(box, a, static_cast<int>(v))) continue;
        if (!any || scores_[i][v] > rest[i]) rest[i] = scores_[i][v];
        any = true;
      }
      if (!any) rest[i] = scores_[i][0];
    }
    for (std::size_t i = 0; i < axes_.size(); ++i) {
      const Axis& a = axes_[i];
      for (std::size_t v = 1; v < a.values.size(); ++v) {
        const Value& w = a.values[v];
        if (w.kind != Kind::Depart) continue;
        const auto j = static_cast<std::size_t>(w.partner);
        const auto u = static_cast<std::size_t>(w.partner_value);
        const double both = scores_[i][v] + scores_[j][u];
        double half = (both - rest[i] - rest[j]) / 2;
        if (whole_scores_) half = std::floor(half);
        scores_[i][v] = rest[i] + half;
        scores_[j][u] = both - scores_[i][v];
      }
    }
  }
  double true_score_of(const std::vector<int>& x) const {
    if (true_scores_.empty()) return score_of(x);
    double sum = 0;
    for (std::size_t i = 0; i < axes_.size(); ++i) sum += true_scores_[i][static_cast<std::size_t>(x[i])];
    return sum;
  }
  std::vector<std::vector<double>> true_scores_;

  bool causes_on_ = false;
  bool whole_scores_ = false;
  int usable_most_ = 24;
  std::size_t learned_ = 0;
  std::vector<Cause> causes_;
  std::vector<CauseAxis> cause_axes_;
  std::vector<std::uint64_t> cause_words_;
  std::unordered_set<std::string> cause_keys_;
  std::vector<std::uint32_t> heat_;  // per value (offset x 64 + index): the causes that name it
  std::vector<std::vector<std::pair<int, Bits>>> pairs_;  // per axis: (j, the values that jump to or from j)
  std::vector<std::vector<std::pair<int, Bits>>> needs_;  // per axis: (j, the branches off j's played board)
  std::vector<std::size_t> learn_order_;
  std::string learn_key_;
  std::vector<Hit> hits_;

  SearchRun& run_;
  const GameState& s0_;
  const RuleOptions& rules_;
  Budgeter budget_;
  Colour mover_;
  std::vector<Axis> axes_;
  std::vector<Move> moves_;
  std::vector<int> axis_of_;
  std::vector<int> heads_;  // the axes' heads, ascending, distinct
  std::vector<int> counts_from_;  // per axis: counts for the present from this creation on
  std::vector<int> o_base_;       // per number of creations: see build()
  int min_timeline_ = 0;
  int max_timeline_ = 0;
  int present_ = 0;
  Regime regime_ = Regime::General;
  bool in_present_ = true;
  std::vector<const Timeline*> reactivated_;
  bool reactivation_threat_ = false;
  int max_last_active_ = 0;
  std::size_t words_ = 0;
  // Fractal (spec 3.3 item 7): the generator's move buffers, kept for its life. scratch_
  // lists the candidates at construction and is the pseudo-legality test's scratch at
  // realisation; seq_ is the sequence a point's realisation plays. Neither is in use
  // by two callers at once: construction ends before realisation begins, and a point
  // is realised to its end before the next.
  static constexpr std::size_t kReservedMoves = 256;
  MoveList scratch_;
  std::vector<Move> seq_;
  // Fractal (spec 3.3 item 6b): the per-step and per-point working memory, kept for
  // the generator's life. Each is cleared, or assigned in full, where its user starts:
  // a best-first step (its point, region and remainder), a judgement (the orders'
  // region) and a realisation (the plan and its flags). None of them runs inside
  // another of its own kind.
  std::vector<int> step_point_;
  Region step_region_;
  std::vector<Box> step_rest_;
  Region order_region_;
  Plan plan_;
  std::vector<char> plain_done_;
  std::vector<char> branch_done_;
  Abstract abstract_;
  // Best-first generation only (t5d/turngen.hpp): each value's score, the
  // queue of boxes, and the score of the point judged last.
  std::vector<std::vector<double>> scores_;
  std::vector<Queued> queue_;
  std::uint64_t next_order_ = 0;
  double scored_ = 0;
  // The point the cap stopped part-way (step_best_first), and the realisation
  // cursor (see "THE REALISATION CURSOR"): the walk's trail, the stopped
  // walk's, whether a resumed walk is still replaying it, and the general
  // regime's tables of the states reached, kept for the point's resume.
  std::optional<Pending> pending_;
  std::vector<std::uint32_t> trail_;
  std::vector<std::uint32_t> resume_;
  bool seeking_ = false;
  TaggedPositionSet general_seen_;
  TaggedPositionSet general_finals_;

  // -- the tables, kept per thread (Fractal, spec 3.3 item 6b) ------------------------------
  //
  // The tables a search builds (its axes and their values, the move table, the scores)
  // and its working memory are lent by a pool kept per thread, and given back emptied,
  // with the room they had grown to. Searches nest - a generator for each node of the
  // engine's search is alive while its children's are - so the pool holds one set for
  // each search that has ended on the thread, up to kMostSpareTables; a search that
  // finds the pool empty starts with empty tables, as every search did before.
  //
  // What a search computes does not change: every table is empty when it is lent, as
  // it was when it was made. Only its capacity can be larger. The queue and the resume
  // cursor are not lent, because the budget counts their capacity (queue_bytes), and a
  // stop must not depend on what ran earlier on the thread. table_bytes() reports the
  // lent tables' capacity: memory the search holds while it lives.
  struct Tables {
    std::vector<Axis> axes;
    std::vector<std::vector<Value>> spare_values;
    std::vector<Move> moves;
    std::vector<int> axis_of, heads, counts_from, o_base;
    std::vector<const Timeline*> reactivated;
    MoveList scratch;
    std::vector<Move> seq;
    std::vector<int> step_point;
    Region step_region;
    std::vector<Box> step_rest;
    Region order_region;
    Plan plan;
    std::vector<char> plain_done, branch_done;
    Abstract abstract;
    std::vector<std::vector<double>> scores;
    std::vector<std::uint32_t> trail;
  };
  static constexpr std::size_t kMostSpareTables = 64;
  static std::vector<std::unique_ptr<Tables>>& spare_tables() {
    thread_local std::vector<std::unique_ptr<Tables>> spare;
    return spare;
  }
  // Each lent member and its place in the tables. (The spare value lists are lent too,
  // apart: emptied one by one as their axes are given back, they are not emptied again.)
  template <class F>
  void each_table(Tables& t, F f) {
    f(axes_, t.axes);
    f(moves_, t.moves);
    f(axis_of_, t.axis_of);
    f(heads_, t.heads);
    f(counts_from_, t.counts_from);
    f(o_base_, t.o_base);
    f(reactivated_, t.reactivated);
    f(scratch_, t.scratch);
    f(seq_, t.seq);
    f(step_point_, t.step_point);
    f(step_region_, t.step_region);
    f(step_rest_, t.step_rest);
    f(order_region_, t.order_region);
    f(plan_, t.plan);
    f(plain_done_, t.plain_done);
    f(branch_done_, t.branch_done);
    f(abstract_, t.abstract);
    f(scores_, t.scores);
    f(trail_, t.trail);
  }
  // Emptied, keeping what each holds room for. (The abstract check sets every table
  // it reads before reading it, and keeps its per-depth lists; its memo table and
  // witness are emptied all the same. The scores' lists are emptied in place.)
  template <class T>
  static void empty_table(std::vector<T>& v) noexcept { v.clear(); }
  static void empty_table(std::vector<std::vector<double>>& v) noexcept {
    for (std::vector<double>& s : v) s.clear();
  }
  static void empty_table(Region& r) noexcept { r.clear(); }
  static void empty_table(Plan& p) noexcept {
    p.plain.clear();
    p.plain_axes.clear();
    p.branch_axes.clear();
  }
  static void empty_table(Abstract& a) noexcept {
    a.failed.clear();
    a.witness.clear();
  }
  void borrow_tables() {
    std::vector<std::unique_ptr<Tables>>& spare = spare_tables();
    if (spare.empty()) return;  // a search's first on this thread, or every set lent
    tables_ = std::move(spare.back());
    spare.pop_back();
    each_table(*tables_, [](auto& mine, auto& kept) {
      using std::swap;
      swap(mine, kept);
    });
    spare_values_.swap(tables_->spare_values);  // the axes' value lists, each empty
  }
  void return_tables() noexcept {
    try {
      for (Axis& a : axes_) {
        a.values.clear();
        spare_values_.push_back(std::move(a.values));
      }
      if (!tables_) tables_ = std::make_unique<Tables>();
      each_table(*tables_, [](auto& mine, auto& kept) {
        empty_table(mine);
        using std::swap;
        swap(mine, kept);
      });
      spare_values_.swap(tables_->spare_values);  // emptied one by one above, so kept as they are
      std::vector<std::unique_ptr<Tables>>& spare = spare_tables();
      if (spare.size() < kMostSpareTables) spare.push_back(std::move(tables_));
    } catch (...) {
      // Out of memory while handing them back: they are freed with the search.
    }
  }
  std::unique_ptr<Tables> tables_;
  std::vector<std::vector<Value>> spare_values_;
};

}  // namespace

void run_hypercuboid(SearchRun& run) { Hyper(run).search(); }

void set_realisations_per_step(std::size_t n) {
  if (n == 0) throw std::invalid_argument("realisations per step: at least 1");
  realisations_per_step.store(n, std::memory_order_relaxed);
}

}  // namespace t5d::detail

// ---- the flat form's turn generator (t5d/turngen.hpp) ---------------------------------------

namespace t5d {

struct TurnGenerator::Impl {
  // The state, then the run reading it, then the search reading both: the
  // generator owns its copy, and never moves (it lives behind a pointer).
  GameState start;
  detail::SearchRun run;
  detail::Hyper hyper;
  TurnUnit unit;
  // Turns found and not yet emitted (one point's actions: equal scores).
  std::vector<GeneratedTurn> ready;
  std::size_t next_ready = 0;
  std::size_t emitted = 0;
  // The successor states collected so far are run.successors[0, next_successor).
  std::size_t next_successor = 0;
  // The successor states' own heap, estimated: each its timeline table and the
  // boards (with their timelines) its action made - the rest is shared.
  std::size_t successor_bytes = 0;
  bool exhausted = false;

  Impl(const GameState& turn_start, TurnUnit u, const SearchBudget& budget)
      : start(turn_start),
        // The run counts the generator's unit: as actions (record() keeps each
        // action key once) or as successors (each state once, with an action
        // reaching it - under Q3's play activation two orders of one set of moves
        // can reach two states, one action key: counted as actions, the second
        // state would have no action kept).
        run(start, budget, std::numeric_limits<std::size_t>::max(),
            u == TurnUnit::Actions ? detail::Unit::Actions : detail::Unit::Successors, true),
        hyper(run),
        unit(u) {}

  // The successor's own heap, estimated: its timeline table and the boards
  // (with their timelines) its action made - the rest is shared.
  std::size_t successor_cost(const GameState& successor) const {
    const Multiverse& mv = successor.multiverse();
    const std::size_t made = mv.board_count() - start.multiverse().board_count();
    return sizeof(GameState) + mv.timelines().size() * sizeof(TimelineRef) + 32 +
           made * (sizeof(Timeline) + sizeof(Board) + 4 * 32) + 128;
  }

  // What the last judged point recorded, as turns. Successors: the run keeps
  // one action per state, parallel to its states (record() may later swap a
  // kept action for another reaching the same state - one already collected,
  // so nothing changes here); the new states' actions are collected. Actions:
  // the actions recorded, then the run's kept listing emptied, its bytes
  // returned.
  void collect() {
    if (unit == TurnUnit::Successors) {
      for (; next_successor < run.actions.size(); ++next_successor) {
        const GameState& result = run.successors[run.results[next_successor]];
        successor_bytes += successor_cost(result);
        ready.push_back(GeneratedTurn{run.actions[next_successor], result, hyper.scored()});
      }
      return;
    }
    for (std::size_t i = 0; i < run.actions.size(); ++i) {
      // What record() counted for the kept action (its key stays counted).
      run.kept_bytes -= std::min(run.kept_bytes, run.actions[i].size() * sizeof(Move) + run.texts[i].size() + 96);
      const std::size_t result = run.results[i];
      if (result >= next_successor) {
        next_successor = result + 1;
        successor_bytes += successor_cost(run.successors[result]);
      }
      ready.push_back(GeneratedTurn{std::move(run.actions[i]), run.successors[result], hyper.scored()});
    }
    run.actions.clear();
    run.texts.clear();
    run.results.clear();
  }

  std::optional<GeneratedTurn> next() {
    while (next_ready == ready.size()) {
      ready.clear();
      next_ready = 0;
      if (exhausted || hyper.stopped()) return std::nullopt;
      using Step = decltype(hyper.step_best_first());
      const Step s = hyper.step_best_first();
      if (s == Step::Done) {
        exhausted = true;
        run.stats.exhaustive = true;
      }
      // A point the budget stopped part-way: under Successors its states' kept
      // actions are not final (record() keeps the least text among the
      // realisations seen), so none of them is emitted - what was emitted is
      // then a prefix of the unstopped generator's turns.
      if (s == Step::Stopped && unit == TurnUnit::Successors) return std::nullopt;
      collect();
    }
    ++emitted;
    return std::move(ready[next_ready++]);
  }
};

static SearchBudget proto_cut(SearchBudget b) {
  b.max_nodes = proto::cut_budget(b.max_nodes);
  return b;
}
TurnGenerator::TurnGenerator(const GameState& turn_start, const TurnScorer& scorer, TurnUnit unit,
                             const SearchBudget& given) {
  if (turn_start.obligations_met()) {
    throw std::invalid_argument("turn generator: not a turn start (its obligations are met, T5)");
  }
  impl_ = std::make_unique<Impl>(turn_start, unit, proto_cut(given));
  if (!impl_->hyper.start_best_first(scorer)) return;  // stopped by the proto_cut(given)
}

TurnGenerator::~TurnGenerator() = default;

std::optional<GeneratedTurn> TurnGenerator::next() { return impl_->next(); }
bool TurnGenerator::exhausted() const noexcept { return impl_->exhausted && impl_->next_ready == impl_->ready.size(); }
bool TurnGenerator::stopped() const noexcept { return impl_->hyper.stopped(); }
std::size_t TurnGenerator::generated() const noexcept { return impl_->emitted; }
double TurnGenerator::bound() const noexcept {
  if (impl_->next_ready < impl_->ready.size()) return impl_->ready[impl_->next_ready].score;
  return impl_->hyper.best_bound();
}
const SearchStats& TurnGenerator::stats() const noexcept { return impl_->run.stats; }
std::size_t TurnGenerator::memory_bytes() const noexcept {
  const Impl& g = *impl_;
  std::size_t ready_bytes = 0;
  for (const GeneratedTurn& t : g.ready) ready_bytes += sizeof(GeneratedTurn) + t.moves.capacity() * sizeof(Move);
  return sizeof(Impl) + g.hyper.queue_bytes() + g.hyper.table_bytes() + g.run.held_bytes() + ready_bytes +
         g.successor_bytes;
}

}  // namespace t5d

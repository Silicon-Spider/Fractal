// Fractal - src/search.cpp
//
// The base of the search of include/fractal/search.hpp (docs/SPEC.md 5.3, 5.4, 5.5, 6.1,
// 6.3): the ordering values, the option scores and what their sums tell, the candidate set,
// the budget rule, and alpha-beta over whole turns with the proof rules, as defined there.
//
// New code written for Fractal, from the spec's text. It calls the rules engine copied from
// Temporal-5D through its public headers only, and implements no rule. The turns it searches
// come from the turn generator, or are the depth-first detector's witness replayed whole and
// submitted under the engine's check ruling; check status is asked only of a node whose
// generator was exhausted with no turn. No floating point decides anything: exact_integer is
// the one place a double from the generator is read, and it only converts an integer.

#include "fractal/search.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

#include "fractal/features.hpp"
#include "t5d/movegen.hpp"

namespace fractal {

namespace {

using t5d::GameState;
using t5d::Move;

// floor(a / b) for b > 0, rounding toward minus infinity.
constexpr std::int64_t floor_div(std::int64_t a, std::int64_t b) noexcept {
  const std::int64_t q = a / b;
  return (a % b != 0 && a < 0) ? q - 1 : q;
}

// a x b into `out` if it stays within `limit` (a, b, limit non-negative).
constexpr bool product_within(std::int64_t a, std::int64_t b, std::int64_t limit, std::int64_t& out) noexcept {
  if (a != 0 && b > limit / a) return false;
  out = a * b;
  return out <= limit;
}

// How often the root asks the detector again, its budget doubled each time (5.4: the root
// always plays a legal turn).
constexpr int kRootDetectorRetries = 40;

constexpr std::uint64_t saturating_add(std::uint64_t a, std::uint64_t b) noexcept {
  return a > std::numeric_limits<std::uint64_t>::max() - b ? std::numeric_limits<std::uint64_t>::max() : a + b;
}

// What a child's result, seen from its parent, proves of the move that reached it.
bool proves_at_least(const SearchResult& child) noexcept {
  return child.proven && (child.bound == Bound::Exact || child.bound == Bound::Upper);
}
bool proves_at_most(const SearchResult& child) noexcept {
  return child.proven && (child.bound == Bound::Exact || child.bound == Bound::Lower);
}

// The scorer the generator is given when a test watches the generators: every score asked
// first passes the seam, which may throw as a failing generator would.
class SeamScorer final : public t5d::TurnScorer {
 public:
  SeamScorer(const OptionScorer& inner, const SearchSeams& seams, std::uint64_t id, const GameState& s)
      : inner_(inner), seams_(seams), id_(id), s_(s) {}
  double leave(int timeline) const override {
    seams_.on_generator(GeneratorPoint::Scoring, id_, s_);
    return inner_.leave(timeline);
  }
  double move(const Move& m, int timeline) const override {
    seams_.on_generator(GeneratorPoint::Scoring, id_, s_);
    return inner_.move(m, timeline);
  }

 private:
  const OptionScorer& inner_;
  const SearchSeams& seams_;
  std::uint64_t id_;
  const GameState& s_;
};

}  // namespace

// ==== A. Values ======================================================================

const char* bound_name(Bound b) noexcept {
  switch (b) {
    case Bound::None: return "none";
    case Bound::Lower: return "lower";
    case Bound::Upper: return "upper";
    case Bound::Exact: return "exact";
  }
  return "?";
}

const char* node_end_name(NodeEnd e) noexcept {
  switch (e) {
    case NodeEnd::Leaf: return "leaf";
    case NodeEnd::Exhausted: return "exhausted";
    case NodeEnd::Cutoff: return "cut-off";
    case NodeEnd::CandidateLimit: return "candidate limit";
    case NodeEnd::Stopped: return "stopped";
    case NodeEnd::Failed: return "failed";
    case NodeEnd::Unfit: return "unfit";
    case NodeEnd::Refused: return "refused";
    case NodeEnd::Aborted: return "aborted";
  }
  return "?";
}

std::vector<std::pair<const char*, std::uint64_t>> named_counters(const SearchCounters& c) {
  return {
      {"nodes", c.nodes},
      {"leaves", c.leaves},
      {"evaluations", c.evaluations},
      {"generators_built", c.generators_built},
      {"generators_exhausted", c.generators_exhausted},
      {"generators_stopped", c.generators_stopped},
      {"generators_stopped_by_nodes", c.generators_stopped_by_nodes},
      {"generators_stopped_by_positions", c.generators_stopped_by_positions},
      {"generators_stopped_by_memory", c.generators_stopped_by_memory},
      {"generators_failed", c.generators_failed},
      {"generator_nodes_spent", c.generator_nodes_spent},
      {"generator_nodes_most", c.generator_nodes_most},
      {"generator_stored_most", c.generator_stored_most},
      {"layouts_unfit", c.layouts_unfit},
      {"turns_pulled", c.turns_pulled},
      {"turns_searched", c.turns_searched},
      {"candidate_stops", c.candidate_stops},
      {"widenings", c.widenings},
      {"cutoffs", c.cutoffs},
      {"checks_asked", c.checks_asked},
      {"mates", c.mates},
      {"stalemates", c.stalemates},
      {"detector_calls", c.detector_calls},
      {"detector_stopped_by_nodes", c.detector_stopped_by_nodes},
      {"detector_stopped_by_positions", c.detector_stopped_by_positions},
      {"detector_stopped_by_memory", c.detector_stopped_by_memory},
      {"detector_nodes_spent", c.detector_nodes_spent},
      {"detector_stored_most", c.detector_stored_most},
      {"detector_proofs", c.detector_proofs},
      {"witnesses_searched", c.witnesses_searched},
      {"witnesses_rejected", c.witnesses_rejected},
      {"unproven_evaluations", c.unproven_evaluations},
      {"nodes_refused", c.nodes_refused},
  };
}

const char* budget_stop_name(BudgetStop s) noexcept {
  switch (s) {
    case BudgetStop::None: return "none";
    case BudgetStop::Nodes: return "nodes";
    case BudgetStop::Positions: return "positions held";
    case BudgetStop::Memory: return "memory ceiling";
  }
  return "?";
}

BudgetStop budget_stop(const t5d::SearchStats& stats, const t5d::SearchBudget& budget) noexcept {
  if (!stats.stopped_by_budget) return BudgetStop::None;
  if (stats.stopped_by_memory) return BudgetStop::Memory;
  if (stats.stored > budget.max_stored) return BudgetStop::Positions;
  return BudgetStop::Nodes;
}

// ==== B. Ordering values and option scores ==========================================

OrderingValues ordering_values(const Net& net) {
  if (!net.validated()) throw std::logic_error("ordering values: the net has not passed validation");
  const NetParams& p = net.params();
  OrderingValues out;
  constexpr std::int64_t kWeights = 64 * kStacks;  // 320 per kind
  for (int k = 0; k < t5d::kPieceKindCount; ++k) {
    const auto kind = static_cast<t5d::PieceKind>(k);
    std::int64_t sum = 0;
    for (int sq = 0; sq < 64; ++sq) {
      const int row = piece_row(kind, Side::Own, sq);
      for (int stack = 0; stack < kStacks; ++stack) {
        sum += p.material[static_cast<std::size_t>(row * kStacks + stack)];
      }
    }
    out.value[static_cast<std::size_t>(k)] = static_cast<int>(floor_div(sum, kWeights));
  }
  for (std::size_t k = 0; k < out.value.size(); ++k) {
    // The number of distinct values below this kind's.
    int below = 0;
    for (std::size_t j = 0; j < out.value.size(); ++j) {
      if (out.value[j] >= out.value[k]) continue;
      bool first = true;  // the first kind to hold this value
      for (std::size_t i = 0; i < j; ++i) first = first && out.value[i] != out.value[j];
      if (first) ++below;
    }
    out.rank[k] = below;
  }
  return out;
}

std::optional<BandLayout> BandLayout::make(int boards, int quiet_levels) noexcept {
  if (boards < 1 || quiet_levels < 1) return std::nullopt;
  const std::int64_t n = boards;
  BandLayout l;
  l.boards = boards;
  l.quiet_levels = quiet_levels;
  l.hint_moves = std::min(boards, kMaxHintMoves);
  std::int64_t c = 0;
  if (!product_within(n, quiet_levels, kExactLimit, c)) return std::nullopt;
  l.capture = c + 1;
  std::int64_t o = 0;
  if (!product_within(n, l.capture + kMaxCaptureKey, kExactLimit, o)) return std::nullopt;
  l.optional = o + 1;
  if (!product_within(n + 1, l.optional, kExactLimit, l.hint)) return std::nullopt;
  std::int64_t most = 0;
  if (!product_within(l.hint_moves + 1, l.hint, kExactLimit, most)) return std::nullopt;
  return l;
}

SumReading BandLayout::read(std::int64_t sum) const noexcept {
  // The proof is in the header comment: R + n x O lies in 0 .. H - 1, P in 0 .. O - 1.
  const std::int64_t n = boards;
  const std::int64_t h = floor_div(sum + n * optional, hint);
  const std::int64_t r = sum - h * hint;
  const std::int64_t k = -floor_div(r, optional);
  const std::int64_t rest = r + k * optional;
  const auto narrow = [](std::int64_t x) {
    return static_cast<int>(std::clamp<std::int64_t>(x, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
  };
  return SumReading{narrow(h), narrow(k), rest >= capture};
}

std::optional<std::int64_t> exact_integer(double x) noexcept {
  // The conversion boundary: the generator's doubles hold sums of integers. This decides
  // only whether `x` is one, exactly, within the range doubles hold every integer of.
  if (!std::isfinite(x)) return std::nullopt;
  constexpr auto kLimit = static_cast<double>(kExactLimit);
  if (x > kLimit || x < -kLimit) return std::nullopt;
  const auto i = static_cast<std::int64_t>(x);
  if (static_cast<double>(i) != x) return std::nullopt;
  return i;
}

OptionScorer::OptionScorer(const GameState& turn_start, const OrderingValues& ordering, ScoreRole role,
                           std::span<const Move> hint)
    : state_(turn_start), ordering_(ordering), role_(role), hint_(hint.begin(), hint.end()) {
  if (hint_.size() > static_cast<std::size_t>(kMaxHintMoves)) {
    throw std::invalid_argument("option scorer: a hint holds at most " + std::to_string(kMaxHintMoves) + " moves");
  }
  layout_ = BandLayout::make(static_cast<int>(turn_start.playable_timelines().size()), kQuietLevels);
}

const BandLayout& OptionScorer::layout() const {
  if (!layout_) throw std::logic_error("option scorer: the position's sums do not fit (no layout)");
  return *layout_;
}

bool OptionScorer::optional_board(int timeline) const noexcept {
  return state_.playable_by_mover(timeline) && !state_.mandatory(timeline);
}

int OptionScorer::capture_key(const Move& m) const noexcept {
  const int victim = (m.capture() && !m.captured.empty())
                         ? 1 + ordering_.rank[static_cast<std::size_t>(t5d::index_of(m.captured.kind()))]
                         : 0;
  const int attacker = 11 - ordering_.rank[static_cast<std::size_t>(t5d::index_of(m.piece.kind()))];
  return victim * 12 + attacker;
}

int OptionScorer::quiet_rank(const Move&) const noexcept { return 0; }

bool OptionScorer::hinted(const Move& m) const noexcept {
  return std::find(hint_.begin(), hint_.end(), m) != hint_.end();
}

std::int64_t OptionScorer::leave_score(int) const {
  (void)layout();
  return 0;
}

std::int64_t OptionScorer::move_score(const Move& m, int timeline) const {
  const BandLayout& l = layout();
  // The arrival half of a jump onto another playable board: scored on the board it leaves.
  if (timeline != m.from_timeline) return 0;
  std::int64_t score = 0;
  if (m.capture() || m.promotes()) {
    score = l.capture + capture_key(m);
  } else if (optional_board(timeline)) {
    score = -l.optional + quiet_rank(m);
  } else {
    score = 1 + quiet_rank(m);
  }
  if (hinted(m)) score += l.hint;
  return score;
}

double OptionScorer::leave(int timeline) const { return static_cast<double>(leave_score(timeline)); }

double OptionScorer::move(const Move& m, int timeline) const { return static_cast<double>(move_score(m, timeline)); }

// ==== D. The search ==================================================================

Search::Search(const Net& net, SearchOptions options, SearchSeams seams)
    : net_(net), options_(std::move(options)), seams_(std::move(seams)), ordering_(ordering_values(net)) {
  if (seams_.in_check == nullptr || seams_.detect_mate == nullptr) {
    throw std::invalid_argument("search: the in_check and detect_mate seams must be set");
  }
  // 5.4: a generator's budget is always larger than the position's move count.
  if (options_.generator_nodes == 0) throw std::invalid_argument("search: generator_nodes must be at least 1");
  evaluator_ = std::make_unique<Evaluator>(net_, options_.eval_cache, options_.evaluator);
}

Search::~Search() = default;

Value Search::evaluate(const GameState& s) {
  ++counters_.evaluations;
  return evaluator_->evaluate(s).score;
}

t5d::SearchBudget Search::budget(std::uint64_t nodes, std::size_t stored) const noexcept {
  t5d::SearchBudget b = t5d::SearchBudget::nodes(nodes);
  b.max_stored = stored;
  if (seams_.memory_ceiling != 0) b.max_bytes = seams_.memory_ceiling;
  return b;
}

t5d::MateResult Search::ask_detector(const GameState& s, const t5d::SearchBudget& b, NodeReport& rep) {
  ++counters_.detector_calls;
  t5d::MateResult mr = seams_.detect_mate(s, t5d::Detector::Hypercuboid, b);
  rep.detector_stop = budget_stop(mr.stats, b);
  rep.detector_nodes = mr.stats.nodes;
  rep.detector_stored = mr.stats.stored;
  counters_.detector_nodes_spent += mr.stats.nodes;
  counters_.detector_stored_most = std::max<std::uint64_t>(counters_.detector_stored_most, mr.stats.stored);
  switch (rep.detector_stop) {
    case BudgetStop::Nodes: ++counters_.detector_stopped_by_nodes; break;
    case BudgetStop::Positions: ++counters_.detector_stopped_by_positions; break;
    case BudgetStop::Memory: ++counters_.detector_stopped_by_memory; break;
    case BudgetStop::None: break;
  }
  return mr;
}

bool Search::replay(const GameState& s, const std::vector<Move>& moves, GameState& out) {
  if (moves.empty()) return false;
  GameState g = s;
  try {
    for (const Move& m : moves) {
      if (!t5d::is_pseudo_legal(g, m, scratch_)) return false;
      g.apply(m);
    }
    // The submission test (T5, C4): the engine's check ruling, by default.
    g.submit();
  } catch (const std::exception&) {
    return false;
  }
  out = std::move(g);
  return true;
}

SearchOutcome Search::run(const GameState& root, int depth) {
  if (depth < 1 || depth > kMaxPly) {
    throw std::invalid_argument("search: the depth must be 1 to " + std::to_string(kMaxPly) + " turns");
  }
  if (root.obligations_met()) throw std::invalid_argument("search: the root is not a turn start");
  counters_ = SearchCounters{};
  estimates_ = SearchEstimates{};
  generators_ = 0;
  aborted_ = false;
  root_first_.reset();
  root_witness_.reset();

  SearchOutcome out;
  Line line;
  out.result = node(root, depth, -kInfinity, kInfinity, 0, line);
  out.stopped = aborted_;
  if (!line.empty()) {
    out.turn = line.front();
    out.turn_from = (root_witness_ && *root_witness_ == line.front()) ? RootTurn::Witness : RootTurn::Best;
  } else if (root_witness_) {
    out.turn = *root_witness_;
    out.turn_from = RootTurn::Witness;
  } else if (root_first_) {
    out.turn = *root_first_;
    out.turn_from = RootTurn::FirstPulled;
  }
  out.line = std::move(line);
  out.counters = counters_;
  out.estimates = estimates_;
  return out;
}

SearchResult Search::node(const GameState& s, int depth, Value alpha, Value beta, int ply, Line& line) {
  line.clear();
  NodeReport rep;
  rep.state = &s;
  rep.ply = ply;
  rep.depth = depth;
  rep.alpha = alpha;
  rep.beta = beta;
  rep.best = -kInfinity;
  const auto done = [&](const SearchResult& r) {
    if (seams_.on_node) {
      rep.result = r;
      seams_.on_node(rep);
    }
    return r;
  };

  // The node limit: no node below the root is entered once it is reached.
  if (ply > 0 && options_.node_limit && counters_.nodes >= *options_.node_limit) {
    aborted_ = true;
    ++counters_.nodes_refused;
    rep.end = NodeEnd::Refused;
    rep.skipped = true;
    return done(SearchResult{0, Bound::None, false});
  }
  ++counters_.nodes;

  // Depth 0: the static evaluation (quiescence comes later).
  if (depth == 0) {
    ++counters_.leaves;
    rep.end = NodeEnd::Leaf;
    const Value v = evaluate(s);
    rep.best = v;
    return done(SearchResult{v, Bound::Exact, true});
  }

  const bool limited = options_.candidate_limit && ply > 0;
  rep.candidate_limited = limited;
  Value best = -kInfinity;
  bool lower_support = false;  // a searched turn worth `best` is proven to be worth at least that
  bool upper_ok = true;        // every searched turn is proven to be worth at most its value
  bool skipped = false;
  bool widened = false;
  std::uint64_t yielded = 0;
  std::uint64_t searched = 0;
  NodeEnd end = NodeEnd::Exhausted;

  // A child's result taken into the node; true on a cut-off.
  const auto take = [&](const SearchResult& r, const Turn& moves, Line& child_line) {
    ++searched;
    ++counters_.turns_searched;
    const Value worth = -r.value;
    if (!proves_at_most(r)) upper_ok = false;
    if (worth > best) {
      best = worth;
      lower_support = proves_at_least(r);
      line.clear();
      line.reserve(child_line.size() + 1);
      line.push_back(moves);
      for (Turn& t : child_line) line.push_back(std::move(t));
    } else if (worth == best && proves_at_least(r)) {
      lower_support = true;
    }
    return best >= beta;
  };

  // ---- the generator, under the budget rule (5.4) -------------------------------------
  const OptionScorer scorer(s, ordering_, ply == 0 ? ScoreRole::Root : ScoreRole::Below);
  std::unique_ptr<t5d::TurnGenerator> gen;
  std::uint64_t id = 0;
  const auto failed = [&]() {
    gen.reset();  // destroyed at once, never asked again
    ++counters_.generators_failed;
    end = NodeEnd::Failed;
    if (seams_.on_generator) seams_.on_generator(GeneratorPoint::Threw, id, s);
  };
  t5d::SearchBudget gen_budget;
  if (!scorer.fits()) {
    ++counters_.layouts_unfit;
    end = NodeEnd::Unfit;
  } else {
    gen_budget = budget(saturating_add(options_.generator_nodes, t5d::count_moves(s, scratch_)), options_.generator_stored);
    id = ++generators_;
    try {
      if (seams_.on_generator) {
        const SeamScorer seam(scorer, seams_, id, s);
        gen = std::make_unique<t5d::TurnGenerator>(s, seam, t5d::TurnUnit::Successors, gen_budget);
      } else {
        gen = std::make_unique<t5d::TurnGenerator>(s, scorer, t5d::TurnUnit::Successors, gen_budget);
      }
      ++counters_.generators_built;
    } catch (const std::exception&) {
      failed();
    }
  }

  // ---- turns, best first, within the candidate set (5.5, 6.3) --------------------------
  while (gen) {
    // The candidate limit applies once a turn has been searched and while the best is not
    // a mated score (widening; the mate guard).
    const bool limit_now = limited && searched > 0 && !is_mated_score(best);
    if (limit_now) {
      const std::optional<std::int64_t> b = exact_integer(gen->bound());
      if (b && *b < 0) {
        skipped = true;
        ++counters_.candidate_stops;
        end = NodeEnd::CandidateLimit;
        break;
      }
    }
    std::optional<t5d::GeneratedTurn> t;
    try {
      if (seams_.on_generator) seams_.on_generator(GeneratorPoint::Next, id, s);
      t = gen->next();
    } catch (const std::exception&) {
      failed();
      if (yielded > 0) skipped = true;
      break;
    }
    if (!t) {
      if (gen->exhausted()) {
        end = NodeEnd::Exhausted;
        ++counters_.generators_exhausted;
      } else {
        end = NodeEnd::Stopped;
        ++counters_.generators_stopped;
        switch (budget_stop(gen->stats(), gen_budget)) {
          case BudgetStop::Positions: ++counters_.generators_stopped_by_positions; break;
          case BudgetStop::Memory: ++counters_.generators_stopped_by_memory; break;
          case BudgetStop::Nodes:
          case BudgetStop::None: ++counters_.generators_stopped_by_nodes; break;
        }
        if (yielded > 0) skipped = true;
      }
      break;
    }
    ++yielded;
    ++counters_.turns_pulled;
    if (ply == 0 && !root_first_) root_first_ = t->moves;
    if (limited) {
      const std::optional<std::int64_t> sum = exact_integer(t->score);
      if (!sum) throw std::logic_error("search: a turn's score is not an exact integer");
      const SumReading reading = scorer.layout().read(*sum);
      if (reading.optional_quiet > 0) {
        if (searched > 0 && !is_mated_score(best)) {
          // Not a candidate; with no hinted sub-move, no turn after it is one either.
          skipped = true;
          if (reading.hinted == 0) {
            ++counters_.candidate_stops;
            end = NodeEnd::CandidateLimit;
            break;
          }
          continue;
        }
        widened = true;
      }
    }
    Line child_line;
    const SearchResult r = node(t->result, depth - 1, -beta, -std::max(alpha, best), ply + 1, child_line);
    if (aborted_) {  // the child was cut short: its result is not used
      skipped = true;
      end = NodeEnd::Aborted;
      break;
    }
    if (take(r, t->moves, child_line)) {
      end = NodeEnd::Cutoff;
      ++counters_.cutoffs;
      break;
    }
  }
  if (gen) {
    // What it spent, read before it is destroyed (a generator that threw is not read: it may
    // only be destroyed).
    const t5d::SearchStats& st = gen->stats();
    rep.generator_stop = budget_stop(st, gen_budget);
    rep.generator_nodes = st.nodes;
    rep.generator_stored = st.stored;
    rep.generator_bytes = gen->memory_bytes();
    counters_.generator_nodes_spent += st.nodes;
    counters_.generator_nodes_most = std::max<std::uint64_t>(counters_.generator_nodes_most, st.nodes);
    counters_.generator_stored_most = std::max<std::uint64_t>(counters_.generator_stored_most, st.stored);
    estimates_.generator_bytes_most = std::max<std::uint64_t>(estimates_.generator_bytes_most, rep.generator_bytes);
  }
  gen.reset();
  if (widened) ++counters_.widenings;
  rep.widened = widened;
  rep.yielded = yielded;

  // ---- no turn searched -----------------------------------------------------------------
  if (searched == 0 && !aborted_) {
    if (end == NodeEnd::Exhausted) {
      // The verdict (6.1 step 9, 6.3): the generator, exhausted, yielded no turn.
      ++counters_.checks_asked;
      rep.verdict = true;
      rep.end = end;
      if (seams_.in_check(s)) {
        ++counters_.mates;
        rep.best = mated_at(ply);
        return done(SearchResult{mated_at(ply), Bound::Exact, true});
      }
      ++counters_.stalemates;
      rep.best = 0;
      return done(SearchResult{0, Bound::Exact, true});
    }
    // Stopped, failed or unfit with no turn: the depth-first detector, under its budget.
    rep.detector = true;
    std::uint64_t detector_nodes = options_.detector_nodes;
    std::size_t detector_stored = options_.detector_stored;
    t5d::MateResult mr = ask_detector(s, budget(detector_nodes, detector_stored), rep);
    // The root must return a legal turn (5.4): there, a detector its node or positions budget
    // stopped is asked again with both doubled, until it answers or its memory ceiling stops it.
    for (int again = 0; ply == 0 && again < kRootDetectorRetries && mr.verdict == t5d::Outcome::Unknown &&
                        (rep.detector_stop == BudgetStop::Nodes || rep.detector_stop == BudgetStop::Positions);
         ++again) {
      detector_nodes = saturating_add(detector_nodes, std::max<std::uint64_t>(detector_nodes, 1));
      detector_stored = detector_stored > std::numeric_limits<std::size_t>::max() / 2 ? std::numeric_limits<std::size_t>::max()
                                                                                       : detector_stored + std::max<std::size_t>(detector_stored, 1);
      mr = ask_detector(s, budget(detector_nodes, detector_stored), rep);
    }
    const bool terminated = mr.stats.exhaustive && !mr.stats.stopped_by_budget;
    if (terminated && (mr.verdict == t5d::Outcome::Checkmate || mr.verdict == t5d::Outcome::Stalemate)) {
      // The detector's terminated search found no legal turn: that stands for the generator's
      // exhaustion, and check status is asked of in_check, as at an exhausted node (6.3). The
      // detector's own split between checkmate and stalemate is not read.
      ++counters_.detector_proofs;
      ++counters_.checks_asked;
      rep.verdict = true;
      rep.end = end;
      const bool checked = seams_.in_check(s);
      if (checked) {
        ++counters_.mates;
        rep.best = mated_at(ply);
        return done(SearchResult{mated_at(ply), Bound::Exact, true});
      }
      ++counters_.stalemates;
      rep.best = 0;
      return done(SearchResult{0, Bound::Exact, true});
    }
    skipped = true;  // at most one turn is searched here
    if (mr.verdict == t5d::Outcome::Ongoing) {
      GameState child = s;
      if (replay(s, mr.witness, child)) {
        ++counters_.witnesses_searched;
        rep.witness = true;
        if (ply == 0) root_witness_ = mr.witness;
        Line child_line;
        const SearchResult r = node(child, depth - 1, -beta, -alpha, ply + 1, child_line);
        if (!aborted_) (void)take(r, mr.witness, child_line);
      } else {
        ++counters_.witnesses_rejected;
      }
    }
    if (searched == 0 && !aborted_) {
      // The detector stopped too (or its witness failed): the static evaluation, unproven.
      ++counters_.unproven_evaluations;
      rep.unproven_evaluation = true;
      rep.end = end;
      rep.skipped = true;
      const Value v = evaluate(s);
      rep.best = v;
      return done(SearchResult{v, Bound::None, false});
    }
  }
  rep.end = end;
  rep.searched = searched;
  if (aborted_) {
    skipped = true;
    if (rep.end != NodeEnd::Aborted && rep.end != NodeEnd::Cutoff) rep.end = NodeEnd::Aborted;
  }
  rep.skipped = skipped;
  if (searched == 0) {
    // Cut short before any turn was searched to the end: nothing is known. The root takes
    // its static evaluation for a value (its turn is the first one pulled).
    rep.end = NodeEnd::Aborted;
    return done(SearchResult{ply == 0 ? evaluate(s) : 0, Bound::None, false});
  }
  rep.best = best;

  // ---- the result, under the proof rules (6.3) ----------------------------------------
  Bound bound = best >= beta ? Bound::Lower : best <= alpha ? Bound::Upper : Bound::Exact;
  if (skipped) {
    if (bound == Bound::Exact) bound = Bound::Lower;
    if (bound == Bound::Upper) bound = Bound::None;
  }
  bool proven = false;
  switch (bound) {
    case Bound::Exact: proven = lower_support && upper_ok; break;
    case Bound::Lower: proven = lower_support; break;
    case Bound::Upper: proven = upper_ok && !skipped; break;
    case Bound::None: proven = false; break;
  }
  Value value = best;
  if (skipped && is_mated_score(value)) {
    // A node that skipped a turn never proves a loss.
    value = -kScoreClamp;
    bound = Bound::None;
    proven = false;
  }
  if (!proven && is_mate_score(value)) {
    // An unproven score is never a mate.
    value = value > 0 ? kScoreClamp : -kScoreClamp;
    bound = Bound::None;
  }
  return done(SearchResult{value, bound, proven});
}

}  // namespace fractal

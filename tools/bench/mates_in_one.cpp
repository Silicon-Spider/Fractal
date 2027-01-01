// tools/bench/mates_in_one.cpp - NM16's first clause: every mate in one in the start games is
// found at depth one. The definitions are in tools/bench/mates_in_one.hpp.
//
// New code written for Fractal, from the spec's text, the rulebook and the session's brief. It
// reads the copied rules engine through its public headers, holds no rule of the game, and calls
// neither per-move exact legality nor an unbudgeted verdict function: every detector call has a
// budget, and every generator a budget (tools/check_search_calls.py holds this file to that).

#include "mates_in_one.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/notation.hpp"
#include "t5d/movegen.hpp"
#include "t5d/turngen.hpp"

namespace fractal_mates {

using t5d::GameState;
using t5d::Move;

namespace {

// Every option scores 0: the generator's own order (header comment).
class Neutral final : public t5d::TurnScorer {
 public:
  double leave(int) const override { return 0.0; }
  double move(const Move&, int) const override { return 0.0; }
};

t5d::SearchBudget detector_budget(const Budgets& b) {
  t5d::SearchBudget d = t5d::SearchBudget::nodes(b.detector_nodes);
  d.max_stored = b.detector_stored;
  return d;
}

// The turn's moves replayed whole on `s`: each pseudo-legal, applied, then the turn submitted
// under the engine's check ruling. The successor, or nullopt.
std::optional<GameState> play_whole(const GameState& s, const std::vector<Move>& moves) {
  if (moves.empty()) return std::nullopt;
  GameState g = s;
  try {
    for (const Move& m : moves) {
      if (!t5d::is_pseudo_legal(g, m)) return std::nullopt;
      g.apply(m);
    }
    g.submit();
  } catch (const std::exception&) {
    return std::nullopt;
  }
  return g;
}

void mix(std::uint64_t& h, std::uint64_t v) {
  for (int k = 0; k < 8; ++k) {
    h ^= (v >> (8 * k)) & 0xFFu;
    h *= fractal::selfplay::kFnvPrime;
  }
}

std::string result_text(const fractal::SearchResult& r) {
  std::string s = "value " + std::to_string(r.value);
  if (fractal::is_mate_score(r.value)) s += " (mate at distance " + std::to_string(fractal::mate_distance(r.value)) + ")";
  return s + ", bound " + fractal::bound_name(r.bound) + ", " + (r.proven ? "proven" : "not proven");
}

}  // namespace

const char* existence_name(Existence e) noexcept {
  switch (e) {
    case Existence::Mate: return "a mate in one";
    case Existence::None: return "no mate in one";
    case Existence::UndecidedGenerator: return "undecided: the enumeration's budget";
    case Existence::UndecidedDetector: return "undecided: a detector's budget";
  }
  return "?";
}

const char* turn_check_name(TurnCheck t) noexcept {
  switch (t) {
    case TurnCheck::NoClaim: return "no claim";
    case TurnCheck::Mates: return "its turn mates";
    case TurnCheck::DoesNotReplay: return "its turn does not replay";
    case TurnCheck::NotMate: return "its turn does not mate";
    case TurnCheck::Undecided: return "its turn undecided by the detector";
  }
  return "?";
}

const char* judge_name(Judge j) noexcept {
  switch (j) {
    case Judge::NotAsked: return "not asked";
    case Judge::NoTurn: return "no turn";
    case Judge::Refuted: return "refuted";
    case Judge::Unfinished: return "unfinished";
  }
  return "?";
}

const char* class_name(Class c) noexcept {
  switch (c) {
    case Class::Found: return "found";
    case Class::Missed: return "MISSED";
    case Class::FalseMate: return "FALSE MATE";
    case Class::NoMate: return "no mate in one";
    case Class::Undecided: return "undecided";
  }
  return "?";
}

// ---- the route that is not the search --------------------------------------------------------

Enumeration enumerate(const GameState& s, const Budgets& b, const Seams& seams) {
  Enumeration e;
  t5d::SearchBudget gb = t5d::SearchBudget::nodes(b.generator_nodes);
  gb.max_stored = b.generator_stored;
  const t5d::SearchBudget db = detector_budget(b);
  const Neutral neutral;
  bool exhausted = false;
  try {
    t5d::TurnGenerator gen(s, neutral, t5d::TurnUnit::Successors, gb);
    while (std::optional<t5d::GeneratedTurn> t = gen.next()) {
      ++e.turns;
      if (!seams.in_check(t->result)) continue;  // not in check: no checkmate
      ++e.in_check;
      const t5d::MateResult r = seams.detect_mate(t->result, t5d::Detector::Hypercuboid, db);
      ++e.detector_calls;
      e.detector_nodes += r.stats.nodes;
      if (r.verdict == t5d::Outcome::Unknown) {
        ++e.detector_undecided;
        if (r.stats.stopped_by_memory) ++e.detector_memory_stops;
        continue;
      }
      if (r.verdict != t5d::Outcome::Checkmate) continue;
      std::vector<Move> moves = t->moves;
      if (seams.on_witness) seams.on_witness(moves);
      const std::optional<GameState> replayed = play_whole(s, moves);
      if (!replayed || !(*replayed == t->result)) {
        ++e.witness_rejected;
        continue;
      }
      e.existence = Existence::Mate;
      e.witness = std::move(moves);
      e.successor = std::move(t->result);
      break;
    }
    e.generator_nodes = gen.stats().nodes;
    e.generator_stored = gen.stats().stored;
    if (gen.stopped()) e.generator_stop = fractal::budget_stop(gen.stats(), gb);
    exhausted = gen.exhausted();
  } catch (const std::exception&) {
    e.generator_failed = true;
  }
  if (e.existence == Existence::Mate) return e;
  if (!exhausted) {
    e.existence = Existence::UndecidedGenerator;
  } else if (e.detector_undecided > 0) {
    e.existence = Existence::UndecidedDetector;
  } else {
    e.existence = Existence::None;
  }
  return e;
}

// ---- the second judge ----------------------------------------------------------------------------

Judge judge_mate(const GameState& mated, const Budgets& b, const Seams& seams) {
  if (!seams.in_check(mated)) return Judge::Refuted;  // no legal turn there would be a stalemate
  t5d::SearchBudget gb = t5d::SearchBudget::nodes(b.generator_nodes);
  gb.max_stored = b.generator_stored;
  const Neutral neutral;
  try {
    t5d::TurnGenerator gen(mated, neutral, t5d::TurnUnit::Successors, gb);
    if (gen.next()) return Judge::Refuted;
    return gen.exhausted() ? Judge::NoTurn : Judge::Unfinished;
  } catch (const std::exception&) {
    return Judge::Unfinished;
  }
}

std::optional<bool> naive_word(const GameState& mated, const Budgets& b) {
  try {
    const t5d::MateResult r = t5d::detect_mate(mated, t5d::Detector::Naive, detector_budget(b));
    if (r.verdict == t5d::Outcome::Unknown) return std::nullopt;
    return r.verdict == t5d::Outcome::Checkmate;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

Judge weigh(Judge generator, std::optional<bool> naive) noexcept { return naive == std::optional<bool>(false) ? Judge::Refuted : generator; }

// ---- the class ---------------------------------------------------------------------------------

Class classify(const Enumeration& e, const SearchLook& look) noexcept {
  if (look.claims && (look.turn_check == TurnCheck::DoesNotReplay || look.turn_check == TurnCheck::NotMate)) return Class::FalseMate;
  switch (e.existence) {
    case Existence::Mate:
      if (!look.claims) return Class::Missed;
      return look.turn_check == TurnCheck::Mates ? Class::Found : Class::Undecided;
    case Existence::None:
      return look.claims ? Class::FalseMate : Class::NoMate;
    case Existence::UndecidedGenerator:
    case Existence::UndecidedDetector:
      return Class::Undecided;
  }
  return Class::Undecided;
}

TurnCheck claim_of(const SearchLook& look) noexcept { return look.claims ? look.turn_check : TurnCheck::NoClaim; }

std::string claim_mark(const SearchLook& look) {
  const TurnCheck c = claim_of(look);
  if (c == TurnCheck::NoClaim) return turn_check_name(c);
  return std::string("a mate in one, ") + turn_check_name(c);
}

// ---- the search's side -------------------------------------------------------------------------

struct Examiner::Context {
  std::optional<GameState> witness;
  std::uint64_t witness_key = 0;
  std::uint64_t children = 0;  // searches of the root's children so far (re-searches counted)
  SearchLook* look = nullptr;
};

Examiner::Examiner(const fractal::Net& net, fractal::SearchOptions options, Budgets budgets, Seams seams)
    : budgets_(budgets), seams_(std::move(seams)), ctx_(std::make_unique<Context>()) {
  if (options.node_limit) throw std::invalid_argument("mates in one: the search is asked with no node limit");
  fractal::SearchSeams ss;
  Context* ctx = ctx_.get();
  ss.on_node = [ctx](const fractal::NodeReport& r) {
    SearchLook* lk = ctx->look;
    if (lk == nullptr || r.state == nullptr) return;
    if (r.ply == 0) {
      lk->root_end = r.end;
      lk->root_skipped = r.skipped;
      lk->root_yielded = r.yielded;
      lk->root_searched = r.searched;
      lk->root_generator_stop = r.generator_stop;
      return;
    }
    if (r.ply != 1) return;
    ++ctx->children;
    if (!ctx->witness || r.state->zobrist() != ctx->witness_key || !(*r.state == *ctx->witness)) return;
    if (!lk->witness_child_met) lk->witness_child_index = ctx->children;
    lk->witness_child_met = true;
    lk->witness_child_result = r.result;
    lk->witness_child_end = r.end;
    lk->witness_child_in_check = r.in_check;
    lk->witness_child_detector_stop = r.detector_stop;
    lk->witness_child_unproven = r.unproven_evaluation;
  };
  search_ = std::make_unique<fractal::Search>(net, options, ss);
}

Examiner::~Examiner() = default;

fractal::Search& Examiner::search() noexcept { return *search_; }

SearchLook Examiner::look(const GameState& s, const std::optional<GameState>& witness_successor) {
  SearchLook lk;
  ctx_->witness = witness_successor;
  ctx_->witness_key = witness_successor ? witness_successor->zobrist() : 0;
  ctx_->children = 0;
  ctx_->look = &lk;
  search_->clear();
  fractal::SearchOutcome out;
  try {
    out = search_->run(s, kDepth);
  } catch (...) {
    ctx_->look = nullptr;
    throw;
  }
  ctx_->look = nullptr;
  if (seams_.on_outcome) seams_.on_outcome(out);
  lk.result = out.result;
  lk.turn = out.turn;
  lk.depth = out.depth;
  lk.iterations = out.iterations.size();
  lk.counters = out.counters;
  lk.claims = fractal::proves_win(out.result) && fractal::mate_distance(out.result.value) == 1;
  if (lk.claims) {
    const std::optional<GameState> after = out.turn ? play_whole(s, *out.turn) : std::nullopt;
    if (!after) {
      lk.turn_check = TurnCheck::DoesNotReplay;
    } else {
      const t5d::MateResult r = seams_.detect_mate(*after, t5d::Detector::Hypercuboid, detector_budget(budgets_));
      lk.turn_check_memory_stop = r.verdict == t5d::Outcome::Unknown && r.stats.stopped_by_memory;
      lk.turn_check = r.verdict == t5d::Outcome::Checkmate ? TurnCheck::Mates
                      : r.verdict == t5d::Outcome::Unknown ? TurnCheck::Undecided
                                                           : TurnCheck::NotMate;
      // The mate judged again without the detector (header comment, "The second judge").
      if (lk.turn_check == TurnCheck::Mates) {
        lk.judge = judge_mate(*after, budgets_, seams_);
        if (lk.judge != Judge::Refuted) {
          const std::optional<bool> naive = naive_word(*after, budgets_);
          lk.naive_confirmed = naive == std::optional<bool>(true);
          lk.judge = weigh(lk.judge, naive);
        }
        if (lk.judge == Judge::Refuted) lk.turn_check = TurnCheck::NotMate;
      }
    }
  }
  return lk;
}

Verdict Examiner::examine(const GameState& s, ExamineSeconds* seconds) {
  using Clock = std::chrono::steady_clock;
  const Clock::time_point a = Clock::now();
  Verdict v;
  v.enumeration = enumerate(s, budgets_, seams_);
  const Clock::time_point b = Clock::now();
  v.look = look(s, v.enumeration.successor);
  v.cls = classify(v.enumeration, v.look);
  if (seconds != nullptr) {
    seconds->enumeration = std::chrono::duration<double>(b - a).count();
    seconds->search = std::chrono::duration<double>(Clock::now() - b).count();
  }
  return v;
}

// ---- the sets ----------------------------------------------------------------------------------

std::vector<Position> start_positions(const fractal::selfplay::Sources& sources) {
  std::vector<Position> out;
  std::unordered_map<std::uint64_t, std::vector<std::size_t>> by_key;
  auto keep = [&](const GameState& g, const std::string& where) {
    std::vector<std::size_t>& same = by_key[g.zobrist()];
    for (const std::size_t i : same) {
      if (out[i].state == g) return;
    }
    same.push_back(out.size());
    out.push_back({g, where, g.multiverse().board_count()});
  };
  for (const fractal::selfplay::RecordGame& rg : sources.records) {
    if (sources.held_out.count(rg.number) != 0) throw std::runtime_error("mates in one: " + rg.name + " is a held-out game");
    if (sources.start_set.count(rg.number) == 0) throw std::runtime_error("mates in one: " + rg.name + " is not a start game");
    GameState g = rg.start;
    keep(g, rg.name + " turn 0");
    for (std::size_t k = 0; k < rg.turns.size(); ++k) {
      bool unchecked = false;
      if (const std::optional<std::string> why = fractal::selfplay::play_checked(g, rg.turns[k], unchecked)) {
        throw std::runtime_error("mates in one: " + rg.name + " turn " + std::to_string(k) + " does not replay: " + *why);
      }
      keep(g, rg.name + " turn " + std::to_string(k + 1));
    }
  }
  return out;
}

std::vector<Position> every(std::vector<Position> all, std::size_t stride) {
  if (stride == 0) throw std::invalid_argument("mates in one: a stride of 0");
  std::vector<Position> out;
  for (std::size_t i = 0; i < all.size(); i += stride) out.push_back(std::move(all[i]));
  return out;
}

// ---- the tally -----------------------------------------------------------------------------------

std::string finding_line(const Position& p, const Verdict& v) {
  const Enumeration& e = v.enumeration;
  const SearchLook& k = v.look;
  const fractal::SearchCounters& c = k.counters;
  std::string s = std::string(class_name(v.cls)) + " at " + p.where + " (" + std::to_string(p.boards) + " boards): " + existence_name(e.existence);
  if (e.existence == Existence::Mate) s += ", witness " + fractal::write_turn(e.witness);
  s += "; the search: " + result_text(k.result) + ", depth " + std::to_string(k.depth) + ", " + turn_check_name(k.turn_check) +
       (k.judge == Judge::Refuted ? " (the detector says it does, the second judge refutes it)" : "") + ", turn " +
       (k.turn ? fractal::write_turn(*k.turn) : std::string("none")) + "; root " + fractal::node_end_name(k.root_end) +
       (k.root_skipped ? " (skipped a turn)" : "") + ", " + std::to_string(k.root_yielded) + " turns yielded, " + std::to_string(k.root_searched) +
       " searched, its generator stopped by " + fractal::budget_stop_name(k.root_generator_stop);
  if (e.existence == Existence::Mate) {
    if (k.witness_child_met) {
      s += "; the witness's child: searched as root child " + std::to_string(k.witness_child_index) + ", " + result_text(k.witness_child_result) +
           ", end " + fractal::node_end_name(k.witness_child_end) + ", in check " + std::to_string(k.witness_child_in_check) +
           ", its detector stopped by " + fractal::budget_stop_name(k.witness_child_detector_stop) +
           (k.witness_child_unproven ? ", the unproven evaluation" : "");
    } else {
      s += "; the witness's child: never searched";
    }
  }
  s += "; counters: generators stopped " + std::to_string(c.generators_stopped) + " (nodes " + std::to_string(c.generators_stopped_by_nodes) +
       ", positions " + std::to_string(c.generators_stopped_by_positions) + ", memory " + std::to_string(c.generators_stopped_by_memory) +
       "), failed " + std::to_string(c.generators_failed) + ", candidate stops " + std::to_string(c.candidate_stops) + ", evasion caps " +
       std::to_string(c.q_evasion_caps) + ", detector calls " + std::to_string(c.detector_calls) + " (stopped by nodes " +
       std::to_string(c.detector_stopped_by_nodes) + ", positions " + std::to_string(c.detector_stopped_by_positions) + ", memory " +
       std::to_string(c.detector_stopped_by_memory) + "), unproven evaluations " + std::to_string(c.unproven_evaluations) + ", nodes " +
       std::to_string(c.nodes);
  return s;
}

void add(Tally& t, const Position& p, const Verdict& v) {
  const Enumeration& e = v.enumeration;
  ++t.positions;
  ++t.by_class[static_cast<std::size_t>(v.cls)];
  ++t.by_existence[static_cast<std::size_t>(e.existence)];
  if (e.existence == Existence::Mate) ++t.with_mate;
  if (v.cls == Class::Undecided) {
    if (e.existence == Existence::UndecidedGenerator) ++t.undecided_generator;
    if (e.existence == Existence::UndecidedDetector) ++t.undecided_detector;
    if (e.existence == Existence::Mate) ++t.undecided_search_turn;
    if (v.look.claims && v.look.turn_check == TurnCheck::Mates) ++t.undecided_search_confirmed;
    std::string cause = existence_name(e.existence);
    if (e.existence == Existence::Mate) cause = "undecided: the search's turn, by the detector's budget";
    t.undecided.push_back(p.where + " (" + std::to_string(p.boards) + " boards): " + cause + ", " + std::to_string(e.turns) + " turns, " +
                          std::to_string(e.generator_nodes) + " generator nodes, stopped by " + fractal::budget_stop_name(e.generator_stop) +
                          (e.generator_failed ? " (it threw)" : "") + ", " + std::to_string(e.detector_undecided) + " successors undecided" +
                          "; the search's claim: " + claim_mark(v.look));
  }
  if (v.cls == Class::FalseMate) {
    if (e.existence == Existence::None) ++t.false_mate_no_mate;
    if (v.look.turn_check == TurnCheck::DoesNotReplay || v.look.turn_check == TurnCheck::NotMate) ++t.false_mate_turn;
  }
  t.turns += e.turns;
  t.in_check += e.in_check;
  t.detector_calls += e.detector_calls;
  t.detector_nodes += e.detector_nodes;
  t.generator_nodes += e.generator_nodes;
  t.witness_rejected += e.witness_rejected;
  t.search_nodes += v.look.counters.nodes;
  if (v.look.judge == Judge::NoTurn) ++t.judged_no_turn;
  if (v.look.judge == Judge::NoTurn && v.look.naive_confirmed) ++t.judged_naive;
  if (v.look.judge == Judge::Refuted) ++t.judged_refuted;
  if (v.look.judge == Judge::Unfinished) ++t.judged_unfinished;
  if (e.generator_stop == fractal::BudgetStop::Memory) ++t.generator_memory_stops;
  t.detector_memory_stops += e.detector_memory_stops;
  if (v.look.turn_check_memory_stop) ++t.detector_memory_stops;
  mix(t.checksum, static_cast<std::uint64_t>(v.cls));
  mix(t.checksum, static_cast<std::uint64_t>(e.existence));
  mix(t.checksum, e.turns);
  mix(t.checksum, e.detector_calls);
  mix(t.checksum, static_cast<std::uint64_t>(claim_of(v.look)));
  if (v.cls == Class::Missed || v.cls == Class::FalseMate) t.findings.push_back(finding_line(p, v));
  if (e.witness_rejected > 0) {
    t.findings.push_back("WITNESS REJECTED at " + p.where + ": " + std::to_string(e.witness_rejected) +
                         " checkmating turns the generator yielded did not replay to its successor");
  }
}

std::size_t finding_count(const Tally& t) noexcept {
  return t.by_class[static_cast<std::size_t>(Class::Missed)] + t.by_class[static_cast<std::size_t>(Class::FalseMate)] +
         static_cast<std::size_t>(t.witness_rejected);
}

fractal_searchcheck::Closing close(const Tally& t, std::optional<std::uint64_t> expected) {
  return fractal_searchcheck::closing(finding_count(t), expected, t.checksum);
}

// ---- the program ---------------------------------------------------------------------------------

namespace {

const char* const kUsage =
    "fractal-searchcheck --mates start|all: NM16's mates in one, each found by the default search at depth one.\n"
    "  --mates start|all   start: the turn starts of the start games (the count of record); all: every t0database\n"
    "                      turn start the tool's other checks use\n"
    "  --records DIR       the *.5dpgn records (required)\n"
    "  --split FILE        default data/splits/t0database-nd8.tsv\n"
    "  --variants FILE     default data/t0database/variants.tsv\n"
    "  --stride S          keep every S-th position of the set, in order (default 1)\n"
    "  --net NAME          bootstrap (default: the engine's net) or test:SEED\n"
    "  --path NAME         the evaluator's kernel path (default: the widest this machine runs)\n"
    "  --enum-nodes N      the enumeration's generator: nodes (default 5000000)\n"
    "  --enum-stored N     the enumeration's generator: positions held (default 200000)\n"
    "  --detect-nodes N    each detector call: nodes (default 1000000)\n"
    "  --detect-stored N   each detector call: positions held (default 200000)\n"
    "  --expect C          exit 1 unless the checksum is C (both printed when they differ)\n"
    "  --jobs N            examine N positions at a time, each on a thread with a search of its own (default 1, at most\n"
    "                      256): the same counts and checksum, sooner. A job can hold 2 GB at the widest positions\n"
    "  --times FILE        one line a position: its index, place, boards, class, existence, turns, the enumeration's and\n"
    "                      the search's seconds (for scale, never a check; to choose a stride), the search's nodes and its\n"
    "                      claim\n"
    "The search is SearchOptions' defaults (quiescence 2, the candidate limit, its own budgets), one thread a search, depth 1,\n"
    "no node limit, a cleared table before each position. Every other option of the tool is refused here.\n";

struct Options {
  bool start_set = true;
  std::string records;
  std::string split = "data/splits/t0database-nd8.tsv";
  std::string variants = "data/t0database/variants.tsv";
  std::size_t stride = 1;
  bool bootstrap = true;
  std::uint64_t seed = 1;
  std::optional<fractal::Path> path;
  Budgets budgets;
  std::optional<std::uint64_t> expect;
  std::string times;
  int jobs = 1;
};

using fractal_searchcheck::whole_number;

Options read_options(const std::vector<std::string>& args, bool& help) {
  Options o;
  bool mates = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view flag = args[i];
    if (flag == "--help" || flag == "-h") {
      help = true;
      return o;
    }
    if (i + 1 >= args.size()) throw std::invalid_argument(std::string(flag) + ": a value must follow (--mates start --help lists the options)");
    const std::string_view value = args[++i];
    if (flag == "--mates") {
      if (value != "start" && value != "all") throw std::invalid_argument("--mates: start or all");
      o.start_set = value == "start";
      mates = true;
    } else if (flag == "--records") {
      o.records = value;
    } else if (flag == "--split") {
      o.split = value;
    } else if (flag == "--variants") {
      o.variants = value;
    } else if (flag == "--stride") {
      o.stride = whole_number<std::size_t>(flag, value, 1, std::size_t{1} << 30);
    } else if (flag == "--enum-nodes") {
      o.budgets.generator_nodes = whole_number<std::uint64_t>(flag, value, 1, std::uint64_t{1} << 40);
    } else if (flag == "--enum-stored") {
      o.budgets.generator_stored = whole_number<std::size_t>(flag, value, 1, std::size_t{1} << 32);
    } else if (flag == "--detect-nodes") {
      o.budgets.detector_nodes = whole_number<std::uint64_t>(flag, value, 1, std::uint64_t{1} << 40);
    } else if (flag == "--detect-stored") {
      o.budgets.detector_stored = whole_number<std::size_t>(flag, value, 1, std::size_t{1} << 32);
    } else if (flag == "--times") {
      o.times = value;
    } else if (flag == "--jobs") {
      o.jobs = whole_number<int>(flag, value, 1, 256);
    } else if (flag == "--expect") {
      o.expect = fractal_searchcheck::read_expect(value);
    } else if (flag == "--net") {
      if (value == "bootstrap") {
        o.bootstrap = true;
      } else if (value.starts_with("test:")) {
        o.bootstrap = false;
        o.seed = whole_number<std::uint64_t>(flag, value.substr(5), 0, ~std::uint64_t{0});
      } else {
        throw std::invalid_argument("--net: bootstrap or test:SEED");
      }
    } else if (flag == "--path") {
      fractal::Path p = fractal::Path::Scalar;
      if (!fractal::path_named(std::string(value).c_str(), p)) throw std::invalid_argument("--path: no kernel path is called that");
      if (!fractal::supported(p)) throw std::invalid_argument("--path: this machine does not run that path");
      o.path = p;
    } else {
      throw std::invalid_argument(std::string(flag) + ": not an option of --mates (the search is the default search; --mates start --help)");
    }
  }
  if (!mates) throw std::invalid_argument("--mates start|all is required");
  if (o.records.empty()) throw std::invalid_argument("--records DIR is required");
  return o;
}

struct CloseFile {
  void operator()(std::FILE* f) const noexcept { std::fclose(f); }
};

constexpr const char* kBucketNames[4] = {"<50", "50-99", "100-199", "200+"};
std::size_t bucket_of(std::size_t boards) { return boards < 50 ? 0 : boards < 100 ? 1 : boards < 200 ? 2 : 3; }

struct Bucket {
  std::size_t positions = 0;
  std::array<std::size_t, kClasses> by_class{};
  std::size_t with_mate = 0;
  double enum_seconds = 0;
  double search_seconds = 0;
};

// The net named by its content, not by the option that asked for it: "bootstrap" only when its
// weights are the engine's net's, "test:SEED" only when they are that test net's.
std::string net_name(const fractal::Net& net, const Options& o) {
  if (net.params() == fractal::bootstrap_net().params()) return "bootstrap";
  if (!o.bootstrap && net.params() == fractal::test_net(o.seed).params()) return "test:" + std::to_string(o.seed);
  return "neither the engine's net nor the test net asked for";
}

std::string on_off(bool b) { return b ? "on" : "off"; }

// The search's options as the search holds them, each " name=value," (the value-shaping ones, every switch of the
// heuristics and of the order, and the budgets), so that a case can hold every one to a fresh SearchOptions.
std::string search_line(const fractal::SearchOptions& h) {
  std::string s = "the search, its options as it holds them:";
  auto put = [&s](const char* name, const std::string& value) { s += std::string(" ") + name + "=" + value + ","; };
  put("quiescence_turns", std::to_string(h.quiescence_turns));
  put("quiescence_captures", std::to_string(h.quiescence_captures));
  put("quiescence_evasions", std::to_string(h.quiescence_evasions));
  put("exchange_test", on_off(h.exchange_test));
  put("candidate_limit", on_off(h.candidate_limit));
  put("history", on_off(h.history));
  put("killers", on_off(h.killers));
  put("reverse_futility", on_off(h.reverse_futility));
  put("null_move", on_off(h.null_move));
  put("iir", on_off(h.iir));
  put("late_move_caps", on_off(h.late_move_caps));
  put("lmr", on_off(h.lmr));
  put("rank_pruning", on_off(h.rank_pruning));
  put("branches_last_root", on_off(h.branches_last_root));
  put("branches_last_below", on_off(h.branches_last_below));
  put("neutral_landing", on_off(h.neutral_landing));
  put("neutral_optional", on_off(h.neutral_optional));
  put("root_mate_check", on_off(h.root_mate_check));
  put("root_mate_nodes", std::to_string(h.root_mate_nodes));
  put("root_mate_stored", std::to_string(h.root_mate_stored));
  put("root_mate_total", std::to_string(h.root_mate_total));
  put("generator_nodes", std::to_string(h.generator_nodes));
  put("generator_stored", std::to_string(h.generator_stored));
  put("detector_nodes", std::to_string(h.detector_nodes));
  put("detector_stored", std::to_string(h.detector_stored));
  put("root_detector_retries", std::to_string(h.root_detector_retries));
  put("turn_finder", fractal::turn_finder_use_name(h.turn_finder));
  put("turn_finder_nodes", std::to_string(h.turn_finder_nodes));
  put("turn_finder_conflicts", std::to_string(h.turn_finder_conflicts));
  put("quiescence_generator_nodes", std::to_string(h.quiescence_generator_nodes));
  put("node_limit", h.node_limit ? std::to_string(*h.node_limit) : std::string("none"));
  put("table_entries", std::to_string(h.table_entries));
  put("hint_replay", on_off(h.hint_replay));
  put("aspiration_delta", std::to_string(h.aspiration_delta));
  put("aspiration_depth", std::to_string(h.aspiration_depth));
  put("aspiration_widenings", std::to_string(h.aspiration_widenings));
  put("deepen", on_off(h.deepen));
  put("pvs", on_off(h.pvs));
  put("new_generation", on_off(h.new_generation));
  put("eval_cache", std::to_string(h.eval_cache));
  return s + " (the generator's nodes on top of the move count; the evaluator's cache set by the tool, as its other checks set it, "
             "SearchOptions' own default being " + std::to_string(fractal::SearchOptions{}.eval_cache) +
         "); one thread, depth " + std::to_string(kDepth) + ", the table cleared before each position";
}

// `jobs` threads, each with an examiner of its own, take the next position in turn; `take` is called on this thread for
// every verdict, in the positions' order. What a thread throws ends the run and is thrown here.
void examine_side_by_side(const std::vector<Position>& set, int jobs, const std::function<std::unique_ptr<Examiner>()>& make,
                          const std::function<void(std::size_t, const Verdict&, const ExamineSeconds&)>& take) {
  struct Done {
    Verdict verdict;
    ExamineSeconds seconds;
  };
  std::vector<std::unique_ptr<Done>> done(set.size());
  std::atomic<std::size_t> next{0};
  std::mutex m;
  std::condition_variable came;
  std::exception_ptr error;
  const auto work = [&] {
    try {
      const std::unique_ptr<Examiner> ex = make();
      for (std::size_t i = next.fetch_add(1); i < set.size(); i = next.fetch_add(1)) {
        auto d = std::make_unique<Done>();
        d->verdict = ex->examine(set[i].state, &d->seconds);
        const std::lock_guard<std::mutex> lock(m);
        done[i] = std::move(d);
        came.notify_one();
      }
    } catch (...) {
      next.store(set.size());
      const std::lock_guard<std::mutex> lock(m);
      if (!error) error = std::current_exception();
      came.notify_one();
    }
  };
  std::vector<std::thread> threads;
  struct Join {
    std::vector<std::thread>& threads;
    std::atomic<std::size_t>& next;
    std::size_t end;
    ~Join() {
      next.store(end);
      for (std::thread& t : threads) t.join();
    }
  } join{threads, next, set.size()};
  threads.reserve(static_cast<std::size_t>(jobs));
  for (int k = 0; k < jobs; ++k) threads.emplace_back(work);
  for (std::size_t i = 0; i < set.size(); ++i) {
    std::unique_ptr<Done> d;
    {
      std::unique_lock<std::mutex> lock(m);
      came.wait(lock, [&] { return done[i] != nullptr || error; });
      if (!done[i]) std::rethrow_exception(error);
      d = std::move(done[i]);
    }
    take(i, d->verdict, d->seconds);
  }
}

int run(const std::vector<std::string>& args, const std::function<std::vector<GameState>(const std::string&)>& all_positions, std::FILE* out,
        const Seams& seams) {
  using Clock = std::chrono::steady_clock;
  const Clock::time_point t0 = Clock::now();
  bool help = false;
  const Options o = read_options(args, help);
  if (help) {
    std::fputs(kUsage, out);
    return 0;
  }
  const fractal::Net net = o.bootstrap ? fractal::bootstrap_net() : fractal::test_net(o.seed);
  std::vector<Position> set;
  std::string loaded;
  if (o.start_set) {
    fractal::selfplay::Sources sources;
    fractal::selfplay::load_records(sources, o.records, o.split, o.variants);
    loaded = "start games: " + std::to_string(sources.listed_start) + " listed, " + std::to_string(sources.listed_usable) + " usable, " +
             std::to_string(sources.other_setup) + " on another set-up, " + std::to_string(sources.absent) + " absent, " +
             std::to_string(sources.not_replayed) + " not replaying; " + std::to_string(sources.records.size()) + " record games; " +
             std::to_string(sources.held_out.size()) + " held-out games, none read";
    set = start_positions(sources);
  } else {
    std::vector<GameState> states = all_positions(o.records);
    for (std::size_t i = 0; i < states.size(); ++i) {
      const std::size_t boards = states[i].multiverse().board_count();
      set.push_back({std::move(states[i]), "t0database turn start " + std::to_string(i), boards});
    }
    loaded = "every distinct t0database turn start in record order, as the tool's other checks read them (parse mode)";
  }
  const std::size_t distinct = set.size();
  set = every(std::move(set), o.stride);
  std::fprintf(stderr, "fractal-searchcheck --mates: %zu positions taken of %zu\n", set.size(), distinct);

  fractal::SearchOptions options;  // the default search
  options.eval_cache = kEvalCache;
  options.evaluator.path = o.path;
  Examiner ex(net, options, o.budgets, seams);
  if (seams.on_search) seams.on_search(ex.search());
  std::unique_ptr<std::FILE, CloseFile> times;
  if (!o.times.empty()) {
    times.reset(std::fopen(o.times.c_str(), "w"));
    if (!times) throw std::runtime_error("--times: cannot write " + o.times);
    std::fputs("index\twhere\tboards\tclass\texistence\tturns\tenumeration_s\tsearch_s\tsearch_nodes\tsearch_claim\n", times.get());
  }
  Tally t;
  std::array<Bucket, 4> buckets{};
  // Position i's verdict into the tally, called for each in order.
  const auto take = [&](std::size_t i, const Verdict& v, const ExamineSeconds& sec) {
    const Position& p = set[i];
    add(t, p, v);
    Bucket& k = buckets[bucket_of(p.boards)];
    ++k.positions;
    ++k.by_class[static_cast<std::size_t>(v.cls)];
    if (v.enumeration.existence == Existence::Mate) ++k.with_mate;
    k.enum_seconds += sec.enumeration;
    k.search_seconds += sec.search;
    if (times) {
      std::fprintf(times.get(), "%zu\t%s\t%zu\t%s\t%s\t%llu\t%.3f\t%.3f\t%llu\t%s\n", i, p.where.c_str(), p.boards, class_name(v.cls),
                   existence_name(v.enumeration.existence), static_cast<unsigned long long>(v.enumeration.turns), sec.enumeration, sec.search,
                   static_cast<unsigned long long>(v.look.counters.nodes), claim_mark(v.look).c_str());
      std::fflush(times.get());
    }
    if ((i + 1) % 500 == 0) std::fprintf(stderr, "fractal-searchcheck --mates: %zu positions\n", i + 1);
  };
  if (o.jobs == 1) {
    for (std::size_t i = 0; i < set.size(); ++i) {
      ExamineSeconds sec;
      const Verdict v = ex.examine(set[i].state, &sec);
      take(i, v, sec);
    }
  } else {
    examine_side_by_side(set, o.jobs, [&] { return std::make_unique<Examiner>(net, options, o.budgets, seams); }, take);
  }
  const double total = std::chrono::duration<double>(Clock::now() - t0).count();
  const fractal_searchcheck::Closing closing = close(t, o.expect);

  std::fprintf(out, "fractal-searchcheck --mates %s: %s, stride %zu, net %s, path %s\n", o.start_set ? "start" : "all", o.records.c_str(), o.stride,
              net_name(net, o).c_str(), fractal::path_name(ex.search().evaluator().path()));
  std::fprintf(out, "%s\n", search_line(ex.search().options()).c_str());
  std::fprintf(out, "the enumeration: the neutral scorer, generator %llu nodes and %zu positions; each detector call %llu nodes and %zu positions\n",
              static_cast<unsigned long long>(o.budgets.generator_nodes), o.budgets.generator_stored,
              static_cast<unsigned long long>(o.budgets.detector_nodes), o.budgets.detector_stored);
  std::fprintf(out, "set: %s\n", loaded.c_str());
  std::fprintf(out, "positions: %zu distinct, %zu taken\n", distinct, set.size());
  std::fprintf(out, "by boards (seconds for scale, not a check): positions, with a mate in one, found, missed, false mates, undecided, "
              "enumeration s, search s\n");
  for (std::size_t b = 0; b < 4; ++b) {
    const Bucket& k = buckets[b];
    std::fprintf(out, "  %-8s %7zu %6zu %6zu %4zu %4zu %6zu %9.1f %9.1f\n", kBucketNames[b], k.positions, k.with_mate,
                k.by_class[static_cast<std::size_t>(Class::Found)], k.by_class[static_cast<std::size_t>(Class::Missed)],
                k.by_class[static_cast<std::size_t>(Class::FalseMate)], k.by_class[static_cast<std::size_t>(Class::Undecided)], k.enum_seconds,
                k.search_seconds);
  }
  std::fprintf(out, "examined: %zu\n", t.positions);
  std::fprintf(out, "with a mate in one (the enumeration's witness): %zu\n", t.with_mate);
  std::fprintf(out, "found at depth one: %zu\n", t.by_class[static_cast<std::size_t>(Class::Found)]);
  std::fprintf(out, "missed: %zu\n", t.by_class[static_cast<std::size_t>(Class::Missed)]);
  std::fprintf(out, "false mates: %zu (where no legal turn mates: %zu; whose turn does not replay or mate: %zu)\n",
              t.by_class[static_cast<std::size_t>(Class::FalseMate)], t.false_mate_no_mate, t.false_mate_turn);
  std::fprintf(out, "no mate in one, none claimed: %zu\n", t.by_class[static_cast<std::size_t>(Class::NoMate)]);
  std::fprintf(out, "undecided: %zu (the enumeration's budget: %zu; a detector's budget: %zu; the search's turn: %zu; of them, the search's mate "
              "confirmed by replay and detector: %zu)\n",
              t.by_class[static_cast<std::size_t>(Class::Undecided)], t.undecided_generator, t.undecided_detector, t.undecided_search_turn,
              t.undecided_search_confirmed);
  std::fprintf(out, "enumeration: %llu turns yielded, %llu successors in check, %llu detector calls, %llu detector nodes, %llu generator nodes; "
              "witnesses rejected %llu\n",
              static_cast<unsigned long long>(t.turns), static_cast<unsigned long long>(t.in_check), static_cast<unsigned long long>(t.detector_calls),
              static_cast<unsigned long long>(t.detector_nodes), static_cast<unsigned long long>(t.generator_nodes),
              static_cast<unsigned long long>(t.witness_rejected));
  std::fprintf(out, "stops by the memory ceiling, an estimate in bytes whose reach may differ by target (0 for a checksum every target "
              "shares): enumerations %zu, detector calls %llu\n",
              t.generator_memory_stops, static_cast<unsigned long long>(t.detector_memory_stops));
  std::fprintf(out, "the search's mates judged again by a turn generator run to its end: %zu confirmed (%zu of them by the naive detector too, which "
              "shares no search with it), %zu refuted, %zu not finished within the enumeration's budget\n",
              t.judged_no_turn, t.judged_naive, t.judged_refuted, t.judged_unfinished);
  std::fprintf(out, "search nodes: %llu; the whole run %.1f s\n", static_cast<unsigned long long>(t.search_nodes), total);
  for (const std::string& u : t.undecided) std::fprintf(out, "  undecided %s\n", u.c_str());
  std::fprintf(out, "checksum over (class, existence, turns, detector calls, the search's claim) of every position in order: %llu\n",
              static_cast<unsigned long long>(t.checksum));
  std::fprintf(out, "%s\n", closing.findings_line.c_str());
  for (const std::string& f : t.findings) std::fprintf(out, "  %s\n", f.c_str());
  if (!closing.expect_line.empty()) std::fprintf(out, "%s\n", closing.expect_line.c_str());
  return closing.status;
}

}  // namespace

int run_program(const std::vector<std::string>& args, const std::function<std::vector<GameState>(const std::string&)>& all_positions,
                std::FILE* out, const Seams& seams) {
  try {
    return run(args, all_positions, out, seams);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fractal-searchcheck --mates: %s\n", e.what());
    return 2;
  }
}

}  // namespace fractal_mates

// tests/test_evaluator.cpp - the tests of the evaluator: per-board records built from the
// lineage parent, the content cache that holds them, and the evaluation through them
// (include/fractal/evaluator.hpp; spec 8.2, 8.3; NM2), and of the royal flags of
// include/fractal/eval.hpp (spec 6.1 step 3).
//
// New code, written for Fractal. It reads the copied engine through its public headers
// (the turn generator among them), the copied test helpers (the framework, the test Rng),
// the random games of tests/relation_games.hpp and the hand-built positions of
// tests/eval_positions.hpp; it implements no rule, and takes no test position or test from
// any other implementation. The reference every evaluation is held to is
// fractal::evaluate, itself held to a second evaluator by tests/test_eval.cpp.
//
//  - NM2: one evaluator per net, kept across every turn start of the random games in
//    order, then a depth-2 tree below a sample of them in the order a search visits it,
//    then the hand-built positions twice: every field of every evaluation equal to the
//    reference's, with the bootstrap net and two test nets.
//  - The same through caches of 1, 4 and 16 entries, and with the hash replaced so that
//    every board falls in one set, or every board has one hash.
//  - The same in reversed and in shuffled order.
//  - A record built from a parent equals the record from scratch: every board of the
//    random games that has a parent, and pairs built by hand.
//  - A branch's first board is built from the board it branched from; a board whose
//    parent is not cached, from scratch.
//  - The en-passant care, and the rules in the relation part's key.
//  - The claim that a head's on-board facts depend on its content alone, rule set by rule
//    set, in every context the random games give and alone on a board of its own.
//  - The royal flags, by hand and against the engine's in_check.
//  - The cache's least-recently-used replacement, by its stats.
//  - The pins of tests/test_eval.cpp, reproduced through the evaluator.
//  - The kernels' paths (include/fractal/kernels.hpp; spec 8.4; NM4): every supported
//    path's evaluator equal to the reference on every node with each net, through a large
//    cache and a cache of 4 entries, counting off; and counting on, the counters too; one
//    checksum per net on every path, equal to the pins, and a position and its colour swap
//    scoring the same, the paths printed; a record from a parent through every path.
//  - The relation scopes (spec 8.5, NM6; arm NX4): an evaluator made for attacks alone or
//    for no relations equal to the reference under that scope on every node, every path,
//    with the bootstrap net and test net 1; evaluators of the three scopes run side by side
//    on the same nodes, each equal to its own scope's reference; and, from the evaluator's
//    own counts, no call of movegen with no relations and no defence record asked for with
//    attacks alone.
// The evaluators the cases above hold to every field of the reference count (evaluator.hpp,
// "The counters") and run the default path, so that the suite run with FRACTAL_SIMD set
// runs them all through that path.
// Four long_ cases, run with --long: NM2 over a tree below every third turn start; the
// claim under every boolean rule option; the numbers the gate report gives, printed; and
// each path's timings, with the first head layer's zero-block skip measured.
// The turn generator's scorer takes doubles; the test feeds it small integers. The
// printed report divides in integers.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "eval_positions.hpp"
#include "fractal/eval.hpp"
#include "fractal/evaluator.hpp"
#include "fractal/features.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/relation_scan.hpp"
#include "t5d/rules.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using namespace t5d;
using fractal::Evaluation;
using fractal::Evaluator;
using fractal::EvaluatorStats;
using fractal::Net;
using fractal::NetParams;
using fractal::PerBoardRecord;
using fractal::RelationFact;
using fractal_test::board_of;
using fractal_test::facts_of;
using fractal_test::games;
using fractal_test::one_timeline;
using fractal_test::Played;
using fractal_test::sq;

namespace {

// ---- the nets ------------------------------------------------------------------------------

const Net& boot() {
  static const Net n = fractal::bootstrap_net();
  return n;
}
const Net& net1() {
  static const Net n = fractal::test_net(1);
  return n;
}
const Net& net2() {
  static const Net n = fractal::test_net(2);
  return n;
}
const std::array<const Net*, 3>& nets() {
  static const std::array<const Net*, 3> all = {&boot(), &net1(), &net2()};
  return all;
}
const char* net_name(std::size_t k) { return k == 0 ? "bootstrap" : k == 1 ? "test net 1" : "test net 2"; }

// Entries enough that nothing below is ever evicted from them.
constexpr std::size_t kLarge = 16384;

// An evaluator that counts, so that every field, the counters included, can be held to the
// reference's (evaluator.hpp, "The counters"), on the default path: FRACTAL_SIMD's, else the
// widest this machine runs.
fractal::EvaluatorOptions counting() {
  fractal::EvaluatorOptions o;
  o.counting = true;
  return o;
}

// An evaluator on `path`, counting or not.
fractal::EvaluatorOptions on(fractal::Path path, bool count) {
  fractal::EvaluatorOptions o;
  o.path = path;
  o.counting = count;
  return o;
}

// Every supported path, the scalar one first.
std::vector<fractal::Path> supported_paths() {
  std::vector<fractal::Path> out;
  for (const fractal::Path p : {fractal::Path::Scalar, fractal::Path::Avx2, fractal::Path::Avx512, fractal::Path::Neon}) {
    if (fractal::supported(p)) out.push_back(p);
  }
  return out;
}

std::string path_names() {
  std::string s;
  for (const fractal::Path p : supported_paths()) s += std::string(s.empty() ? "" : " ") + fractal::path_name(p);
  return s;
}

std::size_t one(bool b) { return b ? std::size_t{1} : std::size_t{0}; }

// n / d in tenths, rounded down, as "12.3": for the printed report.
std::string tenths(std::uint64_t n, std::uint64_t d) {
  const std::uint64_t t = d == 0 ? 0 : n * 10 / d;
  return std::to_string(t / 10) + "." + std::to_string(t % 10);
}

// ---- comparing evaluations -----------------------------------------------------------------

// FNV-1a over 64-bit words.
struct Words {
  std::uint64_t h = 0xCBF29CE484222325ull;
  void feed(std::int64_t v) noexcept {
    h ^= static_cast<std::uint64_t>(v);
    h *= 0x100000001B3ull;
  }
};

// Every field of an evaluation: score, output, material term, count class, stack, royal
// flags, the 2,944 head inputs, both hidden layers and every counter.
std::uint64_t digest(const Evaluation& e) {
  Words w;
  w.feed(e.score);
  w.feed(e.output);
  w.feed(e.material);
  w.feed(e.count_class);
  w.feed(e.stack);
  w.feed(e.royal_attacked[0] ? 1 : 0);
  w.feed(e.royal_attacked[1] ? 1 : 0);
  for (const std::uint16_t x : e.head_input) w.feed(x);
  for (const std::uint8_t x : e.hidden1) w.feed(x);
  for (const std::uint8_t x : e.hidden2) w.feed(x);
  for (std::size_t i = 0; i < e.counters.below.size(); ++i) {
    w.feed(static_cast<std::int64_t>(e.counters.below[i]));
    w.feed(static_cast<std::int64_t>(e.counters.above[i]));
  }
  w.feed(static_cast<std::int64_t>(e.counters.pooled_capped));
  w.feed(static_cast<std::int64_t>(e.counters.relation_overflow));
  return w.h;
}

// Every field but the clip counters and the pooled caps, which an evaluator that does not
// count leaves at zero (the relation overflow is in).
std::uint64_t digest_uncounted(const Evaluation& e) {
  Evaluation x = e;
  x.counters.below = {};
  x.counters.above = {};
  x.counters.pooled_capped = 0;
  return digest(x);
}

// Whether an evaluation's clip counters and pooled caps are all zero.
bool uncounted(const Evaluation& e) {
  bool zero = e.counters.pooled_capped == 0;
  for (std::size_t i = 0; i < e.counters.below.size(); ++i) zero = zero && e.counters.below[i] == 0 && e.counters.above[i] == 0;
  return zero;
}

// The first field in which two evaluations differ, or "".
std::string difference(const Evaluation& a, const Evaluation& b) {
  const auto pair = [](const std::string& what, long long x, long long y) {
    return what + " " + std::to_string(x) + " vs " + std::to_string(y);
  };
  if (a.score != b.score) return pair("score", a.score, b.score);
  if (a.output != b.output) return pair("output", a.output, b.output);
  if (a.material != b.material) return pair("material term", a.material, b.material);
  if (a.count_class != b.count_class) return pair("count class", a.count_class, b.count_class);
  if (a.stack != b.stack) return pair("stack", a.stack, b.stack);
  for (std::size_t c = 0; c < 2; ++c) {
    if (a.royal_attacked[c] != b.royal_attacked[c]) return pair("royal flag " + std::to_string(c), a.royal_attacked[c], b.royal_attacked[c]);
  }
  for (std::size_t i = 0; i < a.head_input.size(); ++i) {
    if (a.head_input[i] != b.head_input[i]) return pair("head input " + std::to_string(i), a.head_input[i], b.head_input[i]);
  }
  for (std::size_t j = 0; j < a.hidden1.size(); ++j) {
    if (a.hidden1[j] != b.hidden1[j]) return pair("hidden1 " + std::to_string(j), a.hidden1[j], b.hidden1[j]);
    if (a.hidden2[j] != b.hidden2[j]) return pair("hidden2 " + std::to_string(j), a.hidden2[j], b.hidden2[j]);
  }
  for (std::size_t i = 0; i < a.counters.below.size(); ++i) {
    if (a.counters.below[i] != b.counters.below[i] || a.counters.above[i] != b.counters.above[i]) {
      return pair("clip counters " + std::to_string(i), static_cast<long long>(a.counters.below[i] * 100000 + a.counters.above[i]),
                  static_cast<long long>(b.counters.below[i] * 100000 + b.counters.above[i]));
    }
  }
  if (a.counters.pooled_capped != b.counters.pooled_capped) {
    return pair("pooled caps", static_cast<long long>(a.counters.pooled_capped), static_cast<long long>(b.counters.pooled_capped));
  }
  if (a.counters.relation_overflow != b.counters.relation_overflow) {
    return pair("relation overflow", static_cast<long long>(a.counters.relation_overflow),
                static_cast<long long>(b.counters.relation_overflow));
  }
  return "";
}

// Holds the evaluator's evaluation of `s` equal to the reference's, naming `where`.
void expect_reference(Evaluator& ev, const GameState& s, const std::string& where) {
  const Evaluation got = ev.evaluate(s);
  const Evaluation want = fractal::evaluate(ev.net(), s);
  const std::string what = difference(got, want);
  if (!what.empty()) t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what);
}

// ---- the node set: turn starts, a tree below a sample, hand-built positions -----------------

struct Node {
  enum class Kind { TurnStart, Tree, HandBuilt };
  std::string name;
  GameState state;
  Kind kind = Kind::TurnStart;
  bool default_rules = false;
};

std::uint64_t mix(std::uint64_t x) noexcept {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

// Small integer scores from a hash of the option, so that siblings share sub-moves in
// varied orders. (The turn generator's interface takes doubles; these are integers.)
class OrderScorer final : public TurnScorer {
 public:
  double leave(int timeline) const override {
    return -static_cast<double>(mix(static_cast<std::uint64_t>(timeline + 4096)) % 4);
  }
  double move(const Move& m, int timeline) const override {
    std::uint64_t h = 0;
    for (const int x : {m.from_timeline, m.from_half_turn, int{m.from_square}, m.to_timeline, m.to_half_turn, int{m.to_square},
                        timeline, m.promotes() ? index_of(m.promotion) + 1 : 0}) {
      h = mix(h ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)));
    }
    return static_cast<double>(h % 8);
  }
};

constexpr std::size_t kSampleEvery = 18;     // turn starts sampled for the tree: by default
constexpr std::size_t kWideSampleEvery = 3;  // and in the long case
constexpr std::size_t kChildren = 4;         // the first successors of a sampled turn start
constexpr std::size_t kGrandchildren = 2;    // the first successors of each of those
constexpr std::uint64_t kGeneratorNodes = 20000;

// `s`, then the first `width` successors the turn generator yields, each followed by its
// own subtree: the order a depth-first search visits them.
void grow(const GameState& s, int depth, const std::string& name, bool default_rules, std::vector<Node>& out) {
  out.push_back({name, s, Node::Kind::Tree, default_rules});
  if (depth == 0 || s.obligations_met()) return;
  const OrderScorer scorer;
  TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(kGeneratorNodes));
  const std::size_t width = depth == 2 ? kChildren : kGrandchildren;
  for (std::size_t k = 0; k < width; ++k) {
    std::optional<GeneratedTurn> turn = gen.next();
    if (!turn) break;
    grow(turn->result, depth - 1, name + "/" + std::to_string(k), default_rules, out);
  }
}

// Every turn start of the random games in order; then the tree below every `every`-th of
// them, in the order a search visits it; then the hand-built positions. With the
// reference's digest of each node for each net.
struct NodeSet {
  std::vector<Node> nodes;
  std::array<std::vector<std::uint64_t>, 3> digests;
  std::array<std::vector<std::uint64_t>, 3> uncounted;  // digest_uncounted's
};

NodeSet make_node_set(std::size_t every) {
  NodeSet set;
  std::vector<Node>& out = set.nodes;
  for (const Played& game : games()) {
    const bool standard = game.turn_starts.front().rules() == RuleOptions{};
    for (std::size_t t = 0; t < game.turn_starts.size(); ++t) {
      out.push_back({game.name + ", turn start " + std::to_string(t), game.turn_starts[t], Node::Kind::TurnStart, standard});
    }
  }
  for (const Played& game : games()) {
    const bool standard = game.turn_starts.front().rules() == RuleOptions{};
    for (std::size_t t = 0; t < game.turn_starts.size(); t += every) {
      grow(game.turn_starts[t], 2, game.name + ", tree below turn start " + std::to_string(t), standard, out);
    }
  }
  for (const auto& [name, s] : fractal_test::hand_built()) out.push_back({name, s, Node::Kind::HandBuilt, false});
  fractal::InputScratch scratch;
  fractal::EvalInputs in;
  for (const Node& n : out) {
    fractal::eval_inputs(n.state, in, scratch);
    for (std::size_t k = 0; k < 3; ++k) {
      const Evaluation e = fractal::evaluate(*nets()[k], in);
      set.digests[k].push_back(digest(e));
      set.uncounted[k].push_back(digest_uncounted(e));
    }
  }
  return set;
}

const NodeSet& node_set() {
  static const NodeSet set = make_node_set(kSampleEvery);
  return set;
}
const NodeSet& wide_node_set() {
  static const NodeSet set = make_node_set(kWideSampleEvery);
  return set;
}
const std::vector<Node>& nodes() { return node_set().nodes; }

// The evaluator's evaluation of node i of `set` against the reference's digest for net k.
void compare(Evaluator& ev, const NodeSet& set, std::size_t k, std::size_t i, const std::string& how) {
  const Node& n = set.nodes[i];
  const Evaluation e = ev.evaluate(n.state);
  if (digest(e) == set.digests[k][i]) return;
  t5d_test::record_failure(__FILE__, __LINE__,
                           how + ", " + net_name(k) + ", " + n.name + ": " +
                               difference(e, fractal::evaluate(*nets()[k], n.state)));
}
void compare(Evaluator& ev, std::size_t k, std::size_t i, const std::string& how) { compare(ev, node_set(), k, i, how); }

// The same for an evaluator that does not count: every field but the clip counters and the
// pooled caps equal to the reference's, and those zero.
void compare_uncounted(Evaluator& ev, const NodeSet& set, std::size_t k, std::size_t i, const std::string& how) {
  const Node& n = set.nodes[i];
  const Evaluation e = ev.evaluate(n.state);
  const bool zero = uncounted(e);
  if (digest_uncounted(e) == set.uncounted[k][i] && zero) return;
  const Evaluation want = fractal::evaluate(*nets()[k], n.state);
  Evaluation masked = e;
  masked.counters.below = want.counters.below;
  masked.counters.above = want.counters.above;
  masked.counters.pooled_capped = want.counters.pooled_capped;
  t5d_test::record_failure(__FILE__, __LINE__,
                           how + ", " + net_name(k) + ", " + n.name + ": " +
                               (zero ? difference(masked, want) : std::string("a clip counter is not zero")));
}

// ---- records -------------------------------------------------------------------------------

PerBoardRecord scratch(const Net& net, const Board& b) {
  PerBoardRecord r;
  fractal::record_from_scratch(net, b, r);
  return r;
}

// What differs between two records' piece parts, or "".
std::string record_difference(const PerBoardRecord& a, const PerBoardRecord& b) {
  for (std::size_t v = 0; v < 2; ++v) {
    const std::string view = v == 0 ? "White's view: " : "Black's view: ";
    for (std::size_t c = 0; c < a.views[v].accumulator.size(); ++c) {
      if (a.views[v].accumulator[c] != b.views[v].accumulator[c]) {
        return view + "accumulator " + std::to_string(c) + " " + std::to_string(a.views[v].accumulator[c]) + " vs " +
               std::to_string(b.views[v].accumulator[c]);
      }
    }
    if (a.views[v].material != b.views[v].material) return view + "material";
    if (a.views[v].embedding != b.views[v].embedding) return view + "embedding";
    if (!(a.clips[v] == b.clips[v])) return view + "clips";
  }
  if (a.has_relations != b.has_relations) return "relation part present in one";
  return "";
}

// ---- the claim: on-board facts by content ----------------------------------------------------

// A fact's row-making fields: attacker code and square, victim code and square, en passant.
using FactKey = std::array<int, 5>;

std::vector<FactKey> on_board_facts(const std::vector<RelationFact>& facts, int timeline) {
  std::vector<FactKey> out;
  for (const RelationFact& f : facts) {
    if (f.attacker_timeline != timeline) continue;
    if (fractal::displacement_class(f.dl, f.dt) != fractal::Displacement::SameBoard) continue;
    out.push_back({f.attacker.code(), int{f.attacker_square}, f.victim.code(), int{f.victim_square}, f.en_passant ? 1 : 0});
  }
  std::sort(out.begin(), out.end());
  return out;
}

// A board's content as bytes: size, 64 codes, en-passant square.
std::string content_of(const Board& b) {
  std::string s;
  s.push_back(static_cast<char>(b.width()));
  s.push_back(static_cast<char>(b.height()));
  for (std::size_t i = 0; i < 64; ++i) s.push_back(static_cast<char>(b.codes()[i]));
  s.push_back(static_cast<char>(b.en_passant() + 1));
  return s;
}

struct ClaimTally {
  std::string rules;               // the rule set's name
  std::size_t heads = 0;           // head readings compared
  std::size_t contents = 0;        // distinct (content, colour if en passant)
  std::size_t mismatches = 0;      // readings whose on-board facts differ from the first of their content
  std::size_t alone = 0;           // contents read again alone on a board of their own
  std::size_t alone_mismatches = 0;
  std::size_t en_passant_boards = 0;           // distinct contents with an en-passant square
  std::size_t en_passant_other_colour_differs = 0;  // ... whose facts differ with the other colour to move
  std::string example;
};

struct ClaimResult {
  std::vector<ClaimTally> by_rules;     // one per rule set, in the order given
  std::size_t across_contents = 0;      // contents (with the colour) read under every rule set
  std::size_t across_differ = 0;        // ... whose facts differ between rule sets
  std::string across_example;
};

// A one-timeline position holding `board` alone at half-turn 2 (White to move) or 3.
GameState alone(const BoardRef& board, Colour to_move, const RuleOptions& rules) {
  Multiverse mv(board->size(), false);
  NewTimeline nt;
  nt.position = 0;
  nt.first_half_turn = to_move == Colour::White ? 2 : 3;
  nt.boards.push_back(board);
  mv.add_timeline(std::move(nt));
  mv.set_to_move(to_move);
  return GameState(std::move(mv), rules);
}

using RuleSets = std::vector<std::pair<std::string, RuleOptions>>;

// Every turn start of the random games read again under each rule set: each head's
// on-board facts against the first reading of the same content (with the colour to move
// on it, for a board with an en-passant square) under that rule set; then each content
// alone, either colour to move; then each content across the rule sets.
ClaimResult run_claim(const RuleSets& sets) {
  ClaimResult r;
  const std::size_t n = sets.size();
  r.by_rules.resize(n);
  // Per rule set: (content, colour tag) -> the first facts seen, and the board.
  std::vector<std::map<std::string, std::pair<std::vector<FactKey>, BoardRef>>> seen(n);
  for (const Played& game : games()) {
    for (const GameState& start : game.turn_starts) {
      for (std::size_t k = 0; k < n; ++k) {
        const GameState s(start.multiverse(), sets[k].second);
        const std::vector<RelationFact> facts = facts_of(s);
        ClaimTally& tally = r.by_rules[k];
        for (const TimelineRef& t : s.multiverse().timelines()) {
          const BoardRef& head = t->head();
          const int colour = head->en_passant() != kNoSquare ? index_of(to_move_at(t->last_half_turn())) : 2;
          const std::string key = content_of(*head) + static_cast<char>(colour);
          const std::vector<FactKey> f = on_board_facts(facts, t->position());
          ++tally.heads;
          const auto [it, fresh] = seen[k].try_emplace(key, f, head);
          if (fresh) continue;
          if (it->second.first != f) {
            ++tally.mismatches;
            if (tally.example.empty()) tally.example = game.name + ", timeline " + std::to_string(t->position());
          }
        }
      }
    }
  }
  std::map<std::string, std::vector<std::optional<std::vector<FactKey>>>> across;
  for (std::size_t k = 0; k < n; ++k) {
    const RuleOptions& rules = sets[k].second;
    ClaimTally& tally = r.by_rules[k];
    tally.rules = sets[k].first;
    for (const auto& [key, entry] : seen[k]) {
      ++tally.contents;
      std::vector<std::optional<std::vector<FactKey>>>& by = across[key];
      by.resize(n);
      by[k] = entry.first;
      const BoardRef& board = entry.second;
      const int colour = static_cast<unsigned char>(key.back());
      if (colour != 2) ++tally.en_passant_boards;
      for (const Colour c : {Colour::White, Colour::Black}) {
        const std::vector<FactKey> f = on_board_facts(facts_of(alone(board, c, rules)), 0);
        if (colour != 2 && colour != index_of(c)) {
          if (f != entry.first) ++tally.en_passant_other_colour_differs;
          continue;
        }
        ++tally.alone;
        if (f != entry.first) {
          ++tally.alone_mismatches;
          if (tally.example.empty()) tally.example = "a content alone, " + std::string(c == Colour::White ? "White" : "Black") + " to move";
        }
      }
    }
  }
  for (const auto& [key, by] : across) {
    bool all = true;
    for (const auto& f : by) all = all && f.has_value();
    if (!all) continue;
    ++r.across_contents;
    for (std::size_t k = 1; k < n; ++k) {
      if (*by[k] != *by[0]) {
        ++r.across_differ;
        if (r.across_example.empty()) r.across_example = sets[k].first;
        break;
      }
    }
  }
  return r;
}

// The five rule sets the random games use (relation_games.hpp's numbered_rules).
const ClaimResult& claim() {
  static const ClaimResult result = [] {
    RuleSets sets;
    for (int k = 0; k < 5; ++k) sets.emplace_back("rules " + std::to_string(k), fractal_test::numbered_rules(k));
    return run_claim(sets);
  }();
  return result;
}

// The default rules, and each boolean rule option the engine offers turned from its
// default alone (activation's options aside: they are read by no move).
RuleSets every_boolean_option() {
  const std::pair<const char*, bool RuleOptions::*> options[] = {
      {"moves_after_shift", &RuleOptions::moves_after_shift},
      {"turn_zero_reachable", &RuleOptions::turn_zero_reachable},
      {"sliders_cross_void", &RuleOptions::sliders_cross_void},
      {"past_self_blocks", &RuleOptions::past_self_blocks},
      {"earlier_playable_jump_branches", &RuleOptions::earlier_playable_jump_branches},
      {"inactive_history_is_destination", &RuleOptions::inactive_history_is_destination},
      {"brawn_rank_timeline_capture", &RuleOptions::brawn_rank_timeline_capture},
      {"timeline_double_step", &RuleOptions::timeline_double_step},
      {"double_step_over_void", &RuleOptions::double_step_over_void},
      {"branch_copies_keep_unmoved", &RuleOptions::branch_copies_keep_unmoved},
      {"jumps_keep_unmoved", &RuleOptions::jumps_keep_unmoved},
      {"en_passant_brawns", &RuleOptions::en_passant_brawns},
      {"brawns_promote", &RuleOptions::brawns_promote},
      {"brawn_cross_board_promotion", &RuleOptions::brawn_cross_board_promotion},
      {"castling_empty_between", &RuleOptions::castling_empty_between},
      {"castling_destination_test", &RuleOptions::castling_destination_test},
      {"castling_rook_path_test", &RuleOptions::castling_rook_path_test},
      {"castling_any_rank", &RuleOptions::castling_any_rank},
      {"castling_rook_two_away", &RuleOptions::castling_rook_two_away},
      {"castling_on_optional_boards", &RuleOptions::castling_on_optional_boards},
  };
  RuleSets sets = {{"default", RuleOptions{}}};
  for (const auto& [name, member] : options) {
    RuleOptions r;
    r.*member = !(r.*member);
    sets.emplace_back(name, r);
  }
  return sets;
}

const ClaimResult& every_option_claim() {
  static const ClaimResult result = run_claim(every_boolean_option());
  return result;
}

// ---- the royal flags against in_check ---------------------------------------------------------

struct RoyalTally {
  std::size_t positions = 0;
  std::size_t in_check = 0;
  std::size_t in_check_without_flag = 0;
  std::size_t flag_without_check = 0;
  std::size_t other_flag = 0;  // the other colour's flag set
};

// Over the random games' turn starts: default rules [0], the alternatives [1].
const std::array<RoyalTally, 2>& royal_tally() {
  static const std::array<RoyalTally, 2> result = [] {
    std::array<RoyalTally, 2> r{};
    for (const Played& game : games()) {
      for (const GameState& s : game.turn_starts) {
        RoyalTally& t = r[s.rules() == RuleOptions{} ? 0 : 1];
        const std::array<bool, 2> flags = fractal::royals_attacked(facts_of(s));
        const auto mover = static_cast<std::size_t>(index_of(s.to_move()));
        const bool check = in_check(s);
        ++t.positions;
        t.in_check += one(check);
        t.in_check_without_flag += one(check && !flags[mover]);
        t.flag_without_check += one(!check && flags[mover]);
        t.other_flag += one(flags[1 - mover]);
      }
    }
    return r;
  }();
  return result;
}

std::uint64_t hash_one_set(const Board& b) { return b.content_hash() << 20; }
std::uint64_t hash_constant(const Board&) { return 7; }

}  // namespace

// ==== 1. NM2: equal to the reference at every node =============================================

TEST(evaluator_equals_the_reference_at_every_node) {
  // One evaluator per net, with a large cache, kept across: every turn start of the random
  // games in order; a depth-2 tree below every 18th (four successors, two of each) in
  // the order a search visits it; the hand-built positions, twice (the second time every
  // record and relation part is reused). Every field equal to the reference's. The long
  // case below does the same with a tree below every third turn start.
  const std::vector<Node>& all = nodes();
  std::size_t turn_starts = 0;
  std::size_t tree = 0;
  for (const Node& n : all) {
    turn_starts += one(n.kind == Node::Kind::TurnStart);
    tree += one(n.kind == Node::Kind::Tree);
  }
  CHECK_EQ(turn_starts, std::size_t{812});
  CHECK(tree > 400);
  for (std::size_t k = 0; k < 3; ++k) {
    Evaluator ev(*nets()[k], kLarge, counting());
    std::size_t compared = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
      if (all[i].kind == Node::Kind::HandBuilt) continue;
      compare(ev, k, i, "in order");
      ++compared;
    }
    const EvaluatorStats games_only = ev.stats();
    for (int pass = 0; pass < 2; ++pass) {
      for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i].kind != Node::Kind::HandBuilt) continue;
        compare(ev, k, i, pass == 0 ? "hand-built, cold" : "hand-built, warm");
        ++compared;
      }
    }
    CHECK_EQ(compared, all.size() + 11);
    const EvaluatorStats& st = ev.stats();
    CHECK_EQ(st.evaluations, compared);
    CHECK(st.evictions * 100 < st.misses);  // sets of four at a fifth full: a few
    CHECK_EQ(st.lookups, st.hits + st.misses);
    CHECK_EQ(st.misses, st.built_from_parent + st.built_from_scratch);
    CHECK_EQ(st.built_from_scratch, st.scratch_no_parent + st.scratch_parent_not_cached);
    CHECK(st.hits > 5 * st.misses);
    CHECK(games_only.built_from_parent > 100 * games_only.built_from_scratch);
    CHECK(st.relations_reused * 2 > st.relations_computed);
    // A played board differs from its parent on at most four squares (castling); in the
    // random games every parent build is one.
    std::uint64_t parent_builds = 0;
    for (std::size_t n = 0; n < games_only.squares_changed.size(); ++n) {
      parent_builds += games_only.squares_changed[n];
      if (n > 4) CHECK_EQ(std::to_string(n) + " squares: " + std::to_string(games_only.squares_changed[n]), std::to_string(n) + " squares: 0");
    }
    CHECK_EQ(parent_builds, games_only.built_from_parent);
    CHECK(games_only.squares_changed[1] > 0);
    CHECK(games_only.squares_changed[2] > 0);
  }
}

TEST(evaluator_on_board_parts_hold_the_references_rows) {
  // The cached relation part of every head of every turn start, after its evaluation: the
  // relation bias plus its sum is the reference's accumulator of its on-board rows alone;
  // it holds as many rows, and cut none (no turn start passes 250).
  Evaluator ev(net1(), kLarge);
  fractal::InputScratch scratch;
  fractal::EvalInputs in;
  std::size_t heads = 0;
  for (const Node& n : nodes()) {
    if (n.kind != Node::Kind::TurnStart) continue;
    ev.evaluate(n.state);
    fractal::eval_inputs(n.state, in, scratch);
    for (const fractal::HeadBoard& h : in.heads) {
      const PerBoardRecord* r = ev.find(*h.board);
      REQUIRE(r != nullptr);
      REQUIRE(r->has_relations);
      for (std::size_t v = 0; v < 2; ++v) {
        const std::array<std::int16_t, fractal::kRelationWidth> want =
            fractal::relation_accumulator(net1(), h.views[v].on_board, std::vector<std::int32_t>{});
        bool same = r->on_board[v].rows == static_cast<std::int32_t>(h.views[v].on_board.size()) && r->on_board[v].overflow == 0;
        for (std::size_t c = 0; c < want.size(); ++c) {
          // The bias and the sum, wrapped to 16 bits (C++20 defines the narrowing as modular).
          const auto sum = static_cast<std::int16_t>(int{net1().params().relation_bias[c]} + int{r->on_board[v].sum[c]});
          same = same && sum == want[c];
        }
        if (!same) t5d_test::record_failure(__FILE__, __LINE__, n.name + ": the on-board part of timeline " + std::to_string(h.timeline));
      }
      ++heads;
    }
  }
  CHECK(heads > 2000);
}

// ==== 2. tiny caches and forced collisions =======================================================

TEST(evaluator_equals_the_reference_through_tiny_caches_and_collisions) {
  // Test net 1 over every third node (turn starts, tree, hand-built), through caches of
  // 1, 4 and 16 entries, so that records are evicted and built again constantly; through
  // a cache whose hash puts every board in one set of four; and through caches where every
  // board has the same hash, so that confirmation alone tells boards apart.
  struct Config {
    const char* name;
    std::size_t capacity;
    Evaluator::BoardHash hash;
  };
  const Config configs[] = {
      {"1 entry", 1, &Evaluator::content_hash_of},
      {"4 entries", 4, &Evaluator::content_hash_of},
      {"16 entries", 16, &Evaluator::content_hash_of},
      {"one set of 64 sets", 256, &hash_one_set},
      {"one hash, 16 entries", 16, &hash_constant},
      {"one hash, 4,096 entries", 4096, &hash_constant},
  };
  for (const Config& c : configs) {
    Evaluator ev(net1(), c.capacity, c.hash, counting());
    for (std::size_t i = 0; i < nodes().size(); i += 3) compare(ev, 1, i, c.name);
    const EvaluatorStats& st = ev.stats();
    CHECK_EQ(std::string(c.name) + (st.evictions > 0 ? " evicts" : " never evicts"), std::string(c.name) + " evicts");
    CHECK(st.built_from_parent > 0);
    if (c.hash == &hash_constant) {
      CHECK_EQ(std::string(c.name) + (st.failed_confirmations > 0 ? " fails confirmations" : " never fails one"),
               std::string(c.name) + " fails confirmations");
    }
    if (c.hash != &hash_constant) CHECK(st.hits > 0);
  }
  // The capacities as built.
  CHECK_EQ(Evaluator(net1(), 1).capacity(), std::size_t{1});
  CHECK_EQ(Evaluator(net1(), 3).ways(), std::size_t{3});
  CHECK_EQ(Evaluator(net1(), 6).capacity(), std::size_t{4});
  CHECK_EQ(Evaluator(net1(), 16).sets(), std::size_t{4});
  CHECK_EQ(Evaluator(net1(), 256, &hash_one_set).sets(), std::size_t{64});
}

TEST(evaluator_replaces_the_least_recently_used_of_a_set) {
  // One set of four (capacity 4). Boards A..E, each a king pair and one queen on its own
  // square: A B C D A E B D C. A hits (and becomes the most recent); E evicts B, the least
  // recent; B evicts C; D hits; C evicts A. Two hits, seven misses, three evictions; A is
  // gone, B to E remain.
  std::vector<BoardRef> boards;
  for (const char* s : {"a4", "b4", "c4", "d4", "e4"}) {
    boards.push_back(board_of({{"e1", Piece(PieceKind::King, Colour::White)}, {"e8", Piece(PieceKind::King, Colour::Black)},
                               {s, Piece(PieceKind::Queen, Colour::White)}}));
  }
  Evaluator ev(net1(), 4, &hash_one_set);
  REQUIRE_EQ(ev.sets(), std::size_t{1});
  const std::size_t sequence[] = {0, 1, 2, 3, 0, 4, 1, 3, 2};
  for (const std::size_t b : sequence) ev.record(*boards[b]);
  CHECK_EQ(ev.stats().hits, std::uint64_t{2});
  CHECK_EQ(ev.stats().misses, std::uint64_t{7});
  CHECK_EQ(ev.stats().evictions, std::uint64_t{3});
  CHECK(ev.find(*boards[0]) == nullptr);
  for (std::size_t b = 1; b < 5; ++b) CHECK(ev.find(*boards[b]) != nullptr);
  // A cleared cache holds nothing; find() changes nothing.
  const EvaluatorStats before = ev.stats();
  ev.clear();
  CHECK_EQ(ev.occupied(), std::size_t{0});
  CHECK(ev.find(*boards[1]) == nullptr);
  CHECK_EQ(ev.stats().lookups, before.lookups);
}

// ==== 3. order does not matter ==================================================================

TEST(evaluator_order_does_not_matter) {
  // Every node, reversed, and shuffled (seeded), each through one evaluator with test net
  // 1: the reference's results. Reversed, the later positions come first, so boards are
  // first read as past boards and only later as heads.
  std::vector<std::size_t> order(nodes().size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = order.size() - 1 - i;
  {
    Evaluator ev(net1(), kLarge, counting());
    for (const std::size_t i : order) compare(ev, 1, i, "reversed");
    CHECK(ev.stats().relations_on_a_hit > 0);
  }
  t5d_test::Rng rng(2026);
  for (std::size_t i = order.size() - 1; i > 0; --i) std::swap(order[i], order[static_cast<std::size_t>(rng.below(static_cast<int>(i) + 1))]);
  {
    Evaluator ev(net1(), kLarge, counting());
    for (const std::size_t i : order) compare(ev, 1, i, "shuffled");
    CHECK(ev.stats().relations_on_a_hit > 0);
  }
}

// ==== 4. a record from a parent equals the record from scratch ===================================

TEST(evaluator_a_record_from_its_parent_equals_one_from_scratch_on_the_games) {
  // Every board of the random games that has a lineage parent (each game's last turn start
  // holds them all), with both test nets: the parent's record from scratch, made the
  // board's, equals the board's from scratch; at most four squares differ.
  std::size_t boards = 0;
  std::array<std::size_t, 65> changed{};
  for (const Played& game : games()) {
    const Multiverse& mv = game.turn_starts.back().multiverse();
    for (const TimelineRef& t : mv.timelines()) {
      for (int h = t->first_half_turn(); h <= t->last_half_turn(); ++h) {
        const Board* parent = fractal::lineage_parent(mv, t->position(), h);
        if (parent == nullptr) continue;
        const Board& board = *t->board_at(h);
        for (const Net* n : {&net1(), &net2()}) {
          PerBoardRecord r = scratch(*n, *parent);
          const int squares = fractal::record_from_parent(*n, *parent, board, r);
          const std::string what = record_difference(r, scratch(*n, board));
          if (!what.empty()) t5d_test::record_failure(__FILE__, __LINE__, game.name + ": " + what);
          if (n == &net1()) ++changed[static_cast<std::size_t>(squares)];
        }
        ++boards;
      }
    }
  }
  CHECK(boards > 1500);
  for (std::size_t n = 5; n < changed.size(); ++n) CHECK_EQ(changed[n], std::size_t{0});
  CHECK(changed[1] > 0);
  CHECK(changed[2] > 0);
}

TEST(evaluator_a_record_from_its_parent_equals_one_from_scratch_by_hand) {
  // Pairs built by hand, with both test nets: one square (a piece taken off), two (a
  // move), three (en passant), four (castling), many (two random boards), an unmoved flag
  // alone, an en-passant square alone, and the same board; each way round.
  const Piece wk(PieceKind::King, Colour::White, true);
  const Piece bk(PieceKind::King, Colour::Black, true);
  const Piece wr(PieceKind::Rook, Colour::White, true);
  const Piece wp(PieceKind::Pawn, Colour::White);
  const Piece bp(PieceKind::Pawn, Colour::Black);
  const BoardRef castle_before = board_of({{"e1", wk}, {"h1", wr}, {"a1", wr}, {"e8", bk}});
  const BoardRef castle_after = board_of({{"g1", Piece(PieceKind::King, Colour::White)}, {"f1", Piece(PieceKind::Rook, Colour::White)},
                                          {"a1", wr}, {"e8", bk}});
  const BoardRef flag_moved = board_of({{"e1", wk}, {"h1", Piece(PieceKind::Rook, Colour::White)}, {"a1", wr}, {"e8", bk}});
  const BoardRef one_off = board_of({{"e1", wk}, {"a1", wr}, {"e8", bk}});
  const BoardRef moved = board_of({{"e1", wk}, {"h5", Piece(PieceKind::Rook, Colour::White)}, {"a1", wr}, {"e8", bk}});
  const BoardRef ep_before = board_of({{"e5", wp}, {"d5", bp}, {"e1", wk}, {"e8", bk}}, "d6");
  const BoardRef ep_after = board_of({{"d6", wp}, {"e1", wk}, {"e8", bk}});
  const BoardRef ep_none = board_of({{"e5", wp}, {"d5", bp}, {"e1", wk}, {"e8", bk}});
  t5d_test::Rng rng(77);
  const BoardRef random_a = fractal_test::clean_board(rng, 40);
  const BoardRef random_b = fractal_test::clean_board(rng, 40);
  struct Pair {
    const char* name;
    BoardRef a;
    BoardRef b;
    int squares;
  };
  int random_squares = 0;
  for (std::size_t i = 0; i < 64; ++i) {
    if (random_a->codes()[i] != random_b->codes()[i]) ++random_squares;
  }
  REQUIRE(random_squares > 20);
  const Pair pairs[] = {
      {"one square", castle_before, one_off, 1},      {"two squares", castle_before, moved, 2},
      {"en passant, three", ep_before, ep_after, 3},  {"castling, four", castle_before, castle_after, 4},
      {"two random boards", random_a, random_b, random_squares},
      {"an unmoved flag alone", castle_before, flag_moved, 1},
      {"an en-passant square alone", ep_before, ep_none, 0}, {"the same board", random_a, random_a, 0},
  };
  // Through every supported path's kernels.
  for (const fractal::Path path : supported_paths()) {
    for (const Pair& x : pairs) {
      for (const Net* n : {&net1(), &net2()}) {
        for (int way = 0; way < 2; ++way) {
          const Board& from = way == 0 ? *x.a : *x.b;
          const Board& to = way == 0 ? *x.b : *x.a;
          PerBoardRecord r = scratch(*n, from);
          r.has_relations = true;  // a parent's relation part is never carried over
          const int squares = fractal::record_from_parent(*n, from, to, r, path);
          CHECK_EQ(std::string(x.name) + " " + std::to_string(squares), std::string(x.name) + " " + std::to_string(x.squares));
          const std::string what = record_difference(r, scratch(*n, to));
          if (!what.empty()) {
            t5d_test::record_failure(__FILE__, __LINE__, std::string(x.name) + ", " + fractal::path_name(path) + " path: " + what);
          }
        }
      }
    }
  }
  // The flag alone changes the record: the unmoved rook row is in it.
  CHECK(record_difference(scratch(net1(), *castle_before), scratch(net1(), *flag_moved)) != "");
  // Boards of two sizes are refused.
  BoardBuilder small(BoardSize{5, 5});
  small.put(0, Piece(PieceKind::King, Colour::White));
  PerBoardRecord r = scratch(net1(), *castle_before);
  CHECK_THROWS_AS(fractal::record_from_parent(net1(), *castle_before, *small.publish(), r), std::invalid_argument);
}

TEST(evaluator_a_record_from_its_parent_wraps) {
  // 8.4, "Accumulators wrap": a net built so that taking a piece's rows off, or putting
  // them on, passes 16 bits on the way in one column or another whichever row goes first,
  // while every board stays inside. White's view, own pawn on e2: column 0 bias 10,000,
  // kind row -30,000, unmoved row +30,000 (a board: -20,000..10,000; the unmoved row alone
  // over it: 40,000); column 1 the opposite signs and bias. Black's view, the same pawn as
  // an enemy pawn on view square 52: columns 2 and 3 likewise. The unmoved pawn on e2
  // moves to e3: a saturating update ends wrong in one of the columns.
  Net net;
  NetParams& p = net.edit();
  const auto set = [&](PieceKind k, fractal::Side side, int vsq, std::size_t column, std::int16_t kind, std::int16_t unmoved) {
    p.piece[static_cast<std::size_t>(fractal::piece_row(k, side, vsq)) * 256 + column] = kind;
    p.piece[static_cast<std::size_t>(fractal::unmoved_row(k, side, vsq)) * 256 + column] = unmoved;
  };
  p.piece_bias[0] = 10000;
  p.piece_bias[1] = -10000;
  p.piece_bias[2] = 10000;
  p.piece_bias[3] = -10000;
  set(PieceKind::Pawn, fractal::Side::Own, 12, 0, -30000, 30000);
  set(PieceKind::Pawn, fractal::Side::Own, 12, 1, 30000, -30000);
  set(PieceKind::Pawn, fractal::Side::Enemy, 52, 2, -30000, 30000);
  set(PieceKind::Pawn, fractal::Side::Enemy, 52, 3, 30000, -30000);
  REQUIRE(net.validate().empty());
  const BoardRef before = board_of({{"e2", Piece(PieceKind::Pawn, Colour::White, true)}});
  const BoardRef after = board_of({{"e3", Piece(PieceKind::Pawn, Colour::White)}});
  for (const fractal::Path path : supported_paths()) {
    for (int way = 0; way < 2; ++way) {
      const Board& from = way == 0 ? *before : *after;
      const Board& to = way == 0 ? *after : *before;
      PerBoardRecord r = scratch(net, from);
      CHECK_EQ(fractal::record_from_parent(net, from, to, r, path), 2);
      CHECK_EQ(std::string(fractal::path_name(path)) + ": " + record_difference(r, scratch(net, to)),
               std::string(fractal::path_name(path)) + ": ");
    }
  }
  CHECK_EQ(int{scratch(net, *before).views[0].accumulator[0]}, 10000);
  CHECK_EQ(int{scratch(net, *after).views[0].accumulator[0]}, 10000);
  CHECK_EQ(int{scratch(net, *before).views[1].accumulator[2]}, 10000);
}

// ==== 5. the lineage parent ====================================================================

TEST(evaluator_a_branchs_first_board_is_built_from_the_board_it_branched_from) {
  // Every timeline of the random games that has an origin: its first board's lineage
  // parent is the origin board; with the origin's record cached, the first board's record
  // is built from it, one square differing (the arrival), and equals the record from
  // scratch.
  std::size_t branches = 0;
  for (const Played& game : games()) {
    const Multiverse& mv = game.turn_starts.back().multiverse();
    for (const TimelineRef& t : mv.timelines()) {
      if (!t->origin()) continue;
      const Board* origin = mv.board_at(*t->origin());
      REQUIRE(origin != nullptr);
      const Board& first = *t->board_at(t->first_half_turn());
      CHECK(fractal::lineage_parent(mv, t->position(), t->first_half_turn()) == origin);
      Evaluator ev(net1(), 64, counting());
      ev.record(*origin);
      const PerBoardRecord& r = ev.record(first, fractal::lineage_parent(mv, t->position(), t->first_half_turn()));
      CHECK_EQ(record_difference(r, scratch(net1(), first)), std::string());
      CHECK_EQ(ev.stats().built_from_parent, std::uint64_t{1});
      CHECK_EQ(ev.stats().squares_changed[1], std::uint64_t{1});
      ++branches;
    }
  }
  CHECK(branches > 20);
  // Through evaluate(): after a game's first turn start, every board new at a turn start
  // has its parent cached (it was read before), so none is built from scratch.
  for (const Played& game : games()) {
    Evaluator ev(net1(), kLarge);
    ev.evaluate(game.turn_starts.front());
    const std::uint64_t first = ev.stats().built_from_scratch;
    CHECK_EQ(first, ev.stats().scratch_no_parent);
    for (std::size_t t = 1; t < game.turn_starts.size(); ++t) ev.evaluate(game.turn_starts[t]);
    CHECK_EQ(game.name + ": " + std::to_string(ev.stats().built_from_scratch - first), game.name + ": 0");
  }
}

TEST(evaluator_builds_from_scratch_without_a_cached_parent) {
  // A board whose parent has no record is built from scratch, and so is a board with no
  // parent: a first board of an initial timeline.
  const GameState& s = games().front().turn_starts.back();
  const Multiverse& mv = s.multiverse();
  const Timeline& t0 = *mv.timeline(0);
  REQUIRE(t0.length() > 2);
  CHECK(fractal::lineage_parent(mv, 0, t0.first_half_turn()) == nullptr);
  CHECK(fractal::lineage_parent(mv, 0, t0.last_half_turn()) == t0.board_at(t0.last_half_turn() - 1));
  CHECK_THROWS_AS(fractal::lineage_parent(mv, 0, t0.last_half_turn() + 1), std::invalid_argument);
  Evaluator ev(net1(), 64, counting());
  ev.record(*t0.head(), fractal::lineage_parent(mv, 0, t0.last_half_turn()));
  CHECK_EQ(ev.stats().built_from_scratch, std::uint64_t{1});
  CHECK_EQ(ev.stats().scratch_parent_not_cached, std::uint64_t{1});
  ev.record(*t0.board_at(t0.first_half_turn()), nullptr);
  CHECK_EQ(ev.stats().scratch_no_parent, std::uint64_t{1});
  CHECK_EQ(record_difference(ev.record(*t0.head()), scratch(net1(), *t0.head())), std::string());
  CHECK_EQ(ev.stats().hits, std::uint64_t{1});
}

// ==== 6. the en-passant care and the rules ======================================================

TEST(evaluator_the_en_passant_care) {
  // The relation tests' board: a white pawn on d5, a black pawn on e5, the en-passant
  // square e6. With White to move the d5 pawn takes e5 en passant; with Black to move White
  // reads a passed copy without the square, and nothing is taken. One evaluator reads it
  // both ways, and again: the reference's results each time, the relation part computed
  // again when the colour changes. With every board under one hash, the same board without
  // the square (White to move) must not be served the other's record.
  const BoardRef ep = board_of({{"d5", Piece(PieceKind::Pawn, Colour::White)}, {"e5", Piece(PieceKind::Pawn, Colour::Black)}}, "e6");
  const BoardRef no_ep = board_of({{"d5", Piece(PieceKind::Pawn, Colour::White)}, {"e5", Piece(PieceKind::Pawn, Colour::Black)}});
  const GameState white = one_timeline(ep, Colour::White);
  const GameState black = one_timeline(ep, Colour::Black);
  const GameState plain = one_timeline(no_ep, Colour::White);
  REQUIRE(digest(fractal::evaluate(net1(), white)) != digest(fractal::evaluate(net1(), plain)));
  {
    Evaluator ev(net1(), kLarge, counting());
    int k = 0;
    for (const GameState* s : {&white, &black, &white, &black, &plain, &white, &plain}) {
      expect_reference(ev, *s, "the en-passant board, reading " + std::to_string(k++));
    }
    CHECK(ev.stats().relations_not_serving >= 3);
    CHECK(ev.stats().relations_reused >= 1);
  }
  {
    Evaluator ev(net1(), 16, &hash_constant, counting());
    int k = 0;
    for (const GameState* s : {&white, &plain, &white, &black, &plain, &white}) {
      expect_reference(ev, *s, "one hash, reading " + std::to_string(k++));
    }
    CHECK(ev.stats().failed_confirmations > 0);
  }
}

TEST(evaluator_the_relation_part_is_keyed_on_the_rules) {
  // A white brawn on f5, a black pawn on e5, the en-passant square e6, White to move:
  // under the default rules the brawn takes en passant (S7, Q16); with en_passant_brawns
  // off it does not. The same content's on-board facts differ between rule sets, so one
  // evaluator read under both must compute the part again.
  const BoardRef board = board_of({{"f5", Piece(PieceKind::Brawn, Colour::White)}, {"e5", Piece(PieceKind::Pawn, Colour::Black)}}, "e6");
  const GameState on = one_timeline(board, Colour::White);
  RuleOptions without;
  without.en_passant_brawns = false;
  const GameState off(on.multiverse(), without);
  REQUIRE(on_board_facts(facts_of(on), 0) != on_board_facts(facts_of(off), 0));
  Evaluator ev(net1(), kLarge, counting());
  int k = 0;
  for (const GameState* s : {&on, &off, &on, &off}) expect_reference(ev, *s, "brawn en passant, reading " + std::to_string(k++));
  CHECK_EQ(ev.stats().relations_not_serving, std::uint64_t{3});
}

// ==== 7. on-board facts depend on the board alone ================================================

TEST(evaluator_on_board_facts_depend_on_the_content_alone) {
  // Every head of every turn start of the random games, read under each of the five rule
  // sets the games use: the facts on the board itself (attacker and victim, squares, en
  // passant) are the same wherever a content stands, given the colour to move on it when
  // it has an en-passant square; and the same again with the board alone on a timeline of
  // its own, either colour to move (the colour to move only, for an en-passant board).
  const ClaimResult& r = claim();
  REQUIRE_EQ(r.by_rules.size(), std::size_t{5});
  for (const ClaimTally& t : r.by_rules) {
    const std::string& rules = t.rules;
    CHECK(t.heads > 2000);
    CHECK(t.contents > 1500);
    CHECK_EQ(rules + " mismatched " + std::to_string(t.mismatches) + " " + t.example, rules + " mismatched 0 ");
    CHECK_EQ(rules + " alone mismatched " + std::to_string(t.alone_mismatches) + " " + t.example, rules + " alone mismatched 0 ");
    CHECK(t.alone >= 2 * (t.contents - t.en_passant_boards));
  }
  // En-passant squares are met, and do matter to the other colour on some of them.
  CHECK(r.by_rules[0].en_passant_boards > 0);
  CHECK(r.by_rules[0].en_passant_other_colour_differs > 0);
  // Across the five rule sets the same content gives the same facts here (the rules
  // still key the part: evaluator_the_relation_part_is_keyed_on_the_rules).
  CHECK(r.across_contents > 1500);
  CHECK_EQ(r.across_differ, std::size_t{0});
}

// ==== 8. the royal flags =======================================================================

TEST(evaluator_royal_flags_by_hand) {
  // Kings on e1 and e8 unless said. A royal attacked on its board by the side to move
  // there (read on the real board); by the other side (read on its passed copy); across
  // timelines; a royal queen; nothing attacked; royals defended and not attacked; a common
  // king attacked (not royal). Each from the reference, the evaluator and the engine's
  // in_check for the mover.
  using fractal_test::Line;
  const Piece wk(PieceKind::King, Colour::White);
  const Piece bk(PieceKind::King, Colour::Black);
  struct Case {
    const char* name;
    GameState s;
    std::array<bool, 2> flags;
    bool check;
  };
  const RuleOptions rules{};
  const GameState across = fractal_test::build(false, Colour::White, {{0, std::nullopt, 0, 2, 2}, {1, Colour::White, 1, 2, 2}},
                                               [&](int p, int) {
                                                 return p == 0 ? board_of({{"e1", wk}, {"h8", bk}})
                                                               : board_of({{"e1", Piece(PieceKind::Rook, Colour::Black)}});
                                               });
  std::vector<Case> cases;
  cases.push_back({"White's rook on e4 attacks Black's king, White to move",
                   one_timeline(board_of({{"e1", wk}, {"e8", bk}, {"e4", Piece(PieceKind::Rook, Colour::White)}}), Colour::White),
                   {false, true}, false});
  cases.push_back({"Black's rook on e4 attacks White's king, White to move (a passed copy)",
                   one_timeline(board_of({{"e1", wk}, {"e8", bk}, {"e4", Piece(PieceKind::Rook, Colour::Black)}}), Colour::White),
                   {true, false}, true});
  cases.push_back({"Black's rook on +1 attacks White's king on 0 along the timelines", across, {true, false}, true});
  cases.push_back({"Black's rook on d8 attacks White's royal queen on d1",
                   one_timeline(board_of({{"d1", Piece(PieceKind::RoyalQueen, Colour::White)}, {"h8", bk},
                                          {"d8", Piece(PieceKind::Rook, Colour::Black)}}),
                                Colour::White),
                   {true, false}, true});
  cases.push_back({"kings alone", one_timeline(board_of({{"e1", wk}, {"e8", bk}}), Colour::White), {false, false}, false});
  cases.push_back({"each king defended, none attacked",
                   one_timeline(board_of({{"e1", wk}, {"d1", Piece(PieceKind::Queen, Colour::White)}, {"a8", bk},
                                          {"h8", Piece(PieceKind::Rook, Colour::Black)}}),
                                Colour::White),
                   {false, false}, false});
  cases.push_back({"a common king attacked",
                   one_timeline(board_of({{"e1", Piece(PieceKind::CommonKing, Colour::White)}, {"h8", bk},
                                          {"e8", Piece(PieceKind::Rook, Colour::Black)}}),
                                Colour::White),
                   {false, false}, false});
  for (const Case& c : cases) {
    REQUIRE(c.s.rules() == rules);
    const Evaluation e = fractal::evaluate(net1(), c.s);
    Evaluator ev(net1(), 64);
    const Evaluation f = ev.evaluate(c.s);
    const auto show = [](const std::array<bool, 2>& x) { return std::string(x[0] ? "W" : "-") + (x[1] ? "B" : "-"); };
    CHECK_EQ(std::string(c.name) + " " + show(e.royal_attacked), std::string(c.name) + " " + show(c.flags));
    CHECK_EQ(std::string(c.name) + " " + show(f.royal_attacked), std::string(c.name) + " " + show(c.flags));
    CHECK_EQ(std::string(c.name) + (in_check(c.s) ? " in check" : " not in check"),
             std::string(c.name) + (c.check ? " in check" : " not in check"));
  }
  // The defended royals are relations: defence facts onto them are read.
  const std::vector<RelationFact> defended = facts_of(cases[5].s);
  std::size_t onto_royals = 0;
  for (const RelationFact& f : defended) onto_royals += one(f.defence() && f.victim.royal());
  CHECK_EQ(onto_royals, std::size_t{2});
}

TEST(evaluator_royal_flags_cover_every_check_under_the_default_rules) {
  // Spec 6.1 step 3 and 7.3: under the default rules the scan covers every R1 check. Every
  // turn start of the random games under the default rules that is in check has the
  // mover's flag set; some have it set without check (royal captures R1 does not count).
  const std::array<RoyalTally, 2>& r = royal_tally();
  CHECK(r[0].positions > 200);
  CHECK(r[0].in_check > 10);
  CHECK_EQ(r[0].in_check_without_flag, std::size_t{0});
  CHECK(r[0].other_flag > 0);
}

// ==== 9. the pins =============================================================================

TEST(evaluator_reproduces_the_reference_pins) {
  // tests/test_eval.cpp's pins: FNV-1a over each position's score, output, material term
  // and stack, over every random turn start and then the hand-built positions, in order -
  // here through one evaluator per net.
  std::array<std::uint64_t, 3> pins{};
  std::size_t positions = 0;
  for (std::size_t k = 0; k < 3; ++k) {
    Evaluator ev(*nets()[k], kLarge);
    fractal_test::Fnv f;
    positions = 0;
    const auto feed = [&](const GameState& s) {
      const Evaluation e = ev.evaluate(s);
      f.feed(e.score);
      f.feed(e.output);
      f.feed(e.material);
      f.feed(e.stack);
      ++positions;
    };
    for (const Played& game : games()) {
      for (const GameState& s : game.turn_starts) feed(s);
    }
    for (const auto& [name, s] : fractal_test::hand_built()) feed(s);
    pins[k] = f.h;
  }
  CHECK_EQ(positions, std::size_t{823});
  CHECK_EQ(pins[0], std::uint64_t{8271279728929755492ull});  // the bootstrap net
  CHECK_EQ(pins[1], std::uint64_t{7171407181150327557ull});  // test net 1
  CHECK_EQ(pins[2], std::uint64_t{2767655654371349052ull});  // test net 2
}

// ==== 9b. every path of the kernels (spec 8.4; NM4) ==============================================

TEST(evaluator_every_path_equals_the_reference) {
  // Every supported path's kernels, counting off (the default): every node of the set -
  // turn starts, the tree below a sample, the hand-built positions - with each of the three
  // nets, through a large cache and through a cache of 4 entries (records evicted and built
  // again constantly, from parents and from scratch). Every field equal to the reference's
  // but the clip counters and pooled caps, which are zero.
  const NodeSet& set = node_set();
  for (const fractal::Path path : supported_paths()) {
    for (std::size_t k = 0; k < 3; ++k) {
      for (const std::size_t capacity : {kLarge, std::size_t{4}}) {
        Evaluator ev(*nets()[k], capacity, on(path, false));
        REQUIRE(!ev.counting());
        const std::string how = std::string(fractal::path_name(path)) + " path, " + std::to_string(capacity) + " entries";
        for (std::size_t i = 0; i < set.nodes.size(); ++i) compare_uncounted(ev, set, k, i, how);
        if (capacity == 4) CHECK(ev.stats().evictions > 0);
      }
    }
  }
}

TEST(evaluator_every_path_counts_as_the_reference) {
  // Every supported path's kernels, counting on: every node, each net, a large cache; every
  // field equal to the reference's, the counters included (a clip is counted from the value
  // the kernels are about to clip, so counting works on every path).
  const NodeSet& set = node_set();
  for (const fractal::Path path : supported_paths()) {
    for (std::size_t k = 0; k < 3; ++k) {
      Evaluator ev(*nets()[k], kLarge, on(path, true));
      REQUIRE(ev.counting());
      for (std::size_t i = 0; i < set.nodes.size(); ++i) {
        compare(ev, set, k, i, std::string(fractal::path_name(path)) + " path, counting");
      }
    }
  }
}

TEST(evaluator_nm4_one_checksum_per_net_on_every_path) {
  // NM4: one checksum per net over the position set (every random turn start, then the
  // hand-built positions: tests/test_eval.cpp's pins, FNV-1a over score, output, material
  // term and stack), through each supported path's evaluator, counting off: the same on
  // every path, and equal to the pins. And a position and its colour swap score the same on
  // every path: every position of the set where the swap is exact, which is all but those
  // under Q8's alternative (tests/test_eval.cpp's "swappable"), which reads absolute turns.
  // The paths run are printed, so that a CI log shows them.
  const std::array<std::uint64_t, 3> pins = {8271279728929755492ull, 7171407181150327557ull, 2767655654371349052ull};
  std::vector<GameState> positions;
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) positions.push_back(s);
  }
  for (const auto& [name, s] : fractal_test::hand_built()) positions.push_back(s);
  REQUIRE_EQ(positions.size(), std::size_t{823});
  std::vector<std::pair<std::size_t, GameState>> swaps;
  for (std::size_t i = 0; i < positions.size(); ++i) {
    if (positions[i].rules().turn_zero_reachable) swaps.emplace_back(i, fractal_test::colour_swapped(positions[i]));
  }
  REQUIRE(swaps.size() > 600);
  std::string line = "NM4: paths " + path_names() + "; checksums";
  for (const fractal::Path path : supported_paths()) {
    line += std::string(" | ") + fractal::path_name(path) + ":";
    for (std::size_t k = 0; k < 3; ++k) {
      Evaluator ev(*nets()[k], kLarge, on(path, false));
      fractal_test::Fnv f;
      for (const GameState& s : positions) {
        const Evaluation e = ev.evaluate(s);
        f.feed(e.score);
        f.feed(e.output);
        f.feed(e.material);
        f.feed(e.stack);
      }
      line += " " + std::to_string(f.h);
      CHECK_EQ(std::string(fractal::path_name(path)) + ", " + net_name(k) + ": " + std::to_string(f.h),
               std::string(fractal::path_name(path)) + ", " + net_name(k) + ": " + std::to_string(pins[k]));
      std::size_t swaps_differing = 0;
      for (const auto& [i, swapped] : swaps) {
        const Evaluation a = ev.evaluate(positions[i]);
        const Evaluation b = ev.evaluate(swapped);
        if (a.score != b.score || a.head_input != b.head_input) ++swaps_differing;
      }
      CHECK_EQ(std::string(fractal::path_name(path)) + ", " + net_name(k) + ": swaps differing " + std::to_string(swaps_differing),
               std::string(fractal::path_name(path)) + ", " + net_name(k) + ": swaps differing 0");
    }
  }
  std::printf("%s\n", line.c_str());
  CHECK(!supported_paths().empty());
}

TEST(evaluator_nm4_every_set_up_the_engine_has) {
  // NM4 asks for a position set "covering every variant". The pinned set of the case above
  // holds nine of the engine's set-ups. Here, every one the engine has (t5d::variants()):
  // the start and the turn starts of one short seeded game of each, under the default
  // rules. On each position every supported path's evaluator equals the evaluation from
  // scratch in every field, counters too, with the bootstrap net and both test nets; and the
  // position and its colour swap score the same. And one checksum a net over all of these
  // positions in order (FNV-1a over score, output, material term and stack, as the case
  // above), the same on every path and equal to the pins below, so that a build on another
  // target is held to the same numbers. The pins were recorded from this implementation on
  // 4 December 2026 (docs/gates/G1b.md, ruling 9); they stand apart from the pinned set's
  // three, which the net file's guard reads.
  const std::array<std::uint64_t, 3> every_set_up_pins = {14526129453069932623ull, 5813552660486135477ull,
                                                          1845451623571133724ull};
  std::array<std::array<fractal_test::Fnv, 3>, 4> sums{};  // by path, then net
  std::size_t set_ups = 0;
  std::size_t positions = 0;
  std::size_t evaluated = 0;
  std::string names;
  for (const Variant& v : t5d::variants()) {
    t5d::synthetic::Spec spec;
    spec.variant = std::string(v.name);
    spec.seed = 9700 + 41 * static_cast<std::uint64_t>(set_ups);
    spec.target_active = 1 + static_cast<int>(set_ups % 3);
    spec.branch_percent = 30;
    spec.active_branches_only = set_ups % 2 == 0;
    // Sixteen boards past the set-up's own: some set-ups start with more than twenty.
    spec.target_boards = static_cast<int>(t5d::variant_start(v).multiverse().board_count()) + 16;
    spec.max_actions = 200;
    const t5d::synthetic::Game game = t5d::synthetic::play_until_reached(spec, 4);
    std::vector<GameState> turn_starts;
    GameState s = game.start;
    turn_starts.push_back(s);
    for (const std::vector<Move>& action : game.actions) {
      for (const Move& m : action) s.apply(m);
      s.submit(CheckRuling::none());
      turn_starts.push_back(s);
    }
    // The copied random player gives up at the start of some set-ups (it cannot finish an
    // action on their two present boards). There, play on with the turn generator's own
    // first legal turn, so that no set-up is covered by its start alone.
    bool generated = false;
    while (turn_starts.size() < 7) {
      const OrderScorer scorer;
      TurnGenerator gen(turn_starts.back(), scorer, TurnUnit::Successors, SearchBudget::nodes(kGeneratorNodes));
      std::optional<GeneratedTurn> turn = gen.next();
      if (!turn) break;
      turn_starts.push_back(turn->result);
      generated = true;
    }
    CHECK_EQ(std::string(v.name) + (turn_starts.size() >= 7 ? ": played" : ": only " + std::to_string(turn_starts.size()) + " turn starts"),
             std::string(v.name) + ": played");
    std::vector<GameState> swapped;
    for (const GameState& t : turn_starts) swapped.push_back(fractal_test::colour_swapped(t));
    for (const fractal::Path path : supported_paths()) {
      for (std::size_t k = 0; k < 3; ++k) {
        Evaluator ev(*nets()[k], kLarge, on(path, true));
        fractal_test::Fnv& sum = sums[static_cast<std::size_t>(path)][k];
        for (std::size_t i = 0; i < turn_starts.size(); ++i) {
          const std::string where = std::string(v.name) + ", turn start " + std::to_string(i) + ", " +
                                    fractal::path_name(path) + ", " + net_name(k);
          expect_reference(ev, turn_starts[i], where);
          const Evaluation a = ev.evaluate(turn_starts[i]);
          sum.feed(a.score);
          sum.feed(a.output);
          sum.feed(a.material);
          sum.feed(a.stack);
          const Evaluation b = ev.evaluate(swapped[i]);
          if (a.score != b.score || a.head_input != b.head_input) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": its colour swap scores " + std::to_string(b.score) +
                                                             " against " + std::to_string(a.score));
          }
          ++evaluated;
        }
      }
    }
    positions += turn_starts.size();
    names += (set_ups == 0 ? "" : "; ") + std::string(v.name) + " " + std::to_string(turn_starts.size()) +
             (generated ? " (played on by the generator)" : "");
    ++set_ups;
  }
  CHECK_EQ(set_ups, std::size_t{16});
  std::string line = "NM4, every set-up: checksums";
  for (const fractal::Path path : supported_paths()) {
    line += std::string(" | ") + fractal::path_name(path) + ":";
    for (std::size_t k = 0; k < 3; ++k) {
      const std::uint64_t got = sums[static_cast<std::size_t>(path)][k].h;
      line += " " + std::to_string(got);
      CHECK_EQ(std::string(fractal::path_name(path)) + ", " + net_name(k) + ": " + std::to_string(got),
               std::string(fractal::path_name(path)) + ", " + net_name(k) + ": " + std::to_string(every_set_up_pins[k]));
    }
  }
  std::printf("NM4, every set-up the engine has: %zu set-ups, %zu turn starts, %zu evaluations held to the reference on paths %s\n  (%s)\n%s\n",
              set_ups, positions, evaluated, path_names().c_str(), names.c_str(), line.c_str());
}

// ==== 9c. the relation scopes (spec 8.5, NM6; arm NX4) =============================================
//
// The full reading is every case above. Here, each in a case of its own: an evaluator made
// for attacks alone or for no relations equals the reference under that scope on every
// path; evaluators of the three scopes run side by side mix nothing; and the movegen work
// each scope saves, read from the evaluator's own counts.

namespace {

using fractal::RelationScope;

constexpr std::array<RelationScope, 3> kScopes = {RelationScope::AttacksAndDefences, RelationScope::AttacksAlone,
                                                  RelationScope::None};

fractal::EvaluatorOptions scoped(fractal::Path path, RelationScope scope) {
  fractal::EvaluatorOptions o = on(path, true);
  o.scope = scope;
  return o;
}

// The reference's digest of every node of the default set under `scope`, net k: computed
// once (the full reading's are the node set's own).
const std::vector<std::uint64_t>& scoped_digests(std::size_t k, RelationScope scope) {
  if (scope == RelationScope::AttacksAndDefences) return node_set().digests[k];
  static std::map<std::pair<std::size_t, int>, std::vector<std::uint64_t>> cache;
  const auto [it, fresh] = cache.try_emplace({k, static_cast<int>(scope)});
  if (fresh) {
    fractal::InputScratch scratch;
    fractal::EvalInputs in;
    for (const Node& n : nodes()) {
      fractal::eval_inputs(n.state, in, scratch, scope);
      it->second.push_back(digest(fractal::evaluate(*nets()[k], in)));
    }
  }
  return it->second;
}

// The evaluator's evaluation of node i against the reference under the evaluator's scope.
void compare_scoped(Evaluator& ev, std::size_t k, std::size_t i, const std::string& how) {
  const Node& n = nodes()[i];
  const Evaluation e = ev.evaluate(n.state);
  if (digest(e) == scoped_digests(k, ev.scope())[i]) return;
  t5d_test::record_failure(__FILE__, __LINE__,
                           how + ", " + fractal::scope_name(ev.scope()) + ", " + net_name(k) + ", " + n.name + ": " +
                               difference(e, fractal::evaluate(*nets()[k], n.state, ev.scope())));
}

}  // namespace

TEST(evaluator_equals_the_reference_under_each_scope_on_every_path) {
  // Attacks alone and no relations: on every supported path, counting on, with the
  // bootstrap net and test net 1, an evaluator made for the scope and kept across every
  // node of the set (turn starts, the tree below a sample, the hand-built positions):
  // every field equal to fractal::evaluate(net, s, scope)'s, the counters and the royal
  // flags included.
  std::size_t compared = 0;
  for (const fractal::Path path : supported_paths()) {
    for (const std::size_t k : {std::size_t{0}, std::size_t{1}}) {
      for (const RelationScope scope : {RelationScope::AttacksAlone, RelationScope::None}) {
        Evaluator ev(*nets()[k], kLarge, scoped(path, scope));
        REQUIRE(ev.scope() == scope);
        const std::string how = std::string(fractal::path_name(path)) + " path";
        for (std::size_t i = 0; i < nodes().size(); ++i) compare_scoped(ev, k, i, how);
        compared += nodes().size();
      }
    }
  }
  CHECK_EQ(compared, supported_paths().size() * std::size_t{4} * nodes().size());  // two nets, two scopes
  // The scopes are not one another: test net 1's digests differ from the full reading's.
  std::size_t alone_differs = 0;
  std::size_t none_differs = 0;
  for (std::size_t i = 0; i < nodes().size(); ++i) {
    alone_differs += scoped_digests(1, RelationScope::AttacksAlone)[i] != node_set().digests[1][i] ? std::size_t{1} : std::size_t{0};
    none_differs += scoped_digests(1, RelationScope::None)[i] != scoped_digests(1, RelationScope::AttacksAlone)[i] ? std::size_t{1}
                                                                                                                  : std::size_t{0};
  }
  CHECK(alone_differs > nodes().size() / 2);
  CHECK(none_differs > nodes().size() / 2);
}

TEST(evaluator_scopes_side_by_side_mix_nothing) {
  // Three evaluators of test net 1 on the default path, one for each scope, made together
  // with the same capacity and run in turn on each node of the set - each node to all three
  // before the next: none refuses a node, and each equals the reference under its own
  // scope. So no record, relation part or working memory passes from one to another. Then
  // the same with a cache of 4 entries each, where records are evicted and built again
  // constantly.
  for (const std::size_t capacity : {kLarge, std::size_t{4}}) {
    std::vector<Evaluator> evs;
    evs.reserve(kScopes.size());
    for (const RelationScope scope : kScopes) {
      fractal::EvaluatorOptions o = counting();
      o.scope = scope;
      evs.emplace_back(net1(), capacity, o);
    }
    std::size_t refused = 0;
    for (std::size_t i = 0; i < nodes().size(); ++i) {
      for (Evaluator& ev : evs) {
        try {
          compare_scoped(ev, 1, i, std::to_string(capacity) + " entries, side by side");
        } catch (const std::exception& e) {
          ++refused;
          t5d_test::record_failure(__FILE__, __LINE__, nodes()[i].name + ": refused under " + fractal::scope_name(ev.scope()) + ": " + e.what());
        }
      }
    }
    CHECK_EQ(refused, std::size_t{0});
    for (std::size_t s = 0; s < kScopes.size(); ++s) {
      CHECK(evs[s].scope() == kScopes[s]);
      CHECK_EQ(evs[s].stats().evaluations, static_cast<std::uint64_t>(nodes().size()));
    }
  }
}

namespace {

// The same evaluator reading its relations through movegen, the reference, and not from the relation scan, which asks
// movegen for nothing: what these tests count is the reference's.
fractal::EvaluatorOptions through_movegen(fractal::EvaluatorOptions o) {
  o.scan = false;
  return o;
}

}  // namespace

TEST(evaluator_with_no_relations_never_calls_movegen) {
  // From the evaluator's own counts, over every turn start of the random games: an
  // evaluator with no relations makes one reading an evaluation and no call of movegen;
  // the full reading's evaluator does call it (so the count is live).
  Evaluator none(net1(), kLarge, scoped(fractal::default_path(), RelationScope::None));
  Evaluator full(net1(), kLarge, through_movegen(scoped(fractal::default_path(), RelationScope::AttacksAndDefences)));
  std::uint64_t turn_starts = 0;
  for (const Node& n : nodes()) {
    if (n.kind != Node::Kind::TurnStart) continue;
    none.evaluate(n.state);
    full.evaluate(n.state);
    ++turn_starts;
  }
  const fractal::MovegenCounts& c = none.stats().movegen;
  CHECK_EQ(c.readings, turn_starts);
  CHECK_EQ(c.calls, std::uint64_t{0});
  CHECK_EQ(c.passed_multiverses, std::uint64_t{0});
  CHECK_EQ(c.defence_requests, std::uint64_t{0});
  CHECK_EQ(c.defence_records, std::uint64_t{0});
  CHECK(full.stats().movegen.calls > 3000);  // as recorded, 4,125
}

TEST(evaluator_the_relation_scan_asks_movegen_for_nothing_and_leaves_it_the_rules_it_does_not_read_for) {
  Evaluator e(net1(), kLarge, scoped(fractal::default_path(), RelationScope::AttacksAndDefences));
  std::uint64_t left = 0;
  for (const Node& n : nodes()) {
    if (n.kind != Node::Kind::TurnStart) continue;
    const std::uint64_t before = e.stats().movegen.readings;
    e.evaluate(n.state);
    const bool covered = t5d::relation_scan_covers(n.state.rules());
    left += covered ? 0U : 1U;
    CHECK_EQ(e.stats().movegen.readings - before, std::uint64_t{covered ? 0U : 1U});
  }
  CHECK(left > 100);
  CHECK(e.stats().evaluations > left + 100);
}

TEST(evaluator_with_attacks_alone_asks_for_no_defence_record) {
  // From the evaluator's own counts, over every turn start of the random games: an
  // evaluator with attacks alone calls movegen as often as the full reading's, builds the
  // same passed multiverses, and asks for no defence record nor gets one; the full
  // reading's asks at every call and gets them.
  Evaluator alone(net1(), kLarge, through_movegen(scoped(fractal::default_path(), RelationScope::AttacksAlone)));
  Evaluator full(net1(), kLarge, through_movegen(scoped(fractal::default_path(), RelationScope::AttacksAndDefences)));
  for (const Node& n : nodes()) {
    if (n.kind != Node::Kind::TurnStart) continue;
    alone.evaluate(n.state);
    full.evaluate(n.state);
  }
  const fractal::MovegenCounts& a = alone.stats().movegen;
  const fractal::MovegenCounts& f = full.stats().movegen;
  CHECK_EQ(a.readings, f.readings);
  CHECK_EQ(a.calls, f.calls);
  CHECK_EQ(a.passed_multiverses, f.passed_multiverses);
  CHECK_EQ(a.defence_requests, std::uint64_t{0});
  CHECK_EQ(a.defence_records, std::uint64_t{0});
  CHECK_EQ(f.defence_requests, f.calls);
  CHECK_EQ(f.defence_records, std::uint64_t{247166});  // the defences tests/test_relations.cpp pins
}

TEST(evaluator_the_scope_defaults_to_the_full_reading_and_an_unknown_one_is_refused) {
  CHECK(Evaluator(net1(), 16).scope() == RelationScope::AttacksAndDefences);
  CHECK(fractal::EvaluatorOptions{}.scope == RelationScope::AttacksAndDefences);
  fractal::EvaluatorOptions o;
  o.scope = static_cast<RelationScope>(3);
  CHECK_THROWS_WITH(Evaluator(net1(), 16, o), std::invalid_argument, "none of the three");
}

// ==== 10. the evaluator's contract ===============================================================

TEST(evaluator_refuses_what_it_cannot_serve) {
  Net zero;
  CHECK_THROWS_AS(Evaluator(zero, 16), std::logic_error);
  CHECK_THROWS_AS(Evaluator(net1(), 0), std::invalid_argument);
  CHECK_THROWS_AS(Evaluator(net1(), 16, nullptr), std::invalid_argument);
  REQUIRE(zero.validate().empty());
  Evaluator ev(zero, 16);
  const GameState start = variant_start(fractal_test::variant_named("Standard"));
  CHECK_EQ(ev.evaluate(start).score, 0);
  zero.edit().shifts.output = 1;  // edited, not validated again
  CHECK_THROWS_WITH(ev.evaluate(start), std::logic_error, "has not passed validation");
  PerBoardRecord r;
  CHECK_THROWS_AS(fractal::record_from_scratch(zero, *start.multiverse().head(0), r), std::logic_error);
}

// ==== long: the numbers of the gate report ======================================================

namespace {

std::string squares_line(const EvaluatorStats& s) {
  std::string out = "  squares changed per parent build:";
  for (std::size_t n = 0; n < s.squares_changed.size(); ++n) {
    if (s.squares_changed[n] != 0) out += " " + std::to_string(n) + ":" + std::to_string(s.squares_changed[n]);
  }
  return out;
}

std::string stats_line(const EvaluatorStats& s) {
  return std::to_string(s.evaluations) + " evaluations, " + std::to_string(s.lookups) + " lookups, " + std::to_string(s.hits) +
         " hits (" + tenths(100 * s.hits, s.lookups) + "%), " + std::to_string(s.misses) + " misses: " +
         std::to_string(s.built_from_parent) + " from a parent, " + std::to_string(s.built_from_scratch) + " from scratch (" +
         std::to_string(s.scratch_no_parent) + " no parent, " + std::to_string(s.scratch_parent_not_cached) +
         " parent not cached); relation parts " + std::to_string(s.relations_computed) + " computed (" +
         std::to_string(s.relations_not_serving) + " not serving, " + std::to_string(s.relations_on_a_hit) + " on a hit), " +
         std::to_string(s.relations_reused) + " reused; failed confirmations " + std::to_string(s.failed_confirmations) +
         "; evictions " + std::to_string(s.evictions);
}

}  // namespace

TEST(long_evaluator_equals_the_reference_on_a_wide_tree) {
  // NM2 as in the first case, with the tree below every third turn start: every net
  // through a large cache, and test net 1 through caches of 1 and 16 entries and through
  // one where every board has one hash.
  const NodeSet& set = wide_node_set();
  for (std::size_t k = 0; k < 3; ++k) {
    Evaluator ev(*nets()[k], kLarge, counting());
    for (std::size_t i = 0; i < set.nodes.size(); ++i) compare(ev, set, k, i, "wide tree");
  }
  for (const std::size_t capacity : {std::size_t{1}, std::size_t{16}}) {
    Evaluator ev(net1(), capacity, counting());
    for (std::size_t i = 0; i < set.nodes.size(); ++i) compare(ev, set, 1, i, "wide tree, small cache");
  }
  Evaluator ev(net1(), 16, &hash_constant, counting());
  for (std::size_t i = 0; i < set.nodes.size(); ++i) compare(ev, set, 1, i, "wide tree, one hash");
}

TEST(long_evaluator_on_board_facts_under_every_boolean_rule_option) {
  // The claim of the seventh case under the default rules and each boolean rule option
  // turned alone: within each, a content's on-board facts are the same wherever it stands.
  const ClaimResult& r = every_option_claim();
  for (const ClaimTally& t : r.by_rules) {
    CHECK_EQ(t.rules + " mismatched " + std::to_string(t.mismatches) + " " + t.example, t.rules + " mismatched 0 ");
    CHECK_EQ(t.rules + " alone mismatched " + std::to_string(t.alone_mismatches) + " " + t.example,
             t.rules + " alone mismatched 0 ");
  }
}

TEST(long_evaluator_report) {
  // Prints NM2's counts, the evaluator's stats and squares-changed distribution, the claim
  // and royal-flag tallies, and rough timings: one run, test net 1, the random games' turn
  // starts in order.
  for (const NodeSet* set : {&node_set(), &wide_node_set()}) {
    const std::vector<Node>& all = set->nodes;
    std::array<std::size_t, 3> kinds{};
    for (const Node& n : all) ++kinds[static_cast<std::size_t>(n.kind)];
    std::printf("%s node set: %zu turn starts, %zu tree nodes, %zu hand-built (evaluated twice in the first case)\n",
                set == &node_set() ? "the default" : "the wide", kinds[0], kinds[1], kinds[2]);
    for (std::size_t k = 0; k < 3; ++k) {
      Evaluator ev(*nets()[k], kLarge, counting());
      for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i].kind != Node::Kind::HandBuilt) compare(ev, *set, k, i, "report");
      }
      std::printf("%s, turn starts then tree: %s; occupied %zu\n%s\n", net_name(k), stats_line(ev.stats()).c_str(), ev.occupied(),
                  squares_line(ev.stats()).c_str());
    }
  }
  const std::vector<Node>& all = nodes();
  for (const std::size_t capacity : {std::size_t{1}, std::size_t{16}, std::size_t{256}}) {
    Evaluator ev(net1(), capacity, counting());
    for (std::size_t i = 0; i < all.size(); ++i) {
      if (all[i].kind != Node::Kind::HandBuilt) compare(ev, 1, i, "report, small cache");
    }
    std::printf("test net 1, %zu entries, turn starts then tree: %s\n", capacity, stats_line(ev.stats()).c_str());
  }
  {
    Evaluator ev(net1(), kLarge);
    for (const Node& n : all) {
      if (n.kind == Node::Kind::TurnStart) ev.evaluate(n.state);
    }
    std::printf("test net 1, turn starts alone in order: %s\n%s\n", stats_line(ev.stats()).c_str(), squares_line(ev.stats()).c_str());
  }
  for (const ClaimResult* c : {&claim(), &every_option_claim()}) {
    for (const ClaimTally& t : c->by_rules) {
      std::printf("claim, %s: %zu head readings, %zu contents, %zu mismatched; %zu alone, %zu mismatched; %zu en-passant "
                  "contents, %zu of them differing for the other colour %s\n",
                  t.rules.c_str(), t.heads, t.contents, t.mismatches, t.alone, t.alone_mismatches, t.en_passant_boards,
                  t.en_passant_other_colour_differs, t.example.c_str());
    }
    std::printf("claim across these %zu rule sets: %zu contents, %zu differ (first: %s)\n", c->by_rules.size(), c->across_contents,
                c->across_differ, c->across_example.c_str());
  }
  const std::array<RoyalTally, 2>& r = royal_tally();
  for (std::size_t k = 0; k < 2; ++k) {
    std::printf("royal flags, %s: %zu turn starts, %zu in check, %zu in check without the flag, %zu flag without check, "
                "%zu with the other colour's flag\n",
                k == 0 ? "default rules" : "alternatives", r[k].positions, r[k].in_check, r[k].in_check_without_flag,
                r[k].flag_without_check, r[k].other_flag);
  }

  // Rough timings, one run each, in integer nanoseconds.
  using Clock = std::chrono::steady_clock;
  std::vector<const GameState*> starts;
  for (const Node& n : all) {
    if (n.kind == Node::Kind::TurnStart) starts.push_back(&n.state);
  }
  const std::uint64_t count = starts.size();
  const auto since = [](Clock::time_point a) {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - a).count());
  };
  const auto us = [&](std::uint64_t ns) { return tenths(ns, 1000 * count); };
  long long sink = 0;
  Clock::time_point mark = Clock::now();
  for (const GameState* s : starts) sink += fractal::evaluate(net1(), *s).score;
  const std::uint64_t reference_ns = since(mark);
  Evaluator ev(net1(), kLarge);
  ev.set_timing(true);
  mark = Clock::now();
  for (const GameState* s : starts) sink += ev.evaluate(*s).score;
  const std::uint64_t first_ns = since(mark);
  const EvaluatorStats first = ev.stats();
  const fractal::EvaluatorTimes first_split = ev.times();
  ev.reset_stats();
  mark = Clock::now();
  for (const GameState* s : starts) sink += ev.evaluate(*s).score;
  const std::uint64_t second_ns = since(mark);
  const fractal::EvaluatorTimes& second_split = ev.times();
  std::printf("timings, test net 1, %llu turn starts in order, microseconds a position: reference %s; evaluator first pass %s "
              "(hits %s%%; facts %s, records %s, leaving rows %s, pooling and head %s), second pass %s (hits %s%%; facts %s, "
              "records %s, leaving rows %s, pooling and head %s) (sink %lld)\n",
              static_cast<unsigned long long>(count), us(reference_ns).c_str(), us(first_ns).c_str(),
              tenths(100 * first.hits, first.lookups).c_str(), us(first_split.facts).c_str(), us(first_split.records).c_str(),
              us(first_split.leaving).c_str(), us(first_split.head).c_str(), us(second_ns).c_str(),
              tenths(100 * ev.stats().hits, ev.stats().lookups).c_str(), us(second_split.facts).c_str(),
              us(second_split.records).c_str(), us(second_split.leaving).c_str(), us(second_split.head).c_str(), sink);
}

TEST(long_evaluator_paths_timings) {
  // Rough timings, one run each, in integer nanoseconds, test net 1, the random games' turn
  // starts in order: the reference; each supported path's evaluator (counting off), cold
  // (the first pass) and warm (the second), with the four phases of each; then the first head
  // layer alone over those positions' head inputs, each path with and without its zero-block
  // skip, and how many blocks of 32 inputs are not all zero.
  using Clock = std::chrono::steady_clock;
  std::vector<const GameState*> starts;
  for (const Node& n : nodes()) {
    if (n.kind == Node::Kind::TurnStart) starts.push_back(&n.state);
  }
  const std::uint64_t count = starts.size();
  const auto since = [](Clock::time_point a) {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - a).count());
  };
  const auto us = [&](std::uint64_t ns) { return tenths(ns, 1000 * count); };
  long long sink = 0;
  Clock::time_point mark = Clock::now();
  for (const GameState* s : starts) sink += fractal::evaluate(net1(), *s).score;
  std::printf("timings, test net 1, %llu turn starts: reference %s us a position\n", static_cast<unsigned long long>(count),
              us(since(mark)).c_str());
  const auto split = [&](const fractal::EvaluatorTimes& t) {
    return "facts " + us(t.facts) + ", records " + us(t.records) + ", leaving rows " + us(t.leaving) + ", pooling and head " + us(t.head);
  };
  for (const fractal::Path path : supported_paths()) {
    Evaluator ev(net1(), kLarge, on(path, false));
    ev.set_timing(true);
    mark = Clock::now();
    for (const GameState* s : starts) sink += ev.evaluate(*s).score;
    const std::uint64_t cold = since(mark);
    const fractal::EvaluatorTimes cold_split = ev.times();
    ev.reset_stats();
    mark = Clock::now();
    for (const GameState* s : starts) sink += ev.evaluate(*s).score;
    const std::uint64_t warm = since(mark);
    std::printf("  %s: cold %s us (%s); warm %s us (%s)\n", fractal::path_name(path), us(cold).c_str(), split(cold_split).c_str(),
                us(warm).c_str(), split(ev.times()).c_str());
  }
  // The first head layer alone.
  struct HeadCall {
    std::array<std::uint16_t, fractal::kHeadInputs> input;
    int stack;
  };
  std::vector<HeadCall> calls;
  std::uint64_t live_blocks = 0;
  for (const GameState* s : starts) {
    const Evaluation e = fractal::evaluate(net1(), *s);
    calls.push_back({e.head_input, e.stack});
    for (std::size_t b = 0; b < e.head_input.size(); b += 32) {
      bool any = false;
      for (std::size_t i = b; i < b + 32; ++i) any = any || e.head_input[i] != 0;
      live_blocks += any ? std::uint64_t{1} : std::uint64_t{0};
    }
  }
  std::printf("  head inputs: %s blocks of 32 of 92 not all zero, on average\n", tenths(live_blocks, count).c_str());
  constexpr int kRepeats = 50;
  std::array<std::int32_t, fractal::kHidden1> out{};
  for (const fractal::Path path : supported_paths()) {
    const fractal::Kernels& k = fractal::kernels(path);
    std::string line = std::string("  head1, ") + fractal::path_name(path) + ":";
    for (const bool skip : {true, false}) {
      mark = Clock::now();
      for (int r = 0; r < kRepeats; ++r) {
        for (const HeadCall& c : calls) {
          const fractal::HeadWeights& hw = net1().params().heads[static_cast<std::size_t>(c.stack)];
          (skip ? k.head1 : k.head1_all_blocks)(out.data(), hw.w1.data(), hw.b1.data(), c.input.data());
          sink += out[0];
        }
      }
      const std::uint64_t ns = since(mark);
      line += std::string(skip ? " skipping zero blocks " : "; every block ") + tenths(ns, count * std::uint64_t{kRepeats}) + " ns a call";
    }
    std::printf("%s (sink %lld)\n", line.c_str(), sink);
  }
}

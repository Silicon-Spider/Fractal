// tests/test_search_driver.cpp - the tests of the search's driver (include/fractal/search.hpp,
// include/fractal/tt.hpp; docs/SPEC.md 6, 6.1 steps 1, 5, 7 and 10, 6.3; NA1, NA2; NM15 again,
// on the full driver).
//
// New code, written for Fractal from the spec's text and the rulebook. It reads the copied
// engine through its public headers and the search's shared test header
// (tests/search_reference.hpp: the reference minimax, the positions, the node hook and the
// node checks); it implements no rule, and takes no position or test from any other
// implementation or engine.
//
// THE DRIVER under test is the search with its defaults - the table, the hint replayed, PVS,
// iterative deepening and aspiration - with quiescence off (quiescence_turns 0, set in
// driver_options and at the pins; tests/test_search_quiescence.cpp tests it on), and with a
// smaller table (4,096 entries) and evaluator cache (256) so that thousands of searches stay quick. Each search is made new unless a case says
// otherwise, so that the table holds only what that search stored.
//
// The cases, each isolated (numbers are the design brief's section 9):
//  1. NM15 on the driver (9.1, 9.2, 9.3, 9.7, 9.16): the 366 comparisons of the base with the
//     candidate limit off, in four variants - the defaults; no table; aspiration and the hint's
//     replay off; aspiration from depth 2 with a narrow window - every value equal to the
//     reference, the root exact and proven, the turn legal and worth the value, no deeper cut;
//     every node of every search held to the honest-bounds checks, every replayed hint held to
//     the generator, every entry left in the table held to a node that stored it. With the
//     limit on, no proven claim refuted.
//  2. The hint (9.7): planted entries that fail the replay - words that are no move here, a turn
//     that leaves a mandatory board unplayed, by a move and by a jump, a turn that leaves a royal
//     capturable - each goes to the band and changes no value; a turn of more than three
//     sub-moves is not replayed and its band puts the hinted turns first; a hint outside the
//     candidate set is searched first and counted; with the replay off no hint is replayed.
//  3. Mate scores through the table (9.6): a mate in one found through a table cut keeps Qb1-b7
//     first at distance 1; mates that re-based would lie past kMaxPly give no bound, their
//     hints still used.
//  4. A stopped generator after a hint (9.8), at the root and with the node limit inside the
//     hint's search.
//  5. PVS (9.9): re-searches; a null window that fails high whose re-search fails low; the node
//     limit landing inside a re-search.
//  6. Iterative deepening (9.10) and determinism under the node limit (9.13): each iteration
//     equal to the reference; the node limit swept, every outcome a legal turn, no loss proven
//     by a stopped search, no win refuted, no interrupted result EXACT or UPPER, nothing stored
//     by a node cut short, and two new searches and one cleared search giving the same
//     outcome, iterations, counters and table, with the sweep reaching inside a hint's search, a
//     re-search and an aspiration re-search.
//  7. Aspiration (9.11): fail lows and fail highs, the value still the reference's, a failed-low
//     root never the outcome's turn, windows at the clamp, the options refused.
//  8. A persistent table (9.12): a short game played by one search, every turn legal and every
//     proven mate true; the same from a new search; the node limit swept over it.
//  9. Determinism (9.13): twice from a cleared table, and on every kernel path.
// 10. The calls it may make (9.14): in_check and the detector only where the base allowed; a
//     table cut or a hint cut asks neither.
// 11. Who may share a table (9.5's search part).
// 12. Plain is the base (9.16): plain() and the driver agree with the limit off, and plain()
//     leaves every counter of the driver at 0.
// 13. Pins (9.15): the driver's own value, line, nodes and depth for the base's six positions.
// 14. The stop predicate, and the node limit set between runs.
// 15. The proof typing (docs/gates/G1c-driver.md, "A correction to the base's proof typing"): the
//     mate in one beside optional boards proven at depths 3 and 4, deepening and not; and a root
//     whose win is proven only as LOWER (built with the seams) is a complete iteration whose
//     outcome carries the mating turn and line, deepening ends there, and the table holds it.
// 16. For the engine above the search (docs/gates/G1c-driver.md, "Two additions for the engine"):
//     a search told not to (SearchOptions::new_generation off) starts no new generation of its
//     table, and its owner does; the stop predicate is polled before each of the root's detector
//     retries, and a search stopped there ends cut short with no turn.
// 17. How often the root asks its detector again (SearchOptions::root_detector_retries; a
//     delegate's decision of 5 December 2026 for self-play, docs/gates/G1c-driver.md): with r
//     retries the root asks at most r + 1 times; where they run out it ends with no turn,
//     nothing proven and not marked stopped; where they suffice, and at every root that asks
//     nothing again, the search is the default's, counter for counter; the range; the tag.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "fractal/evaluator.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "mate_positions.hpp"
#include "relation_games.hpp"
#include "search_reference.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using namespace fractal_search_test;
using fractal::HintUse;
using fractal::PackedMove;
using fractal::TableEntry;
using fractal::TranspositionTable;

namespace {

// ---- the driver's options and runs --------------------------------------------------------------

constexpr std::size_t kSmallTable = std::size_t{1} << 12;

SearchOptions driver_options(bool limit) {
  SearchOptions o;  // the full driver
  // The driver without quiescence, as this suite has always tested it: quiescence on (the
  // search's default since G1c's third piece) is tests/test_search_quiescence.cpp's.
  o.quiescence_turns = 0;
  // Every heuristic of G1c's fourth piece off, as quiescence is: they are tests/test_search_heuristics.cpp's, and this suite
  // holds the driver whatever the search's defaults are (the heuristics piece's last reviews).
  o.set_heuristics(false);
  o.turn_finder = fractal::TurnFinderUse::Off;  // and the turn finder, tests/test_turn_finder.cpp's
  o.candidate_limit = limit;
  o.eval_cache = 256;
  o.table_entries = kSmallTable;
  return o;
}

struct DriverRun {
  SearchOutcome out;
  std::vector<NodeLog> nodes;
  // The table's entries under every key a node reported, and a hash of the whole table.
  std::vector<std::pair<std::uint64_t, TableEntry>> entries;
  std::uint64_t table_hash = 0;
  bool has_table = false;
};

SearchSeams logging(SearchSeams seams, std::vector<NodeLog>* log) {
  seams.on_node = [log](const NodeReport& r) {
    log->push_back({*r.state, r});
    log->back().rep.state = nullptr;
  };
  return seams;
}

void collect(DriverRun& run, const Search& search) {
  const TranspositionTable* t = search.table();
  if (t == nullptr) return;
  run.has_table = true;
  run.table_hash = t->contents_hash();
  std::set<std::uint64_t> keys;
  for (const NodeLog& n : run.nodes) keys.insert(n.state.zobrist());
  for (const std::uint64_t k : keys) {
    if (const std::optional<TableEntry> e = t->probe(k)) run.entries.emplace_back(k, *e);
  }
}

DriverRun run_driver(const fractal::Net& net, const GameState& s, int depth, const SearchOptions& o, SearchSeams seams = {}) {
  DriverRun run;
  Search search(net, o, logging(std::move(seams), &run.nodes));
  run.out = search.run(s, depth);
  collect(run, search);
  return run;
}

// The same, on a search the caller keeps (its table shared or persisting).
DriverRun run_on(Search& search, const GameState& s, int depth, std::vector<NodeLog>& log) {
  DriverRun run;
  log.clear();
  run.out = search.run(s, depth);
  run.nodes = log;
  collect(run, search);
  return run;
}

bool same_with_table(const DriverRun& a, const DriverRun& b) { return same(a.out, b.out) && a.table_hash == b.table_hash; }

// ---- the checks of a driver's nodes ---------------------------------------------------------------

void fail(const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, what); }

// The start of node i's subtree in a post-order log: its descendants come just before it.
std::size_t subtree_start(const std::vector<NodeLog>& nodes, std::size_t i) {
  std::size_t j = i;
  while (j > 0 && nodes[j - 1].rep.ply > nodes[i].rep.ply) --j;
  return j;
}

std::vector<std::size_t> children_of(const std::vector<NodeLog>& nodes, std::size_t i) {
  std::vector<std::size_t> out;
  for (std::size_t k = subtree_start(nodes, i); k < i; ++k) {
    if (nodes[k].rep.ply == nodes[i].rep.ply + 1) out.push_back(k);
  }
  return out;
}

// The successor of the hint at node n, and whether a generator with no budget yields it (same
// key, same position), cached by the node's position and the hint's child.
std::set<std::pair<std::uint64_t, std::uint64_t>>& hints_held() {
  static std::set<std::pair<std::uint64_t, std::uint64_t>> held;
  return held;
}

struct Tally {
  std::size_t runs = 0;
  std::size_t nodes = 0;
  std::size_t claims = 0;
  std::size_t hints_checked = 0;
  std::size_t entries_checked = 0;
  std::uint64_t table_cuts = 0;
  std::uint64_t deeper = 0;
  std::uint64_t hints_replayed = 0;
  std::uint64_t hint_cuts = 0;
  std::uint64_t hints_matched = 0;
  std::uint64_t band = 0;
  std::uint64_t researches = 0;
  std::uint64_t fail_lows = 0;
  std::uint64_t fail_highs = 0;
  std::uint64_t outside = 0;
  std::uint64_t same_depth_cuts = 0;  // table cuts from an entry of exactly the depth asked
  std::size_t lines_replayed = 0;     // complete iterations' lines replayed from the root

  void add(const fractal::SearchCounters& c) {
    ++runs;
    table_cuts += c.table_cuts;
    deeper += c.table_cuts_deeper;
    hints_replayed += c.hints_replayed;
    hint_cuts += c.hint_cuts;
    hints_matched += c.hints_matched;
    band += c.hint_band_nodes;
    researches += c.pvs_researches;
    fail_lows += c.aspiration_fail_lows;
    fail_highs += c.aspiration_fail_highs;
    outside += c.hints_outside_candidates;
  }
};

// The hint, PVS and the table at every node (9.7, 9.2): a replayed hint is the node's first
// child, its child is a turn the generator yields, an exhausted generator's copy of it is passed
// over (each distinct successor searched once, a re-search apart), a hint cut builds no
// generator, a table cut searches nothing and skips nothing.
void check_driver_nodes(const std::vector<NodeLog>& nodes, const std::string& where, Tally& tally) {
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const NodeReport& r = nodes[i].rep;
    const GameState& s = nodes[i].state;
    const std::string at = where + ", node at ply " + std::to_string(r.ply) + " depth " + std::to_string(r.depth) + " (" + fractal::node_end_name(r.end) + ")";
    if (r.alpha < -fractal::kInfinity || r.beta > fractal::kInfinity || r.alpha >= r.beta) fail(at + ": a window outside the line");
    if (r.end == NodeEnd::TableCut) {
      if (!r.table_cut || r.skipped || r.searched != 0 || r.yielded != 0 || r.pv || r.ply == 0 || r.stored) fail(at + ": a table cut that is not one");
      if (r.claim_depth < r.depth) fail(at + ": a table cut from a shallower entry");
      if (r.claim_depth == r.depth && r.entry_depth != fractal::kMaxPly) ++tally.same_depth_cuts;
    }
    // A cut-off is not a skip: with the candidate limit off nothing else makes one there.
    if (r.end == NodeEnd::Cutoff && r.skipped && !r.candidate_limited && r.generator_stop == fractal::BudgetStop::None) {
      fail(at + ": a cut-off counted as a skip");
    }
    if (r.end == NodeEnd::HintCut) {
      if (r.hint != HintUse::Replayed || r.skipped || r.yielded != 0 || r.generator_nodes != 0 || r.result.bound != Bound::Lower) {
        fail(at + ": a hint cut that is not one");
      }
    }
    if (r.stored && (r.depth == 0 || r.end == NodeEnd::Refused || r.end == NodeEnd::Aborted || r.end == NodeEnd::TableCut)) {
      fail(at + ": stored by a node that may not store");
    }
    if (r.hint != HintUse::Replayed) continue;
    // The replay is the generator's: the turn is legal, its child the one reported, and a
    // generator over the node's state with no budget yields it.
    const std::optional<GameState> child = replayed(s, r.hint_moves);
    if (!child || child->zobrist() != r.hint_child_key) {
      fail(at + ": the replayed hint is not a legal turn to the child reported");
      continue;
    }
    if (hints_held().insert({s.zobrist(), r.hint_child_key}).second) {
      const Neutral neutral;
      TurnGenerator gen(s, neutral, TurnUnit::Successors);
      bool found = false;
      while (std::optional<GeneratedTurn> t = gen.next()) {
        if (t->result.zobrist() == child->zobrist() && same_position(t->result, *child)) {
          found = true;
          break;
        }
      }
      if (!found) fail(at + ": the replayed hint's child is no turn the generator yields");
    }
    ++tally.hints_checked;
    // The first child searched is the hint's.
    const std::vector<std::size_t> kids = children_of(nodes, i);
    if (kids.empty() || nodes[kids.front()].state.zobrist() != r.hint_child_key || !same_position(nodes[kids.front()].state, *child)) {
      fail(at + ": the replayed hint was not searched first");
      continue;
    }
    if (r.end == NodeEnd::Exhausted) {
      // Each distinct successor searched once; the generator's copy of the hint passed over.
      std::vector<const GameState*> distinct;
      for (const std::size_t k : kids) {
        const GameState& c = nodes[k].state;
        if (std::none_of(distinct.begin(), distinct.end(), [&](const GameState* x) { return x->zobrist() == c.zobrist() && same_position(*x, c); })) {
          distinct.push_back(&c);
        }
      }
      if (distinct.size() != r.searched || kids.size() != r.searched + r.researched) {
        fail(at + ": " + std::to_string(kids.size()) + " children searched, " + std::to_string(distinct.size()) + " distinct, for " +
             std::to_string(r.searched) + " turns and " + std::to_string(r.researched) + " re-searches");
      }
    }
  }
}

// What is stored (9.3): every entry left under a reported key agrees with some node of that key
// that stored, and an UPPER or EXACT entry came from a node that skipped nothing.
void check_stores(const DriverRun& run, const std::string& where, Tally& tally) {
  for (const auto& [key, e] : run.entries) {
    ++tally.entries_checked;
    bool found = false;
    for (const NodeLog& n : run.nodes) {
      const NodeReport& r = n.rep;
      if (!r.stored || r.store_result == fractal::StoreResult::Kept || n.state.zobrist() != key) continue;
      const TableEntry& g = *r.stored;
      if (g.value != e.value || g.bound != e.bound || g.proven != e.proven || g.depth != e.depth) continue;
      // What it stored is its result, re-based, at its depth (a verdict's at kMaxPly).
      const int want_depth = r.verdict ? fractal::kMaxPly : r.depth;
      if (g.value != fractal::value_to_table(r.result.value, r.ply) || g.bound != r.result.bound || g.proven != r.result.proven || g.depth != want_depth) {
        fail(where + ": an entry that is not its node's result");
      }
      found = true;
      if ((e.bound == Bound::Upper || e.bound == Bound::Exact) && r.skipped) fail(where + ": an upper or exact entry from a node that skipped a turn");
    }
    if (!found) fail(where + ": an entry no node stored, depth " + std::to_string(e.depth) + " value " + std::to_string(e.value));
    if (fractal::is_mate_score(e.value) && !e.proven) fail(where + ": an unproven mate in the table");
  }
}

// The counters the node reports account for (the table's, and the nodes entered), the
// iteration reports' node counts, and each iteration's line: a complete iteration's replays
// turn by turn from the root, each turn replayed whole and submitted; one cut short has none;
// the outcome's line is the last complete iteration's unless it is an interrupted one's.
void check_counts_and_lines(const DriverRun& run, const std::string& where, Tally& tally) {
  const fractal::SearchCounters& c = run.out.counters;
  std::uint64_t entered = 0;
  std::uint64_t probes = 0;
  std::uint64_t hits = 0;
  std::uint64_t stores = 0;
  std::vector<std::size_t> roots;  // the root reports, in the order the root searches ended
  for (std::size_t i = 0; i < run.nodes.size(); ++i) {
    const NodeReport& r = run.nodes[i].rep;
    if (r.end == NodeEnd::Refused) continue;
    ++entered;
    if (r.depth >= 1) ++probes;
    if (r.table_hit) ++hits;
    if (r.stored) ++stores;
    if (r.ply == 0) roots.push_back(i);
  }
  const auto expect = [&](std::uint64_t got, std::uint64_t want, const char* what) {
    if (got != want) fail(where + ": " + what + " " + std::to_string(got) + ", the node reports say " + std::to_string(want));
  };
  expect(c.nodes, entered, "nodes");
  expect(c.table_probes, run.has_table ? probes : 0, "table probes");
  expect(c.table_hits, hits, "table hits");
  expect(c.table_stores, stores, "table stores");
  const std::vector<fractal::IterationReport>& its = run.out.iterations;
  if (its.empty() || roots.empty()) {
    fail(where + ": no iteration report or no root report");
    return;
  }
  if (its.back().nodes != c.nodes) fail(where + ": the last iteration's nodes are not the search's");
  const GameState& root = run.nodes[roots.front()].state;
  std::size_t root_searches = 0;
  for (std::size_t k = 0; k < its.size(); ++k) {
    const fractal::IterationReport& it = its[k];
    if (k > 0 && it.nodes <= its[k - 1].nodes) fail(where + ": an iteration's nodes not above the last one's");
    root_searches += 1 + static_cast<std::size_t>(it.researches);
    if (!it.complete) {
      if (!it.line.empty()) fail(where + ": an iteration cut short with a line");
      continue;
    }
    // A complete iteration's root searches all ended, each with a report.
    if (root_searches > roots.size()) {
      fail(where + ": fewer root reports than a complete iteration's searches");
    } else {
      std::uint64_t upto = 0;
      for (std::size_t i = 0; i <= roots[root_searches - 1]; ++i) if (run.nodes[i].rep.end != NodeEnd::Refused) ++upto;
      if (it.nodes != upto) fail(where + ": a complete iteration's nodes are not the nodes entered by its end");
    }
    if (it.line.empty()) {
      if (run.out.turn) fail(where + ": a complete iteration with no line where the root has a turn");
      continue;
    }
    GameState g = root;
    for (const std::vector<Move>& t : it.line) {
      const std::optional<GameState> next = replayed(g, t);
      if (!next) {
        fail(where + ": iteration " + std::to_string(it.depth) + "'s line does not replay");
        break;
      }
      g = *next;
    }
    ++tally.lines_replayed;
  }
  if (!run.out.interrupted && run.out.depth > 0) {
    const auto last = std::find_if(its.rbegin(), its.rend(), [](const fractal::IterationReport& it) { return it.complete; });
    if (last == its.rend() || last->depth != run.out.depth || last->line != run.out.line) {
      fail(where + ": the outcome's line is not the last complete iteration's");
    }
  }
}

// Every check of a driver's run; the claims held to the reference returned.
std::size_t check_run(const DriverRun& run, int net, const std::string& where, Tally& tally) {
  tally.add(run.out.counters);
  tally.nodes += run.nodes.size();
  if (run.out.counters.hints_unmatched != 0) fail(where + ": a replayed hint the generator never yielded");
  check_counts_and_lines(run, where, tally);
  check_driver_nodes(run.nodes, where, tally);
  check_stores(run, where, tally);
  const std::size_t claims = check_nodes(run.nodes, net, where);
  tally.claims += claims;
  return claims;
}

// The same, every claim but held to the reference: for a search whose full-width tree is too
// large to build in a default case.
void check_run_without_claims(const DriverRun& run, const std::string& where, Tally& tally) {
  tally.add(run.out.counters);
  tally.nodes += run.nodes.size();
  if (run.out.counters.hints_unmatched != 0) fail(where + ": a replayed hint the generator never yielded");
  check_counts_and_lines(run, where, tally);
  check_driver_nodes(run.nodes, where, tally);
  check_stores(run, where, tally);
  (void)check_nodes(run.nodes, 0, where, 0, fractal::kMaxPly + 1);
}

// The node checks of the base and of the driver, for a run whose table was planted (so that its
// entries are not all of its own nodes).
std::size_t check_all(const std::vector<NodeLog>& nodes, int net, const std::string& where) {
  Tally unused;
  check_driver_nodes(nodes, where, unused);
  return check_nodes(nodes, net, where);
}

// The first turn a generator with no budget yields at `s` whose moves all pack and number at
// most kTableMoves, and that is not `other`.
std::optional<std::vector<Move>> a_short_turn(const GameState& s, const std::vector<Move>* other = nullptr) {
  const Neutral neutral;
  TurnGenerator gen(s, neutral, TurnUnit::Successors);
  while (std::optional<GeneratedTurn> t = gen.next()) {
    if (t->moves.size() > static_cast<std::size_t>(fractal::kTableMoves)) continue;
    if (other != nullptr && t->moves == *other) continue;
    if (std::all_of(t->moves.begin(), t->moves.end(), [](const Move& m) { return fractal::pack(m).has_value(); })) return t->moves;
  }
  return std::nullopt;
}

TableEntry hint_entry(const std::vector<Move>& moves, bool whole) {
  TableEntry e;
  e.bound = Bound::None;
  e.depth = 1;
  for (const Move& m : moves) {
    const std::optional<PackedMove> p = fractal::pack(m);
    REQUIRE(p.has_value());
    if (e.moves_held < fractal::kTableMoves) e.moves[static_cast<std::size_t>(e.moves_held++)] = *p;
  }
  e.whole = whole && e.moves_held > 0;
  return e;
}

std::string where_of(const Pos& p, int net, int depth, const char* variant) {
  return p.name + ", " + net_name(net) + ", depth " + std::to_string(depth) + ", " + variant;
}

}  // namespace

// ==== 1. NM15 on the driver ===============================================================================

TEST(driver_nm15_limit_off_equals_plain_minimax_in_every_variant) {
  struct Variant {
    const char* name;
    SearchOptions options;
  };
  std::vector<Variant> variants;
  variants.push_back({"the defaults", driver_options(false)});
  variants.push_back({"no table", driver_options(false)});
  variants.back().options.table_entries = 0;
  variants.push_back({"aspiration and the hint's replay off", driver_options(false)});
  variants.back().options.aspiration_delta = 0;
  variants.back().options.hint_replay = false;
  variants.push_back({"aspiration from depth 2, delta 10", driver_options(false)});
  variants.back().options.aspiration_depth = 2;
  variants.back().options.aspiration_delta = 10;
  Tally tally;
  std::size_t compared = 0;
  for (const Variant& v : variants) {
    for (const Pos& p : positions()) {
      for (int net = 0; net < 2; ++net) {
        for (const int depth : depths_of(p)) {
          const int want = reference(net).value(p.state, depth, 0);
          const DriverRun run = run_driver(net_of(net), p.state, depth, v.options);
          const std::string where = where_of(p, net, depth, v.name);
          ++compared;
          const SearchOutcome& out = run.out;
          if (out.result.value != want) fail(where + ": search " + std::to_string(out.result.value) + ", minimax " + std::to_string(want));
          if (out.result.bound != Bound::Exact || !out.result.proven) fail(where + ": the root's result is not exact and proven");
          if (out.stopped || out.interrupted) fail(where + ": stopped with no node limit");
          if (out.turn) {
            const std::optional<GameState> child = replayed(p.state, *out.turn);
            if (!child) {
              fail(where + ": the root's turn is not legal");
            } else if (-reference(net).value(*child, depth - 1, 1) != want) {
              fail(where + ": the root's turn is not worth the value");
            }
          } else if (fractal::is_mate_score(want) ? want != ref_mated(0) : want != 0) {
            fail(where + ": no turn, but the position is not terminal");
          }
          // Each iteration equals the reference at its depth (9.10).
          for (const fractal::IterationReport& it : out.iterations) {
            if (!it.complete || it.result.value != reference(net).value(p.state, it.depth, 0)) fail(where + ": an iteration differs from the reference");
          }
          if (out.counters.table_cuts_deeper != 0) {
            fail(where + ": " + std::to_string(out.counters.table_cuts_deeper) +
                 " deeper table cuts in one search from a cleared table (a position met at two plies): report it");
          }
          check_run(run, net, where, tally);
          // With nothing skipped, every node is proven.
          for (const NodeLog& n : run.nodes) {
            if (!n.rep.result.proven) {
              fail(where + ": an unproven node with the limit off");
              break;
            }
          }
        }
      }
    }
  }
  std::printf("  NM15 on the driver (limit off): %zu comparisons in %zu variants, %zu nodes, %zu claims held, %zu replayed hints held to the generator, "
              "%zu entries held to their stores\n",
              compared, variants.size(), tally.nodes, tally.claims, tally.hints_checked, tally.entries_checked);
  std::printf("  table cuts %llu (deeper %llu), hints replayed %llu, hint cuts %llu, hints matched %llu, band nodes %llu, re-searches %llu, "
              "fail lows %llu, fail highs %llu\n",
              static_cast<unsigned long long>(tally.table_cuts), static_cast<unsigned long long>(tally.deeper),
              static_cast<unsigned long long>(tally.hints_replayed), static_cast<unsigned long long>(tally.hint_cuts),
              static_cast<unsigned long long>(tally.hints_matched), static_cast<unsigned long long>(tally.band),
              static_cast<unsigned long long>(tally.researches), static_cast<unsigned long long>(tally.fail_lows),
              static_cast<unsigned long long>(tally.fail_highs));
  std::printf("  table cuts from an entry of exactly the depth asked %llu; complete iterations' lines replayed from the root %zu\n",
              static_cast<unsigned long long>(tally.same_depth_cuts), tally.lines_replayed);
  CHECK_EQ(compared, std::size_t{4 * 366});
  CHECK_EQ(tally.deeper, std::uint64_t{0});
  // A cut needs an entry at least as deep as the node, not strictly deeper (M13).
  CHECK(tally.same_depth_cuts > 0);
  // What the case guards happened: cuts by the table and by the hint, hints replayed and banded,
  // re-searches, and aspiration failing both ways.
  CHECK(tally.table_cuts > 0);
  CHECK(tally.hint_cuts > 0);
  CHECK(tally.hints_replayed > 0);
  CHECK(tally.hints_matched > 0);
  CHECK(tally.band > 0);
  CHECK(tally.researches > 0);
  CHECK(tally.fail_lows > 0);
  CHECK(tally.fail_highs > 0);
}

TEST(driver_nm15_limit_on_reports_no_refuted_claim) {
  Tally tally;
  std::size_t compared = 0;
  std::size_t mates = 0;
  for (const bool narrow : {false, true}) {
    SearchOptions o = driver_options(true);
    if (narrow) {
      o.aspiration_depth = 2;
      o.aspiration_delta = 10;
    }
    for (const Pos& p : positions()) {
      for (int net = 0; net < 2; ++net) {
        for (const int depth : depths_of(p)) {
          const int want = reference(net).value(p.state, depth, 0);
          const DriverRun run = run_driver(net_of(net), p.state, depth, o);
          const std::string where = where_of(p, net, depth, narrow ? "limit on, aspiration from depth 2" : "limit on");
          ++compared;
          const SearchResult& r = run.out.result;
          if (fractal::proves_win(r) || fractal::proves_loss(r)) ++mates;
          if (r.proven && !claim_failure(r, want).empty()) fail(where + ": a refuted claim at the root: " + claim_failure(r, want));
          if (run.out.turn && !replayed(p.state, *run.out.turn)) fail(where + ": an illegal turn");
          if (run.out.counters.table_cuts_deeper != 0) fail(where + ": deeper table cuts from a cleared table: report it");
          check_run(run, net, where, tally);
        }
      }
    }
  }
  std::printf("  NM15 on the driver (limit on): %zu comparisons, %zu proven mates, none refuted; %zu claims held; %llu hints outside the candidate set\n",
              compared, mates, tally.claims, static_cast<unsigned long long>(tally.outside));
  CHECK(mates > 0);
}

// ==== 2. The hint ===========================================================================================

TEST(driver_hint_planted_entries_that_fail_the_replay_go_to_the_band_and_change_no_value) {
  struct Plant {
    std::string name;
    GameState state;
    std::vector<PackedMove> moves;
  };
  std::vector<Plant> plants;
  // Words that are no move here: a move of Small's start, its destination moved off the board's
  // pieces, packed and planted at Very Small's start.
  {
    const GameState vs = start_of("Very Small");
    const GameState small = start_of("Small");
    MoveList moves;
    generate_moves(small, moves);
    REQUIRE(!moves.empty());
    Move m = moves.front();
    m.to_square = static_cast<std::int8_t>(63 - m.to_square);
    const std::optional<PackedMove> p = fractal::pack(m);
    REQUIRE(p.has_value());
    MoveList scratch;
    REQUIRE(!fractal::unpack(*p, vs, scratch).has_value());
    plants.push_back({"words that are no move here", vs, {*p, PackedMove{0x5555555555555555ull}}});
  }
  // A turn that leaves a mandatory board unplayed: by one physical move, and by one jump that
  // does not move the present back. Two mandatory boards, no royal.
  {
    bool physical = false;
    bool jump = false;
    // Two mandatory boards for the move; three for the jump, since a jump between two boards in
    // the present plays both.
    for (std::uint64_t seed = 21; seed < 120 && !(physical && jump); ++seed) {
      const GameState s = wide_position(physical ? 3 : 2, 0, seed);
      MoveList moves;
      generate_moves(s, moves);
      for (const Move& m : moves) {
        GameState g = s;
        g.apply(m);
        if (g.obligations_met()) continue;
        const std::optional<PackedMove> p = fractal::pack(m);
        if (!p) continue;
        if (m.physical() && !physical) {
          physical = true;
          plants.push_back({"one move on one of two mandatory boards (seed " + std::to_string(seed) + ")", s, {*p}});
        } else if (m.jump() && !jump) {
          jump = true;
          plants.push_back({"one jump that leaves a mandatory board without moving the present back (seed " + std::to_string(seed) + ")", s, {*p}});
        }
      }
    }
    REQUIRE(physical);
    REQUIRE(jump);
  }
  // A turn that fails the submission test: Black in check from Qh5, a7-a6 leaves the king to it.
  {
    const GameState s = fractal_test::standard_after({{"e2", "e4"}, {"f7", "f6"}, {"d1", "h5"}});
    REQUIRE(in_check(s));
    MoveList moves;
    generate_moves(s, moves);
    std::optional<PackedMove> p;
    for (const Move& m : moves) {
      if (m.from_square == fractal_test::sq("a7") && m.to_square == fractal_test::sq("a6")) p = fractal::pack(m);
    }
    REQUIRE(p.has_value());
    plants.push_back({"a turn that leaves the royal capturable", s, {*p}});
  }
  std::size_t failed = 0;
  for (const Plant& plant : plants) {
    for (int net = 0; net < 2; ++net) {
      const std::string where = plant.name + ", " + net_name(net);
      auto table = std::make_shared<TranspositionTable>(kSmallTable);
      SearchOptions o = driver_options(false);
      o.deepen = false;  // the root takes the table's hint, not its own record
      std::vector<NodeLog> log;
      Search search(net_of(net), o, logging({}, &log), table);
      // A whole turn of no form check can refuse: every word holds a move (bit 0 set).
      TableEntry e;
      e.bound = Bound::None;
      e.depth = 1;
      e.whole = true;
      for (const PackedMove& m : plant.moves) {
        REQUIRE(m.holds());
        e.moves[static_cast<std::size_t>(e.moves_held++)] = m;
      }
      table->store(plant.state.zobrist(), e);
      const DriverRun run = run_on(search, plant.state, 1, log);
      const NodeReport& root = run.nodes.back().rep;
      CHECK(root.ply == 0);
      if (root.hint != HintUse::Failed) fail(where + ": the planted hint was " + fractal::hint_use_name(root.hint));
      CHECK(run.out.counters.hints_failed >= 1);
      CHECK(run.out.counters.hint_band_nodes >= 1);
      CHECK_EQ(run.out.result.value, reference(net).value(plant.state, 1, 0));
      CHECK(run.out.result.proven);
      check_all(run.nodes, net, where);
      ++failed;
    }
  }
  std::printf("  planted hints: %zu searches, each replay failed, went to the band, and changed no value\n", failed);
  CHECK_EQ(failed, std::size_t{2 * 4});
}

TEST(driver_hint_a_turn_of_more_than_three_sub_moves_goes_to_the_band_and_its_turns_come_first) {
  // Four mandatory boards, no royal: a turn plays each, so the best turn has four sub-moves unless
  // a jump plays two at once. Search once to store the root's best turn; then search again with
  // the table's hint alone (no deepening): it is not whole, so it is not replayed; the band puts
  // turns holding its three sub-moves first.
  std::size_t tested = 0;
  for (std::uint64_t seed = 31; seed < 80 && tested < 3; ++seed) {
    const GameState s = wide_position(4, 0, seed);
    if (tree_size(s, 1, 20000) > 20000) continue;
    auto table = std::make_shared<TranspositionTable>(kSmallTable);
    SearchOptions o = driver_options(true);
    o.deepen = false;
    std::vector<NodeLog> log;
    Search search(boot(), o, logging({}, &log), table);
    (void)run_on(search, s, 1, log);
    const std::optional<TableEntry> e = table->probe(s.zobrist());
    REQUIRE(e.has_value());
    if (e->whole || e->moves_held != fractal::kTableMoves) continue;
    const DriverRun run = run_on(search, s, 1, log);
    const NodeReport& root = run.nodes.back().rep;
    CHECK(root.hint == HintUse::Band);
    CHECK_EQ(run.out.counters.hints_replayed, std::uint64_t{0});
    CHECK_EQ(run.out.counters.hint_band_nodes, std::uint64_t{1});
    // The first child is the first turn of a generator given the same band: one that holds all
    // three hinted sub-moves.
    const fractal::OrderingValues ov = fractal::ordering_values(boot());
    const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Root, e->turn());
    TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(5000000));
    const std::optional<GeneratedTurn> first = gen.next();
    REQUIRE(first.has_value());
    std::size_t hinted = 0;
    for (const Move& m : first->moves) {
      if (std::any_of(e->turn().begin(), e->turn().end(), [&](const PackedMove& p) { return fractal::matches(p, m); })) ++hinted;
    }
    CHECK_EQ(hinted, std::size_t{3});
    const std::vector<std::size_t> kids = children_of(run.nodes, run.nodes.size() - 1);
    REQUIRE(!kids.empty());
    CHECK(same_position(run.nodes[kids.front()].state, first->result));
    CHECK_EQ(run.out.result.value, reference(0).value(s, 1, 0));
    ++tested;
  }
  std::printf("  hints of more than three sub-moves: %zu positions of four mandatory boards, each banded, the hinted turn first\n", tested);
  CHECK(tested > 0);
}

TEST(driver_hint_the_roots_own_record_is_replayed_whatever_its_length) {
  // At the root the driver's record of the last complete iteration's turn is replayed whole,
  // though it has more sub-moves than an entry holds (6.1 step 5): four mandatory boards.
  std::size_t tested = 0;
  for (std::uint64_t seed = 31; seed < 200 && tested < 3; ++seed) {
    const GameState s = wide_position(4, 0, seed);
    if (tree_size(s, 2, 20000) > 20000) continue;
    const DriverRun run = run_driver(boot(), s, 2, driver_options(true));
    if (run.out.iterations.size() < 2) continue;
    const NodeReport& root = run.nodes.back().rep;
    REQUIRE(root.ply == 0);
    if (root.hint_moves.size() <= static_cast<std::size_t>(fractal::kTableMoves) && root.hint == HintUse::Replayed) continue;
    CHECK(root.hint == HintUse::Replayed);
    CHECK(root.hint_moves.size() > static_cast<std::size_t>(fractal::kTableMoves));
    CHECK_EQ(run.out.result.value, reference(0).value(s, 2, 0));
    check_all(run.nodes, 0, "four boards, seed " + std::to_string(seed));
    ++tested;
  }
  std::printf("  the root's own record: %zu positions whose record of four sub-moves or more was replayed\n", tested);
  CHECK(tested > 0);
}

TEST(driver_hint_outside_the_candidate_set_is_searched_first_and_counted) {
  // The tempting roots: below them a node widens, and its best turn - a quiet jump from the
  // optional board - is stored. At the next iteration it is the node's hint, outside the
  // candidate set: searched first, counted, and the bounds stay honest.
  Tally tally;
  for (const GameState& root : {tempting_no_candidate(), tempting_mated_candidates()}) {
    for (int net = 0; net < 2; ++net) {
      const DriverRun run = run_driver(net_of(net), root, 3, driver_options(true));
      const std::string where = std::string("tempting root, ") + net_name(net);
      check_run(run, net, where, tally);
      const int want = reference(net).value(root, 3, 0);
      if (run.out.result.proven) CHECK_EQ(claim_failure(run.out.result, want), std::string());
      std::size_t seen = 0;
      for (const NodeLog& n : run.nodes) {
        if (!n.rep.hint_outside_candidates) continue;
        ++seen;
        CHECK(n.rep.hint == HintUse::Replayed);
        CHECK(n.rep.candidate_limited);
      }
      CHECK_EQ(static_cast<std::uint64_t>(seen), run.out.counters.hints_outside_candidates);
    }
  }
  std::printf("  hints outside the candidate set: %llu, each searched first, %zu claims held\n", static_cast<unsigned long long>(tally.outside), tally.claims);
  CHECK(tally.outside > 0);
}

TEST(driver_hint_with_the_replay_off_no_hint_is_replayed) {
  Tally tally;
  std::size_t band = 0;
  SearchOptions o = driver_options(true);
  o.hint_replay = false;
  std::size_t k = 0;
  for (const Pos& p : positions()) {
    if (k++ % 2 != 0) continue;
    const int depth = depths_of(p).back();
    const DriverRun run = run_driver(net1(), p.state, depth, o);
    check_run(run, 1, p.name + ", hint replay off", tally);
    CHECK_EQ(run.out.counters.hints_replayed, std::uint64_t{0});
    for (const NodeLog& n : run.nodes) {
      CHECK(n.rep.hint != HintUse::Replayed && n.rep.hint != HintUse::Failed);
      if (n.rep.hint == HintUse::Band) ++band;
    }
  }
  std::printf("  hint replay off: %zu searches, %zu nodes given a band, none replayed\n", tally.runs, band);
  CHECK(band > 0);
}

// ==== 3. Mate scores through the table ===================================================================

TEST(driver_mate_a_mate_in_one_found_through_a_table_cut_keeps_its_line_and_distance) {
  const GameState s = mate_in_one();
  for (int net = 0; net < 2; ++net) {
    auto table = std::make_shared<TranspositionTable>(kSmallTable);
    SearchOptions o = driver_options(true);
    o.deepen = false;
    std::vector<NodeLog> log;
    Search search(net_of(net), o, logging({}, &log), table);
    const DriverRun first = run_on(search, s, 2, log);
    REQUIRE(fractal::proves_win(first.out.result));
    REQUIRE(!first.out.line.empty());
    const std::vector<Move> mate = first.out.line.front();
    CHECK_EQ(text_of(mate, false), std::string("(0T1)Qb1(0T1)b7"));
    // Another turn first, by the band: the mating turn then gets a null window, and its child is
    // cut by the verdict the first search stored there (at ply 1, re-based).
    const std::optional<std::vector<Move>> other = a_short_turn(s, &mate);
    REQUIRE(other.has_value());
    TableEntry e = hint_entry(*other, false);
    e.depth = 255;
    table->store(s.zobrist(), e);
    const DriverRun second = run_on(search, s, 2, log);
    const std::optional<GameState> mated = replayed(s, mate);
    REQUIRE(mated.has_value());
    bool cut = false;
    for (const NodeLog& n : second.nodes) {
      if (n.rep.end == NodeEnd::TableCut && n.rep.ply == 1 && same_position(n.state, *mated)) {
        cut = true;
        CHECK_EQ(n.rep.result.value, fractal::mated_at(1));
        CHECK(n.rep.result.proven);
      }
    }
    CHECK(cut);
    CHECK_EQ(second.out.result.value, fractal::mating_at(1));
    CHECK(fractal::proves_win(second.out.result));
    REQUIRE(!second.out.line.empty());
    CHECK_EQ(text_of(second.out.line.front(), false), std::string("(0T1)Qb1(0T1)b7"));
    CHECK_EQ(fractal::mate_distance(second.out.result.value), 1);
    check_all(second.nodes, net, std::string("the mate in one through the table, ") + net_name(net));
  }
}

TEST(driver_mate_a_mate_past_kmaxply_after_re_basing_gives_no_bound_and_its_hint_is_used) {
  // At every child of a root, a planted EXACT proven mate whose distance from its node is 255:
  // probed one ply down it would lie past kMaxPly, so it gives no bound; its turn is replayed.
  std::uint64_t unusable = 0;
  std::uint64_t replayed_hints = 0;
  for (const char* v : {"Very Small", "Focused - Just Kings"}) {
    const GameState s = start_of(v);
    for (int net = 0; net < 2; ++net) {
      auto table = std::make_shared<TranspositionTable>(kSmallTable);
      SearchOptions o = driver_options(false);
      o.deepen = false;
      std::vector<NodeLog> log;
      Search search(net_of(net), o, logging({}, &log), table);
      const Neutral neutral;
      TurnGenerator gen(s, neutral, TurnUnit::Successors);
      while (std::optional<GeneratedTurn> t = gen.next()) {
        const std::optional<std::vector<Move>> reply = a_short_turn(t->result);
        if (!reply) continue;
        TableEntry e = hint_entry(*reply, true);
        e.value = fractal::kMateLeast;  // a mate 255 turns below the node that stored it
        e.bound = Bound::Exact;
        e.proven = true;
        e.depth = 200;
        table->store(t->result.zobrist(), e);
      }
      const DriverRun run = run_on(search, s, 2, log);
      CHECK_EQ(run.out.result.value, reference(net).value(s, 2, 0));
      CHECK(!fractal::is_mate_score(run.out.result.value));
      CHECK(run.out.counters.table_mates_unusable > 0);
      CHECK_EQ(run.out.counters.table_cuts, std::uint64_t{0});
      CHECK(run.out.counters.hints_replayed > 0);
      check_all(run.nodes, net, std::string(v) + ", mates past kMaxPly, " + net_name(net));
      unusable += run.out.counters.table_mates_unusable;
      replayed_hints += run.out.counters.hints_replayed;
    }
  }
  std::printf("  mates past kMaxPly: %llu entries gave no bound, %llu of their hints replayed\n", static_cast<unsigned long long>(unusable),
              static_cast<unsigned long long>(replayed_hints));
}

// ==== 4. A stopped generator after a hint ==================================================================

TEST(driver_a_generator_stopped_after_the_hint_gives_at_most_a_lower_bound_and_asks_no_detector) {
  std::size_t tested = 0;
  std::size_t fallbacks = 0;
  for (const Pos& p : positions()) {
    if (!stops_before_a_turn(p.state)) continue;
    const std::optional<std::vector<Move>> turn = a_short_turn(p.state);
    if (!turn) continue;
    for (const bool limit_inside : {false, true}) {
      auto table = std::make_shared<TranspositionTable>(kSmallTable);
      SearchOptions o = driver_options(true);
      o.deepen = false;
      o.generator_nodes = 1;  // the move count plus one: too small to yield a turn here
      if (limit_inside) o.node_limit = 1;  // the hint's child is refused
      std::vector<NodeLog> log;
      Search search(boot(), o, logging({}, &log), table);
      table->store(p.state.zobrist(), hint_entry(*turn, true));
      const DriverRun run = run_on(search, p.state, 2, log);
      const std::string where = p.name + (limit_inside ? ", the node limit inside the hint" : ", a stopped generator after the hint");
      const NodeReport& root = run.nodes.back().rep;
      CHECK(root.ply == 0);
      CHECK(root.hint == HintUse::Replayed);
      CHECK(root.skipped);
      // The detector is not asked here (its child, whose generator has the same budget, may ask).
      CHECK(!root.detector);
      CHECK(run.out.result.bound == Bound::Lower || run.out.result.bound == Bound::None);
      CHECK(!fractal::proves_loss(run.out.result));
      REQUIRE(run.out.turn.has_value());
      CHECK(replayed(p.state, *run.out.turn).has_value());
      if (limit_inside) {
        CHECK(run.out.turn_from == fractal::RootTurn::Hint);
        CHECK(*run.out.turn == *turn);
        CHECK(run.out.stopped);
        ++fallbacks;
      } else {
        CHECK(root.end == NodeEnd::Stopped);
        CHECK_EQ(root.searched, std::uint64_t{1});
      }
      check_all(run.nodes, 0, where);
    }
    ++tested;
  }
  std::printf("  a stopped generator after the hint: %zu positions; %zu searches whose node limit fell inside the hint returned it\n", tested, fallbacks);
  CHECK(tested > 0);
}

// ==== 5. PVS ======================================================================================================

namespace {

// At every child of the root but the first the generator yields, a planted UPPER entry, unproven,
// far below anything: the null window cuts on it and fails high, and the re-search, which a PV
// node does not cut, finds the turn's real worth - below the best, so it fails low.
DriverRun run_with_false_uppers(const fractal::Net& net, const GameState& s, int depth, SearchOptions o) {
  auto table = std::make_shared<TranspositionTable>(kSmallTable);
  o.deepen = false;
  DriverRun run;
  Search search(net, o, logging({}, &run.nodes), table);
  const fractal::OrderingValues ov = fractal::ordering_values(net);
  const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Root);
  TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(5000000));
  bool first = true;
  while (std::optional<GeneratedTurn> t = gen.next()) {
    if (first) {
      first = false;
      continue;
    }
    TableEntry e;
    e.value = -30000;
    e.bound = Bound::Upper;
    e.depth = 200;
    table->store(t->result.zobrist(), e);
  }
  run.out = search.run(s, depth);
  collect(run, search);
  return run;
}

}  // namespace

TEST(driver_pvs_re_searches_and_a_null_window_that_fails_high_then_low_stays_honest) {
  std::size_t high_then_low = 0;
  std::uint64_t researches = 0;
  for (const char* v : {"Very Small", "Small", "Focused - Just Pawns"}) {
    const GameState s = start_of(v);
    for (int net = 0; net < 2; ++net) {
      const DriverRun run = run_with_false_uppers(net_of(net), s, 2, driver_options(false));
      const std::string where = std::string(v) + ", false uppers, " + net_name(net);
      CHECK_EQ(run.out.result.value, reference(net).value(s, 2, 0));
      CHECK(run.out.result.proven);
      check_all(run.nodes, net, where);
      researches += run.out.counters.pvs_researches;
      // A root child searched twice: the null window (cut, failing high), then the full window,
      // whose worth is at most the a it was searched against.
      const std::vector<std::size_t> kids = children_of(run.nodes, run.nodes.size() - 1);
      for (std::size_t k = 1; k < kids.size(); ++k) {
        const NodeReport& a = run.nodes[kids[k - 1]].rep;
        const NodeReport& b = run.nodes[kids[k]].rep;
        if (!same_position(run.nodes[kids[k - 1]].state, run.nodes[kids[k]].state)) continue;
        CHECK(!b.pv || a.beta - a.alpha == 1);
        if (a.end == NodeEnd::TableCut && -b.result.value <= -b.beta) ++high_then_low;
      }
    }
  }
  std::printf("  PVS: %llu re-searches; %zu null windows that failed high and whose re-search failed low\n", static_cast<unsigned long long>(researches),
              high_then_low);
  CHECK(researches > 0);
  CHECK(high_then_low > 0);
}

TEST(driver_table_an_upper_bound_above_alpha_and_a_lower_bound_below_beta_do_not_cut) {
  // Planted at every child of the root but the first, entries that are true of any position and
  // must not cut a null window: UPPER at +30,000 (above its alpha) and LOWER at -30,000 (below its
  // beta). Taken as cuts they would make each of those turns look worse than the first, or better
  // than every other, and the root's value would no longer be the reference's.
  std::size_t compared = 0;
  for (const char* v : {"Very Small", "Small", "Focused - Just Pawns", "Focused - Just Kings"}) {
    const GameState s = start_of(v);
    for (int net = 0; net < 2; ++net) {
      for (const Bound b : {Bound::Upper, Bound::Lower}) {
        auto table = std::make_shared<TranspositionTable>(kSmallTable);
        SearchOptions o = driver_options(false);
        o.deepen = false;
        DriverRun run;
        Search search(net_of(net), o, logging({}, &run.nodes), table);
        const Neutral neutral;
        TurnGenerator gen(s, neutral, TurnUnit::Successors);
        while (std::optional<GeneratedTurn> t = gen.next()) {
          TableEntry e;
          e.value = b == Bound::Upper ? 30000 : -30000;
          e.bound = b;
          e.depth = 200;
          table->store(t->result.zobrist(), e);
        }
        run.out = search.run(s, 2);
        const std::string where = std::string(v) + (b == Bound::Upper ? ", uppers above alpha, " : ", lowers below beta, ") + net_name(net);
        if (run.out.result.value != reference(net).value(s, 2, 0)) fail(where + ": the value moved");
        CHECK_EQ(run.out.counters.table_cuts, std::uint64_t{0});
        // The planted entries were met where they could have cut: probed at a child searched
        // with a null window, which is no PV node.
        CHECK(run.out.counters.table_hits > 0);
        if (std::none_of(run.nodes.begin(), run.nodes.end(), [](const NodeLog& n) { return n.rep.ply == 1 && n.rep.table_hit && !n.rep.pv; })) {
          fail(where + ": no planted entry was probed at a node that could cut");
        }
        check_all(run.nodes, net, where);
        ++compared;
      }
    }
  }
  std::printf("  bounds that must not cut: %zu searches, every value the reference's, no cut\n", compared);
}

TEST(driver_pvs_the_node_limit_inside_a_re_search_takes_the_first_result) {
  std::size_t inside = 0;
  std::size_t runs = 0;
  const GameState s = start_of("Very Small");
  for (int net = 0; net < 2; ++net) {
    const std::uint64_t whole = run_with_false_uppers(net_of(net), s, 2, driver_options(false)).out.counters.nodes;
    for (std::uint64_t limit = 1; limit < whole; ++limit) {
      SearchOptions o = driver_options(false);
      o.node_limit = limit;
      const DriverRun run = run_with_false_uppers(net_of(net), s, 2, o);
      ++runs;
      const NodeReport& root = run.nodes.back().rep;
      check_all(run.nodes, net, "Very Small, false uppers, node limit " + std::to_string(limit));
      CHECK(run.out.stopped);
      CHECK(run.out.result.bound == Bound::Lower || run.out.result.bound == Bound::None);
      CHECK(!fractal::proves_loss(run.out.result));
      REQUIRE(run.out.turn.has_value());
      CHECK(replayed(s, *run.out.turn).has_value());
      if (root.research_cut) {
        ++inside;
        CHECK(root.end == NodeEnd::Aborted);
        CHECK(root.skipped);
        // The first result was taken: the root's best is the null window's worth (it failed
        // high, above every turn before it), not the re-search's that was cut short.
        const std::vector<std::size_t> kids = children_of(run.nodes, run.nodes.size() - 1);
        REQUIRE(kids.size() >= 2);
        const NodeLog& null_search = run.nodes[kids[kids.size() - 2]];
        const NodeLog& again = run.nodes[kids.back()];
        CHECK(same_position(null_search.state, again.state));
        CHECK_EQ(null_search.rep.beta - null_search.rep.alpha, 1);
        CHECK(again.rep.end == NodeEnd::Refused || again.rep.end == NodeEnd::Aborted);
        CHECK_EQ(root.best, -null_search.rep.result.value);
      }
    }
  }
  std::printf("  PVS under the node limit: %zu searches, %zu with the limit inside a root re-search\n", runs, inside);
  CHECK(inside > 0);
}

// ==== 6. Iterative deepening, and determinism under the node limit ===========================================

namespace {

struct SweepCase {
  std::string name;
  GameState state;
  int depth;
};

std::vector<SweepCase> sweep_cases() {
  return {
      {"tempting: no candidate", tempting_no_candidate(), 2},
      {"tempting: mated candidates", tempting_mated_candidates(), 2},
      {"Very Small, start", start_of("Very Small"), 3},
      {"mate in one", mate_in_one(), 2},
  };
}

// The node limit over every count below the whole search (at most `runs_each` of them, evenly
// spaced), limit on and off, with aspiration from depth 2 on a narrow window so that the limit
// can land inside an aspiration re-search.
void sweep_driver(std::size_t runs_each, bool both_nets) {
  std::size_t runs = 0;
  std::size_t interrupted = 0;
  std::size_t in_hint = 0;
  std::size_t in_research = 0;
  std::size_t in_aspiration = 0;
  Tally tally;
  const std::vector<SweepCase> cases = sweep_cases();
  for (std::size_t c = 0; c < cases.size(); ++c) {
    const SweepCase& k = cases[c];
    for (int net = 0; net < 2; ++net) {
      if (!both_nets && static_cast<std::size_t>(net) != c % 2) continue;
      for (const bool limit : {true, false}) {
        SearchOptions base = driver_options(limit);
        base.aspiration_depth = 2;
        base.aspiration_delta = 10;
        const std::uint64_t whole = run_driver(net_of(net), k.state, k.depth, base).out.counters.nodes;
        const int want = reference(net).value(k.state, k.depth, 0);
        const std::uint64_t stride = std::max<std::uint64_t>(1, whole / runs_each);
        for (std::uint64_t n = 1; n < whole; n += stride) {
          SearchOptions o = base;
          o.node_limit = n;
          const std::string where = k.name + ", " + net_name(net) + (limit ? ", limit on" : ", limit off") + ", node limit " + std::to_string(n);
          const DriverRun run = run_driver(net_of(net), k.state, k.depth, o);
          ++runs;
          const SearchOutcome& out = run.out;
          check_run(run, net, where, tally);
          if (!out.turn || !replayed(k.state, *out.turn)) fail(where + ": no legal turn");
          if (fractal::proves_loss(out.result) && (out.interrupted || out.depth == 0)) fail(where + ": a loss proven by a stopped search");
          if (out.result.proven && !claim_failure(out.result, reference(net).value(k.state, std::max(out.depth, 1), 0)).empty()) {
            fail(where + ": a refuted claim at the root");
          }
          if (fractal::proves_win(out.result) && want < out.result.value) fail(where + ": a refuted win");
          if (out.interrupted && (out.result.bound == Bound::Exact || out.result.bound == Bound::Upper)) fail(where + ": an interrupted result exact or upper");
          if (out.interrupted) {
            ++interrupted;
            CHECK(out.stopped);
            CHECK(!out.iterations.empty() && out.iterations.back().depth == out.depth && !out.iterations.back().complete);
            // The interrupted root held a best above its alpha.
            const NodeReport& root = run.nodes.back().rep;
            CHECK(root.ply == 0 && root.best > root.alpha);
          } else if (out.depth > 0) {
            CHECK(std::any_of(out.iterations.begin(), out.iterations.end(),
                              [&](const fractal::IterationReport& it) { return it.complete && it.depth == out.depth && it.result == out.result; }));
          }
          CHECK(out.counters.nodes <= n);
          CHECK(out.stopped);
          // What the limit cut short.
          bool hint = false;
          bool research = false;
          for (const NodeLog& x : run.nodes) {
            hint = hint || (x.rep.hint == HintUse::Replayed && x.rep.end == NodeEnd::Aborted && x.rep.searched == 0);
            research = research || x.rep.research_cut;
          }
          if (hint) ++in_hint;
          if (research) ++in_research;
          if (!out.iterations.empty() && !out.iterations.back().complete && out.iterations.back().researches > 0) ++in_aspiration;
          // Determinism (9.13): two new searches, and one search cleared between its runs.
          const DriverRun again = run_driver(net_of(net), k.state, k.depth, o);
          std::vector<NodeLog> log;
          Search kept(net_of(net), o, logging({}, &log));
          (void)run_on(kept, k.state, k.depth, log);
          kept.clear();
          const DriverRun cleared = run_on(kept, k.state, k.depth, log);
          if (!same_with_table(run, again) || !same_with_table(run, cleared)) fail(where + ": not the same twice");
        }
      }
    }
  }
  std::printf("  the driver under node limits: %zu partial searches, %zu interrupted outcomes; the limit fell inside a hint's search %zu times, "
              "a PVS re-search %zu, an aspiration re-search %zu; %zu claims held\n",
              runs, interrupted, in_hint, in_research, in_aspiration, tally.claims);
  CHECK(interrupted > 0);
  CHECK(in_hint > 0);
  CHECK(in_research > 0);
  CHECK(in_aspiration > 0);
}

}  // namespace

TEST(driver_deepening_under_node_limits_returns_legal_turns_and_honest_claims_the_same_every_time) { sweep_driver(25, false); }

TEST(long_driver_deepening_under_every_node_limit) { sweep_driver(std::numeric_limits<std::size_t>::max(), true); }

// ==== 7. Aspiration =======================================================================================

TEST(driver_aspiration_fails_low_and_high_and_still_equals_the_reference) {
  std::uint64_t lows = 0;
  std::uint64_t highs = 0;
  std::size_t compared = 0;
  struct Window {
    fractal::Value delta;
    int widenings;
  };
  for (const Window w : {Window{1, 4}, Window{5, 0}, Window{3, 1}, Window{fractal::kInfinity, 4}, Window{fractal::kInfinity - 1, 2}}) {
    for (const Pos& p : positions()) {
      if (depths_of(p).back() < 2) continue;
      for (int net = 0; net < 2; ++net) {
        const int depth = depths_of(p).back();
        SearchOptions o = driver_options(false);
        o.aspiration_depth = 2;
        o.aspiration_delta = w.delta;
        o.aspiration_widenings = w.widenings;
        const DriverRun run = run_driver(net_of(net), p.state, depth, o);
        const std::string where = p.name + ", delta " + std::to_string(w.delta) + ", widenings " + std::to_string(w.widenings);
        ++compared;
        CHECK_EQ(run.out.result.value, reference(net).value(p.state, depth, 0));
        CHECK(run.out.result.bound == Bound::Exact && run.out.result.proven);
        if (w.delta >= fractal::kInfinity - 1) {
          // At the clamp the window is the whole line, or one short of it: it cannot fail.
          CHECK_EQ(run.out.counters.aspiration_fail_lows + run.out.counters.aspiration_fail_highs, std::uint64_t{0});
        }
        lows += run.out.counters.aspiration_fail_lows;
        highs += run.out.counters.aspiration_fail_highs;
        check_all(run.nodes, net, where);
      }
    }
  }
  std::printf("  aspiration: %zu searches, %llu fail lows, %llu fail highs, every value the reference's\n", compared,
              static_cast<unsigned long long>(lows), static_cast<unsigned long long>(highs));
  CHECK(lows > 0);
  CHECK(highs > 0);
}

TEST(driver_aspiration_a_root_that_failed_low_never_gives_the_outcome_its_turn) {
  // Under node limits, every interrupted outcome comes from a root whose best was above its
  // alpha; a root that failed low and was then cut short gives the last complete iteration's.
  std::size_t interrupted_after_fail_low = 0;
  std::size_t runs = 0;
  for (const Pos& p : positions()) {
    if (depths_of(p).back() < 3) continue;
    SearchOptions o = driver_options(false);
    o.aspiration_depth = 2;
    o.aspiration_delta = 1;
    const DriverRun whole = run_driver(net1(), p.state, 3, o);
    if (whole.out.counters.aspiration_fail_lows == 0) continue;
    const std::uint64_t stride = std::max<std::uint64_t>(1, whole.out.counters.nodes / 30);
    for (std::uint64_t n = 1; n < whole.out.counters.nodes; n += stride) {
      SearchOptions l = o;
      l.node_limit = n;
      const DriverRun run = run_driver(net1(), p.state, 3, l);
      ++runs;
      const NodeReport& root = run.nodes.back().rep;
      if (run.out.interrupted) CHECK(root.best > root.alpha);
      if (!run.out.interrupted && root.ply == 0 && root.searched > 0 && root.best <= root.alpha && run.out.depth > 0) {
        ++interrupted_after_fail_low;
        CHECK(run.out.depth < run.out.iterations.back().depth);
      }
      REQUIRE(run.out.turn.has_value());
      CHECK(replayed(p.state, *run.out.turn).has_value());
    }
  }
  std::printf("  aspiration under node limits: %zu searches, %zu cut short in a root that had failed low (the last complete iteration taken)\n", runs,
              interrupted_after_fail_low);
  CHECK(interrupted_after_fail_low > 0);
}

namespace {

// The root reports of a run, in the order its root searches ended (a refused root has none).
std::vector<std::size_t> root_reports(const std::vector<NodeLog>& nodes) {
  std::vector<std::size_t> out;
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (nodes[i].rep.ply == 0 && nodes[i].rep.end != NodeEnd::Refused) out.push_back(i);
  }
  return out;
}

// The edge of a failed side's window after `fails` failures of that side (header comment, "The
// driver"): delta, then delta doubled at each failure, around the centre; open (the clamp)
// once the side has failed `widenings` times, and at the latest after its first failure.
fractal::Value side_edge(fractal::Value centre, fractal::Value delta, int widenings, int fails, int sign) {
  if (fails >= 1 && fails >= widenings) return sign * fractal::kInfinity;
  std::int64_t width = delta;
  for (int k = 0; k < fails; ++k) width = std::min<std::int64_t>(width * 2, fractal::kInfinity);
  const std::int64_t edge = std::clamp<std::int64_t>(centre + sign * width, -fractal::kInfinity, fractal::kInfinity);
  return static_cast<fractal::Value>(edge);
}

// The windows an aspirating iteration searches, given the last complete value `centre` and the
// iteration's full-width value `v`: a side whose edge the value is at or beyond fails, and the
// iteration is searched again with that side widened.
std::vector<std::pair<fractal::Value, fractal::Value>> windows_of(fractal::Value centre, fractal::Value v, fractal::Value delta, int widenings) {
  std::vector<std::pair<fractal::Value, fractal::Value>> out;
  int lows = 0;
  int highs = 0;
  while (true) {
    const fractal::Value lo = side_edge(centre, delta, widenings, lows, -1);
    const fractal::Value hi = side_edge(centre, delta, widenings, highs, 1);
    out.emplace_back(lo, hi);
    if (lo > -fractal::kInfinity && v <= lo) {
      ++lows;
    } else if (hi < fractal::kInfinity && v >= hi) {
      ++highs;
    } else {
      return out;
    }
  }
}

}  // namespace

TEST(driver_aspiration_widens_a_failed_side_on_its_schedule_doubling_then_opening) {
  // Limit off, so every iteration's value is the reference's: the windows each iteration must
  // search follow from the reference's values at its depth and the one before, and are held to
  // the root reports' windows, search by search.
  struct Schedule {
    fractal::Value delta;
    int widenings;
  };
  std::size_t windows = 0;
  std::size_t doubled = 0;  // a side searched a third time or more before it opened (2 or more widenings)
  std::size_t opened = 0;   // a side opened after its widenings (1 or more of them)
  for (const Schedule sc : {Schedule{1, 0}, Schedule{1, 2}, Schedule{2, 1}}) {
    for (const Pos& p : positions()) {
      if (depths_of(p).back() < 2) continue;
      for (int net = 0; net < 2; ++net) {
        const int depth = depths_of(p).back();
        SearchOptions o = driver_options(false);
        o.aspiration_depth = 2;
        o.aspiration_delta = sc.delta;
        o.aspiration_widenings = sc.widenings;
        const DriverRun run = run_driver(net_of(net), p.state, depth, o);
        const std::string where = p.name + ", " + net_name(net) + ", delta " + std::to_string(sc.delta) + ", widenings " + std::to_string(sc.widenings);
        const std::vector<std::size_t> roots = root_reports(run.nodes);
        std::size_t next = 0;
        for (const fractal::IterationReport& it : run.out.iterations) {
          std::vector<std::pair<fractal::Value, fractal::Value>> want{{-fractal::kInfinity, fractal::kInfinity}};
          if (it.depth >= 2) {
            const int centre = reference(net).value(p.state, it.depth - 1, 0);
            if (!fractal::is_mate_score(centre)) want = windows_of(centre, reference(net).value(p.state, it.depth, 0), sc.delta, sc.widenings);
          }
          if (static_cast<std::size_t>(it.researches) + 1 != want.size()) {
            fail(where + ", iteration " + std::to_string(it.depth) + ": " + std::to_string(it.researches) + " re-searches, the schedule " +
                 std::to_string(want.size() - 1));
            break;
          }
          for (std::size_t w = 0; w < want.size(); ++w, ++next) {
            if (next >= roots.size()) {
              fail(where + ": fewer root searches than the schedule's");
              break;
            }
            const NodeReport& r = run.nodes[roots[next]].rep;
            if (r.alpha != want[w].first || r.beta != want[w].second) {
              fail(where + ", iteration " + std::to_string(it.depth) + ", search " + std::to_string(w + 1) + ": window (" + std::to_string(r.alpha) + ", " +
                   std::to_string(r.beta) + "), the schedule's (" + std::to_string(want[w].first) + ", " + std::to_string(want[w].second) + ")");
            }
            ++windows;
          }
          if (want.size() >= 3 && sc.widenings >= 2) ++doubled;
          const auto& last = want.back();
          const bool side_opened = want.size() >= 2 && (last.first == -fractal::kInfinity || last.second == fractal::kInfinity);
          if (side_opened && sc.widenings >= 1) ++opened;
        }
        if (next != roots.size()) fail(where + ": more root searches than the schedule's");
      }
    }
  }
  std::printf("  the widening schedule: %zu root windows held to it; %zu iterations widened a side twice or more, %zu opened a side after its widenings\n",
              windows, doubled, opened);
  CHECK(doubled > 0);
  CHECK(opened > 0);
}

TEST(driver_aspiration_a_value_on_its_windows_edge_fails_there_and_a_root_at_its_alpha_gives_no_turn) {
  // The window's half-width is the distance between the reference's values at d - 1 and d, so
  // that iteration d's full-width value lies exactly on its window's edge: on lo when it fell,
  // on hi when it rose. A root whose value is on its alpha (or beta) has failed: it must be
  // searched again, and the iteration ends EXACT. Then the node limit is swept over the same
  // search: a root cut short whose best only reached its alpha never gives the outcome its turn.
  std::size_t lows = 0;
  std::size_t highs = 0;
  std::size_t runs = 0;
  std::size_t at_alpha = 0;
  for (const Pos& p : positions()) {
    for (int net = 0; net < 2; ++net) {
      for (const int d : depths_of(p)) {
        if (d < 2) continue;
        const int before = reference(net).value(p.state, d - 1, 0);
        const int v = reference(net).value(p.state, d, 0);
        if (fractal::is_mate_score(before) || fractal::is_mate_score(v) || before == v) continue;
        SearchOptions o = driver_options(false);
        o.aspiration_depth = d;
        o.aspiration_delta = before > v ? before - v : v - before;
        const DriverRun run = run_driver(net_of(net), p.state, d, o);
        const std::string where = p.name + ", " + net_name(net) + ", depth " + std::to_string(d) + ", value on the edge";
        CHECK_EQ(run.out.result.value, v);
        CHECK(run.out.result.bound == Bound::Exact && run.out.result.proven);
        // The first root search of iteration d returned exactly on its edge.
        const std::vector<std::size_t> roots = root_reports(run.nodes);
        std::size_t first = 0;
        for (const fractal::IterationReport& it : run.out.iterations) {
          if (it.depth == d) break;
          first += 1 + static_cast<std::size_t>(it.researches);
        }
        REQUIRE(first < roots.size());
        const NodeReport& edge = run.nodes[roots[first]].rep;
        CHECK_EQ(edge.result.value, v);
        if (v < before) {
          ++lows;
          CHECK_EQ(edge.alpha, v);
          CHECK(run.out.counters.aspiration_fail_lows >= 1);
        } else {
          ++highs;
          CHECK_EQ(edge.beta, v);
          CHECK(run.out.counters.aspiration_fail_highs >= 1);
        }
        const std::uint64_t whole = run.out.counters.nodes;
        const std::uint64_t stride = std::max<std::uint64_t>(1, whole / 8);
        for (std::uint64_t n = 1; n < whole; n += stride) {
          SearchOptions l = o;
          l.node_limit = n;
          const DriverRun cut = run_driver(net_of(net), p.state, d, l);
          ++runs;
          const NodeReport& root = cut.nodes.back().rep;
          REQUIRE(root.ply == 0);
          if (cut.out.interrupted && root.best <= root.alpha) fail(where + ", node limit " + std::to_string(n) + ": a root at its alpha gave the outcome its turn");
          if (cut.out.stopped && root.searched > 0 && root.best == root.alpha) ++at_alpha;
          REQUIRE(cut.out.turn.has_value());
          CHECK(replayed(p.state, *cut.out.turn).has_value());
        }
      }
    }
  }
  std::printf("  values on the window's edge: %zu on lo and %zu on hi, each failed and searched again; %zu searches under node limits, %zu cut short "
              "in a root whose best was its alpha (no turn taken from it)\n",
              lows, highs, runs, at_alpha);
  CHECK(lows > 0);
  CHECK(highs > 0);
  CHECK(at_alpha > 0);
}

TEST(driver_aspiration_options_out_of_range_are_refused) {
  const auto refused = [](const std::function<void(SearchOptions&)>& set) {
    SearchOptions o = driver_options(true);
    set(o);
    CHECK_THROWS_AS(Search(net1(), o), std::invalid_argument);
  };
  refused([](SearchOptions& o) { o.aspiration_delta = -1; });
  refused([](SearchOptions& o) { o.aspiration_delta = fractal::kInfinity + 1; });
  refused([](SearchOptions& o) { o.aspiration_depth = 0; });
  refused([](SearchOptions& o) { o.aspiration_widenings = -1; });
  SearchOptions edge = driver_options(true);
  edge.aspiration_delta = fractal::kInfinity;
  edge.aspiration_depth = 1;
  edge.aspiration_widenings = 0;
  CHECK_NOTHROW(Search(net1(), edge));
}

// ==== 8. A persistent table ====================================================================================

TEST(driver_a_persistent_table_plays_legal_turns_and_proves_only_true_mates) {
  std::uint64_t deeper = 0;
  std::size_t mates = 0;
  std::size_t by_reference = 0;
  std::size_t by_detector = 0;
  std::size_t turns = 0;
  const std::vector<std::pair<std::string, GameState>> games = {
      {"Very Small", start_of("Very Small")}, {"Focused - Just Kings", start_of("Focused - Just Kings")}, {"mate in one", mate_in_one()}};
  for (const auto& game : games) {
    const std::string& v = game.first;
    const GameState& start = game.second;
    for (int net = 0; net < 2; ++net) {
      const auto play = [&](std::optional<std::uint64_t> limit, std::vector<SearchOutcome>& outs) {
        SearchOptions o = driver_options(true);
        o.node_limit = limit;
        Search search(net_of(net), o);
        GameState s = start;
        for (int t = 0; t < 6; ++t) {
          const SearchOutcome out = search.run(s, 3);
          outs.push_back(out);
          const MateResult facts = detect_mate(s, Detector::Hypercuboid, SearchBudget::nodes(10000000));
          const std::string where = v + ", " + net_name(net) + ", turn " + std::to_string(t + 1);
          if (facts.verdict == Outcome::Ongoing && !out.turn) fail(where + ": no turn where one exists");
          if (!out.turn) break;
          const std::optional<GameState> next = replayed(s, *out.turn);
          if (!next) {
            fail(where + ": an illegal turn");
            break;
          }
          if (!limit) {
            deeper += out.counters.table_cuts_deeper;
            if (fractal::proves_win(out.result) || fractal::proves_loss(out.result)) {
              ++mates;
              const int d = fractal::mate_distance(out.result.value);
              if (tree_size(s, d + 1, 200000) <= 200000) {
                CHECK_EQ(claim_failure(out.result, reference(net).value(s, d + 1, 0)), std::string());
                ++by_reference;
              }
              // Always, and where the tree is too large for the reference the only check: the
              // line, d turns, replayed whole to a position the depth-first detector, under a
              // large budget, calls checkmate (distance 0: the root itself).
              if (out.line.size() != static_cast<std::size_t>(d)) {
                fail(where + ": a proven mate at distance " + std::to_string(d) + " with a line of " + std::to_string(out.line.size()) + " turns");
              } else {
                GameState g = s;
                bool whole = true;
                for (const std::vector<Move>& turn : out.line) {
                  const std::optional<GameState> after = replayed(g, turn);
                  if (!after) {
                    whole = false;
                    break;
                  }
                  g = *after;
                }
                if (!whole) {
                  fail(where + ": a proven mate whose line does not replay");
                } else if (detect_mate(g, Detector::Hypercuboid, SearchBudget::nodes(10000000)).verdict != Outcome::Checkmate) {
                  fail(where + ": a proven mate whose line does not end in checkmate");
                } else {
                  ++by_detector;
                }
              }
            }
          }
          ++turns;
          s = *next;
        }
      };
      std::vector<SearchOutcome> first;
      std::vector<SearchOutcome> second;
      play(std::nullopt, first);
      play(std::nullopt, second);
      REQUIRE_EQ(first.size(), second.size());
      for (std::size_t i = 0; i < first.size(); ++i) {
        if (!same(first[i], second[i])) fail(v + ": a new search played the sequence otherwise at turn " + std::to_string(i + 1));
      }
      for (const std::uint64_t limit : {std::uint64_t{1}, std::uint64_t{3}, std::uint64_t{10}, std::uint64_t{40}, std::uint64_t{150}}) {
        std::vector<SearchOutcome> limited;
        play(limit, limited);
      }
    }
  }
  std::printf("  a persistent table: %zu turns played and checked, %zu proven mates, %zu held to the reference and %zu replayed to a checkmate by the "
              "detector, %llu deeper cuts (expected with a table kept)\n",
              turns, mates, by_reference, by_detector, static_cast<unsigned long long>(deeper));
  CHECK(turns > 0);
  CHECK(mates > 0);
  CHECK_EQ(by_detector, mates);
}

TEST(driver_a_deeper_cut_is_counted_and_its_claim_is_of_the_entrys_depth) {
  // A search to depth 3 and then one to depth 2 on the same table: the second's nodes one turn
  // down are asked at depth 1 and find entries of depth 2. Each such cut is counted, and its claim
  // is held to the reference at the entry's depth (search.hpp, "The table").
  std::uint64_t deeper = 0;
  std::size_t claims = 0;
  for (const char* v : {"Very Small", "Small", "Focused - Just Pawns", "Focused - Just Kings"}) {
    for (int net = 0; net < 2; ++net) {
      std::vector<NodeLog> log;
      Search search(net_of(net), driver_options(true), logging({}, &log));
      (void)run_on(search, start_of(v), 3, log);
      const DriverRun run = run_on(search, start_of(v), 2, log);
      std::uint64_t seen = 0;
      for (const NodeLog& n : run.nodes) {
        if (n.rep.end == NodeEnd::TableCut && n.rep.claim_depth > n.rep.depth && n.rep.claim_depth < fractal::kMaxPly) {
          ++seen;
          CHECK_EQ(n.rep.claim_depth, n.rep.entry_depth);
        }
      }
      CHECK_EQ(seen, run.out.counters.table_cuts_deeper);
      deeper += seen;
      claims += check_all(run.nodes, net, std::string(v) + ", depth 2 after depth 3, " + net_name(net));
      // The claim at the root is still of the full-width value to at least its depth.
      CHECK(!run.out.result.proven || claim_failure(run.out.result, reference(net).value(start_of(v), 2, 0)).empty() ||
            claim_failure(run.out.result, reference(net).value(start_of(v), 3, 0)).empty());
    }
  }
  std::printf("  deeper cuts: %llu, each counted, %zu claims held at the depth they are of\n", static_cast<unsigned long long>(deeper), claims);
  CHECK(deeper > 0);
}

TEST(driver_each_run_advances_the_tables_generation_and_replaces_the_last_runs_deeper_entries) {
  // One search, two runs on its table. Between them, at every child of the root, a planted
  // LOWER at -30,000 of depth 200: true of any position, below every beta so it cuts nothing, and
  // deeper than anything the next run stores there. It is of the first run's generation, so the
  // second run's stores replace it, its bounds of every kind included (a deeper entry is kept
  // only against a store of its own generation).
  std::size_t replaced = 0;
  std::size_t runs = 0;
  for (const char* v : {"Very Small", "Small", "Focused - Just Pawns"}) {
    const GameState s = start_of(v);
    for (int net = 0; net < 2; ++net) {
      const std::string where = std::string(v) + ", " + net_name(net);
      auto table = std::make_shared<TranspositionTable>(kSmallTable);
      SearchOptions o = driver_options(false);
      o.deepen = false;
      std::vector<NodeLog> log;
      Search search(net_of(net), o, logging({}, &log), table);
      CHECK_EQ(int{table->generation()}, 0);
      (void)run_on(search, s, 2, log);
      CHECK_EQ(int{table->generation()}, 1);
      const Neutral neutral;
      TurnGenerator gen(s, neutral, TurnUnit::Successors);
      while (std::optional<GeneratedTurn> t = gen.next()) {
        TableEntry e;
        e.value = -30000;
        e.bound = Bound::Lower;
        e.depth = 200;
        table->store(t->result.zobrist(), e);
      }
      const DriverRun second = run_on(search, s, 2, log);
      ++runs;
      CHECK_EQ(int{table->generation()}, 2);
      std::set<std::uint64_t> stored;
      for (const NodeLog& n : second.nodes) {
        if (!n.rep.stored) continue;
        stored.insert(n.state.zobrist());
        if (n.rep.ply != 1) continue;
        if (n.rep.store_result == fractal::StoreResult::Kept) fail(where + ": a planted entry of the last run kept against this run's store");
        if (n.rep.stored->bound != Bound::Exact) ++replaced;
      }
      for (const auto& [key, e] : second.entries) {
        if (stored.count(key) != 0 && e.generation != 2) fail(where + ": an entry this run stored that is not of its generation");
        if (stored.count(key) != 0 && e.depth == 200) fail(where + ": a planted entry left where this run stored");
      }
      CHECK_EQ(second.out.result.value, reference(net).value(s, 2, 0));
      search.clear();
      CHECK_EQ(int{table->generation()}, 0);
    }
  }
  std::printf("  the generation: %zu second runs on one table, %zu of the last run's deeper entries replaced by a LOWER or UPPER bound\n", runs, replaced);
  CHECK(replaced > 0);
}

// ==== 9. Determinism ==============================================================================================

TEST(driver_is_deterministic_from_a_cleared_table_and_on_every_kernel_path) {
  std::vector<fractal::Path> paths;
  for (const fractal::Path p : {fractal::Path::Scalar, fractal::Path::Avx2, fractal::Path::Avx512, fractal::Path::Neon}) {
    if (fractal::supported(p)) paths.push_back(p);
  }
  std::size_t compared = 0;
  std::size_t k = 0;
  for (const Pos& p : positions()) {
    if (k++ % 3 != 0) continue;
    const int depth = depths_of(p).back();
    for (const std::optional<std::uint64_t> limit : {std::optional<std::uint64_t>(), std::optional<std::uint64_t>(37)}) {
      SearchOptions o = driver_options(true);
      o.node_limit = limit;
      const DriverRun first = run_driver(net1(), p.state, depth, o);
      // Again, on a search that has run before and was cleared.
      std::vector<NodeLog> log;
      Search again(net1(), o, logging({}, &log));
      (void)run_on(again, p.state, 1, log);
      again.clear();
      const DriverRun second = run_on(again, p.state, depth, log);
      if (!same_with_table(first, second)) fail(p.name + ": not the same twice");
      for (const fractal::Path path : paths) {
        SearchOptions op = o;
        op.evaluator.path = path;
        const DriverRun on_path = run_driver(net1(), p.state, depth, op);
        if (!same_with_table(first, on_path)) fail(p.name + ": differs on " + fractal::path_name(path));
        ++compared;
      }
    }
  }
  std::printf("  determinism: %zu searches compared across %zu kernel paths, the table's contents included\n", compared, paths.size());
}

// ==== 10. The calls it may make =====================================================================================

TEST(driver_asks_in_check_and_the_detector_only_where_it_may) {
  std::size_t checks = 0;
  std::size_t detections = 0;
  std::size_t cuts = 0;
  for (const Pos& p : positions()) {
    for (const std::uint64_t generator_nodes : {std::uint64_t{100000}, std::uint64_t{1}}) {
      CallLog calls;
      g_calls = &calls;
      SearchSeams seams;
      seams.in_check = &logged_in_check;
      seams.detect_mate = &logged_detect;
      SearchOptions o = driver_options(true);
      o.generator_nodes = generator_nodes;
      o.aspiration_depth = 2;
      o.aspiration_delta = 10;
      const DriverRun run = run_driver(boot(), p.state, std::min(3, depths_of(p).back()), o, seams);
      g_calls = nullptr;
      const std::string where = p.name + ", generator nodes " + std::to_string(generator_nodes);
      std::vector<const GameState*> no_turn;
      std::vector<const GameState*> stopped_empty;
      for (const NodeLog& n : run.nodes) {
        const bool exhausted_empty = n.rep.end == NodeEnd::Exhausted && n.rep.yielded == 0 && n.rep.searched == 0 && n.rep.depth > 0;
        const bool detector_proof = n.rep.detector && n.rep.verdict;
        if (exhausted_empty || detector_proof) no_turn.push_back(&n.state);
        if (n.rep.detector) stopped_empty.push_back(&n.state);
        if (n.rep.end == NodeEnd::TableCut || n.rep.end == NodeEnd::HintCut) {
          ++cuts;
          CHECK(!n.rep.detector && !n.rep.verdict);
        }
      }
      if (calls.checks.size() != no_turn.size()) {
        fail(where + ": " + std::to_string(calls.checks.size()) + " calls of in_check for " + std::to_string(no_turn.size()) + " nodes proven to have no turn");
      }
      for (const GameState& c : calls.checks) CHECK(std::any_of(no_turn.begin(), no_turn.end(), [&](const GameState* x) { return *x == c; }));
      for (const GameState& c : calls.detections) {
        CHECK(std::any_of(stopped_empty.begin(), stopped_empty.end(), [&](const GameState* x) { return *x == c; }));
      }
      CHECK_EQ(calls.detections.size(), static_cast<std::size_t>(run.out.counters.detector_calls));
      CHECK_EQ(calls.checks.size(), static_cast<std::size_t>(run.out.counters.checks_asked));
      checks += calls.checks.size();
      detections += calls.detections.size();
    }
  }
  std::printf("  rules calls on the driver: in_check %zu times, the detector %zu times, each where it may be; %zu table and hint cuts asked neither\n", checks,
              detections, cuts);
  CHECK(checks > 0);
  CHECK(detections > 0);
  CHECK(cuts > 0);
}

// ==== 11. Who may share a table ======================================================================================

TEST(driver_a_shared_table_serves_only_searches_of_one_net_and_one_set_of_value_shaping_options) {
  auto table = std::make_shared<TranspositionTable>(1024);
  const SearchOptions o = driver_options(true);
  Search a(net1(), o, {}, table);
  REQUIRE(table->tag().has_value());
  CHECK(*table->tag() == a.tag());
  CHECK_NOTHROW(Search(net1(), o, {}, table));
  CHECK_THROWS_AS(Search(boot(), o, {}, table), std::invalid_argument);
  SearchOptions other = o;
  other.candidate_limit = false;
  CHECK_THROWS_AS(Search(net1(), other, {}, table), std::invalid_argument);
  other = o;
  other.generator_nodes = o.generator_nodes + 1;
  CHECK_THROWS_AS(Search(net1(), other, {}, table), std::invalid_argument);
  other = o;
  other.generator_stored = o.generator_stored + 1;
  CHECK_THROWS_AS(Search(net1(), other, {}, table), std::invalid_argument);
  other = o;
  other.detector_nodes = o.detector_nodes + 1;
  CHECK_THROWS_AS(Search(net1(), other, {}, table), std::invalid_argument);
  other = o;
  other.detector_stored = o.detector_stored + 1;
  CHECK_THROWS_AS(Search(net1(), other, {}, table), std::invalid_argument);
  other = o;
  other.evaluator.scope = fractal::RelationScope::AttacksAlone;
  CHECK_THROWS_AS(Search(net1(), other, {}, table), std::invalid_argument);
  // Options that shape no value may differ: the node limit, the windows, the cache.
  other = o;
  other.node_limit = 5;
  other.aspiration_delta = 7;
  other.eval_cache = 64;
  CHECK_NOTHROW(Search(net1(), other, {}, table));
  CHECK_THROWS_AS(Search(net1(), o, {}, nullptr), std::invalid_argument);
  // clear() empties the table and binds it again to the search that cleared it.
  (void)a.run(start_of("Very Small"), 2);
  CHECK(table->occupied() > 0);
  a.clear();
  CHECK_EQ(table->occupied(), std::size_t{0});
  REQUIRE(table->tag().has_value());
  CHECK(*table->tag() == a.tag());
  // A search with no table, and one of its own, are bound to nothing.
  SearchOptions none = o;
  none.table_entries = 0;
  const Search bare(net1(), none);
  CHECK(bare.table() == nullptr);
}

// ==== 12. Plain is the base ==============================================================================================

TEST(driver_plain_is_the_base_search_and_counts_nothing_of_the_driver) {
  std::size_t compared = 0;
  for (const Pos& p : positions()) {
    for (int net = 0; net < 2; ++net) {
      for (const int depth : depths_of(p)) {
        const SearchOutcome plain = run_search(net_of(net), p.state, depth, small_options(false)).out;
        const SearchOutcome full = run_driver(net_of(net), p.state, depth, driver_options(false)).out;
        const std::string where = p.name + ", " + net_name(net) + ", depth " + std::to_string(depth);
        ++compared;
        if (plain.result.value != full.result.value) fail(where + ": plain and the driver differ");
        const fractal::SearchCounters& c = plain.counters;
        const std::uint64_t driver = c.table_probes + c.table_hits + c.table_cuts + c.table_cuts_deeper + c.table_stores + c.table_mates_unusable +
                                     c.hints_replayed + c.hints_failed + c.hint_cuts + c.hints_matched + c.hints_unmatched + c.hints_outside_candidates +
                                     c.hint_band_nodes + c.pvs_researches + c.iterations + c.aspiration_fail_lows + c.aspiration_fail_highs;
        if (driver != 0) fail(where + ": plain counted something of the driver");
        CHECK_EQ(plain.depth, plain.stopped ? plain.depth : depth);
        CHECK(!plain.interrupted);
      }
    }
  }
  std::printf("  plain and the driver: %zu comparisons, equal; plain counted nothing of the driver\n", compared);
  CHECK_EQ(compared, std::size_t{366});
}

// ==== 13. Pins ==================================================================================================

TEST(driver_pins_value_line_nodes_and_depth_at_depth_three) {
  // Recorded from this implementation on 4 December 2026 (not from any other): the full driver
  // with its default options but a cache of 256 entries, test net 1, depth 3, the limit on. The
  // base's six positions (tests/test_search_base.cpp keeps its own pins, under plain()).
  struct Pin {
    const char* name;
    int value;
    const char* line;
    std::uint64_t nodes;
    int depth;
  };
  const Pin pins[] = {
      {"Very Small, start", 989, "(0T1)Pb2(0T1)c3 / (0T1)Na4(0T1)c3 / (0T2)Bc1(0T2)b2", 144, 3},
      {"Small, start", 1062, "(0T1)Pb2(0T1)b3 / (0T1)Pc4(0T1)b3 / (0T2)Bc1(0T2)b2", 244, 3},
      {"Focused - Just Pawns, start", 662, "(0T1)Ka1(0T1)a2 / (0T1)Pc5(0T1)c4 / (0T2)Pe1(0T2)e2", 504, 3},
      {"Focused - Just Brawns, seed 511, turn 2", 747, "(0T2)Ka1(0T2)b1 / (0T2)Ke5(0T2)e4 / (0T3)Wb2(0T2)b3", 631, 3},
      {"mate in one", 32255, "(0T1)Qb1(0T1)b7", 92, 2},  // deepening ends at the proven win
      {"tempting: no candidate", 748, "(0T1)Qf3(0T1)h5 / (+1T2)Kb4(0T1)c3 / (0T2)Qh5(0T2)f3", 1604, 3},
  };
  for (const Pin& pin : pins) {
    const Pos* p = nullptr;
    for (const Pos& q : positions()) {
      if (q.name == pin.name) p = &q;
    }
    REQUIRE(p != nullptr);
    SearchOptions o;
    o.eval_cache = 256;
    o.quiescence_turns = 0;  // the driver's pins, without quiescence (driver_options)
    o.set_heuristics(false);  // ... and without the heuristics (G1c's fourth piece), which test_search_heuristics.cpp holds
    Search search(net1(), o);
    const SearchOutcome out = search.run(p->state, 3);
    const std::string line = line_text(out.line, p->state.multiverse().even());
    std::printf("  pin: %s: value %d, nodes %llu, depth %d, line %s\n", pin.name, out.result.value, static_cast<unsigned long long>(out.counters.nodes),
                out.depth, line.c_str());
    CHECK_EQ(out.result.value, pin.value);
    CHECK_EQ(line, std::string(pin.line));
    CHECK_EQ(out.counters.nodes, pin.nodes);
    CHECK_EQ(out.depth, pin.depth);
  }
}

// ==== 14. The stop predicate, and the node limit set between runs ===============================================

namespace {

// A predicate that answers true once it has answered false n - 1 times. The calls that answer
// false are the nodes entered less the first root, which is never polled (search.hpp, "The stop
// predicate"): at each poll the nodes entered are its false answers plus one, so it answers true
// exactly where a node limit of n refuses, and never otherwise.
std::function<bool()> stop_at(std::uint64_t n) {
  auto admitted = std::make_shared<std::uint64_t>(0);
  return [admitted, n]() {
    if (*admitted + 1 >= n) return true;
    ++*admitted;
    return false;
  };
}

// The rules of an outcome from a search that was stopped, whatever stopped it.
void check_stopped_outcome(const DriverRun& run, const GameState& root, const std::string& where) {
  const SearchOutcome& out = run.out;
  if (!out.turn || !replayed(root, *out.turn)) fail(where + ": no legal turn");
  const bool cut_short = out.stopped && (out.interrupted || out.depth == 0);
  if (cut_short && (out.result.bound == Bound::Exact || out.result.bound == Bound::Upper)) fail(where + ": a search cut short gave an exact or upper bound");
  if (cut_short && fractal::proves_loss(out.result)) fail(where + ": a loss proven by a search cut short");
  if (out.interrupted && (!out.stopped || run.nodes.back().rep.best <= run.nodes.back().rep.alpha)) fail(where + ": an interrupted outcome it may not give");
}

}  // namespace

TEST(driver_a_stop_predicate_stops_the_search_exactly_where_the_node_limit_does) {
  // For every count n over the node-limit sweep's positions (every n where the search is small,
  // else about 200 of them), a predicate that answers true from the n-th node on gives an
  // outcome equal in every field and counter, and a table equal word for word, to the node
  // limit n. A fault both stops share would pass that comparison, so each stopped search is
  // also held to every check of a driver's run and to the rules of a stopped outcome.
  std::size_t runs = 0;
  std::size_t stopped = 0;
  std::size_t interrupted = 0;
  std::size_t fallbacks = 0;
  Tally tally;
  const std::vector<SweepCase> cases = sweep_cases();
  for (std::size_t c = 0; c < cases.size(); ++c) {
    const SweepCase& k = cases[c];
    const int net = static_cast<int>(c % 2);
    for (const bool limit : {true, false}) {
      SearchOptions base = driver_options(limit);
      base.aspiration_depth = 2;
      base.aspiration_delta = 10;
      const std::uint64_t whole = run_driver(net_of(net), k.state, k.depth, base).out.counters.nodes;
      const std::uint64_t stride = whole <= 400 ? 1 : whole / 200;
      for (std::uint64_t n = 1; n <= whole; n += stride) {
        const std::string where = k.name + ", " + net_name(net) + (limit ? ", limit on" : ", limit off") + ", stop at " + std::to_string(n);
        SearchSeams seams;
        seams.should_stop = stop_at(n);
        const DriverRun by_predicate = run_driver(net_of(net), k.state, k.depth, base, seams);
        SearchOptions o = base;
        o.node_limit = n;
        const DriverRun by_limit = run_driver(net_of(net), k.state, k.depth, o);
        ++runs;
        if (!same_with_table(by_predicate, by_limit) || by_predicate.nodes.size() != by_limit.nodes.size()) {
          fail(where + ": the predicate and the node limit differ");
        }
        check_run(by_predicate, net, where, tally);
        if (by_predicate.out.stopped) {
          ++stopped;
          if (by_predicate.out.interrupted) ++interrupted;
          if (by_predicate.out.depth == 0) ++fallbacks;
          check_stopped_outcome(by_predicate, k.state, where);
        }
      }
    }
  }
  std::printf("  the stop predicate: %zu searches each equal to the node limit's, %zu stopped (%zu interrupted outcomes, %zu fallbacks), %zu claims held\n",
              runs, stopped, interrupted, fallbacks, tally.claims);
  CHECK(stopped > 0);
  CHECK(interrupted > 0);
  CHECK(fallbacks > 0);
}

TEST(driver_a_stop_predicate_always_false_changes_nothing_and_one_true_at_once_returns_a_legal_fallback) {
  std::size_t unchanged = 0;
  std::size_t fallbacks = 0;
  std::size_t terminal = 0;
  std::size_t k = 0;
  for (const Pos& p : positions()) {
    const int depth = depths_of(p).back();
    if (k++ % 3 == 0) {
      // Always false: every counter and the table as without it; polled once a node entered, the
      // first root apart.
      for (const std::optional<std::uint64_t> limit : {std::optional<std::uint64_t>(), std::optional<std::uint64_t>(37)}) {
        SearchOptions o = driver_options(true);
        o.node_limit = limit;
        auto calls = std::make_shared<std::uint64_t>(0);
        SearchSeams seams;
        seams.should_stop = [calls]() {
          ++*calls;
          return false;
        };
        const DriverRun with = run_driver(net1(), p.state, depth, o, seams);
        const DriverRun without = run_driver(net1(), p.state, depth, o);
        if (!same_with_table(with, without)) fail(p.name + ": a predicate that is always false changed the search");
        CHECK_EQ(*calls, with.out.counters.nodes - 1);
        ++unchanged;
      }
    }
    // True at once: the root is entered, no node below it; the first piece's fallback turn.
    SearchSeams seams;
    seams.should_stop = []() { return true; };
    const DriverRun run = run_driver(net1(), p.state, depth, driver_options(true), seams);
    const DriverRun free = run_driver(net1(), p.state, depth, driver_options(true));
    SearchOptions one = driver_options(true);
    one.node_limit = 1;
    if (!same_with_table(run, run_driver(net1(), p.state, depth, one))) fail(p.name + ": true at once is not the node limit 1");
    CHECK_EQ(run.out.counters.nodes, std::uint64_t{1});
    if (!free.out.turn) {
      // No legal turn: the root's verdict needs no node below it.
      ++terminal;
      CHECK(!run.out.stopped);
      CHECK(run.out.result == free.out.result);
      continue;
    }
    ++fallbacks;
    CHECK(run.out.stopped);
    CHECK(!run.out.interrupted);
    CHECK_EQ(run.out.depth, 0);
    CHECK(run.out.result.bound == Bound::None && !run.out.result.proven);
    CHECK(run.out.turn_from == fractal::RootTurn::FirstPulled || run.out.turn_from == fractal::RootTurn::Witness);
    check_stopped_outcome(run, p.state, p.name + ", stopped at once");
  }
  std::printf("  the stop predicate: always false, %zu searches unchanged; true at once, %zu legal fallback turns proving nothing and %zu roots "
              "with no legal turn\n",
              unchanged, fallbacks, terminal);
  CHECK(unchanged > 0);
  CHECK(fallbacks > 0);
}

TEST(driver_set_node_limit_replaces_the_limit_for_later_runs) {
  // A search run once under one limit, cleared, given another: the same as a new search
  // made with that limit, outcome, counters and table.
  std::size_t compared = 0;
  const std::vector<SweepCase> cases = sweep_cases();
  for (std::size_t c = 0; c < cases.size(); ++c) {
    const SweepCase& k = cases[c];
    const int net = static_cast<int>(c % 2);
    SearchOptions base = driver_options(true);
    base.node_limit = 5;
    std::vector<NodeLog> log;
    Search kept(net_of(net), base, logging({}, &log));
    (void)run_on(kept, k.state, k.depth, log);
    SearchOptions open = base;
    open.node_limit.reset();
    const std::uint64_t whole = run_driver(net_of(net), k.state, k.depth, open).out.counters.nodes;
    for (const std::optional<std::uint64_t> n : {std::optional<std::uint64_t>(1), std::optional<std::uint64_t>(7), std::optional<std::uint64_t>(whole / 3),
                                                 std::optional<std::uint64_t>(whole - 1), std::optional<std::uint64_t>()}) {
      kept.clear();
      kept.set_node_limit(n);
      CHECK(kept.options().node_limit == n);
      const DriverRun a = run_on(kept, k.state, k.depth, log);
      SearchOptions o = base;
      o.node_limit = n;
      const DriverRun b = run_driver(net_of(net), k.state, k.depth, o);
      if (!same_with_table(a, b)) fail(k.name + ": set_node_limit(" + (n ? std::to_string(*n) : std::string("none")) + ") differs from a new search");
      ++compared;
    }
  }
  std::printf("  set_node_limit: %zu runs, each equal to a new search made with that limit\n", compared);
  CHECK_EQ(compared, std::size_t{20});
}

// ==== 15. The proof typing ======================================================================================

TEST(driver_proof_typing_a_mate_in_one_beside_optional_boards_is_proven_at_depths_three_and_four) {
  const GameState s = mate_in_one_beside_optional_boards();
  Tally tally;
  std::size_t lower = 0;
  for (const bool deepen : {true, false}) {
    for (int net = 0; net < 2; ++net) {
      for (const int depth : {3, 4}) {
        SearchOptions o = driver_options(true);
        o.deepen = deepen;
        const DriverRun run = run_driver(net_of(net), s, depth, o);
        const std::string where = std::string("mate in one beside optional boards, ") + net_name(net) + ", depth " + std::to_string(depth) +
                                  (deepen ? ", deepening" : ", one iteration");
        const SearchResult& r = run.out.result;
        if (!fractal::proves_win(r) || r.value != fractal::mating_at(1)) fail(where + ": the win is not proven");
        if (r.bound == Bound::Lower) ++lower;
        REQUIRE(!run.out.line.empty());
        CHECK(run.out.turn.has_value() && *run.out.turn == run.out.line.front());
        const std::optional<GameState> after = replayed(s, run.out.line.front());
        REQUIRE(after.has_value());
        CHECK(detect_mate(*after, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict == Outcome::Checkmate);
        // Deepening ends at the first iteration that proves the win; the mate shows at depth 2.
        if (deepen) CHECK_EQ(run.out.depth, 2);
        if (!deepen) CHECK_EQ(run.out.depth, depth);
        if (depth == 3 || deepen) {
          check_run(run, net, where, tally);
        } else {
          // Depth 4 in one iteration: every check of a run but the claims against the reference
          // (its full-width trees are large: the long case below holds them).
          check_run_without_claims(run, where, tally);
        }
      }
    }
  }
  std::printf("  a mate in one beside optional boards on the driver: %zu of 8 outcomes the lower half; %zu claims held\n", lower, tally.claims);
  CHECK(lower > 0);
}

TEST(long_driver_proof_typing_the_mate_in_one_beside_optional_boards_holds_to_the_reference_at_depth_four) {
  // The default case's depth-4 searches in one iteration, every claim from two turns down held to
  // the reference (the root's win is the mate itself, checked there; the claims above at depth 3
  // are the default case's, and the full-width trees of depth 3 below the root are too large).
  const GameState s = mate_in_one_beside_optional_boards();
  Tally tally;
  for (int net = 0; net < 2; ++net) {
    SearchOptions o = driver_options(true);
    o.deepen = false;
    const DriverRun run = run_driver(net_of(net), s, 4, o);
    const std::string where = std::string("mate in one beside optional boards, depth 4, one iteration, ") + net_name(net);
    CHECK(fractal::proves_win(run.out.result));
    check_run_without_claims(run, where, tally);
    tally.claims += check_nodes(run.nodes, net, where, 0, 2);
  }
  std::printf("  a mate in one beside optional boards at depth 4 on the driver: %zu claims held to the reference\n", tally.claims);
}

TEST(driver_proof_typing_a_root_that_proves_its_win_as_lower_ends_deepening_there) {
  // The mate in one, every child of the root that has a turn made to return an unproven
  // evaluation (the seams): from depth 2 the root's exact claim is not proven, and it keeps its
  // proven lower half. That iteration is complete (its root returned inside its window), its
  // outcome carries the mating turn and line, deepening ends there though depth 4 was asked, and
  // the root's entry holds the win, LOWER and proven.
  const GameState s = mate_in_one();
  auto unproven = std::make_shared<std::vector<GameState>>(successors_with_a_turn(s));
  REQUIRE(!unproven->empty());
  const SearchResult want{fractal::mating_at(1), Bound::Lower, true};
  Tally tally;
  for (const bool aspire : {false, true}) {
    for (int net = 0; net < 2; ++net) {
      SearchOptions o = driver_options(true);
      if (aspire) {
        o.aspiration_depth = 2;
        o.aspiration_delta = 10;
      }
      const std::string where = std::string("a root whose win is proven as lower, ") + net_name(net) + (aspire ? ", aspiration from depth 2" : "");
      const DriverRun run = run_driver(net_of(net), s, 4, o, unproven_at(unproven));
      const SearchOutcome& out = run.out;
      if (!(out.result == want)) fail(where + ": " + std::to_string(out.result.value) + " " + fractal::bound_name(out.result.bound));
      CHECK(fractal::proves_win(out.result));
      CHECK(!out.stopped && !out.interrupted);
      CHECK_EQ(out.depth, 2);
      REQUIRE(out.iterations.size() == 2);
      CHECK(out.iterations.back().complete);
      CHECK(out.iterations.back().result == want);
      CHECK(out.iterations.back().line == out.line);
      REQUIRE(out.line.size() == 1);
      CHECK_EQ(text_of(out.line.front(), false), std::string("(0T1)Qb1(0T1)b7"));
      CHECK(out.turn.has_value() && *out.turn == out.line.front());
      CHECK(out.turn_from == fractal::RootTurn::Best);
      if (aspire) CHECK(out.counters.aspiration_fail_highs > 0);
      // The root's last search, inside its window, not cut short.
      const NodeReport& root = run.nodes.back().rep;
      CHECK(root.ply == 0 && root.alpha < root.best && root.best < root.beta && !root.skipped);
      bool stored = false;
      for (const auto& [key, e] : run.entries) {
        if (key != s.zobrist()) continue;
        stored = true;
        CHECK(e.value == fractal::mating_at(1) && e.bound == Bound::Lower && e.proven && e.depth == 2);
      }
      CHECK(stored);
      check_run(run, net, where, tally);
    }
  }
  std::printf("  a root whose win is proven as lower: 4 searches, each ended at depth 2 with the mate; %zu claims held\n", tally.claims);
}

// ==== 16. The table's generation left to its owner, and the stop predicate at the root's retries ===============

TEST(driver_a_search_told_not_to_starts_no_new_generation_and_its_owner_does) {
  // The threads of one search share one table, whose generation is a plain byte: with
  // new_generation off, run() leaves it alone and the table's owner advances it. The search is
  // otherwise the same search: its value is the reference's.
  std::size_t runs = 0;
  for (const char* v : {"Very Small", "Small"}) {
    const GameState s = start_of(v);
    for (int net = 0; net < 2; ++net) {
      const std::string where = std::string(v) + ", " + net_name(net);
      auto table = std::make_shared<TranspositionTable>(kSmallTable);
      SearchOptions o = driver_options(false);
      o.new_generation = false;
      std::vector<NodeLog> log;
      Search search(net_of(net), o, logging({}, &log), table);
      CHECK_EQ(int{table->generation()}, 0);
      const DriverRun first = run_on(search, s, 2, log);
      CHECK_EQ(int{table->generation()}, 0);
      table->new_search();  // the owner, between two searches
      CHECK_EQ(int{table->generation()}, 1);
      const DriverRun second = run_on(search, s, 2, log);
      CHECK_EQ(int{table->generation()}, 1);
      for (const auto& [key, e] : second.entries) {
        if (e.generation > 1) fail(where + ": an entry of a generation the owner never started");
      }
      CHECK_EQ(first.out.result.value, reference(net).value(s, 2, 0));
      CHECK_EQ(second.out.result.value, reference(net).value(s, 2, 0));
      // The same search with the switch on advances it at each run, as every other case holds.
      SearchOptions on = driver_options(false);
      auto other = std::make_shared<TranspositionTable>(kSmallTable);
      std::vector<NodeLog> log2;
      Search usual(net_of(net), on, logging({}, &log2), other);
      (void)run_on(usual, s, 2, log2);
      CHECK_EQ(int{other->generation()}, 1);
      runs += 2;
    }
  }
  std::printf("  no new generation: %zu runs left their table's generation to its owner\n", runs);
  CHECK(runs > 0);
}

TEST(driver_the_stop_predicate_bounds_the_roots_detector_retries) {
  // A root whose generator stops having yielded nothing asks its detector again, the budgets
  // doubled each time, until a turn comes (the budget rule). The stop predicate is polled
  // before each retry: told to stop after j polls, the root has asked j + 1 times, the search
  // ends cut short with no turn, and nothing is proven. Not told to stop, it asks until the
  // witness comes, as the base does.
  const GameState s = start_of("Very Small");
  SearchOptions o = driver_options(true);
  o.generator_nodes = 1;
  o.detector_nodes = 1;
  o.deepen = false;
  std::vector<NodeLog> none;
  Search free_search(boot(), o, logging({}, &none));
  const fractal::SearchOutcome free_run = free_search.run(s, 2);
  REQUIRE(free_run.turn.has_value());
  CHECK(free_run.turn_from == fractal::RootTurn::Witness);
  // The root's own calls: one, and one more for every retry (the nodes below its witness ask
  // their own detectors once each). More than three, or the case exercises nothing.
  std::uint64_t below = 0;
  for (const NodeLog& n : none) {
    if (n.rep.ply > 0 && n.rep.detector) ++below;
  }
  REQUIRE(free_run.counters.detector_calls > below + 3);
  const std::uint64_t asked = free_run.counters.detector_calls - below;
  std::size_t stopped_runs = 0;
  for (std::uint64_t j = 0; j + 1 < asked && j < 6; ++j) {
    std::uint64_t polls = 0;
    fractal::SearchSeams seams;
    seams.should_stop = [&polls, j]() { return polls++ >= j; };
    Search search(boot(), o, seams);
    const fractal::SearchOutcome out = search.run(s, 2);
    const std::string where = "told to stop after " + std::to_string(j) + " polls";
    if (out.counters.detector_calls != j + 1) fail(where + ": the detector was asked " + std::to_string(out.counters.detector_calls) + " times");
    if (!out.stopped) fail(where + ": the search does not say it was stopped");
    if (out.turn.has_value()) fail(where + ": a turn, though the detector never gave one");
    if (out.turn_from != fractal::RootTurn::None) fail(where + ": a turn's source without a turn");
    if (out.result.proven || out.result.bound != Bound::None) fail(where + ": a claim from a search that found nothing");
    if (fractal::is_mate_score(out.result.value)) fail(where + ": a mate score");
    if (out.counters.nodes != 1) fail(where + ": a node below a root that found no turn");
    ++stopped_runs;
  }
  // A predicate that never says stop changes nothing.
  fractal::SearchSeams never;
  std::uint64_t calls = 0;
  never.should_stop = [&calls]() { ++calls; return false; };
  Search same(boot(), o, never);
  const fractal::SearchOutcome out = same.run(s, 2);
  CHECK(out.counters == free_run.counters);
  CHECK(out.turn == free_run.turn);
  CHECK(calls >= asked - 1);  // the retries' polls, and those of the nodes below the witness
  // The node limit is not polled there: reached at the root, it still lets the root ask until
  // its turn comes (a root always has a legal turn when one exists), and only then stops.
  SearchOptions limited = o;
  limited.node_limit = 1;
  Search bounded(boot(), limited);
  const fractal::SearchOutcome one = bounded.run(s, 2);
  CHECK_EQ(one.counters.detector_calls, asked);
  CHECK(one.stopped);
  REQUIRE(one.turn.has_value());
  CHECK(one.turn == free_run.turn);
  CHECK(one.turn_from == fractal::RootTurn::Witness);
  std::printf("  the root's retries: the root asked its detector %llu times unstopped; %zu searches stopped after 0 to %zu polls\n",
              static_cast<unsigned long long>(asked), stopped_runs, stopped_runs - 1);
  CHECK(stopped_runs >= 2);
}

// ==== 17. How often the root asks its detector again ================================================================

TEST(driver_the_roots_retries_are_an_option_and_running_out_of_them_finds_no_turn) {
  // The root of section 16's case: its generator stops having yielded nothing and its detector
  // needs several doublings before a witness comes. With r retries the root asks at most r + 1
  // times. Fewer than it takes: no turn, nothing proven, not marked stopped (no one stopped the
  // search: its budgets ran out), one node. As many as it takes, or more: the default's search.
  const GameState s = start_of("Very Small");
  SearchOptions o = driver_options(true);
  o.generator_nodes = 1;
  o.detector_nodes = 1;
  o.deepen = false;
  std::vector<NodeLog> log;
  Search usual(boot(), o, logging({}, &log));
  const fractal::SearchOutcome full = usual.run(s, 2);
  REQUIRE(full.turn.has_value());
  CHECK(full.turn_from == fractal::RootTurn::Witness);
  std::uint64_t below = 0;
  for (const NodeLog& n : log) {
    if (n.rep.ply > 0 && n.rep.detector) ++below;
  }
  REQUIRE(full.counters.detector_calls > below + 3);
  const std::uint64_t asked = full.counters.detector_calls - below;  // the root's own calls
  std::size_t ran_out = 0;
  std::size_t sufficed = 0;
  for (int r = 0; r <= fractal::kMaxRootDetectorRetries; ++r) {
    SearchOptions with = o;
    with.root_detector_retries = r;
    Search search(boot(), with);
    const fractal::SearchOutcome out = search.run(s, 2);
    const std::string where = std::to_string(r) + " retries";
    if (static_cast<std::uint64_t>(r) + 1 < asked) {
      if (out.counters.detector_calls != static_cast<std::uint64_t>(r) + 1) {
        fail(where + ": the detector was asked " + std::to_string(out.counters.detector_calls) + " times");
      }
      if (out.turn.has_value()) fail(where + ": a turn, though the detector never gave one");
      if (out.turn_from != fractal::RootTurn::None) fail(where + ": a turn's source without a turn");
      if (out.stopped) fail(where + ": marked stopped, though nothing stopped the search");
      if (out.result.proven || out.result.bound != Bound::None) fail(where + ": a claim from a root that found nothing");
      if (fractal::is_mate_score(out.result.value)) fail(where + ": a mate score");
      if (out.counters.nodes != 1) fail(where + ": a node below a root that found no turn");
      ++ran_out;
    } else {
      if (!(out.counters == full.counters)) fail(where + ": not the default's search, though the retries sufficed");
      if (out.turn != full.turn) fail(where + ": another turn than the default's");
      ++sufficed;
    }
  }
  std::printf("  the root's retries: the default's root asked %llu times; with fewer retries %zu roots found no turn, with enough %zu equalled it\n",
              static_cast<unsigned long long>(asked), ran_out, sufficed);
  CHECK(ran_out >= 3);
  CHECK(sufficed >= 3);
}

TEST(driver_the_roots_retries_change_nothing_where_no_root_asks_again_and_nothing_below_the_root) {
  // Where no root's detector is stopped, the option is never read: the same counters, value and
  // turn for 0, 4 and 40 retries. And below the root no node ever asks twice, whatever the option:
  // with tiny budgets everywhere, every node below the root that asked its detector is followed
  // by no second call (the calls are the root's own plus one a node below).
  std::size_t searches = 0;
  for (const char* v : {"Very Small", "Small"}) {
    const GameState s = start_of(v);
    for (int net = 0; net < 2; ++net) {
      const std::string where = std::string(v) + ", " + net_name(net);
      SearchOptions base = driver_options(true);
      Search usual(net_of(net), base);
      const fractal::SearchOutcome want = usual.run(s, 3);
      CHECK_EQ(want.counters.detector_calls, std::uint64_t{0});  // or the case exercises nothing
      for (const int r : {0, 4}) {
        SearchOptions with = base;
        with.root_detector_retries = r;
        Search search(net_of(net), with);
        const fractal::SearchOutcome out = search.run(s, 3);
        if (!(out.counters == want.counters)) fail(where + ": " + std::to_string(r) + " retries changed the counters");
        if (!(out.result == want.result) || out.turn != want.turn) fail(where + ": " + std::to_string(r) + " retries changed the outcome");
        ++searches;
      }
    }
  }
  // Below the root: one call a node, for every value of the option.
  const GameState s = start_of("Very Small");
  for (const int r : {0, 1, 4, fractal::kMaxRootDetectorRetries}) {
    SearchOptions o = driver_options(true);
    o.generator_nodes = 1;
    o.detector_nodes = 1;
    o.deepen = false;
    o.root_detector_retries = r;
    std::vector<NodeLog> log;
    Search search(boot(), o, logging({}, &log));
    const fractal::SearchOutcome out = search.run(s, 2);
    std::uint64_t below = 0;
    std::uint64_t root_asked = 0;
    for (const NodeLog& n : log) {
      if (!n.rep.detector) continue;
      if (n.rep.ply > 0) ++below;
      if (n.rep.ply == 0) ++root_asked;
    }
    CHECK_EQ(root_asked, std::uint64_t{1});  // one root, in one iteration
    if (out.counters.detector_calls > below + static_cast<std::uint64_t>(r) + 1) {
      fail(std::to_string(r) + " retries: " + std::to_string(out.counters.detector_calls) + " detector calls, more than the root's " +
           std::to_string(r + 1) + " and one for each of the " + std::to_string(below) + " nodes below it that asked");
    }
    ++searches;
  }
  std::printf("  the root's retries: %zu searches; none changed where no root asked again, and no node below a root asked twice\n", searches);
  CHECK(searches >= 12);
}

TEST(driver_the_roots_retries_are_range_checked_and_in_the_tables_tag) {
  for (const int bad : {-1, fractal::kMaxRootDetectorRetries + 1, 1000}) {
    SearchOptions o = driver_options(true);
    o.root_detector_retries = bad;
    CHECK_THROWS_AS(Search(boot(), o), std::invalid_argument);
  }
  for (const int good : {0, 1, fractal::kMaxRootDetectorRetries}) {
    SearchOptions o = driver_options(true);
    o.root_detector_retries = good;
    CHECK_NOTHROW(Search(boot(), o));
  }
  CHECK_EQ(SearchOptions{}.root_detector_retries, fractal::kMaxRootDetectorRetries);
  CHECK_EQ(SearchOptions::plain().root_detector_retries, fractal::kMaxRootDetectorRetries);
  // The tag: a table bound by a search of 40 retries refuses one of 4, and the other way.
  auto table = std::make_shared<TranspositionTable>(kSmallTable);
  SearchOptions forty = driver_options(true);
  SearchOptions four = forty;
  four.root_detector_retries = 4;
  Search first(boot(), forty, {}, table);
  CHECK_EQ(int{first.tag().root_detector_retries}, fractal::kMaxRootDetectorRetries);
  CHECK_THROWS_AS(Search(boot(), four, {}, table), std::invalid_argument);
  auto other = std::make_shared<TranspositionTable>(kSmallTable);
  Search second(boot(), four, {}, other);
  CHECK_EQ(int{second.tag().root_detector_retries}, 4);
  CHECK_THROWS_AS(Search(boot(), forty, {}, other), std::invalid_argument);
  std::printf("  the root's retries: 3 values refused, 3 accepted, the default 40 in plain() too; two tables each refused the other's search\n");
}


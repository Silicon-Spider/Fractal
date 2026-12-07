// tests/test_search_heuristics.cpp - the tests of the heuristics (include/fractal/search.hpp, "The
// depth a claim is of" and "The heuristics"; include/fractal/tt.hpp, TableTag::HeuristicsTag;
// docs/SPEC.md 5.3, 6.1 steps 3, 4, 6 and 8, 6.3; NT4, NA3, NA4; NM15).
//
// New code, written for Fractal from the spec's text and the design of G1c's fourth piece
// (docs/gates/G1c-heuristics.md). It reads the copied engine through its public headers and the
// search's shared test headers (tests/search_reference.hpp: the positions, the reference with Q at
// its horizon; tests/sanitiser_sample.hpp: the sample a sanitiser build takes); it implements no
// rule, and takes no position or test from any other implementation or engine. It starts no thread
// (std::thread, std::async and std::jthread occur neither here nor in the two headers).
//
// THE REFERENCE AND THE NODE CHECKS (the design's section 10, "HOW"). Every node report of a search
// is held by check_h_nodes: to the proof rules (as check_nodes and the quiescence suite's
// check_q_nodes hold them); to the depth rules of the heuristics - a node's SEARCHED depth is its own,
// one less at a node that reduced itself, the restored depth at a child that restored, the entry's at
// a table cut; its RESULT's depth is the depth asked, the restored depth, or the entry's; what it
// STORED carries the depth it searched (a verdict's kMaxPly apart), and its static evaluation only
// when it evaluated at step 3; the heuristics' own ends (ReverseFutility, NullCut) store nothing and
// return an unproven LOWER bound that is no mate score; a node evaluates at step 3 only where a
// switch that is on, or its parent's request to restore, reads it, and its check status is
// t5d::in_check's; and every proven claim to the reference with Q at its horizon (QReference): the
// returned result at the depth it is of (result_depth), and every proven entry the node stored,
// re-based as a probe re-bases it at the node's ply, at the depth it was stored at. HTally counts
// what was held, by kind, so that a case can assert that what it is about was reached.
//
// THE CASES (the design's numbers are its section 10's):
//  - the options: every switch off by default and in plain(); every number's default and range (the
//    design's section 8), each end accepted and each value past it refused;
//  - the tag: every switch and every number held by name; each set in turn, a table bound under the
//    defaults refuses the search, and a HeuristicsTag with any one field changed refuses the bind;
//  - section 1: as_shallower and the take rule over every bound, proven bit and kind of value (mate
//    scores at several distances, the clamps, a stalemate's 0, ordinary values), each against the
//    design's words restated here, and hand-written cases;
//  - every switch off is the quiescence piece's search, node for node: on the earlier pieces'
//    positions (positions()) at depth 2 (1 where the full-width tree is large), with quiescence 2 and
//    0, a digest of the outcome and every
//    counter that is not zero, recorded on 7 December 2026 from this implementation and shown equal,
//    position by position, to the same digest of the quiescence piece's search (9083146);
//  - the honesty sweep, the frame later commits add their configurations to (NM15 (b)): for each
//    configuration, every node of every search held by check_h_nodes, its device's counter required
//    to be above 0 summed over the positions (none in the first commit: every switch off), at least N
//    claims held (N printed), and the claims the reference passed over as too big counted;
//  - a table cut from an entry deeper than the node: of the entry's depth, searched and returned;
//  - determinism from a cleared Search: with and without a table, under the defaults and under every
//    switch on, a Search that has run other searches and was cleared gives the same outcome, every
//    counter and (with a table) the table's contents hash, as a new Search.
// THE SAMPLE UNDER A SANITISER: the sweeps over positions() go through sampled()
// (tests/sanitiser_sample.hpp), which in a sanitiser build takes every kSanitiserStride-th position
// and prints "n of m positions (a sanitiser build)"; every other build takes every position. Cases on
// built positions run whole. Every assertion that a kind was reached holds in every build.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "sanitiser_sample.hpp"
#include "search_reference.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "test_framework.hpp"

using namespace fractal_search_test;
using fractal::TableTag;
using fractal::TranspositionTable;
using fractal::Value;

namespace {

// ---- the options of a search here -----------------------------------------------------------------

// The search's defaults with a small table and cache, quiescence of `turns`, the candidate limit as
// asked. The heuristics' switches are the defaults'; a case sets them.
SearchOptions h_options(int turns, bool limit) {
  SearchOptions o;
  o.quiescence_turns = turns;
  o.candidate_limit = limit;
  o.eval_cache = 256;
  o.table_entries = std::size_t{1} << 12;
  return o;
}

RefQOptions ref_of(const SearchOptions& o) {
  RefQOptions r;
  r.turns = o.quiescence_turns;
  r.captures = o.quiescence_captures;
  r.exchange_test = o.exchange_test;
  r.scope = o.evaluator.scope;
  return r;
}

// The reference's budget of expansions for one claim (search_reference.hpp, QReference::limit).
constexpr std::uint64_t kHRefCap = 5000;

// ---- the node checks --------------------------------------------------------------------------------

struct HTally {
  std::size_t nodes = 0;
  std::size_t q_nodes = 0;
  std::size_t claims = 0;         // returned results held to the reference
  std::size_t stored_claims = 0;  // proven entries stored, held to the reference at their depth
  std::size_t too_big = 0;        // claims the reference's cap passed over
  std::size_t stores = 0;
  std::size_t evaluated = 0;      // nodes of depth >= 1 that evaluated at step 3
  std::size_t rfp_ends = 0;
  std::size_t null_cuts = 0;
  std::size_t iir = 0;
  std::size_t asked_reduced = 0;
  std::size_t restored = 0;
  std::size_t null_children = 0;
  std::size_t mate_threats = 0;
  std::size_t first_turn_cutoffs = 0;  // main-search nodes cut off by the first turn they searched

  void add(const HTally& t) {
    nodes += t.nodes;
    q_nodes += t.q_nodes;
    claims += t.claims;
    stored_claims += t.stored_claims;
    too_big += t.too_big;
    stores += t.stores;
    evaluated += t.evaluated;
    rfp_ends += t.rfp_ends;
    null_cuts += t.null_cuts;
    iir += t.iir;
    asked_reduced += t.asked_reduced;
    restored += t.restored;
    null_children += t.null_children;
    mate_threats += t.mate_threats;
    first_turn_cutoffs += t.first_turn_cutoffs;
  }
};

bool q_end_no_skip(NodeEnd e) {
  return e == NodeEnd::QLeaf || e == NodeEnd::StandPatCut || e == NodeEnd::NoCapture || e == NodeEnd::CaptureBandEnd || e == NodeEnd::CaptureCap;
}

// The reference's value of the node of `n` for a claim of `depth` (a q-node's own Q when depth is 0
// and the node has turns left, or for a mated verdict's kMaxPly; the node's own depth for a verdict's
// kMaxPly at a node of the main search).
int reference_at(QReference& ref, const NodeLog& n, int depth) {
  const NodeReport& r = n.rep;
  if (r.q >= 0) {
    if (depth >= 1 && depth < fractal::kMaxPly) return ref.value(n.state, depth, r.ply);
    return ref.q_value(n.state, r.q, r.ply);
  }
  return ref.value(n.state, depth >= fractal::kMaxPly ? r.depth : depth, r.ply);
}

// Every node report of a search, held to the rules (header comment). `claims_from`: the ply from
// which claims are held to the reference.
HTally check_h_nodes(const std::vector<NodeLog>& nodes, int net, const SearchOptions& o, const std::string& where, int claims_from = 0) {
  HTally tally;
  QReference& ref = qreference(net, ref_of(o));
  for (const NodeLog& n : nodes) {
    const NodeReport& r = n.rep;
    const SearchResult& res = r.result;
    ++tally.nodes;
    ref.unlimited();
    const auto fail = [&](const std::string& what) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               where + ", node at ply " + std::to_string(r.ply) + " depth " + std::to_string(r.depth) + " q " + std::to_string(r.q) + " (" +
                                   fractal::node_end_name(r.end) + "): " + what);
    };
    // ---- the proof rules ----
    if (res.bound == Bound::Exact && r.skipped) fail("exact after a skipped turn");
    if (r.skipped && res.bound != Bound::Lower && res.bound != Bound::None) fail("an upper or exact bound after a skipped turn");
    if ((r.end == NodeEnd::Refused || r.end == NodeEnd::Aborted || r.end == NodeEnd::Stopped || r.end == NodeEnd::Failed ||
         r.end == NodeEnd::CandidateLimit || r.end == NodeEnd::EvasionCap) &&
        !r.skipped && !r.verdict) {
      fail("pulling ended early without a skipped turn");
    }
    if (q_end_no_skip(r.end) && r.skipped) fail("an end that is part of Q marked as a skip");
    if (fractal::is_mate_score(res.value) && !res.proven) fail("an unproven mate score");
    if (res.bound == Bound::None && res.proven) fail("proven with no bound");
    if (r.skipped && fractal::proves_loss(res)) fail("a proven loss after a skipped turn");
    if (r.unproven_evaluation && (res.proven || res.bound != Bound::None)) fail("the fallback evaluation claimed something");
    if (r.searched > 0 && r.yielded == 0 && !r.witness && r.hint != fractal::HintUse::Replayed) fail("turns searched that no generator yielded");
    if (r.end == NodeEnd::CandidateLimit && fractal::is_mated_score(r.best)) fail("the candidate limit ended a node whose best is mated");

    // ---- the heuristics' own ends: an unproven cut, no store ----
    if (r.end == NodeEnd::ReverseFutility || r.end == NodeEnd::NullCut) {
      if (r.end == NodeEnd::ReverseFutility) ++tally.rfp_ends;
      if (r.end == NodeEnd::NullCut) ++tally.null_cuts;
      if (r.stored) fail("an unproven cut stored an entry");
      if (res.bound != Bound::Lower || res.proven) fail("an unproven cut that is not an unproven LOWER bound");
      if (fractal::is_mate_score(res.value)) fail("an unproven cut whose value is a mate score");
      if (r.searched != 0) fail("an unproven cut that searched a turn of its own");
      if (r.q >= 0 || r.ply == 0 || r.pv) fail("an unproven cut at a q-node, the root or a PV node");
    }

    // ---- the depths: searched, of the result, stored ----
    if (r.iir) ++tally.iir;
    if (r.asked_reduced) ++tally.asked_reduced;
    if (r.restored) ++tally.restored;
    if (r.null_child) ++tally.null_children;
    if (r.mate_threat) ++tally.mate_threats;
    if (r.q < 0 && r.searched == 1 && (r.end == NodeEnd::Cutoff || r.end == NodeEnd::HintCut)) ++tally.first_turn_cutoffs;
    if (r.q >= 0) {
      ++tally.q_nodes;
      const int want = r.table_cut ? r.claim_depth : 0;
      if (r.searched_depth != want || r.result_depth != want) fail("a q-node's searched or result depth is not 0 (or its entry's at a table cut)");
      if (r.iir || r.asked_reduced || r.restored || r.null_child || r.mate_threat || r.evaluated) fail("a q-node marked by a heuristic of the main search");
    } else if (r.end != NodeEnd::Refused) {
      if (r.table_cut) {
        if (r.searched_depth != r.claim_depth || r.result_depth != r.claim_depth) fail("a table cut whose depths are not its entry's");
        if (r.claim_depth < r.depth) fail("a table cut from an entry shallower than the node");
      } else {
        if (r.claim_depth != r.searched_depth) fail("a claim depth other than the depth searched");
        if (r.restored) {
          if (!r.asked_reduced || r.in_check != 1) fail("a restored node that was not asked, or not in check");
          if (r.result_depth <= r.depth) fail("a restored node whose result is not of more than the reduced depth");
        } else if (r.result_depth != r.depth) {
          fail("a result of " + std::to_string(r.result_depth) + " at a node asked for " + std::to_string(r.depth));
        }
        const int searched = r.iir ? r.result_depth - 1 : r.result_depth;
        if (r.searched_depth != searched) fail("searched at " + std::to_string(r.searched_depth) + ", not " + std::to_string(searched));
      }
      // Step 3: evaluated only where a switch that is on, or a request to restore, reads it; a
      // check status only where evaluated, and t5d::in_check's.
      if (r.evaluated) {
        ++tally.evaluated;
        if (!o.reverse_futility && !o.null_move && !r.asked_reduced) fail("evaluated at step 3 with no switch that reads it");
        if (r.ply == 0) fail("the root evaluated at step 3");
      }
      if (r.in_check != -1) {
        if (!r.evaluated) fail("a check status asked at a node that did not evaluate");
        if ((r.in_check == 1) != in_check(n.state)) fail("a check status other than in_check's");
        if (r.check_spared && !fractal::flag_covers_check(n.state, o.evaluator.scope)) fail("the flag spared a call where it does not cover check");
      } else if (r.check_spared) {
        fail("a spared check status with none recorded");
      }
    }
    if (r.stored) {
      ++tally.stores;
      if (r.end == NodeEnd::Aborted || r.end == NodeEnd::Refused || r.end == NodeEnd::TableCut) fail("a store from a node cut short or cut by the table");
      if (r.stored->depth == fractal::kMaxPly) {
        if (!r.verdict) fail("a store at kMaxPly that is no verdict");
      } else if (r.stored->depth != r.searched_depth) {
        fail("stored at depth " + std::to_string(r.stored->depth) + ", searched at " + std::to_string(r.searched_depth));
      }
      if (r.q < 0 && r.stored->depth != fractal::kMaxPly) {
        if (r.stored->static_eval.has_value() != r.evaluated) fail("a stored static evaluation where the node made none, or none where it did");
        if (r.stored->static_eval && *r.stored->static_eval != ref.evaluation(n.state)) fail("a stored static evaluation that is not the evaluation");
      }
    }

    // ---- the claims, held to the reference ----
    if (r.ply < claims_from) continue;
    const bool entry_proven = r.stored && r.stored->proven;
    if (!res.proven && !entry_proven) continue;
    // The reference's tree has proved too large for this search three times: the rest are counted.
    if (tally.too_big >= 3) {
      ++tally.too_big;
      continue;
    }
    try {
      ref.limit(kHRefCap);
      if (res.proven) {
        const std::string bad = claim_failure(res, reference_at(ref, n, r.result_depth));
        ++tally.claims;
        if (!bad.empty()) fail("a false claim at the depth of its result: " + bad);
      }
      if (entry_proven) {
        // Re-based as a probe at this ply re-bases it (an entry whose mate would lie past kMaxPly
        // gives no bound), and held at the depth it was stored at.
        const std::optional<Value> v = fractal::value_from_table(r.stored->value, r.ply);
        if (v) {
          const SearchResult as_stored{*v, r.stored->bound, true};
          const std::string bad = claim_failure(as_stored, reference_at(ref, n, r.stored->depth));
          ++tally.stored_claims;
          if (!bad.empty()) fail("a false stored claim at its depth " + std::to_string(r.stored->depth) + ": " + bad);
        }
      }
    } catch (const RefTooBig&) {
      ++tally.too_big;
    }
  }
  return tally;
}

// The root's turn replays whole, and a proven mate's line replays to a checkmate, its distance long.
void check_outcome(const SearchOutcome& out, const GameState& root, const std::string& where) {
  if (out.turn && !replayed(root, *out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": the root's turn does not replay whole");
  if (fractal::proves_win(out.result) || fractal::proves_loss(out.result)) {
    GameState g = root;
    for (const std::vector<Move>& t : out.line) {
      const std::optional<GameState> next = replayed(g, t);
      if (!next) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": a proven mate whose line does not replay");
        return;
      }
      g = *next;
    }
    const Neutral neutral;
    TurnGenerator gen(g, neutral, TurnUnit::Successors);
    if (gen.next() || !in_check(g)) t5d_test::record_failure(__FILE__, __LINE__, where + ": a proven mate whose line does not end in checkmate");
    if (static_cast<int>(out.line.size()) != fractal::mate_distance(out.result.value)) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": a proven mate whose line is not its distance long");
    }
  }
}

// The depths a position is searched at: 1, and 2 (up to `deepest`) while the full-width tree stays
// within kTreeCap.
std::vector<int> h_depths(const Pos& p, int deepest = 2) {
  std::vector<int> d{1};
  if (deepest >= 2 && tree_size(p.state, 2, kTreeCap) <= kTreeCap) d.push_back(2);
  return d;
}

// ---- the positions --------------------------------------------------------------------------------

// The positions of the honesty sweep: the earlier pieces' (positions()), and the mate in one beside
// optional boards. Later commits append the positions built for their devices AT THE END, so that the
// indices a sanitiser build's sample names stay where they are.
const std::vector<Pos>& h_positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out = positions();
    out.push_back({"a mate in one beside optional boards", mate_in_one_beside_optional_boards()});
    return out;
  }();
  return all;
}

// ---- a digest of a search, for "node for node" ---------------------------------------------------------

std::uint64_t fnv(std::uint64_t h, std::uint64_t v) {
  for (int k = 0; k < 8; ++k) {
    h ^= (v >> (8 * k)) & 0xFFu;
    h *= 0x100000001B3ull;
  }
  return h;
}
std::uint64_t fnv(std::uint64_t h, const std::string& text) {
  for (const char c : text) {
    h ^= static_cast<unsigned char>(c);
    h *= 0x100000001B3ull;
  }
  return fnv(h, text.size());
}
std::uint64_t as_word(int v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(v)); }

// The outcome (result, turn, line, where the turn came from, depth, flags, every iteration's report)
// and every counter the quiescence piece's search had, by name and value: named_counters' list up to
// and including q_stores_withheld, its last. The heuristics' counters come after it; the case holds
// them to zero with every switch off, but first_turn_cutoffs, which counts in every search.
std::uint64_t digest(const SearchOutcome& out, bool even) {
  std::uint64_t h = 0xCBF29CE484222325ull;
  const auto result = [&h](const SearchResult& r) {
    h = fnv(h, as_word(r.value));
    h = fnv(h, static_cast<std::uint64_t>(r.bound));
    h = fnv(h, r.proven ? 1u : 0u);
  };
  result(out.result);
  h = fnv(h, out.turn ? text_of(*out.turn, even) : std::string("-"));
  h = fnv(h, line_text(out.line, even));
  h = fnv(h, static_cast<std::uint64_t>(out.turn_from));
  h = fnv(h, as_word(out.depth));
  h = fnv(h, (out.stopped ? 1u : 0u) + (out.interrupted ? 2u : 0u));
  for (const fractal::IterationReport& it : out.iterations) {
    h = fnv(h, as_word(it.depth));
    result(it.result);
    h = fnv(h, it.nodes);
    h = fnv(h, as_word(it.researches));
    h = fnv(h, it.complete ? 1u : 0u);
    h = fnv(h, line_text(it.line, even));
  }
  for (const auto& [name, value] : fractal::named_counters(out.counters)) {
    h = fnv(h, std::string(name));
    h = fnv(h, value);
    if (std::string(name) == "q_stores_withheld") break;
  }
  return h;
}

}  // namespace

// ==== The options and the tag (the design's sections 7 and 8) =============================================

TEST(heuristics_options_every_switch_off_and_every_number_its_default_and_range) {
  // The switches: every one off by default in this piece's first commit, and in plain().
  const SearchOptions d;
  const SearchOptions p = SearchOptions::plain();
  struct Switch {
    const char* name;
    bool SearchOptions::*field;
  };
  const Switch switches[] = {{"history", &SearchOptions::history},       {"killers", &SearchOptions::killers},
                             {"reverse_futility", &SearchOptions::reverse_futility}, {"null_move", &SearchOptions::null_move},
                             {"iir", &SearchOptions::iir},               {"late_move_caps", &SearchOptions::late_move_caps},
                             {"lmr", &SearchOptions::lmr},               {"rank_pruning", &SearchOptions::rank_pruning}};
  // The defaults of the switches as this commit leaves them (each later commit turns its own on).
  const std::map<std::string, bool> default_on{{"history", false}, {"killers", false}, {"reverse_futility", false}, {"null_move", false},
                                               {"iir", false},     {"late_move_caps", false}, {"lmr", false}, {"rank_pruning", false}};
  for (const Switch& s : switches) {
    CHECK_EQ(d.*s.field, default_on.at(s.name));
    if (p.*s.field) t5d_test::record_failure(__FILE__, __LINE__, std::string("plain() has ") + s.name + " on");
    SearchOptions all;
    all.set_heuristics(true);
    if (!(all.*s.field)) t5d_test::record_failure(__FILE__, __LINE__, std::string("set_heuristics(true) leaves ") + s.name + " off");
    all.set_heuristics(false);
    if (all.*s.field) t5d_test::record_failure(__FILE__, __LINE__, std::string("set_heuristics(false) leaves ") + s.name + " on");
  }
  // The numbers: the design's section 8, its defaults and ranges, written out here.
  struct Number {
    const char* name;
    int SearchOptions::*field;  // null for an element of late_move_cap
    int element;                // late_move_cap's index, else -1
    int value;                  // the default
    int least;
    int most;
  };
  const int kMax = fractal::kMaxPly;
  const Number numbers[] = {
      {"history_max", &SearchOptions::history_max, -1, 16384, 1, 16384},
      {"killer_moves", &SearchOptions::killer_moves, -1, 4, 1, 8},
      {"rfp_depth", &SearchOptions::rfp_depth, -1, 4, 0, kMax},
      {"rfp_margin", &SearchOptions::rfp_margin, -1, 120, 0, fractal::kScoreClamp},
      {"null_min_depth", &SearchOptions::null_min_depth, -1, 3, 1, kMax},
      {"null_base", &SearchOptions::null_base, -1, 2, 0, kMax},
      {"null_divisor", &SearchOptions::null_divisor, -1, 4, 1, kMax},
      {"null_min_pieces", &SearchOptions::null_min_pieces, -1, 2, 0, 64},
      {"iir_min_depth", &SearchOptions::iir_min_depth, -1, 4, 2, kMax},
      {"late_move_cap", nullptr, 0, 20, 1, 1000000},
      {"late_move_cap", nullptr, 1, 32, 1, 1000000},
      {"late_move_cap", nullptr, 2, 44, 1, 1000000},
      {"late_move_cap", nullptr, 3, 56, 1, 1000000},
      {"late_move_cap_pv_factor", &SearchOptions::late_move_cap_pv_factor, -1, 4, 1, 1000},
      {"rank_after", &SearchOptions::rank_after, -1, 12, 0, 1000000},
      {"rank_base", &SearchOptions::rank_base, -1, 6, 0, 1000000},
      {"rank_min_moves", &SearchOptions::rank_min_moves, -1, 2, 1, 64},
      {"lmr_min_depth", &SearchOptions::lmr_min_depth, -1, 3, 3, kMax},
      {"lmr_after", &SearchOptions::lmr_after, -1, 4, 1, 1000000},
      {"lmr_deep_depth", &SearchOptions::lmr_deep_depth, -1, 6, 3, kMax},
      {"lmr_deep_after", &SearchOptions::lmr_deep_after, -1, 12, 1, 1000000},
      {"lmr_r", &SearchOptions::lmr_r, -1, 1, 0, kMax},
      {"lmr_deep_r", &SearchOptions::lmr_deep_r, -1, 2, 0, kMax},
      {"lmr_pv_less", &SearchOptions::lmr_pv_less, -1, 1, 0, kMax},
  };
  const auto field = [](SearchOptions& opts, const Number& num) -> int& {
    return num.field != nullptr ? opts.*num.field : opts.late_move_cap[static_cast<std::size_t>(num.element)];
  };
  std::size_t accepted = 0;
  std::size_t refused = 0;
  for (const Number& n : numbers) {
    SearchOptions o = d;
    CHECK_EQ(field(o, n), n.value);
    // The table in the header agrees with the design's (one row for late_move_cap's four).
    const auto row = std::find_if(std::begin(fractal::kHeuristicRanges), std::end(fractal::kHeuristicRanges),
                                  [&n](const fractal::HeuristicRange& x) { return std::string(x.name) == n.name; });
    REQUIRE(row != std::end(fractal::kHeuristicRanges));
    CHECK_EQ(row->least, n.least);
    CHECK_EQ(row->most, n.most);
    for (const int v : {n.least, n.most}) {
      SearchOptions ok = h_options(2, true);
      ok.table_entries = 0;
      field(ok, n) = v;
      CHECK_NOTHROW(Search(net1(), ok));
      ++accepted;
    }
    for (const int v : {n.least - 1, n.most + 1}) {
      SearchOptions bad = h_options(2, true);
      bad.table_entries = 0;
      field(bad, n) = v;
      CHECK_THROWS_AS(Search(net1(), bad), std::invalid_argument);
      ++refused;
    }
  }
  CHECK_EQ(std::size(fractal::kHeuristicRanges), std::size_t{21});
  // A negative margin, named (the design's fault list: "a negative rfp_margin accepted").
  SearchOptions negative = h_options(2, true);
  negative.table_entries = 0;
  negative.rfp_margin = -1;
  CHECK_THROWS_AS(Search(net1(), negative), std::invalid_argument);
  std::printf("  %zu switches off by default and in plain(); %zu numbers at their defaults; %zu ends accepted, %zu values past them refused\n",
              std::size(switches), std::size(numbers), accepted, refused);
  CHECK_EQ(accepted, std::size_t{48});
  CHECK_EQ(refused, std::size_t{48});
}

TEST(heuristics_the_tag_holds_every_switch_and_every_number_by_name) {
  // Through the search's own tag(): a table bound by a search under the defaults refuses a search
  // with any one switch or number of the heuristics changed (the design's section 7: no digest).
  using Change = std::function<void(SearchOptions&)>;
  const std::vector<std::pair<const char*, Change>> changes = {
      {"history", [](SearchOptions& x) { x.history = !x.history; }},
      {"killers", [](SearchOptions& x) { x.killers = !x.killers; }},
      {"reverse_futility", [](SearchOptions& x) { x.reverse_futility = !x.reverse_futility; }},
      {"null_move", [](SearchOptions& x) { x.null_move = !x.null_move; }},
      {"iir", [](SearchOptions& x) { x.iir = !x.iir; }},
      {"late_move_caps", [](SearchOptions& x) { x.late_move_caps = !x.late_move_caps; }},
      {"lmr", [](SearchOptions& x) { x.lmr = !x.lmr; }},
      {"rank_pruning", [](SearchOptions& x) { x.rank_pruning = !x.rank_pruning; }},
      {"history_max", [](SearchOptions& x) { x.history_max -= 1; }},
      {"killer_moves", [](SearchOptions& x) { x.killer_moves += 1; }},
      {"rfp_depth", [](SearchOptions& x) { x.rfp_depth += 1; }},
      {"rfp_margin", [](SearchOptions& x) { x.rfp_margin += 1; }},
      {"null_min_depth", [](SearchOptions& x) { x.null_min_depth += 1; }},
      {"null_base", [](SearchOptions& x) { x.null_base += 1; }},
      {"null_divisor", [](SearchOptions& x) { x.null_divisor += 1; }},
      {"null_min_pieces", [](SearchOptions& x) { x.null_min_pieces += 1; }},
      {"iir_min_depth", [](SearchOptions& x) { x.iir_min_depth += 1; }},
      {"late_move_cap[0]", [](SearchOptions& x) { x.late_move_cap[0] += 1; }},
      {"late_move_cap[1]", [](SearchOptions& x) { x.late_move_cap[1] += 1; }},
      {"late_move_cap[2]", [](SearchOptions& x) { x.late_move_cap[2] += 1; }},
      {"late_move_cap[3]", [](SearchOptions& x) { x.late_move_cap[3] += 1; }},
      {"late_move_cap_pv_factor", [](SearchOptions& x) { x.late_move_cap_pv_factor += 1; }},
      {"rank_after", [](SearchOptions& x) { x.rank_after += 1; }},
      {"rank_base", [](SearchOptions& x) { x.rank_base += 1; }},
      {"rank_min_moves", [](SearchOptions& x) { x.rank_min_moves += 1; }},
      {"lmr_min_depth", [](SearchOptions& x) { x.lmr_min_depth += 1; }},
      {"lmr_after", [](SearchOptions& x) { x.lmr_after += 1; }},
      {"lmr_deep_depth", [](SearchOptions& x) { x.lmr_deep_depth += 1; }},
      {"lmr_deep_after", [](SearchOptions& x) { x.lmr_deep_after += 1; }},
      {"lmr_r", [](SearchOptions& x) { x.lmr_r += 1; }},
      {"lmr_deep_r", [](SearchOptions& x) { x.lmr_deep_r += 1; }},
      {"lmr_pv_less", [](SearchOptions& x) { x.lmr_pv_less += 1; }},
  };
  SearchOptions base = h_options(2, true);
  base.table_entries = 0;
  auto table = std::make_shared<TranspositionTable>(64);
  Search first(net1(), base, {}, table);
  const TableTag bound = first.tag();
  CHECK(table->tag() == std::optional<TableTag>(bound));
  std::size_t refused = 0;
  std::vector<TableTag> seen{bound};
  for (const auto& [name, change] : changes) {
    SearchOptions o = base;
    change(o);
    Search alone(net1(), o);  // the changed options are themselves accepted
    const TableTag t = alone.tag();
    if (t == bound) t5d_test::record_failure(__FILE__, __LINE__, std::string(name) + ": the tag does not hold it");
    if (!(t.heuristics == bound.heuristics)) {
      // Only the heuristics' part changed.
      TableTag rest = t;
      rest.heuristics = bound.heuristics;
      if (!(rest == bound)) t5d_test::record_failure(__FILE__, __LINE__, std::string(name) + ": a field outside the heuristics' changed");
    } else {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(name) + ": not in the heuristics' part of the tag");
    }
    // Each change makes a tag of its own: no two fields share one.
    for (const TableTag& other : seen) {
      if (other == t) t5d_test::record_failure(__FILE__, __LINE__, std::string(name) + ": the same tag as another change");
    }
    seen.push_back(t);
    try {
      Search shared(net1(), o, {}, table);
      t5d_test::record_failure(__FILE__, __LINE__, std::string(name) + ": the bound table served a search with it changed");
    } catch (const std::invalid_argument&) {
      ++refused;
    }
  }
  CHECK_EQ(refused, changes.size());
  CHECK_EQ(changes.size(), std::size_t{32});
  // The same, a field of the tag itself at a time: the defaulted == compares each.
  using Field = std::function<void(TableTag::HeuristicsTag&)>;
  const std::vector<Field> fields = {
      [](TableTag::HeuristicsTag& x) { x.history = !x.history; },
      [](TableTag::HeuristicsTag& x) { x.killers = !x.killers; },
      [](TableTag::HeuristicsTag& x) { x.reverse_futility = !x.reverse_futility; },
      [](TableTag::HeuristicsTag& x) { x.null_move = !x.null_move; },
      [](TableTag::HeuristicsTag& x) { x.iir = !x.iir; },
      [](TableTag::HeuristicsTag& x) { x.late_move_caps = !x.late_move_caps; },
      [](TableTag::HeuristicsTag& x) { x.lmr = !x.lmr; },
      [](TableTag::HeuristicsTag& x) { x.rank_pruning = !x.rank_pruning; },
      [](TableTag::HeuristicsTag& x) { ++x.history_max; },
      [](TableTag::HeuristicsTag& x) { ++x.killer_moves; },
      [](TableTag::HeuristicsTag& x) { ++x.rfp_depth; },
      [](TableTag::HeuristicsTag& x) { ++x.rfp_margin; },
      [](TableTag::HeuristicsTag& x) { ++x.null_min_depth; },
      [](TableTag::HeuristicsTag& x) { ++x.null_base; },
      [](TableTag::HeuristicsTag& x) { ++x.null_divisor; },
      [](TableTag::HeuristicsTag& x) { ++x.null_min_pieces; },
      [](TableTag::HeuristicsTag& x) { ++x.iir_min_depth; },
      [](TableTag::HeuristicsTag& x) { ++x.late_move_cap[0]; },
      [](TableTag::HeuristicsTag& x) { ++x.late_move_cap[1]; },
      [](TableTag::HeuristicsTag& x) { ++x.late_move_cap[2]; },
      [](TableTag::HeuristicsTag& x) { ++x.late_move_cap[3]; },
      [](TableTag::HeuristicsTag& x) { ++x.late_move_cap_pv_factor; },
      [](TableTag::HeuristicsTag& x) { ++x.rank_after; },
      [](TableTag::HeuristicsTag& x) { ++x.rank_base; },
      [](TableTag::HeuristicsTag& x) { ++x.rank_min_moves; },
      [](TableTag::HeuristicsTag& x) { ++x.lmr_min_depth; },
      [](TableTag::HeuristicsTag& x) { ++x.lmr_after; },
      [](TableTag::HeuristicsTag& x) { ++x.lmr_deep_depth; },
      [](TableTag::HeuristicsTag& x) { ++x.lmr_deep_after; },
      [](TableTag::HeuristicsTag& x) { ++x.lmr_r; },
      [](TableTag::HeuristicsTag& x) { ++x.lmr_deep_r; },
      [](TableTag::HeuristicsTag& x) { ++x.lmr_pv_less; },
  };
  std::size_t bind_refused = 0;
  for (const Field& f : fields) {
    TableTag t = bound;
    f(t.heuristics);
    CHECK(!(t == bound));
    try {
      table->bind(t);
      t5d_test::record_failure(__FILE__, __LINE__, "a tag with one heuristics field changed was bound");
    } catch (const std::invalid_argument&) {
      ++bind_refused;
    }
  }
  CHECK_EQ(bind_refused, fields.size());
  CHECK_EQ(fields.size(), changes.size());
  CHECK(table->tag() == std::optional<TableTag>(bound));
  // The defaults, read back from the tag.
  const TableTag::HeuristicsTag& defaults = bound.heuristics;
  CHECK(!defaults.history && !defaults.killers && !defaults.reverse_futility && !defaults.null_move && !defaults.iir && !defaults.late_move_caps &&
        !defaults.lmr && !defaults.rank_pruning);
  CHECK_EQ(defaults.history_max, 16384);
  CHECK_EQ(defaults.rfp_margin, 120);
  CHECK(defaults.late_move_cap == (std::array<std::int32_t, 4>{20, 32, 44, 56}));
  CHECK_EQ(defaults.lmr_deep_after, 12);
  std::printf("  %zu switches and numbers each changed alone: the bound table refused %zu searches, and %zu tags with one field of the "
              "heuristics changed were refused\n",
              changes.size(), refused, bind_refused);
}

// ==== Section 1: the depth a claim is of ====================================================================

TEST(heuristics_as_shallower_and_the_take_rule_over_every_kind_of_result) {
  using fractal::as_shallower;
  using fractal::kMateLeast;
  using fractal::kScoreClamp;
  using fractal::mated_at;
  using fractal::mating_at;
  using fractal::taken_result;
  // The kinds of value: ordinary, the clamps and just inside them, a stalemate's 0, and mate scores
  // of both signs at the root, near it, and at the deepest ply.
  std::vector<Value> values{0, 1, -1, 37, -37, kScoreClamp, -kScoreClamp, kScoreClamp - 1, -(kScoreClamp - 1)};
  for (const int p : {0, 1, 2, 3, 7, fractal::kMaxPly - 1, fractal::kMaxPly}) {
    values.push_back(mating_at(p));
    values.push_back(mated_at(p));
  }
  const Bound bounds[] = {Bound::None, Bound::Lower, Bound::Upper, Bound::Exact};
  std::size_t checked = 0;
  std::size_t kept_win = 0;
  std::size_t kept_loss = 0;
  std::size_t clamped = 0;
  for (const Value v : values) {
    for (const Bound b : bounds) {
      for (const bool proven : {false, true}) {
        const SearchResult r{v, b, proven};
        const SearchResult got = as_shallower(r);
        // The design's words, restated: the win half (a mating score, LOWER or EXACT, proven) as
        // LOWER, proven; the loss half (a mated score, UPPER or EXACT, proven) as UPPER, proven;
        // anything else not proven, its bound kept, and a mate score then the clamp of its sign with
        // bound NONE.
        SearchResult want{v, b, false};
        const bool win = proven && v >= kMateLeast && (b == Bound::Lower || b == Bound::Exact);
        const bool loss = proven && v <= -kMateLeast && (b == Bound::Upper || b == Bound::Exact);
        if (win) {
          want = SearchResult{v, Bound::Lower, true};
          ++kept_win;
        } else if (loss) {
          want = SearchResult{v, Bound::Upper, true};
          ++kept_loss;
        } else if (v >= kMateLeast || v <= -kMateLeast) {
          want = SearchResult{v > 0 ? kScoreClamp : -kScoreClamp, Bound::None, false};
          ++clamped;
        }
        const std::string what = std::string(fractal::bound_name(b)) + " " + std::to_string(v) + (proven ? " proven" : " unproven");
        if (!(got == want)) {
          t5d_test::record_failure(__FILE__, __LINE__,
                                   what + ": as_shallower gave " + fractal::bound_name(got.bound) + " " + std::to_string(got.value) +
                                       (got.proven ? " proven" : " unproven"));
        }
        // What every typed result keeps: never an unproven mate score, never proven with no bound,
        // proven only where the input was, the same again when typed twice.
        if (fractal::is_mate_score(got.value) && !got.proven) t5d_test::record_failure(__FILE__, __LINE__, what + ": an unproven mate score");
        if (got.proven && got.bound == Bound::None) t5d_test::record_failure(__FILE__, __LINE__, what + ": proven with no bound");
        if (got.proven && !proven) t5d_test::record_failure(__FILE__, __LINE__, what + ": proven from an unproven result");
        if (!(as_shallower(got) == got)) t5d_test::record_failure(__FILE__, __LINE__, what + ": typed twice differs");
        // The take rule: the result itself at or above the depth needed, as_shallower below it.
        for (int result_depth = 0; result_depth <= 4; ++result_depth) {
          for (int needed = 0; needed <= 4; ++needed) {
            const SearchResult taken = taken_result(r, result_depth, needed);
            const SearchResult rule = result_depth >= needed ? r : want;
            if (!(taken == rule)) {
              t5d_test::record_failure(__FILE__, __LINE__,
                                       what + ": taken at result depth " + std::to_string(result_depth) + " for " + std::to_string(needed));
            }
          }
        }
        // A verdict's depth (kMaxPly) and a deeper entry's are full depth for any need.
        if (!(taken_result(r, fractal::kMaxPly, 7) == r)) t5d_test::record_failure(__FILE__, __LINE__, what + ": a verdict's depth typed shallower");
        ++checked;
      }
    }
  }
  // Hand-written cases, the review's among them (the design's section 1).
  const SearchResult exact_mate{mating_at(5), Bound::Exact, true};
  CHECK(as_shallower(exact_mate) == (SearchResult{mating_at(5), Bound::Lower, true}));
  const SearchResult exact_mated{mated_at(4), Bound::Exact, true};
  CHECK(as_shallower(exact_mated) == (SearchResult{mated_at(4), Bound::Upper, true}));
  // The distance halves: a mated LOWER and a mating UPPER are not proven, and an unproven score is no mate.
  CHECK(as_shallower(SearchResult{mated_at(5), Bound::Lower, true}) == (SearchResult{-kScoreClamp, Bound::None, false}));
  CHECK(as_shallower(SearchResult{mating_at(5), Bound::Upper, true}) == (SearchResult{kScoreClamp, Bound::None, false}));
  // A stalemate's verdict cannot be told from another 0: not proven.
  CHECK(as_shallower(SearchResult{0, Bound::Exact, true}) == (SearchResult{0, Bound::Exact, false}));
  CHECK(as_shallower(SearchResult{kScoreClamp, Bound::Lower, true}) == (SearchResult{kScoreClamp, Bound::Lower, false}));
  CHECK(as_shallower(SearchResult{-120, Bound::Upper, true}) == (SearchResult{-120, Bound::Upper, false}));
  CHECK(taken_result(exact_mate, 2, 3) == (SearchResult{mating_at(5), Bound::Lower, true}));
  CHECK(taken_result(exact_mate, 3, 3) == exact_mate);
  std::printf("  as_shallower and the take rule held on %zu results (%zu values x 4 bounds x proven or not), each at result depths 0 to 4 for "
              "needs 0 to 4: %zu kept as a win, %zu as a loss, %zu mate scores cleared to the clamp\n",
              checked, values.size(), kept_win, kept_loss, clamped);
  CHECK_EQ(checked, values.size() * 8);
  CHECK(kept_win > 0 && kept_loss > 0 && clamped > 0);
}

// ==== Every switch off: the quiescence piece's search, node for node ==========================================

namespace {

// The digest (above) of the search with every switch of the heuristics off, test net 1, the defaults
// with a cache of 256 entries and a table of 4,096, quiescence 2 and then 0, on each of positions(), in
// its order, at depth 2 where the position's full-width tree to depth 2 stays within kTreeCap nodes
// and at depth 1 elsewhere (h_depths). Recorded on 7 December 2026 from this implementation by running this case
// and copying the `digest:` lines it prints, and shown equal position by position to the same digest
// of the quiescence piece's search (9083146, docs/gates/G1c-heuristics.md, "The machinery"). It never
// moves: a switch off must leave the search as it was.
struct SwitchesOff {
  const char* name;
  std::uint64_t q2;
  std::uint64_t q0;
};
const SwitchesOff kSwitchesOff[] = {
    {"Very Small, start", 1979155543525760358ULL, 12285006818209300712ULL},
    {"Very Small - Open, start", 2889262515884628403ULL, 13193022491900056926ULL},
    {"Small, start", 9274211846468997359ULL, 10026255077930626270ULL},
    {"Focused - Just Kings, start", 10532014850469118768ULL, 18012559997598288840ULL},
    {"Focused - Just Pawns, start", 16661944420773751526ULL, 1410476002896481857ULL},
    {"Focused - Just Brawns, start", 11866353717131761652ULL, 10910174464717838719ULL},
    {"Very Small, seed 501, turn 1", 14800380537235419656ULL, 1269854074708678561ULL},
    {"Very Small, seed 501, turn 2", 7717690641278414571ULL, 8394018057836415576ULL},
    {"Very Small, seed 501, turn 3", 14462553497390865656ULL, 5556676766705491120ULL},
    {"Very Small, seed 501, turn 4", 18287509174289431680ULL, 11482227891968957314ULL},
    {"Very Small, seed 501, turn 5", 653560961012358934ULL, 3850444482989984692ULL},
    {"Very Small, seed 501, turn 6", 2608135378261866534ULL, 15791450273956938040ULL},
    {"Very Small, seed 502, turn 1", 2711609856264217522ULL, 11295271719627565418ULL},
    {"Very Small, seed 502, turn 2", 18360367405088836331ULL, 13240375862674672806ULL},
    {"Very Small, seed 502, turn 3", 14747152558691630388ULL, 15554444965938489199ULL},
    {"Very Small, seed 502, turn 4", 14617804263269688349ULL, 8481729378373089851ULL},
    {"Very Small, seed 502, turn 5", 2694639390225660613ULL, 3738219567307985299ULL},
    {"Very Small, seed 502, turn 6", 607506159615134628ULL, 3733396476453073212ULL},
    {"Very Small - Open, seed 503, turn 1", 17613917203984882643ULL, 17996186789530692639ULL},
    {"Very Small - Open, seed 503, turn 2", 12576783257690047838ULL, 10533164721499079922ULL},
    {"Very Small - Open, seed 503, turn 3", 13626870557912670394ULL, 1381431500261758626ULL},
    {"Very Small - Open, seed 503, turn 4", 947590933346082605ULL, 3120856754426875563ULL},
    {"Very Small - Open, seed 503, turn 5", 13270805056965395545ULL, 11369774067179723142ULL},
    {"Very Small - Open, seed 503, turn 6", 5700341412437919083ULL, 9495367529139831721ULL},
    {"Very Small - Open, seed 504, turn 1", 2748430073039538203ULL, 15818097360354437515ULL},
    {"Very Small - Open, seed 504, turn 2", 6460499522727546951ULL, 2752799842820308468ULL},
    {"Very Small - Open, seed 504, turn 3", 17467599503869231946ULL, 15829300680254427228ULL},
    {"Very Small - Open, seed 504, turn 4", 10798074855666822991ULL, 13355580533298285865ULL},
    {"Very Small - Open, seed 504, turn 5", 12988126064521097150ULL, 11437895143019961111ULL},
    {"Very Small - Open, seed 504, turn 6", 2638572306356164438ULL, 7780679170999570771ULL},
    {"Small, seed 505, turn 1", 15529997662481639953ULL, 14146692534300949480ULL},
    {"Small, seed 505, turn 2", 12733580454365477593ULL, 8255029220613514338ULL},
    {"Small, seed 505, turn 3", 15747151787139851534ULL, 12439180215311854333ULL},
    {"Small, seed 505, turn 4", 4351450043685742743ULL, 5211157096248907554ULL},
    {"Small, seed 505, turn 5", 6518125311533443054ULL, 8502769970423143025ULL},
    {"Small, seed 505, turn 6", 16864191216198140983ULL, 15579691979452626255ULL},
    {"Small, seed 506, turn 1", 647740486863869240ULL, 13194012250915106325ULL},
    {"Small, seed 506, turn 2", 3506821900091588042ULL, 5517008001556209558ULL},
    {"Small, seed 506, turn 3", 2065421968404598887ULL, 10233345120708536953ULL},
    {"Small, seed 506, turn 4", 6360292901006135799ULL, 6005682790583404125ULL},
    {"Small, seed 506, turn 5", 12713121304221327250ULL, 6113637625435424322ULL},
    {"Small, seed 506, turn 6", 14293408432246059738ULL, 13531593551985507023ULL},
    {"Focused - Just Kings, seed 507, turn 1", 15671387965081252081ULL, 16859014424588126796ULL},
    {"Focused - Just Kings, seed 507, turn 2", 6235174969900841294ULL, 12091812335281286707ULL},
    {"Focused - Just Kings, seed 507, turn 3", 10030952243454115881ULL, 4455754827789549459ULL},
    {"Focused - Just Kings, seed 507, turn 4", 7545948629566994498ULL, 7264072826230451229ULL},
    {"Focused - Just Kings, seed 507, turn 5", 2940108445975768536ULL, 2940108445975768536ULL},
    {"Focused - Just Kings, seed 508, turn 1", 15671387965081252081ULL, 16859014424588126796ULL},
    {"Focused - Just Kings, seed 508, turn 2", 6235174969900841294ULL, 12091812335281286707ULL},
    {"Focused - Just Kings, seed 508, turn 3", 5739660926959358599ULL, 2166833281093358866ULL},
    {"Focused - Just Kings, seed 508, turn 4", 14485651759960457069ULL, 3320554101923790486ULL},
    {"Focused - Just Kings, seed 508, turn 5", 17271087907918115664ULL, 7798580530306776858ULL},
    {"Focused - Just Kings, seed 508, turn 6", 17762328043082675663ULL, 9943563162491364079ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 13173289049285196539ULL, 17283517452140333011ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 8116755496249358879ULL, 2058459622120793164ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 53532071265213241ULL, 6588804912521907615ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 1952947053342939751ULL, 13616215214324196338ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 13929503814341614933ULL, 4236915586349924302ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 16324926768640112082ULL, 6925436399271171992ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 12850944101342546322ULL, 16579140257472428803ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 6874143595822672933ULL, 7447912698624253355ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 11544278711239166794ULL, 1328007901711504274ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 1393974030962679173ULL, 1915039706748616974ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 864653818987250014ULL, 15269665402299933931ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 13451944538573820731ULL, 7874533938999677606ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 13795327962322298138ULL, 4028298989910124835ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 504398862611712488ULL, 12048955751749857219ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 882817580086759643ULL, 14437317993185905290ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 18168781036613522350ULL, 4492118662914696214ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 17357391095735510857ULL, 16462146643568798917ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 15921067733170865214ULL, 11448967242477879638ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 9467809608204143734ULL, 3628633774179633084ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 8428641720546914356ULL, 14130054649065086953ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 3046573850181976165ULL, 6667372066079096283ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6247902430123842305ULL, 12897630279127514025ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 2940108445975768536ULL, 2940108445975768536ULL},
    {"hand-built checkmate", 18441492787297055712ULL, 18441492787297055712ULL},
    {"hand-built stalemate", 13827221791104007184ULL, 13827221791104007184ULL},
    {"mate in one", 1411924057582304759ULL, 344180981839331890ULL},
    {"tempting: no candidate", 2750418677463069106ULL, 10650760559722196507ULL},
    {"tempting: mated candidates", 5257693517849735007ULL, 4990465590275527854ULL},
    {"an optional board for each side", 891181673138473197ULL, 3841557158362514035ULL},
};

}  // namespace

TEST(heuristics_every_switch_off_is_the_quiescence_pieces_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kSwitchesOff), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t nodes = 0;
  std::uint64_t first_turn_cutoffs = 0;
  for (const Pos& p : sampled(list, "every switch off, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kSwitchesOff[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      SearchOptions o = h_options(k == 0 ? 2 : 0, true);
      o.set_heuristics(false);
      // Through the node hook, which observes and changes nothing.
      const Run run = run_search(net1(), at.state, h_depths(at).back(), o);
      const SearchOutcome& out = run.out;
      got[k] = digest(out, at.state.multiverse().even());
      nodes += out.counters.nodes;
      // first_turn_cutoffs, which counts in every search, is the nodes of the main search whose
      // reports show a cut-off by the first turn they searched.
      std::uint64_t seen = 0;
      for (const NodeLog& n : run.nodes) {
        if (n.rep.q < 0 && n.rep.searched == 1 && (n.rep.end == NodeEnd::Cutoff || n.rep.end == NodeEnd::HintCut)) ++seen;
      }
      if (seen != out.counters.first_turn_cutoffs) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": first_turn_cutoffs is not the reports'");
      first_turn_cutoffs += seen;
      // The heuristics' own counters: none counts with every switch off, but the first turn's cut-offs.
      bool after = false;
      for (const auto& [name, value] : fractal::named_counters(out.counters)) {
        if (after && value != 0 && std::string(name) != "first_turn_cutoffs") {
          t5d_test::record_failure(__FILE__, __LINE__, at.name + ": " + name + " counted with every switch off");
        }
        if (std::string(name) == "q_stores_withheld") after = true;
      }
      if (!after) t5d_test::record_failure(__FILE__, __LINE__, "named_counters: no q_stores_withheld");
    }
    std::printf("  digest: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(), static_cast<unsigned long long>(got[0]),
                static_cast<unsigned long long>(got[1]));
    if (got[0] != kSwitchesOff[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the quiescence piece's search");
    if (got[1] != kSwitchesOff[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the driver's search");
    ++compared;
  }
  std::printf("  %zu positions searched with every switch off under quiescence 2 and 0 (%llu nodes): each the recorded search's, node for node; "
              "%llu first-turn cut-offs, each a node's report's\n",
              compared, static_cast<unsigned long long>(nodes), static_cast<unsigned long long>(first_turn_cutoffs));
  CHECK(compared >= floor_of(82, 6));
  CHECK(first_turn_cutoffs > 0);
}

// ==== The honesty sweep (NM15 (b); the design's section 10) ==================================================

namespace {

// One configuration of the sweep: its name, the options it sets on h_options(turns, limit), whether it
// runs in the default case or only in the long one (quiescence 4 costs the reference most), the
// devices it switches on (each must fire: its counter above 0 summed over the positions), and the
// least number of claims it must hold where every position is taken.
struct SweepConfig {
  const char* name;
  int turns;
  bool limit;
  bool long_only;
  std::function<void(SearchOptions&)> set;
  std::vector<std::pair<const char*, std::function<std::uint64_t(const fractal::SearchCounters&)>>> fired;
  std::size_t least_claims;
};

// Later commits add their rows here (each device on alone, and all on, with the numbers far from their
// defaults: the design's section 10).
std::vector<SweepConfig> sweep_configs() {
  std::vector<SweepConfig> out;
  out.push_back({"every switch off, quiescence 2", 2, true, false, [](SearchOptions& x) { x.set_heuristics(false); }, {}, 2000});
  out.push_back({"every switch off, quiescence 0, limit off", 0, false, false, [](SearchOptions& x) { x.set_heuristics(false); }, {}, 2000});
  out.push_back({"every switch off, quiescence 4", 4, true, true, [](SearchOptions& x) { x.set_heuristics(false); }, {}, 2000});
  return out;
}

}  // namespace

namespace {

// The sweep over `sample` at depths up to `deepest`, every configuration of sweep_configs() (with
// `long_case`, the long-only ones too).
void honesty_sweep(const std::vector<Pos>& sample, int deepest, bool long_case) {
  std::size_t searches = 0;
  for (const SweepConfig& c : sweep_configs()) {
    if (c.long_only && !long_case) continue;
    HTally all;
    fractal::SearchCounters summed;
    std::vector<std::uint64_t> fired(c.fired.size(), 0);
    for (const Pos& p : sample) {
      for (const int depth : h_depths(p, deepest)) {
        SearchOptions o = h_options(c.turns, c.limit);
        c.set(o);
        const Run run = run_search(net1(), p.state, depth, o);
        const std::string where = p.name + ", depth " + std::to_string(depth) + ", " + c.name;
        check_outcome(run.out, p.state, where);
        all.add(check_h_nodes(run.nodes, 1, o, where));
        for (std::size_t k = 0; k < c.fired.size(); ++k) fired[k] += c.fired[k].second(run.out.counters);
        summed.inner_evaluations += run.out.counters.inner_evaluations;
        summed.first_turn_cutoffs += run.out.counters.first_turn_cutoffs;
        ++searches;
      }
    }
    drop_qreferences();  // one configuration's memo at a time
    std::printf("  %s: %zu nodes (%zu q-nodes), %zu claims and %zu stored claims held to the reference, %zu passed over as too big; "
                "%zu stores, %zu nodes evaluated at step 3, %zu first-turn cut-offs",
                c.name, all.nodes, all.q_nodes, all.claims, all.stored_claims, all.too_big, all.stores, all.evaluated, all.first_turn_cutoffs);
    for (std::size_t k = 0; k < c.fired.size(); ++k) std::printf("; %s %llu", c.fired[k].first, static_cast<unsigned long long>(fired[k]));
    std::printf("\n");
    for (std::size_t k = 0; k < c.fired.size(); ++k) {
      if (fired[k] == 0) t5d_test::record_failure(__FILE__, __LINE__, std::string(c.name) + ": " + c.fired[k].first + " never fired");
    }
    if (all.claims < (deepest >= 2 ? c.least_claims : floor_of(c.least_claims, c.least_claims / 10))) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(c.name) + ": too few claims held (" + std::to_string(all.claims) + ")");
    }
    CHECK(all.stores > 0);
    CHECK(all.stored_claims > 0);
    // The counter of first-turn cut-offs is the nodes whose reports show one (it counts in every search;
    // at depth 1 the root is the one node of the main search, so only a deeper sweep must see one).
    CHECK_EQ(summed.first_turn_cutoffs, static_cast<std::uint64_t>(all.first_turn_cutoffs));
    if (deepest >= 2) CHECK(all.first_turn_cutoffs > 0);
    if (c.fired.empty()) {
      // Every switch off: nothing of the heuristics happens.
      CHECK_EQ(summed.inner_evaluations, std::uint64_t{0});
      CHECK_EQ(all.evaluated + all.rfp_ends + all.null_cuts + all.iir + all.asked_reduced + all.restored + all.null_children + all.mate_threats,
               std::size_t{0});
    }
  }
  std::printf("  %zu searches in all\n", searches);
  CHECK(searches > 0);
}

}  // namespace

TEST(heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores) {
  // Depth 1, the configurations of the default case (depth 2 and quiescence 4 in the long case
  // below), a sanitiser build's sample.
  honesty_sweep(sampled(h_positions(), "the honesty sweep"), 1, false);
}

TEST(long_heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores_to_depth_two) {
  honesty_sweep(h_positions(), 2, true);
}

// ==== A table cut from a deeper entry (the design's section 6, "the depth a child's result is of") =============

TEST(heuristics_a_table_cut_from_a_deeper_entry_is_of_the_entrys_depth) {
  // One Search, its table kept: a search to depth 3, then one to depth 2 of the same position. The
  // second search's nodes cut on the first's deeper entries; each such cut reports the entry's depth
  // as the depth it searched at and as its result's (check_h_nodes holds both), so that a parent
  // that needs less takes the result whole, and every node of the second search is held as in the
  // sweep.
  const std::vector<Pos> cases = {{"Very Small, start", start_of("Very Small")}, {"mate in one", mate_in_one()}};
  HTally all;
  std::size_t deeper = 0;
  std::size_t searches = 0;
  for (const Pos& p : cases) {
    for (const int turns : {0, 2}) {
      SearchOptions o = h_options(turns, true);
      o.set_heuristics(false);
      std::vector<NodeLog> logged;
      bool keep = false;
      fractal::SearchSeams seams;
      seams.on_node = [&logged, &keep](const NodeReport& rep) {
        if (!keep) return;
        logged.push_back({*rep.state, rep});
        logged.back().rep.state = nullptr;
      };
      Search search(net1(), o, seams);
      (void)search.run(p.state, 3);
      keep = true;
      const SearchOutcome out = search.run(p.state, 2);
      const std::string where = p.name + ", quiescence " + std::to_string(turns) + ", depth 2 after depth 3";
      check_outcome(out, p.state, where);
      all.add(check_h_nodes(logged, 1, o, where));
      for (const NodeLog& n : logged) {
        if (n.rep.q < 0 && n.rep.table_cut && n.rep.claim_depth > n.rep.depth) ++deeper;
      }
      ++searches;
    }
  }
  std::printf("  %zu searches to depth 2 after depth 3, one table: %zu nodes, %zu cut by an entry deeper than the node (each of the entry's depth), "
              "%zu claims held to the reference\n",
              searches, all.nodes, deeper, all.claims);
  CHECK(deeper > 0);
  CHECK(all.claims > 0);
}

// ==== Determinism from a cleared Search (the design's section 10) ===========================================

TEST(heuristics_a_cleared_search_is_a_new_one_counter_for_counter_with_and_without_a_table) {
  // A Search that has searched other positions and was cleared gives, for the same search, the
  // outcome, every counter and (with a table) the table's contents hash of a new Search: under the
  // defaults and under every switch of the heuristics on, with a table and without one. (With a
  // switch's tables - history and killers - this is what clear() must empty.)
  const std::vector<Pos> cases = {{"Very Small, start", start_of("Very Small")},
                                  {"Small, start", start_of("Small")},
                                  {"mate in one", mate_in_one()},
                                  {"a mate in one beside optional boards", mate_in_one_beside_optional_boards()}};
  std::size_t compared = 0;
  std::uint64_t nodes = 0;
  for (const Pos& p : cases) {
    for (const bool all_on : {false, true}) {
      for (const std::size_t entries : {std::size_t{0}, std::size_t{1} << 12}) {
        SearchOptions o = h_options(2, true);
        o.table_entries = entries;
        if (all_on) o.set_heuristics(true);
        Search fresh(net1(), o);
        const SearchOutcome a = fresh.run(p.state, 2);
        nodes += a.counters.nodes;
        Search used(net1(), o);
        for (const Pos& other : cases) (void)used.run(other.state, 2);
        (void)used.run(p.state, 1);
        used.clear();
        const SearchOutcome b = used.run(p.state, 2);
        const std::string where = p.name + (all_on ? ", every switch on" : ", the defaults") + (entries ? ", a table" : ", no table");
        if (!same(a, b)) t5d_test::record_failure(__FILE__, __LINE__, where + ": a cleared search differs from a new one");
        if (entries > 0 && fresh.table()->contents_hash() != used.table()->contents_hash()) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": the table's contents differ");
        }
        if (entries == 0 && (used.table() != nullptr || fresh.table() != nullptr)) t5d_test::record_failure(__FILE__, __LINE__, where + ": a table");
        // And the same search twice from a cleared Search.
        used.clear();
        const SearchOutcome c = used.run(p.state, 2);
        if (!same(b, c)) t5d_test::record_failure(__FILE__, __LINE__, where + ": twice from a cleared search, not the same");
        ++compared;
      }
    }
  }
  std::printf("  %zu searches from a cleared Search, each equal to a new Search's (%llu nodes), outcome, every counter and the table's contents\n",
              compared, static_cast<unsigned long long>(nodes));
  CHECK_EQ(compared, cases.size() * 4);
}

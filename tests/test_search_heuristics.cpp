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
// re-based as a probe re-bases it at the node's ply, at the depth it was stored at. After the first
// review of the machinery (docs/gates/G1c-heuristics.md, "The first review closed"): a claim of the main
// search is always tried (only a search's q-node claims are passed over after three too big); the
// results a node typed by as_shallower (NodeReport::shallower_taken) equal what its children's reports
// show it took of less depth than it searched them for, and its turns taken equal the turns it
// searched; an IIR node returns as_shallower of what it stored; a node evaluates at step 3 only where
// a switch that is on reads it at its depth, never at a PV node or with a mate score in its window; a
// restored node's result is of exactly the depth its parent asked it to restore. HTally counts what
// was held, by kind, so that a case can assert that what it is about was reached.
//
// THE CASES (the design's numbers are its section 10's):
//  - the options: every switch on by default and off in plain(); every number's default and range (the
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
//    to be above 0 summed over the positions, at least N claims held and at least M of them claims of
//    nodes of the main search (both printed), and the claims the reference passed over as too big
//    counted; the default case runs every row not long_only to a depth where its device can fire (2,
//    over deep_positions(), for each device's rows and for every switch on: the first review's F1);
//  - a table cut from an entry deeper than the node: of the entry's depth, searched and returned;
//  - every switch on at depth three, the numbers far from and at their defaults: every node held, the
//    main search's claims from ply 2;
//  - determinism from a cleared Search: with and without a table, with every switch off, with history
//    on alone and with every switch on, a Search that has run other searches and was cleared gives the
//    same outcome, every
//    counter and (with a table) the table's contents hash, as a new Search;
//  - history (section 3): its arithmetic and its index exhaustively, the layout's limit, ranks and
//    bands, its model at every node, NM15 (a) with it, and its chain digest;
//  - killers (section 3): their slots by hand, their model at every node of every ply (recorded where
//    history is updated, at the node's ply, cleared at each run), in the bands and NM15 (a) cases, a cut-off
//    by a quiet turn of more sub-moves than killer_moves (the review of commits 2 and 3, H2), and the chain
//    digest of history and killers on together; NM15 (a)'s q-roots compared again with the evasion cap at its
//    default (H1).
//  - reverse futility (section 4): where it applies and its value, every condition at its edges; check_h_nodes
//    holds each cut to its depth, window, check status and value; the sweep's rows far from its defaults
//    and at them; the mate in two it prunes at the defender's node (the bootstrap net), its proof lost and no
//    claim false, and its edge (a node whose evaluation less the margin is beta - 1 does not cut); check_h_nodes
//    holds it wherever it applies too (the review of commits 4 and 5); and the chain digest of history, killers and
//    reverse futility on together.
//  - internal iterative reduction (section 5): where it applies, every condition at its edges; check_h_nodes
//    holds it only and always where it applies; the sweep's rows to depth 3 with deepening off; an IIR node's
//    entry at one less, proven as found, its result typed by as_shallower (iir_min_depth 2, and the default at
//    a root of depth 5), its unproven fallback stored at one less, history's b at d - 1 there (history's model); and
//    the chain digest with it on too.
//  - late-move caps (section 6): where they apply and how many, every condition at its edges; a depth-1 search
//    unchanged by them (the root is exempt: NM16's mates in one); check_h_nodes holds each node's quiet turns (read
//    from the turns it took), its cap, its stop and pass-overs; the sweep's rows with every cap 1; the mate guard
//    keeping a proven loss, the default caps reached on a wide position, the stop and pass-over with a band hint and
//    with the candidate limit off, a capture searched past the cap; and the chain digest with the caps on too.
//  - late-move reductions (section 6): where they apply and how deep, every condition at its edges; check_h_nodes
//    holds each reduced turn turn by turn (quiet, not the first, after lmr_after turns, not under the guard or the
//    mate threat, to the depth the rules give, asked to restore the unreduced depth, searched again at full depth
//    when its shallower result passed alpha) and counts the reductions from the children's reports; the sweep's rows
//    to depth 3 far from the defaults; children restored in check, turns searched again, results typed, nodes cut
//    short in a reduced turn under node limits, the defaults at a node of depth 3, the mate threat through the test
//    seam; and the chain digest with the reductions on too.
//  - board-rank pruning (section 6): a sub-move's rank held to a count of the test's own of its board's options
//    scored strictly higher (the scorer's record against a scorer that records what the generator asks); check_h_nodes
//    holds each turn skipped by rank (quiet, of rank_min_moves sub-moves or more, its ranks' sum at its bar, at a
//    node that is no PV node and not the root, past rank_after turns, not under the threat); the sweep's rows with
//    rank_after 0 and rank_base 0; skips, the guard's and the threat's withholdings, the defaults at depth 3; and the
//    chain digest of every device but the null move.
//  - the null move (section 4): where it applies, the depth of its search, its piece condition (pawns and brawns not
//    counted, royals counted, an inactive timeline's board not counted, an active board not in the present counted), its
//    rules (the defaults only) and its passed position, each at its edges; check_h_nodes holds every null search only
//    where it applies and wherever it applies (the switch, not the root nor a PV node nor a null child, its depth, no mate
//    score in its window, not in check, the evaluation at beta or above, the default rules, the piece condition), its
//    child (one, at ply + 1, to max(d - 1 - R, 0), with the window (-beta, -beta + 1), of the passed position), the cut
//    exactly where the child's worth reaches beta and of that worth (beta for a mate score), and the mate threat exactly
//    where the child proves a win for the opponent; the sweep's rows with null_min_depth 1 and null_base 0 and 8; the
//    design's (c), a mate threat at a named node where passing gets mated, no reduction there (a reduction the rules give
//    without it), and (d), a null cut in a zugzwang whose full-width value is below beta, with no null search under
//    other rules, null searches cut short by the node limit and a null cut worth a mate score returned as beta; and the
//    chain digest of all eight devices on. The sweep's rows of all eight on (all_eight_far) require every device to fire.
//  - branches last (search.hpp, BRANCHES LAST; docs/gates/G1c-turn-order.md), whose own suite is tests/test_search_order.cpp:
//    its two switches in the option and tag cases; the sweep's rows with it on alone, with every late-move cap 1, and with all
//    eight on; the depth-three case's defaults; and the chain digest with it and all eight devices on. The rows and digests
//    of the eight devices are made with it off, as they were recorded.
//  - neutral boards (search.hpp, NEUTRAL BOARDS; docs/gates/G1c-travel-and-checks.md), whose own suite is
//    tests/test_search_neutral.cpp: its two switches in the option and tag cases, and a case of every node of the search with
//    the whole order and all eight on, where the neutral boards change its turns. The sweep's rows and the digests are made
//    with it off, as they were recorded.
//  - the second review of commits 4 and 5 (at 142dfb9): check_h_nodes asks nothing of step 6 of a node cut short in its null
//    search, holds the late-move cap of the searched depth at every node past step 4 and every turn the rank rule weighed
//    (NodeReport::rank_weighed); an IIR node's reductions, caps and rank bar at d - 1, node limits with reverse futility, IIR
//    and the null move, and failed hints (no IIR) in one case; the alpha edge of the mate guard (a built position whose later
//    root turns get the window (-kMateLeast, -kScoreClamp)); a deeper table cut with reverse futility on; null children that
//    reduce themselves and that reverse futility cuts.
//  - the review of commits 6 to 8: check_h_nodes holds the cap's stop by what the bound read (NodeReport::cap_stop_reading),
//    no turn that captures and plays a quiet move on an optional board taken past the cap at a node with no band hint, a
//    turn cut short only as a node's last, a reduced turn's null window and PVS's search again of a full-depth result inside
//    the window, and a restored node's table cut at the restored depth; the design's (g) (a reduced child's proven win taken
//    as its LOWER half); searches again at full depth cut short; rank pruning's mate guard at Misc - Timeline Strategos; a
//    sub-move's rank by its recorded score (history moving after the generator was built moves no rank).
//  - the closing: the honesty sweep counts every call of the in_check seam against checks_asked, and the depth-three case
//    also holds the reports' killer hits to the counter.
//  - the last reviews (three reviews of the whole at 2fe8973): check_h_nodes holds every search of a turn to the depth the
//    node searches at, less one, but a reduced turn's first (E1's F2); a reduced turn's search again at full depth to the null
//    window (E2's F4); a reduction wherever late_move_reduction gives one (E2's F5); no quiet turn searched past the cap while
//    the best is not mated; every turn a generator yielded accounted for - taken, passed over by the cap, skipped by rank, cut
//    short, the replayed hint's copy (the fourth rolling review's C03 and K04, a pass-over or a rank skip made silently); and
//    at a rank node every quiet turn of rank_min_moves sub-moves or more taken after rank_after turns weighed and kept, each
//    weighed sum counted again by brute force with history and killers off (E2's F2). History's model rebuilds the turns it
//    lowers from the turns the node took, and holds cut-offs by turns of two sub-moves, a sub-move in both the cutting turn
//    and a lowered one, and a rank skip before a cut-off (E2's F3, E3's F4 and F5); a Search not cleared searches otherwise
//    with history on, and alike with it off. The reductions' case holds a restored child's cap (E1's F3); the null move's case
//    a threatened node at its cap (the fourth rolling review's C09); the rank case the rule from its first eligible turn and
//    generators stopped part-way; the built positions (b), (e), (f), (g) and (i) each its kinds in its own search (E2's F6).
// THE SAMPLE UNDER A SANITISER: the sweeps over positions() go through sampled()
// (tests/sanitiser_sample.hpp), which in a sanitiser build takes every kSanitiserStride-th position
// and prints "n of m positions (a sanitiser build)"; every other build takes every position. Cases on
// built positions run whole. Every assertion that a kind was reached holds in every build. A short list each of
// whose elements is a sweep (the common brief's rule) keeps its positions and samples its inner sweep through the same
// helper (kSanitiserLimitStride, the first and the last and any element a kind needs, by its index): the reductions'
// searches again cut short (stops 1, 7 and 12; and 9 at Focused - Just Pawns' start) and the null move's node limits (40,
// 1,280 and 2,560). The honesty sweep's floors in a sanitiser build are stated for its sample (kSampleFloors), each half
// of what the sample held when it was measured.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "sanitiser_sample.hpp"
#include "search_reference.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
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

// A scorer of the test's own that forwards every score the generator asks to the search's scorer (which records it,
// told to) and records it itself, by board: a rank is then counted here from this record, by brute force.
class CountingScorer final : public t5d::TurnScorer {
 public:
  explicit CountingScorer(const fractal::OptionScorer& inner) : inner_(inner) {}
  double leave(int timeline) const override {
    const double s = inner_.leave(timeline);
    seen_.push_back({timeline, static_cast<std::int64_t>(s)});
    return s;
  }
  double move(const Move& m, int timeline) const override {
    const double s = inner_.move(m, timeline);
    seen_.push_back({timeline, static_cast<std::int64_t>(s)});
    if (timeline == m.from_timeline) own_.push_back({m, static_cast<std::int64_t>(s)});
    return s;
  }
  // The score a move was first given on the board it leaves (the lowest score there is, for a move never asked).
  std::int64_t recorded_score(const Move& m) const {
    for (const auto& [x, s] : own_) {
      if (x == m) return s;
    }
    return std::numeric_limits<std::int64_t>::min();
  }
  // The options of the board of `timeline` that scored strictly higher than `score`.
  int above(int timeline, std::int64_t score) const {
    int n = 0;
    for (const auto& [t, s] : seen_) {
      if (t == timeline && s > score) ++n;
    }
    return n;
  }
  std::size_t asked() const { return seen_.size(); }

 private:
  const fractal::OptionScorer& inner_;
  mutable std::vector<std::pair<int, std::int64_t>> seen_;
  mutable std::vector<std::pair<Move, std::int64_t>> own_;
};

struct HTally {
  std::size_t nodes = 0;
  std::size_t q_nodes = 0;
  std::size_t claims = 0;         // returned results held to the reference
  std::size_t stored_claims = 0;  // proven entries stored, held to the reference at their depth
  std::size_t main_claims = 0;    // of both, those of nodes of the main search (q < 0)
  std::size_t root_claims = 0;    // ... and of the root
  std::size_t too_big = 0;        // claims the reference's cap passed over
  std::size_t q_too_big = 0;      // ... of them, q-nodes' (after three, a search's q-node claims are passed over)
  std::size_t shallower = 0;      // results the take rule typed by as_shallower (NodeReport::shallower_taken)
  std::size_t stores = 0;
  std::size_t evaluated = 0;      // nodes of depth >= 1 that evaluated at step 3
  std::size_t rfp_ends = 0;
  std::size_t null_cuts = 0;
  std::size_t iir = 0;
  std::size_t asked_reduced = 0;
  std::size_t restored = 0;
  std::size_t null_children = 0;
  std::size_t mate_threats = 0;
  std::size_t null_tries = 0;          // nodes that made a null search, each held to its child
  std::size_t null_threats = 0;        // ... whose null search proved a win for the opponent (the mate threat)
  std::size_t null_mate_cuts = 0;      // null cuts whose child's worth was a mate score (returned as beta)
  std::size_t null_cut_short = 0;      // nodes cut short in their null search
  std::size_t first_turn_cutoffs = 0;  // main-search nodes cut off by the first turn they searched
  std::size_t read_in_check = 0;       // nodes not asked to restore whose step-3 check status was asked and found in check
  std::size_t rank_recounted = 0;      // turns weighed by rank whose sums were counted again by brute force
  std::size_t accounted = 0;           // nodes of the main search each of whose generator's turns was accounted for
  std::size_t best_taken = 0;          // nodes of the main search held to the best of the results they took

  void add(const HTally& t) {
    nodes += t.nodes;
    q_nodes += t.q_nodes;
    claims += t.claims;
    stored_claims += t.stored_claims;
    main_claims += t.main_claims;
    root_claims += t.root_claims;
    too_big += t.too_big;
    q_too_big += t.q_too_big;
    shallower += t.shallower;
    stores += t.stores;
    evaluated += t.evaluated;
    rfp_ends += t.rfp_ends;
    null_cuts += t.null_cuts;
    iir += t.iir;
    asked_reduced += t.asked_reduced;
    restored += t.restored;
    null_children += t.null_children;
    mate_threats += t.mate_threats;
    null_tries += t.null_tries;
    null_threats += t.null_threats;
    null_mate_cuts += t.null_mate_cuts;
    null_cut_short += t.null_cut_short;
    first_turn_cutoffs += t.first_turn_cutoffs;
    read_in_check += t.read_in_check;
    rank_recounted += t.rank_recounted;
    accounted += t.accounted;
    best_taken += t.best_taken;
  }
};

// A QUIET turn (the design's section 6), written out again here: none of its sub-moves captures or promotes.
bool quiet_turn_here(const std::vector<Move>& moves) {
  return std::none_of(moves.begin(), moves.end(), [](const Move& m) { return m.capture() || m.promotes(); });
}

// The late-move cap of a node, written out again from the design's section 6: late_move_cap[d - 1] at d = 1 .. 4,
// late_move_cap_pv_factor times that at a PV node, none at the root or with the switch off.
std::uint64_t cap_here(const SearchOptions& o, int ply, bool pv, int d) {
  if (!o.late_move_caps || ply == 0 || d < 1 || d > 4) return 0;
  const auto c = static_cast<std::uint64_t>(o.late_move_cap[static_cast<std::size_t>(d - 1)]);
  return pv ? c * static_cast<std::uint64_t>(o.late_move_cap_pv_factor) : c;
}

// The null move's piece condition, written out again from the design's section 4 and counted square by square: some
// ACTIVE board (the playable board of an active timeline, rulebook R2) holds at least `least` pieces of the mover's that
// are neither a Pawn nor a Brawn (royals count).
bool null_pieces_here(const GameState& s, int least) {
  if (least <= 0) return true;
  const t5d::Multiverse& mv = s.multiverse();
  for (int p = mv.min_timeline(); p <= mv.max_timeline(); ++p) {
    if (!s.active(p) || mv.head(p) == nullptr) continue;
    int count = 0;
    for (int square = 0; square < 64; ++square) {
      const Piece x = mv.head(p)->at(square);
      if (x.empty() || x.colour() != s.to_move() || x.kind() == PieceKind::Pawn || x.kind() == PieceKind::Brawn) continue;
      ++count;
    }
    if (count >= least) return true;
  }
  return false;
}

// The null move's conditions at a node, written out again from the design's section 4 (all but the evaluation, the
// rules, the pieces and the check status): the switch, not the root nor a PV node, not a null child, a depth of
// null_min_depth or more (the depth the node reads: asked, or restored), no mate score in its window.
bool null_conditions_here(const SearchOptions& o, const NodeReport& r) {
  return o.null_move && r.ply > 0 && !r.pv && !r.null_child && r.result_depth >= o.null_min_depth && !fractal::is_mate_score(r.alpha) &&
         !fractal::is_mate_score(r.beta);
}

// The null move's passed position of `s`, built here as the design words it: t5d::passed_multiverse, the opponent to
// move, a state under s's rules.
std::optional<GameState> passed_here(const GameState& s) {
  try {
    t5d::Multiverse mv = t5d::passed_multiverse(s);
    mv.set_to_move(t5d::opposite(s.to_move()));
    return GameState(std::move(mv), s.rules());
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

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
// which claims are held to the reference; `q_claims`: whether q-nodes' claims are (the sweeps hold
// them; a deeper search may hold its main search's alone).
HTally check_h_nodes(const std::vector<NodeLog>& nodes, int net, const SearchOptions& o, const std::string& where, int claims_from = 0,
                     bool q_claims = true) {
  HTally tally;
  QReference& ref = qreference(net, ref_of(o));
  std::optional<fractal::OrderingValues> ordering;  // the net's, for the rank rule's sums counted again
  for (std::size_t at = 0; at < nodes.size(); ++at) {
    const NodeLog& n = nodes[at];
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
         r.end == NodeEnd::CandidateLimit || r.end == NodeEnd::EvasionCap || r.end == NodeEnd::LateMoveCap) &&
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
      // The review of commits 4 and 5, finding 5: the node searched none of its turns, a skip in its report.
      if (!r.skipped) fail("an unproven cut not marked as a skip");
    }
    // The review of commits 4 and 5, finding 3: reverse futility WHEREVER it applies, not only where it fired - at a
    // node of the main search that was entered and not cut by the table, at the depth it reads (the depth asked, or
    // restored: the result's), when the rule's conditions hold, its value reaches beta and the mover is not in check.
    if (o.reverse_futility && r.q < 0 && r.end != NodeEnd::Refused && !r.table_cut && r.end != NodeEnd::ReverseFutility &&
        fractal::reverse_futility_applies(o, r.ply, r.pv, r.result_depth, r.alpha, r.beta) &&
        fractal::reverse_futility_value(o, r.result_depth, ref.evaluation(n.state)) >= r.beta && !in_check(n.state)) {
      fail("no reverse futility where it applies (end " + std::string(fractal::node_end_name(r.end)) + ")");
    }

    // ---- the null move (6.1 step 4): only where it applies, wherever it applies, and its child ----
    // A node cut short in its null search returned before the hint and before internal iterative reduction (the review
    // of commits 4 and 5 at 142dfb9, finding 1): set below from its null child's report.
    bool cut_in_null = false;
    if (r.null_tried || r.null_refused || r.end == NodeEnd::NullCut) {
      if (!o.null_move) fail("the null move with its switch off");
      if (r.q >= 0 || r.ply == 0 || r.pv) fail("a null move at a q-node, the root or a PV node");
      if (r.null_child) fail("a null move at a node a null move reached (twice in a row)");
      if (r.result_depth < o.null_min_depth) fail("a null move at depth " + std::to_string(r.result_depth));
      if (fractal::is_mate_score(r.alpha) || fractal::is_mate_score(r.beta)) fail("a null move with a mate score in its window");
      if (r.in_check != 0) fail("a null move at a node whose check status is not 'not in check'");
      if (!r.evaluated || ref.evaluation(n.state) < r.beta) fail("a null move where the evaluation is below beta");
      if (!(n.state.rules() == t5d::RuleOptions{})) fail("a null move under rules other than the defaults");
      if (!null_pieces_here(n.state, o.null_min_pieces)) fail("a null move where no active board holds null_min_pieces pieces of the mover's not pawns");
      if (r.null_tried == r.null_refused) fail("a null move both made and refused, or a null cut with no null search");
      if (r.null_refused && passed_here(n.state)) fail("a null move refused where its position can be built");
    }
    // Wherever it applies: a node of the main search entered, not cut by the table nor by reverse futility, whose
    // conditions hold, whose evaluation reaches beta under the default rules with the piece condition, not in check.
    if (r.q < 0 && r.end != NodeEnd::Refused && !r.table_cut && r.end != NodeEnd::ReverseFutility && !r.null_tried && !r.null_refused &&
        null_conditions_here(o, r) && ref.evaluation(n.state) >= r.beta && n.state.rules() == t5d::RuleOptions{} &&
        null_pieces_here(n.state, o.null_min_pieces) && !in_check(n.state)) {
      fail("no null move where it applies (end " + std::string(fractal::node_end_name(r.end)) + ")");
    }
    if (r.q < 0 && r.end != NodeEnd::Refused) {
      // Its null child: the report at ply + 1 marked null_child since the last report at its ply or above (post-order).
      std::vector<std::size_t> null_kids;
      for (std::size_t j = at; j-- > 0;) {
        if (nodes[j].rep.ply <= r.ply) break;
        if (nodes[j].rep.ply == r.ply + 1 && nodes[j].rep.null_child) null_kids.push_back(j);
      }
      if (null_kids.size() != (r.null_tried ? 1u : 0u)) fail(std::to_string(null_kids.size()) + " null children reported");
      if (r.null_tried && null_kids.size() == 1) {
        ++tally.null_tries;
        const NodeLog& c = nodes[null_kids.front()];
        const NodeReport& k = c.rep;
        const int d = r.result_depth;
        const int want = std::max(d - 1 - (o.null_base + d / o.null_divisor), 0);
        if (k.depth != want) fail("a null search to depth " + std::to_string(k.depth) + ", the rules give " + std::to_string(want));
        if (k.alpha != -r.beta || k.beta != -r.beta + 1) fail("a null search with a window other than (-beta, -beta + 1)");
        const std::optional<GameState> passed = passed_here(n.state);
        if (!passed || !(c.state == *passed)) fail("a null search of a position other than the passed position");
        if (r.end == NodeEnd::Aborted && r.searched == 0 && (k.end == NodeEnd::Refused || k.end == NodeEnd::Aborted)) {
          // Cut short in its null search: nothing searched of its own, nothing stored, its result no claim.
          ++tally.null_cut_short;
          cut_in_null = true;
          if (r.stored || res.proven || res.bound != Bound::None) fail("a node cut short in its null search that claimed or stored something");
        }
        if (r.end != NodeEnd::Aborted) {
          // Its worth decides the cut; a proven win for the opponent sets the mate threat; nothing else is read of it.
          const Value w = -k.result.value;
          const bool cut = w >= r.beta;
          if (cut != (r.end == NodeEnd::NullCut)) fail("a null search worth " + std::to_string(w) + " against beta " + std::to_string(r.beta) + ", the node ended " + fractal::node_end_name(r.end));
          if (cut && res.value != (fractal::is_mate_score(w) ? r.beta : w)) fail("a null cut's value is not its worth, or beta for a mate score");
          if (cut && fractal::is_mate_score(w)) ++tally.null_mate_cuts;
          if (!cut && fractal::proves_win(k.result)) {
            ++tally.null_threats;
            if (!r.mate_threat) fail("a null search proving a win for the opponent, and no mate threat");
          }
        }
      }
      // With the null move on, a mate threat comes only from the null search (no case sets the test seam with it on).
      if (o.null_move && r.mate_threat && r.end != NodeEnd::Aborted &&
          !(r.null_tried && null_kids.size() == 1 && fractal::proves_win(nodes[null_kids.front()].rep.result))) {
        fail("a mate threat with no proven win in a null search");
      }
    }
    if (r.end == NodeEnd::ReverseFutility) {
      // Reverse futility (6.1 step 4): its switch on, at a depth of 1 to rfp_depth (the depth it searched
      // at, the restored one at a child that restored), no mate score in its window, the mover found not in
      // check, and its value the evaluation less the margin a turn of depth, at or above beta.
      if (!o.reverse_futility) fail("reverse futility with its switch off");
      if (r.searched_depth < 1 || r.searched_depth > o.rfp_depth) fail("reverse futility at depth " + std::to_string(r.searched_depth));
      if (fractal::is_mate_score(r.alpha) || fractal::is_mate_score(r.beta)) fail("reverse futility with a mate score in its window");
      if (r.in_check != 0) fail("reverse futility at a node whose check status is not 'not in check'");
      if (!r.evaluated) fail("reverse futility at a node that did not evaluate");
      if (res.value != fractal::reverse_futility_value(o, r.searched_depth, ref.evaluation(n.state))) fail("reverse futility's value is not e - margin x d");
      if (res.value < r.beta) fail("reverse futility below beta");
    }

    // ---- internal iterative reduction (6.1 step 6): only where it applies, and wherever it applies ----
    // A node of the main search that went past step 4 (not refused, not cut by the table, by reverse futility or by the null
    // move, not cut short in its null search) reaches step 6 and builds its late turns' rules.
    const bool past_step_four = r.q < 0 && r.end != NodeEnd::Refused && !r.table_cut && r.end != NodeEnd::ReverseFutility && r.end != NodeEnd::NullCut &&
                                !cut_in_null;
    if (past_step_four) {
      // The depth it reads is the depth asked, or restored: the result's.
      const bool applies = o.iir && r.ply > 0 && r.hint == fractal::HintUse::None && r.result_depth >= o.iir_min_depth;
      if (r.iir && !o.iir) fail("IIR with its switch off");
      if (r.iir && r.ply == 0) fail("IIR at the root");
      if (r.iir && r.hint != fractal::HintUse::None) fail("IIR at a node with a hint");
      if (r.iir && r.result_depth < o.iir_min_depth) fail("IIR below iir_min_depth");
      if (applies && !r.iir) fail("no IIR at a node of depth " + std::to_string(r.result_depth) + " with no hint");
    } else if (r.iir) {
      fail("IIR at a node that searched nothing of its own");
    }

    // ---- late turns (6.1 step 8): the quiet turns taken, the late-move cap ----
    if (r.q < 0 && r.end != NodeEnd::Refused) {
      if (r.turns.size() != r.searched) fail(std::to_string(r.turns.size()) + " turns reported taken, the node searched " + std::to_string(r.searched));
      // (The late turns are the replayed hint and the generator's: the detector's witness, a node's one turn when its generator
      // gave none, is searched after them and is not counted. A search with tiny generator budgets reaches it: the last reviews.)
      std::uint64_t quiet_taken = 0;
      if (!r.witness) {
        for (const std::vector<Move>& turn : r.turns) {
          if (quiet_turn_here(turn)) ++quiet_taken;
        }
      }
      if (quiet_taken != r.quiet_searched) fail(std::to_string(r.quiet_searched) + " quiet turns counted, " + std::to_string(quiet_taken) + " taken");
      // The cap of the depth the node searches at, held at EVERY node that went past step 4, a cap of 0 included (the
      // reviews of commits 4 and 5 at 142dfb9, finding 2, and of commits 6 to 8, finding 4: a cap read at the depth asked
      // at an IIR node is 0 where the rules give one, or one where they give another); none at a node that stopped before.
      // (The same under the mate threat, which withholds reductions and rank skips and not the caps: the design's section 4.)
      const std::uint64_t want_cap = past_step_four ? cap_here(o, r.ply, r.pv, r.searched_depth) : 0;
      if (r.cap != want_cap) fail("a late-move cap of " + std::to_string(r.cap) + " where the rules give " + std::to_string(want_cap));
      if (!past_step_four && (r.cap_reached || r.cap_skips != 0 || r.caps_withheld != 0)) fail("a late-move cap at a node that stopped before step 6");
      // The cap's stop reads the generator's bound (the design's section 6): it stops only where no hinted sub-move may be
      // left and either a quiet move on an optional board or no capture may be (the review of commits 6 to 8; CP12, the
      // stop not reading a hinted sub-move left, missed on the final tree until this rule).
      if ((r.end == NodeEnd::LateMoveCap) != r.cap_stop_reading.has_value()) fail("a stop by the late-move cap with no reading of the bound, or one without");
      if (r.cap_stop_reading && !(r.cap_stop_reading->hinted == 0 && (r.cap_stop_reading->optional_quiet > 0 || !r.cap_stop_reading->capture))) {
        fail("the late-move cap stopped where its bound read a hinted sub-move, or a capture and no quiet move on an optional board");
      }
      if (r.cap > 0 && r.quiet_searched > r.cap + r.caps_withheld) fail("more quiet turns searched than the late-move cap and the mate guard allow");
      if (r.cap_reached && r.quiet_searched < r.cap) fail("the late-move cap reached below the cap");
      if (r.caps_withheld > 0 && r.end != NodeEnd::Aborted && r.quiet_searched < r.cap + r.caps_withheld) fail("the guard withheld the cap from a turn it did not search");
      if (r.cap_skips > 0 && (!r.skipped || !r.cap_reached)) fail("a turn the late-move cap left that is not a skip");
      if (r.end == NodeEnd::LateMoveCap && r.cap_skips == 0) fail("a stop by the late-move cap not counted");
    } else if (r.cap != 0 || r.cap_reached || r.cap_skips != 0 || r.caps_withheld != 0) {
      fail("a late-move cap at a q-node or a node not entered");
    }
    if ((r.q >= 0 || r.table_cut || r.end == NodeEnd::Refused) && (r.reduced != 0 || r.lmr_researched != 0)) fail("a reduction at a node that searched no turn of its own");
    // ---- board-rank pruning (6.1 step 8): each turn skipped by rank ----
    if (r.rank_skips > 0 || r.rank_withheld > 0) {
      if (!o.rank_pruning) fail("board-rank pruning with its switch off");
      if (r.q >= 0 || r.ply == 0 || r.pv) fail("board-rank pruning at a q-node, the root or a PV node");
    }
    if (r.rank_skips > 0) {
      if (!r.skipped) fail("a turn skipped by rank at a node that did not skip");
      if (r.mate_threat) fail("a turn skipped by rank where the mate threat is set");
      if (r.searched < 1 || r.searched < static_cast<std::uint64_t>(o.rank_after)) fail("a turn skipped by rank before rank_after turns were searched");
      if (r.rank_skipped.size() != r.rank_skips || r.rank_sums.size() != r.rank_skips) fail("the turns skipped by rank not reported");
      for (std::size_t k = 0; k < r.rank_skipped.size() && k < r.rank_sums.size(); ++k) {
        const std::vector<Move>& turn = r.rank_skipped[k];
        if (!quiet_turn_here(turn)) fail("a turn skipped by rank that is not quiet");
        if (turn.size() < static_cast<std::size_t>(o.rank_min_moves)) fail("a turn of " + std::to_string(turn.size()) + " sub-moves skipped by rank");
        const std::int64_t bar = (std::int64_t{o.rank_base} + r.searched_depth) * static_cast<std::int64_t>(turn.size());
        if (r.rank_sums[k] < bar) fail("a turn skipped by rank whose ranks sum to " + std::to_string(r.rank_sums[k]) + ", below " + std::to_string(bar));
      }
    }
    // WHEREVER the rank rule weighs a turn (the reviews of commits 4 and 5 at 142dfb9, finding 2, and of commits 6 to 8,
    // finding 5): skipped exactly when its ranks' sum reaches (rank_base + d) x its sub-moves, d the depth the node searches at,
    // and neither the mate guard (no turn searched yet, or a mated best) nor the mate threat holds; kept by the guard or the
    // threat when it reaches the bar and either holds; and every skip and every keeping is one of these.
    if (!r.rank_weighed.empty()) {
      if (!o.rank_pruning || r.q >= 0 || r.ply == 0 || r.pv) fail("a turn weighed by rank at a q-node, the root, a PV node or with the switch off");
      std::uint64_t skips = 0;
      std::uint64_t kept = 0;
      for (const fractal::RankWeighed& w : r.rank_weighed) {
        if (w.searched < static_cast<std::uint64_t>(o.rank_after) || w.moves < static_cast<std::uint64_t>(o.rank_min_moves)) {
          fail("a turn weighed by rank before rank_after turns or of fewer than rank_min_moves sub-moves");
        }
        if (w.searched > r.searched) fail("a turn weighed by rank after more turns than the node searched");
        const std::int64_t bar = (std::int64_t{o.rank_base} + r.searched_depth) * static_cast<std::int64_t>(w.moves);
        const bool meets = w.sum >= bar;
        const bool guard = w.searched == 0 || fractal::is_mated_score(w.best) || r.mate_threat;
        if (w.skipped != (meets && !guard)) {
          fail("a turn weighed by rank (sum " + std::to_string(w.sum) + ", bar " + std::to_string(bar) + ", " + std::to_string(w.searched) + " searched, best " +
               std::to_string(w.best) + (r.mate_threat ? ", the mate threat" : "") + ") " + (w.skipped ? "skipped" : "kept"));
        }
        if (w.skipped) ++skips;
        if (meets && guard) ++kept;
      }
      if (skips != r.rank_skips || kept != r.rank_withheld) fail("the turns weighed by rank are not its skips and keepings");
    } else if (r.rank_skips > 0 || r.rank_withheld > 0) {
      fail("a skip or keeping by rank with no turn weighed");
    }
    // WHERE THE RANK RULE DID NOT FIRE AS WELL AS WHERE IT DID (the last reviews: E2's F2 and the fourth rolling review's K04).
    // At a node of the main search past step 4 that is no PV node and not the root, with rank pruning on and turns from its
    // generator (whose scorer then recorded every option: a generator stopped while it builds its axes asks no score and
    // yields no turn), every quiet turn of rank_min_moves sub-moves or more that it took from its generator after rank_after
    // turns is weighed and kept, in the order taken, with the count of turns before it; each turn kept that it did not take is
    // its last, cut short; the turns weighed and skipped are rank_skipped's, in order. With history and killers off, each
    // weighed sum is counted again here, by brute force, from a scorer of the node's position (its band apart: a node with a
    // hint for the band is not counted again) that records what a generator asks at its construction.
    if (o.rank_pruning && r.q < 0 && r.ply > 0 && !r.pv && past_step_four && r.yielded > 0) {
      std::size_t from_generator = 0;  // the replayed hint, the node's first turn, is not the generator's
      if (r.hint == fractal::HintUse::Replayed) from_generator = 1;
      std::vector<std::size_t> eligible;
      for (std::size_t t = from_generator; t < r.turns.size(); ++t) {
        if (t >= static_cast<std::size_t>(o.rank_after) && quiet_turn_here(r.turns[t]) && r.turns[t].size() >= static_cast<std::size_t>(o.rank_min_moves)) {
          eligible.push_back(t);
        }
      }
      const bool recount = !o.history && !o.killers && r.hint != fractal::HintUse::Band && r.hint != fractal::HintUse::Failed && !r.rank_weighed.empty();
      std::optional<fractal::OptionScorer> scorer;
      std::optional<CountingScorer> counting;
      std::optional<TurnGenerator> generator;
      if (recount) {
        if (!ordering) ordering = fractal::ordering_values(net_of(net));
        scorer.emplace(n.state, *ordering, fractal::ScoreRole::Below, std::span<const fractal::PackedMove>{}, std::nullopt, o.branches_last_below);
        scorer->record_scores();
        counting.emplace(*scorer);
        t5d::SearchBudget b = t5d::SearchBudget::nodes(o.generator_nodes + static_cast<std::uint64_t>(t5d::count_moves(n.state)));
        b.max_stored = o.generator_stored;
        generator.emplace(n.state, *counting, TurnUnit::Successors, b);
        if (counting->asked() == 0) fail("a scorer of a node whose generator yielded turns recorded no score");
      }
      std::size_t kept_seen = 0;
      std::size_t skipped_seen = 0;
      std::uint64_t searched_before = 0;
      for (const fractal::RankWeighed& w : r.rank_weighed) {
        if (w.searched < searched_before) fail("the turns weighed by rank out of the order taken");
        searched_before = w.searched;
        const std::vector<Move>* turn = nullptr;
        if (w.skipped) {
          if (skipped_seen < r.rank_skipped.size()) {
            turn = &r.rank_skipped[skipped_seen];
            if (w.moves != turn->size()) fail("a turn skipped by rank whose sub-moves are not the weighed count");
          }
          ++skipped_seen;
        } else {
          if (kept_seen < eligible.size()) {
            const std::size_t t = eligible[kept_seen];
            turn = &r.turns[t];
            if (w.searched != t || w.moves != r.turns[t].size()) {
              fail("a turn weighed by rank and kept (" + std::to_string(w.searched) + " turns before it, " + std::to_string(w.moves) +
                   " sub-moves) is not the quiet turn taken after rank_after turns that the order gives (number " + std::to_string(kept_seen + 1) + ", " +
                   std::to_string(t) + " turns before it)");
            }
          } else if (!(kept_seen == eligible.size() && r.end == NodeEnd::Aborted && !r.research_cut && w.searched == r.searched)) {
            fail("a turn weighed by rank and kept that the node did not take");
          }
          ++kept_seen;
        }
        if (recount && turn != nullptr) {
          std::int64_t sum = 0;
          for (const Move& m : *turn) sum += counting->above(m.from_timeline, counting->recorded_score(m));
          ++tally.rank_recounted;
          if (sum != w.sum) fail("a turn weighed by rank whose ranks sum to " + std::to_string(sum) + ", reported " + std::to_string(w.sum));
        }
      }
      const std::size_t kept_taken = std::min(kept_seen, eligible.size());
      if (kept_taken < eligible.size()) {
        fail(std::to_string(eligible.size() - kept_taken) + " quiet turn(s) of " + std::to_string(o.rank_min_moves) +
             " sub-moves or more taken after rank_after turns that the rank rule did not weigh");
      }
    }
    // EVERY TURN THE GENERATOR YIELDED, ACCOUNTED FOR (the fourth rolling review's K04 and C03: a rank skip or a cap's pass-over
    // made silently passed every rule): taken, passed over by the cap, skipped by rank, the one cut short in its search, the
    // replayed hint's copy (once, when the generator was exhausted; at most once otherwise), and with the candidate limit each
    // turn not a candidate passed over for a hinted sub-move and the one pulled that it stopped at.
    if (r.q < 0 && past_step_four && r.yielded > 0) {
      std::uint64_t replayed = 0;
      if (r.hint == fractal::HintUse::Replayed) replayed = 1;
      const std::uint64_t taken_from_generator = r.searched >= replayed ? r.searched - replayed : 0;
      std::uint64_t stop = 0;  // the cap's stop counts among its skips but yields no turn
      if (r.end == NodeEnd::LateMoveCap) stop = 1;
      const std::uint64_t passed_over = r.cap_skips >= stop ? r.cap_skips - stop : 0;
      std::uint64_t cut_in_turn = 0;  // a turn yielded and cut short in its search, not taken
      if (r.end == NodeEnd::Aborted && !r.research_cut) cut_in_turn = 1;
      // With the candidate limit (the third verifier's finding 3: one turn of slack where the node stopped at the limit, and
      // no bound under a hint for the band), the turns not candidates passed over for a hinted sub-move and the one pulled
      // that it stopped at, as the node reports them; none of either where the limit does not apply.
      if (!r.candidate_limited && (r.candidate_passed > 0 || r.candidate_pulled)) fail("a turn passed over or stopped at by the candidate limit where it does not apply");
      if (r.candidate_pulled && r.end != NodeEnd::CandidateLimit) fail("a node stopped at a turn pulled by the candidate limit that did not end there");
      std::uint64_t pulled_stop = 0;
      if (r.candidate_pulled) pulled_stop = 1;
      std::uint64_t least = taken_from_generator + passed_over + r.rank_skips + cut_in_turn + r.candidate_passed + pulled_stop;
      std::uint64_t most = least;
      if (replayed == 1) {
        if (r.end == NodeEnd::Exhausted) ++least;
        ++most;
      }
      ++tally.accounted;
      if (r.yielded < least || r.yielded > most) {
        fail(std::to_string(r.yielded) + " turns yielded, " + std::to_string(taken_from_generator) + " taken, " + std::to_string(passed_over) +
             " passed over by the cap, " + std::to_string(r.rank_skips) + " skipped by rank, " + std::to_string(cut_in_turn) + " cut short, " +
             std::to_string(r.candidate_passed) + " passed over and " + std::to_string(pulled_stop) + " stopped at by the candidate limit: " +
             std::to_string(least) + " to " + std::to_string(most) + " accounted for");
      }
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
      if (r.iir || r.asked_reduced || r.restored || r.mate_threat || r.evaluated) fail("a q-node marked by a heuristic of the main search");
      if (r.null_child && (r.q != o.quiescence_turns || !o.null_move)) fail("a q-node below the q-root marked a null child");
      if (r.null_tried || r.null_refused) fail("a null move at a q-node");
      if (r.restore_depth != -1) fail("a q-node asked to restore a depth");
      if (r.shallower_taken != 0) fail("a q-node typed a child's result as shallower");
    } else if (r.end != NodeEnd::Refused) {
      if (r.asked_reduced != (r.restore_depth > r.depth)) fail("asked to restore, and the depth asked, disagree");
      if (r.table_cut) {
        if (r.searched_depth != r.claim_depth || r.result_depth != r.claim_depth) fail("a table cut whose depths are not its entry's");
        if (r.claim_depth < r.depth) fail("a table cut from an entry shallower than the node");
        // A child that restored its depth in check cuts only on an entry of that depth (the design's section 6; the review
        // of commits 6 to 8, finding 7).
        if (r.restored && r.claim_depth < r.restore_depth) fail("a restored node cut by an entry shallower than the depth it restored");
      } else {
        if (r.claim_depth != r.searched_depth) fail("a claim depth other than the depth searched");
        if (r.restored) {
          if (!r.asked_reduced || r.in_check != 1) fail("a restored node that was not asked, or not in check");
          if (r.result_depth <= r.depth) fail("a restored node whose result is not of more than the reduced depth");
          // The review's F5: of exactly the depth its parent asked it to restore.
          if (r.result_depth != r.restore_depth) {
            fail("a restored node whose result is of " + std::to_string(r.result_depth) + ", not the " + std::to_string(r.restore_depth) + " asked");
          }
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
        if (r.ply == 0) fail("the root evaluated at step 3");
        // The review's F4: a node not asked to restore evaluates only where reverse futility or the null
        // move could apply (6.1 step 4): not a PV node, no mate score in its window, and a switch that is on
        // at a depth it reads (the depth asked: steps 1 to 4 read it).
        if (!r.asked_reduced) {
          const bool rfp = o.reverse_futility && r.depth <= o.rfp_depth;
          const bool null_move = o.null_move && r.depth >= o.null_min_depth && !r.null_child;
          if (!rfp && !null_move) fail("evaluated at step 3 where no switch that is on reads it");
          if (r.pv) fail("evaluated at step 3 at a PV node");
          if (fractal::is_mate_score(r.alpha) || fractal::is_mate_score(r.beta)) fail("evaluated at step 3 with a mate score in its window");
        }
      }
      if (r.in_check != -1) {
        if (r.in_check == 1 && !r.asked_reduced) ++tally.read_in_check;
        if (!r.evaluated) fail("a check status asked at a node that did not evaluate");
        // Asked only when it will be read (the design's section 2): at a node not asked to restore, when
        // reverse futility's value test passed or the null move's did (e >= beta).
        if (!r.asked_reduced) {
          const Value e = ref.evaluation(n.state);
          // (The depth reverse futility reads is the depth asked, or restored: the result's, before any IIR.)
          const bool rfp_test = o.reverse_futility && r.result_depth >= 1 && r.result_depth <= o.rfp_depth &&
                                fractal::reverse_futility_value(o, r.result_depth, e) >= r.beta;
          const bool null_test = o.null_move && r.depth >= o.null_min_depth && !r.null_child && e >= r.beta && n.state.rules() == t5d::RuleOptions{} &&
                                 null_pieces_here(n.state, o.null_min_pieces);
          if (!rfp_test && !null_test) fail("a check status asked where no value test of 6.1 step 4 passed");
        }
        if ((r.in_check == 1) != in_check(n.state)) fail("a check status other than in_check's");
        if (r.check_spared && !fractal::flag_covers_check(n.state, o.evaluator.scope)) fail("the flag spared a call where it does not cover check");
      } else if (r.check_spared) {
        fail("a spared check status with none recorded");
      }
    }
    // ---- the results the take rule typed (the review's F3) ----
    tally.shallower += r.shallower_taken;
    if (r.q < 0 && !r.table_cut && r.end != NodeEnd::Refused) {
      // The node's children are the reports at ply + 1 since the last report at its ply or above (the
      // hook sees nodes in post-order), the null move's child apart; consecutive reports of one position
      // are one turn searched again (PVS's re-search), of which the last is taken - the one before the last
      // when the re-search was cut short, none when the node was cut short in that turn's search.
      std::vector<std::size_t> kids;
      for (std::size_t j = at; j-- > 0;) {
        if (nodes[j].rep.ply <= r.ply) break;
        if (nodes[j].rep.ply == r.ply + 1 && !nodes[j].rep.null_child) kids.push_back(j);
      }
      std::reverse(kids.begin(), kids.end());
      // (Late-move reductions: a reduced turn's reports are its reduced search, then its search again at full
      // depth when that was a shallower result above alpha, then PVS's; when PVS's search was cut short the one
      // before it is taken. Each reduced turn is held here to the design's section 6, turn by turn.)
      std::uint64_t taken = 0;
      std::uint64_t typed = 0;
      std::uint64_t reduced_seen = 0;
      std::uint64_t turn_index = 0;  // turns taken before this one
      Value best_before = -fractal::kInfinity;
      const int sd = r.searched_depth;
      for (std::size_t k = 0; k < kids.size();) {
        std::size_t last = k;
        while (last + 1 < kids.size() && nodes[kids[last + 1]].state.zobrist() == nodes[kids[k]].state.zobrist()) ++last;
        const bool final_turn = last + 1 == kids.size();
        // The report this turn's result is taken from, and whether one is taken at all: an index and a flag, not a
        // std::optional, whose emptied value g++ 16 reports as maybe uninitialised where it is read under the flag.
        std::size_t took = kids[last];
        bool took_one = true;
        if (final_turn && r.research_cut) {
          // A SEARCH AGAIN CUT SHORT IS PVS'S OWN SECOND SEARCH (the third verifier's finding 1, E2's D3-L08b: a reduced turn's
          // full-depth search again cut short, its reduced result taken and the report marked, passed every rule): the turn has
          // two reports or more; the one cut short was asked with PVS's window (-beta, -a), a the node's alpha as it stood
          // before the turn; and the one taken is a result of the full depth, the node's less one or more.
          if (last == k) {
            fail("a node marked as cut short in PVS's search again whose last turn has one search, none again");
            took_one = false;
          } else {
            const Value a_now = std::max(r.alpha, best_before);
            const NodeReport& cut = nodes[kids[last]].rep;
            const NodeReport& before = nodes[kids[last - 1]].rep;
            if (cut.alpha != -r.beta || cut.beta != -a_now) {
              fail("a search again cut short with the window (" + std::to_string(cut.alpha) + ", " + std::to_string(cut.beta) + "), not PVS's (-beta, -a) for a " +
                   std::to_string(a_now) + " and a beta of " + std::to_string(r.beta));
            }
            if (before.result_depth < sd - 1) {
              fail("a result of depth " + std::to_string(before.result_depth) + " taken before PVS's search again cut short, the node searching at " +
                   std::to_string(sd));
            }
            took = kids[last - 1];
          }
        } else if (final_turn && r.end == NodeEnd::Aborted) {
          took_one = false;
        }
        const NodeReport& first = nodes[kids[k]].rep;
        // A search cut short ends the node: a child cut short (refused, or aborted) is in its last turn's reports, never
        // before a later turn (the review of commits 6 to 8, finding 3: a cut-short search again taken and the loop gone on).
        if (!final_turn) {
          for (std::size_t j = k; j <= last; ++j) {
            const NodeEnd e = nodes[kids[j]].rep.end;
            if (e == NodeEnd::Refused || e == NodeEnd::Aborted) fail("a turn whose search was cut short, and a later turn searched after it");
          }
        }
        // THE DEPTH OF EVERY SEARCH OF A TURN (the last reviews, E1's F2: a turn reduced with no request to restore and no
        // search again passed every rule): each is asked the depth the node searches at, less one, but a reduced turn's
        // first search (held below to the depth the rules give); and no search of a turn but its first is asked to restore.
        for (std::size_t j = k; j <= last; ++j) {
          if (j == k && first.asked_reduced) continue;
          const NodeReport& x = nodes[kids[j]].rep;
          if (x.depth != sd - 1) {
            fail("a turn searched at depth " + std::to_string(x.depth) + " with no request to restore, the node searching at " + std::to_string(sd));
          }
          if (j > k && x.asked_reduced) fail("a turn's search again asked to restore a depth");
        }
        // A REDUCTION WHEREVER THE RULES GIVE ONE (the last reviews, E2's F5: held at one node only): a turn taken, quiet, past
        // the first, not under the guard or the threat, where late_move_reduction gives a depth, was searched reduced.
        if (turn_index < r.turns.size()) {
          const bool guard_now = turn_index == 0 || fractal::is_mated_score(best_before);
          const fractal::LateMoveReduction rules_give =
              fractal::late_move_reduction(o, r.pv, sd, turn_index, quiet_turn_here(r.turns[turn_index]), guard_now, r.mate_threat);
          if (rules_give.depth >= 0 && !first.asked_reduced) {
            fail("a turn the rules reduce to depth " + std::to_string(rules_give.depth) + " (" + std::to_string(turn_index) + " turns before it) not reduced");
          }
        }
        // NONE SEARCHED PAST THE CAP (the fourth rolling review's C03; the last reviews' A8): a quiet turn taken after the cap's
        // count of quiet turns was reached, with a turn searched before it, only while the best is a mated score (the guard).
        if (r.cap > 0 && turn_index > 0 && turn_index < r.turns.size() && quiet_turn_here(r.turns[turn_index]) && !fractal::is_mated_score(best_before)) {
          std::uint64_t quiet_earlier = 0;
          for (std::uint64_t q = 0; q < turn_index; ++q) {
            if (quiet_turn_here(r.turns[q])) ++quiet_earlier;
          }
          if (quiet_earlier >= r.cap) fail("a quiet turn searched past the late-move cap of " + std::to_string(r.cap) + " with a best that is not mated");
        }
        // Past the late-move cap, at a node whose generator holds no band hint and whose best is not mated, the generator is
        // pulled on only for a capture with no quiet move on an optional board: no turn that captures and plays a quiet move
        // on an optional board is taken there (the design's section 6; the review of commits 6 to 8, finding 6).
        if (r.cap > 0 && r.hint != fractal::HintUse::Band && r.hint != fractal::HintUse::Failed && turn_index > 0 && turn_index < r.turns.size() &&
            !fractal::is_mated_score(best_before)) {
          std::uint64_t quiet_before = 0;
          for (std::uint64_t q = 0; q < turn_index; ++q) {
            if (quiet_turn_here(r.turns[q])) ++quiet_before;
          }
          const std::vector<Move>& turn = r.turns[turn_index];
          const bool captures = std::any_of(turn.begin(), turn.end(), [](const Move& m) { return m.capture() || m.promotes(); });
          const bool optional_quiet = std::any_of(turn.begin(), turn.end(), [&n](const Move& m) {
            return !(m.capture() || m.promotes()) && n.state.playable_by_mover(m.from_timeline) && !n.state.mandatory(m.from_timeline);
          });
          if (quiet_before >= r.cap && captures && optional_quiet) fail("a turn that captures and plays a quiet move on an optional board taken past the late-move cap");
        }
        if (first.asked_reduced) {
          const std::uint64_t j = reduced_seen++;
          const bool guard = turn_index == 0 || fractal::is_mated_score(best_before);
          if (!o.lmr || !o.pvs) fail("a turn reduced with late-move reductions or PVS off");
          if (turn_index == 0) fail("the first turn reduced");
          if (turn_index < static_cast<std::uint64_t>(o.lmr_after)) fail("a turn reduced after " + std::to_string(turn_index) + " turns");
          if (guard) fail("a turn reduced under the mate guard");
          if (r.mate_threat) fail("a turn reduced where the mate threat is set");
          if (sd < o.lmr_min_depth) fail("a turn reduced at depth " + std::to_string(sd));
          const bool deep = sd >= o.lmr_deep_depth && turn_index >= static_cast<std::uint64_t>(o.lmr_deep_after);
          int rr = deep ? o.lmr_deep_r : o.lmr_r;
          if (r.pv) rr = std::max(rr - o.lmr_pv_less, 0);
          const int want = std::max(sd - 1 - rr, 1);
          if (rr == 0 || want >= sd - 1) fail("a turn reduced where the reduction is none");
          if (first.depth != want || first.restore_depth != sd - 1) {
            fail("a turn reduced to " + std::to_string(first.depth) + " asked to restore " + std::to_string(first.restore_depth) + ", the rules give " +
                 std::to_string(want) + " and " + std::to_string(sd - 1));
          }
          if (j < r.reduced_turns.size() && !quiet_turn_here(r.reduced_turns[j])) fail("a turn reduced that is not quiet");
          // A shallower result above alpha is searched again at full depth with the null window.
          const Value a_then = std::max(r.alpha, best_before);
          // Searched with the null window (-a - 1, -a) (the design's section 6; the review of commits 6 to 8, finding 7).
          if (first.alpha != -a_then - 1 || first.beta != -a_then) {
            fail("a turn reduced with the window (" + std::to_string(first.alpha) + ", " + std::to_string(first.beta) + "), not (-a - 1, -a) for a " +
                 std::to_string(a_then));
          }
          const bool cut_short = first.end == NodeEnd::Refused || first.end == NodeEnd::Aborted;
          std::optional<std::size_t> full;  // the turn's full-depth null-window result: the reduced one when FULL, else its search again
          if (!cut_short && first.result_depth < sd - 1 && -first.result.value > a_then) {
            const bool again = last > k && nodes[kids[k + 1]].rep.depth == sd - 1 && !nodes[kids[k + 1]].rep.asked_reduced;
            if (!again && !(final_turn && r.end == NodeEnd::Aborted)) fail("a reduced turn whose shallower result passed alpha not searched again at full depth");
            if (again) {
              full = k + 1;
              // ... with the null window (-a - 1, -a) (the last reviews, E2's F4: a search again with (-beta, -a) passed).
              const NodeReport& g = nodes[kids[k + 1]].rep;
              if (g.alpha != -a_then - 1 || g.beta != -a_then) {
                fail("a reduced turn searched again at full depth with the window (" + std::to_string(g.alpha) + ", " + std::to_string(g.beta) +
                     "), not (-a - 1, -a) for a " + std::to_string(a_then));
              }
            }
          } else if (!cut_short && first.result_depth >= sd - 1) {
            full = k;
          }
          // A full-depth null-window result strictly inside a window wider than one is searched again with (-beta, -a), as PVS
          // does (the design's section 6, "FULL"; the review of commits 6 to 8, finding 7).
          if (full && *full <= last) {
            const NodeReport& f = nodes[kids[*full]].rep;
            const Value w = -f.result.value;
            const bool f_cut = f.end == NodeEnd::Refused || f.end == NodeEnd::Aborted;
            if (!f_cut && r.beta - a_then > 1 && w > a_then && w < r.beta) {
              const bool pvs = *full + 1 <= last && nodes[kids[*full + 1]].rep.alpha == -r.beta && nodes[kids[*full + 1]].rep.beta == -a_then;
              if (!pvs) fail("a reduced turn's full-depth result inside the window not searched again with (-beta, -a)");
            }
          }
        }
        if (took_one) {
          ++taken;
          const NodeReport& kid = nodes[took].rep;
          if (kid.result_depth < sd - 1) ++typed;
          best_before = std::max(best_before, static_cast<Value>(-fractal::taken_result(kid.result, kid.result_depth, sd - 1).value));
        }
        ++turn_index;
        k = last + 1;
      }
      if (reduced_seen != r.reduced) fail(std::to_string(r.reduced) + " turns reduced, its children's reports show " + std::to_string(reduced_seen));
      if (r.reduced_turns.size() != r.reduced) fail("the reduced turns' moves not reported");
      if (r.lmr_researched > r.reduced) fail("more reduced turns searched again than reduced");
      if (r.searched > 0 && taken != r.searched) {
        fail("its children's reports show " + std::to_string(taken) + " turns taken, the node " + std::to_string(r.searched));
      }
      if (r.searched > 0 && r.shallower_taken != typed) {
        fail(std::to_string(r.shallower_taken) + " results typed as shallower, its children's reports show " + std::to_string(typed));
      }
      // THE BEST OF WHAT IT TOOK (ruling 20, "What the new rule's depth clause does not hold": the third verifier's C-MINE, a
      // reduced result taken and stated at the full depth after PVS's search again was cut short, passed every rule): a node
      // that took turns, none the detector's witness, reports as its best the best of the results it took, each as the take
      // rule typed it (the reports chosen above: a search again's last, the one before it where PVS's was cut short, none of
      // a turn the node was cut short in); and its result's value is that best, or, where the best is a mate score and the
      // result unproven, the clamp of its sign (node_result's and as_shallower's rule: an unproven score is never a mate).
      if (r.searched > 0 && taken == r.searched && !r.witness) {
        ++tally.best_taken;
        if (r.best != best_before) {
          fail("a best of " + std::to_string(r.best) + " reported, the best of the " + std::to_string(taken) + " results it took is " +
               std::to_string(best_before));
        }
        const Value clamp = best_before > 0 ? fractal::kScoreClamp : -fractal::kScoreClamp;
        if (res.value != best_before && !(fractal::is_mate_score(best_before) && !res.proven && res.value == clamp)) {
          fail("a result of value " + std::to_string(res.value) + ", the best of the " + std::to_string(taken) + " results it took " +
               std::to_string(best_before));
        }
      }
    }
    if (r.iir && r.end != NodeEnd::Refused && !r.table_cut) {
      // An IIR node returns as_shallower of what it found, and stores what it found at the depth it searched.
      if (res.proven && !fractal::proves_win(res) && !fractal::proves_loss(res)) fail("an IIR node returned a proven result that is no win or loss");
      if (r.stored && r.stored->depth != fractal::kMaxPly) {
        const std::optional<Value> v = fractal::value_from_table(r.stored->value, r.ply);
        if (v && !(res == fractal::as_shallower(SearchResult{*v, r.stored->bound, r.stored->proven}))) {
          fail("an IIR node's result is not as_shallower of what it stored");
        }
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
    if (r.ply < claims_from || (!q_claims && r.q >= 0)) continue;
    const bool entry_proven = r.stored && r.stored->proven;
    if (!res.proven && !entry_proven) continue;
    // The reference's tree has proved too large for three of this search's q-node claims: its later
    // q-node claims are counted as passed over (the review's F2: a claim of the main search is always
    // tried, each bounded by kHRefCap).
    if (r.q >= 0 && tally.q_too_big >= 3) {
      ++tally.too_big;
      ++tally.q_too_big;
      continue;
    }
    try {
      ref.limit(kHRefCap);
      if (res.proven) {
        const std::string bad = claim_failure(res, reference_at(ref, n, r.result_depth));
        ++tally.claims;
        if (r.q < 0) ++tally.main_claims;
        if (r.ply == 0) ++tally.root_claims;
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
          if (r.q < 0) ++tally.main_claims;
          if (r.ply == 0) ++tally.root_claims;
          if (!bad.empty()) fail("a false stored claim at its depth " + std::to_string(r.stored->depth) + ": " + bad);
        }
      }
    } catch (const RefTooBig&) {
      ++tally.too_big;
      if (r.q >= 0) ++tally.q_too_big;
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
    // Board-rank pruning's: White plays two mandatory boards a turn (the review of commits 2 and 3, H2, found its
    // multi-sub-move cut-offs).
    out.push_back({"wide_position(2, 0, 5)", wide_position(2, 0, 5)});
    return out;
  }();
  return all;
}

// The positions the honesty sweep's default case searches at depth 2, where a device of the main search
// can fire (the first review's F1): eleven of h_positions(), small enough at depth 2 for the reference,
// with quiet cut-offs below the root.
const std::vector<Pos>& deep_positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out;
    for (const char* name : {"Very Small, start", "Small, start", "Focused - Just Pawns, start", "Very Small, seed 501, turn 4", "Small, seed 505, turn 3",
                             "Focused - Just Brawns, seed 511, turn 2", "tempting: no candidate", "mate in one", "tempting: mated candidates",
                             "an optional board for each side", "a mate in one beside optional boards", "wide_position(2, 0, 5)"}) {
      for (const Pos& p : h_positions()) {
        if (p.name == name) out.push_back(p);
      }
    }
    return out;
  }();
  return all;
}

// The positions of the honesty sweep's rows of depth 3: the hand-built checkmate first, then deep_positions(). At
// depth 3 under quiescence 2 the reference's cap (kHRefCap) passes over every proven root claim of
// deep_positions() (the mates in one among them), so that the root's verdict of the checkmate is the root claim
// such a row holds; it is first so that a sanitiser build's sample, which takes the first, keeps it.
const std::vector<Pos>& depth_three_sweep_positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out{{"hand-built checkmate", fractal_test::hand_built_checkmate()}};
    for (const Pos& p : deep_positions()) {
      if (p.name != "wide_position(2, 0, 5)") out.push_back(p);  // board-rank pruning's, at depth 2 only
    }
    return out;
  }();
  return all;
}

// The positions of the honesty sweep's row of depth 3 that must search a reduced turn again (lmr_researches): the depth-three
// list and, last, wide_position(2, 0, 1), where White plays two mandatory boards a turn. In the depth-three list only 10, "an
// optional board for each side", searches a turn again in that row, at a cost of 396 x 10^9 instructions in Release (8,096
// under address and undefined behaviour on the scalar path); wide_position(2, 0, 1) does so once at 10 x 10^9 in Release (a
// probe of 15 December 2026 over h_positions(), five built positions and twelve wide ones: the cheapest of six that did), so
// that a sanitiser build's sample takes it in 10's place (the last reviews, E2's F1).
const std::vector<Pos>& depth_three_again_positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out = depth_three_sweep_positions();
    out.push_back({"wide_position(2, 0, 1)", wide_position(2, 0, 1)});
    return out;
  }();
  return all;
}

// The positions of the depth-three case: five of history's model's (model_positions() below). Left out:
// "Small, seed 505, turn 3", whose claims cost the reference about 16 s a search, and "Focused - Just
// Brawns, seed 511, turn 2", about 2 s, against under 0.4 s for each other; neither has a PV node below
// the root with a finite window at depth 3. "Small, start" and "Focused - Just Pawns, start" have them.
std::vector<Pos> depth_three_positions() {
  std::vector<Pos> out;
  for (std::size_t i = 0; i < 7; ++i) {
    const std::string& name = deep_positions()[i].name;
    if (name != "Small, seed 505, turn 3" && name != "Focused - Just Brawns, seed 511, turn 2") out.push_back(deep_positions()[i]);
  }
  return out;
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

// THE DEFAULT OF EACH SWITCH as this tree leaves it: every one on. Each device was committed with its switch off (amendment
// 1, B.1), and the piece's tenth commit turned all eight on together, here, in this one place: the options case and the tag
// case read what they expect of SearchOptions' defaults and of the tag's from it (the last reviews, E1's F1). The order's four
// (search.hpp, BRANCHES LAST and NEUTRAL BOARDS) came after the piece, on by default (docs/gates/G1c-turn-order.md and
// G1c-travel-and-checks.md), and so did the root's mate check (docs/gates/G1c-mate-check.md), the one switch here that the tag
// does not hold.
const std::map<std::string, bool>& switch_defaults() {
  static const std::map<std::string, bool> defaults{{"history", true}, {"killers", true}, {"reverse_futility", true}, {"null_move", true},
                                                    {"iir", true},     {"late_move_caps", true}, {"lmr", true}, {"rank_pruning", true},
                                                    {"branches_last_root", true}, {"branches_last_below", true},
                                                    {"neutral_landing", true}, {"neutral_optional", true}, {"root_mate_check", true}};
  return defaults;
}

}  // namespace

// ==== The options and the tag (the design's sections 7 and 8) =============================================

TEST(heuristics_options_every_switch_on_by_default_off_in_plain_and_every_number_its_default_and_range) {
  // The switches: every one on by default (each was built behind its switch, off; the piece's last
  // commit turned all eight on together), and every one off in plain().
  const SearchOptions d;
  const SearchOptions p = SearchOptions::plain();
  struct Switch {
    const char* name;
    bool SearchOptions::*field;
  };
  const Switch switches[] = {{"history", &SearchOptions::history},       {"killers", &SearchOptions::killers},
                             {"reverse_futility", &SearchOptions::reverse_futility}, {"null_move", &SearchOptions::null_move},
                             {"iir", &SearchOptions::iir},               {"late_move_caps", &SearchOptions::late_move_caps},
                             {"lmr", &SearchOptions::lmr},               {"rank_pruning", &SearchOptions::rank_pruning},
                             {"branches_last_root", &SearchOptions::branches_last_root},
                             {"branches_last_below", &SearchOptions::branches_last_below},
                             {"neutral_landing", &SearchOptions::neutral_landing},
                             {"neutral_optional", &SearchOptions::neutral_optional},
                             {"root_mate_check", &SearchOptions::root_mate_check}};
  // The defaults of the switches as this tree leaves them (switch_defaults(): every one on since the tenth commit).
  const std::map<std::string, bool>& default_on = switch_defaults();
  CHECK_EQ(default_on.size(), std::size(switches));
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
  std::size_t on_by_default = 0;
  for (const auto& [name, on] : default_on) {
    if (on) ++on_by_default;
  }
  std::printf("  %zu switches at their defaults (%zu of them on) and off in plain(); %zu numbers at their defaults; %zu ends accepted, %zu values "
              "past them refused\n",
              std::size(switches), on_by_default, std::size(numbers), accepted, refused);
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
      {"branches_last_root", [](SearchOptions& x) { x.branches_last_root = !x.branches_last_root; }},
      {"branches_last_below", [](SearchOptions& x) { x.branches_last_below = !x.branches_last_below; }},
      {"neutral_landing", [](SearchOptions& x) { x.neutral_landing = !x.neutral_landing; }},
      {"neutral_optional", [](SearchOptions& x) { x.neutral_optional = !x.neutral_optional; }},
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
  CHECK_EQ(changes.size(), std::size_t{36});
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
      [](TableTag::HeuristicsTag& x) { x.branches_last_root = !x.branches_last_root; },
      [](TableTag::HeuristicsTag& x) { x.branches_last_below = !x.branches_last_below; },
      [](TableTag::HeuristicsTag& x) { x.neutral_landing = !x.neutral_landing; },
      [](TableTag::HeuristicsTag& x) { x.neutral_optional = !x.neutral_optional; },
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
  // The defaults, read back from the tag: each switch as switch_defaults() has it (every one on since the tenth commit).
  const TableTag::HeuristicsTag& defaults = bound.heuristics;
  const std::map<std::string, bool>& want = switch_defaults();
  CHECK_EQ(defaults.history, want.at("history"));
  CHECK_EQ(defaults.killers, want.at("killers"));
  CHECK_EQ(defaults.reverse_futility, want.at("reverse_futility"));
  CHECK_EQ(defaults.null_move, want.at("null_move"));
  CHECK_EQ(defaults.iir, want.at("iir"));
  CHECK_EQ(defaults.late_move_caps, want.at("late_move_caps"));
  CHECK_EQ(defaults.lmr, want.at("lmr"));
  CHECK_EQ(defaults.rank_pruning, want.at("rank_pruning"));
  CHECK_EQ(defaults.branches_last_root, want.at("branches_last_root"));
  CHECK_EQ(defaults.branches_last_below, want.at("branches_last_below"));
  CHECK_EQ(defaults.neutral_landing, want.at("neutral_landing"));
  CHECK_EQ(defaults.neutral_optional, want.at("neutral_optional"));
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
// runs in the default case or only in the long one (quiescence 4 costs the reference most), the depth
// the default case searches it to (1 over h_positions(); 2 over deep_positions(), where a device of the
// main search can fire: the first review's F1), the devices it switches on (each must fire: its counter
// above 0 summed over the positions), and the least numbers of claims it must hold where every position
// is taken: claims of every kind, and claims of nodes of the main search (q < 0), counted apart.
struct SweepConfig {
  const char* name;
  int turns;
  bool limit;
  bool long_only;
  int depth;
  std::function<void(SearchOptions&)> set;
  std::vector<std::pair<const char*, std::function<std::uint64_t(const fractal::SearchCounters&)>>> fired;
  std::size_t least_claims;
  std::size_t least_main_claims;
};

// Every switch on, every number far from its default (the design's section 10): the sweep's "all on" row. The eight
// devices' switches alone: this row, all_eight_far's and their floors were recorded before the order had its four
// (search.hpp, BRANCHES LAST and NEUTRAL BOARDS), which have rows of their own below; and before the root's mate check, which
// enters no node for a row to hold (tests/test_search_mate_check.cpp has it).
void all_on_far(SearchOptions& x) {
  x.set_heuristics(true);
  x.branches_last_root = false;
  x.branches_last_below = false;
  x.neutral_landing = false;
  x.neutral_optional = false;
  x.root_mate_check = false;
  x.history_max = 1;
  x.killer_moves = 1;
  x.rfp_depth = fractal::kMaxPly;
  x.rfp_margin = 0;
  x.null_min_depth = 1;
  x.null_base = 0;
  x.iir_min_depth = 2;
  x.lmr_min_depth = 3;
  x.lmr_after = 1;
  x.lmr_deep_depth = 3;
  x.lmr_deep_after = 2;
  x.lmr_r = 1;
  x.lmr_deep_r = 1;
  x.lmr_pv_less = 0;  // r 1 less 1 at a PV node would reduce nothing at the root of depth 3
  x.late_move_cap = {1, 1, 1, 1};
  x.rank_after = 0;
  x.rank_base = 0;
}

// ALL EIGHT ON, each able to fire (the null move's commit): every switch on with every number far from its default as
// all_on_far has it, but for two numbers chosen so that no device starves another in a search to depth 3 - reverse
// futility at depth 1 alone (rfp_depth 1, far below 4), since at every depth with a margin of 0 its test (e - 0 x d >=
// beta) is the null move's and it cut every node the null move could reach (a probe of 9 December 2026: no null search
// in any every-switch-on row), and every late-move cap 8 (far below 20 to 56), since a cap of 1 stops a node before
// any quiet turn of two sub-moves reaches the rank rule; deepening off, so that the nodes at ply 1 reduce themselves.
void all_eight_far(SearchOptions& x) {
  all_on_far(x);
  x.deepen = false;
  x.rfp_depth = 1;
  x.late_move_cap = {8, 8, 8, 8};
}

// Later commits add their rows here (each device on alone, and all on, with the numbers far from their
// defaults: the design's section 10), each at a depth where its device can fire in the default case.
// The floors of board-rank pruning's rows (claims, claims of the main search; quiescence 2 and quiescence 0, each with
// the limit off), set from the first run of 8 December 2026 (quiescence 2, the limit off: 3,242 claims, 228 of the main search; quiescence 0, the limit off: 1,646 claims, 1,883 of the main search).
constexpr std::size_t kRankFloors[] = {1500, 110, 800, 900};

// The floors of the late-move reductions' rows (claims, claims of the main search; r 1 under quiescence 2, r 8 under
// quiescence 0), set from the first run of 8 December 2026 (r 1 under quiescence 2: 3,192 claims, 392 of the main search; r 8 under quiescence 0: 32,609 claims, 33,342 of the main search).
constexpr std::size_t kLmrFloors[] = {1500, 150, 15000, 15000};

// The floors of the late-move caps' rows (claims, claims of the main search): every cap 1 makes most results LOWER or
// NONE, so they hold fewer claims than the other rows; set from the first run of 8 December 2026 (every cap 1 under quiescence 2: 2,369 claims, 184 of the main search; under quiescence 0, the limit off: 1,208 claims, 1,422 of the main search).
constexpr std::size_t kCapsFloors[] = {1000, 80, 600, 700};

// The floors of the null move's default rows (claims, claims of the main search; base 0 under quiescence 2 to depth 2,
// base 8 under quiescence 0 with the limit off to depth 3), set from the first run of 9 December 2026 (2,658 claims, 166
// of the main search; 198,024 claims, 198,734 of the main search), and of the all-eight row under quiescence 0 (1,846
// claims, 2,082 of the main search).
constexpr std::size_t kNullFloors[] = {1000, 80, 2000, 2000};
constexpr std::size_t kAllEightFloors[] = {900, 1000};

// The floors of the rows of the order of branching moves (claims, claims of the main search; alone, with every late-move
// cap 1, with all eight on far from their defaults, and with board-rank pruning alone), set at about half of the first runs
// of 31 December 2026 and 1 January 2027 (2,851 claims, 214 of the main search; 2,241 and 204; 1,327 and 1,563; and 1,543 and 1,779).
constexpr std::size_t kOrderFloors[] = {1400, 100, 1100, 100, 650, 780, 750, 880};

// THE FLOORS OF A SANITISER BUILD'S SAMPLE (the last reviews, E2's F7: a tenth of the Release floor is a number computed, not one
// measured; the common brief's section 5: "only floors on the sample's size are restated with a stated number for the sample").
// For each row of the default case, the claims and the claims of the main search its sample holds in a sanitiser build were
// counted on 15 December 2026 on both kernel paths (the same counts on each, given beside each row), and each floor is half of
// its count. A row of the default case with no floor here fails in every build.
struct SampleFloor {
  const char* row;
  std::size_t claims;
  std::size_t main_claims;
};
constexpr SampleFloor kSampleFloors[] = {
    {"every switch off, quiescence 2", 170, 4},  // the sample held 340 and 8
    {"every switch off, quiescence 0, limit off", 155, 158},  // the sample held 310 and 316
    {"history on alone, quiescence 2", 550, 48},  // the sample held 1100 and 96
    {"history on alone, history_max 1, quiescence 0, limit off", 470, 536},  // the sample held 941 and 1072
    {"killers on alone, killer_moves 1, quiescence 2", 550, 48},  // the sample held 1100 and 96
    {"history and killers, killer_moves 8, history_max 1, quiescence 0, limit off", 470, 536},  // the sample held 941 and 1072
    {"reverse futility on alone, rfp_depth kMaxPly, rfp_margin 0, quiescence 2", 520, 32},  // the sample held 1040 and 64
    {"reverse futility on alone, rfp_depth kMaxPly, rfp_margin 0, quiescence 0, limit off", 470, 534},  // the sample held 941 and 1068
    {"reverse futility on alone, its defaults, quiescence 2", 526, 38},  // the sample held 1052 and 76
    {"internal iterative reduction on alone, iir_min_depth 2, deepening off, quiescence 2", 203, 38},  // the sample held 407 and 76
    {"internal iterative reduction on alone, iir_min_depth 2, deepening off, quiescence 0, limit off", 507, 552},  // the sample held 1014 and 1104
    {"late-move caps on alone, every cap 1, quiescence 2", 493, 48},  // the sample held 987 and 96
    {"late-move caps on alone, every cap 1, quiescence 0, limit off", 337, 399},  // the sample held 674 and 799
    {"late-move reductions on alone, the numbers far from their defaults, r 1, quiescence 2", 1711, 317},  // the sample held 3422 and 635
    {"late-move reductions on alone, the numbers far from their defaults, r 8, quiescence 0", 344, 393},  // the sample held 689 and 786
    {"board-rank pruning on alone, rank_after 0, rank_base 0, quiescence 2, limit off", 680, 59},  // the sample held 1360 and 118
    {"board-rank pruning on alone, rank_after 0, rank_base 0, quiescence 0, limit off", 446, 511},  // the sample held 892 and 1022
    {"the null move on alone, null_min_depth 1, null_base 0, quiescence 2", 529, 32},  // the sample held 1059 and 64
    {"the null move on alone, null_min_depth 1, null_base 8, quiescence 0, limit off", 1023, 1127},  // the sample held 2046 and 2255
    {"the eight devices on, the numbers far from their defaults, quiescence 2", 460, 31},  // the sample held 920 and 62
    {"the eight devices on, the numbers far from their defaults, deepening off, quiescence 2", 150, 25},  // the sample held 301 and 50
    {"all eight on, the numbers far from their defaults (all_eight_far), quiescence 0, limit off", 360, 396},  // the sample held 720 and 793
    // The order's rows, counted on 31 December 2026 on both kernel paths of an x86-64 machine (the same counts on each).
    {"branches last alone, quiescence 2", 626, 48},  // the sample held 1252 and 96
    {"branches last and late-move caps, every cap 1, quiescence 2", 569, 48},  // the sample held 1139 and 96
    {"branches last and all eight, the numbers far from their defaults (all_eight_far), quiescence 0, limit off", 241, 276},  // the sample held 482 and 553
    {"branches last and board-rank pruning, rank_after 0, rank_base 0, quiescence 0, limit off", 442, 507},  // the sample held 885 and 1015
};

const SampleFloor* sample_floor_of(const char* row) {
  for (const SampleFloor& f : kSampleFloors) {
    if (std::string(f.row) == row) return &f;
  }
  return nullptr;
}

// The in_check seam, counted (the closing: C17, a verdict's call of in_check not counted, was caught by a recorded digest
// alone): every call the search makes through the seam, which checks_asked must count.
std::uint64_t g_in_check_calls = 0;
bool counted_in_check(const GameState& s) {
  ++g_in_check_calls;
  return t5d::in_check(s);
}

std::vector<SweepConfig> sweep_configs() {
  std::vector<SweepConfig> out;
  const auto off = [](SearchOptions& x) { x.set_heuristics(false); };
  // The floors on claims of the main search: at depth 1 its one node is the root.
  out.push_back({"every switch off, quiescence 2", 2, true, false, 1, off, {}, 2000, 80});
  out.push_back({"every switch off, quiescence 0, limit off", 0, false, false, 1, off, {}, 2000, 2000});
  out.push_back({"every switch off, quiescence 4", 4, true, true, 1, off, {}, 2000, 80});
  // History on alone, at its default bound and far from it (1); it is updated only below the root, so the
  // default case searches these rows to depth 2.
  const auto quiet = [](const fractal::SearchCounters& c) { return c.quiet_cutoffs; };
  out.push_back({"history on alone, quiescence 2", 2, true, false, 2,
                 [](SearchOptions& x) {
                   x.set_heuristics(false);
                   x.history = true;
                 },
                 {{"quiet_cutoffs", quiet}}, 1000, 100});
  out.push_back({"history on alone, history_max 1, quiescence 0, limit off", 0, false, false, 2,
                 [](SearchOptions& x) {
                   x.set_heuristics(false);
                   x.history = true;
                   x.history_max = 1;
                 },
                 {{"quiet_cutoffs", quiet}}, 1000, 800});
  // Killers on alone (killer_moves 1, far from its default), and with history (killer_moves 8 and
  // history_max 1), each required to score a killer sub-move.
  const auto hits = [](const fractal::SearchCounters& c) { return c.killer_hits; };
  out.push_back({"killers on alone, killer_moves 1, quiescence 2", 2, true, false, 2,
                 [](SearchOptions& x) {
                   x.set_heuristics(false);
                   x.killers = true;
                   x.killer_moves = 1;
                 },
                 {{"quiet_cutoffs", quiet}, {"killer_hits", hits}}, 1000, 100});
  out.push_back({"history and killers, killer_moves 8, history_max 1, quiescence 0, limit off", 0, false, false, 2,
                 [](SearchOptions& x) {
                   x.set_heuristics(false);
                   x.history = true;
                   x.killers = true;
                   x.killer_moves = 8;
                   x.history_max = 1;
                 },
                 {{"quiet_cutoffs", quiet}, {"killer_hits", hits}}, 1000, 800});
  out.push_back({"history and killers, quiescence 4", 4, true, true, 2,
                 [](SearchOptions& x) {
                   x.set_heuristics(false);
                   x.history = true;
                   x.killers = true;
                 },
                 {{"quiet_cutoffs", quiet}, {"killer_hits", hits}}, 2000, 80});
  // Reverse futility on alone: far from its defaults (every depth, a margin of 0), under quiescence 2 and 0,
  // and at its defaults; each must cut (its depth-1 nodes below the root are where it fires at depth 2).
  const auto rfp = [](const fractal::SearchCounters& c) { return c.rfp_cuts; };
  const auto rfp_far = [](SearchOptions& x) {
    x.set_heuristics(false);
    x.reverse_futility = true;
    x.rfp_depth = fractal::kMaxPly;
    x.rfp_margin = 0;
  };
  out.push_back({"reverse futility on alone, rfp_depth kMaxPly, rfp_margin 0, quiescence 2", 2, true, false, 2, rfp_far, {{"rfp_cuts", rfp}}, 1000, 100});
  out.push_back({"reverse futility on alone, rfp_depth kMaxPly, rfp_margin 0, quiescence 0, limit off", 0, false, false, 2, rfp_far, {{"rfp_cuts", rfp}},
                 1000, 800});
  out.push_back({"reverse futility on alone, its defaults, quiescence 2", 2, true, false, 2,
                 [](SearchOptions& x) {
                   x.set_heuristics(false);
                   x.reverse_futility = true;
                 },
                 {{"rfp_cuts", rfp}}, 1000, 100});
  out.push_back({"reverse futility on alone, rfp_depth kMaxPly, rfp_margin 0, quiescence 4", 4, true, true, 2, rfp_far, {{"rfp_cuts", rfp}}, 2000, 80});
  // Internal iterative reduction on alone, iir_min_depth 2 (far from its default 4), deepening off (with it on a
  // node below the root has its hint from the iteration before), to depth 3: every node at ply 1 has depth 2 and
  // no hint, so it reduces.
  const auto iir = [](const fractal::SearchCounters& c) { return c.iir_nodes; };
  const auto iir_far = [](SearchOptions& x) {
    x.set_heuristics(false);
    x.iir = true;
    x.iir_min_depth = 2;
    x.deepen = false;
  };
  out.push_back({"internal iterative reduction on alone, iir_min_depth 2, deepening off, quiescence 2", 2, true, false, 3, iir_far, {{"iir_nodes", iir}},
                 1000, 100});
  out.push_back({"internal iterative reduction on alone, iir_min_depth 2, deepening off, quiescence 0, limit off", 0, false, false, 3, iir_far,
                 {{"iir_nodes", iir}}, 2000, 2000});
  out.push_back({"internal iterative reduction on alone, iir_min_depth 2, deepening off, quiescence 4", 4, true, true, 3, iir_far, {{"iir_nodes", iir}},
                 1000, 100});
  // Late-move caps on alone, every cap 1 (far from 20, 32, 44, 56): at depth 2 every node at ply 1 is of depth 1,
  // where the cap is late_move_cap[0].
  const auto caps = [](const fractal::SearchCounters& c) { return c.cap_skips; };
  const auto caps_far = [](SearchOptions& x) {
    x.set_heuristics(false);
    x.late_move_caps = true;
    x.late_move_cap = {1, 1, 1, 1};
  };
  out.push_back({"late-move caps on alone, every cap 1, quiescence 2", 2, true, false, 2, caps_far, {{"cap_skips", caps}}, kCapsFloors[0], kCapsFloors[1]});
  out.push_back({"late-move caps on alone, every cap 1, quiescence 0, limit off", 0, false, false, 2, caps_far, {{"cap_skips", caps}}, kCapsFloors[2],
                 kCapsFloors[3]});
  out.push_back({"late-move caps on alone, every cap 1, quiescence 4", 4, true, true, 2, caps_far, {{"cap_skips", caps}}, 1000, 80});
  // Late-move reductions on alone, far from their defaults (lmr_min_depth 3, lmr_after 1, lmr_deep_depth 3,
  // lmr_deep_after 2; lmr_r and lmr_deep_r 1 with lmr_pv_less 0, and again 8 with lmr_pv_less 1), to depth 3: the
  // root, of depth 3 and a PV node, reduces its third turn on (deeply), its second by lmr_r, each to depth 1.
  const auto lmr = [](const fractal::SearchCounters& c) { return c.lmr_reductions; };
  const auto lmr_deep = [](const fractal::SearchCounters& c) { return c.lmr_reductions_deep; };
  const auto lmr_again = [](const fractal::SearchCounters& c) { return c.lmr_researches; };
  const auto lmr_far = [](int r) {
    return [r](SearchOptions& x) {
      x.set_heuristics(false);
      x.lmr = true;
      x.lmr_min_depth = 3;
      x.lmr_after = 1;
      x.lmr_deep_depth = 3;
      x.lmr_deep_after = 2;
      x.lmr_r = r;
      x.lmr_deep_r = r;
      x.lmr_pv_less = r == 1 ? 0 : 1;  // r 1 less 1 at a PV node (the root among them) would reduce nothing there
    };
  };
  out.push_back({"late-move reductions on alone, the numbers far from their defaults, r 1, quiescence 2", 2, true, false, 3, lmr_far(1),
                 {{"lmr_reductions", lmr}, {"lmr_reductions_deep", lmr_deep}, {"lmr_researches", lmr_again}}, kLmrFloors[0], kLmrFloors[1]});
  // (r 8 under quiescence 0 with the candidate limit on: with it off the reference's trees at depth 3 reach 337,845 nodes.)
  out.push_back({"late-move reductions on alone, the numbers far from their defaults, r 8, quiescence 0", 0, true, false, 3, lmr_far(8),
                 {{"lmr_reductions", lmr}, {"lmr_reductions_deep", lmr_deep}}, kLmrFloors[2], kLmrFloors[3]});
  out.push_back({"late-move reductions on alone, the numbers far from their defaults, r 1, quiescence 4", 4, true, true, 3, lmr_far(1),
                 {{"lmr_reductions", lmr}}, 1000, 100});
  // Board-rank pruning on alone, rank_after 0 and rank_base 0 (far from 12 and 6), to depth 2: a quiet turn of two
  // sub-moves or more is skipped when its ranks sum to at least d x its sub-moves.
  const auto rank = [](const fractal::SearchCounters& c) { return c.rank_skips; };
  const auto rank_far = [](SearchOptions& x) {
    x.set_heuristics(false);
    x.rank_pruning = true;
    x.rank_after = 0;
    x.rank_base = 0;
  };
  // (Both with the candidate limit off: with it on, no turn of two sub-moves met the rule in these positions.)
  out.push_back({"board-rank pruning on alone, rank_after 0, rank_base 0, quiescence 2, limit off", 2, false, false, 2, rank_far, {{"rank_skips", rank}},
                 kRankFloors[0], kRankFloors[1]});
  out.push_back({"board-rank pruning on alone, rank_after 0, rank_base 0, quiescence 0, limit off", 0, false, false, 2, rank_far, {{"rank_skips", rank}},
                 kRankFloors[2], kRankFloors[3]});
  // (The long row too: with the limit on its device never fired, and the long case failed on it at the rank commit: the
  // review of commits 6 to 8, finding 2.)
  out.push_back({"board-rank pruning on alone, rank_after 0, rank_base 0, quiescence 4, limit off", 4, false, true, 2, rank_far, {{"rank_skips", rank}}, 1000, 80});
  // The null move on alone, far from its defaults: null_min_depth 1 with null_base 0, and again with null_base 8 (the
  // design's list). At depth 2 every node at ply 1 has depth 1 and its null search is a q-root (a leaf under quiescence
  // 0, where none of deep_positions() reaches the evaluation's test at depth 2); at depth 3 a node at ply 1 searches its
  // null child to depth 1 (base 0) or 0 (base 8). Each must search a null child and cut.
  const auto nulls = [](const fractal::SearchCounters& c) { return c.null_tries; };
  const auto null_cuts = [](const fractal::SearchCounters& c) { return c.null_cuts; };
  const auto null_far = [](int base) {
    return [base](SearchOptions& x) {
      x.set_heuristics(false);
      x.null_move = true;
      x.null_min_depth = 1;
      x.null_base = base;
    };
  };
  out.push_back({"the null move on alone, null_min_depth 1, null_base 0, quiescence 2", 2, true, false, 2, null_far(0),
                 {{"null_tries", nulls}, {"null_cuts", null_cuts}}, kNullFloors[0], kNullFloors[1]});
  out.push_back({"the null move on alone, null_min_depth 1, null_base 8, quiescence 0, limit off", 0, false, false, 3, null_far(8),
                 {{"null_tries", nulls}, {"null_cuts", null_cuts}}, kNullFloors[2], kNullFloors[3]});
  out.push_back({"the null move on alone, null_min_depth 1, null_base 0, quiescence 2, to depth 3", 2, true, true, 3, null_far(0),
                 {{"null_tries", nulls}, {"null_cuts", null_cuts}}, 2000, 200});
  out.push_back({"the null move on alone, null_min_depth 1, null_base 8, quiescence 2, to depth 3", 2, true, true, 3, null_far(8),
                 {{"null_tries", nulls}, {"null_cuts", null_cuts}}, 2000, 200});
  out.push_back({"the null move on alone, null_min_depth 1, null_base 0, quiescence 0, limit off, to depth 3", 0, false, true, 3, null_far(0),
                 {{"null_tries", nulls}, {"null_cuts", null_cuts}}, 2000, 2000});
  out.push_back({"the null move on alone, null_min_depth 1, null_base 0, quiescence 4", 4, true, true, 2, null_far(0),
                 {{"null_tries", nulls}, {"null_cuts", null_cuts}}, 1000, 80});
  // Every switch on, the numbers far from their defaults (the devices not yet built do nothing but what
  // their switch asks of step 3: reverse futility and the null move make nodes evaluate there).
  out.push_back({"the eight devices on, the numbers far from their defaults, quiescence 2", 2, true, false, 2, all_on_far,
                 {{"quiet_cutoffs", quiet},
                  {"killer_hits", hits},
                  {"inner_evaluations", [](const fractal::SearchCounters& c) { return c.inner_evaluations; }},
                  {"rfp_cuts", rfp},
                  {"cap_skips", caps}},
                 1000, 100});
  // The same to depth 3 with deepening off, where internal iterative reduction reduces every node at ply 1.
  out.push_back({"the eight devices on, the numbers far from their defaults, deepening off, quiescence 2", 2, true, false, 3,
                 [](SearchOptions& x) {
                   all_on_far(x);
                   x.deepen = false;
                 },
                 {{"rfp_cuts", rfp}, {"iir_nodes", iir}, {"lmr_reductions", lmr}}, 1000, 100});
  // ALL EIGHT ON, each able to fire (all_eight_far), to depth 3: under quiescence 0 with the limit off every device
  // must fire, rank pruning among them; under quiescence 2 with the limit on and under quiescence 4 (the long case) no
  // turn of two sub-moves meets the rank rule in these positions, and the other seven must fire.
  const auto rank_skips = [](const fractal::SearchCounters& c) { return c.rank_skips; };
  out.push_back({"all eight on, the numbers far from their defaults (all_eight_far), quiescence 0, limit off", 0, false, false, 3, all_eight_far,
                 {{"quiet_cutoffs", quiet},
                  {"killer_hits", hits},
                  {"rfp_cuts", rfp},
                  {"null_tries", nulls},
                  {"iir_nodes", iir},
                  {"cap_skips", caps},
                  {"lmr_reductions", lmr},
                  {"rank_skips", rank_skips}},
                 kAllEightFloors[0], kAllEightFloors[1]});
  out.push_back({"all eight on, the numbers far from their defaults (all_eight_far), quiescence 2", 2, true, true, 3, all_eight_far,
                 {{"quiet_cutoffs", quiet}, {"killer_hits", hits}, {"rfp_cuts", rfp}, {"null_tries", nulls}, {"iir_nodes", iir}, {"cap_skips", caps}, {"lmr_reductions", lmr}},
                 1000, 100});
  out.push_back({"all eight on, the numbers far from their defaults (all_eight_far), quiescence 4", 4, true, true, 3, all_eight_far,
                 {{"quiet_cutoffs", quiet}, {"killer_hits", hits}, {"rfp_cuts", rfp}, {"iir_nodes", iir}, {"cap_skips", caps}, {"lmr_reductions", lmr}},
                 1000, 80});
  // THE ORDER OF BRANCHING MOVES (search.hpp, BRANCHES LAST; docs/gates/G1c-turn-order.md), both its switches on: alone, where
  // as with every switch off no node of depth 1 or more evaluates; with every late-move cap 1, whose stop then leaves
  // branching captures too; and with all eight on, their numbers far from their defaults (no turn meets the rank rule in
  // these positions under this order: the other seven must fire).
  const auto with_order = [](std::function<void(SearchOptions&)> set) {
    return [set](SearchOptions& x) {
      set(x);
      x.branches_last_root = true;
      x.branches_last_below = true;
    };
  };
  out.push_back({"branches last alone, quiescence 2", 2, true, false, 2, with_order(off), {}, kOrderFloors[0], kOrderFloors[1]});
  out.push_back({"branches last and late-move caps, every cap 1, quiescence 2", 2, true, false, 2, with_order(caps_far), {{"cap_skips", caps}}, kOrderFloors[2],
                 kOrderFloors[3]});
  out.push_back({"branches last and board-rank pruning, rank_after 0, rank_base 0, quiescence 0, limit off", 0, false, false, 2, with_order(rank_far),
                 {{"rank_skips", rank}}, kOrderFloors[6], kOrderFloors[7]});
  out.push_back({"branches last and all eight, the numbers far from their defaults (all_eight_far), quiescence 0, limit off", 0, false, false, 3,
                 with_order(all_eight_far),
                 {{"quiet_cutoffs", quiet}, {"killer_hits", hits}, {"rfp_cuts", rfp}, {"null_tries", nulls}, {"iir_nodes", iir}, {"cap_skips", caps}, {"lmr_reductions", lmr}},
                 kOrderFloors[4], kOrderFloors[5]});
  out.push_back({"branches last alone, quiescence 4", 4, true, true, 2, with_order(off), {}, 1000, 80});
  out.push_back({"branches last and all eight, the numbers far from their defaults (all_eight_far), quiescence 2", 2, true, true, 3, with_order(all_eight_far),
                 {{"quiet_cutoffs", quiet}, {"killer_hits", hits}, {"rfp_cuts", rfp}, {"null_tries", nulls}, {"iir_nodes", iir}, {"cap_skips", caps}, {"lmr_reductions", lmr}},
                 1000, 100});
  return out;
}

}  // namespace

namespace {

// The sweep: in the default case every row not long_only, a row of depth 1 over h_positions() (a
// sanitiser build's sample) at depth 1, a row of depth 2 over deep_positions() (every
// kSanitiserNe4Stride-th in a sanitiser build: each element is two searches a row) at depths 1 and 2, a
// row of depth 3 over depth_three_sweep_positions() (every kSanitiserNe4Stride-th from the first in a
// sanitiser build) at depth 3 alone; in the long case every row of depth 1 or 2 over every position of
// h_positions() at depths 1 and 2, and every row of depth 3 over every position of
// depth_three_sweep_positions() at depth 3.
void honesty_sweep(bool long_case) {
  std::size_t searches = 0;
  const std::vector<Pos> shallow = long_case ? h_positions() : sampled(h_positions(), "the honesty sweep");
  // (In a sanitiser build the stride's sample is 0, 3, 6 and 9; 10, "a mate in one beside optional boards", is added by
  // name: it is the one position where reverse futility far from its defaults cuts under quiescence 0; and 11,
  // "wide_position(2, 0, 5)", the one where board-rank pruning's rows skip. At depth three, 1, "Very Small, start", is
  // added by name: the one position where the all-eight row under quiescence 0 searches a null child.)
  const std::vector<Pos> deep = long_case ? h_positions() : sampled(deep_positions(), "the honesty sweep at depth two", {10, 11}, kSanitiserNe4Stride);
  const std::vector<Pos> three =
      long_case ? depth_three_sweep_positions() : sampled(depth_three_sweep_positions(), "the honesty sweep at depth three", {1}, kSanitiserNe4Stride);
  // The late-move reductions' row that must search a reduced turn again (lmr_researches) takes depth_three_again_positions(),
  // whose last, 12, wide_position(2, 0, 1), a sanitiser build's sample takes by its index for that kind, in place of 10, "an
  // optional board for each side", which the earlier builder 5's sample took (found by its run under the sanitisers, which failed
  // "lmr_researches never fired"; of the depth-three list only 10 searches a turn again there, and it was the dearest position of
  // the sample). The r 8 row, which needs no search again, takes the depth-three sample (its reductions are reached at 3, 6 and
  // 9), as 10 was added to it for its floors alone, now stated for its sample (kSampleFloors).
  const std::vector<Pos> three_lmr = long_case ? depth_three_again_positions()
                                               : sampled(depth_three_again_positions(), "the honesty sweep at depth three, the row that searches again",
                                                         {1, 12}, kSanitiserNe4Stride);
  for (const SweepConfig& c : sweep_configs()) {
    if (c.long_only && !long_case) continue;
    const int deepest = long_case ? std::max(2, c.depth) : c.depth;
    const bool searches_again = std::any_of(c.fired.begin(), c.fired.end(), [](const auto& f) { return std::string(f.first) == "lmr_researches"; });
    const std::vector<Pos>& sample = deepest >= 3 ? (searches_again ? three_lmr : three) : deepest >= 2 ? deep : shallow;
    HTally all;
    fractal::SearchCounters summed;
    std::vector<std::uint64_t> fired(c.fired.size(), 0);
    for (const Pos& p : sample) {
      for (const int depth : deepest >= 3 ? std::vector<int>{deepest} : h_depths(p, deepest)) {
        SearchOptions o = h_options(c.turns, c.limit);
        c.set(o);
        SearchSeams seams;
        seams.in_check = &counted_in_check;
        g_in_check_calls = 0;
        const Run run = run_search(net1(), p.state, depth, o, seams);
        const std::string where = p.name + ", depth " + std::to_string(depth) + ", " + c.name;
        check_outcome(run.out, p.state, where);
        if (g_in_check_calls != run.out.counters.checks_asked) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": " + std::to_string(g_in_check_calls) + " calls of in_check, " +
                                                           std::to_string(run.out.counters.checks_asked) + " counted");
        }
        all.add(check_h_nodes(run.nodes, 1, o, where));
        for (std::size_t k = 0; k < c.fired.size(); ++k) fired[k] += c.fired[k].second(run.out.counters);
        summed.inner_evaluations += run.out.counters.inner_evaluations;
        summed.first_turn_cutoffs += run.out.counters.first_turn_cutoffs;
        ++searches;
      }
    }
    drop_qreferences();  // one configuration's memo at a time
    std::printf("  %s (to depth %d, %zu positions): %zu nodes (%zu q-nodes), %zu claims and %zu stored claims held to the reference (%zu of "
                "the main search's nodes, %zu of the root's), %zu passed over as too big (%zu q-nodes'); %zu stores, %zu nodes evaluated at "
                "step 3, %zu first-turn cut-offs, %zu results typed as shallower, %zu nodes held to the best of what they took",
                c.name, deepest, sample.size(), all.nodes, all.q_nodes, all.claims, all.stored_claims, all.main_claims, all.root_claims, all.too_big,
                all.q_too_big, all.stores, all.evaluated, all.first_turn_cutoffs, all.shallower, all.best_taken);
    for (std::size_t k = 0; k < c.fired.size(); ++k) std::printf("; %s %llu", c.fired[k].first, static_cast<unsigned long long>(fired[k]));
    std::printf("\n");
    for (std::size_t k = 0; k < c.fired.size(); ++k) {
      if (fired[k] == 0) t5d_test::record_failure(__FILE__, __LINE__, std::string(c.name) + ": " + c.fired[k].first + " never fired");
    }
    if (all.best_taken == 0) t5d_test::record_failure(__FILE__, __LINE__, std::string(c.name) + ": no node held to the best of what it took");
    // The floors: of every position where every position is taken; a sanitiser build's sample holds its own, stated for it.
    const SampleFloor* stated = sample_floor_of(c.name);
    if (!long_case && stated == nullptr) t5d_test::record_failure(__FILE__, __LINE__, std::string(c.name) + ": no floor stated for a sanitiser build's sample");
    const std::size_t least_claims = long_case || stated == nullptr ? c.least_claims : floor_of(c.least_claims, stated->claims);
    const std::size_t least_main = long_case || stated == nullptr ? c.least_main_claims : floor_of(c.least_main_claims, stated->main_claims);
    std::printf("    floors held: %zu claims, %zu of the main search\n", least_claims, least_main);
    if (all.claims < least_claims) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(c.name) + ": too few claims held (" + std::to_string(all.claims) + ")");
    }
    if (all.main_claims < least_main) {
      t5d_test::record_failure(__FILE__, __LINE__, std::string(c.name) + ": too few claims of the main search held (" + std::to_string(all.main_claims) + ")");
    }
    CHECK(all.root_claims > 0);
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
  // The rows of the default case, each to its depth: every switch off at depth 1 over the sweep's
  // positions; each device's rows and every switch on at depth 2 over deep_positions() (a sanitiser
  // build's samples).
  honesty_sweep(false);
}

TEST(long_heuristics_every_node_held_at_the_depth_of_its_result_and_of_its_stores_to_depth_two) {
  honesty_sweep(true);
}

// ==== Every switch on, at depth three (the design's section 10: "the defaults are run as well, at depth 3") ====

// The depth-three case holds the claims of its main search's nodes to the reference from ply 2 (a q-node's
// are held by the sweeps, by the thousand; a node nearer the root costs the reference a tree of depth 2
// or 3 a claim).
constexpr int kDepthThreeClaimsFrom = 2;

TEST(heuristics_every_switch_on_every_node_held_at_depth_three) {
  // Every switch on, with the numbers far from their defaults and at their defaults, quiescence 2, at
  // depth 3 on five of the positions of history's model (a sanitiser build: every kSanitiserNe4Stride-th
  // and the second and third, which reach PV nodes with a finite window, four; each element is two
  // searches): every node held by check_h_nodes, and the claims of its main search's nodes
  // from ply 2 to the reference.
  // At depth 3 a PV node below the root has a window with no mate score (its parent's first turn gave
  // it a finite edge), so step 3's rules are held where a depth-2 search cannot reach them.
  HTally all;
  std::uint64_t quiet_cutoffs = 0;
  std::size_t searches = 0;
  std::size_t pv_finite = 0;  // PV nodes below the root whose window holds no mate score
  // The counters the reports and the calls make (the closing: C17 and P18b were caught by recorded digests alone): every
  // call of the in_check seam is counted in checks_asked, and the reports' killer hits, q-nodes' among them, sum to the
  // counter.
  std::size_t calls_compared = 0;
  CallLog calls;
  g_calls = &calls;
  for (const Pos& p : sampled(depth_three_positions(), "every switch on at depth three", {1, 2}, kSanitiserNe4Stride)) {
    for (const bool far : {true, false}) {
      SearchOptions o = h_options(2, true);
      if (far) {
        all_on_far(o);
      } else {
        o.set_heuristics(true);
        o.root_mate_check = false;  // it enters no node, and its calls of in_check are in no counter
      }
      const std::string where = p.name + ", depth 3, " + (far ? "the eight devices on, the numbers far from their defaults" : "every switch on, the defaults");
      calls.checks.clear();
      SearchSeams seams;
      seams.in_check = &logged_in_check;
      const Run run = run_search(net1(), p.state, 3, o, seams);
      check_outcome(run.out, p.state, where);
      all.add(check_h_nodes(run.nodes, 1, o, where, kDepthThreeClaimsFrom, false));
      if (static_cast<std::uint64_t>(calls.checks.size()) != run.out.counters.checks_asked) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": " + std::to_string(calls.checks.size()) + " calls of in_check, " +
                                                         std::to_string(run.out.counters.checks_asked) + " counted");
      }
      std::uint64_t reported_hits = 0;
      for (const NodeLog& n : run.nodes) reported_hits += n.rep.killer_hits;
      if (reported_hits != run.out.counters.killer_hits) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": the reports' killer hits " + std::to_string(reported_hits) + ", the counter " +
                                                         std::to_string(run.out.counters.killer_hits));
      }
      ++calls_compared;
      quiet_cutoffs += run.out.counters.quiet_cutoffs;
      for (const NodeLog& n : run.nodes) {
        if (n.rep.q < 0 && n.rep.ply > 0 && n.rep.pv && !fractal::is_mate_score(n.rep.alpha) && !fractal::is_mate_score(n.rep.beta)) ++pv_finite;
      }
      ++searches;
    }
  }
  g_calls = nullptr;
  drop_qreferences();
  // Q-NODES IN CHECK THAT SCORE A KILLER SUB-MOVE (ruling 20: P18b, a q-node's killer hits not summed into the counter, and
  // P25, a q-node in check ordering its evasions with no quiet order, were caught by the killers' and IIR's chain digests
  // alone, since no other search of the suite reached such a q-node). Killers and late-move reductions on, the reductions far
  // from their defaults (lmr_after 1, lmr_pv_less 0, so that the root reduces), every other switch off, quiescence 2, no
  // table, deepening off, depth 3, at "Very Small - Open, seed 503, turn 2" of h_positions() (found by a probe of 20 December
  // 2026 over its 83 positions at depths 3 and 4, quiescence 2 and 4: a reduced child of the root reaches the horizon at ply
  // 2, where main nodes of the unreduced turns have recorded killers): every q-node's killer hits, read from its report,
  // sum to the counter, and q-nodes in check (in_check of the logged position) score killer sub-moves.
  std::uint64_t q_check_hits = 0;
  std::uint64_t q_in_check = 0;
  {
    const Pos* at = nullptr;
    for (const Pos& p : h_positions()) {
      if (p.name == "Very Small - Open, seed 503, turn 2") at = &p;
    }
    REQUIRE(at != nullptr);
    SearchOptions o = h_options(2, true);
    o.table_entries = 0;
    o.deepen = false;
    o.set_heuristics(false);
    o.killers = true;
    o.lmr = true;
    o.lmr_after = 1;
    o.lmr_pv_less = 0;
    const Run run = run_search(net1(), at->state, 3, o);
    check_outcome(run.out, at->state, at->name + ", depth 3, killers and the reductions");
    std::uint64_t reported_hits = 0;
    for (const NodeLog& n : run.nodes) {
      reported_hits += n.rep.killer_hits;
      if (n.rep.q < 0 || !in_check(n.state)) continue;
      ++q_in_check;
      q_check_hits += n.rep.killer_hits;
    }
    if (reported_hits != run.out.counters.killer_hits) {
      t5d_test::record_failure(__FILE__, __LINE__, at->name + ", killers and the reductions: the reports' killer hits " + std::to_string(reported_hits) +
                                                       ", the counter " + std::to_string(run.out.counters.killer_hits));
    }
    std::printf("  %s, depth 3, killers and the reductions (lmr_after 1, lmr_pv_less 0), quiescence 2: %llu nodes, %llu q-nodes in check, "
                "%llu killer sub-moves scored at them; the reports' killer hits %llu, the counter %llu\n",
                at->name.c_str(), static_cast<unsigned long long>(run.out.counters.nodes), static_cast<unsigned long long>(q_in_check),
                static_cast<unsigned long long>(q_check_hits), static_cast<unsigned long long>(reported_hits),
                static_cast<unsigned long long>(run.out.counters.killer_hits));
  }
  CHECK(q_in_check > 0);
  CHECK(q_check_hits > 0);
  std::printf("  %zu searches with every switch on to depth 3: %zu nodes (%zu q-nodes), %zu claims and %zu stored claims held (%zu of the main "
              "search's nodes), %zu passed over; %zu nodes evaluated at step 3, %zu PV nodes below the root with no mate score in their "
              "window; %llu quiet cut-offs; in_check's calls and the killer hits held to their counters in %zu searches\n",
              searches, all.nodes, all.q_nodes, all.claims, all.stored_claims, all.main_claims, all.too_big, all.evaluated, pv_finite,
              static_cast<unsigned long long>(quiet_cutoffs), calls_compared);
  CHECK(calls_compared > 0);
  CHECK(all.main_claims > 0);
  CHECK(all.evaluated > 0);
  CHECK(pv_finite > 0);
  CHECK(quiet_cutoffs > 0);
}

TEST(heuristics_neutral_boards_with_every_device_on_every_node_held_where_they_change_the_turns) {
  // The whole order (search.hpp, BRANCHES LAST and NEUTRAL BOARDS) with all eight devices on, at their defaults and far from them, on
  // positions of deep_positions() where the neutral boards change which turns the search takes, or their order: every node held
  // by check_h_nodes, and at depth 3 the claims of the main search's nodes from ply 2. Each is searched with them off as
  // well, and must differ: few positions of the sweeps have two boards to play, and on the rest this would hold nothing new.
  struct Form {
    const char* name;
    int turns;
    bool limit;
    int depth;
    bool far;
  };
  const Form forms[] = {{"the defaults, quiescence 2, depth 2", 2, true, 2, false},
                        {"all_eight_far, quiescence 0, limit off, depth 2", 0, false, 2, true},
                        {"the defaults, quiescence 2, depth 3", 2, true, 3, false}};
  HTally all;
  std::size_t searches = 0;
  std::size_t moved[std::size(forms)] = {};
  for (std::size_t f = 0; f < std::size(forms); ++f) {
    const Form& form = forms[f];
    for (const Pos& p : deep_positions()) {
      const bool small = p.name == "Small, seed 505, turn 3";
      const bool optional = p.name == "an optional board for each side";
      const bool wide = p.name == "wide_position(2, 0, 5)";
      // (The first position under quiescence 2 costs more than all the others together, so it is left out there.)
      if (!(form.depth == 3 ? optional : form.far ? small || optional || wide : wide)) continue;
      Run runs[2];
      SearchOptions o = h_options(form.turns, form.limit);
      if (form.far) all_eight_far(o);
      else o.set_heuristics(true);
      o.branches_last_root = o.branches_last_below = true;
      for (const bool on : {false, true}) {
        o.neutral_landing = o.neutral_optional = on;
        runs[on ? 1 : 0] = run_search(net1(), p.state, form.depth, o);
      }
      const std::string where = p.name + ", the whole order and all eight, " + form.name;
      const std::vector<NodeLog>& with = runs[1].nodes;
      const std::vector<NodeLog>& without = runs[0].nodes;
      if (std::equal(with.begin(), with.end(), without.begin(), without.end(), [](const NodeLog& a, const NodeLog& b) { return a.rep.turns == b.rep.turns; })) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": the neutral boards change no node's turns, so this holds nothing new");
      } else {
        ++moved[f];
      }
      check_outcome(runs[1].out, p.state, where);
      if (form.depth == 3) all.add(check_h_nodes(with, 1, o, where, kDepthThreeClaimsFrom, false));
      else all.add(check_h_nodes(with, 1, o, where));
      ++searches;
    }
    CHECK(moved[f] > 0);
  }
  drop_qreferences();
  std::printf("  %zu searches that the neutral boards change: %zu nodes (%zu q-nodes), %zu claims held to the reference, %zu of the main search's\n", searches, all.nodes,
              all.q_nodes, all.claims, all.main_claims);
  CHECK_EQ(searches, std::size_t{5});
  CHECK(all.claims > 0 && all.main_claims > 0);
}

// ==== A table cut from a deeper entry (the design's section 6, "the depth a child's result is of") =============

TEST(heuristics_a_table_cut_from_a_deeper_entry_is_of_the_entrys_depth) {
  // One Search, its table kept: a search to depth 3, then one to depth 2 of the same position. The
  // second search's nodes cut on the first's deeper entries; each such cut reports the entry's depth
  // as the depth it searched at and as its result's (check_h_nodes holds both), so that a parent
  // that needs less takes the result whole, and every node of the second search is held as in the
  // sweep. Again with reverse futility on far from its defaults (every depth, a margin of 0): a table cut comes first, at
  // the probe (6.1 step 1, before step 4), so the same deeper entries cut (the review of commits 4 and 5 at 142dfb9,
  // finding 5).
  const std::vector<Pos> cases = {{"Very Small, start", start_of("Very Small")}, {"mate in one", mate_in_one()}};
  HTally all;
  std::size_t deeper = 0;
  std::size_t deeper_rfp = 0;
  std::size_t searches = 0;
  for (const Pos& p : cases) {
    for (const int turns : {0, 2}) {
      for (const bool rfp : {false, true}) {
        SearchOptions o = h_options(turns, true);
        o.set_heuristics(false);
        if (rfp) {
          o.reverse_futility = true;
          o.rfp_depth = fractal::kMaxPly;
          o.rfp_margin = 0;
        }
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
        const std::string where = p.name + ", quiescence " + std::to_string(turns) + ", depth 2 after depth 3" + (rfp ? ", reverse futility far" : "");
        check_outcome(out, p.state, where);
        all.add(check_h_nodes(logged, 1, o, where));
        for (const NodeLog& n : logged) {
          if (n.rep.q < 0 && n.rep.table_cut && n.rep.claim_depth > n.rep.depth) ++(rfp ? deeper_rfp : deeper);
        }
        ++searches;
      }
    }
  }
  std::printf("  %zu searches to depth 2 after depth 3, one table: %zu nodes, %zu cut by an entry deeper than the node (each of the entry's depth), "
              "%zu with reverse futility on far from its defaults, %zu claims held to the reference\n",
              searches, all.nodes, deeper, deeper_rfp, all.claims);
  CHECK(deeper > 0);
  CHECK(deeper_rfp > 0);
  CHECK(all.claims > 0);
}

// ==== Determinism from a cleared Search (the design's section 10) ===========================================

TEST(heuristics_a_cleared_search_is_a_new_one_counter_for_counter_with_and_without_a_table) {
  // A Search that has searched other positions and was cleared gives, for the same search, the
  // outcome, every counter and (with a table) the table's contents hash of a new Search: with every
  // switch of the heuristics off, with history on alone (set here, not by a default), with every
  // switch on (set here) and with the switches as SearchOptions' defaults leave them (every one on
  // since the piece's last commit), with a table and without one. (With a switch's tables - history
  // and killers - this is what clear() must empty.)
  const std::vector<Pos> cases = {{"Very Small, start", start_of("Very Small")},
                                  {"Small, start", start_of("Small")},
                                  {"mate in one", mate_in_one()},
                                  {"a mate in one beside optional boards", mate_in_one_beside_optional_boards()}};
  std::size_t compared = 0;
  std::uint64_t nodes = 0;
  for (const Pos& p : cases) {
    for (const int switches : {0, 1, 2, 3}) {
      for (const std::size_t entries : {std::size_t{0}, std::size_t{1} << 12}) {
        SearchOptions o = h_options(2, true);
        o.table_entries = entries;
        if (switches != 3) o.set_heuristics(switches == 2);  // 3: the switches at their defaults
        if (switches == 1) o.history = true;
        Search fresh(net1(), o);
        const SearchOutcome a = fresh.run(p.state, 2);
        nodes += a.counters.nodes;
        Search used(net1(), o);
        for (const Pos& other : cases) (void)used.run(other.state, 2);
        (void)used.run(p.state, 1);
        used.clear();
        const SearchOutcome b = used.run(p.state, 2);
        const std::string where = p.name +
                                  (switches == 3   ? ", the switches' defaults"
                                   : switches == 2 ? ", every switch on"
                                   : switches == 1 ? ", history on alone"
                                                   : ", every switch off") +
                                  (entries ? ", a table" : ", no table");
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
  // THE SEARCH READS HISTORY (the last reviews, E2's F3: history never read, its updates kept, was caught by a digest alone):
  // with no table, at depth 3, a Search with history on alone that has run the other positions and was NOT cleared searches the
  // mate in one and the mate in one beside optional boards otherwise than a new Search does (same(): the outcome and every
  // counter, digest_all's and more), each required at its own position (a probe of 15 December 2026: 34 and 72 nodes against 35
  // and 67; the starts of Very Small and Small search alike either way, and at depth 2 no position differs); with history off the
  // same Search, not cleared, searches as a new one does at every position (killers are cleared at each run).
  std::size_t history_read = 0;
  std::size_t history_off_same = 0;
  for (const bool history : {true, false}) {
    for (const Pos& p : cases) {
      SearchOptions o = h_options(2, true);
      o.table_entries = 0;
      o.set_heuristics(false);
      o.history = history;
      Search fresh(net1(), o);
      const SearchOutcome a = fresh.run(p.state, 3);
      Search used(net1(), o);
      for (const Pos& other : cases) {
        if (other.name != p.name) (void)used.run(other.state, 3);
      }
      const SearchOutcome b = used.run(p.state, 3);
      const bool differs = !same(a, b);
      if (history) {
        if (differs) ++history_read;
        const bool must = p.name == "mate in one" || p.name == "a mate in one beside optional boards";
        if (must && !differs) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": history on, a Search not cleared searches as a new one does (history unread)");
      } else if (differs) {
        t5d_test::record_failure(__FILE__, __LINE__, p.name + ": history off, a Search not cleared searches otherwise than a new one");
      } else {
        ++history_off_same;
      }
    }
  }
  std::printf("  %zu searches from a cleared Search, each equal to a new Search's (%llu nodes), outcome, every counter and the table's contents; "
              "not cleared, no table: history on, %zu of %zu positions searched otherwise than by a new Search; history off, %zu of %zu the same\n",
              compared, static_cast<unsigned long long>(nodes), history_read, cases.size(), history_off_same, cases.size());
  CHECK_EQ(compared, cases.size() * 8);
  CHECK(history_read > 0);
  CHECK_EQ(history_off_same, cases.size());
}

// ==== Killers and history: the quiet rank (the design's section 3) ============================================

namespace {

using fractal::HistoryTable;
using fractal::KillerSlots;
using fractal::OptionScorer;
using fractal::QuietOrder;

// The quiet moves of `s` on the mover's playable boards, in generate_moves' order (for killers made by hand).
std::vector<Move> quiet_options(const GameState& s) {
  MoveList moves;
  generate_moves(s, moves);
  std::vector<Move> out;
  for (const Move& m : moves) {
    if (s.playable_by_mover(m.from_timeline) && !m.capture() && !m.promotes()) out.push_back(m);
  }
  return out;
}

// The quiet turn of the design's section 6, written out again here: none of its sub-moves captures or
// promotes.
bool quiet_moves(const std::vector<Move>& moves) {
  return std::none_of(moves.begin(), moves.end(), [](const Move& m) { return m.capture() || m.promotes(); });
}

// The rule of history's update, written out again here in 64 bits: h + delta - h x |delta| / most, the
// quotient truncated toward zero.
std::int64_t history_rule(std::int64_t h, std::int64_t delta, std::int64_t most) {
  const std::int64_t magnitude = delta < 0 ? -delta : delta;
  const std::int64_t product = h * magnitude;
  const std::int64_t quotient = product >= 0 ? product / most : -((-product) / most);
  return h + delta - quotient;
}

// A history table filled with noise in -most .. most from `seed`: every move of `moves` of `mover`'s
// given a few updates by random amounts.
HistoryTable noisy_history(const MoveList& moves, Colour mover, int most, std::uint64_t seed) {
  HistoryTable h;
  std::uint64_t x = seed;
  for (int round = 0; round < 3; ++round) {
    for (const Move& m : moves) {
      x = mix(x + 0x9E3779B97F4A7C15ull);
      const int size = 1 + static_cast<int>(x % static_cast<std::uint64_t>(most));
      h.update(mover, m, (x >> 32) % 2 == 0 ? size : -size, most);
    }
  }
  return h;
}

// The search's options with every switch of the heuristics off but `history`.
SearchOptions with_history(int turns, bool limit, bool history) {
  SearchOptions o = h_options(turns, limit);
  o.set_heuristics(false);
  o.history = history;
  return o;
}

// Every counter of an outcome by name and value, with the outcome as digest() takes it - every counter the
// search had when the digests were recorded. The turn finder's (finder_...) came after them: it is off in
// every search digested here, so they are held to zero and left out.
std::uint64_t digest_all(const SearchOutcome& out, bool even) {
  std::uint64_t h = digest(out, even);
  for (const auto& [name, value] : fractal::named_counters(out.counters)) {
    if (std::string(name).starts_with("finder_")) {
      if (value != 0) t5d_test::record_failure(__FILE__, __LINE__, std::string(name) + " counted with the turn finder off");
      continue;
    }
    h = fnv(h, std::string(name));
    h = fnv(h, value);
  }
  return h;
}

}  // namespace

TEST(heuristics_history_arithmetic_every_value_and_every_bonus_within_its_bound) {
  // The update of the design's section 3, at every h in -most .. most and every bonus and malus: for
  // small bounds every b in 1 .. most, and at the default 16,384 every b = min(d x d, 16,384) for d = 1
  // .. kMaxPly. Each result is the rule's (written out again above, in 64 bits), within -most .. most,
  // never below h after a bonus nor above it after a malus.
  std::size_t checked = 0;
  std::size_t at_bound = 0;
  std::size_t wrong = 0;
  const auto one = [&](int h, int delta, int most) {
    const int got = HistoryTable::updated(h, delta, most);
    ++checked;
    if (got == most || got == -most) ++at_bound;
    const bool bad = got != history_rule(h, delta, most) || got < -most || got > most || (delta > 0 && got < h) || (delta < 0 && got > h);
    if (bad && wrong++ < 5) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               "history: h " + std::to_string(h) + " by " + std::to_string(delta) + " under " + std::to_string(most) + " gave " +
                                   std::to_string(got) + ", the rule " + std::to_string(history_rule(h, delta, most)));
    }
  };
  for (const int most : {1, 2, 3, 4, 5, 7, 8, 16, 31, 100, 255, 1000}) {
    for (int h = -most; h <= most; ++h) {
      for (int b = 1; b <= most; ++b) {
        one(h, b, most);
        one(h, -b, most);
      }
    }
  }
  std::set<int> bonuses;
  for (int d = 1; d <= fractal::kMaxPly; ++d) bonuses.insert(std::min(d * d, 16384));
  for (int h = -16384; h <= 16384; ++h) {
    for (const int b : bonuses) {
      one(h, b, 16384);
      one(h, -b, 16384);
    }
  }
  // Hand-worked: from 0 a bonus is itself; the bound holds; the share of the way left is taken off,
  // truncated toward zero on both sides.
  CHECK_EQ(HistoryTable::updated(0, 9, 16384), 9);
  CHECK_EQ(HistoryTable::updated(0, -9, 16384), -9);
  CHECK_EQ(HistoryTable::updated(16384, 16384, 16384), 16384);
  CHECK_EQ(HistoryTable::updated(-16384, -16384, 16384), -16384);
  CHECK_EQ(HistoryTable::updated(16384, -16384, 16384), -16384);
  CHECK_EQ(HistoryTable::updated(100, 9, 16384), 109);    // 900 / 16,384 is 0
  CHECK_EQ(HistoryTable::updated(-100, 9, 16384), -91);   // -900 / 16,384 is 0, not -1
  CHECK_EQ(HistoryTable::updated(8192, 4, 16384), 8194);  // 32,768 / 16,384 is 2
  CHECK_EQ(HistoryTable::updated(-8192, 4, 16384), -8186);
  CHECK_EQ(HistoryTable::updated(-8192, -4, 16384), -8194);
  CHECK_EQ(HistoryTable::updated(8191, 1, 16384), 8192);
  CHECK_EQ(HistoryTable::updated(16383, 16384, 16384), 16384);
  CHECK_EQ(HistoryTable::updated(1, 1, 1), 1);
  CHECK_EQ(HistoryTable::updated(-1, 1, 1), 1);
  std::printf("  history's update at every h and every bonus and malus: %zu results (bounds 1 to 1,000 whole; 16,384 at %zu values of b), "
              "each the rule's and within its bound, %zu at the bound\n",
              checked, bonuses.size(), at_bound);
  CHECK_EQ(wrong, std::size_t{0});
  CHECK_EQ(bonuses.size(), std::size_t{128});
  CHECK(at_bound > 0);
}

TEST(heuristics_history_index_the_colour_the_kind_as_it_stood_the_destination_square_and_the_jump) {
  // Every cell: each colour, kind, destination square and jump bit has its own, at the index the
  // design's order gives; and none of what the index does not read moves it - the source square, a
  // promotion's kind (the moving piece is the pawn as it stood), a captured piece, the branching flag,
  // which timelines and half-turns beyond whether the move leaves its board, the piece's own colour
  // (the mover's is read) and its unmoved flag.
  std::vector<int> seen(HistoryTable::kCells, 0);
  std::size_t variants = 0;
  for (int colour = 0; colour < 2; ++colour) {
    for (int kind = 0; kind < t5d::kPieceKindCount; ++kind) {
      for (int square = 0; square < 64; ++square) {
        for (int jump = 0; jump < 2; ++jump) {
          const auto c = static_cast<Colour>(colour);
          const auto k = static_cast<PieceKind>(kind);
          Move m;
          m.piece = Piece(k, c);
          m.from_timeline = 0;
          m.from_half_turn = 6;
          m.to_timeline = jump == 1 ? 1 : 0;
          m.to_half_turn = 6;
          m.from_square = static_cast<std::int8_t>((square + 9) % 64);
          m.to_square = static_cast<std::int8_t>(square);
          const std::size_t want = ((static_cast<std::size_t>(colour) * 12 + static_cast<std::size_t>(kind)) * 64 + static_cast<std::size_t>(square)) * 2 +
                                   static_cast<std::size_t>(jump);
          REQUIRE(want < HistoryTable::kCells);
          CHECK_EQ(HistoryTable::index(c, m), want);
          ++seen[want];
          std::vector<Move> same;
          Move v = m;
          v.from_square = static_cast<std::int8_t>((square + 17) % 64);
          same.push_back(v);
          v = m;
          v.flags = static_cast<std::uint8_t>(v.flags | Move::kPromotion);
          v.promotion = PieceKind::Knight;
          same.push_back(v);
          v.promotion = PieceKind::Queen;
          same.push_back(v);
          v = m;
          v.flags = static_cast<std::uint8_t>(v.flags | Move::kCapture);
          v.captured = Piece(PieceKind::Rook, colour == 0 ? B : W);
          same.push_back(v);
          v = m;
          if (jump == 1) {
            v.flags = static_cast<std::uint8_t>(v.flags | Move::kBranching);
            same.push_back(v);
            v = m;
            v.to_timeline = -1;
            v.to_half_turn = 2;
            same.push_back(v);
            v = m;
            v.to_timeline = 0;
            v.to_half_turn = 4;  // a jump in time alone on one timeline
            same.push_back(v);
          } else {
            v.from_timeline = 3;
            v.to_timeline = 3;
            v.from_half_turn = 9;
            v.to_half_turn = 9;
            same.push_back(v);
          }
          v = m;
          v.piece = Piece(k, colour == 0 ? B : W);  // the piece's own colour is not read
          same.push_back(v);
          v = m;
          v.piece = Piece(k, c, true);
          same.push_back(v);
          for (const Move& x : same) {
            CHECK_EQ(HistoryTable::index(c, x), want);
            ++variants;
          }
        }
      }
    }
  }
  CHECK(std::all_of(seen.begin(), seen.end(), [](int n) { return n == 1; }));
  // A promoting pawn indexes as the pawn, by its destination.
  Move promote;
  promote.piece = Piece(PieceKind::Pawn, W);
  promote.to_square = 61;
  promote.from_square = 53;
  promote.flags = Move::kPromotion;
  promote.promotion = PieceKind::Queen;
  CHECK_EQ(HistoryTable::index(W, promote), ((0 * 12 + static_cast<std::size_t>(t5d::index_of(PieceKind::Pawn))) * 64 + 61) * 2 + 0);
  // No destination square: no cell, value 0, and an update changes nothing.
  Move none;
  none.piece = Piece(PieceKind::Knight, W);
  CHECK_EQ(HistoryTable::index(W, none), HistoryTable::kCells);
  HistoryTable t;
  t.update(W, none, 100, 16384);
  CHECK(t == HistoryTable{});
  CHECK_EQ(t.value(W, none), 0);
  // An update reaches its cell alone.
  t.update(W, promote, 500, 16384);
  CHECK_EQ(t.value(W, promote), 500);
  CHECK_EQ(std::count_if(t.cells().begin(), t.cells().end(), [](std::int16_t x) { return x != 0; }), 1);
  CHECK_EQ(t.value(B, promote), 0);
  t.clear();
  CHECK(t == HistoryTable{});
  std::printf("  history's %zu cells each reached once, at the design's index; %zu variants that differ only in what it does not read, each "
              "at the same cell\n",
              HistoryTable::kCells, variants);
  CHECK_EQ(HistoryTable::kCells, std::size_t{3072});
}

TEST(heuristics_the_layouts_limit_with_killers_or_history_on) {
  using fractal::BandLayout;
  const int levels = fractal::quiet_levels(true, 16384);
  CHECK_EQ(levels, 32771);
  CHECK_EQ(fractal::quiet_levels(false, 16384), 1);
  CHECK_EQ(fractal::quiet_levels(true, 1), 5);
  // The largest number of playable boards whose sums a double holds, for a set of L: the layout's
  // own answer, and the formula (min(n, 3) + 1) x H <= 2^53 worked again here.
  const auto fits = [](std::int64_t n, std::int64_t l) {
    const std::int64_t c = n * l + 1;
    const std::int64_t o = n * (c + fractal::kMaxCaptureKey) + 1;
    const std::int64_t h = (n + 1) * o;
    return (std::min<std::int64_t>(n, 3) + 1) * h <= fractal::kExactLimit;
  };
  const auto largest = [](int l) {
    int lo = 1;
    int hi = 1 << 20;
    while (lo < hi) {
      const int mid = lo + (hi - lo + 1) / 2;
      if (BandLayout::make(mid, l)) lo = mid; else hi = mid - 1;
    }
    return lo;
  };
  std::size_t checked = 0;
  for (const int l : {1, 5, 7, 2 * 128 + 3, 32771}) {
    const int n = largest(l);
    CHECK(fits(n, l));
    CHECK(!fits(n + 1, l));
    CHECK(BandLayout::make(n, l).has_value());
    CHECK(!BandLayout::make(n + 1, l).has_value());
    std::printf("  L = %d: up to %d playable boards\n", l, n);
    ++checked;
  }
  CHECK_EQ(largest(1), 131019);
  CHECK_EQ(largest(levels), 4095);
  CHECK(BandLayout::make(4095, levels).has_value());
  CHECK(!BandLayout::make(4096, levels).has_value());
  // A scorer refuses an order whose levels are neither 1 nor 2 x history_max + 3.
  const GameState s = start_of("Very Small");
  const fractal::OrderingValues ov = fractal::ordering_values(net1());
  QuietOrder bad;
  bad.levels = 17;
  bad.history_max = 16384;
  CHECK_THROWS_AS(OptionScorer(s, ov, fractal::ScoreRole::Below, {}, bad), std::invalid_argument);
  // ... and one that reads history within one level (its ranks would leave their band).
  const HistoryTable empty;
  QuietOrder one_level;
  one_level.history_max = 16384;
  one_level.history = &empty;
  CHECK_THROWS_AS(OptionScorer(s, ov, fractal::ScoreRole::Below, {}, one_level), std::invalid_argument);
  QuietOrder good;
  good.levels = fractal::quiet_levels(true, 7);
  good.history_max = 7;
  CHECK_NOTHROW(OptionScorer(s, ov, fractal::ScoreRole::Below, {}, good));
  // Named scorers: a temporary's layout would not outlive the check's reading of it.
  const OptionScorer with_order(s, ov, fractal::ScoreRole::Below, {}, good);
  const OptionScorer without(s, ov, fractal::ScoreRole::Below);
  CHECK_EQ(with_order.layout().quiet_levels, 17);
  CHECK_EQ(without.layout().quiet_levels, 1);
  CHECK_EQ(checked, std::size_t{5});
}

TEST(heuristics_quiet_ranks_every_option_in_its_band_sums_read_back_and_turns_in_order) {
  // On the sweep's positions, for history at its default bound and at 1, full of noise, and killers
  // made from the position's own quiet moves (with history, and on alone), the main scorer at the root's
  // role and below it: every option of every playable board scores in its band - a capture or promotion
  // C + key, a quiet move 1 + its rank on a mandatory board and -O + its rank on an optional one, its rank
  // 2 x history_max + 2 for a sub-move of the first killer, + 1 for the second's, else history_max + h
  // (h 0 with history off); the generator's turns read back exactly (the hinted count 0, the quiet moves
  // on optional boards, the capture), each sum the sum of its sub-moves' scores, in non-increasing order;
  // and with killers a quiet move of the first killer's ranks above one of the second's, which ranks above
  // every quiet move of history's.
  const fractal::OrderingValues ov = fractal::ordering_values(net1());
  std::size_t options = 0;
  std::size_t turns = 0;
  std::size_t positions_scored = 0;
  std::set<int> ranks;
  std::uint64_t killer_options = 0;
  for (const Pos& p : sampled(h_positions(), "quiet ranks and bands")) {
    const GameState& s = p.state;
    MoveList moves;
    generate_moves(s, moves);
    // Killers from the position's quiet moves: the first and third, then the second, fourth and first (a
    // sub-move held by both ranks as the first's).
    const std::vector<Move> quiet = quiet_options(s);
    KillerSlots killers;
    if (quiet.size() >= 4) {
      killers.record(std::vector<Move>{quiet[0], quiet[2]}, 4);
      killers.record(std::vector<Move>{quiet[1], quiet[3], quiet[0]}, 4);
    }
    for (const int most : {16384, 1}) {
      const HistoryTable noise = noisy_history(moves, s.to_move(), most, mix(static_cast<std::uint64_t>(most) + moves.size()));
      for (int arm = 0; arm < 6; ++arm) {
        const fractal::ScoreRole role = arm % 2 == 0 ? fractal::ScoreRole::Root : fractal::ScoreRole::Below;
        const bool with_history = arm < 4;  // arms 0, 1: history; 2, 3: history and killers; 4, 5: killers alone
        const bool with_killers = arm >= 2;
        QuietOrder order;
        order.levels = fractal::quiet_levels(true, most);
        order.history_max = most;
        order.history = with_history ? &noise : nullptr;
        order.killers = with_killers ? &killers : nullptr;
        const OptionScorer scorer(s, ov, role, {}, order);
        if (!scorer.fits()) continue;
        const fractal::BandLayout& l = scorer.layout();
        for (const Move& m : moves) {
          if (!s.playable_by_mover(m.from_timeline)) continue;
          const std::int64_t score = scorer.move_score(m, m.from_timeline);
          std::int64_t want = 0;
          if (m.capture() || m.promotes()) {
            want = l.capture + scorer.capture_key(m);
          } else {
            const int k = with_killers ? killers.rank_of(m) : 0;
            const int rank = k > 0 ? 2 * most + k : most + (with_history ? noise.value(s.to_move(), m) : 0);
            if (k > 0) ++killer_options;
            CHECK_EQ(scorer.quiet_rank(m), rank);
            if (rank < 0 || rank >= l.quiet_levels) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a quiet rank outside 0 .. L - 1");
            ranks.insert(rank);
            want = s.mandatory(m.from_timeline) ? 1 + rank : -l.optional + rank;
          }
          if (score != want) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": an option outside its band");
          ++options;
        }
        // The generator's turns: read back, each the sum of its sub-moves' scores, non-increasing.
        SearchBudget b = SearchBudget::nodes(100000 + moves.size());
        b.max_stored = 100000;
        TurnGenerator gen(s, scorer, TurnUnit::Successors, b);
        std::optional<std::int64_t> last;
        for (int k = 0; k < 64; ++k) {
          const std::optional<GeneratedTurn> t = gen.next();
          if (!t) break;
          const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
          REQUIRE(sum.has_value());
          std::int64_t parts = 0;
          int optional_quiet = 0;
          bool capture = false;
          for (const Move& m : t->moves) {
            parts += scorer.move_score(m, m.from_timeline);
            if (m.capture() || m.promotes()) capture = true;
            else if (s.playable_by_mover(m.from_timeline) && !s.mandatory(m.from_timeline)) ++optional_quiet;
          }
          if (*sum != parts) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a turn's sum is not its sub-moves' scores");
          const fractal::SumReading r = l.read(*sum);
          if (r.hinted != 0 || r.optional_quiet != optional_quiet || r.capture != capture) {
            t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a sum that does not read back");
          }
          if (last && *sum > *last) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the turns out of order");
          last = *sum;
          ++turns;
        }
      }
    }
    ++positions_scored;
  }
  std::printf("  %zu positions: %zu options in their bands (%llu killer sub-moves), %zu distinct quiet ranks, %zu turns read back in "
              "non-increasing order\n",
              positions_scored, options, static_cast<unsigned long long>(killer_options), ranks.size(), turns);
  CHECK(positions_scored >= floor_of(83, 6));
  CHECK(ranks.size() > 2);
  CHECK(killer_options > 0);
  CHECK(ranks.count(2 * 16384 + 2) == 1 && ranks.count(2 * 16384 + 1) == 1 && ranks.count(16384) == 1 && ranks.count(2 + 2) == 1);
  CHECK(turns > 0);
}

namespace {

// The positions searched to depth 3 for history's model: small enough at depth 3, with quiet cut-offs; the last,
// wide_position(2, 0, 5), where White plays two mandatory boards a turn, gives cut-offs by quiet turns of two sub-moves, and
// cut-offs by a turn that shares a sub-move with a quiet turn searched before it (the last reviews, E2's F3 and E3's F4: no
// other position of the model gives either; a probe of 15 December 2026: 63 and 33 at history_max 16,384, 62 and 27 at 1).
std::vector<Pos> model_positions() {
  std::vector<Pos> out;
  for (const char* name : {"Very Small, start", "Small, start", "Focused - Just Pawns, start", "Very Small, seed 501, turn 4", "Small, seed 505, turn 3",
                           "Focused - Just Brawns, seed 511, turn 2", "tempting: no candidate"}) {
    for (const Pos& p : positions()) {
      if (p.name == name) out.push_back(p);
    }
  }
  out.push_back({"wide_position(2, 0, 5)", wide_position(2, 0, 5)});
  return out;
}

// What the hook below saw.
struct ModelTally {
  std::size_t nodes = 0;
  std::size_t updates = 0;   // nodes whose generated quiet turn reached beta
  std::size_t maluses = 0;   // quiet turns lowered before it
  std::size_t hints_lowered = 0;  // ... of them a replayed hint, the node's first turn
  std::size_t multi = 0;     // cut-offs by a quiet turn of two or more sub-moves (the last reviews, E2's F3)
  std::size_t shared = 0;    // cut-offs by a turn that shares a sub-move with a quiet turn lowered before it (E3's F4)
  std::size_t rank_then_cut = 0;  // cut-offs at a node that skipped a turn by rank before them (E3's F5)
  std::size_t compared = 0;  // the search's table held equal to the model's
  std::size_t mismatched = 0;
};

// A hook that keeps its own HISTORY by the design's rule, from the reports alone (each node's quiet
// cut-off, the depth it searched at, and the turns it took), and holds the search's table equal to it
// at every node: so that history is updated where a generated quiet turn reaches beta at a node of the
// main search, by the cut-off's sub-moves up and then every earlier quiet turn's down, and nowhere else.
// The turns lowered are the model's own, rebuilt from the turns the node took before the cut-off (NodeReport::turns,
// whose last is the cutting turn), not read from the search's report of them (the last reviews, E3's F5: a turn skipped
// by rank and lowered went unseen); the search's report of them is held equal to them.
std::function<void(const NodeReport&)> history_model_hook(const Search*& self, HistoryTable& model, int most, ModelTally& tally,
                                                          const std::string& where) {
  return [&self, &model, most, &tally, where](const NodeReport& r) {
    ++tally.nodes;
    const auto fail = [&](const std::string& what) {
      if (tally.mismatched++ < 5) t5d_test::record_failure(__FILE__, __LINE__, where + ", ply " + std::to_string(r.ply) + ": " + what);
    };
    if (r.q >= 0 && (!r.quiet_cut.empty() || !r.quiet_before.empty())) fail("a q-node updated history");
    if (!r.quiet_cut.empty()) {
      if (r.end != NodeEnd::Cutoff) fail(std::string("history updated at a node that ended ") + fractal::node_end_name(r.end));
      if (!quiet_moves(r.quiet_cut)) fail("history's bonus to a turn that captures or promotes");
      if (r.searched_depth < 1) fail("history updated at depth 0");
      const int b = static_cast<int>(std::min<std::int64_t>(std::int64_t{r.searched_depth} * r.searched_depth, most));
      const Colour mover = r.state->to_move();
      if (r.turns.empty() || r.turns.back() != r.quiet_cut) fail("a quiet cut-off that is not the last turn the node took");
      std::vector<std::vector<Move>> lowered;
      for (std::size_t k = 0; k + 1 < r.turns.size(); ++k) {
        if (quiet_moves(r.turns[k])) lowered.push_back(r.turns[k]);
      }
      if (lowered != r.quiet_before) fail("the quiet turns the search lowered are not the quiet turns the node took before its cut-off");
      // The bonus first, then the malus (a sub-move of both ends as the malus leaves it).
      for (const Move& m : r.quiet_cut) model.update(mover, m, b, most);
      bool shares = false;
      for (const std::vector<Move>& t : lowered) {
        for (const Move& m : t) {
          model.update(mover, m, -b, most);
          if (std::find(r.quiet_cut.begin(), r.quiet_cut.end(), m) != r.quiet_cut.end()) shares = true;
        }
        ++tally.maluses;
      }
      if (shares) ++tally.shared;
      if (r.quiet_cut.size() >= 2) ++tally.multi;
      if (r.rank_skips > 0) ++tally.rank_then_cut;
      // A replayed hint is the node's first turn searched: when it is quiet, the first lowered.
      if (r.hint == fractal::HintUse::Replayed && quiet_moves(r.hint_moves)) {
        if (lowered.empty() || lowered.front() != r.hint_moves) fail("a quiet replayed hint not lowered before a quiet cut-off");
        else ++tally.hints_lowered;
      }
      ++tally.updates;
    } else if (!r.quiet_before.empty()) {
      fail("turns lowered with no cut-off");
    }
    ++tally.compared;
    if (!(self->history() == model)) fail("the search's history is not the model's");
  };
}

}  // namespace

TEST(heuristics_history_updated_where_a_generated_quiet_turn_cuts_off_and_nowhere_else) {
  // One Search with history on alone (and one with it at a bound of 1), quiescence 2, depth 3, over
  // several positions in turn: its history is kept across the runs and held at every node to a model
  // the hook keeps from the reports by the design's rule; no q-node updates it, no turn that captures or
  // promotes gains or loses by it; clear() empties it (a table or none), and with history off it stays
  // empty.
  ModelTally all;
  std::size_t nonzero_most = 0;
  for (const int most : {16384, 1}) {
    for (const std::size_t entries : {std::size_t{1} << 12, std::size_t{0}}) {
      SearchOptions o = with_history(2, true, true);
      o.history_max = most;
      o.table_entries = entries;
      HistoryTable model;
      const Search* self = nullptr;
      ModelTally tally;
      const std::string where = "history_max " + std::to_string(most) + (entries ? ", a table" : ", no table");
      SearchSeams seams;
      seams.on_node = history_model_hook(self, model, most, tally, where);
      Search search(net1(), o, seams);
      self = &search;
      for (const Pos& p : model_positions()) {
        (void)search.run(p.state, 3);
        if (!(search.history() == model)) t5d_test::record_failure(__FILE__, __LINE__, where + ", " + p.name + ": history after the run");
      }
      const auto nonzero = static_cast<std::size_t>(
          std::count_if(search.history().cells().begin(), search.history().cells().end(), [](std::int16_t x) { return x != 0; }));
      nonzero_most = std::max(nonzero_most, nonzero);
      std::printf("  %s: %zu nodes, %zu quiet cut-offs updated history (%zu by a turn of two or more sub-moves, %zu sharing a sub-move with a "
                  "turn lowered), %zu quiet turns lowered before them (%zu replayed hints), the table held to the model at every node; %zu cells not "
                  "0 after %zu runs\n",
                  where.c_str(), tally.nodes, tally.updates, tally.multi, tally.shared, tally.maluses, tally.hints_lowered, nonzero, model_positions().size());
      if (entries > 0) CHECK(tally.hints_lowered > 0);
      CHECK(tally.updates > 0);
      CHECK(tally.maluses > 0);
      // History's update of every sub-move of a cutting turn of two or more, and the bonus before the malus where a sub-move is in
      // both (at history_max 1 the order decides the cell: -1 one way, +1 the other).
      CHECK(tally.multi > 0);
      if (most == 1) CHECK(tally.shared > 0);
      CHECK(nonzero > 0);
      CHECK_EQ(tally.mismatched, std::size_t{0});
      // clear() empties it, with a table and without.
      search.clear();
      CHECK(search.history() == HistoryTable{});
      all.updates += tally.updates;
      all.hints_lowered += tally.hints_lowered;
      all.maluses += tally.maluses;
    }
  }
  // WITH RANK PRUNING ON (the last reviews, E3's F5: the malus given to a turn rank pruning skipped went unseen while the model
  // read the search's own list of the turns lowered): history on, board-rank pruning far from its defaults (rank_after 0,
  // rank_base 0), wide_position(2, 0, 5) at depth 3, quiescence 2; the model lowers the turns the node took, and a node that
  // skipped a turn by rank before a quiet cut-off is required.
  {
    SearchOptions o = with_history(2, true, true);
    o.rank_pruning = true;
    o.rank_after = 0;
    o.rank_base = 0;
    HistoryTable model;
    const Search* self = nullptr;
    ModelTally tally;
    const std::string where = "board-rank pruning on, rank_after 0, rank_base 0, wide_position(2, 0, 5)";
    SearchSeams seams;
    seams.on_node = history_model_hook(self, model, o.history_max, tally, where);
    Search search(net1(), o, seams);
    self = &search;
    (void)search.run(wide_position(2, 0, 5), 3);
    std::printf("  %s: %zu nodes, %zu quiet cut-offs updated history, %zu of them at a node that skipped a turn by rank before them, the table "
                "held to the model at every node\n",
                where.c_str(), tally.nodes, tally.updates, tally.rank_then_cut);
    CHECK(tally.rank_then_cut > 0);
    CHECK_EQ(tally.mismatched, std::size_t{0});
  }
  // WITH BRANCHES LAST ON (search.hpp), killers too: a quiet cut-off by a turn with a branching move moves history as any other
  // does, and such turns are met, though killers and history don't rank the move itself.
  {
    SearchOptions o = with_history(2, true, true);
    o.killers = true;
    o.branches_last_root = true;
    o.branches_last_below = true;
    HistoryTable model;
    const Search* self = nullptr;
    ModelTally tally;
    std::size_t branching = 0;
    const std::string where = "branches last and killers on";
    const std::function<void(const NodeReport&)> hook = history_model_hook(self, model, o.history_max, tally, where);
    const auto branches = [](const std::vector<Move>& t) { return std::any_of(t.begin(), t.end(), [](const Move& m) { return m.branching(); }); };
    SearchSeams seams;
    seams.on_node = [&](const NodeReport& r) {
      branching += static_cast<std::size_t>(branches(r.quiet_cut)) + static_cast<std::size_t>(std::count_if(r.quiet_before.begin(), r.quiet_before.end(), branches));
      hook(r);
    };
    Search search(net1(), o, seams);
    self = &search;
    for (const Pos& p : model_positions()) (void)search.run(p.state, 3);
    std::printf("  %s: %zu nodes, %zu quiet cut-offs updated history, %zu turns with a branching move among those raised and lowered, the table held to the model at every node\n",
                where.c_str(), tally.nodes, tally.updates, branching);
    CHECK(branching > 0);
    CHECK_EQ(tally.mismatched, std::size_t{0});
  }
  // At an IIR node history's b reads the depth the node SEARCHES at, d - 1 (the design's section 5; the review of
  // commits 4 and 5, finding 2): internal iterative reduction on with iir_min_depth 2 and deepening off, so that
  // every node at ply 1 (depth 2, no hint) reduces itself, and the model, which reads each report's searched depth,
  // holds the table at every node; quiet cut-offs at IIR nodes are reached.
  {
    SearchOptions o = with_history(2, true, true);
    o.iir = true;
    o.iir_min_depth = 2;
    o.deepen = false;
    HistoryTable model;
    const Search* self = nullptr;
    ModelTally tally;
    std::size_t at_iir = 0;
    const std::string where = "internal iterative reduction on, iir_min_depth 2, deepening off";
    const std::function<void(const NodeReport&)> model_hook = history_model_hook(self, model, o.history_max, tally, where);
    SearchSeams seams;
    seams.on_node = [&model_hook, &at_iir](const NodeReport& r) {
      if (r.iir && !r.quiet_cut.empty()) ++at_iir;
      model_hook(r);
    };
    Search search(net1(), o, seams);
    self = &search;
    for (const Pos& p : model_positions()) (void)search.run(p.state, 3);
    std::printf("  %s: %zu nodes, %zu quiet cut-offs updated history (%zu at IIR nodes), the table held to the model at every node\n", where.c_str(),
                tally.nodes, tally.updates, at_iir);
    CHECK(at_iir > 0);
    CHECK_EQ(tally.mismatched, std::size_t{0});
  }
  // History off: nothing is written, and the reports carry no cut-off of history's.
  {
    const SearchOptions o = with_history(2, true, false);
    const std::vector<Pos> list = model_positions();
    const Pos& p = list.front();
    const Run run = run_search(net1(), p.state, 3, o);
    for (const NodeLog& n : run.nodes) {
      if (!n.rep.quiet_cut.empty() || !n.rep.quiet_before.empty()) t5d_test::record_failure(__FILE__, __LINE__, "history off: a node updated it");
    }
    CHECK_EQ(run.out.counters.quiet_cutoffs, std::uint64_t{0});
    Search off(net1(), o);
    (void)off.run(p.state, 3);
    CHECK(off.history() == HistoryTable{});
  }
  CHECK(nonzero_most > 0);
  CHECK(all.updates > 0);
}

namespace {

// NM15 (a) with killers and history (the design's section 10): the candidate limit and the evasion cap off,
// every other switch of the heuristics off, history and killers both off, each on alone and both on, on
// `where` at the depths h_depths() gives up to `deepest` (they act only below the root, at depth 2 or
// more): the root's value is the reference's, EXACT and proven, no deeper cut, and every node's claim true
// (check_h_nodes). Both on once more, every position in turn by one Search with no table whose history
// depth-2 searches of model_positions() and every position before it filled (history full; the killers are
// cleared at each run). And quiescence is unchanged by them: every q-root not in check that the new Search
// with both on and the full-history one both reached with the same window returned the same result. The
// same comparison with the evasion cap at its default (the review of commits 2 and 3, H1): there an in-check
// q-node below a q-root searches the first quiescence_evasions evasions in the main scorer's order, so a
// q-root's VALUE may differ with history full and empty; its claims may not: every node of both searches is
// held by check_h_nodes, a q-root proven EXACT in both has the same value in both, and the q-roots whose
// values differ are counted and printed.
struct Nm15History {
  std::size_t compared = 0;
  std::size_t passed_over = 0;
  std::size_t q_roots_compared = 0;
  std::size_t capped_q_roots_compared = 0;  // the same, with the evasion cap at its default
  std::size_t capped_values_differ = 0;     // ... whose values differ (H1)
  std::size_t capped_proven_differ = 0;     // ... whose proven bits differ
  std::uint64_t quiet_cutoffs = 0;
  std::uint64_t killer_hits = 0;
  HTally all;
};

Nm15History nm15_a_history(const std::vector<Pos>& where_from, int deepest) {
  Nm15History out;
  SearchOptions warm_options = with_history(2, false, true);
  warm_options.killers = true;
  warm_options.quiescence_evasions = 0;
  warm_options.table_entries = 0;
  // The warm Search logs its nodes into `logging` while it is set.
  std::vector<NodeLog>* logging = nullptr;
  SearchSeams warm_seams;
  warm_seams.on_node = [&logging](const NodeReport& r) {
    if (logging == nullptr) return;
    logging->push_back({*r.state, r});
    logging->back().rep.state = nullptr;
  };
  Search warm(net1(), warm_options, warm_seams);
  for (const Pos& p : model_positions()) (void)warm.run(p.state, 2);
  // The same with the evasion cap at its default (H1).
  SearchOptions warm_capped_options = warm_options;
  warm_capped_options.quiescence_evasions = SearchOptions{}.quiescence_evasions;
  Search warm_capped(net1(), warm_capped_options, warm_seams);
  for (const Pos& p : model_positions()) (void)warm_capped.run(p.state, 2);
  for (const Pos& p : where_from) {
    for (const int depth : h_depths(p, deepest)) {
      SearchOptions base = with_history(2, false, false);
      base.quiescence_evasions = 0;
      int want = 0;
      try {
        QReference& ref = qreference(1, ref_of(base));
        ref.limit(4 * kHRefCap);
        want = ref.value(p.state, depth, 0);
      } catch (const RefTooBig&) {
        ++out.passed_over;
        continue;
      }
      std::map<std::tuple<std::uint64_t, Value, Value>, SearchResult> fresh_q_roots;
      for (int k = 0; k < 5; ++k) {
        SearchOptions o = base;
        o.history = k == 1 || k >= 3;
        o.killers = k >= 2;
        const char* arm[] = {", both off", ", history on", ", killers on", ", both on", ", both on, history full"};
        const std::string where = p.name + ", depth " + std::to_string(depth) + arm[k];
        Run run;
        if (k < 4) {
          run = run_search(net1(), p.state, depth, o);
        } else {
          logging = &run.nodes;
          run.out = warm.run(p.state, depth);
          logging = nullptr;
        }
        ++out.compared;
        out.quiet_cutoffs += run.out.counters.quiet_cutoffs;
        out.killer_hits += run.out.counters.killer_hits;
        if (run.out.result.value != want || run.out.result.bound != Bound::Exact || !run.out.result.proven) {
          t5d_test::record_failure(__FILE__, __LINE__,
                                   where + ": the root's " + fractal::bound_name(run.out.result.bound) + " " + std::to_string(run.out.result.value) +
                                       (run.out.result.proven ? " proven" : " unproven") + ", the reference " + std::to_string(want));
        }
        if (run.out.counters.table_cuts_deeper != 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": a deeper cut");
        check_outcome(run.out, p.state, where);
        out.all.add(check_h_nodes(run.nodes, 1, o, where));
        for (const NodeLog& n : run.nodes) {
          if (n.rep.q != o.quiescence_turns || n.rep.in_check != 0 || n.rep.end == NodeEnd::Refused) continue;
          const auto key = std::make_tuple(n.state.zobrist(), n.rep.alpha, n.rep.beta);
          if (k == 3) {
            fresh_q_roots.emplace(key, n.rep.result);
          } else if (k == 4) {
            const auto it = fresh_q_roots.find(key);
            if (it == fresh_q_roots.end()) continue;
            ++out.q_roots_compared;
            if (!(it->second == n.rep.result)) t5d_test::record_failure(__FILE__, __LINE__, where + ": a q-root's result differs with history full");
          }
        }
      }
      // H1: the evasion cap at its default, both on, a new Search and the full-history one.
      std::map<std::tuple<std::uint64_t, Value, Value>, SearchResult> capped_fresh;
      for (int k = 0; k < 2; ++k) {
        const std::string where = p.name + ", depth " + std::to_string(depth) + ", both on, the evasion cap at its default" + (k == 1 ? ", history full" : "");
        Run run;
        if (k == 0) {
          run = run_search(net1(), p.state, depth, warm_capped_options);
        } else {
          logging = &run.nodes;
          run.out = warm_capped.run(p.state, depth);
          logging = nullptr;
        }
        check_outcome(run.out, p.state, where);
        out.all.add(check_h_nodes(run.nodes, 1, warm_capped_options, where));
        for (const NodeLog& n : run.nodes) {
          if (n.rep.q != warm_capped_options.quiescence_turns || n.rep.in_check != 0 || n.rep.end == NodeEnd::Refused) continue;
          const auto key = std::make_tuple(n.state.zobrist(), n.rep.alpha, n.rep.beta);
          if (k == 0) {
            capped_fresh.emplace(key, n.rep.result);
            continue;
          }
          const auto it = capped_fresh.find(key);
          if (it == capped_fresh.end()) continue;
          ++out.capped_q_roots_compared;
          const SearchResult& a = it->second;
          const SearchResult& b = n.rep.result;
          if (a.value != b.value) ++out.capped_values_differ;
          if (a.proven != b.proven) ++out.capped_proven_differ;
          if (a.proven && b.proven && a.bound == Bound::Exact && b.bound == Bound::Exact && a.value != b.value) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": a q-root proven EXACT at two values with history full and empty");
          }
        }
      }
    }
  }
  drop_qreferences();
  return out;
}

void print_nm15_history(const char* what, const Nm15History& r) {
  std::printf("  NM15 (a) %s, killers and history both off, each on, both on and both with history full: %zu roots equal to the reference, "
              "exact and proven (%zu passed over); %zu nodes, %zu claims held (%zu past the cap); %llu quiet cut-offs, %llu killer sub-moves "
              "scored; %zu q-roots not in check equal with history full and empty; with the evasion cap at its default %zu q-roots "
              "compared, %zu values and %zu proven bits differing, no proven EXACT value differing\n",
              what, r.compared, r.passed_over, r.all.nodes, r.all.claims, r.all.too_big, static_cast<unsigned long long>(r.quiet_cutoffs),
              static_cast<unsigned long long>(r.killer_hits), r.q_roots_compared, r.capped_q_roots_compared, r.capped_values_differ,
              r.capped_proven_differ);
}

// The positions of NM15 (a)'s default case: model_positions() and four built ones, each at depth 2 (the
// honesty sweep's deep_positions()).
std::vector<Pos> nm15_history_positions() { return deep_positions(); }

}  // namespace

TEST(heuristics_nm15_a_history_on_and_off_the_root_equals_the_reference) {
  // On eleven positions at depth 2 (the long case below: every position). A short list each of whose
  // elements is ten searches: a sanitiser build takes every kSanitiserNe4Stride-th from the first (the
  // seventh delegate's rule for short lists; 4 of 11).
  const Nm15History r = nm15_a_history(sampled(nm15_history_positions(), "NM15 (a), history", {}, kSanitiserNe4Stride), 2);
  print_nm15_history("on eleven positions", r);
  CHECK(r.compared >= floor_of(50, 16));
  CHECK(r.quiet_cutoffs > 0);
  CHECK(r.killer_hits > 0);
  CHECK(r.q_roots_compared > 0);
  CHECK(r.capped_q_roots_compared > 0);
  CHECK(r.all.claims > 0);
}

TEST(long_heuristics_nm15_a_history_on_and_off_on_every_position) {
  const Nm15History r = nm15_a_history(h_positions(), 2);
  print_nm15_history("on every position", r);
  CHECK(r.compared >= 5 * 83);
  CHECK(r.quiet_cutoffs > 0);
  CHECK(r.killer_hits > 0);
  CHECK(r.q_roots_compared > 0);
}

// ==== Each switch off: the search before it, node for node ===================================================

namespace {

// The digest of every counter and the outcome (digest_all) of the search with HISTORY ON and every other
// switch of the heuristics off, test net 1, the options of kSwitchesOff, quiescence 2 and 0, on each of
// positions() at h_depths()' deepest. Recorded on 7 December 2026 from the history commit by running
// this case and copying the `history alone:` lines it prints. With killers off, every later commit's
// search with history on alone must reproduce them; they move only if history itself changes.
struct HistoryAlone {
  const char* name;
  std::uint64_t q2;
  std::uint64_t q0;
};
const HistoryAlone kHistoryAlone[] = {
    {"Very Small, start", 7868472026580027179ULL, 8436010538801614399ULL},
    {"Very Small - Open, start", 2030313754740035843ULL, 6397499731939593509ULL},
    {"Small, start", 11083762216426979860ULL, 2800498946827347914ULL},
    {"Focused - Just Kings, start", 17321218203408376679ULL, 13538011773829955587ULL},
    {"Focused - Just Pawns, start", 9954282010842510560ULL, 17025021075043126581ULL},
    {"Focused - Just Brawns, start", 2054918062562204331ULL, 6008242993320668808ULL},
    {"Very Small, seed 501, turn 1", 12806743531418403643ULL, 15054011251609763842ULL},
    {"Very Small, seed 501, turn 2", 7130865882512698596ULL, 9009978197849981132ULL},
    {"Very Small, seed 501, turn 3", 12125876887914857742ULL, 14793505018838903642ULL},
    {"Very Small, seed 501, turn 4", 1794574608129859314ULL, 928555558319639134ULL},
    {"Very Small, seed 501, turn 5", 10001241577645906170ULL, 6479828127982284740ULL},
    {"Very Small, seed 501, turn 6", 9880458559599561750ULL, 15067897496888080140ULL},
    {"Very Small, seed 502, turn 1", 1474374415935434409ULL, 7976402509774075737ULL},
    {"Very Small, seed 502, turn 2", 4228344699495089552ULL, 4705974963215688244ULL},
    {"Very Small, seed 502, turn 3", 15193640797058562436ULL, 8066551832492324981ULL},
    {"Very Small, seed 502, turn 4", 7575775594679298942ULL, 15036001445878450048ULL},
    {"Very Small, seed 502, turn 5", 17783038269482174602ULL, 14956400376054416906ULL},
    {"Very Small, seed 502, turn 6", 1160405171692139300ULL, 6411434258343714846ULL},
    {"Very Small - Open, seed 503, turn 1", 6881156685109756173ULL, 13518141569623321431ULL},
    {"Very Small - Open, seed 503, turn 2", 8103535234247448467ULL, 12607658032682126161ULL},
    {"Very Small - Open, seed 503, turn 3", 7643318703660191881ULL, 18429598197505075955ULL},
    {"Very Small - Open, seed 503, turn 4", 14890943903836339601ULL, 10914958017472387181ULL},
    {"Very Small - Open, seed 503, turn 5", 3172053950668940144ULL, 4791273873110428265ULL},
    {"Very Small - Open, seed 503, turn 6", 7038187131318444477ULL, 10539125520688595281ULL},
    {"Very Small - Open, seed 504, turn 1", 9797795813831167091ULL, 14144955593805248950ULL},
    {"Very Small - Open, seed 504, turn 2", 17699209180641917116ULL, 5506222188359514899ULL},
    {"Very Small - Open, seed 504, turn 3", 14210554936526004372ULL, 974234035745548796ULL},
    {"Very Small - Open, seed 504, turn 4", 7226319485159412689ULL, 12541450921952861877ULL},
    {"Very Small - Open, seed 504, turn 5", 10050522374767328158ULL, 5073487868834250640ULL},
    {"Very Small - Open, seed 504, turn 6", 16614741617071027679ULL, 12219207073003927581ULL},
    {"Small, seed 505, turn 1", 7707603878885579368ULL, 9600853427801015410ULL},
    {"Small, seed 505, turn 2", 11630886727336315813ULL, 97429548314342803ULL},
    {"Small, seed 505, turn 3", 17915321495535022365ULL, 6428567239715040095ULL},
    {"Small, seed 505, turn 4", 15648554107147725720ULL, 446146781895336392ULL},
    {"Small, seed 505, turn 5", 9088181011129611075ULL, 13086615935031143578ULL},
    {"Small, seed 505, turn 6", 16837143639506895933ULL, 12016044533989515119ULL},
    {"Small, seed 506, turn 1", 17139846517816695910ULL, 10132687170644859915ULL},
    {"Small, seed 506, turn 2", 5118771019884085454ULL, 4626858340145620958ULL},
    {"Small, seed 506, turn 3", 2305540386469830757ULL, 5311958333109295824ULL},
    {"Small, seed 506, turn 4", 4531427506480705914ULL, 7849832705003397731ULL},
    {"Small, seed 506, turn 5", 7103413912151938220ULL, 18319889400967838900ULL},
    {"Small, seed 506, turn 6", 6677281779794273814ULL, 14452406174866558352ULL},
    {"Focused - Just Kings, seed 507, turn 1", 15376525360652376772ULL, 516244121454030916ULL},
    {"Focused - Just Kings, seed 507, turn 2", 2097305936023848845ULL, 14742028867732298309ULL},
    {"Focused - Just Kings, seed 507, turn 3", 2362710350027819347ULL, 7495616119875381379ULL},
    {"Focused - Just Kings, seed 507, turn 4", 2996554882175215967ULL, 10276400810653338764ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 15376525360652376772ULL, 516244121454030916ULL},
    {"Focused - Just Kings, seed 508, turn 2", 2097305936023848845ULL, 14742028867732298309ULL},
    {"Focused - Just Kings, seed 508, turn 3", 14238178969061259820ULL, 17386754607060497828ULL},
    {"Focused - Just Kings, seed 508, turn 4", 1179702501016029866ULL, 1693508285069727418ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14760295938705188739ULL, 9250733305048306431ULL},
    {"Focused - Just Kings, seed 508, turn 6", 204574818354323975ULL, 2370003485563480795ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 12855661529540422814ULL, 12117436690282405768ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 14283908650614866382ULL, 15808036521100986066ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 4902283317627247532ULL, 17098944563035882960ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 15977246604008337287ULL, 16004432857058965857ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 16336954597664800333ULL, 14006860412138958912ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 15611507529134589846ULL, 16299682481088632986ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 1890964150380755865ULL, 10360163663564953066ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 6653439492824678513ULL, 10812755919670220248ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 16981486592500268445ULL, 967455411008628375ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 18141933945842595488ULL, 6859528980499827663ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 4239737254601977841ULL, 11132874258636236179ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 10192453634604188827ULL, 10454092476428625879ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 15513283561019217268ULL, 1367521399457106926ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 16780469914028465236ULL, 12298966583073847961ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 3480266806684424016ULL, 13860851483645009084ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 5201674792103318323ULL, 11993475387322901534ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 5430212695569658734ULL, 2762427452924732579ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 11588703738765862387ULL, 12263827528023915108ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 17069142041318045321ULL, 15999047840120550632ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 3053133108802912913ULL, 11460197229490247947ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 13109651256332036425ULL, 1726958580454232366ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6659672494521179858ULL, 16530726259367427992ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 6166039916945997742ULL},
    {"tempting: no candidate", 2764523237320357918ULL, 8041349785024218641ULL},
    {"tempting: mated candidates", 10566082204137924025ULL, 17216193831969602507ULL},
    {"an optional board for each side", 11335328092888686257ULL, 10782836200806783403ULL},
};

}  // namespace

TEST(heuristics_history_alone_is_the_history_commits_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kHistoryAlone), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t quiet_cutoffs = 0;
  for (const Pos& p : sampled(list, "history alone, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kHistoryAlone[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      const SearchOptions o = with_history(k == 0 ? 2 : 0, true, true);
      Search search(net1(), o);
      const SearchOutcome out = search.run(at.state, h_depths(at).back());
      got[k] = digest_all(out, at.state.multiverse().even());
      quiet_cutoffs += out.counters.quiet_cutoffs;
    }
    std::printf("  history alone: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(), static_cast<unsigned long long>(got[0]),
                static_cast<unsigned long long>(got[1]));
    if (got[0] != kHistoryAlone[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the history commit's search");
    if (got[1] != kHistoryAlone[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the history commit's search");
    ++compared;
  }
  std::printf("  %zu positions searched with history on alone under quiescence 2 and 0: each the history commit's search, node for node, "
              "%llu quiet cut-offs\n",
              compared, static_cast<unsigned long long>(quiet_cutoffs));
  CHECK(compared >= floor_of(82, 6));
  CHECK(quiet_cutoffs > 0);
}


// ==== Killers (the design's section 3, "KILLERS") ==============================================================

TEST(heuristics_killers_the_last_two_distinct_quiet_turns_each_its_first_killer_moves_sub_moves) {
  // KillerSlots by hand, on moves of a real position: recorded, a new one equal to the first changes
  // nothing, else the first becomes the second; each holds its turn's first `keep` sub-moves in the turn's
  // order; a sub-move of the first ranks 2, of the second 1, else 0, the first's taken where both hold it.
  const GameState s = start_of("Standard");
  const std::vector<Move> q = quiet_options(s);
  REQUIRE(q.size() >= 10);
  const std::vector<Move> a{q[0], q[1], q[2]};
  const std::vector<Move> b{q[3], q[4]};
  const std::vector<Move> c{q[5], q[6], q[7], q[8], q[9]};
  KillerSlots k;
  CHECK_EQ(k.rank_of(q[0]), 0);
  CHECK_EQ(k.first.held, 0);
  k.record(a, 4);
  CHECK_EQ(k.first.held, 3);
  CHECK_EQ(k.second.held, 0);
  CHECK_EQ(k.rank_of(q[0]), 2);
  CHECK_EQ(k.rank_of(q[2]), 2);
  CHECK_EQ(k.rank_of(q[3]), 0);
  // The same turn again: nothing changes (the second stays empty).
  const KillerSlots before = k;
  k.record(a, 4);
  CHECK(k == before);
  CHECK_EQ(k.second.held, 0);
  k.record(b, 4);
  CHECK_EQ(k.rank_of(q[3]), 2);
  CHECK_EQ(k.rank_of(q[0]), 1);
  CHECK_EQ(k.second.held, 3);
  // b again: nothing; then a again: a first, b second (a is not the first, so it is a new killer).
  k.record(b, 4);
  CHECK_EQ(k.rank_of(q[3]), 2);
  CHECK_EQ(k.rank_of(q[0]), 1);
  k.record(a, 4);
  CHECK_EQ(k.rank_of(q[0]), 2);
  CHECK_EQ(k.rank_of(q[3]), 1);
  // A turn of five sub-moves keeps its first four, in its order; the second is the old first.
  k.record(c, 4);
  CHECK_EQ(k.first.held, 4);
  for (int i = 0; i < 4; ++i) CHECK(k.first.moves[static_cast<std::size_t>(i)] == c[static_cast<std::size_t>(i)]);
  CHECK_EQ(k.rank_of(q[9]), 0);  // its fifth sub-move is not held
  CHECK_EQ(k.rank_of(q[8]), 2);
  CHECK_EQ(k.rank_of(q[0]), 1);
  CHECK_EQ(k.rank_of(q[3]), 0);  // b is gone: two killers a ply
  // The same first four sub-moves with another fifth are the same killer: nothing changes.
  const KillerSlots kept = k;
  std::vector<Move> c2 = c;
  c2[4] = q[1];
  k.record(c2, 4);
  CHECK(k == kept);
  // keep 1 and keep 8 (the bounds); a sub-move held by both ranks as the first's.
  KillerSlots one;
  one.record(c, 1);
  CHECK_EQ(one.first.held, 1);
  CHECK_EQ(one.rank_of(q[5]), 2);
  CHECK_EQ(one.rank_of(q[6]), 0);
  KillerSlots eight;
  eight.record(c, 8);
  CHECK_EQ(eight.first.held, 5);
  eight.record(std::vector<Move>{q[5], q[0]}, 8);
  CHECK_EQ(eight.rank_of(q[5]), 2);
  CHECK_EQ(eight.rank_of(q[9]), 1);
  // An empty turn records nothing; clear() empties both.
  KillerSlots none;
  none.record(std::vector<Move>{}, 4);
  CHECK(none == KillerSlots{});
  eight.clear();
  CHECK(eight == KillerSlots{});
  std::printf("  killers by hand on %zu quiet moves of Standard's start: recorded, kept when equal to the first, the first moved to the second, "
              "the first killer_moves sub-moves held in order, ranks 2, 1 and 0\n",
              q.size());
}

namespace {

// Every option a generator of `s` asks its scorer to score on the board the move leaves (the generator lists its moves itself:
// a jump's J6 twin among them, which generate_moves' list does not hold).
class OptionRecorder final : public t5d::TurnScorer {
 public:
  double leave(int) const override { return 0; }
  double move(const Move& m, int timeline) const override {
    if (timeline == m.from_timeline) moves.push_back(m);
    return 0;
  }
  mutable std::vector<Move> moves;
};

std::vector<Move> scored_options(const GameState& s) {
  const OptionRecorder recorder;
  const TurnGenerator gen(s, recorder, TurnUnit::Successors);
  return recorder.moves;
}

// What the killers' hook saw.
struct KillerTally {
  std::size_t nodes = 0;
  std::size_t records = 0;       // nodes whose generated quiet turn reached beta: a killer recorded
  std::size_t hit_nodes = 0;     // nodes whose scorers scored a killer sub-move
  std::uint64_t hits = 0;        // options scored as killer sub-moves
  std::size_t could_hit = 0;     // nodes with a quiet move of the mover's equal to a sub-move of their ply's killers
  std::size_t mismatched = 0;
};

// A hook that keeps its own KILLERS by the design's rule, from the reports alone (each node's quiet
// cut-off, at its ply), cleared at each run's start, and holds the search's killers equal to it at every
// node, every ply; no q-node records one; and a node whose scorers scored a killer sub-move has a quiet
// move of the mover's equal to a sub-move held for its own ply (a killer read from another ply is the
// opponent's, and never matches).
std::function<void(const NodeReport&)> killer_model_hook(const Search*& self, std::vector<KillerSlots>& model, int keep, KillerTally& tally,
                                                         const std::string& where) {
  return [&self, &model, keep, &tally, where](const NodeReport& r) {
    ++tally.nodes;
    const auto fail = [&](const std::string& what) {
      if (tally.mismatched++ < 5) t5d_test::record_failure(__FILE__, __LINE__, where + ", ply " + std::to_string(r.ply) + ": " + what);
    };
    const auto ply = static_cast<std::size_t>(r.ply);
    REQUIRE(ply < model.size());
    // Read before this node's own record: what its scorers read.
    const KillerSlots& seen = model[ply];
    if (seen.first.held > 0) {
      bool can = false;
      for (const Move& m : quiet_options(*r.state)) can = can || seen.rank_of(m) > 0;
      if (can) ++tally.could_hit;
      // (The options a node's scorer scores are its generator's: a hit on none of generate_moves' quiet moves is held against
      // the generator's own options; wide_position(2, 0, 5), added to model_positions() by the last reviews, reached one.)
      if (r.killer_hits > 0 && !can) {
        for (const Move& m : scored_options(*r.state)) {
          if (!m.capture() && !m.promotes()) can = can || seen.rank_of(m) > 0;
        }
      }
      if (r.killer_hits > 0 && !can) fail("a killer sub-move scored that its ply's killers do not hold");
    } else if (r.killer_hits > 0) {
      fail("a killer sub-move scored at a ply with no killer");
    }
    tally.hits += r.killer_hits;
    if (r.killer_hits > 0) ++tally.hit_nodes;
    if (!r.quiet_cut.empty()) {
      if (r.q >= 0) fail("a q-node recorded a killer");
      if (r.end != NodeEnd::Cutoff) fail(std::string("a killer recorded at a node that ended ") + fractal::node_end_name(r.end));
      if (!quiet_moves(r.quiet_cut)) fail("a killer that captures or promotes");
      model[ply].record(r.quiet_cut, keep);
      ++tally.records;
    }
    // The node's own ply's killers, the only ones it may change (every ply's at each run's end).
    if (!(self->killers(r.ply) == model[ply])) fail("the search's killers of its ply are not the model's");
  };
}

}  // namespace

TEST(heuristics_killers_recorded_where_history_is_updated_at_their_ply_and_cleared_at_each_run) {
  // One Search with killers on (history on and off), quiescence 2, depth 3, over several positions in turn:
  // its killers held to a model the hook keeps from the reports by the design's rule and empties at each
  // run's start - at every node its own ply's, and every ply's at each run's end; a killer sub-move scored
  // only where its own ply's killers hold one. killer_moves at its default (4) and at its bounds (1 and 8).
  // The eight positions of history's model (a sanitiser build: every kSanitiserNe4Stride-th, three; each
  // element is seven searches).
  const std::vector<Pos> sample = sampled(model_positions(), "the killers' model", {}, kSanitiserNe4Stride);
  KillerTally all;
  for (const int keep : {4, 1, 8}) {
    for (const bool history : {true, false}) {
      SearchOptions o = with_history(2, true, history);
      o.killers = true;
      o.killer_moves = keep;
      std::vector<KillerSlots> model(static_cast<std::size_t>(fractal::kMaxPly) + 1);
      const Search* self = nullptr;
      KillerTally tally;
      const std::string where = "killer_moves " + std::to_string(keep) + (history ? ", history on" : ", history off");
      SearchSeams seams;
      seams.on_node = killer_model_hook(self, model, keep, tally, where);
      Search search(net1(), o, seams);
      self = &search;
      for (const Pos& p : sample) {
        for (KillerSlots& k : model) k.clear();  // run() clears them
        const std::uint64_t hits_before = tally.hits;
        const SearchOutcome out = search.run(p.state, 3);
        CHECK_EQ(out.counters.killer_hits, tally.hits - hits_before);  // the counter is the reports' sum
        for (int q = 0; q <= fractal::kMaxPly; ++q) {
          if (!(search.killers(q) == model[static_cast<std::size_t>(q)])) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ", " + p.name + ": the search's killers of ply " + std::to_string(q) + " at the run's end");
            break;
          }
        }
      }
      std::printf("  %s: %zu nodes, %zu killers recorded, %llu options scored as killer sub-moves at %zu nodes (%zu nodes could), every "
                  "node's killers the model's\n",
                  where.c_str(), tally.nodes, tally.records, static_cast<unsigned long long>(tally.hits), tally.hit_nodes, tally.could_hit);
      CHECK(tally.records > 0);
      CHECK(tally.hits > 0);
      CHECK_EQ(tally.mismatched, std::size_t{0});
      search.clear();
      for (int p = 0; p <= fractal::kMaxPly; ++p) {
        if (!(search.killers(p) == KillerSlots{})) t5d_test::record_failure(__FILE__, __LINE__, where + ": clear() left a killer");
      }
      all.records += tally.records;
      all.hits += tally.hits;
    }
  }
  // With branches last on (search.hpp): a quiet turn that branches is recorded as any other is.
  {
    SearchOptions o = with_history(2, true, true);
    o.killers = true;
    o.branches_last_root = true;
    o.branches_last_below = true;
    std::vector<KillerSlots> model(static_cast<std::size_t>(fractal::kMaxPly) + 1);
    const Search* self = nullptr;
    KillerTally tally;
    std::size_t branching = 0;
    const std::string where = "killer_moves 4, history and branches last on";
    const std::function<void(const NodeReport&)> hook = killer_model_hook(self, model, o.killer_moves, tally, where);
    SearchSeams seams;
    seams.on_node = [&](const NodeReport& r) {
      if (std::any_of(r.quiet_cut.begin(), r.quiet_cut.end(), [](const Move& m) { return m.branching(); })) ++branching;
      hook(r);
    };
    Search search(net1(), o, seams);
    self = &search;
    for (const Pos& p : sample) {
      for (KillerSlots& k : model) k.clear();
      (void)search.run(p.state, 3);
    }
    std::printf("  %s: %zu nodes, %zu killers recorded, %zu of them with a branching move, every node's killers the model's\n", where.c_str(), tally.nodes, tally.records, branching);
    CHECK(tally.records > 0);
    CHECK(branching >= floor_of(1, 0));
    CHECK_EQ(tally.mismatched, std::size_t{0});
  }
  // Cleared at run, history off and no table: a Search that has run other searches gives the same search as
  // a new one, though it was not cleared.
  std::size_t compared = 0;
  for (const Pos& p : sample) {
    SearchOptions o = with_history(2, true, false);
    o.killers = true;
    o.table_entries = 0;
    Search fresh(net1(), o);
    const SearchOutcome a = fresh.run(p.state, 3);
    Search used(net1(), o);
    for (const Pos& other : sample) (void)used.run(other.state, 3);
    const SearchOutcome b = used.run(p.state, 3);
    if (!same(a, b)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": killers kept from an earlier run");
    ++compared;
  }
  // Killers off: none is recorded or scored.
  {
    const std::vector<Pos> list = model_positions();
    const Run run = run_search(net1(), list.front().state, 3, with_history(2, true, false));
    CHECK_EQ(run.out.counters.killer_hits, std::uint64_t{0});
    for (const NodeLog& n : run.nodes) {
      if (!n.rep.quiet_cut.empty() || n.rep.killer_hits != 0) t5d_test::record_failure(__FILE__, __LINE__, "killers off: a killer recorded or read");
    }
  }
  std::printf("  %zu searches by a Search not cleared, history off and no table: each a new Search's; %zu killers recorded and %llu killer "
              "sub-moves scored in all\n",
              compared, all.records, static_cast<unsigned long long>(all.hits));
  CHECK_EQ(compared, sample.size());
}

// ==== A killer of a turn of more sub-moves than it keeps (the review of commits 2 and 3, H2) ======================

TEST(heuristics_killers_a_cut_off_by_a_turn_of_more_sub_moves_than_killer_moves_keeps_its_first) {
  // Killers on alone with killer_moves 1, depth 2, on two positions where White plays two mandatory boards a
  // turn (wide_position(2, 0, seed): seeds 5 and 6, quiescence 0 and 2), so that quiet turns of two sub-moves
  // cut off below the root. Each such cut-off is counted in quiet_cutoffs_over_killer_size, and the killer it
  // recorded at its node's ply holds exactly its first sub-move (read from the node's own hook, as the node
  // ends). Nothing else in the suite reaches a cut-off by a quiet turn of more than one sub-move: every position
  // of positions() plays one board a turn at depth 2 (recorded on 8 December 2026: no such cut-off at all).
  std::uint64_t over = 0;
  std::uint64_t cutoffs = 0;
  std::size_t held = 0;  // nodes whose quiet cut had more sub-moves than the killer keeps, checked
  for (const std::uint64_t seed : {std::uint64_t{5}, std::uint64_t{6}}) {
    for (const int turns : {0, 2}) {
      SearchOptions o = h_options(turns, true);
      o.set_heuristics(false);
      o.killers = true;
      o.killer_moves = 1;
      const Search* watched = nullptr;
      const std::string where = "wide_position(2, 0, " + std::to_string(seed) + "), quiescence " + std::to_string(turns);
      SearchSeams seams;
      seams.on_node = [&watched, &held, &where](const NodeReport& rep) {
        if (rep.quiet_cut.size() <= 1 || watched == nullptr) return;
        ++held;
        const KillerSlots& k = watched->killers(rep.ply);
        if (k.first.held != 1 || !(k.first.moves[0] == rep.quiet_cut.front())) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": the killer of a cut by a turn of " + std::to_string(rep.quiet_cut.size()) +
                                                           " sub-moves does not hold exactly its first");
        }
      };
      Search search(net1(), o, seams);
      watched = &search;
      const SearchOutcome out = search.run(wide_position(2, 0, seed), 2);
      check_outcome(out, wide_position(2, 0, seed), where);
      over += out.counters.quiet_cutoffs_over_killer_size;
      cutoffs += out.counters.quiet_cutoffs;
    }
  }
  std::printf("  %llu of %llu quiet cut-offs by a turn of more sub-moves than killer_moves (1); %zu such nodes, each killer its turn's first "
              "sub-move\n",
              static_cast<unsigned long long>(over), static_cast<unsigned long long>(cutoffs), held);
  CHECK(over > 0);
  CHECK_EQ(static_cast<std::uint64_t>(held), over);
}

// ==== The chain digest: history and killers on (the amendment's item B.6) ======================================

namespace {

// The digest of every counter and the outcome (digest_all) of the search with HISTORY AND KILLERS ON and
// every other switch of the heuristics off, test net 1, the options of kSwitchesOff, quiescence 2 and 0, on
// each of positions() at h_depths()' deepest. Recorded on 8 December 2026 from the killers commit by running
// this case and copying the `history and killers:` lines it prints. Each later commit's search with history
// and killers on and its own switch off must reproduce them; they move only if killers or history change.
// (History alone, killers off, is held to the history commit's digests by
// heuristics_history_alone_is_the_history_commits_search_node_for_node.)
const HistoryAlone kHistoryKillers[] = {
    {"Very Small, start", 7868472026580027179ULL, 8436010538801614399ULL},
    {"Very Small - Open, start", 16850442115100414715ULL, 17786484201950548380ULL},
    {"Small, start", 11083762216426979860ULL, 17336031205279504413ULL},
    {"Focused - Just Kings, start", 17321218203408376679ULL, 13538011773829955587ULL},
    {"Focused - Just Pawns, start", 6016796437030832609ULL, 13606781132571285924ULL},
    {"Focused - Just Brawns, start", 3641583164627476163ULL, 11369977186027745453ULL},
    {"Very Small, seed 501, turn 1", 12806743531418403643ULL, 15054011251609763842ULL},
    {"Very Small, seed 501, turn 2", 7130865882512698596ULL, 9009978197849981132ULL},
    {"Very Small, seed 501, turn 3", 12125876887914857742ULL, 14793505018838903642ULL},
    {"Very Small, seed 501, turn 4", 1794574608129859314ULL, 928555558319639134ULL},
    {"Very Small, seed 501, turn 5", 10001241577645906170ULL, 6479828127982284740ULL},
    {"Very Small, seed 501, turn 6", 9880458559599561750ULL, 15067897496888080140ULL},
    {"Very Small, seed 502, turn 1", 1474374415935434409ULL, 7976402509774075737ULL},
    {"Very Small, seed 502, turn 2", 4228344699495089552ULL, 4705974963215688244ULL},
    {"Very Small, seed 502, turn 3", 15193640797058562436ULL, 8066551832492324981ULL},
    {"Very Small, seed 502, turn 4", 7575775594679298942ULL, 15036001445878450048ULL},
    {"Very Small, seed 502, turn 5", 17783038269482174602ULL, 14956400376054416906ULL},
    {"Very Small, seed 502, turn 6", 1160405171692139300ULL, 6411434258343714846ULL},
    {"Very Small - Open, seed 503, turn 1", 14262164676112081218ULL, 13518141569623321431ULL},
    {"Very Small - Open, seed 503, turn 2", 14997141716622102210ULL, 7852846620335602718ULL},
    {"Very Small - Open, seed 503, turn 3", 4405004655051649119ULL, 14681810829802642671ULL},
    {"Very Small - Open, seed 503, turn 4", 14890943903836339601ULL, 17364344792385429985ULL},
    {"Very Small - Open, seed 503, turn 5", 3172053950668940144ULL, 4791273873110428265ULL},
    {"Very Small - Open, seed 503, turn 6", 7038187131318444477ULL, 10539125520688595281ULL},
    {"Very Small - Open, seed 504, turn 1", 9797795813831167091ULL, 13012471510801901191ULL},
    {"Very Small - Open, seed 504, turn 2", 13298342256937296217ULL, 1231436870818889038ULL},
    {"Very Small - Open, seed 504, turn 3", 14210554936526004372ULL, 974234035745548796ULL},
    {"Very Small - Open, seed 504, turn 4", 1159482886553394459ULL, 10953609770827574566ULL},
    {"Very Small - Open, seed 504, turn 5", 10050522374767328158ULL, 2814961026884606779ULL},
    {"Very Small - Open, seed 504, turn 6", 16614741617071027679ULL, 12219207073003927581ULL},
    {"Small, seed 505, turn 1", 16428592843585742465ULL, 16919093639522330943ULL},
    {"Small, seed 505, turn 2", 5250804614700689209ULL, 17315762003389275021ULL},
    {"Small, seed 505, turn 3", 17915321495535022365ULL, 18203461234950774802ULL},
    {"Small, seed 505, turn 4", 10662175401949580830ULL, 9455630104641253903ULL},
    {"Small, seed 505, turn 5", 17358803191545078614ULL, 11896235851197245116ULL},
    {"Small, seed 505, turn 6", 16837143639506895933ULL, 14566751723971358559ULL},
    {"Small, seed 506, turn 1", 4329712267776311369ULL, 6238811437913490662ULL},
    {"Small, seed 506, turn 2", 15898882386960735094ULL, 14816078695240272692ULL},
    {"Small, seed 506, turn 3", 2305540386469830757ULL, 5311958333109295824ULL},
    {"Small, seed 506, turn 4", 4531427506480705914ULL, 7849832705003397731ULL},
    {"Small, seed 506, turn 5", 17297911092649524164ULL, 15219317460822155326ULL},
    {"Small, seed 506, turn 6", 6677281779794273814ULL, 13263190177724272352ULL},
    {"Focused - Just Kings, seed 507, turn 1", 15376525360652376772ULL, 516244121454030916ULL},
    {"Focused - Just Kings, seed 507, turn 2", 15793861493958421396ULL, 8455478182664108780ULL},
    {"Focused - Just Kings, seed 507, turn 3", 2362710350027819347ULL, 7495616119875381379ULL},
    {"Focused - Just Kings, seed 507, turn 4", 2996554882175215967ULL, 10276400810653338764ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 15376525360652376772ULL, 516244121454030916ULL},
    {"Focused - Just Kings, seed 508, turn 2", 15793861493958421396ULL, 8455478182664108780ULL},
    {"Focused - Just Kings, seed 508, turn 3", 7019082685895508179ULL, 13499441982390130571ULL},
    {"Focused - Just Kings, seed 508, turn 4", 1179702501016029866ULL, 1693508285069727418ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14760295938705188739ULL, 9250733305048306431ULL},
    {"Focused - Just Kings, seed 508, turn 6", 204574818354323975ULL, 2370003485563480795ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 12189484665903546504ULL, 16319025013609903113ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 12650334297781779146ULL, 8512494643316206134ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 4902283317627247532ULL, 17098944563035882960ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 15977246604008337287ULL, 16004432857058965857ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 16336954597664800333ULL, 14006860412138958912ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 15611507529134589846ULL, 16299682481088632986ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 17446030055849662623ULL, 10701462758865435ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 12900021435061527734ULL, 1645185140069552009ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 12441312276443957233ULL, 16661991572977497053ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 14311844104081939229ULL, 14702524797786528983ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 12103510191184608617ULL, 11556741233454196141ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 10192453634604188827ULL, 10454092476428625879ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 16507684530399372401ULL, 9928767604643185186ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 16091205090036541421ULL, 12499340080850046691ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 14062613258941142102ULL, 6702610434188187827ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 5201674792103318323ULL, 4341350374797451417ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 7823792140185743560ULL, 1647974697346591047ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 11588703738765862387ULL, 12550269390340255695ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 14272530507819588234ULL, 13911852232199956527ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 3999437005801005332ULL, 15942246709883808694ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 1477665887932400582ULL, 10667312214997718576ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6659672494521179858ULL, 16530726259367427992ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 2709554271747326727ULL},
    {"tempting: no candidate", 14130710247957490643ULL, 16887587541837444456ULL},
    {"tempting: mated candidates", 10001213519565457813ULL, 8480989679920603723ULL},
    {"an optional board for each side", 11335328092888686257ULL, 10782836200806783403ULL},
};

}  // namespace

TEST(heuristics_history_and_killers_are_the_killers_commits_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kHistoryKillers), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t killer_hits = 0;
  for (const Pos& p : sampled(list, "history and killers, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kHistoryKillers[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      SearchOptions o = with_history(k == 0 ? 2 : 0, true, true);
      o.killers = true;
      Search search(net1(), o);
      const SearchOutcome out = search.run(at.state, h_depths(at).back());
      got[k] = digest_all(out, at.state.multiverse().even());
      killer_hits += out.counters.killer_hits;
    }
    std::printf("  history and killers: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(), static_cast<unsigned long long>(got[0]),
                static_cast<unsigned long long>(got[1]));
    if (got[0] != kHistoryKillers[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the killers commit's search");
    if (got[1] != kHistoryKillers[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the killers commit's search");
    ++compared;
  }
  std::printf("  %zu positions searched with history and killers on under quiescence 2 and 0: each the killers commit's search, node for "
              "node, %llu killer sub-moves scored\n",
              compared, static_cast<unsigned long long>(killer_hits));
  CHECK(compared >= floor_of(82, 6));
  CHECK(killer_hits > 0);
}

// ==== Reverse futility (the design's section 4) ==================================================================

TEST(heuristics_reverse_futility_where_it_applies_and_the_value_it_returns) {
  // reverse_futility_applies and reverse_futility_value, the two halves of the rule the node reads, over every
  // condition and its edges: the switch, the root, a PV node, the depths 1 to rfp_depth (0: never), and a window
  // with a mate score at either edge (the mate guard's extension: alpha's too, which only the window
  // (-kMateLeast, -kScoreClamp) shows apart from beta's, since a node that is no PV node has a null window).
  using fractal::kMateLeast;
  using fractal::kScoreClamp;
  using fractal::reverse_futility_applies;
  using fractal::reverse_futility_value;
  SearchOptions o;
  o.reverse_futility = true;
  std::size_t checked = 0;
  const auto expect = [&checked](bool got, bool want, const std::string& what) {
    ++checked;
    if (got != want) t5d_test::record_failure(__FILE__, __LINE__, what + ": " + (got ? "applies" : "does not apply"));
  };
  for (int depth = 0; depth <= 6; ++depth) {
    expect(reverse_futility_applies(o, 1, false, depth, 0, 1), depth >= 1 && depth <= 4, "depth " + std::to_string(depth) + " at the default rfp_depth");
  }
  expect(reverse_futility_applies(o, 0, false, 1, 0, 1), false, "the root");
  expect(reverse_futility_applies(o, 5, true, 1, 0, 1), false, "a PV node");
  expect(reverse_futility_applies(o, 5, false, 1, 0, 1), true, "a node at ply 5");
  {
    SearchOptions off = o;
    off.reverse_futility = false;
    expect(reverse_futility_applies(off, 1, false, 1, 0, 1), false, "the switch off");
  }
  {
    SearchOptions never = o;
    never.rfp_depth = 0;
    for (const int depth : {1, 2, 4, fractal::kMaxPly}) expect(reverse_futility_applies(never, 1, false, depth, 0, 1), false, "rfp_depth 0");
    SearchOptions every = o;
    every.rfp_depth = fractal::kMaxPly;
    for (const int depth : {1, 2, 4, fractal::kMaxPly}) expect(reverse_futility_applies(every, 1, false, depth, 0, 1), true, "rfp_depth kMaxPly");
  }
  // The windows: the null windows at every edge of the clamp, and the open window's.
  expect(reverse_futility_applies(o, 1, false, 1, kScoreClamp - 1, kScoreClamp), true, "(kScoreClamp - 1, kScoreClamp)");
  expect(reverse_futility_applies(o, 1, false, 1, kScoreClamp, kMateLeast), false, "beta a mating score");
  expect(reverse_futility_applies(o, 1, false, 1, kMateLeast, kMateLeast + 1), false, "both mating scores");
  expect(reverse_futility_applies(o, 1, false, 1, -kScoreClamp, -kScoreClamp + 1), true, "(-kScoreClamp, -kScoreClamp + 1)");
  expect(reverse_futility_applies(o, 1, false, 1, -kMateLeast, -kScoreClamp), false, "alpha a mated score, beta none");
  expect(reverse_futility_applies(o, 1, false, 1, -kMateLeast - 1, -kMateLeast), false, "both mated scores");
  expect(reverse_futility_applies(o, 1, false, 1, -fractal::kInfinity, -fractal::kInfinity + 1), false, "the open window's lower edge");
  // The value: e less the margin a turn of depth, at the defaults and far from them; within an int at the ranges' ends.
  CHECK_EQ(reverse_futility_value(o, 1, 500), 380);
  CHECK_EQ(reverse_futility_value(o, 4, 500), 20);
  CHECK_EQ(reverse_futility_value(o, 3, -kScoreClamp), -kScoreClamp - 360);
  SearchOptions zero = o;
  zero.rfp_margin = 0;
  CHECK_EQ(reverse_futility_value(zero, fractal::kMaxPly, kScoreClamp), kScoreClamp);
  SearchOptions widest = o;
  widest.rfp_margin = kScoreClamp;
  CHECK_EQ(reverse_futility_value(widest, fractal::kMaxPly, -kScoreClamp), -kScoreClamp - kScoreClamp * fractal::kMaxPly);
  CHECK_EQ(reverse_futility_value(widest, 1, kScoreClamp), 0);
  std::printf("  %zu conditions of reverse futility held, and its value at the defaults and the ranges' ends\n", checked);
  CHECK_EQ(checked, std::size_t{26});
}

namespace {

// THE MATE IN TWO THAT REVERSE FUTILITY PRUNES (the design's section 10, a). One board, White to move at
// half-turn 2, the first board of its timeline. White: king g2, knight f4, pawns a5 and b5. Black: king a8
// walled in by its own rook b8, bishop c8 and pawns a7 and b7 (and a6, b6 behind them, blocked by White's
// pawns), pawns d7 and h5, and a knight h1. Nf4-d5, then Nd5-c7 mates: no Black piece can reach c7 or cover it
// in one turn, and on Black's earlier board the king's squares hold its own pieces, so it cannot step into the
// past either (the reference proves the mate below). Black is far ahead in material: a rook, a bishop and four
// pawns. With quiescence 0 the mated node is at ply 3, so the mate needs a search of depth 4, and the
// defender's node after Nf4-d5 is a node of depth 3 at ply 1, which is no PV node when a turn was searched
// before it.
GameState mate_in_two_far_behind() {
  return fractal_test::single_line(
      2, {board_of({{"g2", pc(PieceKind::King, W)}, {"f4", pc(PieceKind::Knight, W)}, {"a5", pc(PieceKind::Pawn, W)}, {"b5", pc(PieceKind::Pawn, W)},
                    {"a8", pc(PieceKind::King, B)}, {"b8", pc(PieceKind::Rook, B)}, {"c8", pc(PieceKind::Bishop, B)}, {"a7", pc(PieceKind::Pawn, B)},
                    {"b7", pc(PieceKind::Pawn, B)}, {"a6", pc(PieceKind::Pawn, B)}, {"b6", pc(PieceKind::Pawn, B)}, {"d7", pc(PieceKind::Pawn, B)},
                    {"h5", pc(PieceKind::Pawn, B)}, {"h1", pc(PieceKind::Knight, B)}})});
}

// The position after the root's turn whose text is `turn`.
std::optional<GameState> after_turn(const GameState& root, const std::string& turn) {
  const Neutral neutral;
  TurnGenerator gen(root, neutral, TurnUnit::Successors);
  while (std::optional<t5d::GeneratedTurn> t = gen.next()) {
    if (text_of(t->moves, root.multiverse().even()) == turn) return t->result;
  }
  return std::nullopt;
}

}  // namespace

TEST(heuristics_reverse_futility_at_the_defenders_node_loses_a_mate_in_two_and_no_claim_is_false) {
  // The bootstrap net (material must show), quiescence 0, deepening off, depth 4, every switch off but reverse
  // futility. With it off the root proves the mate. At its defaults it does not reach the defender's node
  // (Black's evaluation there less 3 x 120 is below the window the first turn set), but it cuts elsewhere and
  // asks check statuses that are in check. With a margin of 0 it cuts at the defender's node after Nf4-d5
  // (ply 1, depth 3, no PV node): the proof is lost, the root's result is neither proven nor a mate. Every node
  // of the three searches is held by check_h_nodes.
  const GameState root = mate_in_two_far_behind();
  const std::optional<GameState> defender = after_turn(root, "(0T1)Nf4(0T1)d5");
  REQUIRE(defender.has_value());
  const auto options = [](int mode) {
    SearchOptions o = h_options(0, true);
    o.set_heuristics(false);
    o.deepen = false;
    o.reverse_futility = mode > 0;
    if (mode == 2) o.rfp_margin = 0;
    return o;
  };
  {
    QReference& ref = qreference(0, ref_of(options(0)));
    ref.unlimited();
    REQUIRE_EQ(ref.value(root, 4, 0), fractal::mating_at(3));
  }
  HTally all;
  SearchResult results[3];
  std::uint64_t cuts[3] = {0, 0, 0};
  std::size_t read_in_check = 0;
  bool at_defender = false;
  for (int mode = 0; mode < 3; ++mode) {
    const SearchOptions o = options(mode);
    const Run run = run_search(boot(), root, 4, o);
    const std::string where = std::string("the mate in two far behind, ") + (mode == 0 ? "reverse futility off" : mode == 1 ? "its defaults" : "rfp_margin 0");
    check_outcome(run.out, root, where);
    const HTally t = check_h_nodes(run.nodes, 0, o, where);
    all.add(t);
    results[mode] = run.out.result;
    cuts[mode] = run.out.counters.rfp_cuts;
    if (mode == 1) read_in_check = t.read_in_check;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply != 1 || n.state.zobrist() != defender->zobrist() || !t5d::same_position(n.state, *defender)) continue;
      if (mode == 2) {
        if (n.rep.end == NodeEnd::ReverseFutility && !n.rep.pv && n.rep.depth == 3) at_defender = true;
      } else if (n.rep.end == NodeEnd::ReverseFutility) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": reverse futility at the defender's node");
      }
    }
  }
  drop_qreferences();
  std::printf("  the mate in two, depth 4: off %d %s%s; defaults %d %s%s (%llu cuts, %zu check statuses in check); rfp_margin 0 %d %s%s (%llu "
              "cuts, the defender's node cut: %s); %zu claims and %zu stored claims held\n",
              results[0].value, fractal::bound_name(results[0].bound), results[0].proven ? " proven" : "", results[1].value, fractal::bound_name(results[1].bound),
              results[1].proven ? " proven" : "", static_cast<unsigned long long>(cuts[1]), read_in_check, results[2].value,
              fractal::bound_name(results[2].bound), results[2].proven ? " proven" : "", static_cast<unsigned long long>(cuts[2]), at_defender ? "yes" : "no",
              all.claims, all.stored_claims);
  CHECK(fractal::proves_win(results[0]));
  CHECK_EQ(results[0].value, fractal::mating_at(3));
  CHECK(fractal::proves_win(results[1]));
  CHECK(cuts[0] == 0 && cuts[1] > 0 && cuts[2] > 0);
  CHECK(read_in_check > 0);
  CHECK(at_defender);
  CHECK(!results[2].proven);
  CHECK(!fractal::is_mate_score(results[2].value));
  CHECK(all.claims > 0);

  // THE EDGE (the review of commits 4 and 5, finding 3; its fault X13, the cut tested against alpha): a node whose
  // evaluation less the margin is beta - 1 does not cut. Over deep_positions(), test net 1, quiescence 2, deepening
  // off, depth 2, every switch off: the second turn the root searches reaches its child, a node of depth 1, with the
  // null window (-a - 1, -a), a the first turn's worth, which reverse futility cannot change (the first child is a PV
  // node, and its children are q-roots). A margin of e - beta + 1 at that child puts e - margin x 1 at beta - 1. The
  // search is made again with reverse futility on at that margin (rfp_depth 1): the child is the same node, with the
  // same window, and it must not cut; check_h_nodes holds every node ("reverse futility below beta" among its rules).
  std::size_t edges = 0;
  HTally edge_nodes;
  for (const Pos& p : deep_positions()) {
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.deepen = false;
    const auto second_child = [](const Run& run) -> std::optional<std::size_t> {
      for (std::size_t i = 0; i < run.nodes.size(); ++i) {
        const NodeReport& r = run.nodes[i].rep;
        if (r.ply == 1 && r.q < 0 && !r.pv && r.end != NodeEnd::Refused) return i;
      }
      return std::nullopt;
    };
    const Run before = run_search(net1(), p.state, 2, o);
    const std::optional<std::size_t> at = second_child(before);
    if (!at) continue;
    const NodeLog& x = before.nodes[*at];
    if (x.rep.depth != 1 || fractal::is_mate_score(x.rep.alpha) || fractal::is_mate_score(x.rep.beta) || in_check(x.state)) continue;
    const Value e = qreference(1, ref_of(o)).evaluation(x.state);
    const std::int64_t margin = std::int64_t{e} - x.rep.beta + 1;
    if (margin < 0 || margin > fractal::kScoreClamp) continue;
    SearchOptions edge = o;
    edge.reverse_futility = true;
    edge.rfp_depth = 1;
    edge.rfp_margin = static_cast<Value>(margin);
    const Run run = run_search(net1(), p.state, 2, edge);
    const std::string where = p.name + ", reverse futility's edge (rfp_margin " + std::to_string(margin) + ")";
    edge_nodes.add(check_h_nodes(run.nodes, 1, edge, where));
    const std::optional<std::size_t> again = second_child(run);
    REQUIRE(again.has_value());
    const NodeLog& y = run.nodes[*again];
    if (!(y.state == x.state) || y.rep.beta != x.rep.beta) t5d_test::record_failure(__FILE__, __LINE__, where + ": not the same node with the same window");
    if (fractal::reverse_futility_value(edge, 1, e) != y.rep.beta - 1) t5d_test::record_failure(__FILE__, __LINE__, where + ": the value is not beta - 1");
    if (y.rep.end == NodeEnd::ReverseFutility) t5d_test::record_failure(__FILE__, __LINE__, where + ": reverse futility cut at beta - 1");
    ++edges;
  }
  drop_qreferences();
  std::printf("  reverse futility's edge, e - margin = beta - 1, no cut: at %zu of %zu positions (%zu nodes held)\n", edges, deep_positions().size(),
              edge_nodes.nodes);
  CHECK(edges > 0);
  // THE ALPHA EDGE (the review of commits 4 and 5 at 142dfb9, finding 4): the mate guard's alpha half differs from its beta
  // half only at the window (-kMateLeast, -kScoreClamp), whose beta is no mate score. A built position reaches it: one board,
  // White to move at half-turn 2, White's king c6 and queen b1, Black's king a8 and a pawn on b2. The root's first turn is
  // the one capture, Qb1xb2, after which Black's one turn, Ka8-a7, lets Qb2-b7 mate; a test seam makes that node's generator
  // throw at its second pull, so the node, its best mated and a turn skipped, returns -kScoreClamp unproven (the header
  // comment, "Results"), and the root's later turns are searched with the null window (-kMateLeast, -kScoreClamp). With
  // reverse futility on far from its defaults (every depth, a margin of 0, under which e - 0 x d reaches that beta at every
  // node not in check), no such node evaluates at step 3 or cuts (check_h_nodes holds both), and the case requires them reached.
  std::size_t alpha_edge = 0;
  {
    const GameState edge_root = fractal_test::single_line(
        2, {board_of({{"c6", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}, {"b2", pc(PieceKind::Pawn, B)}})});
    std::optional<GameState> taken;
    {
      MoveList root_moves;
      generate_moves(edge_root, root_moves);
      for (const Move& m : root_moves) {
        if (m.capture() && m.from_square == fractal_test::sq("b1") && m.to_square == fractal_test::sq("b2")) taken = replayed(edge_root, std::vector<Move>{m});
      }
    }
    REQUIRE(taken.has_value());
    SearchOptions o = h_options(2, false);
    o.set_heuristics(false);
    o.deepen = false;
    o.reverse_futility = true;
    o.rfp_depth = fractal::kMaxPly;
    o.rfp_margin = 0;
    auto pulls = std::make_shared<int>(0);
    const GameState watched = *taken;
    SearchSeams seams;
    seams.on_generator = [pulls, watched](fractal::GeneratorPoint point, std::uint64_t, const GameState& s) {
      if (point != fractal::GeneratorPoint::Next || !(s == watched)) return;
      if (++*pulls == 2) throw std::runtime_error("test: the node after Qb1xb2 throws at its second pull");
    };
    const Run run = run_search(net1(), edge_root, 3, o, seams);
    check_outcome(run.out, edge_root, "the alpha edge");
    const HTally t = check_h_nodes(run.nodes, 1, o, "the alpha edge", 1, false);
    std::size_t first_clamp = 0;
    for (const NodeLog& n : run.nodes) {
      const NodeReport& r = n.rep;
      if (r.q >= 0 || r.ply != 1) continue;
      if (n.state == watched && r.result.value == -fractal::kScoreClamp && !r.result.proven) ++first_clamp;
      if (r.pv || r.end == NodeEnd::Refused || r.table_cut) continue;
      if (r.alpha != -fractal::kMateLeast || r.beta != -fractal::kScoreClamp) continue;
      ++alpha_edge;
      CHECK(!r.evaluated);
      CHECK(r.end != NodeEnd::ReverseFutility);
    }
    std::printf("  the alpha edge: the node after Qb1xb2 returned -kScoreClamp unproven %zu time(s); %zu nodes at ply 1 searched with the window "
                "(-kMateLeast, -kScoreClamp), none evaluated at step 3 or cut by reverse futility (%zu nodes held)\n",
                first_clamp, alpha_edge, t.nodes);
    CHECK_EQ(first_clamp, std::size_t{1});
  }
  drop_qreferences();
  CHECK(alpha_edge > 0);
}

// ==== The chain digest: history, killers and reverse futility on (the amendment's item B.6) =======================

namespace {

// The digest_all of the search with HISTORY, KILLERS AND REVERSE FUTILITY ON at their defaults and every other
// switch off, test net 1, the options of kSwitchesOff, quiescence 2 and 0, on each of positions() at h_depths()'
// deepest. Recorded on 8 December 2026 from the reverse-futility commit by running this case and copying the
// `history, killers and reverse futility:` lines it prints. Each later commit's search with these on and its own
// switch off must reproduce them. (History and killers with reverse futility off are held to kHistoryKillers by
// heuristics_history_and_killers_are_the_killers_commits_search_node_for_node.)
const HistoryAlone kHistoryKillersRfp[] = {
    {"Very Small, start", 16940952704052809069ULL, 16060163215701631721ULL},
    {"Very Small - Open, start", 6762960389422524787ULL, 15614221338210115044ULL},
    {"Small, start", 5719245985574854854ULL, 6863258198898140563ULL},
    {"Focused - Just Kings, start", 9060906113824424776ULL, 6613833073030944896ULL},
    {"Focused - Just Pawns, start", 12474736729792585102ULL, 5563608334244711027ULL},
    {"Focused - Just Brawns, start", 3541301719648025228ULL, 16848844319007755822ULL},
    {"Very Small, seed 501, turn 1", 11905672079836941689ULL, 10016683212436696380ULL},
    {"Very Small, seed 501, turn 2", 8409342412866611961ULL, 9013971956245800337ULL},
    {"Very Small, seed 501, turn 3", 1774252366904756175ULL, 2028673395955165867ULL},
    {"Very Small, seed 501, turn 4", 1794574608129859314ULL, 8191713297155385860ULL},
    {"Very Small, seed 501, turn 5", 10001241577645906170ULL, 6479828127982284740ULL},
    {"Very Small, seed 501, turn 6", 9880458559599561750ULL, 15067897496888080140ULL},
    {"Very Small, seed 502, turn 1", 833299497033460333ULL, 14263365846538222733ULL},
    {"Very Small, seed 502, turn 2", 2072901908223307530ULL, 13931962425984401234ULL},
    {"Very Small, seed 502, turn 3", 12130503955149282360ULL, 10864926827535703545ULL},
    {"Very Small, seed 502, turn 4", 15183113725448986276ULL, 13348392776636548274ULL},
    {"Very Small, seed 502, turn 5", 17589792844011126941ULL, 8636433723911700229ULL},
    {"Very Small, seed 502, turn 6", 1160405171692139300ULL, 6411434258343714846ULL},
    {"Very Small - Open, seed 503, turn 1", 17804298803732968842ULL, 12427154765290928047ULL},
    {"Very Small - Open, seed 503, turn 2", 8066054126820896509ULL, 3728517012360209345ULL},
    {"Very Small - Open, seed 503, turn 3", 10391963218800796745ULL, 18127508271459859053ULL},
    {"Very Small - Open, seed 503, turn 4", 2325854311961002595ULL, 15297808730119929135ULL},
    {"Very Small - Open, seed 503, turn 5", 3172053950668940144ULL, 4791273873110428265ULL},
    {"Very Small - Open, seed 503, turn 6", 7038187131318444477ULL, 10539125520688595281ULL},
    {"Very Small - Open, seed 504, turn 1", 4080252645818880290ULL, 7547347937287472066ULL},
    {"Very Small - Open, seed 504, turn 2", 2445324306809875760ULL, 5519339192611062663ULL},
    {"Very Small - Open, seed 504, turn 3", 14210554936526004372ULL, 8156802718670625747ULL},
    {"Very Small - Open, seed 504, turn 4", 6754753399755967482ULL, 8014086166994592382ULL},
    {"Very Small - Open, seed 504, turn 5", 10050522374767328158ULL, 1654341186141814236ULL},
    {"Very Small - Open, seed 504, turn 6", 16614741617071027679ULL, 856563188086735286ULL},
    {"Small, seed 505, turn 1", 10766024506330763212ULL, 4538098183170169510ULL},
    {"Small, seed 505, turn 2", 16920605527250557819ULL, 9740128524148184103ULL},
    {"Small, seed 505, turn 3", 15993488670908958138ULL, 1935712663757814717ULL},
    {"Small, seed 505, turn 4", 3739451432260657511ULL, 1893160036050662550ULL},
    {"Small, seed 505, turn 5", 14944896594456588873ULL, 11426199356949011591ULL},
    {"Small, seed 505, turn 6", 14013843360253795382ULL, 12553509955681923732ULL},
    {"Small, seed 506, turn 1", 4144759274685242232ULL, 4984433136868434927ULL},
    {"Small, seed 506, turn 2", 6343388345669867540ULL, 999536495393513670ULL},
    {"Small, seed 506, turn 3", 1741600157917413010ULL, 10402012889790550023ULL},
    {"Small, seed 506, turn 4", 4172263322455174791ULL, 16016153997027370970ULL},
    {"Small, seed 506, turn 5", 1939603355878561115ULL, 8736149922833221429ULL},
    {"Small, seed 506, turn 6", 11017918630708059895ULL, 9493057066147452957ULL},
    {"Focused - Just Kings, seed 507, turn 1", 15376525360652376772ULL, 516244121454030916ULL},
    {"Focused - Just Kings, seed 507, turn 2", 10177716593800871929ULL, 12853736189790202757ULL},
    {"Focused - Just Kings, seed 507, turn 3", 2362710350027819347ULL, 7495616119875381379ULL},
    {"Focused - Just Kings, seed 507, turn 4", 2996554882175215967ULL, 10276400810653338764ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 15376525360652376772ULL, 516244121454030916ULL},
    {"Focused - Just Kings, seed 508, turn 2", 10177716593800871929ULL, 12853736189790202757ULL},
    {"Focused - Just Kings, seed 508, turn 3", 8746311385821558431ULL, 16873727829672388447ULL},
    {"Focused - Just Kings, seed 508, turn 4", 10362142958672865932ULL, 9470441472263265448ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14760295938705188739ULL, 9250733305048306431ULL},
    {"Focused - Just Kings, seed 508, turn 6", 204574818354323975ULL, 2370003485563480795ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 7075408776245994059ULL, 7116250447145642534ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 4095892538685020576ULL, 16996556256542800952ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 6330287684114465963ULL, 7830976848019610311ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 15977246604008337287ULL, 16004432857058965857ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 16336954597664800333ULL, 14006860412138958912ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 15611507529134589846ULL, 16299682481088632986ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 6786452505201500023ULL, 2758796939476534723ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 3793227046827660401ULL, 15648529293722704054ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 5317446165878606440ULL, 10490129504910373064ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 9176681197931352309ULL, 11614316695773779391ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 16361287355846026383ULL, 371963739071683687ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 10192453634604188827ULL, 10454092476428625879ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 12749891637768303534ULL, 7721776475548364541ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 18086187819862153269ULL, 16711574205162085083ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 8668937037144962030ULL, 15943160441152163915ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 6262016412251933774ULL, 5707657196876580904ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 8563003188816722638ULL, 1919264864606519953ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 1514276840645068331ULL, 8381231650424978119ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 2190979563973419874ULL, 2479876859449578311ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 14955897168781697100ULL, 3541033628725061646ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 2542629512464431403ULL, 8699462395231107393ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6659672494521179858ULL, 9971515447095935831ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 15232868733199348246ULL},
    {"tempting: no candidate", 4042837634209353294ULL, 12562173075617845128ULL},
    {"tempting: mated candidates", 2295884330975436190ULL, 14114354603414511306ULL},
    {"an optional board for each side", 11335328092888686257ULL, 10782836200806783403ULL},
};

// The options of the chain digests: history and killers on, from `devices` 3 reverse futility, from 4 internal
// iterative reduction, from 5 the late-move caps, from 6 the reductions, from 7 board-rank pruning, from 8 the null
// move; every other switch off.
SearchOptions chain_options(int turns, int devices) {
  SearchOptions o = with_history(turns, true, true);
  o.killers = true;
  o.reverse_futility = devices >= 3;
  o.iir = devices >= 4;
  o.late_move_caps = devices >= 5;
  o.lmr = devices >= 6;
  // lmr_pv_less 0, far from its default 1: at the default a PV node reduces nothing by lmr_r 1, and the root of these
  // searches (depth 3 at most, a PV node) is the one node of depth 3.
  if (devices >= 6) o.lmr_pv_less = 0;
  o.rank_pruning = devices >= 7;
  o.null_move = devices >= 8;
  return o;
}

}  // namespace

TEST(heuristics_history_killers_and_reverse_futility_are_the_reverse_futility_commits_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kHistoryKillersRfp), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t cuts = 0;
  for (const Pos& p : sampled(list, "history, killers and reverse futility, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kHistoryKillersRfp[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      Search search(net1(), chain_options(k == 0 ? 2 : 0, 3));
      const SearchOutcome out = search.run(at.state, h_depths(at).back());
      got[k] = digest_all(out, at.state.multiverse().even());
      cuts += out.counters.rfp_cuts;
    }
    std::printf("  history, killers and reverse futility: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(), static_cast<unsigned long long>(got[0]),
                static_cast<unsigned long long>(got[1]));
    if (got[0] != kHistoryKillersRfp[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the reverse-futility commit's search");
    if (got[1] != kHistoryKillersRfp[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the reverse-futility commit's search");
    ++compared;
  }
  std::printf("  %zu positions searched with history, killers and reverse futility on under quiescence 2 and 0: each the reverse-futility "
              "commit's search, node for node, %llu reverse-futility cuts\n",
              compared, static_cast<unsigned long long>(cuts));
  CHECK(compared >= floor_of(82, 6));
  CHECK(cuts > 0);
}

// ==== Internal iterative reduction (the design's section 5) ======================================================

TEST(heuristics_internal_iterative_reduction_where_it_applies) {
  // internal_iterative_reduction_applies over every condition and its edges: the switch, the root, a hint of
  // any kind (replayed whole or for the band), and the depths about iir_min_depth (2 and its default 4).
  using fractal::internal_iterative_reduction_applies;
  SearchOptions o;
  o.iir = true;
  std::size_t checked = 0;
  const auto expect = [&checked](bool got, bool want, const std::string& what) {
    ++checked;
    if (got != want) t5d_test::record_failure(__FILE__, __LINE__, what + ": " + (got ? "applies" : "does not apply"));
  };
  for (int depth = 0; depth <= 6; ++depth) {
    expect(internal_iterative_reduction_applies(o, 1, depth, false), depth >= 4, "depth " + std::to_string(depth) + " at the default iir_min_depth");
  }
  expect(internal_iterative_reduction_applies(o, 0, 6, false), false, "the root");
  expect(internal_iterative_reduction_applies(o, 1, 6, true), false, "a node with a hint");
  expect(internal_iterative_reduction_applies(o, 7, fractal::kMaxPly, false), true, "a node at ply 7, depth kMaxPly");
  {
    SearchOptions off = o;
    off.iir = false;
    expect(internal_iterative_reduction_applies(off, 1, 6, false), false, "the switch off");
  }
  {
    SearchOptions least = o;
    least.iir_min_depth = 2;
    for (int depth = 0; depth <= 3; ++depth) {
      expect(internal_iterative_reduction_applies(least, 1, depth, false), depth >= 2, "depth " + std::to_string(depth) + " at iir_min_depth 2");
    }
    expect(internal_iterative_reduction_applies(least, 1, 2, true), false, "iir_min_depth 2, a node with a hint");
    SearchOptions most = o;
    most.iir_min_depth = fractal::kMaxPly;
    expect(internal_iterative_reduction_applies(most, 1, fractal::kMaxPly - 1, false), false, "iir_min_depth kMaxPly, one less");
    expect(internal_iterative_reduction_applies(most, 1, fractal::kMaxPly, false), true, "iir_min_depth kMaxPly");
  }
  // Its range keeps a child's depth d - 2 at 0 or more: iir_min_depth 1 is refused.
  SearchOptions one = h_options(2, true);
  one.table_entries = 0;
  one.iir_min_depth = 1;
  CHECK_THROWS_AS(Search(net1(), one), std::invalid_argument);
  std::printf("  %zu conditions of internal iterative reduction held, and iir_min_depth 1 refused\n", checked);
  CHECK_EQ(checked, std::size_t{18});
}

namespace {

// The IIR nodes of a search's log, by kind: the stored entry proven and the result it returned not (the proof
// typed away), the result a proven win or loss (the half as_shallower keeps), and every IIR node's entry
// stored at one less than the depth it was asked for.
struct IirKinds {
  std::size_t nodes = 0;
  std::size_t stored = 0;
  std::size_t proven_stored = 0;
  std::size_t typed_away = 0;
  std::size_t half_kept = 0;
  std::size_t verdicts = 0;
};

IirKinds iir_kinds(const std::vector<NodeLog>& nodes, const std::string& where) {
  IirKinds k;
  for (const NodeLog& n : nodes) {
    const NodeReport& r = n.rep;
    if (!r.iir) continue;
    ++k.nodes;
    if (r.searched_depth != r.result_depth - 1) t5d_test::record_failure(__FILE__, __LINE__, where + ": an IIR node not searched at one less");
    if (!r.stored) continue;
    ++k.stored;
    if (r.stored->depth == fractal::kMaxPly) {
      ++k.verdicts;
    } else if (r.stored->depth != r.result_depth - 1) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": an IIR node's entry not at one less than its depth");
    }
    // A verdict's entry (kMaxPly) is depth-free, and a stalemate's is typed away by as_shallower whether the node
    // stored it as found or not: the proofs counted here are of entries stored at one less (the review of commits 4
    // and 5, finding 1).
    const bool at_one_less = r.stored->depth != fractal::kMaxPly;
    if (at_one_less && r.stored->proven) ++k.proven_stored;
    if (at_one_less && r.stored->proven && !r.result.proven) ++k.typed_away;
    if (fractal::proves_win(r.result) || fractal::proves_loss(r.result)) {
      ++k.half_kept;
      // A shallower result keeps its proof only as the half that proves: a win as LOWER, a loss as UPPER.
      if (r.result.bound != (fractal::proves_win(r.result) ? Bound::Lower : Bound::Upper)) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": an IIR node's proven mate not typed to its half");
      }
    }
  }
  return k;
}

}  // namespace

TEST(heuristics_internal_iterative_reduction_stores_at_one_less_as_found_and_returns_as_shallower) {
  // The design's section 10, (i). Every switch off but internal iterative reduction, test net 1, deepening off:
  // with iir_min_depth 2, depth 3 on three positions under quiescence 2 and 0, every node below the root has
  // depth 2 and no hint, so it reduces; and at the default iir_min_depth 4, a root of depth 5 on the mate in one
  // (a king and queen against a king), quiescence 2. Each IIR node stores what it found at one less than its
  // depth, proven as found, and returns as_shallower of it (check_h_nodes holds both, and every claim to the
  // reference): an entry proven and a result that is not (the proof typed away), and a mated verdict
  // returned as a proven UPPER bound (the half kept), are each reached.
  // The last two search with deepening on and hint_replay off, so that a node below the root whose entry
  // holds a turn from the iteration before gives it to the band: such a node has a hint and must not reduce
  // (check_h_nodes); in both every node at ply 1 has one, and none reduces.
  // `half`: the case's own search must return a proven half (each that reduces must type a proof away: the last reviews, E2's F6;
  // as the probe of 15 December 2026 found them).
  struct Case {
    Pos pos;
    int turns;
    int depth;
    int least;
    bool band;
    bool half;
  };
  const std::vector<Case> cases = {{{"mate in one", mate_in_one()}, 2, 3, 2, false, true},
                                   {{"mate in one", mate_in_one()}, 0, 3, 2, false, true},
                                   {{"Very Small, start", start_of("Very Small")}, 2, 3, 2, false, false},
                                   {{"tempting: mated candidates", tempting_mated_candidates()}, 0, 3, 2, false, false},
                                   {{"mate in one, the default iir_min_depth", mate_in_one()}, 2, 5, 4, false, true},
                                   {{"Very Small, start, hints to the band", start_of("Very Small")}, 2, 3, 2, true, false},
                                   {{"tempting: mated candidates, hints to the band", tempting_mated_candidates()}, 0, 3, 2, true, false}};
  HTally all;
  IirKinds kinds;
  std::size_t at_default = 0;
  std::size_t band_hinted = 0;  // nodes below the root of depth 2 or more with a hint for the band
  for (const Case& c : cases) {
    SearchOptions o = h_options(c.turns, true);
    o.set_heuristics(false);
    o.deepen = c.band;
    o.hint_replay = !c.band;
    o.iir = true;
    o.iir_min_depth = c.least;
    const Run run = run_search(net1(), c.pos.state, c.depth, o);
    const std::string where = c.pos.name + ", quiescence " + std::to_string(c.turns) + ", depth " + std::to_string(c.depth) + ", iir_min_depth " +
                              std::to_string(c.least);
    check_outcome(run.out, c.pos.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where));
    const IirKinds k = iir_kinds(run.nodes, where);
    std::printf("  %s: %zu IIR nodes, %zu stored (%zu proven), %zu proofs typed away, %zu proven halves kept\n", where.c_str(), k.nodes, k.stored,
                k.proven_stored, k.typed_away, k.half_kept);
    if (k.nodes == 0 && !c.band) t5d_test::record_failure(__FILE__, __LINE__, where + ": no node reduced itself");
    if (!c.band && k.typed_away == 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": no proof typed away in its own search (i)");
    if (c.half && k.half_kept == 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": no proven half kept in its own search (i)");
    if (c.least == 4) at_default += k.nodes;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q < 0 && n.rep.ply > 0 && n.rep.hint == fractal::HintUse::Band && n.rep.result_depth >= c.least) ++band_hinted;
    }
    kinds.nodes += k.nodes;
    kinds.stored += k.stored;
    kinds.proven_stored += k.proven_stored;
    kinds.typed_away += k.typed_away;
    kinds.half_kept += k.half_kept;
    kinds.verdicts += k.verdicts;
  }
  // THE UNPROVEN FALLBACK at an IIR node (the review of commits 4 and 5, finding 4): every node at ply 1 has its
  // generator throw and its detector stop (the test seams of unproven_at: no natural position stops a generator at
  // a chosen node), so each, an IIR node of depth 2 searching at 1, returns its static evaluation unproven and
  // stores it at the depth it searched, 1 (check_h_nodes: "stored at depth ..., searched at ...").
  std::size_t fallbacks = 0;
  HTally fallback_runs;  // apart from `all`, whose IIR count is held to the cases' kinds below
  for (const int turns : {2, 0}) {
    const GameState root = start_of("Very Small");
    SearchOptions o = h_options(turns, true);
    o.set_heuristics(false);
    o.deepen = false;
    o.iir = true;
    o.iir_min_depth = 2;
    o.turn_finder = fractal::TurnFinderUse::Off;  // or each of them would have its turn
    const Run run = run_search(net1(), root, 3, o, unproven_at(std::make_shared<const std::vector<GameState>>(successors_with_a_turn(root))));
    const std::string where = "Very Small, start, the unproven fallback at IIR nodes, quiescence " + std::to_string(turns);
    fallback_runs.add(check_h_nodes(run.nodes, 1, o, where));
    for (const NodeLog& n : run.nodes) {
      if (!n.rep.iir || !n.rep.unproven_evaluation) continue;
      ++fallbacks;
      if (!n.rep.stored || n.rep.stored->depth != n.rep.result_depth - 1) t5d_test::record_failure(__FILE__, __LINE__, where + ": the fallback not stored at one less");
    }
  }
  drop_qreferences();
  std::printf("  %zu searches: %zu IIR nodes (%zu at the default iir_min_depth; %zu nodes that could reduce but for a hint for the band), %zu stored (%zu proven, %zu verdicts), %zu proofs typed away, %zu "
              "proven halves kept; %zu unproven fallbacks at IIR nodes; %zu claims and %zu stored claims held to the reference\n",
              cases.size() + 2, kinds.nodes, at_default, band_hinted, kinds.stored, kinds.proven_stored, kinds.verdicts, kinds.typed_away, kinds.half_kept, fallbacks,
              all.claims, all.stored_claims);
  CHECK(fallbacks > 0);
  CHECK_EQ(fallback_runs.iir, fallbacks);
  CHECK(at_default > 0);
  CHECK(band_hinted > 0);
  CHECK(kinds.typed_away > 0);
  CHECK(kinds.half_kept > 0);
  CHECK(all.stored_claims > 0);
  CHECK_EQ(all.iir, kinds.nodes);
}

// ==== The chain digest: history, killers, reverse futility and IIR on (the amendment's item B.6) ==================

namespace {

// The digest_all of the search with HISTORY, KILLERS, REVERSE FUTILITY AND INTERNAL ITERATIVE REDUCTION ON
// (reverse futility at its defaults; iir_min_depth 2, since at its default of 4 no node below a root of depth 2
// or 3 reduces) and every other switch off, test net 1, the options of kSwitchesOff, quiescence 2 and 0, on each
// of positions() at depth 3 where h_depths() reaches 2, and at depth 1 elsewhere (iir_chain_depth: a node below the
// root reaches depth 2 only at a root of depth 3; where the full-width tree to depth 2 is past kTreeCap, depth 2
// would cost the most and no node could reduce).
// Recorded on 8 December 2026 from the IIR commit by running this case and copying the `history, killers,
// reverse futility and IIR:` lines it prints. Each later commit's search with these on and its own switch off
// must reproduce them. (The same with IIR off is held to kHistoryKillersRfp by
// heuristics_history_killers_and_reverse_futility_are_the_reverse_futility_commits_search_node_for_node.)
const HistoryAlone kHistoryKillersRfpIir[] = {
    {"Very Small, start", 3318078227641050274ULL, 6746798960796141111ULL},
    {"Very Small - Open, start", 969562884234471821ULL, 2875083143159925012ULL},
    {"Small, start", 10690889328428390524ULL, 5001572155603979310ULL},
    {"Focused - Just Kings, start", 14827576107519361771ULL, 14251024406282405499ULL},
    {"Focused - Just Pawns, start", 2821590301115655692ULL, 338117344986681124ULL},
    {"Focused - Just Brawns, start", 18008856647913724650ULL, 17804516734533891490ULL},
    {"Very Small, seed 501, turn 1", 16874567747374826975ULL, 16834320588455536893ULL},
    {"Very Small, seed 501, turn 2", 2177544788069093239ULL, 12450019262060045853ULL},
    {"Very Small, seed 501, turn 3", 904976401837061130ULL, 8847220762974135125ULL},
    {"Very Small, seed 501, turn 4", 1794574608129859314ULL, 8191713297155385860ULL},
    {"Very Small, seed 501, turn 5", 10001241577645906170ULL, 6479828127982284740ULL},
    {"Very Small, seed 501, turn 6", 9880458559599561750ULL, 15067897496888080140ULL},
    {"Very Small, seed 502, turn 1", 12620396084872848992ULL, 1528789680734946734ULL},
    {"Very Small, seed 502, turn 2", 6725771508365211646ULL, 15370852688268865652ULL},
    {"Very Small, seed 502, turn 3", 8911213446511836776ULL, 9466476914611241107ULL},
    {"Very Small, seed 502, turn 4", 8412918075156712031ULL, 2656944422725158970ULL},
    {"Very Small, seed 502, turn 5", 17589792844011126941ULL, 10246511938060144026ULL},
    {"Very Small, seed 502, turn 6", 17647406831678062657ULL, 12937417686960508154ULL},
    {"Very Small - Open, seed 503, turn 1", 10913528012021172169ULL, 928821521211626164ULL},
    {"Very Small - Open, seed 503, turn 2", 9520536841828541490ULL, 10175061076455579437ULL},
    {"Very Small - Open, seed 503, turn 3", 16917454425125351580ULL, 1990447675088643700ULL},
    {"Very Small - Open, seed 503, turn 4", 4865570567663202604ULL, 18401361672472268171ULL},
    {"Very Small - Open, seed 503, turn 5", 3172053950668940144ULL, 4791273873110428265ULL},
    {"Very Small - Open, seed 503, turn 6", 7038187131318444477ULL, 10539125520688595281ULL},
    {"Very Small - Open, seed 504, turn 1", 14960648608317078996ULL, 1080506782180721318ULL},
    {"Very Small - Open, seed 504, turn 2", 536572519387903697ULL, 11353674828467707329ULL},
    {"Very Small - Open, seed 504, turn 3", 14210554936526004372ULL, 8156802718670625747ULL},
    {"Very Small - Open, seed 504, turn 4", 6443892036798639406ULL, 17293265304596799141ULL},
    {"Very Small - Open, seed 504, turn 5", 10050522374767328158ULL, 16180494364652525083ULL},
    {"Very Small - Open, seed 504, turn 6", 16614741617071027679ULL, 9145638259601134924ULL},
    {"Small, seed 505, turn 1", 11360190418925053838ULL, 15833571592817832123ULL},
    {"Small, seed 505, turn 2", 9717165947442066979ULL, 4404744749401044110ULL},
    {"Small, seed 505, turn 3", 12359200213393328770ULL, 6912758622144409285ULL},
    {"Small, seed 505, turn 4", 15010168225271704054ULL, 4357354771776058325ULL},
    {"Small, seed 505, turn 5", 7542870238045575900ULL, 10500615705996481258ULL},
    {"Small, seed 505, turn 6", 15710585620397167860ULL, 16130253577900386943ULL},
    {"Small, seed 506, turn 1", 7639358711286147218ULL, 13206989934152206596ULL},
    {"Small, seed 506, turn 2", 13987635551057158729ULL, 5657375045392865544ULL},
    {"Small, seed 506, turn 3", 15594820289239751529ULL, 9965833202857586245ULL},
    {"Small, seed 506, turn 4", 10948353583445611078ULL, 3870588489656809600ULL},
    {"Small, seed 506, turn 5", 15151997685544967955ULL, 1702125816065814113ULL},
    {"Small, seed 506, turn 6", 9019493113439547342ULL, 419325912953560998ULL},
    {"Focused - Just Kings, seed 507, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 507, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 507, turn 3", 2362710350027819347ULL, 7495616119875381379ULL},
    {"Focused - Just Kings, seed 507, turn 4", 2996554882175215967ULL, 10276400810653338764ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 508, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 508, turn 3", 2593268721742399848ULL, 10117323374836063072ULL},
    {"Focused - Just Kings, seed 508, turn 4", 15305873861155992671ULL, 12402079800298035759ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14760295938705188739ULL, 9250733305048306431ULL},
    {"Focused - Just Kings, seed 508, turn 6", 204574818354323975ULL, 2370003485563480795ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 17229221402303455390ULL, 15633645019173059202ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 1580330717363605007ULL, 6460305254130037936ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 3281962839944940000ULL, 15979536000777682107ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 15977246604008337287ULL, 16004432857058965857ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 16336954597664800333ULL, 14006860412138958912ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 15611507529134589846ULL, 16299682481088632986ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 10443052154705402413ULL, 4491035050035192824ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 1759225337219873474ULL, 6528002751918840191ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 17812357643586741247ULL, 12569415832338008428ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 9480387115621572941ULL, 12494770674344099938ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 10960927223641722114ULL, 10777475638837989500ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 10192453634604188827ULL, 10454092476428625879ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 2593741654020849698ULL, 3008900606349086927ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 17265679087128541417ULL, 725644230387590581ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 10159143411604343362ULL, 14546007769126235743ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 16135991437979760748ULL, 7361638676059739619ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 15249172479489799179ULL, 7140224070731672757ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 13799268345328702218ULL, 8890684840605242794ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 17105567344604193540ULL, 2575738258668360084ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 10251415371359070943ULL, 17879610950520469438ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 13622949574748626365ULL, 14856474437958662092ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6659672494521179858ULL, 9971515447095935831ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 15232868733199348246ULL},
    {"tempting: no candidate", 17986196925927465038ULL, 9306230456303046866ULL},
    {"tempting: mated candidates", 2227757614072270102ULL, 17402851611017967906ULL},
    {"an optional board for each side", 11335328092888686257ULL, 10782836200806783403ULL},
};

int iir_chain_depth(const Pos& p) { return h_depths(p).back() == 2 ? 3 : 1; }

}  // namespace

TEST(heuristics_history_killers_reverse_futility_and_iir_are_the_iir_commits_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kHistoryKillersRfpIir), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t reduced = 0;
  for (const Pos& p : sampled(list, "history, killers, reverse futility and IIR, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kHistoryKillersRfpIir[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      SearchOptions o = chain_options(k == 0 ? 2 : 0, 4);
      o.iir_min_depth = 2;
      Search search(net1(), o);
      const SearchOutcome out = search.run(at.state, iir_chain_depth(at));
      got[k] = digest_all(out, at.state.multiverse().even());
      reduced += out.counters.iir_nodes;
    }
    std::printf("  history, killers, reverse futility and IIR: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(), static_cast<unsigned long long>(got[0]),
                static_cast<unsigned long long>(got[1]));
    if (got[0] != kHistoryKillersRfpIir[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the IIR commit's search");
    if (got[1] != kHistoryKillersRfpIir[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the IIR commit's search");
    ++compared;
  }
  std::printf("  %zu positions searched with history, killers, reverse futility and IIR on under quiescence 2 and 0: each the IIR commit's "
              "search, node for node, %llu IIR nodes\n",
              compared, static_cast<unsigned long long>(reduced));
  CHECK(compared >= floor_of(82, 6));
  CHECK(reduced > 0);
}

// ==== Late-move caps (the design's section 6) =====================================================================

TEST(heuristics_late_move_caps_where_they_apply_and_how_many) {
  // late_move_cap_of over every condition and its edges: the switch, the root, the depths 0 to 6 (a cap at 1 to 4
  // alone), a PV node (late_move_cap_pv_factor times the cap), and the numbers at their ends.
  using fractal::late_move_cap_of;
  SearchOptions o;
  o.late_move_caps = true;
  std::size_t checked = 0;
  const auto expect = [&checked](std::uint64_t got, std::uint64_t want, const std::string& what) {
    ++checked;
    if (got != want) {
      t5d_test::record_failure(__FILE__, __LINE__, what + ": " + std::to_string(got) + ", not " + std::to_string(want));
    }
  };
  const std::uint64_t defaults[] = {20, 32, 44, 56};
  for (int depth = 0; depth <= 6; ++depth) {
    const std::uint64_t want = depth >= 1 && depth <= 4 ? defaults[depth - 1] : 0;
    expect(late_move_cap_of(o, 1, false, depth), want, "depth " + std::to_string(depth));
    expect(late_move_cap_of(o, 3, true, depth), want * 4, "depth " + std::to_string(depth) + " at a PV node");
    expect(late_move_cap_of(o, 0, false, depth), 0, "depth " + std::to_string(depth) + " at the root");
    expect(late_move_cap_of(o, 0, true, depth), 0, "depth " + std::to_string(depth) + " at the root, a PV node");
  }
  SearchOptions off = o;
  off.late_move_caps = false;
  expect(late_move_cap_of(off, 1, false, 1), 0, "the switch off");
  SearchOptions ends = o;
  ends.late_move_cap = {1, 1000000, 7, 1};
  ends.late_move_cap_pv_factor = 1000;
  expect(late_move_cap_of(ends, 2, false, 1), 1, "late_move_cap[0] 1");
  expect(late_move_cap_of(ends, 2, true, 2), 1000000000ull, "late_move_cap[1] 1,000,000 at a PV node, factor 1,000");
  expect(late_move_cap_of(ends, 2, true, 3), 7000, "late_move_cap[2] 7 at a PV node, factor 1,000");
  expect(late_move_cap_of(ends, 2, false, 4), 1, "late_move_cap[3] 1");
  expect(late_move_cap_of(ends, 2, false, 5), 0, "depth 5 with every cap set");
  std::printf("  %zu conditions of the late-move caps held\n", checked);
  CHECK_EQ(checked, std::size_t{34});
}

TEST(heuristics_late_move_caps_a_depth_one_search_is_unchanged) {
  // The design's question of NM16 (mates in one at depth one): at depth 1 the root is the one node of the main
  // search, and the root is exempt (5.5), so the caps leave a depth-1 search as it was, node for node, whatever
  // the caps: a quiet mating turn at the root is searched however late it is ordered. Every cap 1, on the
  // positions of the honesty sweep (a sanitiser build's sample), quiescence 2 and 0: the outcome and every
  // counter equal with the caps on and off.
  std::size_t compared = 0;
  std::size_t mates = 0;
  // (A sanitiser build's sample adds 78, "mate in one", by name: the stride's sample holds no proven win at depth 1, which
  // the case requires; found by the last builder's run under the sanitisers.)
  for (const Pos& p : sampled(h_positions(), "a depth-1 search with the caps", {78})) {
    for (const int turns : {2, 0}) {
      SearchOptions off = h_options(turns, true);
      off.set_heuristics(false);
      SearchOptions on = off;
      on.late_move_caps = true;
      on.late_move_cap = {1, 1, 1, 1};
      Search a(net1(), off);
      Search b(net1(), on);
      const SearchOutcome x = a.run(p.state, 1);
      const SearchOutcome y = b.run(p.state, 1);
      if (!same(x, y)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a depth-1 search with every cap 1 differs");
      if (y.counters.caps_reached != 0 || y.counters.cap_skips != 0) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a cap at depth 1");
      if (fractal::proves_win(y.result)) ++mates;
      ++compared;
    }
  }
  std::printf("  %zu depth-1 searches with every cap 1 equal to the same with the caps off, %zu proven wins among them\n", compared, mates);
  CHECK(compared >= floor_of(166, 12));
  CHECK(mates > 0);
}

namespace {

// The nodes of a log by what the late-move cap did there.
struct CapKinds {
  std::size_t reached = 0;        // nodes that reached their cap
  std::size_t stops = 0;          // ... and stopped (NodeEnd::LateMoveCap)
  std::size_t passed_over = 0;    // ... and passed a quiet turn over before any stop
  std::size_t withheld = 0;       // nodes where the mate guard kept the cap from a quiet turn
  std::size_t escaped = 0;        // ... whose best is then no mated score (the escape searched)
  std::size_t loss_kept = 0;      // ... that proved a loss, every turn searched (the guard kept the proof)
  std::size_t band = 0;           // nodes that reached their cap with a hint for the band
  std::size_t limit_off = 0;      // nodes that reached their cap with no candidate limit
  std::size_t captures_past = 0;  // nodes that searched a turn that is not quiet after their cap was reached
  std::size_t captures_unhinted = 0;  // ... with no hint for the band (so a capture the stop read as left, no hinted one)
  std::array<std::size_t, 5> by_depth{};  // nodes that reached their cap, by the depth they searched at (1 .. 4)
};

// The positions of the caps' built case, chosen by a probe on 8 December 2026 (every cap 1, deepening off, depth 3,
// over the honesty sweep's depth-three positions; hints to the band and no candidate limit over deep_positions()):
// the guard withheld the cap at two nodes of "a mate in one beside optional boards" under quiescence 2 and nowhere
// else; "tempting: no candidate" passed quiet turns over with a band hint in play (5 nodes) at 382 nodes, the
// cheapest that did. And the one wide position whose default caps are reached at depth 2 cheaply (2,566 nodes;
// seeds 1 to 4 reach none, seed 6 costs 53,068 nodes).
std::vector<Pos> cap_guard_positions() {
  return {{"mate in one", mate_in_one()}, {"a mate in one beside optional boards", mate_in_one_beside_optional_boards()}};
}
constexpr std::uint64_t kCapWideSeeds[] = {5};
std::vector<Pos> cap_band_positions() {
  return {{"tempting: no candidate", tempting_no_candidate()}, {"tempting: mated candidates", tempting_mated_candidates()}};
}

CapKinds cap_kinds(const std::vector<NodeLog>& nodes, const std::string& where) {
  CapKinds k;
  for (const NodeLog& n : nodes) {
    const NodeReport& r = n.rep;
    if (r.caps_withheld > 0) {
      ++k.withheld;
      if (!fractal::is_mated_score(r.best)) ++k.escaped;
      if (fractal::proves_loss(r.result)) {
        // Every quiet turn past the cap was searched under the guard, so nothing was skipped and the loss is proven.
        if (r.cap_skips > 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": a proven loss at a node the cap skipped a turn of");
        ++k.loss_kept;
      }
    }
    if (!r.cap_reached) continue;
    ++k.reached;
    if (r.searched_depth >= 1 && r.searched_depth <= 4) ++k.by_depth[static_cast<std::size_t>(r.searched_depth)];
    const std::uint64_t stop = r.end == NodeEnd::LateMoveCap ? 1 : 0;
    if (stop == 1) ++k.stops;
    if (r.cap_skips > stop) ++k.passed_over;
    if (r.hint == fractal::HintUse::Band) ++k.band;
    if (!r.candidate_limited) ++k.limit_off;
    // A turn that is not quiet, searched after the cap's count of quiet turns was reached (the stop reads a capture left).
    std::uint64_t quiet_so_far = 0;
    bool past = false;
    for (const std::vector<Move>& turn : r.turns) {
      if (quiet_so_far >= r.cap && !quiet_turn_here(turn)) past = true;
      if (quiet_turn_here(turn)) ++quiet_so_far;
    }
    if (past) ++k.captures_past;
    if (past && r.hint != fractal::HintUse::Band) ++k.captures_unhinted;
    // Capped implies skipped: no UPPER or EXACT, and no proven loss.
    if (r.cap_skips > 0 && (r.result.bound == Bound::Upper || r.result.bound == Bound::Exact || fractal::proves_loss(r.result))) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": a capped node returned " + fractal::bound_name(r.result.bound));
    }
  }
  return k;
}

}  // namespace

TEST(heuristics_late_move_caps_the_guard_the_defaults_a_band_and_no_candidate_limit) {
  // The design's section 10, (b), and the cap's stop and pass-over with a hint band in play and with the
  // candidate limit off; every switch off but the caps, test net 1, every node held by check_h_nodes.
  //  - Every cap 1, deepening off, depth 3, on two mates in one, quiescence 2 and 0: caps reached at nodes of depth
  //    1 and 2; at some node the best was mated when the cap was reached and the guard withheld the cap from a later
  //    quiet turn, which was searched: where every turn was mated the node searched them all and proved its loss
  //    (the guard kept the proof the cap would have taken; held true of the reference), and a node the cap skipped a
  //    turn of never proves one. (Escapes, a best that is then no mated score, are counted: the probe found none
  //    in these positions, so that is printed, not required.)
  //  - The default caps (20, 32, 44, 56) on a wide position of three mandatory boards and one optional
  //    (wide_position(3, 1, 5)), depth 2: caps reached at nodes of depth 1, each capped node no UPPER or EXACT and
  //    no proven loss.
  //  - Every cap 1 with deepening on, the candidate limit off, depth 3, hint_replay off (a node's table turn goes to
  //    the band) and on: caps reached with a hint for the band, caps that passed a quiet turn over, caps that stopped,
  //    caps at nodes with no candidate limit, and nodes with no band hint that searched a capture after their cap
  //    was reached (a replayed quiet hint reached it; the stop read a capture left).
  HTally all;
  CapKinds guard;
  CapKinds wide;
  CapKinds band;
  const auto add = [](CapKinds& to, const CapKinds& k) {
    to.reached += k.reached;
    to.stops += k.stops;
    to.passed_over += k.passed_over;
    to.withheld += k.withheld;
    to.escaped += k.escaped;
    to.loss_kept += k.loss_kept;
    to.band += k.band;
    to.limit_off += k.limit_off;
    to.captures_past += k.captures_past;
    to.captures_unhinted += k.captures_unhinted;
    for (std::size_t d = 0; d < k.by_depth.size(); ++d) to.by_depth[d] += k.by_depth[d];
  };
  std::size_t searches = 0;
  for (const Pos& p : cap_guard_positions()) {
    for (const int turns : {2, 0}) {
      SearchOptions o = h_options(turns, true);
      o.set_heuristics(false);
      o.late_move_caps = true;
      o.late_move_cap = {1, 1, 1, 1};
      o.deepen = false;
      const Run run = run_search(net1(), p.state, 3, o);
      const std::string where = p.name + ", every cap 1, quiescence " + std::to_string(turns);
      check_outcome(run.out, p.state, where);
      all.add(check_h_nodes(run.nodes, 1, o, where, kDepthThreeClaimsFrom));
      const CapKinds own = cap_kinds(run.nodes, where);
      std::printf("  %s: %zu capped (%zu at depth 1, %zu at depth 2), the guard withheld the cap at %zu, %zu proved their loss\n", where.c_str(), own.reached,
                  own.by_depth[1], own.by_depth[2], own.withheld, own.loss_kept);
      // Each run's own kinds (the last reviews, E2's F6): caps reached at depth 1 in every run, and at depth 2 on the mate in one
      // beside optional boards, where under quiescence 2 the guard withheld the cap and the node proved its loss (the design's (b)).
      const bool beside = p.name == "a mate in one beside optional boards";
      if (own.by_depth[1] == 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": no cap reached at depth 1 in its own search");
      if (beside && own.by_depth[2] == 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": no cap reached at depth 2 in its own search");
      if (beside && turns == 2 && (own.withheld == 0 || own.loss_kept == 0)) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": the guard withheld no cap, or no node proved its loss, in its own search (b)");
      }
      add(guard, own);
      ++searches;
    }
  }
  for (const std::uint64_t seed : kCapWideSeeds) {
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.late_move_caps = true;
    const GameState g = wide_position(3, 1, seed);
    const Run run = run_search(net1(), g, 2, o);
    const std::string where = "wide_position(3, 1, " + std::to_string(seed) + "), the default caps";
    check_outcome(run.out, g, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, kDepthThreeClaimsFrom, false));
    add(wide, cap_kinds(run.nodes, where));
    ++searches;
  }
  // A STOP THAT LEAVES A CAPTURE (the review of commits 6 to 8, finding 6): Very Small, seed 501, turn 3, at depth 3 with
  // every cap 1, quiescence 0 and the limit off (found by a probe of 14 December 2026): a node with no band hint stops at
  // its cap where the bound reads a capture and a quiet move on an optional board, a turn that sums below every candidate;
  // check_h_nodes fails a node that takes such a turn past its cap.
  std::size_t capture_stops = 0;
  {
    const std::vector<Pos>& all_positions = positions();
    const auto at = std::find_if(all_positions.begin(), all_positions.end(), [](const Pos& x) { return x.name == "Very Small, seed 501, turn 3"; });
    REQUIRE(at != all_positions.end());
    SearchOptions o = h_options(0, false);
    o.set_heuristics(false);
    o.late_move_caps = true;
    o.late_move_cap = {1, 1, 1, 1};
    const Run run = run_search(net1(), at->state, 3, o);
    const std::string where = at->name + ", every cap 1, quiescence 0, the candidate limit off";
    check_outcome(run.out, at->state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, kDepthThreeClaimsFrom, false));
    for (const NodeLog& n : run.nodes) {
      const NodeReport& r = n.rep;
      if (r.cap_stop_reading && r.cap_stop_reading->capture && r.cap_stop_reading->optional_quiet > 0 && r.hint != fractal::HintUse::Band &&
          r.hint != fractal::HintUse::Failed) {
        ++capture_stops;
      }
    }
    ++searches;
  }
  for (const Pos& p : cap_band_positions()) {
   for (const bool replay : {false, true}) {
    SearchOptions o = h_options(2, false);
    o.set_heuristics(false);
    o.late_move_caps = true;
    o.late_move_cap = {1, 1, 1, 1};
    o.hint_replay = replay;
    const Run run = run_search(net1(), p.state, 3, o);
    const std::string where = p.name + ", every cap 1, the candidate limit off, " + (replay ? "hints replayed" : "hints to the band");
    check_outcome(run.out, p.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, kDepthThreeClaimsFrom));
    const CapKinds own = cap_kinds(run.nodes, where);
    std::printf("  %s: %zu capped, %zu with a band hint, %zu passed a turn over, %zu stopped, %zu with no limit, %zu searched a capture past the cap with "
                "no band hint\n",
                where.c_str(), own.reached, own.band, own.passed_over, own.stops, own.limit_off, own.captures_unhinted);
    // Each run's own kinds (the last reviews, E2's F6), as the probe of 15 December 2026 found them: every run stops at its cap with
    // no candidate limit; with hints to the band, caps reached with a band hint, and on tempting: no candidate quiet turns passed over
    // with one in play; with hints replayed, a capture searched past the cap with no band hint, and on tempting: mated candidates a
    // quiet turn passed over.
    const bool no_candidate = p.name == "tempting: no candidate";
    const auto need = [&where](std::size_t count, const char* what) {
      if (count == 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": no " + what + " in its own search");
    };
    need(own.stops, "stop at the cap");
    need(own.limit_off, "cap reached with no candidate limit");
    if (!replay) need(own.band, "cap reached with a hint for the band");
    if (!replay && no_candidate) need(own.passed_over, "quiet turn passed over with a hint for the band in play");
    if (replay) need(own.captures_unhinted, "capture searched past the cap with no band hint");
    if (replay && !no_candidate) need(own.passed_over, "quiet turn passed over");
    add(band, own);
    ++searches;
   }
  }
  // With branches last on (search.hpp, BRANCHES LAST), under which more turns lie outside the candidate set and behind the cap: at the
  // mate in one beside optional boards the guard still withholds the cap, and a node all of whose turns are mated searches them all
  // and proves its loss.
  {
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.late_move_caps = true;
    o.late_move_cap = {1, 1, 1, 1};
    o.deepen = false;
    o.branches_last_root = true;
    o.branches_last_below = true;
    const std::string where = "a mate in one beside optional boards, every cap 1, quiescence 2, branches last on";
    const Run run = run_search(net1(), mate_in_one_beside_optional_boards(), 3, o);
    all.add(check_h_nodes(run.nodes, 1, o, where, kDepthThreeClaimsFrom));
    const CapKinds own = cap_kinds(run.nodes, where);
    std::printf("  %s: %zu capped, the guard withheld the cap at %zu, %zu proved their loss\n", where.c_str(), own.reached, own.withheld, own.loss_kept);
    CHECK(own.withheld > 0);
    CHECK(own.loss_kept > 0);
    ++searches;
  }
  drop_qreferences();
  std::printf("  %zu searches; every cap 1: %zu nodes capped, %zu where the guard withheld the cap (%zu escaped, %zu proved their loss); the default caps on wide "
              "position: %zu capped (%zu at depth 1, %zu at depth 2), %zu stops, %zu passed a turn over; hints to the band, no candidate "
              "limit: %zu capped, %zu with a band hint, %zu passed a turn over, %zu stopped, %zu with no limit, %zu searched a capture past the cap (%zu with no band hint); %zu stops "
              "leaving a capture with a quiet move on an optional board; %zu claims held\n",
              searches, guard.reached, guard.withheld, guard.escaped, guard.loss_kept, wide.reached, wide.by_depth[1], wide.by_depth[2], wide.stops, wide.passed_over,
              band.reached, band.band, band.passed_over, band.stops, band.limit_off, band.captures_past, band.captures_unhinted, capture_stops,
              all.claims + all.stored_claims);
  CHECK(guard.withheld > 0);
  CHECK(guard.loss_kept > 0);
  CHECK(guard.by_depth[1] > 0);
  CHECK(guard.by_depth[2] > 0);
  CHECK(wide.by_depth[1] > 0);
  CHECK(band.band > 0);
  CHECK(band.passed_over > 0);
  CHECK(band.stops > 0);
  CHECK(band.limit_off > 0);
  CHECK(band.captures_unhinted > 0);
  CHECK(capture_stops > 0);
  CHECK(all.claims + all.stored_claims > 0);
}

// ==== The chain digest: history, killers, reverse futility, IIR and the late-move caps on (the amendment's item B.6) ==

namespace {

// The digest_all of the search with HISTORY, KILLERS, REVERSE FUTILITY, INTERNAL ITERATIVE REDUCTION AND THE
// LATE-MOVE CAPS ON (chain_options(turns, 5): the caps at their defaults; iir_min_depth 2 as in
// kHistoryKillersRfpIir) and every other switch off, test net 1, quiescence 2 and 0, on each of positions() at
// iir_chain_depth's depth. Recorded on 8 December 2026 from the late-move caps' commit by running this case and
// copying the `history, killers, reverse futility, IIR and caps:` lines it prints. Each later commit's search with
// these on and its own switch off must reproduce them. (The same with the caps off is held to
// kHistoryKillersRfpIir.)
const HistoryAlone kHistoryKillersRfpIirCaps[] = {
    {"Very Small, start", 3318078227641050274ULL, 6746798960796141111ULL},
    {"Very Small - Open, start", 969562884234471821ULL, 2875083143159925012ULL},
    {"Small, start", 10690889328428390524ULL, 5001572155603979310ULL},
    {"Focused - Just Kings, start", 14827576107519361771ULL, 14251024406282405499ULL},
    {"Focused - Just Pawns, start", 2821590301115655692ULL, 338117344986681124ULL},
    {"Focused - Just Brawns, start", 18008856647913724650ULL, 17804516734533891490ULL},
    {"Very Small, seed 501, turn 1", 16874567747374826975ULL, 16834320588455536893ULL},
    {"Very Small, seed 501, turn 2", 2177544788069093239ULL, 12450019262060045853ULL},
    {"Very Small, seed 501, turn 3", 904976401837061130ULL, 8847220762974135125ULL},
    {"Very Small, seed 501, turn 4", 1794574608129859314ULL, 8191713297155385860ULL},
    {"Very Small, seed 501, turn 5", 10001241577645906170ULL, 6479828127982284740ULL},
    {"Very Small, seed 501, turn 6", 9880458559599561750ULL, 15067897496888080140ULL},
    {"Very Small, seed 502, turn 1", 12620396084872848992ULL, 1528789680734946734ULL},
    {"Very Small, seed 502, turn 2", 6725771508365211646ULL, 15370852688268865652ULL},
    {"Very Small, seed 502, turn 3", 8911213446511836776ULL, 9466476914611241107ULL},
    {"Very Small, seed 502, turn 4", 8412918075156712031ULL, 2656944422725158970ULL},
    {"Very Small, seed 502, turn 5", 17589792844011126941ULL, 10246511938060144026ULL},
    {"Very Small, seed 502, turn 6", 17647406831678062657ULL, 12937417686960508154ULL},
    {"Very Small - Open, seed 503, turn 1", 10913528012021172169ULL, 928821521211626164ULL},
    {"Very Small - Open, seed 503, turn 2", 9520536841828541490ULL, 10175061076455579437ULL},
    {"Very Small - Open, seed 503, turn 3", 16917454425125351580ULL, 1990447675088643700ULL},
    {"Very Small - Open, seed 503, turn 4", 6955489057744755924ULL, 18401361672472268171ULL},
    {"Very Small - Open, seed 503, turn 5", 3172053950668940144ULL, 4791273873110428265ULL},
    {"Very Small - Open, seed 503, turn 6", 7038187131318444477ULL, 10539125520688595281ULL},
    {"Very Small - Open, seed 504, turn 1", 14960648608317078996ULL, 1080506782180721318ULL},
    {"Very Small - Open, seed 504, turn 2", 536572519387903697ULL, 11353674828467707329ULL},
    {"Very Small - Open, seed 504, turn 3", 14210554936526004372ULL, 8156802718670625747ULL},
    {"Very Small - Open, seed 504, turn 4", 6443892036798639406ULL, 17293265304596799141ULL},
    {"Very Small - Open, seed 504, turn 5", 10050522374767328158ULL, 16180494364652525083ULL},
    {"Very Small - Open, seed 504, turn 6", 16614741617071027679ULL, 9145638259601134924ULL},
    {"Small, seed 505, turn 1", 11360190418925053838ULL, 15833571592817832123ULL},
    {"Small, seed 505, turn 2", 9717165947442066979ULL, 4404744749401044110ULL},
    {"Small, seed 505, turn 3", 3568066868380145665ULL, 17255893526410790174ULL},
    {"Small, seed 505, turn 4", 15010168225271704054ULL, 10044629106292506080ULL},
    {"Small, seed 505, turn 5", 7542870238045575900ULL, 5465790661063024428ULL},
    {"Small, seed 505, turn 6", 9856703180319814134ULL, 18360826523977902711ULL},
    {"Small, seed 506, turn 1", 7639358711286147218ULL, 13206989934152206596ULL},
    {"Small, seed 506, turn 2", 13987635551057158729ULL, 994723772268194829ULL},
    {"Small, seed 506, turn 3", 16843898144359646009ULL, 14535216649032529417ULL},
    {"Small, seed 506, turn 4", 10948353583445611078ULL, 3870588489656809600ULL},
    {"Small, seed 506, turn 5", 3233053974685364259ULL, 3396729241856847065ULL},
    {"Small, seed 506, turn 6", 9019493113439547342ULL, 419325912953560998ULL},
    {"Focused - Just Kings, seed 507, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 507, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 507, turn 3", 2362710350027819347ULL, 7495616119875381379ULL},
    {"Focused - Just Kings, seed 507, turn 4", 2996554882175215967ULL, 10276400810653338764ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 508, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 508, turn 3", 2593268721742399848ULL, 10117323374836063072ULL},
    {"Focused - Just Kings, seed 508, turn 4", 7851162007559335875ULL, 16340614313441139531ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14760295938705188739ULL, 9250733305048306431ULL},
    {"Focused - Just Kings, seed 508, turn 6", 204574818354323975ULL, 2370003485563480795ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 17229221402303455390ULL, 15633645019173059202ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 1580330717363605007ULL, 6460305254130037936ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 3281962839944940000ULL, 15979536000777682107ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 15977246604008337287ULL, 16004432857058965857ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 16336954597664800333ULL, 14006860412138958912ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 15611507529134589846ULL, 16299682481088632986ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 10443052154705402413ULL, 4491035050035192824ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 17094041331183377183ULL, 6528002751918840191ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 14331352373703941760ULL, 9915273799338308861ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 8893811677947566341ULL, 5725407274569573519ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 9483074310644333969ULL, 13035135019381421951ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 10192453634604188827ULL, 10454092476428625879ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 2593741654020849698ULL, 3008900606349086927ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 9052671454218909960ULL, 725644230387590581ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 6429409556866103707ULL, 14546007769126235743ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 3984527301896436346ULL, 11523346919556732357ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 18178279309190547730ULL, 275735055562290022ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 13799268345328702218ULL, 17111740991134373795ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 17105567344604193540ULL, 2575738258668360084ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 10251415371359070943ULL, 3544438152308822601ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 13622949574748626365ULL, 14856474437958662092ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6659672494521179858ULL, 9971515447095935831ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 15232868733199348246ULL},
    {"tempting: no candidate", 17986196925927465038ULL, 9306230456303046866ULL},
    {"tempting: mated candidates", 2227757614072270102ULL, 17402851611017967906ULL},
    {"an optional board for each side", 11335328092888686257ULL, 10782836200806783403ULL},
};

}  // namespace

TEST(heuristics_history_killers_reverse_futility_iir_and_caps_are_the_caps_commits_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kHistoryKillersRfpIirCaps), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t capped = 0;
  for (const Pos& p : sampled(list, "history, killers, reverse futility, IIR and caps, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kHistoryKillersRfpIirCaps[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      SearchOptions o = chain_options(k == 0 ? 2 : 0, 5);
      o.iir_min_depth = 2;
      Search search(net1(), o);
      const SearchOutcome out = search.run(at.state, iir_chain_depth(at));
      got[k] = digest_all(out, at.state.multiverse().even());
      capped += out.counters.cap_skips;
    }
    std::printf("  history, killers, reverse futility, IIR and caps: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(), static_cast<unsigned long long>(got[0]),
                static_cast<unsigned long long>(got[1]));
    if (got[0] != kHistoryKillersRfpIirCaps[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the caps commit's search");
    if (got[1] != kHistoryKillersRfpIirCaps[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the caps commit's search");
    ++compared;
  }
  std::printf("  %zu positions searched with history, killers, reverse futility, IIR and the late-move caps on under quiescence 2 and 0: each the "
              "caps commit's search, node for node, %llu turns the caps left\n",
              compared, static_cast<unsigned long long>(capped));
  CHECK(compared >= floor_of(82, 6));
  CHECK(capped > 0);
}

// ==== Late-move reductions (the design's section 6) ===============================================================

TEST(heuristics_late_move_reductions_where_they_apply_and_how_deep) {
  // late_move_reduction over every condition and its edges: the switch, PVS, a quiet turn, the first turn, the
  // mate guard, the mate threat, lmr_min_depth, lmr_after, the deeper reduction's depth and count, a PV node's
  // lmr_pv_less (never below 0, and r = 0 not reduced), and the reduced depth's floor of 1.
  using fractal::late_move_reduction;
  SearchOptions o;
  o.lmr = true;
  std::size_t checked = 0;
  const auto expect = [&checked](fractal::LateMoveReduction got, int depth, bool deep, const std::string& what) {
    ++checked;
    if (got.depth != depth || got.deep != deep) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               what + ": " + std::to_string(got.depth) + (got.deep ? " deep" : "") + ", not " + std::to_string(depth) + (deep ? " deep" : ""));
    }
  };
  // The defaults: d >= 3, after 4 turns, r 1; at d >= 6 after 12 turns, r 2; a PV node 1 less.
  for (int d = 1; d <= 8; ++d) {
    expect(late_move_reduction(o, false, d, 4, true, false, false), d >= 3 && d - 2 >= 1 && d - 2 < d - 1 ? std::max(d - 2, 1) : -1, false,
           "depth " + std::to_string(d) + ", 4 searched");
    expect(late_move_reduction(o, false, d, 12, true, false, false), d >= 6 ? std::max(d - 3, 1) : (d >= 3 ? d - 2 : -1), d >= 6,
           "depth " + std::to_string(d) + ", 12 searched");
  }
  expect(late_move_reduction(o, false, 5, 3, true, false, false), -1, false, "3 searched, lmr_after 4");
  expect(late_move_reduction(o, false, 6, 11, true, false, false), 4, false, "11 searched, lmr_deep_after 12");
  expect(late_move_reduction(o, true, 5, 6, true, false, false), -1, false, "a PV node: r 1 less 1 is 0, not reduced");
  expect(late_move_reduction(o, true, 7, 12, true, false, false), 5, true, "a PV node, the deeper reduction: r 2 less 1");
  expect(late_move_reduction(o, false, 5, 0, true, false, false), -1, false, "the first turn");
  expect(late_move_reduction(o, false, 5, 6, false, false, false), -1, false, "a turn that is not quiet");
  expect(late_move_reduction(o, false, 5, 6, true, true, false), -1, false, "the mate guard");
  expect(late_move_reduction(o, false, 5, 6, true, false, true), -1, false, "the mate threat");
  {
    SearchOptions off = o;
    off.lmr = false;
    expect(late_move_reduction(off, false, 5, 6, true, false, false), -1, false, "the switch off");
    SearchOptions no_pvs = o;
    no_pvs.pvs = false;
    expect(late_move_reduction(no_pvs, false, 5, 6, true, false, false), -1, false, "PVS off");
  }
  {
    // Far from the defaults: lmr_after 1, the deeper reduction from depth 3 after 2 turns, r 8: the floor of 1.
    SearchOptions far = o;
    far.lmr_after = 1;
    far.lmr_deep_depth = 3;
    far.lmr_deep_after = 2;
    far.lmr_r = 8;
    far.lmr_deep_r = 8;
    expect(late_move_reduction(far, false, 3, 1, true, false, false), 1, false, "r 8 at depth 3 after one turn: depth 1");
    expect(late_move_reduction(far, false, 3, 2, true, false, false), 1, true, "the deeper reduction at depth 3 after two turns");
    expect(late_move_reduction(far, true, 9, 2, true, false, false), 1, true, "a PV node, r 8 less 1");
    expect(late_move_reduction(far, false, 2, 5, true, false, false), -1, false, "depth 2, below lmr_min_depth 3");
    SearchOptions none = far;
    none.lmr_r = 0;
    none.lmr_deep_r = 0;
    expect(late_move_reduction(none, false, 9, 5, true, false, false), -1, false, "r 0: not reduced");
  }
  // lmr_min_depth's range keeps the reduced depth at 1 or more and below d - 1: 2 is refused.
  SearchOptions two = h_options(2, true);
  two.table_entries = 0;
  two.lmr_min_depth = 2;
  CHECK_THROWS_AS(Search(net1(), two), std::invalid_argument);
  std::printf("  %zu conditions of late-move reductions held, and lmr_min_depth 2 refused\n", checked);
  CHECK_EQ(checked, std::size_t{31});
}

namespace {

// What the reductions of a search's log did (the design's section 10, (e), (f) and (g)).
struct LmrKinds {
  std::size_t reduced = 0;         // children searched reduced
  std::size_t restored = 0;        // ... in check, so searched at the unreduced depth (e)
  std::size_t again = 0;           // reduced turns searched again at full depth: a shallower result passed alpha (f)
  std::size_t win_half = 0;        // reduced children whose shallower result proves a win, taken as a proven LOWER (g)
  std::size_t typed = 0;           // results the take rule typed by as_shallower
  std::size_t cut_short = 0;       // nodes cut short while they searched a reduced turn
};

LmrKinds lmr_kinds(const std::vector<NodeLog>& nodes) {
  LmrKinds k;
  for (const NodeLog& n : nodes) {
    const NodeReport& r = n.rep;
    if (r.asked_reduced) {
      ++k.reduced;
      if (r.restored) ++k.restored;
      if (!r.restored && r.result_depth < r.restore_depth && fractal::proves_win(r.result)) ++k.win_half;
    }
    k.again += r.lmr_researched;
    k.typed += r.shallower_taken;
    if (r.reduced > 0 && (r.end == NodeEnd::Aborted)) ++k.cut_short;
  }
  return k;
}

void add_kinds(LmrKinds& to, const LmrKinds& k) {
  to.reduced += k.reduced;
  to.restored += k.restored;
  to.again += k.again;
  to.win_half += k.win_half;
  to.typed += k.typed;
  to.cut_short += k.cut_short;
}

// The searches of the reductions' built case, chosen by a probe on 8 December 2026 (deepening off; test net 1):
// where a reduced child restored (the mates in one at depth 3), where a shallower result passed alpha and was searched
// again (the tempting root and Focused - Just Pawns' start at depth 4), and where the defaults reduce (Just Pawns at
// depth 4: a node of depth 3 that is no PV node, after four turns).
struct LmrRun {
  Pos pos;
  int depth;
  int turns;
  bool defaults;
  unsigned kinds;  // what this run must reach in its own search (the last reviews, E2's F6): the kinds below
};

// The kinds of lmr_kinds() a run of lmr_runs() requires of its own search.
constexpr unsigned kLmrRestored = 1;   // (e) a reduced child in check, restored
constexpr unsigned kLmrAgain = 2;      // (f) a reduced turn searched again at full depth
constexpr unsigned kLmrWinHalf = 4;    // (g) a reduced child's proven win taken as its LOWER half
constexpr unsigned kLmrTyped = 8;      // results typed by as_shallower
constexpr unsigned kLmrReduced = 16;   // turns reduced

// THE DESIGN'S (g), a reduced turn whose child proves a win at the reduced depth (the review of commits 6 to 8, finding 1),
// found by a probe of 1,930 random boards on 14 December 2026: one board, White to move at half-turn 2, the first board of
// its timeline. White: king g1, pawns f2, g2 and h2, rook f1, knight h1; Black: king f6, rook b7. A late quiet turn of
// White's, searched reduced from the root at depth 3 (lmr_after 1, lmr_pv_less 0), lets Black mate at once on the back
// rank; Black's node, of the reduced depth 1 and not in check, proves the mate (a mating score, LOWER, proven), and the root
// takes it as its win half, as_shallower's.
GameState reduced_win_position() {
  return fractal_test::single_line(
      2, {board_of({{"g1", pc(PieceKind::King, W)}, {"f2", pc(PieceKind::Pawn, W)}, {"g2", pc(PieceKind::Pawn, W)}, {"h2", pc(PieceKind::Pawn, W)},
                    {"f1", pc(PieceKind::Rook, W)}, {"h1", pc(PieceKind::Knight, W)}, {"f6", pc(PieceKind::King, B)}, {"b7", pc(PieceKind::Rook, B)}})});
}

std::vector<LmrRun> lmr_runs() {
  const Pos rw{"a reduced turn that lets Black mate (g)", reduced_win_position()};
  const Pos m1{"mate in one", mate_in_one()};
  const Pos m1o{"a mate in one beside optional boards", mate_in_one_beside_optional_boards()};
  const Pos tm{"tempting: mated candidates", tempting_mated_candidates()};
  const Pos jp{"Focused - Just Pawns, start", start_of("Focused - Just Pawns")};
  // (The kinds each run reached when it was chosen, every one required of it: the probe of 15 December 2026 on 2fe8973.)
  return {{m1, 3, 2, false, kLmrRestored | kLmrTyped | kLmrReduced},
          {m1, 3, 0, false, kLmrRestored | kLmrTyped | kLmrReduced},
          {m1o, 3, 2, false, kLmrRestored | kLmrTyped | kLmrReduced},
          {m1o, 3, 0, false, kLmrRestored | kLmrAgain | kLmrTyped | kLmrReduced},
          {tm, 4, 2, false, kLmrAgain | kLmrReduced},
          {jp, 4, 2, false, kLmrRestored | kLmrAgain | kLmrTyped | kLmrReduced},
          {jp, 4, 2, true, kLmrTyped | kLmrReduced},
          {rw, 3, 2, false, kLmrWinHalf | kLmrTyped | kLmrReduced}};
}

// Whether `k`, one run's kinds, holds every kind `want` names; the missing ones recorded as failures of `where`.
void require_lmr_kinds(const LmrKinds& k, unsigned want, const std::string& where) {
  const auto need = [&](unsigned bit, std::size_t count, const char* what) {
    if ((want & bit) != 0 && count == 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": no " + what + " in its own search");
  };
  need(kLmrRestored, k.restored, "reduced child restored in check (e)");
  need(kLmrAgain, k.again, "reduced turn searched again at full depth (f)");
  need(kLmrWinHalf, k.win_half, "reduced child's proven win taken as its LOWER half (g)");
  need(kLmrTyped, k.typed, "result typed by as_shallower");
  need(kLmrReduced, k.reduced, "turn reduced");
}

}  // namespace

TEST(heuristics_late_move_reductions_restored_searched_again_typed_and_cut_short) {
  // The design's section 10, (e) and (f), and the reductions' CUT SHORT rule. Every switch off but late-move
  // reductions, test net 1, deepening off, every node held by check_h_nodes (each reduced turn turn by turn: quiet,
  // not the first, after lmr_after turns, not under the guard or the threat, to the depth the rules give, searched
  // again at full depth when its shallower result passed alpha):
  //  - lmr_after 1 and lmr_pv_less 0 (so that the root, a PV node, reduces by lmr_r 1), on lmr_runs(): a reduced
  //    child in check restored (e), reduced turns searched again at full depth (f), results typed by as_shallower;
  //  - the defaults (lmr_after 4; at a PV node r 1 less 1 reduces nothing) at nodes of depth 3 below a root of depth 4:
  //    turns reduced;
  //  - lmr_after 1 under node limits of 40 to 1,280 nodes: nodes cut short while they searched a reduced turn;
  //  - the mate threat set through the test seam at every node below the root, depth 4: no turn reduced at such a
  //    node (check_h_nodes), where without the seam nodes below the root reduce.
  // The design's (g), a reduced child that proves a win at the reduced depth: reduced_win_position() at depth 3 (the
  // review of commits 6 to 8, finding 1), required; the loss half is printed. (A reduced turn that gives mate never
  // returns its verdict as a shallower result: its child is in check, so it restores the unreduced depth.)
  HTally all;
  LmrKinds far;
  LmrKinds defaults;
  LmrKinds limited;
  std::size_t loss_half = 0;
  std::uint64_t below_root_free = 0;
  std::uint64_t below_root_threat = 0;
  std::size_t threats = 0;
  std::size_t searches = 0;
  const auto lmr_options = [](int turns, bool at_defaults) {
    SearchOptions o = h_options(turns, true);
    o.set_heuristics(false);
    o.lmr = true;
    o.deepen = false;
    if (!at_defaults) {
      o.lmr_after = 1;
      o.lmr_pv_less = 0;
    }
    return o;
  };
  for (const LmrRun& c : lmr_runs()) {
    const SearchOptions o = lmr_options(c.turns, c.defaults);
    const Run run = run_search(net1(), c.pos.state, c.depth, o);
    const std::string where = c.pos.name + ", depth " + std::to_string(c.depth) + ", quiescence " + std::to_string(c.turns) + (c.defaults ? ", the defaults" : ", lmr_after 1");
    check_outcome(run.out, c.pos.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, c.depth - 1, c.depth <= 3));
    const LmrKinds own = lmr_kinds(run.nodes);
    require_lmr_kinds(own, c.kinds, where);
    add_kinds(c.defaults ? defaults : far, own);
    for (const NodeLog& n : run.nodes) {
      if (n.rep.asked_reduced && !n.rep.restored && n.rep.result_depth < n.rep.restore_depth && fractal::proves_loss(n.rep.result)) ++loss_half;
    }
    ++searches;
  }
  // THE CAP OF A RESTORED CHILD (the last reviews, E1's F3 and its E17: a restored child's cap read at its reduced depth passed
  // every case): the runs of lmr_runs() of depth 3 again with the late-move caps on, every cap different (1, 2, 3, 4), so that
  // the cap of the depth a restored child searches at differs from its reduced depth's; check_h_nodes holds the cap of the
  // searched depth at every node, and a restored node with a cap is required.
  std::size_t restored_capped = 0;
  for (const LmrRun& c : lmr_runs()) {
    if (c.depth != 3) continue;
    SearchOptions o = lmr_options(c.turns, false);
    o.late_move_caps = true;
    o.late_move_cap = {1, 2, 3, 4};
    const Run run = run_search(net1(), c.pos.state, c.depth, o);
    const std::string where = c.pos.name + ", depth 3, quiescence " + std::to_string(c.turns) + ", lmr_after 1, the caps 1, 2, 3, 4";
    check_outcome(run.out, c.pos.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, c.depth - 1, true));
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q < 0 && n.rep.restored && n.rep.cap != 0) ++restored_capped;
    }
    ++searches;
  }
  const Pos pawns{"Focused - Just Pawns, start", start_of("Focused - Just Pawns")};
  for (std::uint64_t limit = 40; limit <= 1280; limit *= 2) {
    SearchOptions o = lmr_options(2, false);
    o.node_limit = limit;
    const Run run = run_search(net1(), pawns.state, 4, o);
    const std::string where = pawns.name + ", lmr_after 1, node limit " + std::to_string(limit);
    check_outcome(run.out, pawns.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, 3, false));
    add_kinds(limited, lmr_kinds(run.nodes));
    ++searches;
  }
  for (const bool seam : {false, true}) {
    const SearchOptions o = lmr_options(2, false);
    SearchSeams seams;
    if (seam) seams.mate_threat = [](const GameState&, int, int) { return true; };
    const Run run = run_search(net1(), pawns.state, 4, o, seams);
    const std::string where = pawns.name + ", lmr_after 1, depth 4" + (seam ? ", the mate threat set below the root" : "");
    check_outcome(run.out, pawns.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, 3, false));
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q >= 0 || n.rep.ply == 0) continue;
      if (n.rep.mate_threat) ++threats;
      (seam ? below_root_threat : below_root_free) += n.rep.reduced;
    }
    ++searches;
  }
  // A SEARCH AGAIN CUT SHORT (the review of commits 6 to 8, finding 3): the stop predicate (the test seam) set the moment the
  // k-th reduced child returns a shallower result (k = 1 to 12), so that where its parent searches the turn again at full
  // depth that search is refused at its first node; tempting: mated candidates and Focused - Just Pawns' start at depth 4
  // (lmr_after 1, lmr_pv_less 0, deepening off). check_h_nodes holds every node: a node that takes such a turn and goes on
  // to another fails ("a turn whose search was cut short, and a later turn searched after it"). The searches again so cut
  // short are counted and required.
  // (A short list, two positions, each of whose elements is twelve searches (the common brief's rule for short lists): in a
  // sanitiser build every kSanitiserLimitStride-th stop from the first, 1 and 7, and the last, 12, by its index, through the one
  // helper; at Focused - Just Pawns' start also 9, by its index, the first stop at which a search again is cut short there (a
  // probe of 15 December 2026: at 9, 10 and 11 only); every stop elsewhere.)
  std::vector<std::uint64_t> stops;
  for (std::uint64_t k = 1; k <= 12; ++k) stops.push_back(k);
  const auto stop_name = [](std::uint64_t k) { return "the stop after reduced child " + std::to_string(k); };
  std::size_t again_cut = 0;
  for (const Pos& p : {Pos{"tempting: mated candidates", tempting_mated_candidates()}, pawns}) {
    const std::vector<std::uint64_t> stops_taken =
        p.name == pawns.name ? sampled_by(stops, kSanitiserLimitStride, "the searches again cut short at Focused - Just Pawns' start", "stops", {8, 11}, stop_name)
                             : sampled_by(stops, kSanitiserLimitStride, "the searches again cut short at tempting: mated candidates", "stops", {11}, stop_name);
    std::size_t again_cut_here = 0;
    for (const std::uint64_t k : stops_taken) {
      const SearchOptions o = lmr_options(2, false);
      std::vector<NodeLog> logged;
      std::uint64_t shallower_seen = 0;
      bool stop = false;
      SearchSeams seams;
      seams.on_node = [&logged, &shallower_seen, &stop, k](const NodeReport& rep) {
        logged.push_back({*rep.state, rep});
        logged.back().rep.state = nullptr;
        if (rep.asked_reduced && !rep.restored && rep.result_depth < rep.restore_depth && ++shallower_seen == k) stop = true;
      };
      seams.should_stop = [&stop]() { return stop; };
      Search search(net1(), o, seams);
      const SearchOutcome out = search.run(p.state, 4);
      const std::string where = p.name + ", lmr_after 1, depth 4, stopped after the reduced child " + std::to_string(k);
      check_outcome(out, p.state, where);
      if (!out.turn) t5d_test::record_failure(__FILE__, __LINE__, where + ": no turn");
      all.add(check_h_nodes(logged, 1, o, where, 3, false));
      for (std::size_t j = 0; j + 1 < logged.size(); ++j) {
        const NodeReport& a = logged[j].rep;
        const NodeReport& b = logged[j + 1].rep;
        if (a.q < 0 && b.q < 0 && a.ply == b.ply && a.asked_reduced && !a.restored && a.result_depth < a.restore_depth && !b.asked_reduced &&
            b.end == NodeEnd::Refused && logged[j].state.zobrist() == logged[j + 1].state.zobrist()) {
          ++again_cut;
          ++again_cut_here;
        }
      }
      ++searches;
    }
    // Each position cuts a search again short in its own stops (the last reviews, E2's F6).
    if (again_cut_here == 0) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": no search again at full depth cut short at its first node");
  }
  drop_qreferences();
  std::printf("  %zu searches; lmr_after 1: %zu reduced, %zu restored in check, %zu searched again at full depth, %zu typed, %zu proven wins and %zu "
              "proven losses at the reduced depth taken as their halves; the defaults: %zu reduced; under node limits: %zu reduced, %zu nodes cut "
              "short in a reduced turn; the mate threat: %llu reductions below the root without it, %llu with it at %zu nodes; %zu searches again at full "
              "depth cut short at their first node; %zu restored nodes with a cap (the caps 1, 2, 3, 4); %zu claims held\n",
              searches, far.reduced, far.restored, far.again, far.typed, far.win_half, loss_half, defaults.reduced, limited.reduced, limited.cut_short,
              static_cast<unsigned long long>(below_root_free), static_cast<unsigned long long>(below_root_threat), threats, again_cut, restored_capped,
              all.claims + all.stored_claims);
  CHECK(far.restored > 0);
  CHECK(far.again > 0);
  CHECK(far.typed > 0);
  CHECK(far.win_half > 0);
  CHECK(restored_capped > 0);
  CHECK(again_cut > 0);
  CHECK(defaults.reduced > 0);
  CHECK(limited.cut_short > 0);
  CHECK(below_root_free > 0);
  CHECK_EQ(below_root_threat, std::uint64_t{0});
  CHECK(threats > 0);
  CHECK(all.claims + all.stored_claims > 0);
}

// ==== The chain digest: history, killers, reverse futility, IIR, the caps and the reductions on (item B.6) ==========

namespace {

// The digest_all of the search with HISTORY, KILLERS, REVERSE FUTILITY, INTERNAL ITERATIVE REDUCTION, THE LATE-MOVE
// CAPS AND LATE-MOVE REDUCTIONS ON (chain_options(turns, 6): the caps and the reductions at their defaults but
// lmr_pv_less 0; iir_min_depth 2) and every other switch off, test net 1, quiescence 2 and 0, on each of positions() at
// iir_chain_depth's depth. Recorded on 8 December 2026 from the reductions' commit by running this case and copying
// the `... caps and reductions:` lines it prints. Each later commit's search with these on and its own switch off
// must reproduce them. (The same with the reductions off is held to kHistoryKillersRfpIirCaps.)
const HistoryAlone kHistoryKillersRfpIirCapsLmr[] = {
    {"Very Small, start", 3318078227641050274ULL, 6746798960796141111ULL},
    {"Very Small - Open, start", 14614810857848398898ULL, 550303786640698954ULL},
    {"Small, start", 3117977195421001156ULL, 11228362306595357762ULL},
    {"Focused - Just Kings, start", 14827576107519361771ULL, 14251024406282405499ULL},
    {"Focused - Just Pawns, start", 1402493097411348583ULL, 10589322150707215303ULL},
    {"Focused - Just Brawns, start", 462440730912322740ULL, 17368991594697718712ULL},
    {"Very Small, seed 501, turn 1", 16874567747374826975ULL, 16834320588455536893ULL},
    {"Very Small, seed 501, turn 2", 14654652390192517157ULL, 2401769157274913015ULL},
    {"Very Small, seed 501, turn 3", 14809830570771546872ULL, 17193929191934717835ULL},
    {"Very Small, seed 501, turn 4", 1794574608129859314ULL, 8191713297155385860ULL},
    {"Very Small, seed 501, turn 5", 10001241577645906170ULL, 6479828127982284740ULL},
    {"Very Small, seed 501, turn 6", 9880458559599561750ULL, 15067897496888080140ULL},
    {"Very Small, seed 502, turn 1", 3314807401044897020ULL, 3120946329016450278ULL},
    {"Very Small, seed 502, turn 2", 6725771508365211646ULL, 15370852688268865652ULL},
    {"Very Small, seed 502, turn 3", 11307428436471668534ULL, 12294374204911295037ULL},
    {"Very Small, seed 502, turn 4", 137911436597916171ULL, 17706737988853555158ULL},
    {"Very Small, seed 502, turn 5", 17589792844011126941ULL, 7400406681584235780ULL},
    {"Very Small, seed 502, turn 6", 17647406831678062657ULL, 12937417686960508154ULL},
    {"Very Small - Open, seed 503, turn 1", 10372474255598235939ULL, 6928371349497483444ULL},
    {"Very Small - Open, seed 503, turn 2", 2622694832861353058ULL, 10626697773906407021ULL},
    {"Very Small - Open, seed 503, turn 3", 1255292802583891034ULL, 14647050120685929456ULL},
    {"Very Small - Open, seed 503, turn 4", 14813727683205983925ULL, 11414788916558794807ULL},
    {"Very Small - Open, seed 503, turn 5", 3172053950668940144ULL, 4791273873110428265ULL},
    {"Very Small - Open, seed 503, turn 6", 7038187131318444477ULL, 10539125520688595281ULL},
    {"Very Small - Open, seed 504, turn 1", 14960648608317078996ULL, 1080506782180721318ULL},
    {"Very Small - Open, seed 504, turn 2", 7034901820366478667ULL, 17659900286414481121ULL},
    {"Very Small - Open, seed 504, turn 3", 14210554936526004372ULL, 8156802718670625747ULL},
    {"Very Small - Open, seed 504, turn 4", 17641760430297656959ULL, 14159652607163510741ULL},
    {"Very Small - Open, seed 504, turn 5", 10050522374767328158ULL, 1315728095275268103ULL},
    {"Very Small - Open, seed 504, turn 6", 16614741617071027679ULL, 9145638259601134924ULL},
    {"Small, seed 505, turn 1", 7321356542870365750ULL, 5347779370936816491ULL},
    {"Small, seed 505, turn 2", 3496749446123444353ULL, 8653146153358021014ULL},
    {"Small, seed 505, turn 3", 10312115248679216268ULL, 6921682450853138817ULL},
    {"Small, seed 505, turn 4", 4159175582427960986ULL, 9886178104030113465ULL},
    {"Small, seed 505, turn 5", 7827920403801225056ULL, 15638405571515745021ULL},
    {"Small, seed 505, turn 6", 1153160542005290099ULL, 8919331740743263365ULL},
    {"Small, seed 506, turn 1", 6513890339827126349ULL, 3034672837909629813ULL},
    {"Small, seed 506, turn 2", 3943986878110989207ULL, 6175330347947960219ULL},
    {"Small, seed 506, turn 3", 8331368428542032991ULL, 9587067797300425780ULL},
    {"Small, seed 506, turn 4", 2775622602566591478ULL, 9194008836216904179ULL},
    {"Small, seed 506, turn 5", 8609138655634892129ULL, 3063094514089084835ULL},
    {"Small, seed 506, turn 6", 4339304549100320539ULL, 5143109140124306527ULL},
    {"Focused - Just Kings, seed 507, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 507, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 507, turn 3", 2362710350027819347ULL, 7495616119875381379ULL},
    {"Focused - Just Kings, seed 507, turn 4", 2996554882175215967ULL, 10276400810653338764ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 508, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 508, turn 3", 6094032480784089520ULL, 2179631882399185836ULL},
    {"Focused - Just Kings, seed 508, turn 4", 7851162007559335875ULL, 16340614313441139531ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14760295938705188739ULL, 9250733305048306431ULL},
    {"Focused - Just Kings, seed 508, turn 6", 204574818354323975ULL, 2370003485563480795ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 11584632708390940564ULL, 17067393250881753497ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 2508292016052396458ULL, 18179301574796034770ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 704222366766745875ULL, 9766042593197683461ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 15977246604008337287ULL, 16004432857058965857ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 16336954597664800333ULL, 14006860412138958912ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 15611507529134589846ULL, 16299682481088632986ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 9691151863393250799ULL, 5533867682693114541ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 133138330727656187ULL, 15691197248419887471ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 15280375571704245201ULL, 6644183194291204125ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 17259845810486006733ULL, 12794690002424386887ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 18029995227556069644ULL, 12591157581357340889ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 10192453634604188827ULL, 10454092476428625879ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 3327304741691124949ULL, 3708020648157881007ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 663063536039069404ULL, 117901847926534240ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 10253865605517826067ULL, 340591092608746849ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 9758837802152667444ULL, 12740379526422826791ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 5687898190644410132ULL, 16638441385708316014ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 18357157353103250242ULL, 8896616544080697579ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 13554394545474483129ULL, 16223017924215404426ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 3483516168602671583ULL, 4678824041468710480ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 15597057495588946597ULL, 11278397071874877192ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6659672494521179858ULL, 9971515447095935831ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 15232868733199348246ULL},
    {"tempting: no candidate", 4042600669172345614ULL, 13987636859034517770ULL},
    {"tempting: mated candidates", 3831112135914135317ULL, 13714712186073550805ULL},
    {"an optional board for each side", 11335328092888686257ULL, 10782836200806783403ULL},
};

}  // namespace

TEST(heuristics_history_killers_reverse_futility_iir_caps_and_reductions_are_the_reductions_commits_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kHistoryKillersRfpIirCapsLmr), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t reduced = 0;
  for (const Pos& p : sampled(list, "history, killers, reverse futility, IIR, caps and reductions, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kHistoryKillersRfpIirCapsLmr[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      SearchOptions o = chain_options(k == 0 ? 2 : 0, 6);
      o.iir_min_depth = 2;
      Search search(net1(), o);
      const SearchOutcome out = search.run(at.state, iir_chain_depth(at));
      got[k] = digest_all(out, at.state.multiverse().even());
      reduced += out.counters.lmr_reductions;
    }
    std::printf("  history, killers, reverse futility, IIR, caps and reductions: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(),
                static_cast<unsigned long long>(got[0]), static_cast<unsigned long long>(got[1]));
    if (got[0] != kHistoryKillersRfpIirCapsLmr[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the reductions commit's search");
    if (got[1] != kHistoryKillersRfpIirCapsLmr[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the reductions commit's search");
    ++compared;
  }
  std::printf("  %zu positions searched with history, killers, reverse futility, IIR, the caps and the reductions on under quiescence 2 and 0: "
              "each the reductions commit's search, node for node, %llu turns reduced\n",
              compared, static_cast<unsigned long long>(reduced));
  CHECK(compared >= floor_of(82, 6));
  CHECK(reduced > 0);
}

// ==== Board-rank pruning (the design's section 6) ==================================================================

TEST(heuristics_board_rank_a_sub_moves_rank_is_the_options_of_its_board_scored_strictly_higher) {
  // OptionScorer::rank against a count of its own: on positions of one to three mandatory boards and with optional
  // boards, the main scorer (role Below; with no order, and with history full of noise and killers), told to record,
  // given to a generator through a scorer of the test's that records every score it asks; for every sub-move of the
  // first 60 turns the generator yields, the rank is the number of recorded options of the board it leaves that
  // scored strictly higher than it (its own score, from move_score on that board). A scorer no generator asked
  // records nothing, ranks every move 0 and says so (recorded()); a generator its budget stopped while building its
  // axes asked nothing and yields nothing. With the ordered scorer, history is then changed (as quiet cut-offs in the
  // node's subtree change it) and every sub-move ranked again: its rank does not move, though its live score does (the
  // review of commits 6 to 8, finding 8), and rank() counts no killer hit (its D18). Each scorer is held with branches last
  // (search.hpp) off and on: the last position has captures back in time, which score otherwise under it.
  std::size_t ranked = 0;
  std::size_t nonzero = 0;
  std::size_t turns = 0;
  std::size_t drift_compared = 0;
  std::size_t drift_moved = 0;  // sub-moves whose live score the change of history moved
  const std::vector<Pos> where = {{"Very Small, start", start_of("Very Small")},
                                  {"an optional board for each side", optional_for_both()},
                                  {"a mate in one beside optional boards", mate_in_one_beside_optional_boards()},
                                  {"wide_position(2, 0, 5)", wide_position(2, 0, 5)},
                                  {"wide_position(3, 1, 5)", wide_position(3, 1, 5)},
                                  *std::find_if(positions().begin(), positions().end(), [](const Pos& x) { return x.name == "Very Small - Open, seed 503, turn 4"; })};
  const fractal::OrderingValues ordering = fractal::ordering_values(net1());
  for (const Pos& p : where) {
    for (const int form : {0, 1, 2, 3}) {
      const bool ordered = form % 2 == 1;
      const bool branches_last = form >= 2;
      std::optional<QuietOrder> order;
      HistoryTable history;
      KillerSlots killers;
      std::uint64_t hits = 0;
      if (ordered) {
        MoveList moves;
        generate_moves(p.state, moves);
        history = noisy_history(moves, p.state.to_move(), 64, 17);
        const std::vector<Move> quiet = quiet_options(p.state);
        if (quiet.size() >= 2) {
          killers.record(std::vector<Move>{quiet[0]}, 1);
          killers.record(std::vector<Move>{quiet[1]}, 1);
        }
        QuietOrder q;
        q.levels = fractal::quiet_levels(true, 64);
        q.history_max = 64;
        q.history = &history;
        q.killers = &killers;
        q.killer_hits = &hits;
        order = q;
      }
      OptionScorer scorer(p.state, ordering, fractal::ScoreRole::Below, {}, order, branches_last);
      REQUIRE(scorer.fits());
      CHECK(!scorer.recorded());
      scorer.record_scores();
      const CountingScorer counting(scorer);
      TurnGenerator gen(p.state, counting, TurnUnit::Successors);
      CHECK(scorer.recorded());
      std::vector<std::pair<Move, int>> got_ranks;
      for (int k = 0; k < 60; ++k) {
        const std::optional<t5d::GeneratedTurn> t = gen.next();
        if (!t) break;
        ++turns;
        for (const Move& m : t->moves) {
          const int want = counting.above(m.from_timeline, scorer.move_score(m, m.from_timeline));
          // rank() counts no killer hit (the review of commits 6 to 8, D18).
          const std::uint64_t hits_before = hits;
          const int got = scorer.rank(m);
          if (hits != hits_before) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": rank() counted a killer hit");
          got_ranks.emplace_back(m, got);
          ++ranked;
          if (got > 0) ++nonzero;
          if (got != want) {
            t5d_test::record_failure(__FILE__, __LINE__, p.name + (ordered ? ", ordered" : "") + (branches_last ? ", branches last" : "") + ": a sub-move ranked " + std::to_string(got) + ", " +
                                                             std::to_string(want) + " options of its board scored higher");
          }
        }
      }
      // History moves in the node's subtree after its generator was built (the same mover's quiet cut-offs two plies
      // down): a rank counts the options against the sub-move's score as the generator was given it, so it does not move
      // (the review of commits 6 to 8, finding 8: it read the live history).
      if (ordered && !got_ranks.empty()) {
        MoveList again_moves;
        generate_moves(p.state, again_moves);
        history = noisy_history(again_moves, p.state.to_move(), 64, 99);
        for (const auto& [m, was] : got_ranks) {
          ++drift_compared;
          if (scorer.move_score(m, m.from_timeline) != counting.recorded_score(m)) ++drift_moved;
          if (scorer.rank(m) != was) {
            t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a rank moved with history after the generator was built: " + std::to_string(scorer.rank(m)) +
                                                             ", " + std::to_string(was) + " before");
          }
        }
      }
    }
    // Told to record and given to no generator: nothing recorded, every rank 0.
    OptionScorer idle(p.state, ordering, fractal::ScoreRole::Below);
    idle.record_scores();
    CHECK(!idle.recorded());
    for (const Move& m : quiet_options(p.state)) CHECK_EQ(idle.rank(m), 0);
  }
  // A generator whose budget stops it before its axes are scored asks nothing.
  {
    const GameState g = wide_position(3, 1, 5);
    OptionScorer scorer(g, ordering, fractal::ScoreRole::Below);
    scorer.record_scores();
    const CountingScorer counting(scorer);
    TurnGenerator gen(g, counting, TurnUnit::Successors, t5d::SearchBudget::nodes(1));
    if (counting.asked() == 0) {
      CHECK(!scorer.recorded());
      CHECK(!gen.next().has_value());
    }
    std::printf("  a generator of budget 1 on wide_position(3, 1, 5): %zu scores asked\n", counting.asked());
  }
  std::printf("  %zu turns, %zu sub-moves ranked (%zu above 0), each the count of its board's options scored strictly higher; after history moved, "
              "%zu ranked again (%zu of them with a live score moved), each rank as before\n",
              turns, ranked, nonzero, drift_compared, drift_moved);
  CHECK(ranked > 100);
  CHECK(nonzero > 0);
  CHECK(drift_moved > 0);
}

namespace {

std::vector<Pos> rank_positions() {
  return {{"wide_position(2, 0, 5)", wide_position(2, 0, 5)},
          {"wide_position(2, 0, 6)", wide_position(2, 0, 6)},
          {"an optional board for each side", optional_for_both()},
          {"a mate in one beside optional boards", mate_in_one_beside_optional_boards()}};
}

}  // namespace

TEST(heuristics_board_rank_pruning_skips_withheld_by_the_guard_and_the_threat_and_at_its_defaults) {
  // Every switch off but board-rank pruning, test net 1, every node held by check_h_nodes (each turn skipped by rank:
  // quiet, of rank_min_moves sub-moves or more, its ranks' sum at least (rank_base + d) x its sub-moves, at a node
  // that is no PV node, not the root, past rank_after turns, not under the threat):
  //  - rank_after 0 and rank_base 0, depth 2, quiescence 0, the limit off, on rank_positions(): turns skipped by rank
  //    (those the mate guard kept are counted and printed: no node of these searches met the rule with its best mated
  //    or before its first turn);
  //  - the defaults (rank_after 12, rank_base 6), depth 3, the limit off, on wide_position(2, 0, 5): turns skipped;
  //  - rank_after 0 and rank_base 0 with the mate threat set through the test seam at every node below the root, on
  //    wide_position(2, 0, 5): no turn skipped by rank (check_h_nodes), turns kept by the threat, where without it
  //    turns are skipped;
  //  - THE MATE GUARD (the review of commits 6 to 8, finding 5; ruling 8's alternative): the start of Misc - Timeline
  //    Strategos (two timelines, so that a turn has two sub-moves) at depth 5 on the bootstrap net, board-rank pruning with
  //    rank_after 0 and rank_base 0, history, killers, reverse futility, IIR, the caps and the reductions on at their
  //    defaults, the search's other defaults (a probe of 14 December 2026: 37,894 nodes, one turn the rule weighed past its
  //    bar at a node whose best was mated, and so kept; at depth 4, and with the other devices off, none): every node held to
  //    check_h_nodes' rules, which hold every turn the rule weighed (no claim to the reference); the case requires a turn
  //    kept past its bar by a mated best.
  // (Quiescence 2 with the limit off cost 628 user seconds in Release on these positions: the sweep's rows hold it.)
  HTally all;
  std::size_t kept_by_mated_best = 0;
  std::uint64_t far_skips = 0;
  std::uint64_t far_withheld = 0;
  std::uint64_t default_skips = 0;
  std::uint64_t threat_skips = 0;
  std::uint64_t threat_withheld = 0;
  std::size_t searches = 0;
  const auto rank_options = [](int turns, bool far) {
    SearchOptions o = h_options(turns, false);
    o.set_heuristics(false);
    o.rank_pruning = true;
    if (far) {
      o.rank_after = 0;
      o.rank_base = 0;
    }
    return o;
  };
  for (const Pos& p : rank_positions()) {
    const SearchOptions o = rank_options(0, true);
    const Run run = run_search(net1(), p.state, 2, o);
    const std::string where = p.name + ", rank_after 0, rank_base 0, quiescence 0";
    check_outcome(run.out, p.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where));
    far_skips += run.out.counters.rank_skips;
    far_withheld += run.out.counters.rank_withheld;
    ++searches;
  }
  const Pos wide{"wide_position(2, 0, 5)", wide_position(2, 0, 5)};
  {
    const SearchOptions o = rank_options(2, false);
    const Run run = run_search(net1(), wide.state, 3, o);
    const std::string where = wide.name + ", the defaults, depth 3";
    check_outcome(run.out, wide.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, kDepthThreeClaimsFrom, false));
    default_skips += run.out.counters.rank_skips;
    ++searches;
  }
  // THE RULE FROM ITS FIRST TURN (the last reviews, E2's F2 and its E23: the rule applied one turn late passed every case):
  // rank_after 1 and rank_base 0, depth 3, quiescence 2, the limit off, on wide_position(2, 0, 5) (the main search's claims held
  // from ply 2, as at the defaults below): turns weighed when exactly rank_after turns had been searched, past their bar, are
  // required (a probe of 15 December 2026: 22; at depth 2, none).
  std::size_t first_eligible_met = 0;
  {
    SearchOptions o = rank_options(2, true);
    o.rank_after = 1;
    const Run run = run_search(net1(), wide.state, 3, o);
    const std::string where = wide.name + ", rank_after 1, rank_base 0, quiescence 2, depth 3";
    check_outcome(run.out, wide.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where, kDepthThreeClaimsFrom, false));
    for (const NodeLog& n : run.nodes) {
      for (const fractal::RankWeighed& w : n.rep.rank_weighed) {
        const std::int64_t bar = (std::int64_t{o.rank_base} + n.rep.searched_depth) * static_cast<std::int64_t>(w.moves);
        if (w.searched == static_cast<std::uint64_t>(o.rank_after) && w.sum >= bar) ++first_eligible_met;
      }
    }
    ++searches;
  }
  // GENERATORS STOPPED PART-WAY (the last reviews, E2's F2): generator_nodes 20 (its default 100,000), so that a node's
  // generator stops after a few turns (its budget, 20 and the position's move count, is spent by its construction and its first
  // pulls); rank_after 0 and rank_base 0, wide_position(2, 0, 5) at depth 2, quiescence 0, the limit off: every node held by
  // check_h_nodes (each turn the rank rule weighed, each turn the generator yielded accounted for), and a node whose generator
  // yielded turns and was then stopped, with a turn weighed by rank, is required. (A node whose scorer recorded nothing, its
  // generator stopped while it built its axes, yields no turn at all and so weighs none. Under the budget rule, generator_nodes 1
  // or more, no construction stops: a probe of 15 December 2026 built 2,397,414 generators at generator_nodes 1, under their own
  // rules and again with castling on optional boards off, and none stopped while it built its axes. The rank case above holds a
  // generator stopped so by a budget of its own, at the scorer.)
  std::size_t stopped_weighing = 0;
  {
    SearchOptions o = rank_options(0, true);
    o.generator_nodes = 20;
    const Run run = run_search(net1(), wide.state, 2, o);
    const std::string where = wide.name + ", rank_after 0, rank_base 0, generator_nodes 20";
    check_outcome(run.out, wide.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where));
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q < 0 && n.rep.yielded > 0 && n.rep.generator_stop != fractal::BudgetStop::None && !n.rep.rank_weighed.empty()) ++stopped_weighing;
    }
    ++searches;
  }
  {
    const SearchOptions o = rank_options(0, true);
    SearchSeams seams;
    seams.mate_threat = [](const GameState&, int, int) { return true; };
    const Run run = run_search(net1(), wide.state, 2, o, seams);
    const std::string where = wide.name + ", rank_after 0, rank_base 0, the mate threat set below the root";
    check_outcome(run.out, wide.state, where);
    all.add(check_h_nodes(run.nodes, 1, o, where));
    threat_skips += run.out.counters.rank_skips;
    threat_withheld += run.out.counters.rank_withheld;
    ++searches;
  }
  {
    SearchOptions o;
    o.eval_cache = 256;
    o.table_entries = std::size_t{1} << 16;
    o.set_heuristics(false);
    o.history = true;
    o.killers = true;
    o.reverse_futility = true;
    o.iir = true;
    o.late_move_caps = true;
    o.lmr = true;
    o.rank_pruning = true;
    o.rank_after = 0;
    o.rank_base = 0;
    const GameState root = start_of("Misc - Timeline Strategos");
    const Run run = run_search(boot(), root, 5, o);
    const std::string where = "Misc - Timeline Strategos, start, depth 5, rank_after 0, rank_base 0, the devices before it at their defaults";
    check_outcome(run.out, root, where);
    all.add(check_h_nodes(run.nodes, 0, o, where, fractal::kMaxPly + 1, false));
    for (const NodeLog& n : run.nodes) {
      for (const fractal::RankWeighed& w : n.rep.rank_weighed) {
        const std::int64_t bar = (std::int64_t{o.rank_base} + n.rep.searched_depth) * static_cast<std::int64_t>(w.moves);
        if (!w.skipped && w.sum >= bar && w.searched > 0 && fractal::is_mated_score(w.best)) ++kept_by_mated_best;
      }
    }
    ++searches;
  }
  drop_qreferences();
  std::printf("  %zu searches; rank_after 0, rank_base 0: %llu turns skipped by rank, %llu kept by the guard; the defaults at depth 3: %llu "
              "skipped; the mate threat set: %llu skipped, %llu kept; Misc - Timeline Strategos: %zu turns kept past their bar by a mated best; "
              "rank_after 1: %zu turns weighed past their bar after exactly one turn; generator_nodes 20: %zu nodes stopped part-way that weighed a "
              "turn; %zu sums counted again by brute force; %zu claims held\n",
              searches, static_cast<unsigned long long>(far_skips), static_cast<unsigned long long>(far_withheld),
              static_cast<unsigned long long>(default_skips), static_cast<unsigned long long>(threat_skips),
              static_cast<unsigned long long>(threat_withheld), kept_by_mated_best, first_eligible_met, stopped_weighing, all.rank_recounted,
              all.claims + all.stored_claims);
  CHECK(kept_by_mated_best > 0);
  CHECK(first_eligible_met > 0);
  CHECK(stopped_weighing > 0);
  CHECK(all.rank_recounted > 0);
  CHECK(far_skips > 0);
  CHECK(default_skips > 0);
  CHECK_EQ(threat_skips, std::uint64_t{0});
  CHECK(threat_withheld > 0);
}

// ==== The chain digest: every device built so far on (the amendment's item B.6) =====================================

namespace {

// The digest_all of the search with HISTORY, KILLERS, REVERSE FUTILITY, IIR, THE LATE-MOVE CAPS, LATE-MOVE
// REDUCTIONS AND BOARD-RANK PRUNING ON (chain_options(turns, 7): rank pruning at its defaults; iir_min_depth 2) and
// the null move off, test net 1, quiescence 2 and 0, on each of positions() at iir_chain_depth's depth. Recorded on
// 8 December 2026 from board-rank pruning's commit by running this case and copying the `... and rank pruning:`
// lines it prints. The null move's commit, with its switch off, must reproduce them. (The same with rank pruning
// off is held to kHistoryKillersRfpIirCapsLmr.)
const HistoryAlone kHistoryKillersRfpIirCapsLmrRank[] = {
    {"Very Small, start", 3318078227641050274ULL, 6746798960796141111ULL},
    {"Very Small - Open, start", 14614810857848398898ULL, 550303786640698954ULL},
    {"Small, start", 3117977195421001156ULL, 11228362306595357762ULL},
    {"Focused - Just Kings, start", 14827576107519361771ULL, 14251024406282405499ULL},
    {"Focused - Just Pawns, start", 1402493097411348583ULL, 10589322150707215303ULL},
    {"Focused - Just Brawns, start", 462440730912322740ULL, 17368991594697718712ULL},
    {"Very Small, seed 501, turn 1", 16874567747374826975ULL, 16834320588455536893ULL},
    {"Very Small, seed 501, turn 2", 14654652390192517157ULL, 2401769157274913015ULL},
    {"Very Small, seed 501, turn 3", 14809830570771546872ULL, 17193929191934717835ULL},
    {"Very Small, seed 501, turn 4", 1794574608129859314ULL, 8191713297155385860ULL},
    {"Very Small, seed 501, turn 5", 10001241577645906170ULL, 6479828127982284740ULL},
    {"Very Small, seed 501, turn 6", 9880458559599561750ULL, 15067897496888080140ULL},
    {"Very Small, seed 502, turn 1", 3314807401044897020ULL, 3120946329016450278ULL},
    {"Very Small, seed 502, turn 2", 6725771508365211646ULL, 15370852688268865652ULL},
    {"Very Small, seed 502, turn 3", 11307428436471668534ULL, 12294374204911295037ULL},
    {"Very Small, seed 502, turn 4", 137911436597916171ULL, 17706737988853555158ULL},
    {"Very Small, seed 502, turn 5", 17589792844011126941ULL, 7400406681584235780ULL},
    {"Very Small, seed 502, turn 6", 17647406831678062657ULL, 12937417686960508154ULL},
    {"Very Small - Open, seed 503, turn 1", 10372474255598235939ULL, 6928371349497483444ULL},
    {"Very Small - Open, seed 503, turn 2", 2622694832861353058ULL, 10626697773906407021ULL},
    {"Very Small - Open, seed 503, turn 3", 1255292802583891034ULL, 14647050120685929456ULL},
    {"Very Small - Open, seed 503, turn 4", 14813727683205983925ULL, 11414788916558794807ULL},
    {"Very Small - Open, seed 503, turn 5", 3172053950668940144ULL, 4791273873110428265ULL},
    {"Very Small - Open, seed 503, turn 6", 7038187131318444477ULL, 10539125520688595281ULL},
    {"Very Small - Open, seed 504, turn 1", 14960648608317078996ULL, 1080506782180721318ULL},
    {"Very Small - Open, seed 504, turn 2", 7034901820366478667ULL, 17659900286414481121ULL},
    {"Very Small - Open, seed 504, turn 3", 14210554936526004372ULL, 8156802718670625747ULL},
    {"Very Small - Open, seed 504, turn 4", 17641760430297656959ULL, 14159652607163510741ULL},
    {"Very Small - Open, seed 504, turn 5", 10050522374767328158ULL, 1315728095275268103ULL},
    {"Very Small - Open, seed 504, turn 6", 16614741617071027679ULL, 9145638259601134924ULL},
    {"Small, seed 505, turn 1", 7321356542870365750ULL, 5347779370936816491ULL},
    {"Small, seed 505, turn 2", 3496749446123444353ULL, 8653146153358021014ULL},
    {"Small, seed 505, turn 3", 10312115248679216268ULL, 6921682450853138817ULL},
    {"Small, seed 505, turn 4", 4159175582427960986ULL, 9886178104030113465ULL},
    {"Small, seed 505, turn 5", 7827920403801225056ULL, 16660935282183033079ULL},
    {"Small, seed 505, turn 6", 1153160542005290099ULL, 8919331740743263365ULL},
    {"Small, seed 506, turn 1", 6513890339827126349ULL, 3034672837909629813ULL},
    {"Small, seed 506, turn 2", 3943986878110989207ULL, 14733018340243601274ULL},
    {"Small, seed 506, turn 3", 8331368428542032991ULL, 9587067797300425780ULL},
    {"Small, seed 506, turn 4", 2775622602566591478ULL, 9194008836216904179ULL},
    {"Small, seed 506, turn 5", 8089752457588743117ULL, 9210397465947528311ULL},
    {"Small, seed 506, turn 6", 4339304549100320539ULL, 5143109140124306527ULL},
    {"Focused - Just Kings, seed 507, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 507, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 507, turn 3", 2362710350027819347ULL, 7495616119875381379ULL},
    {"Focused - Just Kings, seed 507, turn 4", 2996554882175215967ULL, 10276400810653338764ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 508, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 508, turn 3", 6094032480784089520ULL, 2179631882399185836ULL},
    {"Focused - Just Kings, seed 508, turn 4", 7851162007559335875ULL, 16340614313441139531ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14760295938705188739ULL, 9250733305048306431ULL},
    {"Focused - Just Kings, seed 508, turn 6", 204574818354323975ULL, 2370003485563480795ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 11584632708390940564ULL, 17067393250881753497ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 2508292016052396458ULL, 18179301574796034770ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 704222366766745875ULL, 9766042593197683461ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 15977246604008337287ULL, 16004432857058965857ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 16336954597664800333ULL, 14006860412138958912ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 15611507529134589846ULL, 16299682481088632986ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 9691151863393250799ULL, 5533867682693114541ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 133138330727656187ULL, 15691197248419887471ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 15280375571704245201ULL, 6644183194291204125ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 17259845810486006733ULL, 12794690002424386887ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 18029995227556069644ULL, 12591157581357340889ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 10192453634604188827ULL, 10454092476428625879ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 3327304741691124949ULL, 3708020648157881007ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 663063536039069404ULL, 117901847926534240ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 10253865605517826067ULL, 340591092608746849ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 9758837802152667444ULL, 2219211836876030377ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 5687898190644410132ULL, 16638441385708316014ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 18357157353103250242ULL, 8896616544080697579ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 13554394545474483129ULL, 16223017924215404426ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 3483516168602671583ULL, 4678824041468710480ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 15597057495588946597ULL, 11278397071874877192ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6659672494521179858ULL, 9971515447095935831ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 15232868733199348246ULL},
    {"tempting: no candidate", 4042600669172345614ULL, 13987636859034517770ULL},
    {"tempting: mated candidates", 3831112135914135317ULL, 13714712186073550805ULL},
    {"an optional board for each side", 11335328092888686257ULL, 10782836200806783403ULL},
};

}  // namespace

TEST(heuristics_every_device_but_the_null_move_is_the_rank_commits_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kHistoryKillersRfpIirCapsLmrRank), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t skips = 0;
  // (In a sanitiser build the stride's sample meets no turn the rank rule weighs: 68, "Focused - Just Brawns, seed 511, turn 4",
  // is added by its index, where quiescence 0 skips 60 turns by rank, the cheapest of the four positions of positions() whose
  // searches here meet the rule (34, 37, 40 and 68: 21.9, 7.6, 132.4 and 1.5 x 10^9 instructions in Release; probes of 15 December
  // 2026).)
  for (const Pos& p : sampled(list, "every device but the null move, node for node", {68})) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kHistoryKillersRfpIirCapsLmrRank[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      SearchOptions o = chain_options(k == 0 ? 2 : 0, 7);
      o.iir_min_depth = 2;
      Search search(net1(), o);
      const SearchOutcome out = search.run(at.state, iir_chain_depth(at));
      got[k] = digest_all(out, at.state.multiverse().even());
      skips += out.counters.rank_skips + out.counters.rank_withheld;
    }
    std::printf("  history, killers, reverse futility, IIR, caps, reductions and rank pruning: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(),
                static_cast<unsigned long long>(got[0]), static_cast<unsigned long long>(got[1]));
    if (got[0] != kHistoryKillersRfpIirCapsLmrRank[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the rank commit's search");
    if (got[1] != kHistoryKillersRfpIirCapsLmrRank[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the rank commit's search");
    ++compared;
  }
  std::printf("  %zu positions searched with every device but the null move on under quiescence 2 and 0: each the rank commit's search, node for "
              "node, %llu turns that met the rank rule (skipped or kept)\n",
              compared, static_cast<unsigned long long>(skips));
  CHECK(compared >= floor_of(82, 7));
  CHECK(skips > 0);  // (the last reviews, E2: summed and never checked)
}

// ==== The chain digest: all eight devices on (the amendment's item B.6) ==============================================

namespace {

// The digest_all of the search with ALL EIGHT DEVICES ON (chain_options(turns, 8): iir_min_depth 2, and the null move
// far from its defaults, null_min_depth 1 and null_base 0, so that it reaches the nodes of depth 2 at ply 1 of these
// searches; every other number at its default), test net 1, quiescence 2 and 0, on each of positions() at
// iir_chain_depth's depth. Recorded on 9 December 2026 from the null move's commit by running this case and copying the
// `all eight devices:` lines it prints. With the null move off the same search is held to kHistoryKillersRfpIirCapsLmrRank
// (heuristics_every_device_but_the_null_move_is_the_rank_commits_search_node_for_node), and the piece's last commit,
// which turned every default on, reproduces these with the numbers set as here.
const HistoryAlone kAllEight[] = {
    {"Very Small, start", 9358049501921196432ULL, 7776418825850802496ULL},
    {"Very Small - Open, start", 14614810857848398898ULL, 550303786640698954ULL},
    {"Small, start", 3117977195421001156ULL, 11654727325512091961ULL},
    {"Focused - Just Kings, start", 14827576107519361771ULL, 14251024406282405499ULL},
    {"Focused - Just Pawns, start", 1402493097411348583ULL, 10589322150707215303ULL},
    {"Focused - Just Brawns, start", 462440730912322740ULL, 17368991594697718712ULL},
    {"Very Small, seed 501, turn 1", 16874567747374826975ULL, 16834320588455536893ULL},
    {"Very Small, seed 501, turn 2", 2927156658372413908ULL, 594834311004637774ULL},
    {"Very Small, seed 501, turn 3", 10823618587844255982ULL, 51059214189246170ULL},
    {"Very Small, seed 501, turn 4", 1794574608129859314ULL, 8191713297155385860ULL},
    {"Very Small, seed 501, turn 5", 10001241577645906170ULL, 6479828127982284740ULL},
    {"Very Small, seed 501, turn 6", 9880458559599561750ULL, 15067897496888080140ULL},
    {"Very Small, seed 502, turn 1", 2078730400493124431ULL, 13427542719015256759ULL},
    {"Very Small, seed 502, turn 2", 2285793607759367248ULL, 13960212837906648536ULL},
    {"Very Small, seed 502, turn 3", 11307428436471668534ULL, 12294374204911295037ULL},
    {"Very Small, seed 502, turn 4", 6816381286045988891ULL, 17706737988853555158ULL},
    {"Very Small, seed 502, turn 5", 17589792844011126941ULL, 7400406681584235780ULL},
    {"Very Small, seed 502, turn 6", 17647406831678062657ULL, 12937417686960508154ULL},
    {"Very Small - Open, seed 503, turn 1", 3116673591970452310ULL, 6928371349497483444ULL},
    {"Very Small - Open, seed 503, turn 2", 2622694832861353058ULL, 10626697773906407021ULL},
    {"Very Small - Open, seed 503, turn 3", 12807462480290351055ULL, 14647050120685929456ULL},
    {"Very Small - Open, seed 503, turn 4", 3791972166721636289ULL, 5012804068162963512ULL},
    {"Very Small - Open, seed 503, turn 5", 3172053950668940144ULL, 4791273873110428265ULL},
    {"Very Small - Open, seed 503, turn 6", 7038187131318444477ULL, 10539125520688595281ULL},
    {"Very Small - Open, seed 504, turn 1", 14960648608317078996ULL, 1080506782180721318ULL},
    {"Very Small - Open, seed 504, turn 2", 17258014493681716914ULL, 5644281924025087234ULL},
    {"Very Small - Open, seed 504, turn 3", 14210554936526004372ULL, 8156802718670625747ULL},
    {"Very Small - Open, seed 504, turn 4", 1599115193549397296ULL, 16464424172365375503ULL},
    {"Very Small - Open, seed 504, turn 5", 10050522374767328158ULL, 1315728095275268103ULL},
    {"Very Small - Open, seed 504, turn 6", 16614741617071027679ULL, 9145638259601134924ULL},
    {"Small, seed 505, turn 1", 8426975165539598717ULL, 5347779370936816491ULL},
    {"Small, seed 505, turn 2", 11255896272805655360ULL, 16632023403289072982ULL},
    {"Small, seed 505, turn 3", 10312115248679216268ULL, 10599542023689177968ULL},
    {"Small, seed 505, turn 4", 1849134513473469865ULL, 6493597197748412929ULL},
    {"Small, seed 505, turn 5", 9734771619347156157ULL, 4705490805924210821ULL},
    {"Small, seed 505, turn 6", 11267685193148978944ULL, 2398148344573101189ULL},
    {"Small, seed 506, turn 1", 6513890339827126349ULL, 7565670776742472451ULL},
    {"Small, seed 506, turn 2", 16194607305662547572ULL, 6222701927175383514ULL},
    {"Small, seed 506, turn 3", 7601384546676345528ULL, 11061439174236474072ULL},
    {"Small, seed 506, turn 4", 2775622602566591478ULL, 10749810700559889760ULL},
    {"Small, seed 506, turn 5", 16979442505953882841ULL, 11038907799674176673ULL},
    {"Small, seed 506, turn 6", 6287767997415593764ULL, 5143109140124306527ULL},
    {"Focused - Just Kings, seed 507, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 507, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 507, turn 3", 2362710350027819347ULL, 7495616119875381379ULL},
    {"Focused - Just Kings, seed 507, turn 4", 2996554882175215967ULL, 10276400810653338764ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 14332317338025361869ULL, 10446050475001680285ULL},
    {"Focused - Just Kings, seed 508, turn 2", 5725166595538659973ULL, 4553412781301965533ULL},
    {"Focused - Just Kings, seed 508, turn 3", 6094032480784089520ULL, 2179631882399185836ULL},
    {"Focused - Just Kings, seed 508, turn 4", 13198070592816750496ULL, 15895350280527783200ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14760295938705188739ULL, 9250733305048306431ULL},
    {"Focused - Just Kings, seed 508, turn 6", 204574818354323975ULL, 2370003485563480795ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 11584632708390940564ULL, 17067393250881753497ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 1500081728404419815ULL, 18179301574796034770ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 704222366766745875ULL, 9766042593197683461ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 15977246604008337287ULL, 16004432857058965857ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 16336954597664800333ULL, 14006860412138958912ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 15611507529134589846ULL, 16299682481088632986ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 9691151863393250799ULL, 5533867682693114541ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 133138330727656187ULL, 15691197248419887471ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 15280375571704245201ULL, 6644183194291204125ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 17259845810486006733ULL, 12794690002424386887ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 12725517695886623363ULL, 12591157581357340889ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 10192453634604188827ULL, 10454092476428625879ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 3327304741691124949ULL, 3708020648157881007ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 663063536039069404ULL, 117901847926534240ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 10253865605517826067ULL, 340591092608746849ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 9758837802152667444ULL, 2219211836876030377ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 5687898190644410132ULL, 16638441385708316014ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 18357157353103250242ULL, 8896616544080697579ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 13554394545474483129ULL, 16223017924215404426ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 8114404441541127058ULL, 4678824041468710480ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 15597057495588946597ULL, 2865561144652136591ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 6659672494521179858ULL, 9971515447095935831ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 15232868733199348246ULL},
    {"tempting: no candidate", 9577431218059171247ULL, 5128240476132674486ULL},
    {"tempting: mated candidates", 917725868913907768ULL, 13886647246740330094ULL},
    {"an optional board for each side", 11335328092888686257ULL, 10782836200806783403ULL},
};

}  // namespace

TEST(heuristics_all_eight_devices_are_the_null_move_commits_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kAllEight), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::uint64_t tries = 0;
  std::uint64_t cuts = 0;
  for (const Pos& p : sampled(list, "all eight devices, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kAllEight[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      SearchOptions o = chain_options(k == 0 ? 2 : 0, 8);
      o.iir_min_depth = 2;
      o.null_min_depth = 1;
      o.null_base = 0;
      Search search(net1(), o);
      const SearchOutcome out = search.run(at.state, iir_chain_depth(at));
      got[k] = digest_all(out, at.state.multiverse().even());
      tries += out.counters.null_tries;
      cuts += out.counters.null_cuts;
    }
    std::printf("  all eight devices: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(), static_cast<unsigned long long>(got[0]),
                static_cast<unsigned long long>(got[1]));
    if (got[0] != kAllEight[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the null move commit's search");
    if (got[1] != kAllEight[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the null move commit's search");
    ++compared;
  }
  std::printf("  %zu positions searched with all eight devices on under quiescence 2 and 0: each the null move commit's search, node for node, "
              "%llu null searches, %llu null cuts\n",
              compared, static_cast<unsigned long long>(tries), static_cast<unsigned long long>(cuts));
  CHECK(compared >= floor_of(82, 6));
  CHECK(tries > 0);
}

// ==== The chain digest: the order of branching moves with all eight devices (docs/gates/G1c-turn-order.md) ============

namespace {

// The digest_all of the search of the case above with BRANCHES LAST on as well, both its switches, on each of positions().
// Recorded on 31 December 2026 by running this case and copying the `branches last:` lines it prints. Position by position
// they equal the same digests of the prototype that the order was measured on, one counter set aside: the prototype went on
// counting hints outside the candidate set by the old set, which moves the digest at 12 of the 82 (G1c-turn-order.md, "The
// same search as the one measured"). With the two switches off the same search is held to kAllEight.
const HistoryAlone kBranchesLast[] = {
    {"Very Small, start", 2892973563466735712ULL, 9397744825842903724ULL},
    {"Very Small - Open, start", 4633797962345227273ULL, 15305880781245039569ULL},
    {"Small, start", 8227775369620553466ULL, 4700223499342647616ULL},
    {"Focused - Just Kings, start", 17004051909724679131ULL, 12043470605489122259ULL},
    {"Focused - Just Pawns, start", 10196798747125568341ULL, 2285047444647188421ULL},
    {"Focused - Just Brawns, start", 11254176712879058838ULL, 8982560454861349271ULL},
    {"Very Small, seed 501, turn 1", 1592898343046151414ULL, 7178176832579906943ULL},
    {"Very Small, seed 501, turn 2", 16821112681563713108ULL, 11374961629400393164ULL},
    {"Very Small, seed 501, turn 3", 1259870977333126094ULL, 5858741602137414861ULL},
    {"Very Small, seed 501, turn 4", 2431201317067378719ULL, 9280222085793076649ULL},
    {"Very Small, seed 501, turn 5", 14049504031051187642ULL, 8803817241004623360ULL},
    {"Very Small, seed 501, turn 6", 15908090933713534392ULL, 5838094377336016204ULL},
    {"Very Small, seed 502, turn 1", 10397241631002374649ULL, 12780262212616198945ULL},
    {"Very Small, seed 502, turn 2", 9972220100391223396ULL, 11366448419404398381ULL},
    {"Very Small, seed 502, turn 3", 17744806594162119710ULL, 17976887610218066217ULL},
    {"Very Small, seed 502, turn 4", 11951909819925387006ULL, 1309905321600717888ULL},
    {"Very Small, seed 502, turn 5", 13897910848737758927ULL, 16910310000768832856ULL},
    {"Very Small, seed 502, turn 6", 7592680640657953862ULL, 1066596699546949250ULL},
    {"Very Small - Open, seed 503, turn 1", 15336143443029749598ULL, 6960365899572639014ULL},
    {"Very Small - Open, seed 503, turn 2", 1776531276728677377ULL, 11140926297636799423ULL},
    {"Very Small - Open, seed 503, turn 3", 10771398835654164104ULL, 16864212752950250667ULL},
    {"Very Small - Open, seed 503, turn 4", 1871916122968270391ULL, 2256338290229580466ULL},
    {"Very Small - Open, seed 503, turn 5", 9168119675567592181ULL, 14371777737979939367ULL},
    {"Very Small - Open, seed 503, turn 6", 7743360199721624878ULL, 14447278757810445147ULL},
    {"Very Small - Open, seed 504, turn 1", 5373616394837259722ULL, 14322285112595558961ULL},
    {"Very Small - Open, seed 504, turn 2", 18398456918736996300ULL, 12112241809242520823ULL},
    {"Very Small - Open, seed 504, turn 3", 7290797037573374708ULL, 1344010603781843032ULL},
    {"Very Small - Open, seed 504, turn 4", 2628207745418963218ULL, 7386746838931237622ULL},
    {"Very Small - Open, seed 504, turn 5", 1931961184521882681ULL, 7009449151502410306ULL},
    {"Very Small - Open, seed 504, turn 6", 7366290867422095947ULL, 6116121630374733736ULL},
    {"Small, seed 505, turn 1", 9713942059106315997ULL, 9914731742761679366ULL},
    {"Small, seed 505, turn 2", 14991665384429409674ULL, 4862222032404444684ULL},
    {"Small, seed 505, turn 3", 9509178395816429911ULL, 573880572008363456ULL},
    {"Small, seed 505, turn 4", 16030590084825077788ULL, 13220173560367244562ULL},
    {"Small, seed 505, turn 5", 17404534301106130447ULL, 9186497372476304966ULL},
    {"Small, seed 505, turn 6", 11683551353896536059ULL, 4397413117575256671ULL},
    {"Small, seed 506, turn 1", 15987988849960328240ULL, 9353749733010729902ULL},
    {"Small, seed 506, turn 2", 16743963004176082949ULL, 6856521196195853431ULL},
    {"Small, seed 506, turn 3", 17660211030757075209ULL, 9276363674189505301ULL},
    {"Small, seed 506, turn 4", 8892974755247323242ULL, 12602290940493053810ULL},
    {"Small, seed 506, turn 5", 3160366378124400358ULL, 16397158377328835327ULL},
    {"Small, seed 506, turn 6", 10405472950986758370ULL, 13338719363467183222ULL},
    {"Focused - Just Kings, seed 507, turn 1", 7989477709989304283ULL, 2250995611438206379ULL},
    {"Focused - Just Kings, seed 507, turn 2", 1824109018325175120ULL, 2304824207999348752ULL},
    {"Focused - Just Kings, seed 507, turn 3", 13199888534124995403ULL, 6497020519507425943ULL},
    {"Focused - Just Kings, seed 507, turn 4", 18082459843909684900ULL, 399480834312478434ULL},
    {"Focused - Just Kings, seed 507, turn 5", 7917627064340137199ULL, 7917627064340137199ULL},
    {"Focused - Just Kings, seed 508, turn 1", 7989477709989304283ULL, 2250995611438206379ULL},
    {"Focused - Just Kings, seed 508, turn 2", 1824109018325175120ULL, 2304824207999348752ULL},
    {"Focused - Just Kings, seed 508, turn 3", 16798155362324598319ULL, 2976522423481050863ULL},
    {"Focused - Just Kings, seed 508, turn 4", 12478037520540095840ULL, 6611433153944356364ULL},
    {"Focused - Just Kings, seed 508, turn 5", 14114002967867002611ULL, 13101183360951119839ULL},
    {"Focused - Just Kings, seed 508, turn 6", 7494820793936037875ULL, 6236348997756552263ULL},
    {"Focused - Just Pawns, seed 509, turn 1", 15636264929231801440ULL, 9414581753967411418ULL},
    {"Focused - Just Pawns, seed 509, turn 2", 11776300055184311116ULL, 12642311660791886198ULL},
    {"Focused - Just Pawns, seed 509, turn 3", 15853033076318141471ULL, 16150934441500004880ULL},
    {"Focused - Just Pawns, seed 509, turn 4", 12191752519879906678ULL, 3573802942406388392ULL},
    {"Focused - Just Pawns, seed 509, turn 5", 2857571605862543407ULL, 13630817990966330115ULL},
    {"Focused - Just Pawns, seed 509, turn 6", 2679365029712672037ULL, 7301721273461653303ULL},
    {"Focused - Just Pawns, seed 510, turn 1", 6872618283602857055ULL, 3958524636063876158ULL},
    {"Focused - Just Pawns, seed 510, turn 2", 398983442698786940ULL, 13135441196591796513ULL},
    {"Focused - Just Pawns, seed 510, turn 3", 12239366904433012432ULL, 4168149478976587259ULL},
    {"Focused - Just Pawns, seed 510, turn 4", 13948749443930625569ULL, 7932739799218595053ULL},
    {"Focused - Just Pawns, seed 510, turn 5", 11322554049661176507ULL, 13957373025527422126ULL},
    {"Focused - Just Pawns, seed 510, turn 6", 9218537342062213571ULL, 6068553085112762775ULL},
    {"Focused - Just Brawns, seed 511, turn 1", 12734407193039214717ULL, 2194098807543342421ULL},
    {"Focused - Just Brawns, seed 511, turn 2", 7759367425054988507ULL, 12372800872135912194ULL},
    {"Focused - Just Brawns, seed 511, turn 3", 1034565526684024175ULL, 8747787180360506000ULL},
    {"Focused - Just Brawns, seed 511, turn 4", 6695102651294309558ULL, 635473228666709788ULL},
    {"Focused - Just Brawns, seed 511, turn 5", 1218203361079599569ULL, 1500516167779871435ULL},
    {"Focused - Just Brawns, seed 511, turn 6", 5235419218995423246ULL, 4324279861817461793ULL},
    {"Focused - Just Brawns, seed 512, turn 1", 13324589034405033396ULL, 14226877291373615450ULL},
    {"Focused - Just Brawns, seed 512, turn 2", 7527337642621603067ULL, 17070478389694399208ULL},
    {"Focused - Just Brawns, seed 512, turn 3", 8654371854874621346ULL, 8077496103948040078ULL},
    {"Focused - Just Brawns, seed 512, turn 4", 9630863547149191616ULL, 12212599746007545219ULL},
    {"Focused - Just Brawns, seed 512, turn 5", 15507127039482718703ULL, 15507127039482718703ULL},
    {"hand-built checkmate", 12637786551067560847ULL, 12637786551067560847ULL},
    {"hand-built stalemate", 1467128480479663131ULL, 1467128480479663131ULL},
    {"mate in one", 8073365694678785544ULL, 15232868733199348246ULL},
    {"tempting: no candidate", 2301106256989047767ULL, 4782261355612051798ULL},
    {"tempting: mated candidates", 5141818293269880044ULL, 14203334329081919550ULL},
    {"an optional board for each side", 15477422150859545925ULL, 3535693435815205859ULL},
};

}  // namespace

TEST(heuristics_branches_last_with_all_eight_devices_is_the_orders_search_node_for_node) {
  const std::vector<Pos>& all = positions();
  REQUIRE_EQ(std::size(kBranchesLast), all.size());
  std::vector<Pos> list;
  for (std::size_t i = 0; i < all.size(); ++i) list.push_back({std::to_string(i), all[i].state});
  std::size_t compared = 0;
  std::size_t moved = 0;
  for (const Pos& p : sampled(list, "branches last with all eight devices, node for node")) {
    const auto i = static_cast<std::size_t>(std::stoul(p.name));
    const Pos& at = all[i];
    CHECK_EQ(std::string(kBranchesLast[i].name), at.name);
    std::uint64_t got[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      SearchOptions o = chain_options(k == 0 ? 2 : 0, 8);
      o.iir_min_depth = 2;
      o.null_min_depth = 1;
      o.null_base = 0;
      o.branches_last_root = true;
      o.branches_last_below = true;
      Search search(net1(), o);
      got[k] = digest_all(search.run(at.state, iir_chain_depth(at)), at.state.multiverse().even());
    }
    std::printf("  branches last: {\"%s\", %lluULL, %lluULL},\n", at.name.c_str(), static_cast<unsigned long long>(got[0]), static_cast<unsigned long long>(got[1]));
    if (got[0] != kBranchesLast[i].q2) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 2, not the order's search");
    if (got[1] != kBranchesLast[i].q0) t5d_test::record_failure(__FILE__, __LINE__, at.name + ": quiescence 0, not the order's search");
    if (got[0] != kAllEight[i].q2 || got[1] != kAllEight[i].q0) ++moved;
    ++compared;
  }
  std::printf("  %zu positions searched with all eight devices and branches last on under quiescence 2 and 0: each the order's search, node for node; %zu of them "
              "another search than with the order off\n",
              compared, moved);
  CHECK(compared >= floor_of(82, 6));
  CHECK(moved > 0);
}

// ==== The null move (the design's section 4) ========================================================================

namespace {

// Positions for the null move's piece condition: White to move on timeline 0 (half-turn 2, the present); timeline +1,
// White's first branch, at half-turn 5 with Black to move (active, not in the present); timeline +2, White's second
// branch while Black has made none, inactive by the count rule (R2), at half-turn 4. `zero`, `one` and `two` are the
// pieces of each; White's king is on timeline 0 in each.
GameState three_timelines(std::initializer_list<std::pair<const char*, Piece>> zero, std::initializer_list<std::pair<const char*, Piece>> one,
                          std::initializer_list<std::pair<const char*, Piece>> two) {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {board_of(zero)}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 5, {board_of(one)}, W, 1, std::nullopt});
  mv.add_timeline(NewTimeline{2, 4, {board_of(two)}, W, 2, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

}  // namespace

TEST(heuristics_null_move_where_it_applies_its_depth_its_pieces_and_its_position) {
  // null_move_applies, null_move_depth, null_move_pieces, null_move_position_allowed and null_move_position, the
  // parts of the rule the node reads (the design's section 4), over every condition and its edges: the switch, the
  // root, a PV node, a node a null move reached (never twice in a row), the depths about null_min_depth (its default 3
  // and 1), and a window with a mate score at either edge; R = null_base + d / null_divisor at the defaults and far
  // from them; the piece condition (pawns and brawns not counted, royals counted, the opponent's not counted, an
  // inactive timeline's board not counted, an active board not in the present counted, null_min_pieces 0); the rules
  // (any but the defaults refused); and the passed position (the check test's, the opponent to move).
  using fractal::kMateLeast;
  using fractal::kScoreClamp;
  using fractal::null_move_applies;
  using fractal::null_move_depth;
  using fractal::null_move_pieces;
  SearchOptions o;
  o.null_move = true;
  std::size_t checked = 0;
  const auto expect = [&checked](bool got, bool want, const std::string& what) {
    ++checked;
    if (got != want) t5d_test::record_failure(__FILE__, __LINE__, what + ": " + (got ? "yes" : "no"));
  };
  for (int depth = 0; depth <= 6; ++depth) {
    expect(null_move_applies(o, 1, false, depth, 0, 1, false), depth >= 3, "depth " + std::to_string(depth) + " at the default null_min_depth");
  }
  expect(null_move_applies(o, 0, false, 5, 0, 1, false), false, "the root");
  expect(null_move_applies(o, 5, true, 5, 0, 1, false), false, "a PV node");
  expect(null_move_applies(o, 5, false, 5, 0, 1, true), false, "a node a null move reached");
  expect(null_move_applies(o, 5, false, 5, 0, 1, false), true, "a node at ply 5");
  {
    SearchOptions off = o;
    off.null_move = false;
    expect(null_move_applies(off, 1, false, 5, 0, 1, false), false, "the switch off");
    SearchOptions least = o;
    least.null_min_depth = 1;
    expect(null_move_applies(least, 1, false, 0, 0, 1, false), false, "null_min_depth 1, depth 0");
    expect(null_move_applies(least, 1, false, 1, 0, 1, false), true, "null_min_depth 1, depth 1");
    expect(null_move_applies(least, 1, false, 1, 0, 1, true), false, "null_min_depth 1, a null child");
    SearchOptions most = o;
    most.null_min_depth = fractal::kMaxPly;
    expect(null_move_applies(most, 1, false, fractal::kMaxPly - 1, 0, 1, false), false, "null_min_depth kMaxPly, one less");
    expect(null_move_applies(most, 1, false, fractal::kMaxPly, 0, 1, false), true, "null_min_depth kMaxPly");
  }
  expect(null_move_applies(o, 1, false, 3, kScoreClamp - 1, kScoreClamp, false), true, "(kScoreClamp - 1, kScoreClamp)");
  expect(null_move_applies(o, 1, false, 3, kScoreClamp, kMateLeast, false), false, "beta a mating score");
  expect(null_move_applies(o, 1, false, 3, -kScoreClamp, -kScoreClamp + 1, false), true, "(-kScoreClamp, -kScoreClamp + 1)");
  expect(null_move_applies(o, 1, false, 3, -kMateLeast, -kScoreClamp, false), false, "alpha a mated score, beta none");
  expect(null_move_applies(o, 1, false, 3, -fractal::kInfinity, -fractal::kInfinity + 1, false), false, "the open window's lower edge");

  // The depth of the null search: max(d - 1 - (null_base + d / null_divisor), 0).
  CHECK_EQ(null_move_depth(o, 3), 0);
  CHECK_EQ(null_move_depth(o, 4), 0);
  CHECK_EQ(null_move_depth(o, 5), 1);
  CHECK_EQ(null_move_depth(o, 8), 3);
  CHECK_EQ(null_move_depth(o, 12), 6);
  CHECK_EQ(null_move_depth(o, fractal::kMaxPly), fractal::kMaxPly - 1 - 2 - fractal::kMaxPly / 4);
  {
    SearchOptions zero = o;
    zero.null_base = 0;
    CHECK_EQ(null_move_depth(zero, 1), 0);
    CHECK_EQ(null_move_depth(zero, 2), 1);
    CHECK_EQ(null_move_depth(zero, 3), 2);
    CHECK_EQ(null_move_depth(zero, 4), 2);
    SearchOptions eight = o;
    eight.null_base = 8;
    CHECK_EQ(null_move_depth(eight, 3), 0);
    CHECK_EQ(null_move_depth(eight, 20), 6);
    SearchOptions one = zero;
    one.null_divisor = 1;
    CHECK_EQ(null_move_depth(one, 10), 0);
    SearchOptions widest = o;
    widest.null_base = fractal::kMaxPly;
    CHECK_EQ(null_move_depth(widest, fractal::kMaxPly), 0);
  }

  // The piece condition.
  const Piece wk = pc(PieceKind::King, W);
  {
    const GameState kn = fractal_test::single_line(2, {board_of({{"e1", wk}, {"b1", pc(PieceKind::Knight, W)}, {"e8", pc(PieceKind::King, B)}})});
    expect(null_move_pieces(kn, 2), true, "a king and a knight: two (the royal counts)");
    expect(null_move_pieces(kn, 3), false, "a king and a knight: not three");
    expect(null_move_pieces(kn, 0), true, "null_min_pieces 0");
    const GameState pawns = fractal_test::single_line(
        2, {board_of({{"e1", wk}, {"a2", pc(PieceKind::Pawn, W)}, {"b2", pc(PieceKind::Brawn, W)}, {"e8", pc(PieceKind::King, B)}})});
    expect(null_move_pieces(pawns, 1), true, "a king, a pawn and a brawn: one");
    expect(null_move_pieces(pawns, 2), false, "a king, a pawn and a brawn: pawns and brawns not counted");
    const GameState theirs = fractal_test::single_line(
        2, {board_of({{"e1", wk}, {"e8", pc(PieceKind::King, B)}, {"d8", pc(PieceKind::Queen, B)}, {"a8", pc(PieceKind::Rook, B)}})});
    expect(null_move_pieces(theirs, 2), false, "the opponent's pieces not counted");
    expect(null_move_pieces(theirs, 0), true, "null_min_pieces 0, the opponent's pieces");
    const GameState inactive = three_timelines({{"e1", wk}}, {{"e8", pc(PieceKind::King, B)}},
                                               {{"a1", pc(PieceKind::Queen, W)}, {"b1", pc(PieceKind::Rook, W)}, {"c1", pc(PieceKind::Bishop, W)}});
    REQUIRE(!inactive.active(2));
    REQUIRE(inactive.active(1));
    expect(null_move_pieces(inactive, 2), false, "three pieces on an inactive timeline's board only: not counted");
    const GameState ahead = three_timelines({{"e1", wk}}, {{"e8", pc(PieceKind::King, B)}, {"a1", pc(PieceKind::Queen, W)}, {"b1", pc(PieceKind::Rook, W)}}, {});
    expect(null_move_pieces(ahead, 2), true, "two pieces on an active board not in the present (Black to move there)");
    expect(null_move_pieces(ahead, 3), false, "... not three: boards are not summed");
  }

  // The rules: the defaults only.
  {
    SearchOptions x = o;
    const GameState mate = mate_in_one();
    expect(fractal::null_move_position_allowed(x, mate), true, "the mate in one, the default rules");
    t5d::RuleOptions rules;
    rules.turn_zero_reachable = false;
    const GameState other = fractal_test::single_line(2, {board_of({{"c6", wk}, {"b1", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}})}, rules);
    expect(fractal::null_move_pieces(other, 2), true, "the same under other rules: the pieces");
    expect(fractal::null_move_position_allowed(x, other), false, "the same under other rules: refused");
    x.null_min_pieces = 3;
    expect(fractal::null_move_position_allowed(x, mate), false, "the mate in one, null_min_pieces 3");
  }

  // The passed position: the check test's multiverse, the opponent to move, a state under the same rules.
  std::size_t passed_held = 0;
  for (const Pos& p : positions()) {
    if (p.state.multiverse().empty()) continue;
    const std::optional<GameState> got = fractal::null_move_position(p.state);
    REQUIRE(got.has_value());
    if (got->to_move() == p.state.to_move()) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the passed position's mover is the node's");
    Multiverse mv = t5d::passed_multiverse(p.state);
    mv.set_to_move(t5d::opposite(p.state.to_move()));
    if (!(*got == GameState(std::move(mv), p.state.rules()))) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": not the passed position");
    if (got->zobrist() == p.state.zobrist()) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the passed position has the node's key");
    if (got->multiverse().board_count() != p.state.multiverse().board_count() + t5d::passed_timelines(p.state).size()) {
      t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the passed position does not add one board a passed timeline");
    }
    ++passed_held;
  }
  std::printf("  %zu conditions of the null move held, its depths at the defaults and far from them, and %zu passed positions\n", checked, passed_held);
  CHECK_EQ(checked, std::size_t{36});
  CHECK(passed_held >= 80);
}

namespace {

// PASSING GETS MATED (the design's section 10, c). One board, White to move at half-turn 2, the first board of its
// timeline. Black: king h8 behind its own pawns g7 and h7, a queen h4 and a pawn a3 (Black is a queen up). White: king
// b1, rook d1, knight d4 (on the rook's file) and pawn b2. Nd4-e6 opens the d-file: if Black then passed, Rd1-d8 would
// mate (the back rank; on Black's board of half-turn 3 the king has no earlier board to step to). The root's first turn
// searched is the capture b2xa3, so that Nd4-e6's child is no PV node; Black is ahead, so its evaluation reaches that
// child's beta and it makes a null search, which proves White's mate: the mate threat.
GameState null_mate_threat() {
  return fractal_test::single_line(
      2, {board_of({{"h8", pc(PieceKind::King, B)}, {"g7", pc(PieceKind::Pawn, B)}, {"h7", pc(PieceKind::Pawn, B)}, {"a3", pc(PieceKind::Pawn, B)},
                    {"h4", pc(PieceKind::Queen, B)}, {"b1", pc(PieceKind::King, W)}, {"d1", pc(PieceKind::Rook, W)}, {"d4", pc(PieceKind::Knight, W)},
                    {"b2", pc(PieceKind::Pawn, W)}})});
}

// THE ZUGZWANG (the design's section 10, d). One board, White to move at half-turn 2, the first board of its timeline.
// Black: king h8, knight a8, pawns g6 and h7. White: king f7, bishop h2, pawns a5, c6, g5 and h6. Black's king has no
// square (g8 and g7 are the White king's, g7 the h6 pawn's too), its pawns are blocked, and its knight's two squares lose
// it (b6 to the a5 pawn, c7 to the bishop): every Black turn loses the knight, while passing loses only the g6 pawn
// (Kf7xg6, which Q sees). After Bh2-g3 (the bishop still holds c7), Black is to move on its board of half-turn 3, the
// first Black board, so no Black piece can jump into the past for a tempo. The root's first turn searched is the capture
// Kf7xg6, which frees Black's king, so that Bh2-g3's child is no PV node and its beta is the worth of that freer position:
// passing reaches it, and no turn does.
GameState null_zugzwang(const t5d::RuleOptions& rules = {}) {
  return fractal_test::single_line(
      2, {board_of({{"h8", pc(PieceKind::King, B)}, {"a8", pc(PieceKind::Knight, B)}, {"g6", pc(PieceKind::Pawn, B)}, {"h7", pc(PieceKind::Pawn, B)},
                    {"f7", pc(PieceKind::King, W)}, {"h2", pc(PieceKind::Bishop, W)}, {"a5", pc(PieceKind::Pawn, W)}, {"c6", pc(PieceKind::Pawn, W)},
                    {"g5", pc(PieceKind::Pawn, W)}, {"h6", pc(PieceKind::Pawn, W)}})},
      rules);
}

// A NULL CUT WORTH A MATE. One board, Black to move at half-turn 3, the first board of its timeline. White: king f4,
// queen b6, knight f2, pawn h4; Black: king d5, knight d6. Below the root, a White node whose null search finds Black
// mated whatever Black plays (the queen and the knight against a king with one knight) cuts with a worth that is a mate
// score, and returns beta in its place.
GameState null_mate_cut() {
  return fractal_test::single_line(3, {board_of({{"f4", pc(PieceKind::King, W)}, {"b6", pc(PieceKind::Queen, W)}, {"f2", pc(PieceKind::Knight, W)},
                                                 {"h4", pc(PieceKind::Pawn, W)}, {"d5", pc(PieceKind::King, B)}, {"d6", pc(PieceKind::Knight, B)}})});
}

}  // namespace

// The mate threat's search (depth 5, the bootstrap net) holds every node to check_h_nodes' rules but none of its claims to
// the reference: held from ply 4 (its nodes of depth 1) they took 232 user seconds and 1,541 x 10^9 instructions in
// Release (9 December 2026), against 1.5 s without them. The null move's claims are held by the sweep's rows and by (d).
constexpr int kNullThreatClaimsFrom = fractal::kMaxPly + 1;

TEST(heuristics_null_move_a_mate_threat_where_passing_gets_mated_and_a_cut_in_zugzwang) {
  // The design's section 10, (c) and (d), on the bootstrap net (material must show), quiescence 2, deepening off, the
  // null move far from its defaults (null_min_depth 1, null_base 0), every node held by check_h_nodes.
  // (c): late-move reductions on (lmr_after 1) and board-rank pruning on (rank_after 0, rank_base 0), depth 5 (every node
  // held to check_h_nodes' rules, no claim to the reference: kNullThreatClaimsFrom). At the
  // named node (after Nd4-e6: ply 1, depth 4, no PV node) the null search proves White's mate, the mate threat is set,
  // and no turn is reduced there although the node searches a quiet turn after a first turn that is no mated score,
  // which the rules reduce without the threat (late_move_reduction, the guard read from the turns before); with the null
  // move off the same node reduces exactly the turns the rules give. (Rank pruning cannot
  // reach a turn of one board: every turn here has one sub-move, below rank_min_moves; the threat's hold on rank
  // pruning is held by the rank case through the test seam.)
  // (d): depth 2. At the named node (after Bh2-g3: ply 1, depth 1, no PV node) the null move cuts (NodeEnd::NullCut:
  // an unproven LOWER bound, no win), while the reference's full-width value of that node at depth 1 lies below its
  // beta, and the search with the null move off finds it so (its result there below beta).
  // Then the same board under other rules (no null search), (c)'s position under node limits (null searches cut short),
  // and a null cut whose child's worth is a mate score (null_mate_cut, depth 3): the node returns beta, an unproven LOWER
  // bound and no mate score (check_h_nodes).
  HTally all;
  {
    const GameState root = null_mate_threat();
    const std::optional<GameState> x = after_turn(root, "(0T1)Nd4(0T1)e6");
    REQUIRE(x.has_value());
    const auto options = [](bool null) {
      SearchOptions o = h_options(2, true);
      o.set_heuristics(false);
      o.deepen = false;
      o.null_move = null;
      o.null_min_depth = 1;
      o.null_base = 0;
      o.lmr = true;
      o.lmr_after = 1;
      o.rank_pruning = true;
      o.rank_after = 0;
      o.rank_base = 0;
      return o;
    };
    for (const bool null : {true, false}) {
      const SearchOptions o = options(null);
      const Run run = run_search(boot(), root, 5, o);
      const std::string where = std::string("passing gets mated, the null move ") + (null ? "on" : "off");
      check_outcome(run.out, root, where);
      all.add(check_h_nodes(run.nodes, 0, o, where, kNullThreatClaimsFrom, false));
      std::size_t seen = 0;
      for (std::size_t at = 0; at < run.nodes.size(); ++at) {
        const NodeLog& n = run.nodes[at];
        const NodeReport& r = n.rep;
        if (r.ply != 1 || r.q >= 0 || !(n.state == *x)) continue;
        ++seen;
        // Its turns after the first that are quiet and that the rules would reduce without the threat: the mate guard
        // read from the worth of the turns before (its children's reports, the null child apart).
        std::vector<Value> worth;
        for (std::size_t j = at; j-- > 0;) {
          if (run.nodes[j].rep.ply <= r.ply) break;
          if (run.nodes[j].rep.ply == r.ply + 1 && !run.nodes[j].rep.null_child) worth.push_back(-run.nodes[j].rep.result.value);
        }
        std::reverse(worth.begin(), worth.end());
        std::size_t reducible = 0;
        Value best = -fractal::kInfinity;
        for (std::size_t k = 0; k < r.turns.size(); ++k) {
          const bool guard = k == 0 || fractal::is_mated_score(best);
          if (k > 0 && quiet_turn_here(r.turns[k]) && fractal::late_move_reduction(o, r.pv, r.searched_depth, k, true, guard, false).depth >= 0) ++reducible;
          if (k < worth.size()) best = std::max(best, worth[k]);
        }
        std::printf("  %s: the node after Nd4-e6, depth %d, %s: null search %s, mate threat %s, %llu turns searched, %zu quiet turns the rules "
                    "reduce without the threat, %llu reduced, %llu skipped by rank\n",
                    where.c_str(), r.depth, r.pv ? "a PV node" : "no PV node", r.null_tried ? "made" : "not made", r.mate_threat ? "set" : "not set",
                    static_cast<unsigned long long>(r.searched), reducible, static_cast<unsigned long long>(r.reduced), static_cast<unsigned long long>(r.rank_skips));
        CHECK_EQ(r.depth, 4);
        CHECK(!r.pv);
        if (null) CHECK(reducible > 0);
        CHECK_EQ(r.rank_skips, std::uint64_t{0});
        if (null) {
          CHECK(r.null_tried);
          CHECK(r.mate_threat);
          CHECK_EQ(r.reduced, std::uint64_t{0});
        } else {
          CHECK(!r.mate_threat);
          CHECK_EQ(r.reduced, static_cast<std::uint64_t>(reducible));
        }
      }
      CHECK_EQ(seen, std::size_t{1});
    }
  }
  {
    const GameState root = null_zugzwang();
    const std::optional<GameState> x = after_turn(root, "(0T1)Bh2(0T1)g3");
    REQUIRE(x.has_value());
    const auto options = [](bool null) {
      SearchOptions o = h_options(2, true);
      o.set_heuristics(false);
      o.deepen = false;
      o.null_move = null;
      o.null_min_depth = 1;
      o.null_base = 0;
      return o;
    };
    QReference& ref = qreference(0, ref_of(options(true)));
    ref.unlimited();
    const int full = ref.value(*x, 1, 1);
    const Value e = ref.evaluation(*x);
    Value beta_on = 0;
    for (const bool null : {true, false}) {
      const SearchOptions o = options(null);
      const Run run = run_search(boot(), root, 2, o);
      const std::string where = std::string("the zugzwang, the null move ") + (null ? "on" : "off");
      check_outcome(run.out, root, where);
      all.add(check_h_nodes(run.nodes, 0, o, where));
      std::size_t seen = 0;
      for (const NodeLog& n : run.nodes) {
        const NodeReport& r = n.rep;
        if (r.ply != 1 || r.q >= 0 || !(n.state == *x)) continue;
        // (With the null move off the root searches this turn again with its full window, PVS's rule: the null-window
        // search is the one compared.)
        if (!null && r.pv) continue;
        ++seen;
        std::printf("  %s: the node after Bh2-g3, depth %d, window (%d, %d), evaluation %d, the reference's full-width value %d: %s, result %d %s%s\n",
                    where.c_str(), r.depth, r.alpha, r.beta, e, full, fractal::node_end_name(r.end), r.result.value, fractal::bound_name(r.result.bound),
                    r.result.proven ? " proven" : "");
        CHECK_EQ(r.depth, 1);
        CHECK(!r.pv);
        CHECK(full < r.beta);
        if (null) {
          beta_on = r.beta;
          CHECK(r.end == NodeEnd::NullCut);
          CHECK(r.result.bound == Bound::Lower);
          CHECK(!r.result.proven);
          CHECK(!fractal::proves_win(r.result));
          CHECK(r.result.value >= r.beta);
        } else {
          CHECK_EQ(r.beta, beta_on);
          CHECK(r.end != NodeEnd::NullCut);
          CHECK(r.result.value < r.beta);
        }
      }
      CHECK_EQ(seen, std::size_t{1});
    }
  }
  // THE CAPS UNDER THE MATE THREAT (the fourth rolling review's C09, which no case reached until the last reviews: the design's
  // section 4, the threat withholds reductions and rank skips, not the caps): (c)'s position at depth 5, the null move from
  // depth 1 (null_base 0), every late-move cap 1, deepening off; check_h_nodes holds the cap of the depth a node searches at
  // at every node, the threatened ones among them, and a threatened node that reached its cap is required.
  std::size_t threatened_capped = 0;
  {
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.deepen = false;
    o.null_move = true;
    o.null_min_depth = 1;
    o.null_base = 0;
    o.late_move_caps = true;
    o.late_move_cap = {1, 1, 1, 1};
    const GameState root = null_mate_threat();
    const Run run = run_search(boot(), root, 5, o);
    check_outcome(run.out, root, "passing gets mated, every cap 1");
    all.add(check_h_nodes(run.nodes, 0, o, "passing gets mated, every cap 1", kNullThreatClaimsFrom, false));
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q < 0 && n.rep.mate_threat && n.rep.cap_reached) ++threatened_capped;
    }
  }
  // Under rules other than the defaults no null search is made (the design's ruling: the passed position's state is exact
  // only under the defaults): the zugzwang's board under turn_zero_reachable = false, searched as in (d) with the null move
  // on, makes none, where under the defaults it cut.
  std::uint64_t other_rules_tries = 0;
  {
    t5d::RuleOptions rules;
    rules.turn_zero_reachable = false;
    const GameState root = null_zugzwang(rules);
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.deepen = false;
    o.null_move = true;
    o.null_min_depth = 1;
    o.null_base = 0;
    const Run run = run_search(boot(), root, 2, o);
    check_outcome(run.out, root, "the zugzwang under other rules");
    all.add(check_h_nodes(run.nodes, 0, o, "the zugzwang under other rules"));
    other_rules_tries = run.out.counters.null_tries;
  }
  // A null cut worth a mate: returned as beta.
  {
    const GameState root = null_mate_cut();
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.deepen = false;
    o.null_move = true;
    o.null_min_depth = 1;
    o.null_base = 0;
    const Run run = run_search(boot(), root, 3, o);
    check_outcome(run.out, root, "a null cut worth a mate");
    all.add(check_h_nodes(run.nodes, 0, o, "a null cut worth a mate"));
  }
  // The node limit cuts a null search short: the mate threat's position with the null move on, under node limits that
  // stop the search at every stage; every node is held, a node cut short in its null search claims and stores nothing
  // (check_h_nodes), and the outcome carries a legal turn.
  // Again with internal iterative reduction on (iir_min_depth 2): a node cut short in its null search returned before
  // step 6, so check_h_nodes does not ask IIR of it (the review of commits 4 and 5 at 142dfb9, finding 1: it once did).
  std::size_t limits = 0;
  std::size_t cut_short_with_iir = 0;
  // (A short list, one position, whose element is fourteen searches (the common brief's rule for short lists): in a sanitiser
  // build every kSanitiserLimitStride-th node limit from the first, 40 and 2,560 (the last), and by its index the sixth, 1,280,
  // the one limit where IIR's arm cuts a node short in its null search (cut_short_with_iir); every limit elsewhere.)
  const std::vector<std::uint64_t> node_limits =
      sampled(std::vector<std::uint64_t>{40, 80, 160, 320, 640, 1280, 2560}, "the null searches cut short by the node limit", {5});
  for (const bool iir : {false, true}) {
    for (const std::uint64_t limit : node_limits) {
      SearchOptions o = h_options(2, true);
      o.set_heuristics(false);
      o.deepen = false;
      o.null_move = true;
      o.null_min_depth = 1;
      o.null_base = 0;
      o.iir = iir;
      o.iir_min_depth = 2;
      o.node_limit = limit;
      const GameState root = null_mate_threat();
      const Run run = run_search(boot(), root, 5, o);
      const std::string where = "the mate threat's position, node limit " + std::to_string(limit) + (iir ? ", IIR from depth 2" : "");
      check_outcome(run.out, root, where);
      if (!run.out.turn) t5d_test::record_failure(__FILE__, __LINE__, where + ": no turn");
      const HTally t = check_h_nodes(run.nodes, 0, o, where, kNullThreatClaimsFrom, false);
      if (iir) cut_short_with_iir += t.null_cut_short;
      std::printf("  %s: %zu nodes cut short in their null search\n", where.c_str(), t.null_cut_short);
      all.add(t);
      ++limits;
    }
  }
  // Nodes a null move reached reduce themselves as any node does (the design's section 5; the review's finding 6): (c)'s
  // position at depth 5 with the null move from depth 1 (null_base 0) and IIR from depth 2, deepening off, no node limit.
  std::size_t null_children_iir = 0;
  {
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.deepen = false;
    o.null_move = true;
    o.null_min_depth = 1;
    o.null_base = 0;
    o.iir = true;
    o.iir_min_depth = 2;
    const GameState root = null_mate_threat();
    const Run run = run_search(boot(), root, 5, o);
    check_outcome(run.out, root, "passing gets mated, IIR from depth 2");
    all.add(check_h_nodes(run.nodes, 0, o, "passing gets mated, IIR from depth 2", kNullThreatClaimsFrom, false));
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q < 0 && n.rep.null_child && n.rep.iir) ++null_children_iir;
    }
  }
  // A node a null move reached is cut by reverse futility as any node of its depth is (the review's finding 6: no search had
  // shown one): an optional board for each side on test net 1, quiescence 2, depth 3, deepening off, the null move from
  // depth 1 (null_base 0) and reverse futility at depth 1 alone with a margin of 0, so that a node of depth 2 at ply 1 makes
  // its null search to depth 1, whose evaluation (the opponent to move) can reach the null window's beta; check_h_nodes
  // holds reverse futility wherever it applies, at such a child too.
  std::size_t null_children_rfp = 0;
  {
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.deepen = false;
    o.null_move = true;
    o.null_min_depth = 1;
    o.null_base = 0;
    o.reverse_futility = true;
    o.rfp_depth = 1;
    o.rfp_margin = 0;
    const GameState root = optional_for_both();
    const Run run = run_search(net1(), root, 3, o);
    check_outcome(run.out, root, "an optional board for each side, the null move and reverse futility");
    all.add(check_h_nodes(run.nodes, 1, o, "an optional board for each side, the null move and reverse futility", 2, false));
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q < 0 && n.rep.null_child && n.rep.end == NodeEnd::ReverseFutility) ++null_children_rfp;
    }
  }
  drop_qreferences();
  std::printf("  %zu nodes held, %zu claims and %zu stored claims to the reference, %zu null searches, %zu of them proving a win for the opponent, %zu "
              "cut short by the node limit (%zu limits; %zu with IIR on), %zu cuts worth a mate score returned as beta; under other rules %llu null "
              "searches; %zu null children reduced themselves, %zu cut by reverse futility; %zu threatened nodes reached a cap of 1\n",
              all.nodes, all.claims, all.stored_claims, all.null_tries, all.null_threats, all.null_cut_short, limits, cut_short_with_iir, all.null_mate_cuts,
              static_cast<unsigned long long>(other_rules_tries), null_children_iir, null_children_rfp, threatened_capped);
  CHECK(all.null_threats > 0);
  CHECK(all.null_cut_short > 0);
  CHECK(cut_short_with_iir > 0);
  CHECK(null_children_iir > 0);
  CHECK(null_children_rfp > 0);
  CHECK(threatened_capped > 0);
  CHECK(all.null_mate_cuts > 0);
  CHECK_EQ(other_rules_tries, std::uint64_t{0});
}


// ==== The review of commits 4 and 5 at 142dfb9: an IIR node's later rules, node limits and a failed hint ============

TEST(heuristics_internal_iterative_reduction_every_later_rule_reads_one_less_and_node_limits_cut_it_short) {
  // The review of commits 4 and 5 (reverse futility and IIR) at 142dfb9, findings 2, 3 and 6, and of commits 6 to 8,
  // findings 4 and 5. An IIR node of depth d searches as a node of depth d - 1 in every later rule (the design's section 5);
  // every node of every search here is held by check_h_nodes, which holds each of those rules at the depth the node
  // searches at:
  //  1. the reductions at an IIR node: the starts of Focused - Just Pawns and Very Small at depth 5, deepening off, IIR at
  //     its default (4), the reductions with lmr_after 1 and lmr_pv_less 0, quiescence 0: an IIR node of depth 4 searches
  //     at 3, where a quiet turn reduces to 1, asked to restore 2 (claims from ply 4);
  //  2. the late-move caps at an IIR node: deep_positions() at depth 3 where h_depths reaches 2, IIR from depth 2,
  //     deepening off, quiescence 2 and 0, the caps at their defaults (an IIR node of depth 2 has the cap of depth 1, 20,
  //     not 32) and every cap different (1, 2, 3, 4): check_h_nodes holds the cap of the searched depth at every node;
  //  3. board-rank pruning at an IIR node: wide_position(2, 0, 5) at depth 3, quiescence 0, IIR from depth 2, deepening
  //     off, the limit off, rank_after 0 and rank_base 0: the rule's bar is (0 + 1) x the sub-moves at an IIR node of depth 2, and turns whose
  //     sums lie between that bar and depth 2's are skipped there (check_h_nodes holds every turn the rule weighed);
  //  4. node limits: deep_positions() where h_depths reaches 2 (every kSanitiserNe4Stride-th in a sanitiser build), depth 3,
  //     quiescence 2 and 0, node limits 20 to 1,280, with history, killers, reverse futility at depth 1 with a margin of 0, IIR
  //     from depth 2 and the null move from depth 1 (null_base 0): IIR nodes cut short (after a turn searched among them) and
  //     nodes cut short in their null search, every outcome a legal turn;
  //  5. a failed hint is a hint: every child of the start of Very Small holds in the table a whole turn that cannot replay
  //     there (a White move where Black is to move), so each goes to the band; with IIR from depth 2 and the root at depth
  //     3, none reduces itself (the design's section 5: "no hint (no table turn at all ...)").
  HTally all;
  std::size_t reducing_iir = 0;
  {
    for (const char* name : {"Focused - Just Pawns", "Very Small"}) {
      SearchOptions o = h_options(0, true);
      o.set_heuristics(false);
      o.deepen = false;
      o.iir = true;
      o.lmr = true;
      o.lmr_after = 1;
      o.lmr_pv_less = 0;
      const GameState root = start_of(name);
      const Run run = run_search(net1(), root, 5, o);
      const std::string where = std::string(name) + ", depth 5, IIR at its default and the reductions";
      check_outcome(run.out, root, where);
      all.add(check_h_nodes(run.nodes, 1, o, where, 4, false));
      for (const NodeLog& n : run.nodes) {
        if (n.rep.iir && n.rep.reduced > 0) ++reducing_iir;
      }
    }
  }
  // (deep_positions() where h_depths reaches 2: in a sanitiser build every kSanitiserNe4Stride-th, each element four
  // searches here and fourteen in part 4.)
  std::vector<Pos> reaching;
  for (const Pos& p : deep_positions()) {
    if (h_depths(p).back() == 2) reaching.push_back(p);
  }
  std::size_t capped_iir[2] = {0, 0};
  for (const Pos& p : sampled(reaching, "the caps at IIR nodes", {}, kSanitiserNe4Stride)) {
    for (int caps = 0; caps < 2; ++caps) {
      for (const int turns : {2, 0}) {
        SearchOptions o = h_options(turns, true);
        o.set_heuristics(false);
        o.deepen = false;
        o.iir = true;
        o.iir_min_depth = 2;
        o.late_move_caps = true;
        if (caps == 1) o.late_move_cap = {1, 2, 3, 4};
        const Run run = run_search(net1(), p.state, 3, o);
        const std::string where = p.name + ", depth 3, IIR from depth 2, the caps " + (caps == 0 ? "at their defaults" : "1, 2, 3, 4") + ", quiescence " +
                                  std::to_string(turns);
        check_outcome(run.out, p.state, where);
        all.add(check_h_nodes(run.nodes, 1, o, where, 3, false));
        for (const NodeLog& n : run.nodes) {
          if (n.rep.iir && n.rep.cap != 0) ++capped_iir[caps];
        }
      }
    }
    drop_qreferences();
  }
  std::size_t rank_iir_between = 0;  // turns skipped by rank at an IIR node whose sums lie below depth d's bar
  std::size_t rank_iir_weighed = 0;
  {
    const std::vector<Pos> rank_list = rank_positions();
    const Pos& p = rank_list.front();
    for (const int turns : {0}) {
      SearchOptions o = h_options(turns, false);
      o.set_heuristics(false);
      o.deepen = false;
      o.iir = true;
      o.iir_min_depth = 2;
      o.rank_pruning = true;
      o.rank_after = 0;
      o.rank_base = 0;
      const Run run = run_search(net1(), p.state, 3, o);
      const std::string where = p.name + ", depth 3, IIR from depth 2 and board-rank pruning far from its defaults, quiescence " + std::to_string(turns);
      check_outcome(run.out, p.state, where);
      all.add(check_h_nodes(run.nodes, 1, o, where, 3, false));
      for (const NodeLog& n : run.nodes) {
        if (!n.rep.iir) continue;
        for (const fractal::RankWeighed& w : n.rep.rank_weighed) {
          ++rank_iir_weighed;
          const std::int64_t bar_asked = (std::int64_t{o.rank_base} + n.rep.result_depth) * static_cast<std::int64_t>(w.moves);
          if (w.skipped && w.sum < bar_asked) ++rank_iir_between;
        }
      }
    }
  }
  drop_qreferences();
  std::size_t iir_cut_short = 0;
  std::size_t iir_cut_short_after_a_turn = 0;
  std::size_t limited = 0;
  for (const Pos& p : sampled(reaching, "node limits with reverse futility, IIR and the null move", {}, kSanitiserNe4Stride)) {
    for (const int turns : {2, 0}) {
      for (std::uint64_t limit = 20; limit <= 1280; limit *= 2) {
        SearchOptions o = h_options(turns, true);
        o.set_heuristics(false);
        o.deepen = false;
        o.history = true;
        o.killers = true;
        o.reverse_futility = true;
        o.rfp_depth = 1;  // (at every depth its test with a margin of 0 is the null move's, and it comes first: all_eight_far)
        o.rfp_margin = 0;
        o.iir = true;
        o.iir_min_depth = 2;
        o.null_move = true;
        o.null_min_depth = 1;
        o.null_base = 0;
        o.node_limit = limit;
        const Run run = run_search(net1(), p.state, 3, o);
        const std::string where = p.name + ", depth 3, node limit " + std::to_string(limit) + ", quiescence " + std::to_string(turns);
        check_outcome(run.out, p.state, where);
        if (!run.out.turn) t5d_test::record_failure(__FILE__, __LINE__, where + ": no turn");
        all.add(check_h_nodes(run.nodes, 1, o, where, 2, false));
        for (const NodeLog& n : run.nodes) {
          if (n.rep.iir && n.rep.end == NodeEnd::Aborted) {
            ++iir_cut_short;
            if (n.rep.searched > 0) ++iir_cut_short_after_a_turn;
          }
        }
        ++limited;
      }
    }
    drop_qreferences();
  }
  std::size_t failed_hints = 0;
  {
    const GameState root = start_of("Very Small");
    MoveList moves;
    generate_moves(root, moves);
    REQUIRE(!moves.empty());
    const std::optional<fractal::PackedMove> white = fractal::pack(moves[0]);
    REQUIRE(white.has_value());
    auto table = std::make_shared<TranspositionTable>(std::size_t{1} << 12);
    SearchOptions o = h_options(2, true);
    o.set_heuristics(false);
    o.deepen = false;
    o.iir = true;
    o.iir_min_depth = 2;
    std::vector<NodeLog> logged;
    SearchSeams seams;
    seams.on_node = [&logged](const NodeReport& rep) {
      logged.push_back({*rep.state, rep});
      logged.back().rep.state = nullptr;
    };
    Search search(net1(), o, seams, table);
    std::size_t planted = 0;
    for (const GameState& child : successors_with_a_turn(root)) {
      fractal::TableEntry e;
      e.bound = Bound::None;
      e.depth = 0;
      e.whole = true;
      e.moves[0] = *white;
      e.moves_held = 1;
      table->store(child.zobrist(), e);
      ++planted;
    }
    const SearchOutcome out = search.run(root, 3);
    check_outcome(out, root, "Very Small, start, failed hints below the root");
    all.add(check_h_nodes(logged, 1, o, "Very Small, start, failed hints below the root", 2, false));
    for (const NodeLog& n : logged) {
      if (n.rep.q >= 0 || n.rep.ply != 1 || n.rep.hint != fractal::HintUse::Failed) continue;
      ++failed_hints;
      CHECK(!n.rep.iir);
    }
    std::printf("  failed hints: %zu planted, %zu nodes at ply 1 whose hint failed, none reduced itself\n", planted, failed_hints);
  }
  drop_qreferences();
  std::printf("  %zu IIR nodes reduced a turn; IIR nodes with a cap: %zu (the caps at their defaults), %zu (1, 2, 3, 4); turns weighed by rank at "
              "IIR nodes: %zu, %zu of them skipped below the bar of the depth asked; %zu searches under node limits: %zu IIR nodes cut short (%zu "
              "after a turn searched), %zu nodes cut short in their null search; %zu nodes held, %zu claims\n",
              reducing_iir, capped_iir[0], capped_iir[1], rank_iir_weighed, rank_iir_between, limited, iir_cut_short, iir_cut_short_after_a_turn,
              all.null_cut_short, all.nodes, all.claims + all.stored_claims);
  CHECK(reducing_iir > 0);
  CHECK(capped_iir[0] > 0);
  CHECK(capped_iir[1] > 0);
  CHECK(rank_iir_between > 0);
  CHECK(iir_cut_short > 0);
  CHECK(iir_cut_short_after_a_turn > 0);
  CHECK(all.null_cut_short > 0);
  CHECK(failed_hints > 0);
}

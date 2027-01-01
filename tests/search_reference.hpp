// tests/search_reference.hpp - what the search's suites share (include/fractal/search.hpp;
// docs/SPEC.md 5.3-5.5, 6.1, 6.3; NM15): the nets, the reference minimax, the positions, the
// search run with its node hook, the checks every node report must pass, and the helpers of
// the budget rule, determinism and the calls the search may make.
//
// New code, written for Fractal: moved here from tests/test_search_base.cpp, where it was first
// written, so that the search's later suites hold the search to the same reference, positions
// and checks. What a header needs was added: each function is inline (one reference, one memo
// and one set of positions for the whole runner), and the names live in namespace
// fractal_search_test. Three things changed with the driver (docs/gates/G1c-driver.md, "What
// it is"): small_options starts from SearchOptions::plain(); check_nodes holds a claim at the
// depth it is of (claim_depth) and allows a turn searched with none yielded when it was the
// replayed hint; same() also compares the depth, the interrupted flag, where the turn came
// from and the iteration reports, their lines included. One more with the turn finder: check_nodes
// allows a turn searched with none yielded when it was the finder's (NodeReport::finder_turn), as it
// allows the detector's witness. It reads the copied engine through its public headers, the
// random-game helpers of tests/relation_games.hpp and the hand-built checkmate and stalemate
// of tests/mate_positions.hpp; it implements no rule, and takes no position or test from any
// other implementation or engine.
//
// THE REFERENCE every value is held to is plain minimax, sharing no code with the library's
// search: every legal turn a turn generator yields with a neutral scorer (every option 0) and
// no node budget, the same verdicts (a generator exhausted with no turn, then in_check: mated at
// -(kScoreClamp + kMaxPly + 1 - ply), else 0), the same evaluation at depth 0 through an
// evaluator of its own. Its value of a node is the FULL-WIDTH value the search's proven claims
// are about (search.hpp, "Results"). It is memoised by (key, depth, ply) with an exact
// comparison of the state, one memo a net for the whole runner.
//
// THE POSITIONS (positions(), 82 of them, looked up by name): the starts of the six tiny
// set-ups, the turn starts of two seeded games of each, the hand-built checkmate and stalemate,
// a mate in one, the two tempting roots of NM15's second half, and a position with an optional
// board for each side; wide_position builds positions of many playable boards. test_search_base.cpp's
// header comment says what each is. Outside positions(): a mate in one beside optional boards,
// and the seams that make chosen nodes return an unproven evaluation (successors_with_a_turn,
// stopped_detector, unproven_at), which the proof-typing cases read; for them check_nodes also
// takes the ply from which claims are held to the reference.
//
// QUIESCENCE (design of G1c's third piece, section 6): the reference's own test of what a capture
// turn is, made on the moves of each turn with its own facts, exchange test, designated quiet move
// and best promotion (ref_turn_bands and the functions above it), so that the search's quiescence
// scorer is held to a definition that shares no code with it; and the reference with Q at its horizon
// (QReference, below: section 6 of that design), plain minimax with its own Q.
//
// A test case reads these on the main thread: check_nodes and check_spending report through
// t5d_test::record_failure, whose counter is a plain int.

#ifndef FRACTAL_TESTS_SEARCH_REFERENCE_HPP
#define FRACTAL_TESTS_SEARCH_REFERENCE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "fractal/evaluator.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "fractal/search.hpp"
#include "mate_positions.hpp"
#include "relation_games.hpp"
#include "t5d/board.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
#include "t5d/variants.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

namespace fractal_search_test {

using namespace t5d;
using fractal::Bound;
using fractal::NodeEnd;
using fractal::NodeReport;
using fractal::Search;
using fractal::SearchOptions;
using fractal::SearchOutcome;
using fractal::SearchResult;
using fractal::SearchSeams;
using fractal_test::board_of;

// ---- the nets --------------------------------------------------------------------------------

inline const fractal::Net& boot() {
  static const fractal::Net n = fractal::bootstrap_net();
  return n;
}
inline const fractal::Net& net1() {
  static const fractal::Net n = fractal::test_net(1);
  return n;
}
inline const fractal::Net& net_of(int k) { return k == 0 ? boot() : net1(); }
inline const char* net_name(int k) { return k == 0 ? "bootstrap" : "test net 1"; }

inline std::uint64_t mix(std::uint64_t x) noexcept {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

inline std::string text_of(const std::vector<Move>& moves, bool even) {
  std::string s;
  for (const Move& m : moves) s += (s.empty() ? "" : " ") + to_string(m, even);
  return s;
}

inline std::string line_text(const std::vector<std::vector<Move>>& line, bool even) {
  std::string s;
  for (const std::vector<Move>& t : line) s += (s.empty() ? "" : " / ") + text_of(t, even);
  return s;
}

// ---- the reference: plain minimax ------------------------------------------------------------

// The mate score, restated from its definition (search.hpp): -(kScoreClamp + kMaxPly + 1 - ply).
inline int ref_mated(int ply) { return -(fractal::kScoreClamp + fractal::kMaxPly + 1 - ply); }

class Neutral final : public TurnScorer {
 public:
  double leave(int) const override { return 0; }
  double move(const Move&, int) const override { return 0; }
};

class Reference {
 public:
  explicit Reference(const fractal::Net& net) : ev_(net, 4096) {}

  // The full-width value of `s` searched to `depth` turns, `ply` turns below the root.
  int value(const GameState& s, int depth, int ply) {
    const auto key = std::make_tuple(s.zobrist(), depth, ply);
    std::vector<std::pair<GameState, int>>& slot = memo_[key];
    for (const auto& [state, v] : slot) {
      if (state == s) return v;
    }
    ++expanded_;
    int v = 0;
    if (depth == 0) {
      v = ev_.evaluate(s).score;
    } else {
      const Neutral neutral;
      TurnGenerator gen(s, neutral, TurnUnit::Successors);
      bool any = false;
      int best = 0;
      while (std::optional<GeneratedTurn> t = gen.next()) {
        const int child = -value(t->result, depth - 1, ply + 1);
        best = any ? std::max(best, child) : child;
        any = true;
      }
      if (!gen.exhausted()) throw std::runtime_error("reference: a generator did not run to its end");
      v = any ? best : (in_check(s) ? ref_mated(ply) : 0);
    }
    memo_[key].emplace_back(s, v);
    return v;
  }
  // Positions expanded (each (position, depth, ply) once).
  std::uint64_t expanded() const { return expanded_; }

 private:
  fractal::Evaluator ev_;
  std::map<std::tuple<std::uint64_t, int, int>, std::vector<std::pair<GameState, int>>> memo_;
  std::uint64_t expanded_ = 0;
};

inline Reference& reference(int net) {
  static Reference r0(boot());
  static Reference r1(net1());
  return net == 0 ? r0 : r1;
}

// Whether a claim (value, bound) holds of the full-width value v.
inline std::string claim_failure(const SearchResult& r, int v) {
  const std::string what = std::string(fractal::bound_name(r.bound)) + " " + std::to_string(r.value) + " against " + std::to_string(v);
  switch (r.bound) {
    case Bound::Exact: return v == r.value ? "" : what;
    case Bound::Lower: return v >= r.value ? "" : what;
    case Bound::Upper: return v <= r.value ? "" : what;
    case Bound::None: return "";
  }
  return "";
}

// ---- the positions ---------------------------------------------------------------------------

struct Pos {
  std::string name;
  GameState state;
};

inline GameState start_of(const char* variant) { return variant_start(fractal_test::variant_named(variant)); }

// Small integer scores from a seeded hash of the option (integers, as the generator needs).
class SeededScorer final : public TurnScorer {
 public:
  explicit SeededScorer(std::uint64_t seed) : seed_(seed) {}
  double leave(int timeline) const override {
    return -static_cast<double>(mix(seed_ ^ static_cast<std::uint64_t>(timeline + 4096)) % 4);
  }
  double move(const Move& m, int timeline) const override {
    std::uint64_t h = seed_;
    for (const int x : {m.from_timeline, m.from_half_turn, int{m.from_square}, m.to_timeline, m.to_half_turn, int{m.to_square}, timeline}) {
      h = mix(h ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)));
    }
    return static_cast<double>(h % 8);
  }

 private:
  std::uint64_t seed_;
};

// The turn starts of a seeded game: each turn one of the first four a seeded generator yields.
inline void add_seeded_game(std::vector<Pos>& out, const char* variant, std::uint64_t seed, int turns) {
  GameState s = start_of(variant);
  for (int t = 0; t < turns; ++t) {
    const SeededScorer scorer(seed * 1000 + static_cast<std::uint64_t>(t));
    TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(200000));
    std::vector<GeneratedTurn> first;
    while (first.size() < 4) {
      std::optional<GeneratedTurn> x = gen.next();
      if (!x) break;
      first.push_back(std::move(*x));
    }
    if (first.empty()) break;
    s = first[mix(seed + static_cast<std::uint64_t>(t)) % first.size()].result;
    out.push_back({std::string(variant) + ", seed " + std::to_string(seed) + ", turn " + std::to_string(t + 1), s});
  }
}

inline constexpr const char* kTiny[] = {"Very Small",           "Very Small - Open",    "Small",
                                 "Focused - Just Kings", "Focused - Just Pawns", "Focused - Just Brawns"};

inline Piece pc(PieceKind k, Colour c) { return Piece(k, c); }
inline constexpr Colour W = Colour::White;
inline constexpr Colour B = Colour::Black;

// One board, White to move at half-turn 2: White's king c6 and queen b1, Black's king a8. Qb7 is
// mate (the queen guarded by the king; a7 and b8 hers): on the timeline's first board no piece
// can leave it, there being no earlier board and no other timeline.
inline GameState mate_in_one() {
  return fractal_test::single_line(2, {board_of({{"c6", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}})});
}

// Two timelines (header comment, "The tempting positions"): timeline 0 at half-turn 2 with White
// to move, and +1, White's first branch, at half-turn 5 with Black to move.
inline GameState two_timeline_root(BoardRef zero, BoardRef plus_one) {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {std::move(zero)}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 5, {std::move(plus_one)}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// (A) No candidate: White's king e6 and queen f3 on 0; Black's king b4 and queen g2 on +1.
inline GameState tempting_no_candidate() {
  return two_timeline_root(board_of({{"e6", pc(PieceKind::King, W)}, {"f3", pc(PieceKind::Queen, W)}}),
                           board_of({{"b4", pc(PieceKind::King, B)}, {"g2", pc(PieceKind::Queen, B)}}));
}

// (B) Mated candidates: on 0 White's bishop d1 and king a8; on +1 Black's queen c2 and king c6.
// White's Bd1-c2 is the move that tempts: Black's one candidate, the queen's jump that takes the
// bishop, lets White mate at once, and some quiet jumps from +1 do not.
inline GameState tempting_mated_candidates() {
  return two_timeline_root(board_of({{"d1", pc(PieceKind::Bishop, W)}, {"a8", pc(PieceKind::King, W)}}),
                           board_of({{"c2", pc(PieceKind::Queen, B)}, {"c6", pc(PieceKind::King, B)}}));
}

// Both sides with an optional board: timeline 0 at half-turn 2 (White to move, mandatory), -1
// (Black's first branch) at half-turn 4 with White to move (optional for White), and +1
// (White's first branch) at half-turn 5 with Black to move (Black's optional board next turn).
inline GameState optional_for_both() {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2,
                              {board_of({{"a1", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}, {"d2", pc(PieceKind::Rook, W)},
                                         {"d6", pc(PieceKind::Knight, B)}})},
                              std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 4, {board_of({{"c3", pc(PieceKind::Knight, W)}, {"e5", pc(PieceKind::Pawn, B)}, {"b6", pc(PieceKind::Rook, B)}})},
                              B, 1, std::nullopt});
  mv.add_timeline(NewTimeline{1, 5, {board_of({{"f6", pc(PieceKind::Bishop, B)}, {"g3", pc(PieceKind::Knight, W)}})}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// A mate in one beside optional boards (not one of positions(): the proof-typing cases use it).
// Timeline 0 is the mate in one's board (White's king c6 and queen b1, Black's king a8; half-turn
// 2, White to move); -1, Black's first branch, at half-turn 6 with White to move, holds a White
// pawn on h3 (White's optional board); +1, White's first branch, at half-turn 5 with Black to
// move, holds a Black pawn on h6 (Black's optional board after White's turn). So every node below
// the root may play a quiet move on an optional board, and the candidate limit cuts it short.
inline GameState mate_in_one_beside_optional_boards() {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2,
                              {board_of({{"c6", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}})},
                              std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 6, {board_of({{"h3", pc(PieceKind::Pawn, W)}})}, B, 1, std::nullopt});
  mv.add_timeline(NewTimeline{1, 5, {board_of({{"h6", pc(PieceKind::Pawn, B)}})}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// The successors of `s` that have a legal turn (a generator with no budget yields one).
inline std::vector<GameState> successors_with_a_turn(const GameState& s) {
  std::vector<GameState> out;
  const Neutral neutral;
  TurnGenerator gen(s, neutral, TurnUnit::Successors);
  while (std::optional<GeneratedTurn> t = gen.next()) {
    TurnGenerator below(t->result, neutral, TurnUnit::Successors);
    if (below.next()) out.push_back(t->result);
  }
  return out;
}

// A detector that always stops: no verdict, stopped by its budget.
inline MateResult stopped_detector(const GameState&, Detector, const SearchBudget&) {
  MateResult r;
  r.verdict = Outcome::Unknown;
  r.stats.stopped_by_budget = true;
  return r;
}

// Seams under which a node at any of `states` has its generator throw before its first turn and
// its detector stop: such a node returns its static evaluation, bound NONE, not proven (search.hpp,
// "The budget rule"). Built with the test seams, since no natural position stops a generator
// at a chosen node.
inline SearchSeams unproven_at(std::shared_ptr<const std::vector<GameState>> states) {
  SearchSeams seams;
  seams.detect_mate = &stopped_detector;
  seams.on_generator = [states](fractal::GeneratorPoint point, std::uint64_t, const GameState& s) {
    if (point == fractal::GeneratorPoint::Threw) return;
    if (std::any_of(states->begin(), states->end(), [&](const GameState& x) { return x == s; })) {
      throw std::runtime_error("test: this node's generator throws");
    }
  };
  return seams;
}

inline const std::vector<Pos>& positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out;
    for (const char* v : kTiny) out.push_back({std::string(v) + ", start", start_of(v)});
    std::uint64_t seed = 501;
    for (const char* v : kTiny) {
      for (int g = 0; g < 2; ++g) add_seeded_game(out, v, seed++, 6);
    }
    out.push_back({"hand-built checkmate", fractal_test::hand_built_checkmate()});
    out.push_back({"hand-built stalemate", fractal_test::hand_built_stalemate()});
    out.push_back({"mate in one", mate_in_one()});
    out.push_back({"tempting: no candidate", tempting_no_candidate()});
    out.push_back({"tempting: mated candidates", tempting_mated_candidates()});
    out.push_back({"an optional board for each side", optional_for_both()});
    return out;
  }();
  return all;
}

// The nodes of the full-width tree of `s` to `depth` turns, the root included, counted up to
// `cap` + 1.
inline std::uint64_t tree_size(const GameState& s, int depth, std::uint64_t cap) {
  if (depth == 0) return 1;
  std::uint64_t n = 1;
  const Neutral neutral;
  TurnGenerator gen(s, neutral, TurnUnit::Successors);
  while (std::optional<GeneratedTurn> t = gen.next()) {
    n += tree_size(t->result, depth - 1, cap);
    if (n > cap) return n;
  }
  return n;
}

// The depths a position is compared at: 1 to 3, each while the full-width tree stays within
// kTreeCap nodes (depth 1 always).
inline constexpr std::uint64_t kTreeCap = 4000;

inline const std::vector<int>& depths_of(const Pos& p) {
  static std::map<std::string, std::vector<int>> cache;
  auto it = cache.find(p.name);
  if (it != cache.end()) return it->second;
  std::vector<int> d{1};
  for (int depth = 2; depth <= 3; ++depth) {
    if (tree_size(p.state, depth, kTreeCap) > kTreeCap) break;
    d.push_back(depth);
  }
  return cache.emplace(p.name, std::move(d)).first->second;
}

// ---- running the search ----------------------------------------------------------------------

struct NodeLog {
  GameState state;
  NodeReport rep;
};

struct Run {
  SearchOutcome out;
  std::vector<NodeLog> nodes;
};

// The first piece's search (SearchOptions::plain()), a small cache.
inline SearchOptions small_options(bool limit) {
  SearchOptions o = SearchOptions::plain();
  o.candidate_limit = limit;
  o.eval_cache = 256;
  return o;
}

inline Run run_search(const fractal::Net& net, const GameState& s, int depth, SearchOptions o, SearchSeams seams = {}) {
  Run run;
  std::vector<NodeLog>* log = &run.nodes;
  seams.on_node = [log](const NodeReport& r) {
    log->push_back({*r.state, r});
    log->back().rep.state = nullptr;
  };
  Search search(net, o, seams);
  run.out = search.run(s, depth);
  return run;
}

// Whether `moves` are a legal turn of `s`: each move pseudo-legal and applied, then submitted
// under the engine's check ruling. The successor, or nullopt.
inline std::optional<GameState> replayed(const GameState& s, const std::vector<Move>& moves) {
  GameState g = s;
  try {
    for (const Move& m : moves) {
      if (!is_pseudo_legal(g, m)) return std::nullopt;
      g.apply(m);
    }
    g.submit();
  } catch (const std::exception&) {
    return std::nullopt;
  }
  return g;
}

// The checks every node report must pass (search.hpp, "Results"; spec 6.3), its proven claim
// held to the reference's full-width value. Returns the number of claims checked. A node at a ply
// below `min_ply` is passed over; one at a ply below `claims_from` has every check but its claim's
// against the reference (whose full-width tree may be too large to build in a default case).
inline std::size_t check_nodes(const std::vector<NodeLog>& nodes, int net, const std::string& where, int min_ply = 0, int claims_from = 0) {
  std::size_t claims = 0;
  for (const NodeLog& n : nodes) {
    const NodeReport& r = n.rep;
    if (r.ply < min_ply) continue;
    const SearchResult& res = r.result;
    const auto fail = [&](const std::string& what) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               where + ", node at ply " + std::to_string(r.ply) + " depth " + std::to_string(r.depth) + " (" +
                                   fractal::node_end_name(r.end) + "): " + what);
    };
    if (res.bound == Bound::Exact && r.skipped) fail("exact after a skipped turn");
    if (r.skipped && res.bound != Bound::Lower && res.bound != Bound::None) fail("an upper or exact bound after a skipped turn");
    if ((r.end == NodeEnd::Refused || r.end == NodeEnd::Aborted || r.end == NodeEnd::Stopped || r.end == NodeEnd::Failed ||
         r.end == NodeEnd::CandidateLimit) &&
        !r.skipped && !r.verdict) {
      fail("pulling ended early without a skipped turn");
    }
    if (fractal::is_mate_score(res.value) && !res.proven) fail("an unproven mate score");
    if (res.bound == Bound::None && res.proven) fail("proven with no bound");
    if (r.skipped && fractal::proves_loss(res)) fail("a proven loss after a skipped turn");
    if (r.end == NodeEnd::CandidateLimit && fractal::is_mated_score(r.best)) fail("the candidate limit ended a node whose best is mated");
    if (r.unproven_evaluation && (res.proven || res.bound != Bound::None)) fail("the fallback evaluation claimed something");
    if (r.searched > 0 && r.yielded == 0 && !r.witness && !r.finder_turn && r.hint != fractal::HintUse::Replayed) {
      fail("turns searched that no generator yielded");
    }
    if (res.proven && r.ply >= claims_from) {
      ++claims;
      // The claim is of the node's depth, or at a table cut of the entry's; a verdict's entry
      // (kMaxPly) holds at every depth, so at the node's.
      const int depth = r.claim_depth >= fractal::kMaxPly ? r.depth : std::max(r.depth, r.claim_depth);
      const int v = reference(net).value(n.state, depth, r.ply);
      const std::string bad = claim_failure(res, v);
      if (!bad.empty()) fail("a false claim: " + bad);
    }
  }
  return claims;
}

// ---- the bands' positions ----------------------------------------------------------------

// White to move, an odd game: timeline 0 at half-turn 2, and `mandatory` - 1 more boards in the
// present and `optional` boards ahead of it, alternately White's and Black's branches (so every
// timeline is active), each board holding random pieces of the gen-1 kinds but kings, a White
// one on every mandatory board. No royal: every combination of options is a legal turn.
inline GameState wide_position(int mandatory, int optional, std::uint64_t seed) {
  t5d_test::Rng rng(seed);
  const auto board = [&](bool needs_white) {
    BoardBuilder b(BoardSize{});
    const PieceKind kinds[] = {PieceKind::Pawn, PieceKind::Knight, PieceKind::Bishop, PieceKind::Rook, PieceKind::Queen};
    const int pieces = 1 + rng.below(3);
    for (int i = 0; i < pieces; ++i) {
      const int s = rng.between(8, 55);  // ranks 2 to 7: no pawn on a promotion rank
      if (!b.at(s).empty()) continue;
      const Colour c = (i == 0 && needs_white) ? W : (rng.below(2) == 0 ? W : B);
      b.put(s, Piece(kinds[rng.below(5)], c));
    }
    return b.publish();
  };
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {board(true)}, std::nullopt, 0, std::nullopt});
  int white = 0;
  int black = 0;
  for (int k = 1; k < mandatory + optional; ++k) {
    const bool is_mandatory = k < mandatory;
    // White's branches start with Black to move (odd half-turn); Black's with White to move.
    const bool whites = (k % 2) == 1;
    const int head = is_mandatory ? 2 : 4;
    NewTimeline nt;
    nt.position = whites ? ++white : -(++black);
    nt.first_half_turn = whites ? head - 1 : head;
    nt.creator = whites ? W : B;
    nt.creation_order = whites ? white : black;
    for (int h = nt.first_half_turn; h <= head; ++h) nt.boards.push_back(board(is_mandatory));
    mv.add_timeline(std::move(nt));
  }
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// ---- the budget rule, the counters, determinism and the calls the search may make --------------

// Whether the root's generator, under the budget the search gives it with generator_nodes 1 (the
// move count plus one), stops before it yields a turn.
inline bool stops_before_a_turn(const GameState& s) {
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Root);
  TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(1 + count_moves(s)));
  return !gen.next() && gen.stopped();
}

// What every node report and the counters must agree on about the budgets: the stopped
// generators by what stopped them, and what the generators spent.
inline void check_spending(const Run& run, const std::string& where) {
  const fractal::SearchCounters& c = run.out.counters;
  std::uint64_t by[4] = {0, 0, 0, 0};
  std::uint64_t spent = 0;
  std::uint64_t most = 0;
  std::uint64_t stored = 0;
  std::uint64_t bytes = 0;
  std::uint64_t detector_spent = 0;
  std::uint64_t detector_nodes = 0;
  for (const NodeLog& n : run.nodes) {
    const NodeReport& r = n.rep;
    if (r.end == NodeEnd::Stopped) ++by[static_cast<int>(r.generator_stop)];
    spent += r.generator_nodes;
    most = std::max(most, r.generator_nodes);
    stored = std::max(stored, r.generator_stored);
    bytes = std::max(bytes, r.generator_bytes);
    if (r.detector) {
      ++detector_nodes;
      detector_spent += r.detector_nodes;
    }
    // A stop the generator's statistics show is a stop by its budget, and nothing else.
    if (r.end == NodeEnd::Stopped && r.generator_stop == fractal::BudgetStop::None) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": a stopped generator that shows no stop");
    }
  }
  const auto expect = [&](std::uint64_t got, std::uint64_t want, const char* what) {
    if (got != want) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what + " " + std::to_string(got) + ", the nodes say " + std::to_string(want));
    }
  };
  expect(c.generators_stopped_by_nodes, by[static_cast<int>(fractal::BudgetStop::Nodes)], "generators stopped by nodes");
  expect(c.generators_stopped_by_positions, by[static_cast<int>(fractal::BudgetStop::Positions)], "generators stopped by positions held");
  expect(c.generators_stopped_by_memory, by[static_cast<int>(fractal::BudgetStop::Memory)], "generators stopped by the ceiling");
  expect(c.generators_stopped, c.generators_stopped_by_nodes + c.generators_stopped_by_positions + c.generators_stopped_by_memory,
         "generators stopped");
  expect(c.generator_nodes_spent, spent, "generator nodes spent");
  expect(c.generator_nodes_most, most, "the most nodes one generator spent");
  expect(c.generator_stored_most, stored, "the most positions one generator held");
  expect(run.out.estimates.generator_bytes_most, bytes, "the most bytes one generator held");
  // Each node asks the detector once, but the root, which may ask again.
  if (c.detector_calls == detector_nodes) expect(c.detector_nodes_spent, detector_spent, "detector nodes spent");
  expect(c.detector_stopped_by_nodes + c.detector_stopped_by_positions + c.detector_stopped_by_memory <= c.detector_calls ? 1 : 0, 1,
         "detector stops within its calls");
}

inline bool same(const SearchOutcome& a, const SearchOutcome& b) {
  // Every counter, the generators' bytes by their own estimate among them: on one target the
  // estimate is the same twice. The iteration reports compare whole: depth, result, nodes,
  // re-searches, completeness and line.
  return a.result == b.result && a.turn == b.turn && a.turn_from == b.turn_from && a.line == b.line && a.stopped == b.stopped &&
         a.depth == b.depth && a.interrupted == b.interrupted && a.iterations == b.iterations && a.counters == b.counters;
}

struct CallLog {
  std::vector<GameState> checks;
  std::vector<GameState> detections;
};
inline CallLog* g_calls = nullptr;

// ---- quiescence: the reference's own reading of a capture turn ----------------------------------
//
// Written apart from the search's scorer (src/search.cpp), from the design of quiescence (spec
// 6.2; search.hpp, "The quiescence scorer" and "The exchange test"), and made on the MOVES of a
// turn, never on a scorer's sums: its own facts (fractal::relation_facts directly), its own
// exchange test, its own designated quiet move and best promotion, read from t5d::generate_moves.
// The ordering values are the net's search constants (fractal::ordering_values), which define
// the test; nothing else of the search is used.

struct RefQuiescence {
  bool exchange_test = true;
  fractal::RelationScope scope = fractal::RelationScope::AttacksAndDefences;
};

// The facts of the turn start `s` under `scope`, read directly.
inline std::vector<fractal::RelationFact> ref_facts(const GameState& s, fractal::RelationScope scope) {
  std::vector<fractal::RelationFact> out;
  fractal::RelationScratch scratch;
  fractal::relation_facts(s, out, scratch, scope);
  return out;
}

// Whether a piece of `colour` at (timeline, half_turn, square) is defended by one of its own: a
// defence fact onto it, its victim on a head board. Where no defence was read, every piece is.
inline bool ref_defended(const std::vector<fractal::RelationFact>& facts, fractal::RelationScope scope, Colour colour, int timeline,
                         int half_turn, int square) {
  if (scope != fractal::RelationScope::AttacksAndDefences) return true;
  return std::any_of(facts.begin(), facts.end(), [&](const fractal::RelationFact& f) {
    return f.victim.colour() == colour && f.attacker.colour() == colour && f.victim_on_head && f.victim_timeline == timeline &&
           f.victim_half_turn == half_turn && int{f.victim_square} == square;
  });
}

// The exchange test of a capture: its victim worth at least its attacker, or undefended.
inline bool ref_qualifies(const Move& m, const std::vector<fractal::RelationFact>& facts, const fractal::OrderingValues& ov,
                          const RefQuiescence& q) {
  if (!m.capture()) return false;
  if (!q.exchange_test) return true;
  const int victim = ov.value[static_cast<std::size_t>(index_of(m.captured.kind()))];
  const int attacker = ov.value[static_cast<std::size_t>(index_of(m.piece.kind()))];
  if (victim >= attacker) return true;
  const int square = m.en_passant() ? int{m.aux_square} : int{m.to_square};
  return !ref_defended(facts, q.scope, m.captured.colour(), m.to_timeline, m.to_half_turn, square);
}

// The designated quiet move of a mandatory board: its first move in generate_moves' order that
// neither captures nor promotes. `moves`: generate_moves of `s`.
inline std::optional<Move> ref_designated(const GameState& s, int timeline, const MoveList& moves) {
  if (!s.mandatory(timeline)) return std::nullopt;
  for (const Move& m : moves) {
    if (m.from_timeline == timeline && !m.capture() && !m.promotes()) return m;
  }
  return std::nullopt;
}

// Whether the promoting move `m` promotes to the best kind: among the moves of generate_moves that
// differ from it only in the kind (and the branching flag), the first of the highest value.
inline bool ref_best_promotion(const Move& m, const fractal::OrderingValues& ov, const MoveList& moves) {
  const auto bare = [](Move x) {
    x.flags = static_cast<std::uint8_t>(x.flags & ~static_cast<unsigned>(Move::kBranching));
    x.promotion = PieceKind::Queen;
    return x;
  };
  const auto worth = [&](const Move& x) { return ov.value[static_cast<std::size_t>(index_of(x.promotion))]; };
  std::optional<Move> best;
  for (const Move& x : moves) {
    if (x.promotes() && bare(x) == bare(m) && (!best || worth(x) > worth(*best))) best = x;
  }
  return best && best->promotion == m.promotion;
}

// The band the quiescence scorer must give an option of the playable board of `timeline` (search.hpp,
// "The quiescence scorer"): a move `m` (its source's option), or leaving the board (m empty).
// `moves`: generate_moves of `s`; `facts`: ref_facts of `s` under q.scope.
enum class RefBand { Capture, Zero, Optional };

inline RefBand ref_band(const GameState& s, const std::optional<Move>& m, int timeline, const MoveList& moves,
                        const std::vector<fractal::RelationFact>& facts, const fractal::OrderingValues& ov, const RefQuiescence& q) {
  if (!m) return s.mandatory(timeline) ? RefBand::Optional : RefBand::Zero;
  if (m->from_timeline != timeline) return RefBand::Zero;  // an arrival
  if (m->promotes()) return ref_best_promotion(*m, ov, moves) ? RefBand::Capture : RefBand::Optional;
  if (m->capture()) return ref_qualifies(*m, facts, ov, q) ? RefBand::Capture : RefBand::Optional;
  if (!s.mandatory(timeline)) return RefBand::Optional;
  const std::optional<Move> d = ref_designated(s, timeline, moves);
  return (d && *d == *m) ? RefBand::Zero : RefBand::Optional;
}

// What a turn's moves (`turn`) say under the quiescence bands: how many boards play an optional-band
// option, and whether one plays a capture-band option. Each playable board of the mover's takes one option:
// the move that leaves it, else the arrival of a jump onto it, else it is left.
struct RefTurnBands {
  int optional = 0;
  bool capture = false;
  // A CAPTURE TURN: a capture-band option and none in the optional band.
  bool capture_turn() const { return optional == 0 && capture; }
};

inline RefTurnBands ref_turn_bands(const GameState& s, const std::vector<Move>& turn, const MoveList& moves,
                                   const std::vector<fractal::RelationFact>& facts, const fractal::OrderingValues& ov, const RefQuiescence& q) {
  RefTurnBands out;
  for (const int timeline : s.playable_timelines()) {
    std::optional<Move> option;
    for (const Move& m : turn) {
      if (m.from_timeline == timeline) option = m;
    }
    if (!option) {
      for (const Move& m : turn) {
        if (m.to_timeline == timeline && m.from_timeline != timeline && !m.branching()) option = m;
      }
    }
    switch (ref_band(s, option, timeline, moves, facts, ov, q)) {
      case RefBand::Capture: out.capture = true; break;
      case RefBand::Optional: ++out.optional; break;
      case RefBand::Zero: break;
    }
  }
  return out;
}

// ---- quiescence: the reference with Q at its horizon (design of G1c's third piece, section 6) ------
//
// Plain minimax as Reference above, no window, no table, with Q at its horizon computed by its own
// code from the definition (search.hpp, "The horizon"): Q(s, 0) the evaluation; in check (asked of
// t5d::in_check itself), the best of every legal turn a neutral generator yields, mated with none;
// not in check, the best of the evaluation and the CAPTURE TURNS, or the evaluation alone when its
// own facts show no capture by the mover (under the scope NONE, no capturing move in the move
// list), promotions notwithstanding. Which turns are capture turns is read two ways:
//  - capture cap 0: every successor that some legal action reaches whose moves pass the reference's
//    own test (ref_turn_bands(...).capture_turn(): its own facts, exchange test, designated move
//    and best promotion), every legal action enumerated under a neutral scorer - so the search's
//    scorer, bands and pulling rule are held to a definition that shares no code with them;
//  - capture cap N > 0: the first N turns the search's own quiescence scorer and a turn generator
//    yield with a sum of C or more. This half checks the search against the SAME ordering: what it
//    holds is that the search pulls, caps and searches them as Q says, not which turns they are.
// The evasion cap is not part of Q (it is a skip), so it is not an option here. Memoised by (key,
// depth, q, ply) with an exact comparison of the state, one memo per net and option set. A budget
// of expansions per call (limit()) is the cap on the tree's size: past it the call throws
// RefTooBig and the caller passes that comparison over (counted).

struct RefQOptions {
  int turns = 2;
  int captures = 8;  // 0: every capture turn
  bool exchange_test = true;
  fractal::RelationScope scope = fractal::RelationScope::AttacksAndDefences;
};

struct RefTooBig : std::runtime_error {
  using std::runtime_error::runtime_error;
};

class QReference {
 public:
  QReference(const fractal::Net& net, const RefQOptions& o) : o_(o), ev_(net, 4096, options_of(o.scope)), ov_(fractal::ordering_values(net)) {}

  // The full-width value of `s` to `depth` turns with Q at the horizon, `ply` turns below the root.
  int value(const GameState& s, int depth, int ply) {
    if (depth == 0) return o_.turns == 0 ? evaluation(s) : q_value(s, o_.turns, ply);
    if (const std::optional<int> v = recall(s, depth, 0, ply)) return *v;
    expand();
    const Neutral neutral;
    TurnGenerator gen(s, neutral, TurnUnit::Successors, SearchBudget::nodes(kActionsBudget));
    bool any = false;
    int best = 0;
    while (std::optional<GeneratedTurn> t = gen.next()) {
      const int child = -value(t->result, depth - 1, ply + 1);
      best = any ? std::max(best, child) : child;
      any = true;
    }
    if (!gen.exhausted()) throw RefTooBig("q-reference: a generator did not run to its end within its budget");
    const int v = any ? best : (in_check(s) ? ref_mated(ply) : 0);
    remember(s, depth, 0, ply, v);
    return v;
  }

  // Q(s, q), `ply` turns below the root.
  int q_value(const GameState& s, int q, int ply) {
    if (q == 0) return evaluation(s);
    if (const std::optional<int> v = recall(s, 0, q, ply)) return *v;
    expand();
    int v = 0;
    if (in_check(s)) {
      const Neutral neutral;
      TurnGenerator gen(s, neutral, TurnUnit::Successors, SearchBudget::nodes(kActionsBudget));
      bool any = false;
      int best = 0;
      while (std::optional<GeneratedTurn> t = gen.next()) {
        const int child = -q_value(t->result, q - 1, ply + 1);
        best = any ? std::max(best, child) : child;
        any = true;
      }
      if (!gen.exhausted()) throw RefTooBig("q-reference: a generator did not run to its end within its budget");
      v = any ? best : ref_mated(ply);
    } else {
      v = evaluation(s);
      for (const GameState& child : capture_children(s)) v = std::max(v, -q_value(child, q - 1, ply + 1));
    }
    remember(s, 0, q, ply, v);
    return v;
  }

  // Whether the mover has a capture this turn, by its own facts (under the scope NONE, by the move
  // list): Q's "no capture" rule.
  bool has_capture(const GameState& s) const {
    if (o_.scope == fractal::RelationScope::None) {
      MoveList moves;
      generate_moves(s, moves);
      return std::any_of(moves.begin(), moves.end(), [](const Move& m) { return m.capture(); });
    }
    const std::vector<fractal::RelationFact> facts = ref_facts(s, o_.scope);
    const Colour mover = s.to_move();
    return std::any_of(facts.begin(), facts.end(), [&](const fractal::RelationFact& f) {
      return f.attacker.colour() == mover && f.victim.colour() != mover && !f.passed;
    });
  }

  // The successors of the capture turns Q takes at `s`, not in check (in no order that matters).
  std::vector<GameState> capture_children(const GameState& s) {
    std::vector<GameState> out;
    if (!has_capture(s)) return out;
    MoveList moves;
    generate_moves(s, moves);
    const std::vector<fractal::RelationFact> facts = ref_facts(s, o_.scope);
    const Colour mover = s.to_move();
    const auto add = [&](const GameState& g) {
      if (std::none_of(out.begin(), out.end(), [&](const GameState& x) { return x.zobrist() == g.zobrist() && x == g; })) out.push_back(g);
    };
    if (o_.captures == 0) {
      RefQuiescence rq;
      rq.exchange_test = o_.exchange_test;
      rq.scope = o_.scope;
      const Neutral neutral;
      TurnGenerator all(s, neutral, TurnUnit::Actions, SearchBudget::nodes(kActionsBudget));
      while (std::optional<GeneratedTurn> t = all.next()) {
        if (ref_turn_bands(s, t->moves, moves, facts, ov_, rq).capture_turn()) add(t->result);
      }
      if (!all.exhausted()) throw RefTooBig("q-reference: too many legal actions to read every one");
      return out;
    }
    const Colour opponent = mover == W ? B : W;
    const fractal::OptionScorer scorer(s, ov_, std::span<const Move>(moves), fractal::defended_squares(facts, opponent, o_.scope), o_.exchange_test);
    if (!scorer.fits()) throw RefTooBig("q-reference: the quiescence scorer's layout does not fit");
    TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(kActionsBudget));
    while (out.size() < static_cast<std::size_t>(o_.captures)) {
      const std::optional<GeneratedTurn> t = gen.next();
      if (!t) {
        if (!gen.exhausted()) throw RefTooBig("q-reference: the quiescence generator stopped");
        break;
      }
      const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
      if (!sum) throw std::runtime_error("q-reference: a sum that is no integer");
      if (*sum < scorer.layout().capture) break;
      out.push_back(t->result);
    }
    return out;
  }

  // The static evaluation, memoised by position (the evaluator's own cache is small).
  int evaluation(const GameState& s) {
    std::vector<std::pair<GameState, int>>& slot = evals_[s.zobrist()];
    for (const auto& [state, v] : slot) {
      if (state == s) return v;
    }
    expand();  // an evaluation counts against the cap, as an expansion does
    const int v = ev_.evaluate(s).score;
    if (++evals_held_ > kMemoStates) {  // bounded as the memo is
      evals_.clear();
      evals_held_ = 1;
      evals_[s.zobrist()].emplace_back(s, v);
      return v;
    }
    slot.emplace_back(s, v);
    return v;
  }
  // At most `n` more expansions (and evaluations not yet memoised) before a call throws RefTooBig;
  // unlimited() lifts the cap (an evaluation outside a capped comparison).
  void limit(std::uint64_t n) { budget_ = expanded_ + n; }
  void unlimited() { budget_ = ~std::uint64_t{0}; }
  std::uint64_t expanded() const { return expanded_; }
  const RefQOptions& options() const { return o_; }

 private:
  // Each generator's node budget: a generator past it makes the comparison too big, never a value.
  static constexpr std::uint64_t kActionsBudget = 200'000;
  static constexpr std::size_t kMemoStates = 20'000;

  static fractal::EvaluatorOptions options_of(fractal::RelationScope scope) {
    fractal::EvaluatorOptions eo;
    eo.scope = scope;
    return eo;
  }
  void expand() {
    if (expanded_ >= budget_) throw RefTooBig("q-reference: the tree is larger than its cap");
    ++expanded_;
  }
  std::optional<int> recall(const GameState& s, int depth, int q, int ply) const {
    const auto it = memo_.find(std::make_tuple(s.zobrist(), depth, q, ply));
    if (it == memo_.end()) return std::nullopt;
    for (const auto& [state, v] : it->second) {
      if (state == s) return v;
    }
    return std::nullopt;
  }
  // The memo holds at most kMemoStates states: past that it is emptied (a value is only ever lost from
  // it, never changed), so that no case's reference grows past a few hundred megabytes.
  void remember(const GameState& s, int depth, int q, int ply, int v) {
    if (++held_ > kMemoStates) {
      memo_.clear();
      held_ = 1;
    }
    memo_[std::make_tuple(s.zobrist(), depth, q, ply)].emplace_back(s, v);
  }

  RefQOptions o_;
  fractal::Evaluator ev_;
  fractal::OrderingValues ov_;
  std::map<std::tuple<std::uint64_t, int, int, int>, std::vector<std::pair<GameState, int>>> memo_;
  std::uint64_t expanded_ = 0;
  std::uint64_t budget_ = ~std::uint64_t{0};
  std::size_t held_ = 0;
  std::map<std::uint64_t, std::vector<std::pair<GameState, int>>> evals_;
  std::size_t evals_held_ = 0;
};

// One q-reference per net and option set, for the whole runner until dropped.
inline std::map<std::tuple<int, int, int, bool, int>, std::unique_ptr<QReference>>& qreferences() {
  static std::map<std::tuple<int, int, int, bool, int>, std::unique_ptr<QReference>> all;
  return all;
}
inline QReference& qreference(int net, const RefQOptions& o) {
  auto& all = qreferences();
  const auto key = std::make_tuple(net, o.turns, o.captures, o.exchange_test, static_cast<int>(o.scope));
  auto it = all.find(key);
  if (it == all.end()) it = all.emplace(key, std::make_unique<QReference>(net_of(net), o)).first;
  return *it->second;
}
// Frees every q-reference's memo (a long case calls it at its end, to keep the runner small).
inline void drop_qreferences() { qreferences().clear(); }

inline bool logged_in_check(const GameState& s) {
  g_calls->checks.push_back(s);
  return in_check(s);
}
inline MateResult logged_detect(const GameState& s, Detector d, const SearchBudget& b) {
  g_calls->detections.push_back(s);
  return detect_mate(s, d, b);
}

}  // namespace fractal_search_test

#endif  // FRACTAL_TESTS_SEARCH_REFERENCE_HPP

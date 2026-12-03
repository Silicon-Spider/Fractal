// tests/test_search_base.cpp - the tests of the base of the search (include/fractal/search.hpp;
// docs/SPEC.md 5.3, 5.4, 5.5, 6.1, 6.3; NM15 on tiny multiverses).
//
// New code, written for Fractal from the spec's text and the rulebook. It reads the copied
// engine through its public headers, the random-game helpers of tests/relation_games.hpp, the
// position builder of tests/eval_positions.hpp and the hand-built checkmate and stalemate of
// tests/mate_positions.hpp; it implements no rule, and takes no position or test from any
// other implementation or engine.
//
// THE REFERENCE every value is held to is plain minimax, written here and sharing no code with
// the library's search: every legal turn a turn generator yields with a neutral scorer (every
// option 0) and no node budget, the same verdicts (a generator exhausted with no turn, then
// in_check: mated at -(kScoreClamp + kMaxPly + 1 - ply), else 0), the same evaluation at depth
// 0 through an evaluator of its own. Its value of a node is the FULL-WIDTH value the search's
// proven claims are about (search.hpp, "Results").
//
// THE POSITIONS: the starts of the six tiny set-ups the engine has (Very Small, Very Small -
// Open, Small, Focused - Just Kings, Just Pawns and Just Brawns) and the turn starts of two short
// seeded games of each; and positions built by hand - the checkmate and the stalemate, a mate in
// one, two roots whose replies tempt the candidate limit (below), a position with an optional
// board for each side, and positions of one, three and many playable boards for the bands.
//
// THE TEMPTING POSITIONS (NM15's second half). Two timelines, an odd game, White to move: timeline
// 0's only board at half-turn 2, and timeline +1 (White's first branch) whose only board, at
// half-turn 5, has Black to move. After any White turn Black's board on 0 is mandatory and the
// board on +1 optional (ahead of the present). (A) "No candidate": Black has no piece on timeline
// 0; after White's Qf3-e3 Black has nothing to capture either, so every legal Black turn is a
// quiet jump from +1 onto 0 - a quiet move on the optional board - and the candidate set holds
// no legal turn. (B) "Mated candidates": after White's Bd1-c2, every Black candidate (there is
// one, the queen's jump from +1 that takes the bishop) lets White mate at once, and a quiet jump
// from +1 escapes. Both placements were first found by a scratch random search over such
// two-timeline positions; they are written out by hand below, and each case first proves the
// property it rests on from the generator and the detector, so that a change in the engine
// cannot leave the case testing nothing.
//
// The cases, each isolated:
//  1. NM15, first half: with the candidate limit off, the search's value equals the reference's
//     at depths 1 to 3 (a depth only while the reference's tree stays small), with the
//     bootstrap net and test net 1; the root's result exact and proven; its turn legal and
//     worth the value.
//  2. NM15, second half: with the limit on, every proven claim at the root holds of the
//     reference's value (so no reported mate is refuted); at depth 1 the value equals the
//     reference's (the root keeps the full set); the tempting positions widen.
//  3. Verdicts by hand: checkmate, stalemate, a mate in one at depth 2, and the node limit swept
//     over the mate in one.
//  4. The bands: what a sum tells, by the layout alone and on every turn the generator yields on
//     positions of one, three and many playable boards, with a hint; the order of the turns;
//     each option's score; the ordering values.
//  5. The budget rule: a generator budget too small to yield a turn, both budgets too small, a
//     generator stopped after yielding turns, a scorer and a generator made to throw, a witness
//     that fails the submission test; a generator and a detector stopped by positions held
//     acting as ones stopped by nodes; the counters telling the three stops (nodes, positions
//     held, the memory ceiling) apart, and what the generators spent.
//  6. Honest bounds, at every node of every search above, and over node limits swept.
//  7. Determinism: twice, and on every kernel path.
//  8. in_check and the detector asked only where they may be: in_check where a generator was
//     exhausted with no turn and where the detector proved there is none; and there the check
//     status in_check's, never the detector's own split.
//  9. Pins: value, line and node count at depth 3, recorded from this implementation.
// The scorer's interface takes doubles: the tests read them through fractal::exact_integer.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <map>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "eval_positions.hpp"
#include "fractal/evaluator.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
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

using namespace t5d;
using fractal::Bound;
using fractal::NodeEnd;
using fractal::NodeReport;
using fractal::Search;
using fractal::SearchOptions;
using fractal::SearchOutcome;
using fractal::SearchResult;
using fractal::SearchSeams;
using fractal::SumReading;
using fractal_test::board_of;
using fractal_test::sq;

namespace {

// ---- the nets --------------------------------------------------------------------------------

const fractal::Net& boot() {
  static const fractal::Net n = fractal::bootstrap_net();
  return n;
}
const fractal::Net& net1() {
  static const fractal::Net n = fractal::test_net(1);
  return n;
}
const fractal::Net& net_of(int k) { return k == 0 ? boot() : net1(); }
const char* net_name(int k) { return k == 0 ? "bootstrap" : "test net 1"; }

std::uint64_t mix(std::uint64_t x) noexcept {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

std::string text_of(const std::vector<Move>& moves, bool even) {
  std::string s;
  for (const Move& m : moves) s += (s.empty() ? "" : " ") + to_string(m, even);
  return s;
}

std::string line_text(const std::vector<std::vector<Move>>& line, bool even) {
  std::string s;
  for (const std::vector<Move>& t : line) s += (s.empty() ? "" : " / ") + text_of(t, even);
  return s;
}

// ---- the reference: plain minimax ------------------------------------------------------------

// The mate score, restated from its definition (search.hpp): -(kScoreClamp + kMaxPly + 1 - ply).
int ref_mated(int ply) { return -(fractal::kScoreClamp + fractal::kMaxPly + 1 - ply); }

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

Reference& reference(int net) {
  static Reference r0(boot());
  static Reference r1(net1());
  return net == 0 ? r0 : r1;
}

// Whether a claim (value, bound) holds of the full-width value v.
std::string claim_failure(const SearchResult& r, int v) {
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

GameState start_of(const char* variant) { return variant_start(fractal_test::variant_named(variant)); }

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
void add_seeded_game(std::vector<Pos>& out, const char* variant, std::uint64_t seed, int turns) {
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

constexpr const char* kTiny[] = {"Very Small",           "Very Small - Open",    "Small",
                                 "Focused - Just Kings", "Focused - Just Pawns", "Focused - Just Brawns"};

Piece pc(PieceKind k, Colour c) { return Piece(k, c); }
constexpr Colour W = Colour::White;
constexpr Colour B = Colour::Black;

// One board, White to move at half-turn 2: White's king c6 and queen b1, Black's king a8. Qb7 is
// mate (the queen guarded by the king; a7 and b8 hers): on the timeline's first board no piece
// can leave it, there being no earlier board and no other timeline.
GameState mate_in_one() {
  return fractal_test::single_line(2, {board_of({{"c6", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}})});
}

// Two timelines (header comment, "The tempting positions"): timeline 0 at half-turn 2 with White
// to move, and +1, White's first branch, at half-turn 5 with Black to move.
GameState two_timeline_root(BoardRef zero, BoardRef plus_one) {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {std::move(zero)}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 5, {std::move(plus_one)}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// (A) No candidate: White's king e6 and queen f3 on 0; Black's king b4 and queen g2 on +1.
GameState tempting_no_candidate() {
  return two_timeline_root(board_of({{"e6", pc(PieceKind::King, W)}, {"f3", pc(PieceKind::Queen, W)}}),
                           board_of({{"b4", pc(PieceKind::King, B)}, {"g2", pc(PieceKind::Queen, B)}}));
}

// (B) Mated candidates: on 0 White's bishop d1 and king a8; on +1 Black's queen c2 and king c6.
// White's Bd1-c2 is the move that tempts: Black's one candidate, the queen's jump that takes the
// bishop, lets White mate at once, and some quiet jumps from +1 do not.
GameState tempting_mated_candidates() {
  return two_timeline_root(board_of({{"d1", pc(PieceKind::Bishop, W)}, {"a8", pc(PieceKind::King, W)}}),
                           board_of({{"c2", pc(PieceKind::Queen, B)}, {"c6", pc(PieceKind::King, B)}}));
}

// Both sides with an optional board: timeline 0 at half-turn 2 (White to move, mandatory), -1
// (Black's first branch) at half-turn 4 with White to move (optional for White), and +1
// (White's first branch) at half-turn 5 with Black to move (Black's optional board next turn).
GameState optional_for_both() {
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

const std::vector<Pos>& positions() {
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
std::uint64_t tree_size(const GameState& s, int depth, std::uint64_t cap) {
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
constexpr std::uint64_t kTreeCap = 4000;

const std::vector<int>& depths_of(const Pos& p) {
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

SearchOptions small_options(bool limit) {
  SearchOptions o;
  o.candidate_limit = limit;
  o.eval_cache = 256;
  return o;
}

Run run_search(const fractal::Net& net, const GameState& s, int depth, SearchOptions o, SearchSeams seams = {}) {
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
std::optional<GameState> replayed(const GameState& s, const std::vector<Move>& moves) {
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
// held to the reference's full-width value. Returns the number of claims checked.
std::size_t check_nodes(const std::vector<NodeLog>& nodes, int net, const std::string& where, int min_ply = 0) {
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
    if (r.searched > 0 && r.yielded == 0 && !r.witness) fail("turns searched that no generator yielded");
    if (res.proven) {
      ++claims;
      const int v = reference(net).value(n.state, r.depth, r.ply);
      const std::string bad = claim_failure(res, v);
      if (!bad.empty()) fail("a false claim: " + bad);
    }
  }
  return claims;
}

}  // namespace

// ==== 1. NM15, first half ===========================================================================

TEST(search_nm15_with_the_candidate_limit_off_equals_plain_minimax) {
  std::size_t compared = 0;
  std::uint64_t search_nodes = 0;
  const std::uint64_t ref_before[2] = {reference(0).expanded(), reference(1).expanded()};
  std::size_t by_depth[4] = {0, 0, 0, 0};
  for (const Pos& p : positions()) {
    for (int net = 0; net < 2; ++net) {
      for (const int depth : depths_of(p)) {
        const int want = reference(net).value(p.state, depth, 0);
        const Run run = run_search(net_of(net), p.state, depth, small_options(false));
        const std::string where = p.name + ", " + net_name(net) + ", depth " + std::to_string(depth);
        ++compared;
        ++by_depth[depth];
        search_nodes += run.out.counters.nodes;
        if (run.out.result.value != want) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": search " + std::to_string(run.out.result.value) + ", minimax " + std::to_string(want));
        }
        if (run.out.result.bound != Bound::Exact || !run.out.result.proven) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": the root's result is not exact and proven");
        }
        CHECK_EQ(run.out.counters.candidate_stops, std::uint64_t{0});
        CHECK_EQ(run.out.counters.widenings, std::uint64_t{0});
        if (run.out.turn) {
          // The turn is legal, and worth the value.
          const std::optional<GameState> child = replayed(p.state, *run.out.turn);
          if (!child) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": the root's turn is not legal");
          } else if (-reference(net).value(*child, depth - 1, 1) != want) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": the root's turn is not worth the value");
          }
        } else if (fractal::is_mate_score(want) ? want != ref_mated(0) : want != 0) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": no turn, but the position is not terminal");
        }
      }
    }
  }
  std::printf("  NM15 (limit off): %zu positions, %zu comparisons (depth 1: %zu, 2: %zu, 3: %zu); search nodes %llu; reference positions expanded %llu\n",
              positions().size(), compared, by_depth[1], by_depth[2], by_depth[3], static_cast<unsigned long long>(search_nodes),
              static_cast<unsigned long long>(reference(0).expanded() - ref_before[0] + reference(1).expanded() - ref_before[1]));
}

// ==== 2. NM15, second half ===========================================================================

TEST(search_nm15_with_the_candidate_limit_on_reports_no_refuted_mate) {
  std::size_t compared = 0;
  std::size_t changed = 0;
  std::size_t proven_mates = 0;
  std::size_t optional_best = 0;  // depth-1 roots whose best turn plays a quiet move on an optional board
  std::uint64_t stops = 0;
  for (const Pos& p : positions()) {
    for (int net = 0; net < 2; ++net) {
      for (const int depth : depths_of(p)) {
        const int want = reference(net).value(p.state, depth, 0);
        const Run run = run_search(net_of(net), p.state, depth, small_options(true));
        const std::string where = p.name + ", " + net_name(net) + ", depth " + std::to_string(depth);
        ++compared;
        stops += run.out.counters.candidate_stops;
        const SearchResult& r = run.out.result;
        if (r.value != want) ++changed;
        if (fractal::proves_win(r) || fractal::proves_loss(r)) ++proven_mates;
        if (r.proven) {
          const std::string bad = claim_failure(r, want);
          if (!bad.empty()) t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted claim at the root: " + bad);
        }
        if (fractal::proves_win(r) && want < r.value) t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted win");
        if (fractal::proves_loss(r) && want > r.value) t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted loss");
        if (depth == 1) {
          // At depth 1 only the root's set matters, and the root keeps every legal turn.
          if (r.value != want || r.bound != Bound::Exact || !r.proven) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": at depth 1 the limit changed the root");
          }
          if (run.out.turn) {
            for (const Move& m : *run.out.turn) {
              if (!m.capture() && !m.promotes() && p.state.playable_by_mover(m.from_timeline) && !p.state.mandatory(m.from_timeline)) {
                ++optional_best;
                break;
              }
            }
          }
        }
        if (run.out.turn && !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": an illegal turn");
      }
    }
  }
  std::printf("  NM15 (limit on): %zu comparisons; the limit changed the value in %zu; %zu proven mates, none refuted; %llu candidate stops; "
              "%zu depth-1 bests on an optional board\n",
              compared, changed, proven_mates, static_cast<unsigned long long>(stops), optional_best);
  // The cases above must exercise what they guard: the limit stopped somewhere, and some root's best
  // turn plays a quiet move on an optional board (which a limit at the root would have hidden).
  CHECK(stops > 0);
  CHECK(optional_best > 0);
}

TEST(search_nm15_a_node_with_no_legal_candidate_widens) {
  // (A): after White's Qf3-e3 Black has no piece on 0 that can move and nothing to capture, so every
  // legal Black turn is a quiet jump from +1 onto 0: no legal turn is a candidate.
  const GameState root = tempting_no_candidate();
  const Neutral neutral;
  std::optional<GameState> tempting;
  {
    TurnGenerator white(root, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> t = white.next()) {
      if (text_of(t->moves, false) == "(0T1)Qf3(0T1)e3") tempting = t->result;
    }
  }
  REQUIRE(tempting.has_value());
  std::size_t replies = 0;
  {
    TurnGenerator black(*tempting, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> u = black.next()) {
      ++replies;
      bool optional_quiet = false;
      for (const Move& m : u->moves) {
        optional_quiet = optional_quiet || (!m.capture() && !m.promotes() && !tempting->mandatory(m.from_timeline));
      }
      REQUIRE(optional_quiet);
    }
  }
  REQUIRE(replies > 0);
  for (int net = 0; net < 2; ++net) {
    const Run run = run_search(net_of(net), root, 2, small_options(true));
    bool seen = false;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply != 1 || !(n.state == *tempting)) continue;
      seen = true;
      CHECK(n.rep.widened);
      CHECK(n.rep.searched > 0);
      CHECK(!fractal::is_mated_score(n.rep.result.value));
      CHECK_EQ(claim_failure(n.rep.result, reference(net).value(n.state, 1, 1)), std::string());
    }
    CHECK(seen);
    CHECK(run.out.counters.widenings > 0);
    CHECK(check_nodes(run.nodes, net, std::string("no candidate, ") + net_name(net)) > 0);
  }
}

TEST(search_nm15_a_node_whose_candidates_are_all_mated_widens) {
  // (B): after Bd1-c2, every Black candidate allows a mate in one, and a quiet move on +1 does not.
  const GameState root = tempting_mated_candidates();
  const Neutral neutral;
  std::optional<GameState> tempting;
  {
    TurnGenerator white(root, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> t = white.next()) {
      if (text_of(t->moves, false) == "(0T1)Bd1(0T1)c2") tempting = t->result;
    }
  }
  REQUIRE(tempting.has_value());
  const auto mated_next = [&](const GameState& s) {  // the side to move can mate at once, proven
    TurnGenerator g(s, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> t = g.next()) {
      const MateResult r = detect_mate(t->result, Detector::Hypercuboid, SearchBudget::nodes(1000000));
      REQUIRE(r.verdict != Outcome::Unknown);
      if (r.verdict == Outcome::Checkmate) return true;
    }
    REQUIRE(g.exhausted());
    return false;
  };
  std::size_t candidates = 0;
  std::size_t escapes = 0;
  {
    TurnGenerator black(*tempting, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> u = black.next()) {
      bool optional_quiet = false;
      for (const Move& m : u->moves) {
        optional_quiet = optional_quiet || (!m.capture() && !m.promotes() && !tempting->mandatory(m.from_timeline));
      }
      if (!optional_quiet) {
        ++candidates;
        REQUIRE(mated_next(u->result));
      } else if (escapes == 0 && !mated_next(u->result)) {
        ++escapes;  // one escape is enough
      }
    }
  }
  REQUIRE(candidates > 0);
  REQUIRE(escapes > 0);
  // The search at the tempting node, as a child of the root, to depth 3 below it.
  for (int net = 0; net < 2; ++net) {
    const Run run = run_search(net_of(net), root, 4, small_options(true));
    const std::string where = std::string("mated candidates, ") + net_name(net);
    bool seen = false;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply != 1 || !(n.state == *tempting)) continue;
      seen = true;
      CHECK(n.rep.widened);
      CHECK(!fractal::is_mated_score(n.rep.best));
      CHECK(!fractal::proves_loss(n.rep.result));
      const int v = reference(net).value(n.state, 3, 1);
      CHECK(!fractal::is_mated_score(v));
      CHECK_EQ(claim_failure(n.rep.result, v), std::string());
    }
    CHECK(seen);
    CHECK(run.out.counters.widenings > 0);
    CHECK(!fractal::proves_win(run.out.result) || claim_failure(run.out.result, reference(net).value(root, 4, 0)).empty());
    // Every node two turns down and below (the claims of the root and of its other children, at
    // depths 4 and 3, are held to the reference by the long case below).
    check_nodes(run.nodes, net, where, 2);
  }
}

TEST(long_search_nm15_the_tempting_roots_hold_to_the_reference_at_every_node) {
  // The two tempting roots at depth 4, the limit on and off, every node's claim held to the
  // reference - the root's included, which the default cases leave out for time.
  for (const GameState& root : {tempting_no_candidate(), tempting_mated_candidates()}) {
    for (int net = 0; net < 2; ++net) {
      for (const bool limit : {false, true}) {
        const Run run = run_search(net_of(net), root, 4, small_options(limit));
        const int want = reference(net).value(root, 4, 0);
        if (!limit) CHECK_EQ(run.out.result.value, want);
        if (!limit) CHECK(run.out.result.proven);
        if (run.out.result.proven) CHECK_EQ(claim_failure(run.out.result, want), std::string());
        check_nodes(run.nodes, net, std::string("tempting root at depth 4, ") + net_name(net) + (limit ? ", limit on" : ", limit off"));
      }
    }
  }
}

// ==== 3. Verdicts by hand =============================================================================

TEST(search_verdicts_checkmate_and_stalemate_at_the_root) {
  for (int net = 0; net < 2; ++net) {
    for (const bool limit : {false, true}) {
      const Run mate = run_search(net_of(net), fractal_test::hand_built_checkmate(), 1, small_options(limit));
      CHECK_EQ(mate.out.result.value, -fractal::kMate);
      CHECK_EQ(mate.out.result.value, fractal::mated_at(0));
      CHECK(mate.out.result.bound == Bound::Exact);
      CHECK(mate.out.result.proven);
      CHECK(fractal::proves_loss(mate.out.result));
      CHECK(!mate.out.turn.has_value());
      CHECK_EQ(mate.out.counters.mates, std::uint64_t{1});
      CHECK_EQ(mate.out.counters.checks_asked, std::uint64_t{1});
      CHECK_EQ(mate.out.counters.detector_calls, std::uint64_t{0});
      const Run stale = run_search(net_of(net), fractal_test::hand_built_stalemate(), 3, small_options(limit));
      CHECK_EQ(stale.out.result.value, 0);
      CHECK(stale.out.result.bound == Bound::Exact);
      CHECK(stale.out.result.proven);
      CHECK(!fractal::proves_loss(stale.out.result) && !fractal::proves_win(stale.out.result));
      CHECK(!stale.out.turn.has_value());
      CHECK_EQ(stale.out.counters.stalemates, std::uint64_t{1});
      CHECK_EQ(stale.out.counters.mates, std::uint64_t{0});
    }
  }
  // The helpers.
  CHECK(fractal::is_mate_score(fractal::mated_at(7)) && fractal::is_mated_score(fractal::mated_at(7)));
  CHECK(fractal::is_mate_score(fractal::mating_at(7)) && !fractal::is_mated_score(fractal::mating_at(7)));
  CHECK_EQ(fractal::mate_distance(fractal::mated_at(7)), 7);
  CHECK_EQ(fractal::mate_distance(fractal::mating_at(fractal::kMaxPly)), fractal::kMaxPly);
  CHECK(!fractal::is_mate_score(fractal::kScoreClamp) && !fractal::is_mate_score(-fractal::kScoreClamp));
  CHECK(fractal::mating_at(fractal::kMaxPly) > fractal::kScoreClamp);
  CHECK(fractal::mating_at(2) > fractal::mating_at(3));
}

TEST(search_verdicts_a_mate_in_one_is_found_at_depth_two_and_proven) {
  const GameState s = mate_in_one();
  for (int net = 0; net < 2; ++net) {
    for (const bool limit : {false, true}) {
      const Run run = run_search(net_of(net), s, 2, small_options(limit));
      CHECK_EQ(run.out.result.value, fractal::mating_at(1));
      CHECK_EQ(run.out.result.value, fractal::kMate - 1);
      CHECK(run.out.result.bound == Bound::Exact);
      CHECK(run.out.result.proven);
      CHECK(fractal::proves_win(run.out.result));
      CHECK_EQ(fractal::mate_distance(run.out.result.value), 1);
      REQUIRE(run.out.turn.has_value());
      REQUIRE(!run.out.line.empty());
      CHECK(*run.out.turn == run.out.line.front());
      CHECK_EQ(text_of(run.out.line.front(), false), std::string("(0T1)Qb1(0T1)b7"));
      CHECK_EQ(run.out.line.size(), std::size_t{1});
      const std::optional<GameState> after = replayed(s, run.out.line.front());
      REQUIRE(after.has_value());
      CHECK(detect_mate(*after, Detector::Hypercuboid, SearchBudget::nodes(100000)).verdict == Outcome::Checkmate);
      CHECK_EQ(run.out.result.value, reference(net).value(s, 2, 0));
      // Deeper, the same mate, the same distance.
      const Run deeper = run_search(net_of(net), s, 3, small_options(limit));
      CHECK_EQ(deeper.out.result.value, fractal::kMate - 1);
      CHECK(fractal::proves_win(deeper.out.result));
    }
  }
}

TEST(search_verdicts_a_node_limit_never_makes_a_proven_mate_of_a_partial_search) {
  // The mover can mate at once; the node limit is swept over the counts below the whole search:
  // every one at depth 2, every 7th at depth 3.
  const GameState s = mate_in_one();
  for (int net = 0; net < 2; ++net) {
    for (const int depth : {2, 3}) {
      const std::uint64_t whole = run_search(net_of(net), s, depth, small_options(false)).out.counters.nodes;
      const int want = reference(net).value(s, depth, 0);
      std::size_t unproven = 0;
      for (std::uint64_t limit = 0; limit <= whole; limit += (depth == 2 ? 1 : 7)) {
        SearchOptions o = small_options(false);
        o.node_limit = limit;
        const Run run = run_search(net_of(net), s, depth, o);
        const std::string where = std::string(net_name(net)) + ", depth " + std::to_string(depth) + ", limit " + std::to_string(limit);
        CHECK(!fractal::proves_loss(run.out.result));
        if (fractal::proves_win(run.out.result) && want < run.out.result.value) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted win");
        }
        if (limit < whole) {
          CHECK(run.out.stopped);
          if (!run.out.result.proven) ++unproven;
        }
        if (!run.out.turn || !replayed(s, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
        check_nodes(run.nodes, net, where);
      }
      CHECK(unproven > 0);
    }
  }
}

// ==== 4. The bands ======================================================================================

TEST(search_bands_a_sum_tells_hint_optional_quiet_and_capture_for_any_number_of_boards) {
  t5d_test::Rng rng(4242);
  std::size_t sums = 0;
  for (const int n : {1, 2, 3, 4, 5, 7, 8, 12, 13, 30, 64, 66, 100, 249, 1000, 4096, 65536, 100000, 130000}) {
    const std::optional<fractal::BandLayout> l = fractal::BandLayout::make(n);
    REQUIRE(l.has_value());
    CHECK(l->capture > static_cast<std::int64_t>(n) * l->quiet_levels);
    CHECK(l->optional > static_cast<std::int64_t>(n) * (l->capture + fractal::kMaxCaptureKey));
    CHECK(l->hint > static_cast<std::int64_t>(n) * l->optional + (l->optional - 1));
    CHECK((l->hint_moves + 1) * l->hint <= fractal::kExactLimit);
    for (int trial = 0; trial < 400; ++trial) {
      // A turn: each board's option drawn at random, the extremes favoured.
      const int h_target = rng.below(l->hint_moves + 1);
      SumReading want;
      std::int64_t sum = 0;
      int hinted_left = h_target;
      const int boards_drawn = std::min(n, 40);  // the rest leave their boards (0)
      const int style = rng.below(4);
      for (int b = 0; b < boards_drawn; ++b) {
        const int kind = style == 0 ? rng.below(4) : style == 1 ? 2 : style == 2 ? 3 : 1;  // leave, quiet, capture, optional
        std::int64_t score = 0;
        bool movable = true;
        switch (kind) {
          case 0: score = 0; movable = false; break;
          case 1: score = 1 + rng.below(l->quiet_levels); break;
          case 2:
            score = l->capture + (rng.below(2) == 0 ? fractal::kMaxCaptureKey : rng.below(fractal::kMaxCaptureKey + 1));
            want.capture = true;
            break;
          default:
            score = -l->optional + rng.below(l->quiet_levels);
            ++want.optional_quiet;
            break;
        }
        if (movable && hinted_left > 0) {
          score += l->hint;
          --hinted_left;
          ++want.hinted;
        }
        sum += score;
      }
      if (n > boards_drawn && style == 1) {
        // The other boards at their extremes too: all optional quiet, or all top captures.
        const std::int64_t rest = n - boards_drawn;
        if (rng.below(2) == 0) {
          sum += rest * -l->optional;
          want.optional_quiet += static_cast<int>(rest);
        } else {
          sum += rest * (l->capture + fractal::kMaxCaptureKey);
          want.capture = true;
        }
      }
      ++sums;
      const SumReading got = l->read(sum);
      if (!(got == want)) {
        t5d_test::record_failure(__FILE__, __LINE__,
                                 std::to_string(n) + " boards, sum " + std::to_string(sum) + ": read " + std::to_string(got.hinted) + "/" +
                                     std::to_string(got.optional_quiet) + "/" + std::to_string(got.capture) + ", want " +
                                     std::to_string(want.hinted) + "/" + std::to_string(want.optional_quiet) + "/" + std::to_string(want.capture));
        break;
      }
      // The candidate limit's test: with no hinted sub-move, a sum below zero is a quiet move on an
      // optional board, and conversely.
      if (want.hinted == 0) CHECK_EQ(sum < 0, want.optional_quiet > 0);
      if (want.hinted > 0) CHECK(sum > 0);
    }
    // The extremes of the range, exactly.
    CHECK(l->read(0) == (SumReading{0, 0, false}));
    CHECK(l->read(static_cast<std::int64_t>(n) * -l->optional) == (SumReading{0, n, false}));
    CHECK(l->read(static_cast<std::int64_t>(n) * (l->capture + fractal::kMaxCaptureKey)) == (SumReading{0, 0, true}));
    CHECK(l->read(l->hint + static_cast<std::int64_t>(n - 1) * -l->optional - l->optional) == (SumReading{1, n, false}));
  }
  // Beyond what a double holds exactly, no layout.
  CHECK(!fractal::BandLayout::make(150000).has_value());
  CHECK(!fractal::BandLayout::make(0).has_value());
  CHECK(fractal::BandLayout::make(1, 0) == std::nullopt);
  CHECK(fractal::exact_integer(3.0) == std::optional<std::int64_t>(3));
  CHECK(!fractal::exact_integer(0.5).has_value());
  CHECK(!fractal::exact_integer(1e300).has_value());
  std::printf("  bands: %zu sums read, 1 to 130,000 boards\n", sums);
}

namespace {

// White to move, an odd game: timeline 0 at half-turn 2, and `mandatory` - 1 more boards in the
// present and `optional` boards ahead of it, alternately White's and Black's branches (so every
// timeline is active), each board holding random pieces of the gen-1 kinds but kings, a White
// one on every mandatory board. No royal: every combination of options is a legal turn.
GameState wide_position(int mandatory, int optional, std::uint64_t seed) {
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

// The reading of a turn from its moves: the hint's moves it holds, its quiet moves on optional
// boards, whether it captures or promotes.
SumReading reading_of_moves(const GameState& s, const std::vector<Move>& moves, std::span<const Move> hint) {
  SumReading r;
  for (const Move& m : moves) {
    if (std::find(hint.begin(), hint.end(), m) != hint.end()) ++r.hinted;
    if (m.capture() || m.promotes()) {
      r.capture = true;
    } else if (s.playable_by_mover(m.from_timeline) && !s.mandatory(m.from_timeline)) {
      ++r.optional_quiet;
    }
  }
  return r;
}

std::tuple<int, int, int> order_key(const SumReading& r) { return {r.hinted, -r.optional_quiet, r.capture ? 1 : 0}; }

struct BandTally {
  std::size_t turns = 0;
  std::size_t captures = 0;
  std::size_t quiet = 0;
  std::size_t optional = 0;
  std::size_t hinted = 0;
};

// Every turn the generator yields under the search's scorer (up to `cap`), read from its sum
// and from its moves; the sum recomputed from the scorer; the order of the readings.
void check_turns(const GameState& s, std::span<const Move> hint, std::size_t cap, const std::string& where, BandTally& tally) {
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Below, hint);
  REQUIRE(scorer.fits());
  CHECK_EQ(scorer.layout().boards, static_cast<int>(s.playable_timelines().size()));
  TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(5000000));
  std::optional<std::tuple<int, int, int>> last;
  for (std::size_t k = 0; k < cap; ++k) {
    const std::optional<GeneratedTurn> t = gen.next();
    if (!t) break;
    const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
    REQUIRE(sum.has_value());
    const SumReading got = scorer.layout().read(*sum);
    const SumReading want = reading_of_moves(s, t->moves, hint);
    if (!(got == want)) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": turn " + std::to_string(k) + " " + text_of(t->moves, s.multiverse().even()) +
                                                       " reads otherwise from its sum");
      return;
    }
    std::int64_t recomputed = 0;
    for (const Move& m : t->moves) recomputed += scorer.move_score(m, m.from_timeline);
    if (recomputed != *sum) t5d_test::record_failure(__FILE__, __LINE__, where + ": a sum is not its moves' scores");
    const auto key = order_key(got);
    if (last && key > *last) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": turn " + std::to_string(k) + " is out of the bands' order");
      return;
    }
    last = key;
    ++tally.turns;
    tally.hinted += got.hinted > 0 ? 1 : 0;
    if (got.optional_quiet > 0) {
      ++tally.optional;
    } else if (got.capture) {
      ++tally.captures;
    } else {
      ++tally.quiet;
    }
  }
}

// Every option of every playable board scored as the table of spec 5.3 says.
void check_options(const GameState& s, const std::string& where) {
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Below);
  const fractal::BandLayout& l = scorer.layout();
  for (const int p : s.playable_timelines()) {
    const bool optional = !s.mandatory(p);
    CHECK_EQ(scorer.optional_board(p), optional);
    const std::int64_t leave = scorer.leave_score(p);
    CHECK_EQ(leave, std::int64_t{0});
    MoveList moves;
    append_board_moves(s, p, moves);
    for (const Move& m : moves) {
      const std::int64_t score = scorer.move_score(m, p);
      if (m.capture() || m.promotes()) {
        if (score < l.capture || score > l.capture + fractal::kMaxCaptureKey) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": a capture outside its band");
        }
      } else if (optional) {
        // Leaving an optional board scores above every quiet move on it.
        if (!(score < leave && score >= -l.optional)) t5d_test::record_failure(__FILE__, __LINE__, where + ": an optional quiet move outside its band");
      } else {
        // Leaving a mandatory board scores no higher than its lowest quiet move.
        if (!(score > leave && score <= l.quiet_levels)) t5d_test::record_failure(__FILE__, __LINE__, where + ": a quiet move outside its band");
      }
      // The arrival half of a jump onto another playable board scores 0.
      if (m.to_timeline != m.from_timeline && !m.branching() && s.playable_by_mover(m.to_timeline)) {
        CHECK_EQ(scorer.move_score(m, m.to_timeline), std::int64_t{0});
      }
    }
  }
}

}  // namespace

TEST(search_bands_every_turn_reads_from_its_sum_as_from_its_moves_and_arrives_in_band_order) {
  BandTally tally;
  std::size_t positions_read = 0;
  const auto both = [&](const GameState& s, const std::string& name, std::size_t cap) {
    ++positions_read;
    check_options(s, name);
    check_turns(s, {}, cap, name, tally);
    // With a hint: the first three moves of the 7th turn of a scorer with no hint.
    const fractal::OrderingValues ov = fractal::ordering_values(boot());
    const fractal::OptionScorer plain(s, ov, fractal::ScoreRole::Below);
    TurnGenerator gen(s, plain, TurnUnit::Successors, SearchBudget::nodes(5000000));
    std::optional<GeneratedTurn> pick;
    for (int k = 0; k < 7; ++k) {
      std::optional<GeneratedTurn> t = gen.next();
      if (!t) break;
      pick = std::move(t);
    }
    if (pick) {
      std::vector<Move> hint(pick->moves.begin(), pick->moves.begin() + std::min<std::ptrdiff_t>(3, static_cast<std::ptrdiff_t>(pick->moves.size())));
      check_turns(s, hint, cap, name + ", with a hint", tally);
      // The hinted turn comes first.
      const fractal::OptionScorer hinted(s, ov, fractal::ScoreRole::Below, hint);
      TurnGenerator first(s, hinted, TurnUnit::Successors, SearchBudget::nodes(5000000));
      const std::optional<GeneratedTurn> t = first.next();
      REQUIRE(t.has_value());
      CHECK_EQ(reading_of_moves(s, t->moves, hint).hinted, static_cast<int>(hint.size()));
    }
  };
  // One playable board.
  both(fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}}), "one board, a capture to make", 2000);
  both(start_of("Small"), "Small's start", 2000);
  // Three playable boards, one of them optional; and both sides' optional boards.
  both(wide_position(2, 1, 11), "three boards, one optional", 3000);
  both(optional_for_both(), "an optional board for each side", 3000);
  // Many.
  both(wide_position(1, 11, 12), "twelve boards, eleven optional", 3000);
  both(wide_position(3, 17, 13), "twenty boards, seventeen optional", 3000);
  both(wide_position(6, 0, 14), "six mandatory boards", 3000);
  // And the hand-built positions of the evaluation tests (up to 66 playable boards).
  for (const auto& [name, s] : fractal_test::hand_built()) {
    if (s.playable_timelines().size() > 1) both(s, name, 600);
  }
  std::printf("  bands: %zu positions, %zu turns read: %zu captures, %zu quiet, %zu on an optional board, %zu hinted\n", positions_read,
              tally.turns, tally.captures, tally.quiet, tally.optional, tally.hinted);
  CHECK(tally.captures > 0);
  CHECK(tally.quiet > 0);
  CHECK(tally.optional > 0);
  CHECK(tally.hinted > 0);
}

TEST(search_bands_ordering_values_are_the_means_of_the_own_material_rows) {
  // The bootstrap net (8.1): pawn 100, knight 400, bishop 450, rook 350, queen 1,200, the rest 0.
  const fractal::OrderingValues b = fractal::ordering_values(boot());
  const std::array<int, 12> want = {100, 400, 450, 350, 1200, 0, 0, 0, 0, 0, 0, 0};
  CHECK(b.value == want);
  const std::array<int, 12> ranks = {1, 3, 4, 2, 5, 0, 0, 0, 0, 0, 0, 0};
  CHECK(b.rank == ranks);
  // A test net, from its own-side kind rows over 64 squares and 5 stacks, rounded down.
  const fractal::NetParams& p = net1().params();
  const fractal::OrderingValues t = fractal::ordering_values(net1());
  bool enemy_differs = false;
  for (int k = 0; k < kPieceKindCount; ++k) {
    std::int64_t own = 0;
    std::int64_t enemy = 0;
    for (int s = 0; s < 64; ++s) {
      for (int st = 0; st < 5; ++st) {
        own += p.material[static_cast<std::size_t>(((k * 2 + 0) * 64 + s) * 5 + st)];
        enemy += p.material[static_cast<std::size_t>(((k * 2 + 1) * 64 + s) * 5 + st)];
      }
    }
    const auto floor320 = [](std::int64_t x) { return static_cast<int>(x >= 0 ? x / 320 : -((-x + 319) / 320)); };
    CHECK_EQ(t.value[static_cast<std::size_t>(k)], floor320(own));
    enemy_differs = enemy_differs || floor320(enemy) != floor320(own);
    int below = 0;
    std::vector<int> seen;
    for (const int v : t.value) {
      if (v < t.value[static_cast<std::size_t>(k)] && std::find(seen.begin(), seen.end(), v) == seen.end()) {
        seen.push_back(v);
        ++below;
      }
    }
    CHECK_EQ(t.rank[static_cast<std::size_t>(k)], below);
  }
  CHECK(enemy_differs);
  // Captures by the victim's value, then the attacker's, the lowest attacker first.
  const GameState s = fractal_test::standard_after({{"e2", "e4"}, {"d7", "d5"}});
  const fractal::OptionScorer scorer(s, b, fractal::ScoreRole::Root);
  Move pawn_takes_queen;
  pawn_takes_queen.piece = pc(PieceKind::Pawn, W);
  pawn_takes_queen.captured = pc(PieceKind::Queen, B);
  pawn_takes_queen.flags = Move::kCapture;
  Move knight_takes_queen = pawn_takes_queen;
  knight_takes_queen.piece = pc(PieceKind::Knight, W);
  Move queen_takes_pawn = pawn_takes_queen;
  queen_takes_pawn.piece = pc(PieceKind::Queen, W);
  queen_takes_pawn.captured = pc(PieceKind::Pawn, B);
  Move promotes = pawn_takes_queen;
  promotes.captured = Piece();
  promotes.flags = Move::kPromotion;
  CHECK(scorer.capture_key(pawn_takes_queen) > scorer.capture_key(knight_takes_queen));
  CHECK(scorer.capture_key(knight_takes_queen) > scorer.capture_key(queen_takes_pawn));
  CHECK(scorer.capture_key(queen_takes_pawn) > scorer.capture_key(promotes));
  CHECK_EQ(scorer.capture_key(pawn_takes_queen), (1 + 5) * 12 + (11 - 1));
  CHECK(scorer.capture_key(pawn_takes_queen) <= fractal::kMaxCaptureKey);
}

// ==== 5. The budget rule ==============================================================================

namespace {

// Whether the root's generator, under the budget the search gives it with generator_nodes 1 (the
// move count plus one), stops before it yields a turn.
bool stops_before_a_turn(const GameState& s) {
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Root);
  TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(1 + count_moves(s)));
  return !gen.next() && gen.stopped();
}

}  // namespace

TEST(search_budget_a_generator_too_small_to_yield_sends_the_node_to_the_detector) {
  std::size_t tested = 0;
  for (const Pos& p : positions()) {
    if (!stops_before_a_turn(p.state)) continue;
    if (detect_mate(p.state, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict != Outcome::Ongoing) continue;
    ++tested;
    SearchOptions o = small_options(true);
    o.generator_nodes = 1;  // the budget: the move count plus one
    for (const int depth : {1, 2}) {
      const Run run = run_search(boot(), p.state, depth, o);
      const std::string where = p.name + ", depth " + std::to_string(depth);
      CHECK(run.out.counters.generators_stopped > 0);
      CHECK(run.out.counters.detector_calls > 0);
      CHECK(run.out.counters.witnesses_searched > 0);
      CHECK(run.out.turn_from == fractal::RootTurn::Witness);
      if (!run.out.turn || !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
      CHECK(!fractal::proves_loss(run.out.result));
      CHECK(run.out.result.bound != Bound::Exact && run.out.result.bound != Bound::Upper);
      for (const NodeLog& n : run.nodes) {
        if (n.rep.end == NodeEnd::Stopped && n.rep.yielded == 0) {
          CHECK(n.rep.detector);
          CHECK(!n.rep.verdict || n.rep.result.proven);
        }
      }
      check_nodes(run.nodes, 0, where);
    }
  }
  std::printf("  budget: %zu positions whose root generator stops before its first turn\n", tested);
  CHECK(tested >= 10);
  // The budget is always more than the move count.
  SearchOptions zero;
  zero.generator_nodes = 0;
  CHECK_THROWS_AS(Search(boot(), zero), std::invalid_argument);
}

TEST(search_budget_both_budgets_too_small_give_the_static_evaluation_unproven) {
  const GameState s = start_of("Very Small");
  SearchOptions o = small_options(true);
  o.generator_nodes = 1;
  o.detector_nodes = 1;
  const Run run = run_search(boot(), s, 2, o);
  // The root's detector is asked again with its budget doubled, until it finds a turn.
  REQUIRE(run.out.turn.has_value());
  CHECK(replayed(s, *run.out.turn).has_value());
  CHECK(run.out.turn_from == fractal::RootTurn::Witness);
  // Below the root, both stop: the static evaluation, unproven, never a mate.
  std::size_t unproven = 0;
  fractal::Evaluator ev(boot(), 64);
  for (const NodeLog& n : run.nodes) {
    if (n.rep.ply == 0) continue;
    CHECK(n.rep.unproven_evaluation);
    CHECK(!n.rep.result.proven);
    CHECK(n.rep.result.bound == Bound::None);
    CHECK_EQ(n.rep.result.value, ev.evaluate(n.state).score);
    CHECK(!fractal::is_mate_score(n.rep.result.value));
    ++unproven;
  }
  CHECK(unproven > 0);
  // The root searched its witness alone: a lower bound at most, and unproven, its child's being so.
  CHECK(!run.out.result.proven);
  CHECK(run.out.result.bound == Bound::None || run.out.result.bound == Bound::Lower);
  check_nodes(run.nodes, 0, "both budgets too small");
}

TEST(search_budget_a_generator_stopped_after_yielding_turns_gives_a_lower_bound) {
  // A budget a few nodes over the move count: the first turn comes, and the generator stops
  // before the last one.
  std::size_t seen = 0;
  for (const Pos& p : positions()) {
    for (std::uint64_t extra = 2; extra <= 12; ++extra) {
      SearchOptions o = small_options(false);
      o.generator_nodes = extra;
      const Run run = run_search(boot(), p.state, 1, o);
      const NodeLog& root = run.nodes.back();
      REQUIRE(root.rep.ply == 0);
      if (root.rep.end != NodeEnd::Stopped || root.rep.yielded == 0) continue;
      ++seen;
      CHECK(root.rep.skipped);
      CHECK(run.out.result.bound == Bound::Lower || run.out.result.bound == Bound::None);
      CHECK(!fractal::proves_loss(run.out.result));
      CHECK_EQ(run.out.counters.detector_calls, std::uint64_t{0});
      if (!run.out.turn || !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": no legal turn");
      CHECK(run.out.turn_from == fractal::RootTurn::Best);
      check_nodes(run.nodes, 0, p.name + ", generator nodes " + std::to_string(extra));
    }
  }
  CHECK(seen > 0);
}

namespace {

struct GeneratorEvent {
  fractal::GeneratorPoint point;
  std::uint64_t id;
};

}  // namespace

TEST(search_budget_a_generator_that_throws_is_destroyed_and_proves_nothing) {
  const GameState s = start_of("Small");
  for (int mode = 0; mode < 3; ++mode) {
    // 0: the root's scorer throws while its generator is built; 1: the root's generator throws on
    // its third next(); 2: every generator below the root throws on its first next().
    std::vector<GeneratorEvent> events;
    std::size_t nexts = 0;
    SearchSeams seams;
    seams.on_generator = [&](fractal::GeneratorPoint point, std::uint64_t id, const GameState&) {
      events.push_back({point, id});
      if (point == fractal::GeneratorPoint::Scoring && mode == 0 && id == 1) throw std::bad_alloc();
      if (point == fractal::GeneratorPoint::Next) {
        if (mode == 1 && id == 1 && ++nexts == 3) throw std::bad_alloc();
        if (mode == 2 && id > 1) throw std::runtime_error("a generator fails");
      }
    };
    const Run run = run_search(boot(), s, 2, small_options(true), seams);
    const std::string where = "throw mode " + std::to_string(mode);
    CHECK(run.out.counters.generators_failed > 0);
    // Never asked again once it threw.
    std::vector<std::uint64_t> dead;
    for (const GeneratorEvent& e : events) {
      if (std::find(dead.begin(), dead.end(), e.id) != dead.end()) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": generator " + std::to_string(e.id) + " asked after it threw");
      }
      if (e.point == fractal::GeneratorPoint::Threw) dead.push_back(e.id);
    }
    CHECK(!dead.empty());
    CHECK(!fractal::proves_loss(run.out.result));
    // The root's own generator failed in modes 0 and 1: it skipped turns. In mode 2 its children did,
    // and nothing they return proves a bound on them from below.
    if (mode < 2) CHECK(run.out.result.bound != Bound::Exact && run.out.result.bound != Bound::Upper);
    if (mode == 2) CHECK(!run.out.result.proven);
    if (!run.out.turn || !replayed(s, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
    if (mode == 0) CHECK(run.out.turn_from == fractal::RootTurn::Witness);
    if (mode == 1) CHECK_EQ(run.out.counters.detector_calls, std::uint64_t{0});
    for (const NodeLog& n : run.nodes) {
      if (n.rep.end == NodeEnd::Failed) CHECK(n.rep.skipped || n.rep.verdict);
    }
    check_nodes(run.nodes, 0, where);
  }
}

namespace {

// A detector that answers with a witness of its choosing: the test's stand-in.
std::vector<Move> g_fake_witness;
MateResult fake_detector(const GameState& s, Detector d, const SearchBudget& b) {
  MateResult r = detect_mate(s, d, b);
  if (r.verdict == Outcome::Ongoing && !g_fake_witness.empty()) r.witness = g_fake_witness;
  return r;
}

}  // namespace

TEST(search_budget_a_witness_that_fails_the_submission_test_is_not_searched) {
  // Black to move on one board: Black's king e8, White's rook e1 and king a1. Black's Ke8-e7 is a
  // pseudo-legal move that leaves the king on the rook's file: no legal turn.
  const GameState s = fractal_test::single_line(
      3, {board_of({{"e8", pc(PieceKind::King, B)}, {"e1", pc(PieceKind::Rook, W)}, {"a1", pc(PieceKind::King, W)}})});
  MoveList moves;
  generate_moves(s, moves);
  std::optional<Move> bad;
  std::optional<Move> foreign;
  for (const Move& m : moves) {
    if (m.to_square == sq("e7")) bad = m;
  }
  REQUIRE(bad.has_value());
  foreign = *bad;
  foreign->from_square = static_cast<std::int8_t>(sq("h8"));  // no piece there: not pseudo-legal
  for (const std::vector<Move>& witness : {std::vector<Move>{*bad}, std::vector<Move>{*foreign}}) {
    REQUIRE(!replayed(s, witness).has_value());
    g_fake_witness = witness;
    SearchOptions o = small_options(true);
    o.generator_nodes = 1;
    SearchSeams seams;
    seams.detect_mate = &fake_detector;
    const Run run = run_search(boot(), s, 2, o, seams);
    CHECK(run.out.counters.witnesses_rejected > 0);
    CHECK_EQ(run.out.counters.witnesses_searched, std::uint64_t{0});
    if (run.out.turn) CHECK(replayed(s, *run.out.turn).has_value());
    CHECK(!run.out.result.proven);
    check_nodes(run.nodes, 0, "a false witness");
  }
  g_fake_witness.clear();
}

namespace {

// What every node report and the counters must agree on about the budgets: the stopped
// generators by what stopped them, and what the generators spent.
void check_spending(const Run& run, const std::string& where) {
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

}  // namespace

TEST(search_budget_a_generator_stopped_by_positions_held_acts_as_one_stopped_by_nodes) {
  // A generator records a position only with a turn it found, so one stopped by positions held
  // has always yielded a turn first (as the engine stands): the node searches what it yielded and
  // returns a lower bound at most, as after a stop by nodes. The detector's own positions budget
  // stops it as its node budget does: below the root the static evaluation, unproven; at the root
  // the budgets doubled until the witness comes.
  std::size_t stops = 0;
  std::size_t stops_with_turns = 0;
  std::size_t taken = 0;
  for (const Pos& p : positions()) {
    if (detect_mate(p.state, Detector::Hypercuboid, SearchBudget::nodes(1000000)).verdict != Outcome::Ongoing) continue;
    if (taken++ % 2 != 0) continue;
    const int depth = std::min(2, depths_of(p).back());
    for (const std::size_t held : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
      SearchOptions o = small_options(true);
      o.generator_stored = held;
      const Run run = run_search(boot(), p.state, depth, o);
      const std::string where = p.name + ", generator positions " + std::to_string(held);
      const fractal::SearchCounters& c = run.out.counters;
      CHECK_EQ(c.generators_stopped_by_nodes, std::uint64_t{0});
      CHECK_EQ(c.generators_stopped_by_memory, std::uint64_t{0});
      for (const NodeLog& n : run.nodes) {
        if (n.rep.end != NodeEnd::Stopped) continue;
        CHECK(n.rep.generator_stop == fractal::BudgetStop::Positions);
        ++stops;
        if (n.rep.yielded > 0) {
          ++stops_with_turns;
          CHECK(n.rep.skipped);
          CHECK(n.rep.result.bound == Bound::Lower || n.rep.result.bound == Bound::None);
          CHECK(!n.rep.detector);
        } else {
          CHECK(n.rep.detector);  // as after a stop by nodes
        }
        CHECK(!fractal::proves_loss(n.rep.result));
      }
      if (!run.out.turn || !replayed(p.state, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
      check_nodes(run.nodes, 0, where);
      check_spending(run, where);
    }
  }
  std::printf("  budget: %zu generators stopped by positions held, %zu of them after yielding turns\n", stops, stops_with_turns);
  CHECK(stops > 0);
  // The detector stopped by positions held, under a generator stopped by nodes.
  const GameState s = start_of("Very Small");
  SearchOptions o = small_options(true);
  o.generator_nodes = 1;
  o.detector_stored = 0;
  const Run run = run_search(boot(), s, 2, o);
  CHECK(run.out.counters.detector_stopped_by_positions > 0);
  CHECK_EQ(run.out.counters.detector_stopped_by_nodes, std::uint64_t{0});
  CHECK_EQ(run.out.counters.detector_stopped_by_memory, std::uint64_t{0});
  REQUIRE(run.out.turn.has_value());
  CHECK(replayed(s, *run.out.turn).has_value());
  CHECK(run.out.turn_from == fractal::RootTurn::Witness);
  std::size_t unproven = 0;
  for (const NodeLog& n : run.nodes) {
    if (n.rep.ply == 0 || !n.rep.detector) continue;
    CHECK(n.rep.detector_stop == fractal::BudgetStop::Positions);
    CHECK(n.rep.unproven_evaluation);
    CHECK(!n.rep.result.proven && n.rep.result.bound == Bound::None);
    ++unproven;
  }
  CHECK(unproven > 0);
  check_nodes(run.nodes, 0, "the detector stopped by positions held");
  check_spending(run, "the detector stopped by positions held");
}

TEST(search_budget_the_counters_tell_the_three_stops_apart) {
  // The engine's statistics, read as the search reads them, on generators of their own.
  const GameState s = start_of("Small");
  const fractal::OrderingValues ov = fractal::ordering_values(boot());
  const auto stop_of = [&](SearchBudget b) {
    const fractal::OptionScorer scorer(s, ov, fractal::ScoreRole::Root);
    TurnGenerator gen(s, scorer, TurnUnit::Successors, b);
    while (gen.next()) {
    }
    return fractal::budget_stop(gen.stats(), b);
  };
  SearchBudget nodes = SearchBudget::nodes(3);
  SearchBudget held = SearchBudget::nodes(1000000);
  held.max_stored = 2;
  SearchBudget memory = SearchBudget::nodes(1000000);
  memory.max_bytes = 1;
  CHECK(stop_of(nodes) == fractal::BudgetStop::Nodes);
  CHECK(stop_of(held) == fractal::BudgetStop::Positions);
  CHECK(stop_of(memory) == fractal::BudgetStop::Memory);
  CHECK(stop_of(SearchBudget::nodes(1000000)) == fractal::BudgetStop::None);
  // The search's counters, one stop at a time, for the generators and for the detector.
  struct Case {
    const char* name;
    std::uint64_t generator_nodes;
    std::size_t generator_stored;
    std::uint64_t detector_nodes;
    std::size_t detector_stored;
    std::size_t ceiling;
    std::array<bool, 3> generator;  // stopped by nodes, positions, memory
    std::array<bool, 3> detector;
  };
  const Case cases[] = {
      {"generators by nodes", 1, 100000, 100000, 100000, 0, {true, false, false}, {false, false, false}},
      {"generators by positions held", 100000, 0, 100000, 100000, 0, {false, true, false}, {false, false, false}},
      {"generators by the ceiling", 100000, 100000, 100000, 100000, 1, {false, false, true}, {false, false, false}},
      {"detector by nodes", 1, 100000, 1, 100000, 0, {true, false, false}, {true, false, false}},
      {"detector by positions held", 1, 100000, 100000, 0, 0, {true, false, false}, {false, true, false}},
      {"detector by the ceiling", 1, 100000, 100000, 100000, 1, {true, false, false}, {false, false, true}},
  };
  for (const Case& k : cases) {
    SearchOptions o = small_options(true);
    o.generator_nodes = k.generator_nodes;
    o.generator_stored = k.generator_stored;
    o.detector_nodes = k.detector_nodes;
    o.detector_stored = k.detector_stored;
    SearchSeams seams;
    seams.memory_ceiling = k.ceiling;
    const Run run = run_search(boot(), s, 2, o, seams);
    const fractal::SearchCounters& c = run.out.counters;
    const std::array<bool, 3> g = {c.generators_stopped_by_nodes > 0, c.generators_stopped_by_positions > 0, c.generators_stopped_by_memory > 0};
    const std::array<bool, 3> d = {c.detector_stopped_by_nodes > 0, c.detector_stopped_by_positions > 0, c.detector_stopped_by_memory > 0};
    if (g != k.generator || d != k.detector) {
      t5d_test::record_failure(__FILE__, __LINE__,
                               std::string(k.name) + ": generators " + std::to_string(c.generators_stopped_by_nodes) + "/" +
                                   std::to_string(c.generators_stopped_by_positions) + "/" + std::to_string(c.generators_stopped_by_memory) +
                                   ", detector " + std::to_string(c.detector_stopped_by_nodes) + "/" +
                                   std::to_string(c.detector_stopped_by_positions) + "/" + std::to_string(c.detector_stopped_by_memory));
    }
    check_spending(run, k.name);
    check_nodes(run.nodes, 0, k.name);
    CHECK(c.generator_nodes_spent > 0);
    CHECK(run.out.estimates.generator_bytes_most > 0);
    // A generator holds a position only with a turn it found.
    CHECK_EQ(c.generator_stored_most > 0, c.turns_pulled > 0);
  }
  // Every counter is named (the counters are 64-bit words alone, so their number is the size).
  CHECK_EQ(fractal::named_counters(fractal::SearchCounters{}).size(), sizeof(fractal::SearchCounters) / sizeof(std::uint64_t));
  // With the default budgets nothing binds on these positions, and what was spent is counted.
  const Run run = run_search(net1(), s, 3, small_options(true));
  CHECK_EQ(run.out.counters.generators_stopped, std::uint64_t{0});
  CHECK_EQ(run.out.counters.detector_calls, std::uint64_t{0});
  check_spending(run, "default budgets");
}

// ==== 6. Honest bounds at every node ===================================================================

TEST(search_honest_bounds_at_every_node) {
  std::size_t nodes = 0;
  std::size_t claims = 0;
  std::size_t skipped = 0;
  for (const Pos& p : positions()) {
    for (int net = 0; net < 2; ++net) {
      for (const bool limit : {false, true}) {
        for (const int depth : depths_of(p)) {
          const Run run = run_search(net_of(net), p.state, depth, small_options(limit));
          nodes += run.nodes.size();
          for (const NodeLog& n : run.nodes) skipped += n.rep.skipped ? 1 : 0;
          claims += check_nodes(run.nodes, net, p.name + ", " + net_name(net) + (limit ? ", limit on" : ", limit off") + ", depth " + std::to_string(depth));
          if (!limit) {
            // With nothing skipped, every node is proven.
            for (const NodeLog& n : run.nodes) {
              if (!n.rep.result.proven) {
                t5d_test::record_failure(__FILE__, __LINE__, p.name + ": an unproven node with the limit off");
                break;
              }
            }
          }
        }
      }
    }
  }
  std::printf("  honest bounds: %zu nodes, %zu proven claims held to the reference, %zu nodes skipped a turn\n", nodes, claims, skipped);
  CHECK(skipped > 0);
}

TEST(search_honest_bounds_at_depth_four_where_windows_are_finite) {
  // Below the root's children a node's window has finite edges at both ends, so its best can land
  // exactly on alpha or on beta: the cases where a bound's direction rests on an equality. Depth 4
  // reaches them; the case requires that it did.
  std::size_t at_alpha = 0;
  std::size_t at_beta = 0;
  std::size_t claims = 0;
  for (const char* v : {"Very Small", "Focused - Just Pawns", "Focused - Just Kings"}) {
    const GameState s = start_of(v);
    for (int net = 0; net < 2; ++net) {
      for (const bool limit : {false, true}) {
        const Run run = run_search(net_of(net), s, 4, small_options(limit));
        const std::string where = std::string(v) + ", depth 4, " + net_name(net) + (limit ? ", limit on" : ", limit off");
        claims += check_nodes(run.nodes, net, where);
        for (const NodeLog& n : run.nodes) {
          if (n.rep.depth == 0 || n.rep.searched == 0) continue;
          at_alpha += n.rep.best == n.rep.alpha ? 1 : 0;
          at_beta += n.rep.best == n.rep.beta ? 1 : 0;
          if (!limit && !n.rep.result.proven) t5d_test::record_failure(__FILE__, __LINE__, where + ": an unproven node with the limit off");
        }
        if (!limit) CHECK_EQ(run.out.result.value, reference(net).value(s, 4, 0));
      }
    }
  }
  std::printf("  honest bounds at depth 4: %zu proven claims held; %zu nodes ended exactly at alpha, %zu at beta\n", claims, at_alpha, at_beta);
  CHECK(at_alpha > 0);
  CHECK(at_beta > 0);
}

namespace {

// The node limit swept over whole searches with the candidate limit on: every node of every partial
// search holds to the rules, and the root's claim to the reference. At most `runs_each` limits a
// search, evenly spaced (all of them when the search is that small).
void sweep_node_limits(std::size_t runs_each, bool both_nets) {
  std::size_t runs = 0;
  struct Case {
    std::string name;
    GameState state;
    int depth;
  };
  const std::vector<Case> cases = {
      {"tempting: no candidate", tempting_no_candidate(), 2},
      {"tempting: mated candidates", tempting_mated_candidates(), 2},
      {"Very Small, start", start_of("Very Small"), 3},
      {"mate in one", mate_in_one(), 2},
  };
  for (std::size_t c = 0; c < cases.size(); ++c) {
    const auto& [name, s, depth] = cases[c];
    for (int net = 0; net < 2; ++net) {
      if (!both_nets && static_cast<std::size_t>(net) != c % 2) continue;
      const std::uint64_t whole = run_search(net_of(net), s, depth, small_options(true)).out.counters.nodes;
      const int want = reference(net).value(s, depth, 0);
      const std::uint64_t stride = std::max<std::uint64_t>(1, whole / runs_each);
      for (std::uint64_t limit = 1; limit <= whole; limit += stride) {
        SearchOptions o = small_options(true);
        o.node_limit = limit;
        const Run run = run_search(net_of(net), s, depth, o);
        ++runs;
        const std::string where = name + ", " + net_name(net) + ", node limit " + std::to_string(limit);
        check_nodes(run.nodes, net, where);
        if (run.out.result.proven && !claim_failure(run.out.result, want).empty()) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": a refuted root claim");
        }
        if (!run.out.turn || !replayed(s, *run.out.turn)) t5d_test::record_failure(__FILE__, __LINE__, where + ": no legal turn");
        CHECK(run.out.counters.nodes <= std::max<std::uint64_t>(limit, 1));
        CHECK_EQ(run.out.stopped, limit < whole);
      }
    }
  }
  std::printf("  honest bounds under node limits: %zu partial searches\n", runs);
}

}  // namespace

TEST(search_honest_bounds_over_node_limits) { sweep_node_limits(40, false); }

TEST(long_search_honest_bounds_over_every_node_limit) { sweep_node_limits(std::numeric_limits<std::size_t>::max(), true); }

// ==== 7. Determinism ===================================================================================

namespace {

bool same(const SearchOutcome& a, const SearchOutcome& b) {
  // Every counter, the generators' bytes by their own estimate among them: on one target the
  // estimate is the same twice.
  return a.result == b.result && a.turn == b.turn && a.line == b.line && a.stopped == b.stopped && a.counters == b.counters;
}

}  // namespace

TEST(search_is_deterministic_twice_and_on_every_kernel_path) {
  std::vector<fractal::Path> paths;
  for (const fractal::Path p : {fractal::Path::Scalar, fractal::Path::Avx2, fractal::Path::Avx512, fractal::Path::Neon}) {
    if (fractal::supported(p)) paths.push_back(p);
  }
  std::size_t compared = 0;
  std::size_t k = 0;
  for (const Pos& p : positions()) {
    if (k++ % 3 != 0) continue;  // every third position, at the deepest depth it is compared at
    const int depth = depths_of(p).back();
    for (const std::optional<std::uint64_t> limit : {std::optional<std::uint64_t>(), std::optional<std::uint64_t>(37)}) {
      SearchOptions o = small_options(true);
      o.node_limit = limit;
      const SearchOutcome first = run_search(net1(), p.state, depth, o).out;
      // Again, on a search object that has run before.
      Search again(net1(), o);
      (void)again.run(p.state, 1);
      const SearchOutcome second = again.run(p.state, depth);
      if (!same(first, second)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": not the same twice");
      for (const fractal::Path path : paths) {
        SearchOptions op = o;
        op.evaluator.path = path;
        const SearchOutcome on_path = run_search(net1(), p.state, depth, op).out;
        if (!same(first, on_path)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": differs on " + fractal::path_name(path));
        ++compared;
      }
    }
  }
  std::printf("  determinism: %zu searches compared across %zu kernel paths\n", compared, paths.size());
}

// ==== 8. in_check and the detector, only where they may be asked ======================================

namespace {

struct CallLog {
  std::vector<GameState> checks;
  std::vector<GameState> detections;
};
CallLog* g_calls = nullptr;

bool logged_in_check(const GameState& s) {
  g_calls->checks.push_back(s);
  return in_check(s);
}
MateResult logged_detect(const GameState& s, Detector d, const SearchBudget& b) {
  g_calls->detections.push_back(s);
  return detect_mate(s, d, b);
}

}  // namespace

TEST(search_asks_in_check_and_the_detector_only_where_it_may) {
  std::size_t checks = 0;
  std::size_t detections = 0;
  std::size_t proofs = 0;
  for (const Pos& p : positions()) {
    for (const std::uint64_t generator_nodes : {std::uint64_t{100000}, std::uint64_t{1}, std::uint64_t{6}}) {
      CallLog calls;
      g_calls = &calls;
      SearchSeams seams;
      seams.in_check = &logged_in_check;
      seams.detect_mate = &logged_detect;
      SearchOptions o = small_options(true);
      o.generator_nodes = generator_nodes;
      const Run run = run_search(boot(), p.state, std::min(2, depths_of(p).back()), o, seams);
      g_calls = nullptr;
      const std::string where = p.name + ", generator nodes " + std::to_string(generator_nodes);
      // in_check: exactly once at each node whose generator was exhausted having yielded no
      // turn, and at each node where the detector's terminated search proved there is none;
      // nowhere else.
      std::vector<const GameState*> no_turn;
      std::vector<const GameState*> stopped_empty;
      for (const NodeLog& n : run.nodes) {
        const bool exhausted_empty = n.rep.end == NodeEnd::Exhausted && n.rep.yielded == 0 && n.rep.depth > 0;
        const bool detector_proof = n.rep.detector && n.rep.verdict;
        if (exhausted_empty || detector_proof) no_turn.push_back(&n.state);
        if (detector_proof) ++proofs;
        if (n.rep.detector) {
          stopped_empty.push_back(&n.state);
          CHECK(n.rep.yielded == 0);
          CHECK(n.rep.end == NodeEnd::Stopped || n.rep.end == NodeEnd::Failed || n.rep.end == NodeEnd::Unfit);
        }
      }
      if (calls.checks.size() != no_turn.size()) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": " + std::to_string(calls.checks.size()) + " calls of in_check for " +
                                                         std::to_string(no_turn.size()) + " nodes proven to have no turn");
      }
      for (const GameState& c : calls.checks) {
        CHECK(std::any_of(no_turn.begin(), no_turn.end(), [&](const GameState* x) { return *x == c; }));
      }
      for (const GameState& c : calls.detections) {
        CHECK(std::any_of(stopped_empty.begin(), stopped_empty.end(), [&](const GameState* x) { return *x == c; }));
      }
      CHECK(calls.detections.size() >= stopped_empty.size());
      CHECK_EQ(calls.detections.size(), static_cast<std::size_t>(run.out.counters.detector_calls));
      CHECK_EQ(calls.checks.size(), static_cast<std::size_t>(run.out.counters.checks_asked));
      checks += calls.checks.size();
      detections += calls.detections.size();
    }
  }
  std::printf("  rules calls: in_check %zu times, the detector %zu times (%zu of its terminated proofs of no turn), each where it may be\n",
              checks, detections, proofs);
  CHECK(checks > 0);
  CHECK(detections > 0);
  CHECK(proofs > 0);  // the case reaches the detector's proofs, where in_check is asked too
}

namespace {

// A detector that says its search terminated with no legal turn, with the split given here.
Outcome g_fake_verdict = Outcome::Checkmate;
MateResult terminated_detector(const GameState&, Detector, const SearchBudget&) {
  MateResult r;
  r.verdict = g_fake_verdict;
  r.in_check = g_fake_verdict == Outcome::Checkmate;
  r.stats.exhaustive = true;
  return r;
}
std::size_t g_checks_asked = 0;
bool never_in_check(const GameState&) {
  ++g_checks_asked;
  return false;
}
bool always_in_check(const GameState&) {
  ++g_checks_asked;
  return true;
}

}  // namespace

TEST(search_the_detectors_proof_of_no_turn_takes_its_check_status_from_in_check) {
  // A generator stopped before its first turn sends the root to the detector; the detector (a
  // stand-in) says its search terminated with no legal turn. The verdict's check status is
  // in_check's (spec 6.3: the generator's exhaustion, then in_check), never the detector's own
  // split: a terminated "checkmate" with in_check answering no is a stalemate, 0; a terminated
  // "stalemate" with in_check answering yes is mated.
  const GameState s = start_of("Very Small");
  REQUIRE(stops_before_a_turn(s));
  SearchOptions o = small_options(true);
  o.generator_nodes = 1;
  struct Case {
    Outcome said;
    bool (*check)(const GameState&);
    fractal::Value want;
  };
  for (const Case& k : {Case{Outcome::Checkmate, &never_in_check, 0}, Case{Outcome::Stalemate, &always_in_check, fractal::mated_at(0)},
                        Case{Outcome::Checkmate, &always_in_check, fractal::mated_at(0)}, Case{Outcome::Stalemate, &never_in_check, 0}}) {
    g_fake_verdict = k.said;
    g_checks_asked = 0;
    SearchSeams seams;
    seams.detect_mate = &terminated_detector;
    seams.in_check = k.check;
    const Run run = run_search(boot(), s, 2, o, seams);
    CHECK_EQ(run.out.result.value, k.want);
    CHECK(run.out.result.bound == Bound::Exact);
    CHECK(run.out.result.proven);
    CHECK(!run.out.turn.has_value());
    CHECK_EQ(g_checks_asked, std::size_t{1});
    CHECK_EQ(run.out.counters.checks_asked, std::uint64_t{1});
    CHECK_EQ(run.out.counters.detector_proofs, std::uint64_t{1});
    CHECK_EQ(run.out.counters.mates, std::uint64_t{k.want == 0 ? 0u : 1u});
    CHECK_EQ(run.out.counters.stalemates, std::uint64_t{k.want == 0 ? 1u : 0u});
  }
}

// ==== 9. Pins ===========================================================================================

TEST(search_pins_value_line_and_nodes_at_depth_three) {
  // Recorded from this implementation on 4 December 2026 (not from any other): the search with
  // its default options but a cache of 256 entries, test net 1, depth 3, the limit on.
  struct Pin {
    const char* name;
    int value;
    const char* line;
    std::uint64_t nodes;
  };
  const Pin pins[] = {
      {"Very Small, start", 989, "(0T1)Pb2(0T1)c3 / (0T1)Na4(0T1)c3 / (0T2)Bc1(0T2)b2", 180},
      {"Small, start", 1062, "(0T1)Pb2(0T1)b3 / (0T1)Pc4(0T1)b3 / (0T2)Bc1(0T2)b2", 263},
      {"Focused - Just Pawns, start", 662, "(0T1)Ka1(0T1)a2 / (0T1)Pc5(0T1)c4 / (0T2)Pe1(0T2)e2", 466},
      {"Focused - Just Brawns, seed 511, turn 2", 747, "(0T2)Ka1(0T2)b1 / (0T2)Ke5(0T2)e4 / (0T3)Wb2(0T2)b3", 3041},
      {"mate in one", 32255, "(0T1)Qb1(0T1)b7", 1062},
      {"tempting: no candidate", 748, "(0T1)Qf3(0T1)h5 / (+1T2)Kb4(0T1)c3 / (0T2)Qh5(0T2)f3", 1396},
  };
  for (const Pin& pin : pins) {
    const Pos* p = nullptr;
    for (const Pos& q : positions()) {
      if (q.name == pin.name) p = &q;
    }
    REQUIRE(p != nullptr);
    const SearchOutcome out = run_search(net1(), p->state, 3, small_options(true)).out;
    const std::string line = line_text(out.line, p->state.multiverse().even());
    std::printf("  pin: %s: value %d, nodes %llu, line %s\n", pin.name, out.result.value, static_cast<unsigned long long>(out.counters.nodes),
                line.c_str());
    CHECK_EQ(out.result.value, pin.value);
    CHECK_EQ(line, std::string(pin.line));
    CHECK_EQ(out.counters.nodes, pin.nodes);
  }
}

// tests/test_search_quiescence.cpp - the tests of quiescence (include/fractal/search.hpp, "The
// quiescence scorer" and "The exchange test"; include/fractal/evaluator.hpp, "The facts of the
// last evaluation"; include/fractal/tt.hpp, "Who may share a table"; docs/SPEC.md 5.3, 6.2;
// NA5).
//
// New code, written for Fractal from the spec's text, the rulebook and the design of G1c's third
// piece. It reads the copied engine through its public headers and the search's shared test header
// (tests/search_reference.hpp: the positions, and the reference's own reading of a capture turn,
// made on the moves of each turn); it implements no rule, and takes no position or test from any
// other implementation or engine. It starts no thread.
//
// THE POSITIONS built here (White to move; boards of 8 x 8, half-turn 2 unless said):
//  - a hanging piece: White's king a1 and queen d1, Black's king h8 and knight d5 (Qxd5 takes an
//    undefended knight);
//  - a defended piece: White's king a1, pawn c4 and queen d1, Black's king h8, knight d5 and pawn
//    e6 (cxd5 takes a defended knight with a cheaper piece and qualifies; Qxd5 takes it with a
//    dearer one and is refused);
//  - en passant: White's king a1 and pawn e5, Black's king h8 and pawns d5 and c6, the en-passant
//    square d6 (exd6 takes the pawn on d5, which c6 defends; d6 is defended by nothing);
//  - a capture that branches: timeline 0 at half-turns 0, 1 and 2, White's rook a3 and king h1 on
//    the head, Black's pawn a3 on the board at half-turn 0 (the rook's jump back takes it on a
//    history board);
//  - promotions: White's king a1 and pawn b7, Black's king h8, rook a8 and knight d5, White's rook
//    d1, under the four promotion pieces (queen, rook, bishop, knight): b8 and bxa8 each promote
//    four ways, beside a capture elsewhere; and the same without the rook a8, the knight d5 and
//    White's rook (a promotion and no capture);
//  - two mandatory boards (shapes i and ii): timeline 0 (White's king h1 and rooks a1 and d1,
//    Black's king h8 and knight d5) and -1, Black's first branch, at half-turn 2 too (White's knight b1, Black's
//    knight a1 and pawn h7): Rxd5 beside the knight's designated move; the rook's jump onto -1 that
//    takes the knight on a1, and its J6 twin after -1's designated move;
//  - two mandatory boards and an optional one (shape iii): timeline 0 at half-turns 0 to 2
//    (White's rook a1 and king h1 on the head; Black's knight a1 at half-turn 0), -1 at half-turn
//    2 (White's knight b1, Black's pawn h7), and +1, White's first branch, at half-turns 3 and 4
//    (White's pawn h3, Black's pawn a6): the rook's capture back in time rewinds the present, so
//    that -1 may be left;
//  - wide_position's random boards of several mandatory and optional boards, the tiny multiverses
//    of positions(), and the turn starts of the seeded games of tests/relation_games.hpp (every
//    third, for the bands).
//
// The cases, each isolated (numbers are the design's section 7):
//  - the options: their defaults, plain() with quiescence off, the values refused (7.11);
//  - the tag: a table bound under one value of each quiescence option refuses a search with
//    another (section 4);
//  - 12. the evaluator's facts equal fractal::relation_facts on the same state, under each scope,
//    on a hit and on a miss;
//  - 3. the scorer: every option of every playable board in the band the design gives it, its
//    score exact; the designated move the first quiet move of its board; a J6 twin of a jump in
//    the band the jump's kind gives it (a designated jump's twin in the optional band); the sums
//    read back exactly; the capture turns the generator yields, cap off, exactly the turns the
//    reference's own test accepts (as sets of successor keys); shapes (i) to (iii); one promotion
//    kind in the band;
//  - 4. the exchange test on built positions, against the reference's: undefended, defended and
//    dearer, defended and cheaper (refused), en passant, a capture that branches, scopes ATTACKS
//    ALONE and NONE, the switch off.
//
// PART 2, the q-node (search.hpp, "The horizon"), held to tests/search_reference.hpp's QReference,
// plain minimax with Q at its horizon, by check_q_nodes on every node report (the proof rules, the
// q-node's own rules, "no flag, no check", and every proven claim against the reference). More
// positions: a capture only on an optional board, and the FUNNELS - a root of Black's whose only
// legal turn is a6-a5 (Black's king h8 boxed in by White's rook g1 and bishop d3), so that a search
// of depth 1 reaches one q-root of White's with the full window: more than eight capture turns; a
// promotion and three captures; eight evasions; exactly four; a capture that mates; a quiet mate.
//  - 1. NM15: (a) the candidate limit and the evasion cap off, quiescence 0, 2 and 4, the capture cap
//    0 and 8: the root equals the reference, exact and proven, no deeper cut (depth 1; depth 2 and
//    the bootstrap net in a long_ case); (b) every default on: every proven claim true (depth 1;
//    depth 2 in a long_ case); (c) quiescence off: the old reference, and the other options inert;
//  - 2. mates through quiescence: a mate in one at depth 1 (the mated q-root's verdict stored); a
//    capture that mates (exchange test off; on, refused); a quiet mate Q does not see at depth 1;
//    no loss from a capped evasion node, the guard going past the cap while mated;
//  - 5. no capture, no generator, from the facts and under scope NONE from the moves;
//  - 6. check status: spared only where the flag covers check, asked everywhere else, the counters
//    and the calls of in_check adding up;
//  - 7. the caps; 8. the table at the horizon (stores, planted deeper, stalemate, mated and NONE
//    entries); 9. the depth bound; 10. determinism and a sweep of node limits; 11. the switches.
// THE REVIEWS' CASES (docs/gates/G1c-quiescence.md, "The reviews"): the budget rule at q-nodes
// (generators starved, the detector starved, every third generator throwing); the detector at a q-node
// in check, its witness and its verdict; the counters against the reports and named once each, and the
// exchange refusals on a built position; take's lower support from a later equal turn; NE4 with
// quiescence on (a cleared table, every kernel path); and pins with quiescence on. check_q_nodes holds
// too that no node cut short stores, and that a depth-0 store holds the turn that decided its result.
// THE SAMPLE UNDER A SANITISER (sampled, below; docs/gates/G1c-quiescence.md, "The suite under the
// sanitisers", ruling 41): NM15 (a), (b) and (c), the scorer's capture turns, the check status, the
// capped evasion nodes, the table's stores, determinism and the node-limit sweep, the switches, the
// budget rule and NE4 go through one helper, which in a build under CMake's FRACTAL_SANITIZE takes
// every kSanitiserStride-th position of a long list, from the first, and the few positions named by
// index beside the call (each for a kind of node the stride would miss); every kSanitiserLimitStride-th
// of the determinism sweep's node limits, on all six of its positions; and every kSanitiserNe4Stride-th
// of NE4's ten positions. Every other build takes everything. Every assertion that a kind of node was
// reached holds in every build; a floor on the sample's size is the Release figure where everything is
// taken and a stated one for the sample. Each such sweep prints "n of m positions (a sanitiser
// build)" or "n of m node limits (a sanitiser build)". THE FULL SAMPLE in a sanitiser build: run with
// the environment variable FRACTAL_FULL_SAMPLE=1, which only a sanitiser build reads; everything is
// then taken, the Release floors are held, and each sweep prints "m of m ... (a sanitiser build, the
// full sample)". Every build has the same cases.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "fractal/evaluator.hpp"
#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "relation_games.hpp"
#include "search_reference.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/rules.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"
#include "../tools/bench/searchcheck_rules.hpp"

using namespace fractal_search_test;
using fractal::BandLayout;
using fractal::DefendedSquares;
using fractal::OptionScorer;
using fractal::OrderingValues;
using fractal::RelationFact;
using fractal::RelationScope;
using fractal::SquareAt;
using fractal::TableTag;
using fractal::TranspositionTable;
using fractal_test::sq;

namespace {

// ---- the positions -------------------------------------------------------------------------------

constexpr const char* kHanging = "a hanging piece";
constexpr const char* kDefended = "a defended piece";
constexpr const char* kEnPassant = "en passant";
constexpr const char* kBranching = "a capture that branches";
constexpr const char* kPromotions = "promotions beside a capture";
constexpr const char* kPromotionAlone = "a promotion and no capture";
constexpr const char* kTwoMandatory = "two mandatory boards";
constexpr const char* kRewind = "two mandatory boards and an optional one";

t5d::RuleOptions four_promotions() {
  t5d::RuleOptions r;
  r.promotions = PromotionSet::of({PieceKind::Queen, PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight});
  return r;
}

GameState two_mandatory() {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2,
                              {board_of({{"h1", pc(PieceKind::King, W)}, {"a1", pc(PieceKind::Rook, W)}, {"d1", pc(PieceKind::Rook, W)},
                                         {"h8", pc(PieceKind::King, B)}, {"d5", pc(PieceKind::Knight, B)}})},
                              std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 2, {board_of({{"b1", pc(PieceKind::Knight, W)}, {"a1", pc(PieceKind::Knight, B)}, {"h7", pc(PieceKind::Pawn, B)}})},
                              B, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

GameState rewind_position() {
  Multiverse mv(BoardSize{}, false);
  const auto kings = [](std::initializer_list<std::pair<const char*, Piece>> extra) {
    std::vector<std::pair<const char*, Piece>> all = {{"h1", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}};
    all.insert(all.end(), extra.begin(), extra.end());
    BoardBuilder b(BoardSize{});
    for (const auto& [square, piece] : all) b.put(sq(square), piece);
    return b.publish();
  };
  mv.add_timeline(NewTimeline{0, 0,
                              {kings({{"a1", pc(PieceKind::Knight, B)}, {"b2", pc(PieceKind::Rook, W)}}),
                               kings({{"b2", pc(PieceKind::Rook, W)}}), kings({{"a1", pc(PieceKind::Rook, W)}})},
                              std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 2, {board_of({{"b1", pc(PieceKind::Knight, W)}, {"h7", pc(PieceKind::Pawn, B)}})}, B, 1, std::nullopt});
  mv.add_timeline(NewTimeline{1, 3,
                              {board_of({{"h3", pc(PieceKind::Pawn, W)}, {"a6", pc(PieceKind::Pawn, B)}}),
                               board_of({{"h3", pc(PieceKind::Pawn, W)}, {"a6", pc(PieceKind::Pawn, B)}})},
                              W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

const std::vector<Pos>& built() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out;
    out.push_back({kHanging, fractal_test::single_line(2, {board_of({{"a1", pc(PieceKind::King, W)},
                                                                      {"d1", pc(PieceKind::Queen, W)},
                                                                      {"h8", pc(PieceKind::King, B)},
                                                                      {"d5", pc(PieceKind::Knight, B)}})})});
    out.push_back({kDefended, fractal_test::single_line(2, {board_of({{"a1", pc(PieceKind::King, W)},
                                                                       {"c4", pc(PieceKind::Pawn, W)},
                                                                       {"d1", pc(PieceKind::Queen, W)},
                                                                       {"h8", pc(PieceKind::King, B)},
                                                                       {"d5", pc(PieceKind::Knight, B)},
                                                                       {"e6", pc(PieceKind::Pawn, B)}})})});
    out.push_back({kEnPassant, fractal_test::single_line(2, {board_of({{"a1", pc(PieceKind::King, W)},
                                                                        {"e5", pc(PieceKind::Pawn, W)},
                                                                        {"h8", pc(PieceKind::King, B)},
                                                                        {"d5", pc(PieceKind::Pawn, B)},
                                                                        {"c6", pc(PieceKind::Pawn, B)}},
                                                                       "d6")})});
    {
      const auto head = [](bool rook_home) {
        if (rook_home) return board_of({{"a3", pc(PieceKind::Rook, W)}, {"h1", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}});
        return board_of({{"b2", pc(PieceKind::Rook, W)}, {"h1", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}});
      };
      out.push_back({kBranching, fractal_test::single_line(0, {board_of({{"a3", pc(PieceKind::Pawn, B)},
                                                                         {"b2", pc(PieceKind::Rook, W)},
                                                                         {"h1", pc(PieceKind::King, W)},
                                                                         {"h8", pc(PieceKind::King, B)}}),
                                                                head(false), head(true)})});
    }
    out.push_back({kPromotions, fractal_test::single_line(2,
                                                          {board_of({{"a1", pc(PieceKind::King, W)},
                                                                     {"b7", pc(PieceKind::Pawn, W)},
                                                                     {"d1", pc(PieceKind::Rook, W)},
                                                                     {"h8", pc(PieceKind::King, B)},
                                                                     {"a8", pc(PieceKind::Rook, B)},
                                                                     {"d5", pc(PieceKind::Knight, B)}})},
                                                          four_promotions())});
    out.push_back({kPromotionAlone, fractal_test::single_line(2,
                                                              {board_of({{"a1", pc(PieceKind::King, W)},
                                                                         {"b7", pc(PieceKind::Pawn, W)},
                                                                         {"h8", pc(PieceKind::King, B)}})},
                                                              four_promotions())});
    out.push_back({kTwoMandatory, two_mandatory()});
    out.push_back({kRewind, rewind_position()});
    return out;
  }();
  return all;
}

const GameState& built_named(const char* name) {
  for (const Pos& p : built()) {
    if (p.name == name) return p.state;
  }
  throw std::logic_error(std::string("no built position named ") + name);
}

// Every position of the bands' case: the built ones, the tiny multiverses, wide boards, and every
// third turn start of the seeded games.
const std::vector<Pos>& band_positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out = built();
    for (const Pos& p : positions()) out.push_back(p);
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
      out.push_back({"wide " + std::to_string(seed), wide_position(1 + static_cast<int>(seed % 3), static_cast<int>(seed % 4), 7000 + seed)});
    }
    for (const fractal_test::Played& g : fractal_test::games()) {
      for (std::size_t t = 0; t < g.turn_starts.size(); t += 3) {
        if (g.turn_starts[t].obligations_met()) continue;
        out.push_back({g.name + ", turn start " + std::to_string(t), g.turn_starts[t]});
      }
    }
    return out;
  }();
  return all;
}

// The generator's cases: the built positions, the tiny multiverses, small wide boards.
const std::vector<Pos>& generator_positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out = built();
    for (const Pos& p : positions()) out.push_back(p);
    for (std::uint64_t seed = 1; seed <= 8; ++seed) {
      out.push_back({"wide " + std::to_string(seed), wide_position(1 + static_cast<int>(seed % 2), static_cast<int>(seed % 2), 7100 + seed)});
    }
    return out;
  }();
  return all;
}

// ---- the quiescence scorer as a q-node will make it ----------------------------------------------

struct Made {
  MoveList moves;
  std::vector<RelationFact> facts;
  std::unique_ptr<OptionScorer> scorer;
};

std::unique_ptr<Made> make_scorer(const GameState& s, const OrderingValues& ov, bool exchange_test = true,
                                  RelationScope scope = RelationScope::AttacksAndDefences) {
  auto made = std::make_unique<Made>();
  generate_moves(s, made->moves);
  made->facts = ref_facts(s, scope);
  const Colour opponent = s.to_move() == W ? B : W;
  made->scorer = std::make_unique<OptionScorer>(s, ov, std::span<const Move>(made->moves),
                                                fractal::defended_squares(made->facts, opponent, scope), exchange_test);
  return made;
}

const OrderingValues& ordering_of(int net) {
  static const OrderingValues v0 = fractal::ordering_values(boot());
  static const OrderingValues v1 = fractal::ordering_values(net1());
  return net == 0 ? v0 : v1;
}

int value_of(const OrderingValues& ov, PieceKind k) { return ov.value[static_cast<std::size_t>(index_of(k))]; }

// The net whose ordering values rank pawn < knight < queen and pawn < rook, as the built positions
// assume (the bootstrap net's: pawn 100, knight 400, bishop 450, rook 350, queen 1,200).
int ordered_net() {
  for (int net = 0; net < 2; ++net) {
    const OrderingValues& ov = ordering_of(net);
    if (value_of(ov, PieceKind::Pawn) < value_of(ov, PieceKind::Knight) && value_of(ov, PieceKind::Knight) < value_of(ov, PieceKind::Queen) &&
        value_of(ov, PieceKind::Pawn) < value_of(ov, PieceKind::Rook) && value_of(ov, PieceKind::Rook) < value_of(ov, PieceKind::Queen)) {
      return net;
    }
  }
  return -1;
}

std::optional<Move> find_move(const MoveList& moves, const char* from, const char* to, bool promotes = false,
                              PieceKind kind = PieceKind::Queen) {
  for (const Move& m : moves) {
    if (m.physical() && m.from_square == sq(from) && m.to_square == sq(to) && m.promotes() == promotes && (!promotes || m.promotion == kind)) {
      return m;
    }
  }
  return std::nullopt;
}

// ---- the sample under a sanitiser ------------------------------------------------------------------
//
// Two delegates' decisions, for the owner to confirm (docs/gates/G1c-quiescence.md, "The suite under the
// sanitisers", ruling 41). In a build under CMake's FRACTAL_SANITIZE (address, undefined or thread:
// CMakeLists.txt defines FRACTAL_SANITIZED there) the sweeps of this suite take a sample, and every
// other build takes everything:
//  - the sweeps over the long lists of positions take every kSanitiserStride-th position from the
//    first, and the positions named by index beside the call;
//  - the determinism sweep takes all six of its positions and both unlimited searches of each in
//    every build, and in a sanitiser build every kSanitiserLimitStride-th of the node limits the other
//    builds take, from the first;
//  - NE4 (the case on every kernel path) takes every kSanitiserNe4Stride-th of its ten positions,
//    from the first, each under its four settings on every path.
// Every case of the suite runs in every build; only these sweeps thin, and only through sampled(), so
// that a search for its name lists them all. What the sample keeps:
//  - every assertion that a kind of node was reached (a mated q-node, a check spared, a cap reached, a
//    proven root claim under a node limit and the like) holds in every build, the sample's included: a
//    position the stride would miss a kind on is added to the sample by its index, with that kind
//    named in a comment beside it;
//  - a floor on the sample's size is floor_of(the Release figure, the sample's): the Release figure
//    wherever everything is taken, and a stated number for the sample, measured and set a little below
//    what the sample gives;
//  - each thinned sweep prints "n of m positions (a sanitiser build)" or "n of m node limits (a
//    sanitiser build)", and the extras it took.
// THE FULL SAMPLE: in a sanitiser build the environment variable FRACTAL_FULL_SAMPLE=1 makes every
// sweep take every position and every node limit, and hold the Release floors ("m of m ... (a
// sanitiser build, the full sample)"). It can only enlarge the sample. It is read inside the #if below
// and nowhere else, so a build without FRACTAL_SANITIZED never reads it; such a build takes everything,
// and a sweep that thinned there would fail its case (sampled). The suite's own case
// quiescence_the_sanitiser_sample_by_index_stride_and_extras holds sample_indices() to hand-written
// indices in every build, prints the three constants and the build's kind in one line, and holds this
// file to naming the definition, and reading the environment, only in this block.
#if defined(FRACTAL_SANITIZED)
constexpr bool kSanitiserBuild = true;
bool full_sample_asked() {
  const char* v = std::getenv("FRACTAL_FULL_SAMPLE");
  return v != nullptr && std::strcmp(v, "1") == 0;
}
#else
constexpr bool kSanitiserBuild = false;
#endif
// The sample's size. The seventh delegate's condition 9 gives three settings for the last two (one node
// limit in 4, 6 or 8; NE4's positions 0, 2, 4, 6, 8, or 0, 3, 6, 9, or 0, 4, 8): this is setting 2, the
// first whose pre-estimate put the scalar-path job at or under 2,400 s (docs/gates/G1c-quiescence.md).
constexpr std::size_t kSanitiserStride = 16;      // the long lists of positions
constexpr std::size_t kSanitiserLimitStride = 6;  // the determinism sweep's node limits
constexpr std::size_t kSanitiserNe4Stride = 3;    // NE4's ten positions

// Whether this run's sweeps take everything: always in a build without FRACTAL_SANITIZED; in a
// sanitiser build, only under FRACTAL_FULL_SAMPLE=1.
bool every_position() {
#if defined(FRACTAL_SANITIZED)
  static const bool full = full_sample_asked();
  return full;
#else
  return true;
#endif
}

// The indices of a list of `length` a sweep takes, in increasing order, each once: every one when
// `full`; else every `stride`-th from the first (0, stride, 2 x stride, ...) and the `extras`. Pure.
// Throws std::invalid_argument for a stride of 0, and for extras out of the list or not in strictly
// increasing order.
std::vector<std::size_t> sample_indices(std::size_t length, std::size_t stride, std::span<const std::size_t> extras, bool full) {
  if (stride == 0) throw std::invalid_argument("sample_indices: a stride of 0");
  for (std::size_t k = 0; k < extras.size(); ++k) {
    if (extras[k] >= length) throw std::invalid_argument("sample_indices: an extra index past the list's end");
    if (k > 0 && extras[k] <= extras[k - 1]) throw std::invalid_argument("sample_indices: extras not in strictly increasing order");
  }
  std::vector<std::size_t> out;
  for (std::size_t i = 0; i < length; ++i) {
    if (full || i % stride == 0 || std::find(extras.begin(), extras.end(), i) != extras.end()) out.push_back(i);
  }
  return out;
}

// A floor on what a sweep counted: `every` where everything is taken, `sample` where a sample is.
std::size_t floor_of(std::size_t every, std::size_t sample) { return every_position() ? every : sample; }

// The elements of `all` a sweep takes in this build at `stride` (sample_indices, above), printed in a
// sanitiser build as "n of m <unit>". The extras are validated in every build and take part only in a
// sanitiser build's sample. A build without the definition that thins fails the case.
template <class T, class Name>
std::vector<T> sampled_by(const std::vector<T>& all, std::size_t stride, const char* what, const char* unit, std::initializer_list<std::size_t> extras,
                          Name name_of) {
  const std::span<const std::size_t> extra_list(extras.begin(), extras.size());
  const std::vector<std::size_t> picked = sample_indices(all.size(), stride, extra_list, every_position());
  std::vector<T> out;
  for (const std::size_t i : picked) out.push_back(all[i]);
  if (kSanitiserBuild) {
    std::printf("  %s: %zu of %zu %s (a sanitiser build%s)\n", what, out.size(), all.size(), unit, every_position() ? ", the full sample" : "");
    if (!every_position()) {
      for (const std::size_t e : extras) {
        if (e % stride != 0) std::printf("    and by its index %zu: %s\n", e, name_of(all[e]).c_str());
      }
    }
  }
  if (!kSanitiserBuild && out.size() != all.size()) {
    t5d_test::record_failure(__FILE__, __LINE__, what + std::string(": a sample thinned outside a sanitiser build"));
  }
  return out;
}

// The positions of a sweep over a list, at `stride` (kSanitiserStride unless the case says).
std::vector<Pos> sampled(const std::vector<Pos>& all, const char* what, std::initializer_list<std::size_t> extras = {},
                         std::size_t stride = kSanitiserStride) {
  return sampled_by(all, stride, what, "positions", extras, [](const Pos& p) { return p.name; });
}

// The node limits of the determinism sweep, at kSanitiserLimitStride.
std::vector<std::uint64_t> sampled(const std::vector<std::uint64_t>& limits, const char* what, std::initializer_list<std::size_t> extras = {}) {
  return sampled_by(limits, kSanitiserLimitStride, what, "node limits", extras, [](std::uint64_t n) { return std::to_string(n); });
}

// ---- the end of the sample's helper: the only lines of this file that name the definition -------------

}  // namespace

// ==== The sample under a sanitiser ======================================================================

TEST(quiescence_the_sanitiser_sample_by_index_stride_and_extras) {
  // sample_indices() against indices written by hand, in every build: the stride from the first
  // element, the last index taken when it falls on the stride, the extras once each and in order,
  // and every index when full.
  using Indices = std::vector<std::size_t>;
  const auto take = [](std::size_t length, std::size_t stride, std::initializer_list<std::size_t> extras, bool full) {
    return sample_indices(length, stride, std::span<const std::size_t>(extras.begin(), extras.size()), full);
  };
  CHECK(take(0, 10, {}, false) == Indices{});
  CHECK(take(1, 10, {}, false) == (Indices{0}));
  CHECK(take(10, 10, {}, false) == (Indices{0}));
  CHECK(take(11, 10, {}, false) == (Indices{0, 10}));
  CHECK(take(21, 10, {}, false) == (Indices{0, 10, 20}));
  CHECK(take(97, 10, {}, false) == (Indices{0, 10, 20, 30, 40, 50, 60, 70, 80, 90}));
  CHECK(take(97, 16, {}, false) == (Indices{0, 16, 32, 48, 64, 80, 96}));
  CHECK(take(97, 32, {}, false) == (Indices{0, 32, 64, 96}));
  CHECK(take(82, 32, {}, false) == (Indices{0, 32, 64}));
  CHECK(take(5, 1, {}, false) == (Indices{0, 1, 2, 3, 4}));
  CHECK(take(25, 10, {3, 10, 24}, false) == (Indices{0, 3, 10, 20, 24}));
  CHECK(take(97, 32, {5, 40, 70, 96}, false) == (Indices{0, 5, 32, 40, 64, 70, 96}));
  CHECK(take(6, 10, {}, true) == (Indices{0, 1, 2, 3, 4, 5}));
  CHECK(take(6, 4, {2, 5}, true) == (Indices{0, 1, 2, 3, 4, 5}));
  // The short lists: NE4's ten positions at strides 2, 3 and 4 (at least 3 of them), and a determinism
  // position's node limits at every 4th, 6th and 8th, the last limit taken when it falls on the stride.
  CHECK(take(10, 2, {}, false) == (Indices{0, 2, 4, 6, 8}));
  CHECK(take(10, 3, {}, false) == (Indices{0, 3, 6, 9}));
  CHECK(take(10, 4, {}, false) == (Indices{0, 4, 8}));
  CHECK(take(41, 4, {}, false) == (Indices{0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40}));
  CHECK(take(41, 6, {}, false) == (Indices{0, 6, 12, 18, 24, 30, 36}));
  CHECK(take(41, 8, {}, false) == (Indices{0, 8, 16, 24, 32, 40}));
  CHECK(take(3, 4, {}, false) == (Indices{0}));
  // Refused: a stride of 0, an extra past the end (full or not), extras out of order or repeated.
  CHECK_THROWS_AS(take(5, 0, {}, false), std::invalid_argument);
  CHECK_THROWS_AS(take(5, 2, {5}, false), std::invalid_argument);
  CHECK_THROWS_AS(take(5, 2, {7}, true), std::invalid_argument);
  CHECK_THROWS_AS(take(5, 2, {3, 1}, false), std::invalid_argument);
  CHECK_THROWS_AS(take(5, 2, {3, 3}, false), std::invalid_argument);

  // The build's wrapper: every position outside a sanitiser build; in one, sample_indices at
  // kSanitiserStride with the extras, or every position under FRACTAL_FULL_SAMPLE=1.
  std::vector<Pos> list;
  for (std::size_t i = 0; i < 35; ++i) list.push_back({"position " + std::to_string(i), built().front().state});
  const std::vector<Pos> got = sampled(list, "the helper's own list", {3, 34});
  const std::array<std::size_t, 2> extras{3, 34};
  const Indices want = sample_indices(list.size(), kSanitiserStride, extras, every_position());
  REQUIRE_EQ(got.size(), want.size());
  for (std::size_t k = 0; k < want.size(); ++k) CHECK_EQ(got[k].name, list[want[k]].name);
  if (!kSanitiserBuild) {
    CHECK(every_position());
    CHECK_EQ(got.size(), list.size());
  }
  CHECK_EQ(floor_of(7, 3), every_position() ? std::size_t{7} : std::size_t{3});

  // The sample's size is two delegates' decisions, not a setting to tune: the long lists' stride at
  // most 16 (the seventh delegate's condition 7), NE4 at least 3 of its 10 positions and the node
  // limits one in 6 at most (its conditions 8 and 9, setting 2).
  CHECK(kSanitiserStride <= 16);
  CHECK(kSanitiserNe4Stride <= 3);
  CHECK(kSanitiserLimitStride <= 6);

  // This file's source, read here (the verifier's findings 3 and 6). It names the sanitiser's
  // definition, and reads the build's kind or whether this run takes everything, only in two places:
  // the helper's block and this case. It reads the environment exactly once, between the block's
  // "#if defined" and its "#else". Any other place that reads them must be added here on purpose.
  std::ifstream source(__FILE__);
  REQUIRE(source.good());
  const std::string definition = std::string("FRACTAL_") + "SANITIZED";
  const std::string environment = std::string("get") + "env";
  const std::string kind = std::string("kSanitiser") + "Build";
  const std::string taking = std::string("every_") + "position()";
  const std::string begins = "// ---- the sample under a sanitiser ---";
  const std::string ends = "// ---- the end of the sample's helper";
  const std::string case_begins = std::string("TEST(quiescence_the_sanitiser_") + "sample_by_index_stride_and_extras)";
  const std::string case_ends = "// ==== The options and the tag";
  std::size_t line_number = 0;
  std::size_t opened = 0;
  std::size_t closed = 0;
  std::size_t case_opened = 0;
  std::size_t case_closed = 0;
  std::size_t inside = 0;
  std::size_t reads = 0;
  bool in_block = false;
  bool in_case = false;
  int in_if = 0;  // 0: before the block's #if; 1: between its #if and #else; 2: after
  for (std::string line; std::getline(source, line);) {
    ++line_number;
    if (line.rfind(begins, 0) == 0) {
      in_block = true;
      ++opened;
    } else if (line.rfind(ends, 0) == 0) {
      in_block = false;
      ++closed;
    } else if (line.rfind(case_begins, 0) == 0) {
      in_case = true;
      ++case_opened;
    } else if (line.rfind(case_ends, 0) == 0) {
      in_case = false;
      ++case_closed;
    }
    if (in_block && in_if == 0 && line == "#if defined(" + definition + ")") in_if = 1;
    if (in_block && in_if == 1 && line == "#else") in_if = 2;
    if (line.find(environment) != std::string::npos) {
      ++reads;
      if (!(in_block && in_if == 1)) {
        t5d_test::record_failure(__FILE__, __LINE__, "line " + std::to_string(line_number) + " reads the environment outside the block's #if");
      }
    }
    const bool names = line.find(definition) != std::string::npos || line.find(kind) != std::string::npos ||
                       line.find(taking) != std::string::npos;
    if (!names && line.find(environment) == std::string::npos) continue;
    if (in_block || in_case) {
      ++inside;
    } else {
      t5d_test::record_failure(__FILE__, __LINE__,
                               "line " + std::to_string(line_number) +
                                   " names the sanitiser's definition, the build's kind or every_position() outside the helper and its case");
    }
  }
  CHECK_EQ(opened, std::size_t{1});
  CHECK_EQ(closed, std::size_t{1});
  // The case's own markers, met once each like the block's: a heading renamed or reworded would
  // otherwise let the allowed region run to the end of the file (the third verification's finding 1).
  CHECK_EQ(case_opened, std::size_t{1});
  CHECK_EQ(case_closed, std::size_t{1});
  CHECK_EQ(reads, std::size_t{1});
  // The allowed lines, counted: a new use in the helper or this case is added here on purpose.
  CHECK_EQ(inside, std::size_t{23});
  const char* build = !kSanitiserBuild ? "every position: not a sanitiser build"
                      : every_position() ? "a sanitiser build, the full sample"
                                         : "a sanitiser build";
  // The node limits' wrapper, the same way.
  const std::vector<std::uint64_t> limits{1, 5, 9, 13, 17, 21, 25, 29, 33};
  const std::vector<std::uint64_t> took = sampled(limits, "the helper's own limits");
  const Indices want_limits = sample_indices(limits.size(), kSanitiserLimitStride, {}, every_position());
  REQUIRE_EQ(took.size(), want_limits.size());
  for (std::size_t k = 0; k < want_limits.size(); ++k) CHECK_EQ(took[k], limits[want_limits[k]]);
  std::printf("  sample_indices held to 26 hand-written cases; the wrapper took %zu of %zu positions and %zu of %zu node limits; %zu lines "
              "name the definition, the build's kind or the full sample, all in the helper and this case; one read of the environment\n",
              got.size(), list.size(), took.size(), limits.size(), inside);
  // One line for CI's log (the seventh delegate's condition 20): the constants and the build's kind.
  std::printf("  the sample: stride %zu over the long lists, one in %zu of the determinism sweep's node limits, one in %zu of NE4's "
              "positions; %s\n",
              kSanitiserStride, kSanitiserLimitStride, kSanitiserNe4Stride, build);
}

// ==== The options and the tag ============================================================================

TEST(quiescence_options_their_defaults_plain_off_and_the_values_refused) {
  const SearchOptions o;
  CHECK_EQ(o.quiescence_turns, 2);
  CHECK_EQ(o.quiescence_captures, 8);
  CHECK_EQ(o.quiescence_evasions, 4);
  CHECK(o.exchange_test);
  CHECK_EQ(fractal::kMaxQuiescence, 8);
  const SearchOptions p = SearchOptions::plain();
  CHECK_EQ(p.quiescence_turns, 0);
  CHECK_EQ(p.quiescence_captures, 8);
  CHECK_EQ(p.quiescence_evasions, 4);
  CHECK(p.exchange_test);
  std::size_t refused = 0;
  for (int f = 0; f < 4; ++f) {
    SearchOptions bad = small_options(true);
    switch (f) {
      case 0: bad.quiescence_turns = -1; break;
      case 1: bad.quiescence_turns = fractal::kMaxQuiescence + 1; break;
      case 2: bad.quiescence_captures = -1; break;
      default: bad.quiescence_evasions = -1; break;
    }
    try {
      const Search refused_search(net1(), bad);
      (void)refused_search;
    } catch (const std::invalid_argument&) {
      ++refused;
    }
  }
  CHECK_EQ(refused, std::size_t{4});
  for (int q = 0; q <= fractal::kMaxQuiescence; ++q) {
    SearchOptions good = small_options(true);
    good.quiescence_turns = q;
    good.quiescence_captures = 0;
    good.quiescence_evasions = 0;
    CHECK_NOTHROW(Search(net1(), good));
  }
  std::printf("  defaults 2, 8, 4 and the exchange test on; plain() turns quiescence off; %zu values refused, 0 to %d turns accepted\n",
              refused, fractal::kMaxQuiescence);
}

TEST(quiescence_a_shared_table_refuses_a_search_with_other_quiescence_options) {
  auto table = std::make_shared<TranspositionTable>(256);
  SearchOptions o;
  o.eval_cache = 64;
  o.table_entries = 0;
  const Search a(net1(), o, {}, table);
  REQUIRE(table->tag().has_value());
  const TableTag t = *table->tag();
  CHECK(t == a.tag());
  CHECK_EQ(t.quiescence_turns, o.quiescence_turns);
  CHECK_EQ(t.quiescence_captures, o.quiescence_captures);
  CHECK_EQ(t.quiescence_evasions, o.quiescence_evasions);
  CHECK(t.exchange_test == o.exchange_test);
  CHECK_NOTHROW(Search(net1(), o, {}, table));
  std::size_t refused = 0;
  for (int f = 0; f < 4; ++f) {
    SearchOptions other = o;
    switch (f) {
      case 0: other.quiescence_turns = 4; break;
      case 1: other.quiescence_captures = 0; break;
      case 2: other.quiescence_evasions = 0; break;
      default: other.exchange_test = false; break;
    }
    try {
      const Search refused_search(net1(), other, {}, table);
      (void)refused_search;
    } catch (const std::invalid_argument&) {
      ++refused;
    }
    // And the other way round: a table bound under the other value refuses this one.
    auto second = std::make_shared<TranspositionTable>(256);
    const Search b(net1(), other, {}, second);
    CHECK(!(b.tag() == a.tag()));
    CHECK_THROWS_AS(Search(net1(), o, {}, second), std::invalid_argument);
  }
  std::printf("  a table bound under the defaults refused %zu searches, one per quiescence option changed, and each the other way round\n",
              refused);
  CHECK_EQ(refused, std::size_t{4});
}

// ==== 12. The evaluator's facts ===========================================================================

TEST(quiescence_the_evaluators_last_facts_are_relation_facts_under_each_scope) {
  std::vector<const GameState*> states;
  for (const Pos& p : built()) states.push_back(&p.state);
  for (const Pos& p : positions()) states.push_back(&p.state);
  for (const fractal_test::Played& g : fractal_test::games()) {
    for (std::size_t t = 0; t < g.turn_starts.size(); t += 4) states.push_back(&g.turn_starts[t]);
  }
  std::size_t compared = 0;
  std::size_t facts = 0;
  std::size_t empty_under_none = 0;
  for (const RelationScope scope : {RelationScope::AttacksAndDefences, RelationScope::AttacksAlone, RelationScope::None}) {
    fractal::EvaluatorOptions eo;
    eo.scope = scope;
    // A large cache (the second evaluation of a state hits) and a cache of one entry (misses).
    for (const std::size_t capacity : {std::size_t{4096}, std::size_t{1}}) {
      fractal::Evaluator ev(net1(), capacity, eo);
      CHECK(ev.last_facts().empty());
      for (const GameState* s : states) {
        const std::vector<RelationFact> want = ref_facts(*s, scope);
        for (int twice = 0; twice < 2; ++twice) {
          (void)ev.evaluate(*s);
          const std::span<const RelationFact> got = ev.last_facts();
          if (!std::equal(got.begin(), got.end(), want.begin(), want.end())) {
            t5d_test::record_failure(__FILE__, __LINE__,
                                     std::string("the evaluator's facts differ from relation_facts under scope ") + fractal::scope_name(scope));
          }
          ++compared;
          facts += got.size();
          if (scope == RelationScope::None && got.empty()) ++empty_under_none;
        }
      }
    }
  }
  std::printf("  %zu evaluations' facts equal to relation_facts (%zu facts), on hits and misses, under the three scopes; %zu empty under none\n",
              compared, facts, empty_under_none);
  CHECK(facts > 0);
  CHECK_EQ(empty_under_none, 4 * states.size());
}

// ==== 3. The quiescence scorer ============================================================================

TEST(quiescence_scorer_every_option_in_its_band_on_every_playable_board) {
  // Kinds of option, as the design lists them.
  enum Kind { kQualifying, kRefused, kBestPromotion, kOtherPromotion, kDesignated, kOtherQuiet, kOptionalQuiet, kLeaveMandatory,
              kLeaveOptional, kArrival, kTwin, kDesignatedTwin, kKinds };
  const char* names[kKinds] = {"qualifying captures", "refused captures", "best promotions", "other promotions", "designated moves",
                               "other quiet moves on mandatory boards", "quiet moves on optional boards", "mandatory boards left",
                               "optional boards left", "arrivals", "J6 twins", "twins of a designated jump"};
  std::size_t seen[kKinds] = {};
  std::size_t options = 0;
  std::size_t states = 0;
  // The exchange test on under the full reading (every position), then off, and under ATTACKS
  // ALONE and NONE (the built positions and the tiny multiverses).
  std::vector<Pos> fewer = built();
  for (const Pos& p : positions()) fewer.push_back(p);
  const RefQuiescence variants[] = {{true, RelationScope::AttacksAndDefences},
                                    {false, RelationScope::AttacksAndDefences},
                                    {true, RelationScope::AttacksAlone},
                                    {true, RelationScope::None}};
  for (const RefQuiescence& q : variants) {
    for (int net = 0; net < 2; ++net) {
      const OrderingValues& ov = ordering_of(net);
      for (const Pos& p : (&q == &variants[0] ? band_positions() : fewer)) {
        const GameState& s = p.state;
        const std::unique_ptr<Made> made = make_scorer(s, ov, q.exchange_test, q.scope);
        const OptionScorer& scorer = *made->scorer;
        CHECK(scorer.role() == fractal::ScoreRole::Quiescence);
        if (!scorer.fits()) continue;
        ++states;
        const BandLayout& l = scorer.layout();
        const auto expect = [&](RefBand band, std::int64_t got, const Move* m, const std::string& what) {
          ++options;
          std::int64_t want = 0;
          switch (band) {
            case RefBand::Capture: want = l.capture + scorer.capture_key(*m); break;
            case RefBand::Zero: want = 0; break;
            case RefBand::Optional: want = -l.optional; break;
          }
          if (got != want) {
            t5d_test::record_failure(__FILE__, __LINE__,
                                     p.name + ", " + net_name(net) + ": " + what + " scores " + std::to_string(got) + ", its band gives " + std::to_string(want));
          }
        };
        for (const int tl : s.playable_timelines()) {
          // The designated move: the first quiet move of a mandatory board in the engine's order.
          const std::optional<Move> d = ref_designated(s, tl, made->moves);
          if (!(scorer.designated(tl) == d)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the designated move differs");
          const RefBand leave = ref_band(s, std::nullopt, tl, made->moves, made->facts, ov, q);
          expect(leave, scorer.leave_score(tl), nullptr, "leaving timeline " + std::to_string(tl));
          ++seen[s.mandatory(tl) ? kLeaveMandatory : kLeaveOptional];
        }
        for (const Move& m : made->moves) {
          const RefBand band = ref_band(s, m, m.from_timeline, made->moves, made->facts, ov, q);
          expect(band, scorer.move_score(m, m.from_timeline), &m, to_string(m, false));
          if (m.promotes()) {
            ++seen[band == RefBand::Capture ? kBestPromotion : kOtherPromotion];
          } else if (m.capture()) {
            ++seen[band == RefBand::Capture ? kQualifying : kRefused];
          } else if (!s.mandatory(m.from_timeline)) {
            ++seen[kOptionalQuiet];
          } else {
            ++seen[band == RefBand::Zero ? kDesignated : kOtherQuiet];
          }
          if (m.jump() && !m.branching() && s.playable_by_mover(m.to_timeline)) {
            // The arrival half, on the destination's axis: 0.
            expect(RefBand::Zero, scorer.move_score(m, m.to_timeline), &m, "the arrival of " + to_string(m, false));
            ++seen[kArrival];
            // J6's twin, passed with its branching flag set: the band of its kind, a quiet twin of
            // a mandatory board never designated.
            Move twin = m;
            twin.flags = static_cast<std::uint8_t>(twin.flags | Move::kBranching);
            const RefBand tb = ref_band(s, twin, twin.from_timeline, made->moves, made->facts, ov, q);
            expect(tb, scorer.move_score(twin, twin.from_timeline), &twin, "the twin of " + to_string(m, false));
            if (!m.capture() && !m.promotes() && s.mandatory(m.from_timeline) && tb != RefBand::Optional) {
              t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a quiet twin outside the optional band");
            }
            ++seen[kTwin];
            if (scorer.designated(m.from_timeline) == std::optional<Move>(m)) ++seen[kDesignatedTwin];
          }
        }
      }
    }
  }
  std::printf("  %zu options of %zu scorers in their bands:", options, states);
  for (int k = 0; k < kKinds; ++k) std::printf("%s %zu %s", k == 0 ? "" : ",", seen[k], names[k]);
  std::printf("\n");
  for (int k = 0; k < kKinds; ++k) CHECK(seen[k] > 0);
}

TEST(quiescence_scorer_sums_read_back_and_its_capture_turns_are_the_references) {
  std::size_t compared = 0;
  std::size_t skipped = 0;
  std::size_t turns_read = 0;
  std::size_t capture_turns = 0;
  std::size_t with_capture_turns = 0;
  const std::vector<Pos> sample = sampled(generator_positions(), "the scorer's capture turns");
  for (int net = 0; net < 2; ++net) {
    const OrderingValues& ov = ordering_of(net);
    for (const Pos& p : sample) {
      const GameState& s = p.state;
      const std::unique_ptr<Made> made = make_scorer(s, ov);
      const OptionScorer& scorer = *made->scorer;
      if (!scorer.fits()) continue;
      const BandLayout& l = scorer.layout();
      const RefQuiescence q;
      // The search's side: every turn under the quiescence scorer, read from its sum.
      TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(300000));
      std::set<std::uint64_t> search_side;
      bool in_band = true;  // still in the leading run of capture turns
      std::optional<std::int64_t> last;
      while (std::optional<GeneratedTurn> t = gen.next()) {
        const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
        REQUIRE(sum.has_value());
        if (last && *sum > *last) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a sum above the one before");
        last = sum;
        const fractal::SumReading r = l.read(*sum);
        const RefTurnBands ref = ref_turn_bands(s, t->moves, made->moves, made->facts, ov, q);
        ++turns_read;
        if (r.hinted != 0 || r.optional_quiet != ref.optional || r.capture != ref.capture) {
          t5d_test::record_failure(__FILE__, __LINE__,
                                   p.name + ", " + net_name(net) + ": the sum of " + text_of(t->moves, false) + " reads " + std::to_string(r.optional_quiet) +
                                       " optional-band options" + (r.capture ? " and a capture" : "") + ", its moves " + std::to_string(ref.optional) +
                                       (ref.capture ? " and a capture" : ""));
        }
        const bool capture_turn = r.optional_quiet == 0 && r.capture;
        if (capture_turn && *sum < l.capture) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a capture turn below C");
        if (!capture_turn && *sum >= l.capture) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": no capture turn at C or above");
        if (capture_turn && !in_band) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a capture turn after one that is not");
        if (!capture_turn) in_band = false;
        if (capture_turn) search_side.insert(t->result.zobrist());
      }
      if (!gen.exhausted()) {
        ++skipped;
        continue;
      }
      // The reference's side: every legal action under a neutral scorer, held to its own test.
      const Neutral neutral;
      TurnGenerator all(s, neutral, TurnUnit::Actions, SearchBudget::nodes(300000));
      std::set<std::uint64_t> reference_side;
      while (std::optional<GeneratedTurn> t = all.next()) {
        if (ref_turn_bands(s, t->moves, made->moves, made->facts, ov, q).capture_turn()) reference_side.insert(t->result.zobrist());
      }
      if (!all.exhausted()) {
        ++skipped;
        continue;
      }
      ++compared;
      capture_turns += search_side.size();
      if (!search_side.empty()) ++with_capture_turns;
      if (search_side != reference_side) {
        t5d_test::record_failure(__FILE__, __LINE__,
                                 p.name + ", " + net_name(net) + ": " + std::to_string(search_side.size()) + " capture turns from the generator, " +
                                     std::to_string(reference_side.size()) + " by the reference's test");
      }
    }
  }
  std::printf("  %zu sums read back; %zu positions' capture turns equal to the reference's (%zu turns, %zu positions with one); %zu over budget\n",
              turns_read, compared, capture_turns, with_capture_turns, skipped);
  CHECK(compared > 0);
  CHECK(with_capture_turns > 0);  // a kind: a position with a capture turn
  CHECK(compared > floor_of(50, 6));
  CHECK(with_capture_turns > floor_of(10, 4));
}

TEST(quiescence_scorer_the_three_shapes) {
  const int net = ordered_net();
  REQUIRE(net >= 0);
  const OrderingValues& ov = ordering_of(net);
  // (i) and (ii): two mandatory boards. C = 3, O = 317.
  {
    const GameState& s = built_named(kTwoMandatory);
    const std::unique_ptr<Made> made = make_scorer(s, ov);
    const OptionScorer& scorer = *made->scorer;
    REQUIRE(scorer.fits());
    CHECK_EQ(scorer.layout().capture, std::int64_t{3});
    CHECK_EQ(scorer.layout().optional, std::int64_t{317});
    const std::optional<Move> d = scorer.designated(-1);
    REQUIRE(d.has_value());
    REQUIRE(d->physical());
    std::size_t shape_i = 0;
    std::size_t shape_i_quiet = 0;
    std::size_t shape_ii = 0;
    std::size_t shape_ii_twin = 0;
    TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(300000));
    while (std::optional<GeneratedTurn> t = gen.next()) {
      const std::int64_t sum = *fractal::exact_integer(t->score);
      const Move* capture = nullptr;
      const Move* other = nullptr;
      for (const Move& m : t->moves) {
        if (m.capture()) {
          capture = &m;
        } else {
          other = &m;
        }
      }
      if (capture == nullptr) continue;
      const std::int64_t k = scorer.capture_key(*capture);
      if (capture->physical() && capture->from_timeline == 0 && other != nullptr && other->from_timeline == -1) {
        // (i) Rxd5 on A: with B's designated move, 3 + k; with another quiet move of B's, 3 + k - 317.
        if (*other == *d) {
          CHECK_EQ(sum, 3 + k);
          ++shape_i;
        } else {
          CHECK_EQ(sum, 3 + k - 317);
          CHECK(sum < 0);
          ++shape_i_quiet;
        }
      }
      if (capture->jump() && capture->to_timeline == -1) {
        if (!capture->branching()) {
          // (ii) the rook's jump onto B, its arrival 0: 3 + k, a capture turn.
          CHECK_EQ(t->moves.size(), std::size_t{1});
          CHECK_EQ(sum, 3 + k);
          ++shape_ii;
        } else if (other != nullptr && *other == *d) {
          // Its J6 twin after B's designated move: 3 + k + 0, a capture turn with another successor.
          CHECK_EQ(sum, 3 + k);
          ++shape_ii_twin;
        }
      }
    }
    std::printf("  (i) %zu turns of Rxd5 with the designated move at 3 + k, %zu with another quiet move below 0; (ii) %zu jumps at 3 + k, %zu twins at 3 + k\n",
                shape_i, shape_i_quiet, shape_ii, shape_ii_twin);
    CHECK_EQ(shape_i, std::size_t{1});
    CHECK(shape_i_quiet > 0);
    CHECK_EQ(shape_ii, std::size_t{1});
    CHECK_EQ(shape_ii_twin, std::size_t{1});
  }
  // (iii) A and B mandatory, C optional: C = 4, O = 478.
  {
    const GameState& s = built_named(kRewind);
    const std::unique_ptr<Made> made = make_scorer(s, ov);
    const OptionScorer& scorer = *made->scorer;
    REQUIRE(scorer.fits());
    CHECK_EQ(scorer.layout().capture, std::int64_t{4});
    CHECK_EQ(scorer.layout().optional, std::int64_t{478});
    CHECK(s.mandatory(0));
    CHECK(s.mandatory(-1));
    CHECK(!s.mandatory(1));
    const std::optional<Move> d = scorer.designated(-1);
    REQUIRE(d.has_value());
    std::size_t left = 0;
    std::size_t played = 0;
    TurnGenerator gen(s, scorer, TurnUnit::Successors, SearchBudget::nodes(300000));
    while (std::optional<GeneratedTurn> t = gen.next()) {
      const auto capture = std::find_if(t->moves.begin(), t->moves.end(), [](const Move& m) { return m.capture() && m.branching(); });
      if (capture == t->moves.end() || capture->from_timeline != 0) continue;
      const std::int64_t sum = *fractal::exact_integer(t->score);
      const std::int64_t k = scorer.capture_key(*capture);
      const bool b_played = std::any_of(t->moves.begin(), t->moves.end(), [](const Move& m) { return m.from_timeline == -1; });
      const bool c_played = std::any_of(t->moves.begin(), t->moves.end(), [](const Move& m) { return m.from_timeline == 1; });
      if (c_played) continue;
      if (!b_played) {
        // B left (-478), C left (0): below 0, not a capture turn.
        CHECK_EQ(sum, 4 + k - 478);
        CHECK(!scorer.layout().read(sum).capture || scorer.layout().read(sum).optional_quiet > 0);
        ++left;
      } else if (std::any_of(t->moves.begin(), t->moves.end(), [&](const Move& m) { return m == *d; })) {
        CHECK_EQ(sum, 4 + k);
        ++played;
      }
    }
    std::printf("  (iii) %zu turns of the rewinding capture that leave B at 4 + k - 478, %zu with B's designated move at 4 + k\n", left, played);
    CHECK_EQ(left, std::size_t{1});
    CHECK_EQ(played, std::size_t{1});
  }
}

TEST(quiescence_scorer_one_promotion_kind_in_the_band_and_the_designated_move_first) {
  const int net = ordered_net();
  REQUIRE(net >= 0);
  const OrderingValues& ov = ordering_of(net);
  std::size_t groups = 0;
  for (const char* name : {kPromotions, kPromotionAlone}) {
    const GameState& s = built_named(name);
    const std::unique_ptr<Made> made = make_scorer(s, ov);
    const OptionScorer& scorer = *made->scorer;
    REQUIRE(scorer.fits());
    const BandLayout& l = scorer.layout();
    for (const char* to : {"b8", "a8"}) {
      std::size_t kinds = 0;
      std::size_t in_band = 0;
      std::optional<PieceKind> best;
      for (const PieceKind k : {PieceKind::Queen, PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight}) {
        const std::optional<Move> m = find_move(made->moves, "b7", to, true, k);
        if (!m) continue;
        ++kinds;
        const std::int64_t score = scorer.move_score(*m, 0);
        if (score >= l.capture) {
          ++in_band;
          best = k;
          CHECK_EQ(score, l.capture + scorer.capture_key(*m));
          CHECK(scorer.best_promotion(*m));
        } else {
          CHECK_EQ(score, -l.optional);
          CHECK(!scorer.best_promotion(*m));
        }
      }
      if (kinds == 0) continue;
      ++groups;
      CHECK_EQ(kinds, std::size_t{4});
      CHECK_EQ(in_band, std::size_t{1});
      // The best kind: the queen, the dearest of the four under this net.
      CHECK(best == std::optional<PieceKind>(PieceKind::Queen));
    }
    // The designated move: the first move of the board in the engine's order that neither
    // captures nor promotes.
    const auto first = std::find_if(made->moves.begin(), made->moves.end(), [](const Move& m) { return !m.capture() && !m.promotes(); });
    REQUIRE(first != made->moves.end());
    CHECK(scorer.designated(0) == std::optional<Move>(*first));
    CHECK_EQ(scorer.move_score(*first, 0), std::int64_t{0});
    for (auto it = first + 1; it != made->moves.end(); ++it) {
      if (!it->capture() && !it->promotes()) CHECK_EQ(scorer.move_score(*it, 0), -l.optional);
    }
  }
  std::printf("  %zu promoting moves of four kinds each, one kind in the band (the queen); the designated move the first quiet move\n", groups);
  CHECK_EQ(groups, std::size_t{3});
}

TEST(quiescence_scorer_is_made_from_the_moves_and_the_main_scorer_is_not_one) {
  const GameState& s = built_named(kHanging);
  const OrderingValues& ov = ordering_of(1);
  CHECK_THROWS_AS(OptionScorer(s, ov, fractal::ScoreRole::Quiescence), std::invalid_argument);
  const OptionScorer below(s, ov, fractal::ScoreRole::Below);
  CHECK(!below.designated(0).has_value());
  MoveList moves;
  generate_moves(s, moves);
  const std::optional<Move> qxd5_hanging = find_move(moves, "d1", "d5");
  REQUIRE(qxd5_hanging.has_value());
  CHECK(!below.qualifies(*qxd5_hanging));
  // The scorer keeps no reference to the list it was made from.
  std::unique_ptr<OptionScorer> q;
  {
    MoveList temporary = moves;
    q = std::make_unique<OptionScorer>(s, ov, std::span<const Move>(temporary), DefendedSquares{}, true);
    temporary.assign(temporary.size(), Move{});
  }
  const auto first_quiet = std::find_if(moves.begin(), moves.end(), [](const Move& m) { return !m.capture() && !m.promotes(); });
  REQUIRE(first_quiet != moves.end());
  CHECK(q->designated(0) == std::optional<Move>(*first_quiet));
  std::printf("  the main roles refuse to be the quiescence scorer; the quiescence scorer copies what it reads from the moves\n");
}

// ==== 4. The exchange test ================================================================================

TEST(quiescence_the_exchange_test_on_built_positions) {
  const int net = ordered_net();
  REQUIRE(net >= 0);
  const OrderingValues& ov = ordering_of(net);
  std::printf("  ordering values (%s): pawn %d, knight %d, bishop %d, rook %d, queen %d\n", net_name(net), value_of(ov, PieceKind::Pawn),
              value_of(ov, PieceKind::Knight), value_of(ov, PieceKind::Bishop), value_of(ov, PieceKind::Rook), value_of(ov, PieceKind::Queen));
  std::size_t checked = 0;
  // Each capture's verdict under each scope and switch, held to the reference's and to what the
  // position was built for.
  const auto verdict = [&](const char* name, const Move& m, RelationScope scope, bool exchange_test) {
    const GameState& s = built_named(name);
    const std::vector<RelationFact> facts = ref_facts(s, scope);
    const DefendedSquares d = fractal::defended_squares(facts, s.to_move() == W ? B : W, scope);
    const bool got = fractal::capture_qualifies(m, ov, d, exchange_test);
    RefQuiescence q;
    q.scope = scope;
    q.exchange_test = exchange_test;
    if (got != ref_qualifies(m, facts, ov, q)) t5d_test::record_failure(__FILE__, __LINE__, std::string(name) + ": the exchange test differs from the reference's");
    ++checked;
    return got;
  };
  const auto moves_of = [](const char* name) {
    MoveList moves;
    generate_moves(built_named(name), moves);
    return moves;
  };
  constexpr RelationScope kFull = RelationScope::AttacksAndDefences;
  // An undefended victim: Qxd5 qualifies, though a knight is worth less than a queen.
  {
    const MoveList moves = moves_of(kHanging);
    const std::optional<Move> qxd5_hanging = find_move(moves, "d1", "d5");
    REQUIRE(qxd5_hanging.has_value());
    CHECK(verdict(kHanging, *qxd5_hanging, kFull, true));
    // Under ATTACKS ALONE and NONE no defence was read: every victim defended, so refused.
    CHECK(!verdict(kHanging, *qxd5_hanging, RelationScope::AttacksAlone, true));
    CHECK(!verdict(kHanging, *qxd5_hanging, RelationScope::None, true));
    CHECK(verdict(kHanging, *qxd5_hanging, RelationScope::None, false));
  }
  // A defended victim: cxd5 (dearer than its attacker) qualifies; Qxd5 (cheaper) is refused.
  {
    const GameState& s = built_named(kDefended);
    const MoveList moves = moves_of(kDefended);
    const std::optional<Move> cxd5 = find_move(moves, "c4", "d5");
    const std::optional<Move> qxd5 = find_move(moves, "d1", "d5");
    REQUIRE(cxd5.has_value());
    REQUIRE(qxd5.has_value());
    const DefendedSquares d = fractal::defended_squares(ref_facts(s, kFull), B, kFull);
    CHECK(!d.all);
    CHECK(d.defended(SquareAt{0, 2, static_cast<std::int8_t>(sq("d5"))}));
    CHECK(!d.defended(SquareAt{0, 2, static_cast<std::int8_t>(sq("e6"))}));
    // White's own pieces are not in Black's set.
    CHECK(!d.defended(SquareAt{0, 2, static_cast<std::int8_t>(sq("c4"))}));
    CHECK(verdict(kDefended, *cxd5, kFull, true));
    CHECK(!verdict(kDefended, *qxd5, kFull, true));
    CHECK(verdict(kDefended, *qxd5, kFull, false));  // the switch off: every capture qualifies
    CHECK(verdict(kDefended, *cxd5, RelationScope::AttacksAlone, true));
    CHECK(!verdict(kDefended, *qxd5, RelationScope::AttacksAlone, true));
    CHECK(!verdict(kDefended, *qxd5, RelationScope::None, true));
    // A move that captures nothing never qualifies.
    const std::optional<Move> c5 = find_move(moves, "c4", "c5");
    REQUIRE(c5.has_value());
    CHECK(!fractal::capture_qualifies(*c5, ov, d, false));
  }
  // En passant: the victim is the pawn on d5 (the move's aux square), which c6 defends.
  {
    const GameState& s = built_named(kEnPassant);
    const MoveList moves = moves_of(kEnPassant);
    const std::optional<Move> ep = find_move(moves, "e5", "d6");
    REQUIRE(ep.has_value());
    REQUIRE(ep->en_passant());
    CHECK(fractal::capture_victim(*ep) == (SquareAt{0, 2, static_cast<std::int8_t>(sq("d5"))}));
    const DefendedSquares d = fractal::defended_squares(ref_facts(s, kFull), B, kFull);
    CHECK(d.defended(fractal::capture_victim(*ep)));
    CHECK(!d.defended(SquareAt{0, 2, static_cast<std::int8_t>(sq("d6"))}));
    CHECK(verdict(kEnPassant, *ep, kFull, true));  // a pawn for a pawn
  }
  // A capture that branches: its victim stands on a history board, which no defence counted
  // names; it qualifies though a pawn is worth less than a rook.
  {
    const MoveList moves = moves_of(kBranching);
    const auto back = std::find_if(moves.begin(), moves.end(), [](const Move& m) { return m.capture() && m.branching(); });
    REQUIRE(back != moves.end());
    CHECK_EQ(back->to_half_turn, 0);
    CHECK(fractal::capture_victim(*back) == (SquareAt{0, 0, static_cast<std::int8_t>(sq("a3"))}));
    CHECK(verdict(kBranching, *back, kFull, true));
    CHECK(!verdict(kBranching, *back, RelationScope::AttacksAlone, true));
  }
  // A scope that is none of the three is refused.
  CHECK_THROWS_AS(fractal::defended_squares({}, W, static_cast<RelationScope>(7)), std::invalid_argument);
  std::printf("  %zu verdicts of the exchange test equal to the reference's and to the built positions'\n", checked);
}

TEST(quiescence_the_exchange_test_no_defence_fact_ever_names_a_victim_on_a_history_board) {
  // Ruling 21: a victim on a history board (a capture that branches) is never defended, and such a
  // capture qualifies. The facts do report defences onto history boards (spec 7.3: not inputs), and the
  // search's set leaves them out; but none of them could name a capture's victim in any case: a move
  // keeps its board's colour (it travels by whole turns), so the defender's defences stand on boards
  // of the defender's colour and the mover's captures on boards of the mover's. Held here on every
  // position of the bands' case: every defence fact onto a history board stands on a board of its
  // defender's colour, and every capture of the mover's on a board of the mover's. (So the tests
  // review's fault R19, reading those defences too, changes no verdict: the report says so.)
  const int net = ordered_net();
  REQUIRE(net >= 0);
  const OrderingValues& ov = ordering_of(net);
  std::size_t history_defences = 0;
  std::size_t captures = 0;
  std::size_t states = 0;
  const auto colour_of_half_turn = [](int half_turn) { return half_turn % 2 == 0 ? W : B; };
  for (const Pos& p : band_positions()) {
    const GameState& s = p.state;
    const std::vector<RelationFact> facts = ref_facts(s, RelationScope::AttacksAndDefences);
    for (const RelationFact& f : facts) {
      if (!f.defence() || f.victim_on_head) continue;
      ++history_defences;
      if (colour_of_half_turn(f.victim_half_turn) != f.attacker.colour()) {
        t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a defence onto a history board of the other colour's");
      }
    }
    MoveList moves;
    generate_moves(s, moves);
    for (const Move& m : moves) {
      if (!m.capture()) continue;
      ++captures;
      if (colour_of_half_turn(fractal::capture_victim(m).half_turn) != s.to_move()) {
        t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a capture onto a board of the other colour's");
      }
    }
    ++states;
  }
  // The capture that branches: its victim on the history board at half-turn 0, where the defender's
  // own king stands on the history boards of its colour (half-turn 1), which its head king reaches.
  const GameState& s = built_named(kBranching);
  const std::vector<RelationFact> facts = ref_facts(s, RelationScope::AttacksAndDefences);
  std::size_t here = 0;
  for (const RelationFact& f : facts) {
    if (f.defence() && !f.victim_on_head && f.attacker.colour() == B) ++here;
  }
  MoveList moves;
  generate_moves(s, moves);
  const auto back = std::find_if(moves.begin(), moves.end(), [](const Move& m) { return m.capture() && m.branching(); });
  REQUIRE(back != moves.end());
  const DefendedSquares d = fractal::defended_squares(facts, B, RelationScope::AttacksAndDefences);
  CHECK(!d.defended(fractal::capture_victim(*back)));
  CHECK(fractal::capture_qualifies(*back, ov, d, true));
  std::printf("  %zu states: %zu defences onto history boards, each on its defender's boards; %zu captures, each onto the mover's; the "
              "branching capture's victim undefended, %zu of Black's defences onto history boards beside it\n",
              states, history_defences, captures, here);
  CHECK(history_defences > 0);
  CHECK(here > 0);
}

TEST(quiescence_scorer_among_equal_promotion_kinds_the_first_in_the_engines_order_takes_the_band) {
  // Hand-made ordering values in which another promotion kind is worth exactly the queen, both the
  // dearest: the first of the two in t5d::generate_moves' order takes the capture band, the other the
  // optional band (search.hpp, "The quiescence scorer"; the tests review's R14).
  const GameState& s = built_named(kPromotions);
  std::size_t groups = 0;
  for (const PieceKind twin : {PieceKind::Rook, PieceKind::Bishop, PieceKind::Knight}) {
    OrderingValues ov = ordering_of(1);
    int top = 0;
    for (const int v : ov.value) top = std::max(top, v);
    ov.value[static_cast<std::size_t>(index_of(PieceKind::Queen))] = top + 1;
    ov.value[static_cast<std::size_t>(index_of(twin))] = top + 1;
    const std::unique_ptr<Made> made = make_scorer(s, ov);
    REQUIRE(made->scorer->fits());
    const BandLayout& l = made->scorer->layout();
    for (const char* to : {"b8", "a8"}) {
      std::vector<Move> promoting;
      for (const Move& m : made->moves) {
        if (m.physical() && m.from_square == sq("b7") && m.to_square == sq(to) && m.promotes()) promoting.push_back(m);
      }
      REQUIRE_EQ(promoting.size(), std::size_t{4});
      const auto first = std::find_if(promoting.begin(), promoting.end(), [&](const Move& m) {
        return m.promotion == PieceKind::Queen || m.promotion == twin;
      });
      REQUIRE(first != promoting.end());
      for (const Move& m : promoting) {
        const bool band = made->scorer->move_score(m, 0) >= l.capture;
        if (band != (m == *first)) {
          t5d_test::record_failure(__FILE__, __LINE__, std::string("b7-") + to + ": the capture band holds another kind than the first of the two equal");
        }
        CHECK(made->scorer->best_promotion(m) == (m == *first));
      }
      ++groups;
    }
  }
  std::printf("  %zu groups of four promotions with a kind made equal to the queen: the first of the two in the engine's order in the band\n", groups);
  CHECK_EQ(groups, std::size_t{6});
}

// ==== Part 2: the q-node (design sections 1, 2, 4 and 6; tests 1, 2 and 5 to 11) ============================

namespace {

// ---- the positions of part 2 ------------------------------------------------------------------------------

constexpr const char* kOptionalCapture = "a capture only on an optional board";

// White to move: timeline 0 at half-turn 2 (White's king a1, Black's king h8: mandatory), and -1, Black's
// first branch, at half-turn 4 with White to move (optional for White), where White's knight c3 can take
// Black's undefended pawn d5. The only capture is on the optional board.
GameState optional_capture() {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {board_of({{"a1", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{-1, 4, {board_of({{"c3", pc(PieceKind::Knight, W)}, {"d5", pc(PieceKind::Pawn, B)}, {"h7", pc(PieceKind::Pawn, B)}})},
                              B, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// THE FUNNELS: one board, Black to move at half-turn 3, whose only legal turn is a6-a5: Black's king h8 is
// boxed in by White's rook g1 (g7, g8) and bishop d3 (h7), and Black's other pieces cannot move. So a
// search of depth 1 has one child, searched with the root's full window: White's position after a5, the
// q-root a case is about. `white` and `black` are the pieces besides those.
struct Funnel {
  GameState root;
  GameState child;
};

Funnel funnel(std::vector<std::pair<const char*, Piece>> white, std::vector<std::pair<const char*, Piece>> black,
              const t5d::RuleOptions& rules = {}) {
  BoardBuilder b(BoardSize{});
  white.push_back({"g1", pc(PieceKind::Rook, W)});
  white.push_back({"d3", pc(PieceKind::Bishop, W)});
  black.push_back({"h8", pc(PieceKind::King, B)});
  black.push_back({"a6", pc(PieceKind::Pawn, B)});
  for (const auto& [square, piece] : white) b.put(sq(square), piece);
  for (const auto& [square, piece] : black) b.put(sq(square), piece);
  const GameState root = fractal_test::single_line(3, {b.publish()}, rules);
  const Neutral neutral;
  TurnGenerator gen(root, neutral, TurnUnit::Successors);
  std::optional<GeneratedTurn> only = gen.next();
  if (!only || gen.next() || only->moves.size() != 1 || only->moves.front().to_square != sq("a5")) {
    throw std::logic_error("a funnel whose only turn is not a6-a5");
  }
  return Funnel{root, only->result};
}

// More than eight capture turns: White's knights c3, e3 and a3, rook e5, queen c6, bishop d3 and pawn b4
// take Black's pawns b5, d5 and a5 (each undefended) nine ways; White's pawns b4 and d4 block b5 and d5.
Funnel many_captures() {
  return funnel({{"a1", pc(PieceKind::King, W)}, {"b4", pc(PieceKind::Pawn, W)}, {"d4", pc(PieceKind::Pawn, W)}, {"c3", pc(PieceKind::Knight, W)},
                 {"e3", pc(PieceKind::Knight, W)}, {"a3", pc(PieceKind::Knight, W)}, {"e5", pc(PieceKind::Rook, W)}, {"c6", pc(PieceKind::Queen, W)}},
                {{"b5", pc(PieceKind::Pawn, B)}, {"d5", pc(PieceKind::Pawn, B)}});
}

// A promotion and three captures, under four promotion pieces: White's pawn b7 promotes on b8 (four
// kinds, one in the band); the knights c3 and e3 and the queen c6 take Black's pawn d5.
Funnel promotion_and_captures() {
  return funnel({{"a1", pc(PieceKind::King, W)}, {"b7", pc(PieceKind::Pawn, W)}, {"d4", pc(PieceKind::Pawn, W)}, {"c3", pc(PieceKind::Knight, W)},
                 {"e3", pc(PieceKind::Knight, W)}, {"c6", pc(PieceKind::Queen, W)}},
                {{"d5", pc(PieceKind::Pawn, B)}}, four_promotions());
}

// White's king b4, put in check by a5: eight evasions (a3, a4, b3, b5, c3, c4, c5 and the capture on a5).
Funnel many_evasions() { return funnel({{"b4", pc(PieceKind::King, W)}}, {}); }

// The same with White's pawns a3, b3, c3 and c4 around the king: exactly four evasions (a4, b5, c5, and
// the capture on a5).
Funnel four_evasions() {
  return funnel({{"b4", pc(PieceKind::King, W)}, {"a3", pc(PieceKind::Pawn, W)}, {"b3", pc(PieceKind::Pawn, W)}, {"c3", pc(PieceKind::Pawn, W)},
                 {"c4", pc(PieceKind::Pawn, W)}},
                {});
}

// A capture that mates: White's queen h6 takes h7 (the bishop d3 guards h7, the rook g1 holds g7 and g8).
// Black's king guards h7, so the exchange test refuses that capture: Q sees the mate with the test off.
Funnel capture_mate() { return funnel({{"a1", pc(PieceKind::King, W)}, {"h6", pc(PieceKind::Queen, W)}}, {{"h7", pc(PieceKind::Pawn, B)}}); }

// A quiet mate and no capture: White's rook b1 mates on b8 (g7 and g8 the rook g1's, h7 the bishop's).
Funnel quiet_mate() { return funnel({{"a1", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Rook, W)}}, {}); }

// A promotion and no capture, under the four promotion pieces: White's pawn b7 may promote on b8, and no
// White piece can take anything.
Funnel promotion_no_capture() { return funnel({{"a1", pc(PieceKind::King, W)}, {"b7", pc(PieceKind::Pawn, W)}}, {}, four_promotions()); }

// The positions NM15 compares the search with the reference on: the driver's (positions()), the built
// ones of part 1, the capture only on an optional board, and the funnels' roots.
const std::vector<Pos>& nm15_positions() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out = positions();
    for (const Pos& p : built()) out.push_back(p);
    out.push_back({kOptionalCapture, optional_capture()});
    out.push_back({"funnel: more than eight capture turns", many_captures().root});
    out.push_back({"funnel: a promotion and three captures", promotion_and_captures().root});
    out.push_back({"funnel: eight evasions", many_evasions().root});
    out.push_back({"funnel: four evasions", four_evasions().root});
    out.push_back({"funnel: a capture that mates", capture_mate().root});
    out.push_back({"funnel: a quiet mate", quiet_mate().root});
    return out;
  }();
  return all;
}

// ---- the search with quiescence, and the checks of its node reports --------------------------------------

// The defaults (the driver with quiescence), a small table and cache.
SearchOptions q_options(int turns, bool limit) {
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
constexpr std::uint64_t kQRefCap = 20000;
// check_q_nodes' claims_from that holds no claim (a case whose claims another case holds).
constexpr int kNoClaims = 1 << 20;

struct QTally {
  std::size_t nodes = 0;
  std::size_t q_nodes = 0;
  std::size_t claims = 0;
  std::size_t too_big = 0;   // claims the reference's cap passed over
  std::size_t spared = 0;    // q-nodes whose flag spared the call (each held to t5d::in_check)
  std::size_t asked = 0;     // q-nodes that asked in_check
  std::size_t stood_pat = 0;
  std::size_t in_check = 0;
  std::size_t q_root_stores = 0;
  std::size_t verdict_stores = 0;
  std::size_t mated_q_nodes = 0;

  void add(const QTally& t) {
    nodes += t.nodes;
    q_nodes += t.q_nodes;
    claims += t.claims;
    too_big += t.too_big;
    spared += t.spared;
    asked += t.asked;
    stood_pat += t.stood_pat;
    in_check += t.in_check;
    q_root_stores += t.q_root_stores;
    verdict_stores += t.verdict_stores;
    mated_q_nodes += t.mated_q_nodes;
  }
};

bool q_end_no_skip(NodeEnd e) {
  return e == NodeEnd::QLeaf || e == NodeEnd::StandPatCut || e == NodeEnd::NoCapture || e == NodeEnd::CaptureBandEnd || e == NodeEnd::CaptureCap;
}

// Every node report of a search with quiescence, held to the proof rules (as check_nodes), to the
// q-node's own rules (search.hpp, "The horizon"), and every proven claim to the reference with Q at its
// horizon: Q with the node's turns left at a q-node, the tree of the node's depth (or the entry's, at a
// table cut) otherwise. `truth`: the in_check seam is t5d::in_check (its answers are held to it).
QTally check_q_nodes(const std::vector<NodeLog>& nodes, int net, const SearchOptions& o, const std::string& where, bool truth = true,
                     int claims_from = 0) {
  QTally tally;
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
    // The proof rules (check_nodes), the evasion cap among the ends that skip.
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
    // No store from a node the node limit or the stop predicate cut short (the tests review's R28).
    if (r.stored && (r.end == NodeEnd::Aborted || r.end == NodeEnd::Refused)) fail("a store from a node cut short");
    // Ruling 15: no depth-0 store over an entry of this key of depth 1 or more (the verifier's finding 3).
    if (r.stored && r.stored->depth == 0 && r.table_hit && r.entry_depth >= 1) fail("a depth-0 store over an entry of depth 1 or more");
    if (r.searched > 0 && r.yielded == 0 && !r.witness && r.hint != fractal::HintUse::Replayed) fail("turns searched that no generator yielded");
    if (r.q < 0) {
      if (r.depth == 0 && o.quiescence_turns > 0) fail("a node of depth 0 that is no q-node");
    } else {
      ++tally.q_nodes;
      if (r.depth != 0) fail("a q-node of depth above 0");
      if (r.hint != fractal::HintUse::None) fail("a hint at a q-node");
      if (r.candidate_limited) fail("the candidate limit at a q-node");
      if (r.q != o.quiescence_turns && (r.table_hit || r.stored || r.store_withheld)) fail("a q-node below the q-root probed or stored");
      if (r.q == 0) {
        if (r.in_check != -1) fail("check status asked at q = 0");
        if (r.end != NodeEnd::QLeaf && r.end != NodeEnd::Refused) fail("a q-node at q = 0 that is not the static evaluation");
        if (r.end == NodeEnd::QLeaf && !(res.bound == Bound::Exact && res.proven)) fail("q = 0 not exact and proven");
      }
      if (r.check_spared) {
        ++tally.spared;
        if (in_check(n.state)) fail("the royal flag spared a check, and the mover is in check");
        if (r.in_check != 0) fail("a spared check not recorded as not in check");
        if (!fractal::flag_covers_check(n.state, o.evaluator.scope)) fail("the flag spared a call where it does not cover check");
      } else if (r.in_check != -1) {
        ++tally.asked;
        if (truth && (r.in_check == 1) != in_check(n.state)) fail("a check status other than in_check's");
      }
      if (r.q >= 1 && r.end != NodeEnd::Refused && r.end != NodeEnd::TableCut && r.in_check == -1) fail("a q-node with turns left and no check status");
      if (r.in_check == 1) ++tally.in_check;
      if (r.in_check == 0 && r.q >= 1) {
        ++tally.stood_pat;
        if (!r.stand_pat) fail("a q-node not in check that did not stand pat");
        if (r.stand_pat && *r.stand_pat != ref.evaluation(n.state)) fail("a stand-pat other than the static evaluation");
        if (r.detector || r.verdict) fail("a verdict or the detector at a q-node not in check");
        // "No capture, no generator": the node's decision is the reference's own (test 5).
        if (r.end != NodeEnd::StandPatCut && r.end != NodeEnd::TableCut && r.end != NodeEnd::Refused &&
            (r.end == NodeEnd::NoCapture) == ref.has_capture(n.state)) {
          fail(r.end == NodeEnd::NoCapture ? "no capture where the mover has one" : "a capture search where the mover has no capture");
        }
        if (r.stand_pat && r.end == NodeEnd::StandPatCut && !(res.bound == Bound::Lower && res.proven && res.value == *r.stand_pat)) {
          fail("a stand-pat cut that is not the stand-pat, lower and proven");
        }
      }
      if (r.in_check == 1 && r.stand_pat) fail("a stand-pat in check");
      if (r.verdict) {
        ++tally.mated_q_nodes;
        if (r.in_check != 1 || res.value != ref_mated(r.ply)) fail("a q-node's verdict that is not mated, in check");
      }
      if (r.end == NodeEnd::CaptureCap && (o.quiescence_captures == 0 || r.searched != static_cast<std::uint64_t>(o.quiescence_captures))) {
        fail("the capture cap reached with another count searched");
      }
      if (r.end == NodeEnd::EvasionCap && (o.quiescence_evasions == 0 || r.searched < static_cast<std::uint64_t>(o.quiescence_evasions))) {
        fail("the evasion cap reached with fewer searched");
      }
      if (r.stored) {
        if (r.stored->depth == fractal::kMaxPly) {
          ++tally.verdict_stores;
          if (!r.verdict) fail("a q-root stored at kMaxPly what is no verdict");
        } else {
          ++tally.q_root_stores;
          if (r.stored->depth != 0) fail("a q-root stored at a depth other than 0");
          if (r.unproven_evaluation ? r.stored->static_eval.has_value() && *r.stored->static_eval != ref.evaluation(n.state)
                                    : (!r.stored->static_eval || *r.stored->static_eval != ref.evaluation(n.state))) {
            fail("a q-root's stored static evaluation is not the evaluation");
          }
        }
      }
      if (r.store_withheld && (r.entry_depth < 1 || r.stored)) fail("a store withheld without a deeper entry, or made");
      // A depth-0 store holds the best turn when a searched turn decided the result (a capture turn or
      // an evasion that beat the stand-pat, or any evasion searched in check): that turn, packed,
      // marked whole, replaying to a child searched here with the node's best; a stand-pat result, or
      // the fallback evaluation, stores none (the tests review's R27; the checks review's finding 3).
      if (r.stored && r.stored->depth == 0) {
        const bool from_turn = !r.unproven_evaluation && ((r.in_check == 1 && r.searched > 0) || (r.stand_pat && r.best > *r.stand_pat));
        if (!from_turn && r.stored->moves_held != 0) fail("a depth-0 store with a turn where no searched turn decided the result");
        if (from_turn) {
          // Held as the table holds a node's turn (search.hpp, "The table"): its first kTableMoves moves,
          // marked whole when that is all of it. Every held move unpacks, after the ones before it; a
          // whole turn replays and is submitted to a child searched here with the node's best.
          GameState g = n.state;
          MoveList scratch;
          bool unpacked = r.stored->moves_held > 0;
          try {
            for (const fractal::PackedMove& pm : r.stored->turn()) {
              const std::optional<Move> m = fractal::unpack(pm, g, scratch);
              if (!m) {
                unpacked = false;
                break;
              }
              g.apply(*m);
            }
            if (unpacked && r.stored->whole) g.submit();
          } catch (const std::exception&) {
            unpacked = false;
          }
          if (!unpacked) {
            fail("a depth-0 store without the turn that decided the result");
          } else if (r.stored->whole) {
            const bool searched_child = std::any_of(nodes.begin(), nodes.end(), [&](const NodeLog& c) {
              return c.rep.ply == r.ply + 1 && c.rep.q == r.q - 1 && c.state == g && c.rep.result.value == -r.best;
            });
            if (!searched_child) fail("a depth-0 store whose turn is not the searched turn that decided the result");
          } else if (r.stored->moves_held != fractal::kTableMoves) {
            fail("a depth-0 store of part of a turn that is not its first kTableMoves moves");
          }
        }
      }
    }
    if (!res.proven || r.ply < claims_from) continue;
    // The claim, held to the reference - unless this search's tree has proved too large for it three
    // times already (each attempt costs the whole cap; the rest are counted as passed over).
    if (tally.too_big >= 3) {
      ++tally.too_big;
      continue;
    }
    try {
      ref.limit(kQRefCap);
      int v = 0;
      if (r.q >= 0) {
        if (r.table_cut && r.claim_depth >= 1 && r.claim_depth < fractal::kMaxPly) {
          v = ref.value(n.state, r.claim_depth, r.ply);
        } else {
          v = ref.q_value(n.state, r.q, r.ply);
        }
      } else {
        const int depth = r.claim_depth >= fractal::kMaxPly ? r.depth : std::max(r.depth, r.claim_depth);
        v = ref.value(n.state, depth, r.ply);
      }
      ++tally.claims;
      const std::string bad = claim_failure(res, v);
      if (!bad.empty()) fail("a false claim: " + bad);
    } catch (const RefTooBig&) {
      ++tally.too_big;
    }
  }
  return tally;
}

// The counters of a search with quiescence against its node reports: q_nodes, q_roots, leaves, the
// stand-pats, the spared checks, the no-capture nodes and both caps (the tests review's R37 to R39);
// the q-nodes in check, the stand-pat cut-offs, the capture turns and the evasions searched (the
// verifier's finding 4).
void check_q_counters(const Run& run, const SearchOptions& o, const std::string& where) {
  std::uint64_t q_nodes = 0;
  std::uint64_t q_roots = 0;
  std::uint64_t leaves = 0;
  std::uint64_t stand_pats = 0;
  std::uint64_t spared = 0;
  std::uint64_t no_capture = 0;
  std::uint64_t capture_caps = 0;
  std::uint64_t evasion_caps = 0;
  std::uint64_t in_check = 0;
  std::uint64_t stand_pat_cuts = 0;
  std::uint64_t capture_turns = 0;
  std::uint64_t evasions = 0;
  for (const NodeLog& n : run.nodes) {
    const NodeReport& r = n.rep;
    if (r.q < 0 || r.end == NodeEnd::Refused) continue;
    ++q_nodes;
    if (r.q == o.quiescence_turns) ++q_roots;
    if (r.end == NodeEnd::QLeaf) ++leaves;
    if (r.stand_pat) ++stand_pats;
    if (r.check_spared) ++spared;
    if (r.end == NodeEnd::NoCapture) ++no_capture;
    if (r.end == NodeEnd::CaptureCap) ++capture_caps;
    if (r.end == NodeEnd::EvasionCap) ++evasion_caps;
    // The verifier's finding 4: the q-nodes in check, the stand-pat cut-offs, and the children
    // searched by kind (a capture turn out of check, an evasion in check, the witness's among them).
    if (r.in_check == 1) {
      ++in_check;
      evasions += r.searched;
    }
    if (r.in_check == 0) capture_turns += r.searched;
    if (r.end == NodeEnd::StandPatCut) ++stand_pat_cuts;
  }
  const fractal::SearchCounters& c = run.out.counters;
  const auto expect = [&](std::uint64_t got, std::uint64_t want, const char* what) {
    if (got != want) t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what + " " + std::to_string(got) + ", the reports " + std::to_string(want));
  };
  expect(c.q_nodes, q_nodes, "q_nodes");
  expect(c.q_roots, q_roots, "q_roots");
  if (o.quiescence_turns > 0) expect(c.leaves, leaves, "leaves");
  expect(c.stand_pats, stand_pats, "stand_pats");
  expect(c.checks_spared, spared, "checks_spared");
  expect(c.q_no_capture, no_capture, "q_no_capture");
  expect(c.q_capture_caps, capture_caps, "q_capture_caps");
  expect(c.q_evasion_caps, evasion_caps, "q_evasion_caps");
  expect(c.q_in_check, in_check, "q_in_check");
  expect(c.stand_pat_cutoffs, stand_pat_cuts, "stand_pat_cutoffs");
  expect(c.q_capture_turns, capture_turns, "q_capture_turns");
  expect(c.q_evasions, evasions, "q_evasions");
}

// The root's turn replays whole, and a proven mate's line replays to the mate.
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

// The report of the first node at `ply` with `q` turns left, or null.
const NodeReport* node_at(const std::vector<NodeLog>& nodes, int ply, int q) {
  for (const NodeLog& n : nodes) {
    if (n.rep.ply == ply && n.rep.q == q) return &n.rep;
  }
  return nullptr;
}

std::string q_where(const Pos& p, int net, int depth, const SearchOptions& o) {
  return p.name + ", " + net_name(net) + ", depth " + std::to_string(depth) + ", quiescence " + std::to_string(o.quiescence_turns) + " (captures " +
         std::to_string(o.quiescence_captures) + ", evasions " + std::to_string(o.quiescence_evasions) + (o.candidate_limit ? ", limit on" : ", limit off") +
         ")";
}

// The depths NM15 compares a position at with quiescence: 1, and 2 while the full-width tree stays
// within kTreeCap nodes.
std::vector<int> q_depths(const Pos& p, int deepest = 2) {
  std::vector<int> d{1};
  if (deepest >= 2 && tree_size(p.state, 2, kTreeCap) <= kTreeCap) d.push_back(2);
  return d;
}

struct Nm15Variant {
  int turns;
  int captures;
};

// NM15 (a): the candidate limit and the evasion cap off: the root's value is the reference's, EXACT and
// proven, no deeper cut, every node's claim true. Returns what it compared.
void nm15_a(int net, const std::vector<Nm15Variant>& variants, int deepest, std::size_t& compared, std::size_t& passed_over, QTally& all,
            const std::vector<Pos>& where_from) {
  for (const Pos& p : where_from) {
    for (const int depth : q_depths(p, deepest)) {
      for (const Nm15Variant& v : variants) {
        SearchOptions o = q_options(v.turns, false);
        o.quiescence_captures = v.captures;
        o.quiescence_evasions = 0;
        const std::string where = q_where(p, net, depth, o);
        int want = 0;
        try {
          QReference& ref = qreference(net, ref_of(o));
          ref.limit(4 * kQRefCap);
          want = ref.value(p.state, depth, 0);
        } catch (const RefTooBig&) {
          ++passed_over;
          continue;
        }
        const Run run = run_search(net_of(net), p.state, depth, o);
        ++compared;
        if (run.out.result.value != want || run.out.result.bound != Bound::Exact || !run.out.result.proven) {
          t5d_test::record_failure(__FILE__, __LINE__,
                                   where + ": the root's " + fractal::bound_name(run.out.result.bound) + " " + std::to_string(run.out.result.value) +
                                       (run.out.result.proven ? " proven" : " unproven") + ", the reference " + std::to_string(want));
        }
        if (run.out.counters.table_cuts_deeper != 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": a deeper cut");
        if (v.turns == 0 && want != reference(net).value(p.state, depth, 0)) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": the reference with quiescence 0 differs from the old reference");
        }
        check_outcome(run.out, p.state, where);
        all.add(check_q_nodes(run.nodes, net, o, where));
        check_q_counters(run, o, where);
      }
    }
  }
}

}  // namespace

// ==== 1. NM15 ===============================================================================================

TEST(quiescence_nm15_limit_and_evasion_cap_off_the_root_equals_the_reference) {
  std::size_t compared = 0;
  std::size_t passed_over = 0;
  QTally all;
  // Test net 1 on every position; quiescence 0 (the old reference too), 2 and 4; the capture cap 0
  // and 8 (cap 0: the reference's own test of a capture turn; cap 8: the search's ordering).
  // At depth 1, quiescence 0 and 2; depth 2, quiescence 4 and the bootstrap net are the long case's.
  // In a sanitiser build's sample, beside every kSanitiserStride-th position: index 95, "funnel: a capture
  // that mates", for a mated q-node.
  nm15_a(1, {{0, 8}, {2, 0}, {2, 8}}, 1, compared, passed_over, all, sampled(nm15_positions(), "NM15 (a)", {95}));
  std::printf("  NM15 (a): %zu roots equal to the reference, exact and proven (%zu passed over: the reference's cap); %zu nodes, %zu q-nodes, "
              "%zu claims held (%zu past the cap), %zu checks spared, %zu asked, %zu mated q-nodes\n",
              compared, passed_over, all.nodes, all.q_nodes, all.claims, all.too_big, all.spared, all.asked, all.mated_q_nodes);
  drop_qreferences();
  CHECK(compared > 0);
  // The kinds, in every build: a mated q-node, a check spared, a check asked.
  CHECK(all.mated_q_nodes > 0);
  CHECK(all.spared > 0);
  CHECK(all.asked > 0);
  // The floors.
  CHECK(compared >= floor_of(250, 12));
  CHECK(all.q_nodes > floor_of(10000, 400));
}

TEST(long_quiescence_nm15_both_nets_and_every_variant) {
  std::size_t compared = 0;
  std::size_t passed_over = 0;
  QTally all;
  for (int net = 0; net < 2; ++net) {
    nm15_a(net, {{0, 8}, {2, 0}, {2, 8}, {4, 0}, {4, 8}}, 2, compared, passed_over, all, nm15_positions());
    drop_qreferences();
  }
  std::printf("  NM15 (a), both nets: %zu roots equal to the reference (%zu passed over); %zu nodes, %zu claims held (%zu past the cap)\n", compared,
              passed_over, all.nodes, all.claims, all.too_big);
  CHECK(compared >= 600);
}

namespace {

void nm15_b(int deepest, const std::vector<int>& turns_list, std::size_t& searches, std::size_t& capped, QTally& all,
            const std::vector<Pos>& where_from) {
  for (const Pos& p : where_from) {
    for (const int depth : q_depths(p, deepest)) {
      for (const int turns : turns_list) {
        const SearchOptions o = q_options(turns, true);  // the candidate limit and both caps at their defaults
        const Run run = run_search(net1(), p.state, depth, o);
        ++searches;
        const std::string where = q_where(p, 1, depth, o);
        check_outcome(run.out, p.state, where);
        all.add(check_q_nodes(run.nodes, 1, o, where));
        check_q_counters(run, o, where);
        capped += run.out.counters.q_capture_caps + run.out.counters.q_evasion_caps;
      }
    }
  }
  drop_qreferences();
}

}  // namespace

TEST(quiescence_nm15_every_default_on_every_proven_claim_is_true) {
  std::size_t searches = 0;
  QTally all;
  std::size_t capped = 0;
  nm15_b(1, {2}, searches, capped, all, sampled(nm15_positions(), "NM15 (b)"));  // quiescence 4 and depth 2: the long case
  std::printf("  NM15 (b): %zu searches with every default on; %zu nodes, %zu q-nodes, %zu proven claims true (%zu past the cap); %zu caps reached\n",
              searches, all.nodes, all.q_nodes, all.claims, all.too_big, capped);
  CHECK(all.claims > 0);
  CHECK(capped > 0);  // a kind: a cap reached
  CHECK(all.claims > floor_of(1000, 250));
}

TEST(long_quiescence_nm15_every_default_on_at_depth_two) {
  std::size_t searches = 0;
  QTally all;
  std::size_t capped = 0;
  nm15_b(2, {2, 4}, searches, capped, all, nm15_positions());
  std::printf("  NM15 (b), depths 1 and 2: %zu searches; %zu nodes, %zu proven claims true (%zu past the cap); %zu caps reached\n", searches, all.nodes,
              all.claims, all.too_big, capped);
  CHECK(all.claims > 1000);
}

TEST(quiescence_nm15_off_is_the_old_reference_and_the_other_options_shape_nothing) {
  // (c) Quiescence off: the search with quiescence_turns 0 has no q-node, its root equals the old
  // reference, and quiescence's other options change nothing. That it is the driver node for node is
  // held elsewhere: by the driver's suite, whose pins run with quiescence 0, and by fractal-searchcheck
  // --quiescence 0 (1885327506247645378, the driver's checksum before quiescence).
  std::size_t compared = 0;
  for (const Pos& p : sampled(positions(), "NM15 (c)")) {
    for (const int depth : depths_of(p)) {
      SearchOptions o = q_options(0, false);
      const Run a = run_search(net1(), p.state, depth, o);
      // Quiescence's other options shape nothing while it is off.
      o.quiescence_captures = 0;
      o.quiescence_evasions = 0;
      o.exchange_test = false;
      const Run b = run_search(net1(), p.state, depth, o);
      const std::string where = p.name + ", depth " + std::to_string(depth);
      if (!same(a.out, b.out)) t5d_test::record_failure(__FILE__, __LINE__, where + ": quiescence's other options changed a search with it off");
      if (a.out.result.value != reference(1).value(p.state, depth, 0)) t5d_test::record_failure(__FILE__, __LINE__, where + ": not the old reference");
      const fractal::SearchCounters& c = a.out.counters;
      if (c.q_nodes + c.q_roots + c.stand_pats + c.checks_spared + c.q_checks_asked + c.q_stores_withheld != 0) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": a q-node counted with quiescence off");
      }
      for (const NodeLog& n : a.nodes) {
        if (n.rep.q != -1 || n.rep.in_check != -1) t5d_test::record_failure(__FILE__, __LINE__, where + ": a q-node with quiescence off");
      }
      ++compared;
    }
  }
  std::printf("  NM15 (c): %zu searches with quiescence off equal to the old reference and unchanged by the other quiescence options\n", compared);
  CHECK(compared > 0);
  CHECK(compared > floor_of(100, 5));
}

// ==== 2. Mates through quiescence ===========================================================================

TEST(quiescence_mates_a_mate_in_one_found_at_depth_one_and_the_mated_q_root) {
  const GameState s = mate_in_one();
  // Quiescence 2: depth 1 proves the mate; the child after Qb7 is a q-root in check with no turn.
  const Run on = run_search(net1(), s, 1, q_options(2, true));
  CHECK(fractal::proves_win(on.out.result));
  CHECK_EQ(on.out.result.value, fractal::mating_at(1));
  CHECK_EQ(on.out.depth, 1);
  check_outcome(on.out, s, "mate in one, quiescence 2");
  const NodeReport* mated = nullptr;
  for (const NodeLog& n : on.nodes) {
    if (n.rep.q == 2 && n.rep.verdict) mated = &n.rep;
  }
  REQUIRE(mated != nullptr);
  CHECK_EQ(mated->in_check, 1);
  CHECK(mated->result == (SearchResult{fractal::mated_at(1), Bound::Exact, true}));
  REQUIRE(mated->stored.has_value());
  CHECK_EQ(mated->stored->depth, fractal::kMaxPly);
  CHECK_EQ(mated->stored->moves_held, 0);
  CHECK(mated->stored->proven);
  check_q_nodes(on.nodes, 1, q_options(2, true), "mate in one, quiescence 2");
  // Quiescence off: depth 1 sees no mate; depth 2 does.
  SearchOptions off = q_options(0, true);
  off.deepen = false;
  const Run one = run_search(net1(), s, 1, off);
  const Run two = run_search(net1(), s, 2, off);
  CHECK(!fractal::proves_win(one.out.result));
  CHECK(fractal::proves_win(two.out.result));
  CHECK_EQ(two.out.result.value, fractal::mating_at(1));
  std::printf("  quiescence 2, depth 1: %d (a win in 1, the q-root mated, its verdict stored at kMaxPly); quiescence off: depth 1 %d, depth 2 %d\n",
              on.out.result.value, one.out.result.value, two.out.result.value);
}

TEST(quiescence_mates_a_capture_turn_that_mates_and_a_quiet_mate_quiescence_does_not_see) {
  // A capture that mates: the q-root (White, after a5) proves a win at distance 1 from it, so the root
  // (Black) a loss at 2 - with the exchange test off; on, the test refuses the capture (Black's king
  // guards h7) and Q sees no mate.
  // The exchange test needs ordering values that rank a pawn below a queen: the bootstrap net's.
  const int ordered = ordered_net();
  REQUIRE(ordered >= 0);
  const Funnel f = capture_mate();
  SearchOptions o = q_options(2, true);
  o.exchange_test = false;
  const Run off_test = run_search(net_of(ordered), f.root, 1, o);
  CHECK(fractal::proves_loss(off_test.out.result));
  CHECK_EQ(off_test.out.result.value, fractal::mated_at(2));
  check_outcome(off_test.out, f.root, "a capture that mates, exchange test off");
  const NodeReport* q_root = node_at(off_test.nodes, 1, 2);
  REQUIRE(q_root != nullptr);
  CHECK_EQ(q_root->in_check, 0);
  CHECK(fractal::proves_win(q_root->result));
  CHECK_EQ(fractal::mate_distance(q_root->result.value) - q_root->ply, 1);
  CHECK(q_root->searched >= 1);
  check_q_nodes(off_test.nodes, ordered, o, "a capture that mates, exchange test off");
  const Run on_test = run_search(net_of(ordered), f.root, 1, q_options(2, true));
  CHECK(!fractal::is_mate_score(on_test.out.result.value));
  CHECK(on_test.out.counters.q_exchange_refusals > 0);
  check_q_nodes(on_test.nodes, ordered, q_options(2, true), "a capture that mates, exchange test on");
  // A quiet mate (Rb8): Q leaves out the attacker's quiet turns, so depth 1 reports no mate; depth 2,
  // whose child is a node of the main search, finds it.
  const Funnel g = quiet_mate();
  const Run d1 = run_search(net1(), g.root, 1, q_options(2, true));
  const Run d2 = run_search(net1(), g.root, 2, q_options(2, true));
  CHECK(!fractal::is_mate_score(d1.out.result.value));
  CHECK(fractal::proves_loss(d2.out.result));
  CHECK_EQ(d2.out.result.value, fractal::mated_at(2));
  check_q_nodes(d2.nodes, 1, q_options(2, true), "a quiet mate, depth 2");
  std::printf("  a capture that mates: the root %d (a loss at 2) with the exchange test off, %d with it on; a quiet mate: depth 1 %d, depth 2 %d\n",
              off_test.out.result.value, on_test.out.result.value, d1.out.result.value, d2.out.result.value);
}

TEST(quiescence_mates_a_mated_score_is_never_reported_from_a_capped_evasion_node) {
  // Every q-node in check whose first evasions were all mated went on past the cap (the guard), and no
  // q-node that skipped an evasion reports a loss. Searched over the suite's positions, quiescence 4
  // (so that an evasion can be mated inside Q), the evasion cap 1, 2 and 4; and the claims held to the
  // reference.
  std::size_t guarded = 0;
  std::size_t capped = 0;
  std::size_t searches = 0;
  // In a sanitiser build's sample, beside every kSanitiserStride-th position: index 82, "a hanging piece",
  // for a q-node in check that went past the cap while mated (the guard).
  for (const Pos& p : sampled(nm15_positions(), "capped evasion nodes", {82})) {
    for (const int cap : {1, 2, 4}) {
      SearchOptions o = q_options(4, true);
      o.quiescence_evasions = cap;
      const Run run = run_search(net1(), p.state, 1, o);
      ++searches;
      const std::string where = q_where(p, 1, 1, o);
      for (const NodeLog& n : run.nodes) {
        const NodeReport& r = n.rep;
        if (r.in_check != 1) continue;
        if (r.searched > static_cast<std::uint64_t>(cap)) {
          ++guarded;
          if (r.end == NodeEnd::EvasionCap && fractal::is_mated_score(r.best)) t5d_test::record_failure(__FILE__, __LINE__, where + ": capped while mated");
        }
        if (r.end == NodeEnd::EvasionCap) {
          ++capped;
          if (fractal::proves_loss(r.result) || fractal::is_mated_score(r.result.value)) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": a loss reported from a capped evasion node");
          }
        }
      }
      check_q_nodes(run.nodes, 1, o, where, true, kNoClaims);  // quiescence 4's claims are NM15's (a)
    }
  }
  drop_qreferences();
  std::printf("  %zu searches: %zu q-nodes in check went past the evasion cap while mated (the guard), %zu stopped at the cap with a turn left\n",
              searches, guarded, capped);
  CHECK(searches > 0);
  // The kinds, in every build: the guard went past the cap, and a q-node stopped at it.
  CHECK(guarded > 0);
  CHECK(capped > 0);
}

// ==== 5. No capture, no generator ============================================================================

TEST(quiescence_no_capture_no_generator_from_the_facts_and_under_scope_none_from_the_moves) {
  // Kings alone, the White king in the open, depth 2: no q-root has a capture, so the only generators
  // built are the main search's (each node of depth 1 or 2 that yielded a turn).
  const GameState kings = fractal_test::single_line(2, {board_of({{"d4", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}})});
  std::size_t no_capture = 0;
  std::uint64_t capture_turns = 0;
  for (const fractal::RelationScope scope : {fractal::RelationScope::AttacksAndDefences, fractal::RelationScope::None}) {
    SearchOptions o = q_options(2, true);
    o.evaluator.scope = scope;
    o.deepen = false;
    const Run run = run_search(net1(), kings, 2, o);
    const std::string where = std::string("kings alone, scope ") + fractal::scope_name(scope);
    std::uint64_t main_generators = 0;
    std::size_t here = 0;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q < 0 && n.rep.yielded > 0) ++main_generators;
      if (n.rep.end != NodeEnd::NoCapture) continue;
      ++here;
      if (n.rep.generator_nodes != 0 || n.rep.yielded != 0) t5d_test::record_failure(__FILE__, __LINE__, where + ": a generator at a node with no capture");
    }
    no_capture += here;
    CHECK_EQ(run.out.counters.generators_built, main_generators);
    CHECK_EQ(run.out.counters.q_no_capture, static_cast<std::uint64_t>(here));
    CHECK(here >= 8);
    check_q_nodes(run.nodes, 1, o, where);
    check_q_counters(run, o, where);
    // Where the opponent has a capture, generators are built below the root: a hanging piece.
    const Run hanging = run_search(net1(), built_named(kHanging), 1, o);
    CHECK(hanging.out.counters.generators_built > 1);
    capture_turns += hanging.out.counters.q_capture_turns;
    check_q_nodes(hanging.nodes, 1, o, std::string(kHanging) + ", scope " + fractal::scope_name(scope));
  }
  // A promotion and no capture anywhere: Q is the evaluation, whatever the promotions - on the
  // reference, and in the search: a q-root of White's with the pawn on b7 and nothing to take, under
  // the full scope (from the facts) and under NONE (from the move list, where a promotion is not a
  // capture: the tests review's R34). It builds no generator and returns its stand-pat.
  const GameState& promo = built_named(kPromotionAlone);
  SearchOptions o = q_options(2, true);
  QReference& ref = qreference(1, ref_of(o));
  CHECK(ref.capture_children(promo).empty());
  CHECK_EQ(ref.q_value(promo, 2, 0), ref.evaluation(promo));
  std::size_t promotion_roots = 0;
  const Funnel f = promotion_no_capture();
  for (const fractal::RelationScope scope : {fractal::RelationScope::AttacksAndDefences, fractal::RelationScope::None}) {
    SearchOptions p = q_options(2, true);
    p.evaluator.scope = scope;
    const Run run = run_search(net1(), f.root, 1, p);
    const NodeReport* q = node_at(run.nodes, 1, 2);
    REQUIRE(q != nullptr);
    const std::string where = std::string("a promotion and no capture, scope ") + fractal::scope_name(scope);
    MoveList moves;
    generate_moves(f.child, moves);
    CHECK(std::any_of(moves.begin(), moves.end(), [](const Move& m) { return m.promotes(); }));
    CHECK(std::none_of(moves.begin(), moves.end(), [](const Move& m) { return m.capture(); }));
    CHECK_EQ(q->in_check, 0);
    CHECK(q->end == NodeEnd::NoCapture);
    CHECK_EQ(q->generator_nodes, std::uint64_t{0});
    CHECK_EQ(run.out.counters.generators_built, std::uint64_t{1});  // the root's own
    REQUIRE(q->stand_pat.has_value());
    CHECK_EQ(q->result.value, *q->stand_pat);
    CHECK_EQ(*q->stand_pat, qreference(1, ref_of(p)).evaluation(f.child));
    check_q_nodes(run.nodes, 1, p, where);
    ++promotion_roots;
  }
  drop_qreferences();
  std::printf("  %zu q-nodes with no capture built no generator, under the full scope and under none (from the move list); where the opponent "
              "has one, %llu capture turns searched; %zu q-roots with a promotion and no capture stood pat\n",
              no_capture, static_cast<unsigned long long>(capture_turns), promotion_roots);
  CHECK(no_capture >= 16);
  CHECK(capture_turns > 0);
  CHECK_EQ(promotion_roots, std::size_t{2});
}

// ==== 6. Check status ========================================================================================

namespace {

struct CheckCount {
  std::size_t searches = 0;
  std::size_t q_asked = 0;
  std::size_t spared = 0;
  std::size_t calls = 0;
};

// The search under the logging seams: every call of in_check is held to the node reports.
void count_checks(const GameState& s, int depth, const SearchOptions& o, const std::string& where, bool none_spared, CheckCount& count) {
  CallLog calls;
  g_calls = &calls;
  SearchSeams seams;
  seams.in_check = &logged_in_check;
  seams.detect_mate = &logged_detect;
  const Run run = run_search(net1(), s, depth, o, seams);
  g_calls = nullptr;
  ++count.searches;
  std::size_t asked = 0;
  std::size_t spared = 0;
  std::size_t main_verdicts = 0;
  for (const NodeLog& n : run.nodes) {
    const NodeReport& r = n.rep;
    if (r.q < 0) {
      if (r.verdict) ++main_verdicts;
      continue;
    }
    if (r.check_spared) ++spared;
    if (r.in_check != -1 && !r.check_spared) ++asked;
    if (none_spared && r.q >= 1 && r.end != NodeEnd::Refused && r.end != NodeEnd::TableCut && (r.check_spared || r.in_check == -1)) {
      t5d_test::record_failure(__FILE__, __LINE__, where + ": in_check not asked at a q-node with turns left");
    }
  }
  const fractal::SearchCounters& c = run.out.counters;
  const auto expect = [&](std::uint64_t got, std::uint64_t want, const char* what) {
    if (got != want) t5d_test::record_failure(__FILE__, __LINE__, where + ": " + what + " " + std::to_string(got) + ", expected " + std::to_string(want));
  };
  expect(c.q_checks_asked, asked, "q_checks_asked against the reports");
  expect(c.checks_spared, spared, "checks_spared against the reports");
  expect(c.checks_asked, c.q_checks_asked + main_verdicts, "checks_asked against the q-nodes' and the verdicts'");
  expect(calls.checks.size(), c.checks_asked, "calls of in_check against checks_asked");
  // Every q-node with turns left that reached its check status either spared or asked.
  std::uint64_t reached = 0;
  for (const NodeLog& n : run.nodes) {
    if (n.rep.q >= 1 && n.rep.end != NodeEnd::Refused && n.rep.end != NodeEnd::TableCut) ++reached;
  }
  expect(c.q_checks_asked + c.checks_spared, reached, "checks asked and spared against the q-nodes with turns left");
  check_q_nodes(run.nodes, 1, o, where, false, kNoClaims);  // the seam is t5d::in_check, logged; the claims are NM15's
  count.q_asked += asked;
  count.spared += spared;
  count.calls += calls.checks.size();
}

}  // namespace

TEST(quiescence_check_status_no_flag_no_check_and_asked_wherever_the_flag_does_not_cover) {
  CheckCount defaults;
  CheckCount uncovered;
  CheckCount alone;
  for (const Pos& p : sampled(nm15_positions(), "check status")) {
    const bool default_rules = p.state.rules() == t5d::RuleOptions{};
    // The defaults: "no flag, no check" is held at every q-node (check_q_nodes); under rules that are
    // not the defaults (the four promotion pieces), in_check is asked at every q-node with turns left.
    count_checks(p.state, 1, q_options(2, true), p.name, !default_rules, default_rules ? defaults : uncovered);
    // Under the scope NONE, at every q-node with turns left.
    SearchOptions none = q_options(2, true);
    none.evaluator.scope = fractal::RelationScope::None;
    count_checks(p.state, 1, none, p.name + ", scope none", true, uncovered);
    // Under ATTACKS ALONE the flags are the full reading's (search.hpp, "Check status"): the flag covers
    // check under the default rules, and "no flag, no check" is held at every q-node (check_q_nodes).
    SearchOptions attacks = q_options(2, true);
    attacks.evaluator.scope = fractal::RelationScope::AttacksAlone;
    count_checks(p.state, 1, attacks, p.name + ", attacks alone", !default_rules, default_rules ? alone : uncovered);
  }
  drop_qreferences();
  std::printf("  default rules and scope: %zu searches, %zu checks spared (each not a check), %zu asked; attacks alone: %zu searches, %zu "
              "spared, %zu asked; rules or scope the flag does not cover: %zu searches, %zu asked, %zu spared\n",
              defaults.searches, defaults.spared, defaults.q_asked, alone.searches, alone.spared, alone.q_asked, uncovered.searches,
              uncovered.q_asked, uncovered.spared);
  CHECK(defaults.spared > 0);
  CHECK(alone.spared > 0);
  CHECK(uncovered.q_asked > 0);
  CHECK_EQ(uncovered.spared, std::size_t{0});
  CHECK(defaults.q_asked > 0);  // a kind: a check asked under the defaults
  // The floors.
  CHECK(defaults.spared > floor_of(100, 300));
  CHECK(alone.spared > floor_of(100, 300));
  CHECK(uncovered.q_asked > floor_of(100, 300));
}

// ==== 7. The caps ============================================================================================

TEST(quiescence_caps_eight_capture_turns_part_of_q_and_four_evasions_a_skip) {
  std::size_t checked = 0;
  // More than eight capture turns: eight searched, not a skip; with the cap off, every one.
  {
    const Funnel f = many_captures();
    for (const int cap : {8, 0}) {
      SearchOptions o = q_options(2, true);
      o.quiescence_captures = cap;
      const Run run = run_search(net1(), f.root, 1, o);
      const NodeReport* q = node_at(run.nodes, 1, 2);
      REQUIRE(q != nullptr);
      CHECK_EQ(q->in_check, 0);
      CHECK(!q->skipped);
      if (cap == 8) {
        CHECK(q->end == NodeEnd::CaptureCap);
        CHECK_EQ(q->searched, std::uint64_t{8});
        CHECK(q->capped);
      } else {
        CHECK(q->end != NodeEnd::CaptureCap);
        CHECK_EQ(q->searched, std::uint64_t{9});
      }
      CHECK(q->result.proven);
      check_q_nodes(run.nodes, 1, o, std::string("more than eight capture turns, cap ") + std::to_string(cap));
      ++checked;
    }
  }
  // A promotion and three captures: four capture turns, all under the cap, one promotion kind of four.
  {
    const Funnel f = promotion_and_captures();
    const SearchOptions o = q_options(2, true);
    const Run run = run_search(net1(), f.root, 1, o);
    const NodeReport* q = node_at(run.nodes, 1, 2);
    REQUIRE(q != nullptr);
    CHECK_EQ(q->searched, std::uint64_t{4});
    CHECK(q->end == NodeEnd::CaptureBandEnd || q->end == NodeEnd::Exhausted);
    CHECK(!q->skipped);
    check_q_nodes(run.nodes, 1, o, "a promotion and three captures");
    ++checked;
  }
  // More than four evasions: four searched, the fifth pulled and left: a skip, LOWER or NONE. With the
  // cap off, every evasion, exact.
  {
    const Funnel f = many_evasions();
    for (const int cap : {4, 0}) {
      SearchOptions o = q_options(2, true);
      o.quiescence_evasions = cap;
      const Run run = run_search(net1(), f.root, 1, o);
      const NodeReport* q = node_at(run.nodes, 1, 2);
      REQUIRE(q != nullptr);
      CHECK_EQ(q->in_check, 1);
      CHECK(!q->stand_pat.has_value());
      if (cap == 4) {
        CHECK(q->end == NodeEnd::EvasionCap);
        CHECK_EQ(q->searched, std::uint64_t{4});
        CHECK_EQ(q->yielded, std::uint64_t{5});
        CHECK(q->skipped);
        CHECK(q->result.bound == Bound::Lower || q->result.bound == Bound::None);
        CHECK_EQ(run.out.counters.q_evasion_caps, std::uint64_t{1});
      } else {
        CHECK_EQ(q->searched, std::uint64_t{8});
        CHECK(q->end == NodeEnd::Exhausted);
        CHECK(!q->skipped);
        CHECK(q->result.bound == Bound::Exact && q->result.proven);
      }
      check_q_nodes(run.nodes, 1, o, std::string("eight evasions, cap ") + std::to_string(cap));
      ++checked;
    }
  }
  // Exactly four evasions: four searched, the extra pull finds none, no skip.
  {
    const Funnel f = four_evasions();
    const SearchOptions o = q_options(2, true);
    const Run run = run_search(net1(), f.root, 1, o);
    const NodeReport* q = node_at(run.nodes, 1, 2);
    REQUIRE(q != nullptr);
    CHECK_EQ(q->in_check, 1);
    CHECK_EQ(q->searched, std::uint64_t{4});
    CHECK(q->end == NodeEnd::Exhausted);
    CHECK(!q->skipped);
    CHECK(q->result.bound == Bound::Exact && q->result.proven);
    CHECK_EQ(run.out.counters.q_evasion_extra_pulls, std::uint64_t{1});
    CHECK_EQ(run.out.counters.q_evasion_caps, std::uint64_t{0});
    check_q_nodes(run.nodes, 1, o, "four evasions");
    ++checked;
  }
  drop_qreferences();
  std::printf("  %zu q-roots: nine capture turns, eight searched at the cap (no skip) and nine with it off; a promotion and three captures, four "
              "searched; eight evasions, four searched and a skip (all with the cap off); four evasions, four searched, no skip\n",
              checked);
  CHECK_EQ(checked, std::size_t{6});
}

// ==== 8. The table at the horizon ===========================================================================

TEST(quiescence_table_the_q_root_stores_and_probes_and_its_entries) {
  std::size_t checked = 0;
  // A q-root stores depth 0 with the static evaluation (check_q_nodes holds it equal to a fresh one),
  // or a mated verdict at kMaxPly; nothing below it stores; and no q-node replays a hint.
  QTally stores;
  // In a sanitiser build's sample, beside every kSanitiserStride-th position: index 82, "a hanging piece",
  // for a mated verdict stored.
  for (const Pos& p : sampled(nm15_positions(), "the table's stores", {82})) {
    const SearchOptions o = q_options(2, true);
    const Run run = run_search(net1(), p.state, 2 <= static_cast<int>(q_depths(p).size()) ? 2 : 1, o);
    // The rules of the table at the horizon at every node; the claims are NM15's.
    stores.add(check_q_nodes(run.nodes, 1, o, p.name + ", the table", true, kNoClaims));
    check_q_counters(run, o, p.name + ", the table");
  }
  CHECK(stores.q_root_stores > 0);
  CHECK(stores.verdict_stores > 0);  // a kind: a mated verdict stored
  CHECK(stores.q_root_stores > floor_of(100, 400));
  // Planted entries, under every child's key of a root with several turns: a deeper entry (depth 1, its
  // value the reference's, EXACT) cuts a q-root that is not a PV node as a deeper cut of depth 1; a
  // stalemate's form cuts only as a deeper cut of depth 1; a mated verdict's as a verdict; an entry of
  // depth 3 and bound NONE cuts nothing, and the q-root withholds its store over it.
  const GameState root = built_named(kHanging);
  const std::vector<GameState> children = successors_with_a_turn(root);
  REQUIRE(children.size() > 3);
  const SearchOptions o = q_options(2, true);
  enum Plant { kDeeper, kStalemate, kMated, kNone };
  for (const Plant plant : {kDeeper, kStalemate, kMated, kNone}) {
    auto table = std::make_shared<TranspositionTable>(std::size_t{1} << 12);
    {
      SearchOptions bind = o;
      const Search binder(net1(), bind, {}, table);
      (void)binder;
    }
    QReference& ref = qreference(1, ref_of(o));
    for (const GameState& c : children) {
      fractal::TableEntry e;
      switch (plant) {
        case kDeeper:
          e.value = fractal::value_to_table(ref.value(c, 1, 1), 1);  // a mate relative to the node at ply 1
          e.bound = Bound::Exact;
          e.proven = true;
          e.depth = 1;
          break;
        case kStalemate:
          e.value = 0;
          e.bound = Bound::Exact;
          e.proven = true;
          e.depth = fractal::kMaxPly;
          break;
        case kMated:
          e.value = fractal::value_to_table(fractal::mated_at(1), 1);
          e.bound = Bound::Exact;
          e.proven = true;
          e.depth = fractal::kMaxPly;
          break;
        case kNone:
          e.value = 0;
          e.bound = Bound::None;
          e.proven = false;
          e.depth = 3;
          break;
      }
      (void)table->store(c.zobrist(), e);
    }
    std::vector<NodeLog> log;
    SearchOptions run_o = o;
    run_o.deepen = false;
    run_o.new_generation = false;
    Search search(net1(), run_o, [&log] {
      SearchSeams s;
      s.on_node = [&log](const NodeReport& r) {
        log.push_back({*r.state, r});
        log.back().rep.state = nullptr;
      };
      return s;
    }(), table);
    const SearchOutcome out = search.run(root, 1);
    std::size_t cuts = 0;
    std::size_t withheld = 0;
    for (const NodeLog& n : log) {
      const NodeReport& r = n.rep;
      if (r.q != 2) continue;
      if (r.table_cut) {
        ++cuts;
        const int want = plant == kMated ? fractal::kMaxPly : 1;
        if (r.claim_depth != want) t5d_test::record_failure(__FILE__, __LINE__, "a planted entry's cut with claim depth " + std::to_string(r.claim_depth));
        if (r.pv) t5d_test::record_failure(__FILE__, __LINE__, "a cut at a PV q-root");
      }
      if (r.store_withheld) ++withheld;
      if (plant == kNone && r.stored) t5d_test::record_failure(__FILE__, __LINE__, "a q-root stored over a deeper entry");
    }
    const std::string name = plant == kDeeper ? "a deeper entry" : plant == kStalemate ? "a stalemate's" : plant == kMated ? "a mated verdict's" : "a deeper entry of bound none";
    if (plant == kNone) {
      CHECK_EQ(cuts, std::size_t{0});
      CHECK(withheld > 0);
      CHECK_EQ(out.counters.q_stores_withheld, withheld);
      for (const GameState& c : children) {
        const std::optional<fractal::TableEntry> e = table->probe(c.zobrist());
        if (!e || e->depth != 3) t5d_test::record_failure(__FILE__, __LINE__, "the deeper entry was not kept");
      }
    } else {
      CHECK(cuts > 0);
      CHECK_EQ(out.counters.table_cuts_deeper, plant == kMated ? std::uint64_t{0} : static_cast<std::uint64_t>(cuts));
    }
    // A verdict's entry is never replaced by a q-root's depth-0 result: the PV q-root, which no entry
    // cuts, withholds its store over it (ruling 31; the soundness review's FS).
    if (plant == kStalemate || plant == kMated) {
      CHECK(withheld > 0);
      for (const GameState& c : children) {
        const std::optional<fractal::TableEntry> e = table->probe(c.zobrist());
        if (!e || e->depth != fractal::kMaxPly) t5d_test::record_failure(__FILE__, __LINE__, name + ": a verdict's entry replaced");
      }
    }
    // The cut q-roots' claims are of depth 1, held to the reference; the root's is of a tree that
    // mixes depths (a deeper cut below it), which no single reference value is, so it is not held.
    if (plant == kDeeper) check_q_nodes(log, 1, o, "planted deeper entries", true, 1);
    std::printf("  %s under every child's key: %zu q-roots cut, %llu deeper cuts, %zu stores withheld\n", name.c_str(), cuts,
                static_cast<unsigned long long>(out.counters.table_cuts_deeper), withheld);
    ++checked;
  }
  drop_qreferences();
  std::printf("  %zu q-root stores at depth 0 with the static evaluation, %zu mated verdicts stored; none below a q-root\n", stores.q_root_stores,
              stores.verdict_stores);
  CHECK_EQ(checked, std::size_t{4});
  // A LOWER entry worth exactly beta cuts a q-root that is not a PV node (the verifier's V10). The
  // root searched once from an empty table gives its first q-root's value v; every later q-root is
  // then searched with the null window whose beta is v. Planted under each later child's key, a LOWER
  // entry of depth 1 worth v cuts each of them as a table cut of value v.
  {
    const auto logged = [&root, &o](std::shared_ptr<TranspositionTable> table) {
      std::vector<NodeLog> log;
      SearchOptions run_o = o;
      run_o.deepen = false;
      run_o.new_generation = false;
      Search search(net1(), run_o, [&log] {
        SearchSeams s;
        s.on_node = [&log](const NodeReport& r) {
          log.push_back({*r.state, r});
          log.back().rep.state = nullptr;
        };
        return s;
      }(), table);
      (void)search.run(root, 1);
      return log;
    };
    const auto bound_table = [&o] {
      auto table = std::make_shared<TranspositionTable>(std::size_t{1} << 12);
      const Search binder(net1(), o, {}, table);
      (void)binder;
      return table;
    };
    const std::vector<NodeLog> first_run = logged(bound_table());
    const NodeLog* first = nullptr;
    for (const NodeLog& n : first_run) {
      if (n.rep.q == 2 && first == nullptr) first = &n;
    }
    REQUIRE(first != nullptr);
    const fractal::Value v = first->rep.result.value;
    auto table = bound_table();
    std::size_t planted = 0;
    for (const GameState& c : children) {
      if (c == first->state) continue;
      fractal::TableEntry e;
      e.value = fractal::value_to_table(v, 1);
      e.bound = Bound::Lower;
      e.proven = false;
      e.depth = 1;
      (void)table->store(c.zobrist(), e);
      ++planted;
    }
    const std::vector<NodeLog> second_run = logged(table);
    std::size_t cut_at_beta = 0;
    for (const NodeLog& n : second_run) {
      const NodeReport& r = n.rep;
      if (r.q != 2 || n.state == first->state) continue;
      if (r.beta != v) t5d_test::record_failure(__FILE__, __LINE__, "a later q-root searched with another beta");
      if (!r.table_cut || r.result.value != v || r.result.bound != Bound::Lower) {
        t5d_test::record_failure(__FILE__, __LINE__, "a LOWER entry worth exactly beta did not cut its q-root at that value");
      } else {
        ++cut_at_beta;
      }
    }
    CHECK(planted > 3);
    CHECK_EQ(cut_at_beta, planted);
    std::printf("  a LOWER entry worth exactly beta (%d) under each of %zu later children's keys: %zu q-roots cut at that value\n", v, planted,
                cut_at_beta);
  }
}

// ==== 9. The depth bound ======================================================================================

TEST(quiescence_depth_bound_kmaxply_less_the_quiescence_turns) {
  const GameState s = mate_in_one();
  std::size_t refused = 0;
  for (int q = 0; q <= fractal::kMaxQuiescence; ++q) {
    SearchOptions o = q_options(q, true);
    Search search(net1(), o);
    CHECK_EQ(search.max_depth(), fractal::kMaxPly - q);
    try {
      (void)search.run(s, fractal::kMaxPly - q + 1);
    } catch (const std::invalid_argument&) {
      ++refused;
    }
    // The deepest depth accepted: deepening ends at the proven mate of iteration 1.
    const SearchOutcome out = search.run(s, fractal::kMaxPly - q);
    CHECK(fractal::proves_win(out.result));
  }
  // A mate at the deepest ply a q-node may lie at keeps its form.
  CHECK(fractal::is_mate_score(fractal::mated_at(fractal::kMaxPly)));
  CHECK_EQ(fractal::mate_distance(fractal::mated_at(fractal::kMaxPly)), fractal::kMaxPly);
  CHECK_EQ(fractal::value_from_table(fractal::value_to_table(fractal::mated_at(fractal::kMaxPly), fractal::kMaxPly), fractal::kMaxPly),
           std::optional<int>(fractal::mated_at(fractal::kMaxPly)));
  std::printf("  depth kMaxPly - q + 1 refused for q = 0 to %d (%zu), kMaxPly - q accepted (Search::max_depth()); a mate at ply kMaxPly keeps its form\n",
              fractal::kMaxQuiescence, refused);
  CHECK_EQ(refused, static_cast<std::size_t>(fractal::kMaxQuiescence + 1));
}

// ==== 10. Determinism and the node limit ======================================================================

TEST(quiescence_determinism_and_a_sweep_of_node_limits) {
  std::size_t twice = 0;
  std::size_t limited = 0;
  std::size_t rooted = 0;
  QTally all;
  std::vector<Pos> cases;
  for (const char* name : {kHanging, kDefended, kTwoMandatory, kEnPassant}) cases.push_back({name, built_named(name)});
  cases.push_back({"funnel: eight evasions", many_evasions().root});
  cases.push_back({"mate in one", mate_in_one()});
  // Every build: all six positions, each searched twice unlimited. A sanitiser build: a sample of each
  // one's node limits (sampled, every kSanitiserLimitStride-th from the first).
  for (const Pos& p : cases) {
    const SearchOptions o = q_options(2, true);
    const Run a = run_search(net1(), p.state, 2, o);
    const Run b = run_search(net1(), p.state, 2, o);
    if (!same(a.out, b.out)) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": the same search twice differs");
    ++twice;
    // The unlimited search's every claim against the reference; each limited one's root against it.
    all.add(check_q_nodes(a.nodes, 1, o, p.name + ", unlimited"));
    check_q_counters(a, o, p.name + ", unlimited");
    QReference& ref = qreference(1, ref_of(o));
    const std::uint64_t whole = a.out.counters.nodes;
    const std::uint64_t stride = whole <= 60 ? 1 : whole / 40;
    std::vector<std::uint64_t> limits;
    for (std::uint64_t n = 1; n <= whole; n += stride) limits.push_back(n);
    const std::string what = p.name + ": node limits";
    for (const std::uint64_t n : sampled(limits, what.c_str())) {
      SearchOptions l = o;
      l.node_limit = n;
      const Run run = run_search(net1(), p.state, 2, l);
      const std::string where = p.name + ", node limit " + std::to_string(n);
      ++limited;
      if (!run.out.turn) t5d_test::record_failure(__FILE__, __LINE__, where + ": no turn");
      check_outcome(run.out, p.state, where);
      if (run.out.stopped && fractal::proves_loss(run.out.result)) t5d_test::record_failure(__FILE__, __LINE__, where + ": a stopped search proved a loss");
      if (fractal::proves_win(run.out.result) && !fractal::proves_win(a.out.result)) {
        t5d_test::record_failure(__FILE__, __LINE__, where + ": a win the unlimited search does not hold");
      }
      // The outcome's proven claim is of the depth it is from (an earlier complete iteration's, or an
      // interrupted one's), held to the reference at that depth.
      if (run.out.result.proven && run.out.depth >= 1) {
        try {
          ref.limit(4 * kQRefCap);
          const std::string bad = claim_failure(run.out.result, ref.value(p.state, run.out.depth, 0));
          if (!bad.empty()) t5d_test::record_failure(__FILE__, __LINE__, where + ": a false claim at the root: " + bad);
          ++rooted;
        } catch (const RefTooBig&) {
        }
      }
      // Every node's rules; the claims of the nodes below the root are the unlimited search's kind.
      (void)check_q_nodes(run.nodes, 1, l, where, true, kNoClaims);
    }
    drop_qreferences();  // one position's memo at a time
  }
  std::printf("  %zu searches the same twice, %zu proven claims of theirs true; %zu searches under node limits, every outcome a legal turn, %zu "
              "proven root claims true of the depth they are from\n",
              twice, all.claims, limited, rooted);
  CHECK_EQ(twice, std::size_t{6});  // all six positions in every build
  CHECK(rooted > 0);              // a kind: a proven root claim under a node limit
  // The floor: 221 searches under node limits in Release; 58, 38 and 31 at every 4th, 6th and 8th.
  CHECK(limited > floor_of(150, 28));
}

// ==== 11. The switches ========================================================================================

TEST(quiescence_switches_off_has_no_q_node_plain_has_none_and_on_changes_the_search) {
  // quiescence_turns 0 has no q-node (that it reproduces the driver node for node is held by the driver's
  // pins, with quiescence 0 in its options, and by fractal-searchcheck --quiescence 0); plain() has
  // quiescence off; and turning quiescence on changes the search, its q-nodes counted.
  std::size_t changed = 0;
  std::size_t compared = 0;
  for (const Pos& p : sampled(positions(), "the switches")) {
    SearchOptions off = q_options(0, true);
    const Run a = run_search(net1(), p.state, 1, off);
    SearchOptions plain_q = SearchOptions::plain();
    CHECK_EQ(plain_q.quiescence_turns, 0);
    const Run on = run_search(net1(), p.state, 1, q_options(2, true));
    if (on.out.turn && on.out.counters.q_nodes == 0) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": quiescence on, a turn, and no q-node");
    if (!(on.out.counters.nodes == a.out.counters.nodes && on.out.result == a.out.result)) ++changed;
    for (const NodeLog& n : a.nodes) {
      if (n.rep.q != -1) t5d_test::record_failure(__FILE__, __LINE__, p.name + ": a q-node with quiescence off");
    }
    ++compared;
  }
  std::printf("  %zu positions: quiescence off has no q-node; on, %zu searches differ from the driver's\n", compared, changed);
  CHECK(changed > 0);
}


// ==== The reviews' cases (docs/gates/G1c-quiescence.md, "The reviews") ===========================================

TEST(quiescence_the_budget_rule_at_q_nodes_generators_stopped_and_failed_and_the_detector) {
  // The soundness review's probe: every generator's budget at 1 node and 2 positions held; the same
  // with the detector starved (1 node, 1 position); and, budgets as default, every third generator
  // throwing at its next(). Depth 1, a node limit of 3,000, over NM15's positions. Every rule and every
  // proven claim held to the reference (check_q_nodes): a q-node whose generator stopped or failed
  // skipped, in check it went to the detector, and its fallback claimed nothing.
  // Under each setting (0: generators starved; 1: the detector too; 2: every third generator throwing).
  std::array<std::size_t, 3> stopped{};
  std::array<std::size_t, 3> failed{};
  std::array<std::size_t, 3> detector{};
  std::size_t witnesses = 0;
  std::size_t searches = 0;
  QTally all;
  // In a sanitiser build's sample, beside every kSanitiserStride-th position: index 93, "funnel: eight
  // evasions", for a q-node in check sent to the detector under settings 0 and 1.
  const std::vector<Pos> sample = sampled(nm15_positions(), "the budget rule", {93});
  for (int variant = 0; variant < 3; ++variant) {
    for (const Pos& p : sample) {
      SearchOptions o = q_options(2, true);
      o.node_limit = 3000;
      SearchSeams seams;
      if (variant <= 1) {
        o.generator_nodes = 1;
        o.generator_stored = 2;
      }
      if (variant == 1) {
        o.detector_nodes = 1;
        o.detector_stored = 1;
      }
      if (variant == 2) {
        seams.on_generator = [](fractal::GeneratorPoint point, std::uint64_t id, const GameState&) {
          if (point == fractal::GeneratorPoint::Next && id % 3 == 0) throw std::runtime_error("test: every third generator throws");
        };
      }
      const Run run = run_search(net1(), p.state, 1, o, seams);
      ++searches;
      const std::string where = p.name + ", budget variant " + std::to_string(variant);
      check_outcome(run.out, p.state, where);
      all.add(check_q_nodes(run.nodes, 1, o, where));
      check_q_counters(run, o, where);
      for (const NodeLog& n : run.nodes) {
        const NodeReport& r = n.rep;
        if (r.q < 1) continue;
        const auto v = static_cast<std::size_t>(variant);
        if (r.end == NodeEnd::Stopped) ++stopped[v];
        if (r.end == NodeEnd::Failed) ++failed[v];
        if (r.in_check == 1 && r.detector) ++detector[v];
        if (r.witness) ++witnesses;
        if ((r.end == NodeEnd::Stopped || r.end == NodeEnd::Failed) && !r.skipped && !r.verdict) {
          t5d_test::record_failure(__FILE__, __LINE__, where + ": a q-node whose generator stopped or failed without a skip");
        }
      }
    }
    drop_qreferences();
  }
  std::printf("  %zu searches under starved or throwing generators: q-nodes stopped %zu, %zu and %zu, failed %zu, %zu and %zu, in check "
              "to the detector %zu, %zu and %zu, under the three settings (%zu witnesses searched); %zu proven claims true (%zu past the cap)\n",
              searches, stopped[0], stopped[1], stopped[2], failed[0], failed[1], failed[2], detector[0], detector[1], detector[2], witnesses,
              all.claims, all.too_big);
  // The kinds, in every build: under the starved budgets q-nodes stopped, under the throwing generators
  // they failed, and under each setting a q-node in check went to the detector.
  CHECK(stopped[0] > 0);
  CHECK(stopped[1] > 0);
  CHECK(failed[2] > 0);
  CHECK(detector[0] > 0);
  CHECK(detector[1] > 0);
  CHECK(detector[2] > 0);
  CHECK(all.claims > 0);
}

namespace {

// The detector seam of the mated q-root's case: the real detector, but a terminated proof of no legal
// turn reads as Stalemate whichever it is (the q-node holds its check status already: search.hpp, "The
// horizon"); and at `witness_at`, the turn `witness` as an Ongoing verdict's witness.
struct DetectorSeam {
  GameState witness_at;
  std::vector<Move> witness;
};
inline DetectorSeam* g_detector_seam = nullptr;

MateResult seam_detect(const GameState& s, Detector d, const SearchBudget& b) {
  if (g_detector_seam != nullptr && s == g_detector_seam->witness_at) {
    MateResult r;
    r.verdict = t5d::Outcome::Ongoing;
    r.witness = g_detector_seam->witness;
    r.stats.exhaustive = true;
    return r;
  }
  MateResult r = detect_mate(s, d, b);
  if (r.verdict == t5d::Outcome::Checkmate) r.verdict = t5d::Outcome::Stalemate;
  return r;
}

}  // namespace

TEST(quiescence_the_detector_at_a_q_node_in_check_its_witness_and_its_verdict) {
  // The tests review's finding 2. (1) The funnel whose q-root is in check (eight evasions), every
  // generator at 1 node: the root's generator and the q-root's stop before a turn; the q-root asks the
  // detector, searches its witness (one turn, a skip) and returns that turn's worth, LOWER or NONE.
  SearchOptions o = q_options(2, true);
  o.generator_nodes = 1;
  o.generator_stored = 2;
  {
    const Funnel f = many_evasions();
    const Run run = run_search(net1(), f.root, 1, o);
    const NodeReport* q = node_at(run.nodes, 1, 2);
    REQUIRE(q != nullptr);
    CHECK_EQ(q->in_check, 1);
    CHECK(q->end == NodeEnd::Stopped);
    CHECK_EQ(q->yielded, std::uint64_t{0});
    CHECK(q->detector);
    CHECK(q->witness);
    CHECK_EQ(q->searched, std::uint64_t{1});
    CHECK(q->skipped);
    CHECK(!q->verdict);
    const NodeReport* child = node_at(run.nodes, 2, 1);
    REQUIRE(child != nullptr);
    CHECK_EQ(q->best, -child->result.value);
    CHECK_EQ(q->result.value, q->best);
    CHECK(q->result.bound == Bound::Lower || q->result.bound == Bound::None);
    CHECK_EQ(run.out.counters.witnesses_searched, std::uint64_t{2});  // the root's and the q-root's
    check_q_nodes(run.nodes, 1, o, "eight evasions, generators at 1 node");
    std::printf("  a q-root in check, its generator stopped: the detector asked, its witness searched (worth %d), the result %s %d\n", q->best,
                fractal::bound_name(q->result.bound), q->result.value);
  }
  // (2) A mated q-root under the same budget: the mate in one, whose root's detector names the mating
  // turn as its witness (a seam: the root's generator stops too, and a detector's witness is whichever
  // legal turn it finds first), and whose detector, at the mated q-root, says Stalemate for its proof of
  // no legal turn. The q-root in check reads it as mated at its ply, EXACT and proven, and stores a
  // verdict's entry; the root proves the win in 1.
  {
    const GameState root = mate_in_one();
    std::optional<GeneratedTurn> mating;
    const Neutral neutral;
    TurnGenerator gen(root, neutral, TurnUnit::Successors);
    while (std::optional<GeneratedTurn> t = gen.next()) {
      const Neutral n2;
      TurnGenerator below(t->result, n2, TurnUnit::Successors);
      if (!below.next() && below.exhausted() && in_check(t->result)) mating = t;
    }
    REQUIRE(mating.has_value());
    DetectorSeam seam{root, mating->moves};
    g_detector_seam = &seam;
    SearchSeams seams;
    seams.detect_mate = &seam_detect;
    // The mated q-root's own generator throws, so that its detector decides (with 1 node a generator
    // may still prove a position with no turn exhausted).
    const GameState mated = mating->result;
    seams.on_generator = [mated](fractal::GeneratorPoint point, std::uint64_t, const GameState& s) {
      if (point != fractal::GeneratorPoint::Threw && s == mated) throw std::runtime_error("test: the mated q-root's generator throws");
    };
    const Run run = run_search(net1(), root, 1, o, seams);
    g_detector_seam = nullptr;
    const NodeReport* q = nullptr;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.q == 2 && n.state == mated) q = &n.rep;
    }
    REQUIRE(q != nullptr);
    CHECK_EQ(q->in_check, 1);
    CHECK(q->detector);
    CHECK(q->verdict);
    CHECK(q->result == (SearchResult{fractal::mated_at(1), Bound::Exact, true}));
    REQUIRE(q->stored.has_value());
    CHECK_EQ(q->stored->depth, fractal::kMaxPly);
    CHECK_EQ(q->stored->moves_held, 0);
    CHECK(q->stored->proven);
    CHECK(fractal::proves_win(run.out.result));
    CHECK_EQ(run.out.result.value, fractal::mating_at(1));
    check_q_nodes(run.nodes, 1, o, "a mated q-root, its detector deciding", true);
    std::printf("  a mated q-root whose generator failed: the detector's proof of no turn read as mated at ply %d (%d), a verdict's entry stored; "
                "the root %d\n",
                q->ply, q->result.value, run.out.result.value);
  }
}

TEST(quiescence_counters_exchange_refusals_on_a_built_position_and_every_counter_named_once) {
  // q_exchange_refusals counts, at each q-node that made its scorer, the captures that are not
  // promotions and that the exchange test refuses (search.hpp, "The exchange test"). Held on a funnel
  // whose q-root has a promoting capture the test refuses: White's pawn b7 can take the rook a8 (boxed in
  // by Black's pawns a7 and b8) promoting; under ATTACKS ALONE every victim is taken as defended, and
  // test net 1 values a rook below a pawn. The reference counts the refusals of every such q-node.
  const OrderingValues& ov = ordering_of(1);
  REQUIRE(value_of(ov, PieceKind::Rook) < value_of(ov, PieceKind::Pawn));
  const Funnel f = funnel({{"a1", pc(PieceKind::King, W)}, {"b7", pc(PieceKind::Pawn, W)}},
                          {{"a8", pc(PieceKind::Rook, B)}, {"a7", pc(PieceKind::Pawn, B)}, {"b8", pc(PieceKind::Pawn, B)}});
  SearchOptions o = q_options(2, true);
  o.evaluator.scope = RelationScope::AttacksAlone;
  const Run run = run_search(net1(), f.root, 1, o);
  RefQuiescence rq;
  rq.scope = RelationScope::AttacksAlone;
  std::uint64_t want = 0;
  std::size_t promoting_refused = 0;
  std::size_t scorers = 0;
  for (const NodeLog& n : run.nodes) {
    const NodeReport& r = n.rep;
    if (r.q < 1 || r.in_check != 0) continue;
    if (r.end == NodeEnd::StandPatCut || r.end == NodeEnd::NoCapture || r.end == NodeEnd::TableCut || r.end == NodeEnd::Refused) continue;
    ++scorers;
    MoveList moves;
    generate_moves(n.state, moves);
    const std::vector<RelationFact> facts = ref_facts(n.state, rq.scope);
    for (const Move& m : moves) {
      if (!m.capture() || ref_qualifies(m, facts, ov, rq)) continue;
      if (m.promotes()) {
        ++promoting_refused;
      } else {
        ++want;
      }
    }
  }
  CHECK_EQ(run.out.counters.q_exchange_refusals, want);
  CHECK(scorers > 0);
  CHECK(promoting_refused > 0);
  check_q_nodes(run.nodes, 1, o, "exchange refusals, attacks alone", true, kNoClaims);
  check_q_counters(run, o, "exchange refusals, attacks alone");
  // A capture that is no promotion, refused (the verifier's finding 4, so that a counter that never
  // counts fails here): White's queen b3 can take Black's pawn d5, which the pawn e6 defends; the
  // pawns d4 and e5 block Black's, so the funnel holds. Under the full scope and the bootstrap net's
  // values (a queen dearer than a pawn) the test refuses Qxd5 at the q-root.
  const int ordered = ordered_net();
  REQUIRE(ordered >= 0);
  const Funnel g = funnel({{"a1", pc(PieceKind::King, W)}, {"b3", pc(PieceKind::Queen, W)}, {"d4", pc(PieceKind::Pawn, W)}, {"e5", pc(PieceKind::Pawn, W)}},
                          {{"d5", pc(PieceKind::Pawn, B)}, {"e6", pc(PieceKind::Pawn, B)}});
  const SearchOptions full = q_options(2, true);
  const Run plain_run = run_search(net_of(ordered), g.root, 1, full);
  const OrderingValues& ovo = ordering_of(ordered);
  const RefQuiescence rfull;
  std::uint64_t want_plain = 0;
  for (const NodeLog& n : plain_run.nodes) {
    const NodeReport& r = n.rep;
    if (r.q < 1 || r.in_check != 0) continue;
    if (r.end == NodeEnd::StandPatCut || r.end == NodeEnd::NoCapture || r.end == NodeEnd::TableCut || r.end == NodeEnd::Refused) continue;
    MoveList moves;
    generate_moves(n.state, moves);
    const std::vector<RelationFact> facts = ref_facts(n.state, rfull.scope);
    for (const Move& m : moves) {
      if (m.capture() && !m.promotes() && !ref_qualifies(m, facts, ovo, rfull)) ++want_plain;
    }
  }
  CHECK(want_plain > 0);
  CHECK_EQ(plain_run.out.counters.q_exchange_refusals, want_plain);
  check_q_nodes(plain_run.nodes, ordered, full, "exchange refusals, a defended pawn", true, kNoClaims);
  check_q_counters(plain_run, full, "exchange refusals, a defended pawn");
  // Every field of SearchCounters named once, under its own name: each field given a value of its own.
  // Every field a 64-bit counter, as far as the language lets it be said here: trivially copyable,
  // standard-layout, a whole number of std::uint64_t and aligned as one, so a field of another width
  // (with its padding) fails to compile here or breaks the count of names below.
  static_assert(std::is_trivially_copyable_v<fractal::SearchCounters>);
  static_assert(std::is_standard_layout_v<fractal::SearchCounters>);
  static_assert(sizeof(fractal::SearchCounters) % sizeof(std::uint64_t) == 0);
  static_assert(alignof(fractal::SearchCounters) == alignof(std::uint64_t));
  constexpr std::size_t kFields = sizeof(fractal::SearchCounters) / sizeof(std::uint64_t);
  std::array<std::uint64_t, kFields> values{};
  for (std::size_t i = 0; i < kFields; ++i) values[i] = 1000 + i;
  fractal::SearchCounters c;
  // Through void*: the struct is trivially copyable (asserted above), and its member initialisers
  // make it a non-trivial class in g++'s -Wclass-memaccess, which names a typed pointer here.
  std::memcpy(static_cast<void*>(&c), values.data(), sizeof c);
  const auto named = fractal::named_counters(c);
  std::set<std::string> names;
  std::set<std::uint64_t> seen;
  for (const auto& [name, value] : named) {
    names.insert(name);
    seen.insert(value);
  }
  CHECK_EQ(named.size(), kFields);
  CHECK_EQ(names.size(), kFields);
  CHECK_EQ(seen.size(), kFields);
  const std::pair<const char*, std::uint64_t> quiescence[] = {
      {"q_nodes", c.q_nodes},
      {"q_roots", c.q_roots},
      {"q_in_check", c.q_in_check},
      {"stand_pats", c.stand_pats},
      {"stand_pat_cutoffs", c.stand_pat_cutoffs},
      {"q_no_capture", c.q_no_capture},
      {"q_capture_turns", c.q_capture_turns},
      {"q_evasions", c.q_evasions},
      {"q_capture_caps", c.q_capture_caps},
      {"q_evasion_caps", c.q_evasion_caps},
      {"q_evasion_extra_pulls", c.q_evasion_extra_pulls},
      {"q_exchange_refusals", c.q_exchange_refusals},
      {"checks_spared", c.checks_spared},
      {"q_checks_asked", c.q_checks_asked},
      {"q_stores_withheld", c.q_stores_withheld},
      {"leaves", c.leaves},
  };
  std::size_t found = 0;
  for (const auto& field : quiescence) {
    const std::string name = field.first;
    const auto it = std::find_if(named.begin(), named.end(), [&name](const auto& x) { return std::string(x.first) == name; });
    if (it == named.end() || it->second != field.second) {
      t5d_test::record_failure(__FILE__, __LINE__, "named_counters: " + name + " missing or not its field");
    } else {
      ++found;
    }
  }
  std::printf("  %zu scorers made: q_exchange_refusals %llu, the reference's count (%zu promoting captures refused, not counted); a "
              "defended pawn: q_exchange_refusals %llu, the reference's; %zu counters named once each, %zu of quiescence's by their own "
              "fields\n",
              scorers, static_cast<unsigned long long>(run.out.counters.q_exchange_refusals), promoting_refused,
              static_cast<unsigned long long>(plain_run.out.counters.q_exchange_refusals), named.size(), found);
  CHECK_EQ(found, std::size_t{16});
}

TEST(quiescence_take_a_later_equal_turns_proof_supports_the_lower_bound) {
  // take (search.hpp, "Results"), shared by every node: a turn worth exactly the best so far, proven
  // worth at least it, gives the best its lower support. Quiescence off, depth 2, no deepening, PVS on.
  // The root's first child (a PV node) has its generator throw: it searches its detector's witness and
  // returns LOWER, proven (a skip), so the root's best has no lower support from it. Every later child
  // (searched with a null window) is cut by a planted entry, EXACT and proven, of that same value. The
  // root's result is EXACT and proven only through the later equal turns' proofs.
  const GameState root = built_named(kHanging);
  SearchOptions o = q_options(0, true);
  o.deepen = false;
  // The order of the root's children, and the first child's value when its generator throws.
  const auto first_child = [&]() {
    const Run run = run_search(net1(), root, 2, o);
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply == 1) return n.state;  // the first report at ply 1 is the first child's own
    }
    throw std::logic_error("no child");
  };
  // The first report at ply 1 is the first child searched to its end (children of a node report before
  // it, and a child at ply 1 has none at ply 1 below it).
  const GameState c1 = first_child();
  const auto throws_at_c1 = [c1]() {
    SearchSeams seams;
    seams.on_generator = [c1](fractal::GeneratorPoint point, std::uint64_t, const GameState& s) {
      if (point != fractal::GeneratorPoint::Threw && s == c1) throw std::runtime_error("test: the first child's generator throws");
    };
    return seams;
  };
  int v1 = 0;
  {
    const Run run = run_search(net1(), root, 2, o, throws_at_c1());
    const NodeReport* r = nullptr;
    for (const NodeLog& n : run.nodes) {
      if (n.rep.ply == 1 && n.state == c1) r = &n.rep;
    }
    REQUIRE(r != nullptr);
    REQUIRE(r->witness);
    REQUIRE(r->result.bound == Bound::Lower);
    REQUIRE(r->result.proven);
    v1 = r->result.value;
  }
  auto table = std::make_shared<TranspositionTable>(std::size_t{1} << 12);
  std::vector<NodeLog> log;
  SearchSeams seams = throws_at_c1();
  seams.on_node = [&log](const NodeReport& r) {
    log.push_back({*r.state, r});
    log.back().rep.state = nullptr;
  };
  Search search(net1(), o, seams, table);
  std::size_t planted = 0;
  for (const GameState& c : successors_with_a_turn(root)) {
    if (c == c1) continue;
    fractal::TableEntry e;
    e.value = v1;
    e.bound = Bound::Exact;
    e.proven = true;
    e.depth = 1;
    (void)table->store(c.zobrist(), e);
    ++planted;
  }
  REQUIRE(planted >= 2);
  const SearchOutcome out = search.run(root, 2);
  std::size_t equal_cuts = 0;
  for (const NodeLog& n : log) {
    if (n.rep.ply == 1 && n.rep.table_cut && n.rep.result == (SearchResult{v1, Bound::Exact, true})) ++equal_cuts;
  }
  CHECK(equal_cuts >= 1);
  CHECK(out.result == (SearchResult{-v1, Bound::Exact, true}));
  std::printf("  the first child LOWER %d proven (its witness), %zu later children cut EXACT %d proven: the root %s %d %s\n", v1, equal_cuts, v1,
              fractal::bound_name(out.result.bound), out.result.value, out.result.proven ? "proven" : "unproven");
}

TEST(quiescence_is_deterministic_from_a_cleared_table_and_on_every_kernel_path) {
  // NE4 with quiescence on (the checks review's finding 5; the driver's section 9 is the model): every
  // tenth position of NM15's, quiescence 2 and 4, with no node limit and with 37: the same search on a
  // search object that has run before and was cleared, and on every kernel path this machine runs, gives
  // the same outcome, every counter and the table's contents hash.
  std::vector<fractal::Path> paths;
  for (const fractal::Path p : {fractal::Path::Scalar, fractal::Path::Avx2, fractal::Path::Avx512, fractal::Path::Neon}) {
    if (fractal::supported(p)) paths.push_back(p);
  }
  std::vector<Pos> tenth;
  for (std::size_t k = 0; k < nm15_positions().size(); k += 10) tenth.push_back(nm15_positions()[k]);
  std::size_t compared = 0;
  std::uint64_t q_nodes = 0;
  const std::vector<Pos> sample = sampled(tenth, "NE4 with quiescence", {}, kSanitiserNe4Stride);
  CHECK(sample.size() >= floor_of(10, 3));  // at least 3 of the 10 in a sanitiser build (the seventh delegate's condition 8)
  for (const Pos& p : sample) {
    const int depth = q_depths(p).back();
    for (const std::optional<std::uint64_t> limit : {std::optional<std::uint64_t>(), std::optional<std::uint64_t>(37)}) {
      for (const int turns : {2, 4}) {
        SearchOptions o = q_options(turns, true);
        o.node_limit = limit;
        Search first(net1(), o);
        const SearchOutcome a = first.run(p.state, depth);
        const std::uint64_t hash = first.table()->contents_hash();
        q_nodes += a.counters.q_nodes;
        Search again(net1(), o);
        (void)again.run(p.state, 1);
        again.clear();
        const SearchOutcome b = again.run(p.state, depth);
        const std::string where = p.name + ", quiescence " + std::to_string(turns) + (limit ? ", limit 37" : ", no limit");
        if (!same(a, b) || hash != again.table()->contents_hash()) t5d_test::record_failure(__FILE__, __LINE__, where + ": not the same from a cleared table");
        for (const fractal::Path path : paths) {
          SearchOptions op = o;
          op.evaluator.path = path;
          Search on(net1(), op);
          const SearchOutcome c = on.run(p.state, depth);
          if (!same(a, c) || hash != on.table()->contents_hash()) {
            t5d_test::record_failure(__FILE__, __LINE__, where + ": differs on " + fractal::path_name(path));
          }
          ++compared;
        }
      }
    }
  }
  std::printf("  NE4: %zu searches compared across %zu kernel paths (%llu q-nodes), every counter and the table's contents included\n", compared,
              paths.size(), static_cast<unsigned long long>(q_nodes));
  CHECK(compared > 0);
  CHECK(q_nodes > 0);
  // Every position of the sample (all ten outside a sanitiser build: sampled) under the four settings on every path.
  CHECK_EQ(compared, 4 * sample.size() * paths.size());
}

// ==== Pins with quiescence on ===================================================================================

TEST(quiescence_pins_value_bound_line_nodes_q_nodes_and_depth_at_depth_two) {
  // Recorded from this implementation on 5 December 2026 (not from any other), by running this case and
  // copying the `pin:` lines it prints: the search's defaults (quiescence 2) but a cache of 256 entries,
  // test net 1, depth 2. A pin moves only on purpose, recorded again the same way, with the reason in the
  // gate report.
  struct Pin {
    const char* name;
    int value;
    Bound bound;
    const char* line;
    std::uint64_t nodes;
    std::uint64_t q_nodes;
    int depth;
  };
  const Pin pins[] = {
      {"Very Small, start", -438, Bound::Exact, "(0T1)Pd2(0T1)c3 / (0T1)Na4(0T1)c3", 284, 275, 2},
      {"Small, start", -698, Bound::Exact, "(0T1)Nd1(0T1)e3 / (0T1)Nd5(0T1)e3", 187, 177, 2},
      {"Focused - Just Pawns, start", -405, Bound::Exact, "(0T1)Pc1(0T1)c2 / (0T1)Pb5(0T1)b4", 95, 81, 2},
      {"Focused - Just Brawns, seed 511, turn 2", -625, Bound::Exact,
       "(0T2)Wc1(0T2)c2 / (0T2)Wb3(0T1)b2 / (-1T2)Wc1(-1T2)b2 (0T3)Wb2(0T2)b3", 329, 316, 2},
      {"mate in one", 32255, Bound::Exact, "(0T1)Qb1(0T1)b7", 35, 34, 1},
      {"funnel: more than eight capture turns", -32254, Bound::Exact, "(0T1)Pa6(0T1)a5 / (0T2)Re5(0T2)e8", 237, 234, 2},
      {"funnel: a promotion and three captures", -32254, Bound::Exact, "(0T1)Pa6(0T1)a5 / (0T2)Pb7(0T2)b8=Q", 6, 5, 1},
      {"funnel: eight evasions", -814, Bound::Exact, "(0T1)Pa6(0T1)a5 / (0T2)Kb4(0T2)c3", 18, 15, 2},
      {"funnel: four evasions", -778, Bound::Exact, "(0T1)Pa6(0T1)a5 / (0T2)Kb4(0T2)a4", 12, 9, 2},
      {"funnel: a capture that mates", -32254, Bound::Exact, "(0T1)Pa6(0T1)a5 / (0T2)Bd3(0T2)h7", 4, 3, 1},
      {"funnel: a quiet mate", -32254, Bound::Exact, "(0T1)Pa6(0T1)a5 / (0T2)Rb1(0T2)b8", 44, 41, 2},
  };
  std::vector<Pos> where = positions();
  where.push_back({"funnel: more than eight capture turns", many_captures().root});
  where.push_back({"funnel: a promotion and three captures", promotion_and_captures().root});
  where.push_back({"funnel: eight evasions", many_evasions().root});
  where.push_back({"funnel: four evasions", four_evasions().root});
  where.push_back({"funnel: a capture that mates", capture_mate().root});
  where.push_back({"funnel: a quiet mate", quiet_mate().root});
  std::size_t checked = 0;
  for (const Pin& pin : pins) {
    const Pos* p = nullptr;
    for (const Pos& q : where) {
      if (q.name == pin.name) p = &q;
    }
    REQUIRE(p != nullptr);
    SearchOptions o;
    o.eval_cache = 256;
    Search search(net1(), o);
    const SearchOutcome out = search.run(p->state, 2);
    const std::string line = line_text(out.line, p->state.multiverse().even());
    std::printf("  pin: {\"%s\", %d, Bound::%s, \"%s\", %llu, %llu, %d},\n", pin.name, out.result.value,
                out.result.bound == Bound::Exact ? "Exact" : out.result.bound == Bound::Lower ? "Lower" : out.result.bound == Bound::Upper ? "Upper" : "None",
                line.c_str(), static_cast<unsigned long long>(out.counters.nodes), static_cast<unsigned long long>(out.counters.q_nodes), out.depth);
    CHECK_EQ(out.result.value, pin.value);
    CHECK(out.result.bound == pin.bound);
    CHECK_EQ(line, std::string(pin.line));
    CHECK_EQ(out.counters.nodes, pin.nodes);
    CHECK_EQ(out.counters.q_nodes, pin.q_nodes);
    CHECK_EQ(out.depth, pin.depth);
    ++checked;
  }
  CHECK_EQ(checked, std::size_t{11});
}

// ==== fractal-searchcheck's rules (tools/bench/searchcheck_rules.hpp) ===========================================

namespace {

// Check 6 as fractal-searchcheck asks it at one position under the search's defaults: null where the
// facts show no capture or the quiescence generator yields a capture turn first; else the reason.
const char* check6(const GameState& s, const OrderingValues& ov) {
  const SearchOptions o;
  const RelationScope scope = o.evaluator.scope;
  const std::vector<RelationFact> facts = ref_facts(s, scope);
  const Colour mover = s.to_move();
  if (std::none_of(facts.begin(), facts.end(), [&](const RelationFact& f) { return f.attacker.colour() == mover && !f.defence() && !f.passed; })) {
    return nullptr;
  }
  MoveList moves;
  generate_moves(s, moves);
  const Colour opponent = mover == W ? B : W;
  const OptionScorer scorer(s, ov, std::span<const Move>(moves), fractal::defended_squares(facts, opponent, scope), o.exchange_test);
  if (!scorer.fits()) return nullptr;
  SearchBudget b = SearchBudget::nodes(o.generator_nodes + moves.size());
  b.max_stored = o.generator_stored;
  TurnGenerator gen(s, scorer, TurnUnit::Successors, b);
  const std::optional<GeneratedTurn> t = gen.next();
  if (!t) return nullptr;
  const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
  if (!sum || *sum >= scorer.layout().capture) return nullptr;
  return fractal_searchcheck::no_capture_turn_why(s, ov, moves, facts, opponent, scope, b);
}

}  // namespace

TEST(quiescence_searchcheck_exit_status_and_its_expect) {
  // The exit status (the verifier's finding 5; ruling 43): findings decide it whatever --expect says.
  using fractal_searchcheck::exit_status;
  CHECK_EQ(exit_status(0, std::nullopt, 7), 0);
  CHECK_EQ(exit_status(0, std::uint64_t{7}, 7), 0);
  CHECK_EQ(exit_status(0, std::uint64_t{8}, 7), 1);
  CHECK_EQ(exit_status(1, std::nullopt, 7), 1);
  CHECK_EQ(exit_status(1, std::uint64_t{7}, 7), 1);
  CHECK_EQ(exit_status(3, std::uint64_t{8}, 7), 1);
  // The tool's closing (the verifier's M21): the findings line, the --expect line and the status from
  // one count.
  using fractal_searchcheck::closing;
  const fractal_searchcheck::Closing c1 = closing(3, std::uint64_t{7}, 7);
  CHECK_EQ(c1.findings_line, std::string("findings: 3"));
  CHECK_EQ(c1.expect_line, std::string("checksum as expected: 7"));
  CHECK_EQ(c1.status, 1);
  const fractal_searchcheck::Closing c2 = closing(0, std::uint64_t{8}, 7);
  CHECK_EQ(c2.findings_line, std::string("findings: 0"));
  CHECK_EQ(c2.expect_line, std::string("CHECKSUM DIFFERS: expected 8, this run 7"));
  CHECK_EQ(c2.status, 1);
  const fractal_searchcheck::Closing c3 = closing(0, std::nullopt, 7);
  CHECK(c3.expect_line.empty());
  CHECK_EQ(c3.status, 0);
  // --expect's value: a whole number from 0 to 2^64 - 1, the whole text.
  const auto expect = [](std::string_view text) { return fractal_searchcheck::read_expect(text); };
  CHECK_EQ(expect("0"), std::uint64_t{0});
  CHECK_EQ(expect("18446744073709551615"), ~std::uint64_t{0});
  CHECK_EQ(expect("15845254965699778106"), std::uint64_t{15845254965699778106ULL});
  CHECK_THROWS_AS(expect("18446744073709551616"), std::invalid_argument);
  CHECK_THROWS_AS(expect("-1"), std::invalid_argument);
  CHECK_THROWS_AS(expect("12x"), std::invalid_argument);
  CHECK_THROWS_AS(expect(""), std::invalid_argument);
  std::printf("  exit status: 6 cases (a finding is 1 whatever --expect says; a differing checksum is 1; clean is 0); the closing from one count, 3 cases; --expect reads 0 and "
              "2^64 - 1 and refuses 4 texts\n");
}

TEST(quiescence_searchcheck_check_six_its_three_reasons) {
  // Check 6's split (the verifier's finding 6): one position for each reason, under the bootstrap
  // net's values (a queen dearer than a knight).
  const int net = ordered_net();
  REQUIRE(net >= 0);
  const OrderingValues& ov = ordering_of(net);
  // 1. Every capture refused by the exchange test: Qxd5 takes a knight the pawn e6 defends.
  const GameState refused = fractal_test::single_line(2, {board_of({{"a1", pc(PieceKind::King, W)}, {"d1", pc(PieceKind::Queen, W)},
                                                                    {"h8", pc(PieceKind::King, B)}, {"d5", pc(PieceKind::Knight, B)},
                                                                    {"e6", pc(PieceKind::Pawn, B)}})});
  const char* r1 = check6(refused, ov);
  REQUIRE(r1 != nullptr);
  CHECK_EQ(std::string(r1), std::string(fractal_searchcheck::kRefusedByExchangeTest));
  // 2. No capture is a legal move: the knight e2 attacks the pawn d4 but is pinned to its king by the
  // rook e8.
  const GameState pinned = fractal_test::single_line(2, {board_of({{"e1", pc(PieceKind::King, W)}, {"e2", pc(PieceKind::Knight, W)},
                                                                   {"h8", pc(PieceKind::King, B)}, {"e8", pc(PieceKind::Rook, B)},
                                                                   {"d4", pc(PieceKind::Pawn, B)}})});
  const char* r2 = check6(pinned, ov);
  REQUIRE(r2 != nullptr);
  CHECK_EQ(std::string(r2), std::string(fractal_searchcheck::kNoLegalCapture));
  // 3. A legal capture and no capture turn: found among the suite's positions and the seeded games'
  // turn starts, each such position held to the definition apart from the function (a capture among
  // t5d::legal_moves, and no capture turn first with the exchange test off either).
  std::size_t third = 0;
  std::size_t seen = 0;
  std::vector<const GameState*> all;
  for (const Pos& p : band_positions()) all.push_back(&p.state);
  for (const Pos& p : nm15_positions()) all.push_back(&p.state);
  for (const GameState* s : all) {
    const char* r = check6(*s, ov);
    if (r == nullptr) continue;
    ++seen;
    if (std::string(r) != fractal_searchcheck::kDesignatedMoveBound) continue;
    MoveList legal;
    t5d::legal_moves(*s, legal);
    CHECK(std::any_of(legal.begin(), legal.end(), [](const Move& m) { return m.capture(); }));
    const std::unique_ptr<Made> off = make_scorer(*s, ov, false);
    if (off->scorer->fits()) {
      TurnGenerator gen(*s, *off->scorer, TurnUnit::Successors, SearchBudget::nodes(300000));
      if (const std::optional<GeneratedTurn> t = gen.next()) {
        const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
        CHECK(!sum || *sum < off->scorer->layout().capture);
      }
    }
    ++third;
  }
  std::printf("  check 6: the exchange test's position and the pinned knight's each given its reason; %zu of %zu positions with no capture "
              "turn among the suite's lists given the third (the designated move's bound)\n",
              third, seen);
  CHECK(third > 0);
}

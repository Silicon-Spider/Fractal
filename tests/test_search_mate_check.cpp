// tests/test_search_mate_check.cpp - the tests of THE ROOT'S MATE CHECK (include/fractal/search.hpp, "The
// root's mate check"; docs/SPEC.md 5.4, 6.3; NT5, NA6, NA9, NM15, NM16; docs/gates/G1c-mate-check.md).
//
// New code, written for Fractal from the header's words and the rulebook (docs/rules/README.md: T5, C1 to C6,
// R1). It reads the copied engine through its public headers and the search's shared test header
// (tests/search_reference.hpp); it implements no rule of the game, and takes no position or test from any other
// implementation or engine.
//
// THE SECOND JUDGE. The check takes a mate from the depth-first detector, and so does NM16's count
// (tools/bench/mates_in_one.hpp). Here a mate is judged without it: mated() is t5d::in_check, and a turn generator
// with every option 0, run to its end, that yielded no turn.
//
// THE CASES:
//  - the switch, its numbers, what is refused, and that the table's tag holds none of it;
//  - a mate on one board: the whole answer, field by field; no node, no counter, nothing in the table;
//  - a move that stalemates is no mate (C5, C6), and the search goes on as with the check off;
//  - a check that a quiet move on another board answers is no mate; without that piece it is one;
//  - a move that is no turn by itself is dropped: another board left unplayed (T5), a pinned piece (C4);
//  - a mate by a move onto an inactive timeline, where no other move mates;
//  - over the turn starts of random games on small boards, the check's answer is the first, travelling moves
//    first, of the one-move mates that generators alone find, and there is none where they find none;
//  - where it proves no mate the search is the one with the check off, node for node, and stays so when one search is kept
//    through a game;
//  - NM15's second half: no mate that the engine's search claims with the check on is refuted by plain minimax;
//  - the detector's budgets, a move's and the whole's, the whole's to the node;
//  - what a detector must say to be believed: planted answers, one that throws among them;
//  - told to stop between two moves, by either seam, and the search that follows;
//  - the node limit does not bind it.
// The engine's side (one thread of several runs it; it looks at the clock; it takes nothing from a node cap that
// threads share) is held in tests/test_engine.cpp and tests/test_threads.cpp.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fractal/notation.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "sanitiser_sample.hpp"
#include "search_reference.hpp"
#include "t5d/movegen.hpp"
#include "t5d/turngen.hpp"
#include "test_framework.hpp"

using namespace fractal_search_test;

namespace {

using fractal::RootMateEnd;
using fractal::RootMateReport;
using fractal::RootTurn;

// The engine's search as it plays, with a small cache and table; the check on or off.
SearchOptions full(bool check) {
  SearchOptions o;
  o.eval_cache = 256;
  o.table_entries = 4096;
  o.root_mate_check = check;
  return o;
}

// The check as it plays, and next to nothing of the search after it: one node, whose generator and detector may take one step.
SearchOptions check_alone() {
  SearchOptions o = full(true);
  o.node_limit = 1;
  o.generator_nodes = 1;
  o.generator_stored = 1;
  o.detector_nodes = 1;
  o.root_detector_retries = 0;
  return o;
}

std::string text(const Move& m) { return fractal::write_turn(std::vector<Move>{m}); }

void fail(const std::string& what) { t5d_test::record_failure(__FILE__, __LINE__, what); }

// ---- the second judge ------------------------------------------------------------------------------------

constexpr std::uint64_t kJudgeNodes = 200000;

// Whether `s` has no legal turn, by a generator run to its end; nothing when kJudgeNodes did not bring it there. `turns`, if
// given, receives every turn it yielded.
std::optional<bool> judged_no_turn(const GameState& s, std::vector<std::vector<Move>>* turns = nullptr) {
  const Neutral zero;
  TurnGenerator gen(s, zero, TurnUnit::Successors, SearchBudget::nodes(kJudgeNodes));
  std::size_t n = 0;
  while (std::optional<GeneratedTurn> t = gen.next()) {
    ++n;
    if (turns == nullptr) return false;
    turns->push_back(t->moves);
  }
  if (!gen.exhausted()) return std::nullopt;
  return n == 0;
}

// The same where the judge must finish.
bool no_turn(const GameState& s, std::vector<std::vector<Move>>* turns = nullptr) {
  const std::optional<bool> none = judged_no_turn(s, turns);
  if (!none) throw std::runtime_error("the judging generator did not run to its end");
  return *none;
}

bool mated(const GameState& s) { return in_check(s) && no_turn(s); }

// The answer of a check that proved a mate, whole (header comment of search.hpp); the turn's successor judged again.
void check_answer(const std::string& where, const GameState& s, const Run& run) {
  const SearchOutcome& out = run.out;
  if (!(out.result == SearchResult{fractal::mating_at(1), Bound::Lower, true})) fail(where + ": the result is not a proven mate at distance 1, LOWER");
  if (!fractal::proves_win(out.result)) fail(where + ": not a proven win");
  if (out.turn_from != RootTurn::MateCheck) fail(where + ": the turn does not come from the check");
  if (!out.turn || out.turn->size() != 1) {
    fail(where + ": the turn is not one move");
    return;
  }
  if (out.line != std::vector<std::vector<Move>>{*out.turn}) fail(where + ": the line is not that turn");
  if (out.depth != 1 || out.stopped || out.interrupted) fail(where + ": not a finished answer of depth 1");
  fractal::IterationReport it;
  it.depth = 1;
  it.result = out.result;
  it.complete = true;
  it.line = out.line;
  if (out.iterations != std::vector<fractal::IterationReport>{it}) fail(where + ": its one iteration is not complete at depth 1 with that turn");
  if (!(out.counters == fractal::SearchCounters{})) fail(where + ": a counter moved");
  if (!run.nodes.empty()) fail(where + ": a node was reported");
  if (out.mate_check.end != RootMateEnd::Mate) fail(where + ": the check's report has no mate");
  const std::optional<GameState> after = replayed(s, *out.turn);
  if (!after) {
    fail(where + ": the turn " + text(out.turn->front()) + " does not replay");
  } else if (!mated(*after)) {
    fail(where + ": the turn " + text(out.turn->front()) + " does not mate, by the generator");
  }
}

// ---- positions, from the rulebook ---------------------------------------------------------------------------

// White's king f7 and bishop h5, Black's king h8. Bh5-g6 leaves the king no square and does not attack it: stalemate.
GameState stalemating_move() {
  return fractal_test::single_line(2, {board_of({{"f7", pc(PieceKind::King, W)}, {"h5", pc(PieceKind::Bishop, W)}, {"h8", pc(PieceKind::King, B)}})});
}

// Three timelines, all active, White to move on -1 alone (0 and +1 have been played). White's rook goes to a8 on -1 and
// looks along the timelines, through a8 on 0, at Black's king on a8 of +1. The king has no way out: its own men stand on a7,
// b7 and b8 of its board and of timeline 0's, and no board has a past. Nothing takes the rook. With `knight`, Black has a
// knight on b6 of timeline 0, and its quiet move to a8 there stands between the two: the only answer.
GameState across_three_timelines(bool knight) {
  const auto pawn = [] { return pc(PieceKind::Pawn, B); };
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 3,
                              {knight ? board_of({{"a7", pawn()}, {"b7", pawn()}, {"b8", pc(PieceKind::Knight, B)}, {"h7", pawn()}, {"b6", pc(PieceKind::Knight, B)}})
                                      : board_of({{"a7", pawn()}, {"b7", pawn()}, {"b8", pc(PieceKind::Knight, B)}, {"h7", pawn()}})},
                              std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 3,
                              {board_of({{"a8", pc(PieceKind::King, B)}, {"a7", pawn()}, {"b7", pawn()}, {"b8", pc(PieceKind::Rook, B)}, {"h7", pawn()}})}, W, 1,
                              std::nullopt});
  mv.add_timeline(NewTimeline{-1, 2, {board_of({{"a1", pc(PieceKind::Rook, W)}, {"h7", pawn()}})}, B, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// Two timelines in the present, White to move on both: the mate in one's board, and two kings.
GameState mate_beside_a_board_to_play() {
  Multiverse mv(BoardSize{}, false);
  mv.add_timeline(NewTimeline{0, 2, {board_of({{"c6", pc(PieceKind::King, W)}, {"b1", pc(PieceKind::Queen, W)}, {"a8", pc(PieceKind::King, B)}})}, std::nullopt, 0, std::nullopt});
  mv.add_timeline(NewTimeline{1, 2, {board_of({{"h1", pc(PieceKind::King, W)}, {"h8", pc(PieceKind::King, B)}})}, W, 1, std::nullopt});
  mv.set_to_move(W);
  return GameState(std::move(mv));
}

// Black's king h8 behind its pawns g7 and h7: a White rook on the eighth rank mates. White's rook f3 stands between Black's
// bishop a8 and White's king h1, so Rf3-f8 leaves the king to be taken (C4). With `free_rook`, a rook e1 is free to mate.
GameState pinned_mate(bool free_rook) {
  const auto board = [&] {
    return free_rook ? board_of({{"h1", pc(PieceKind::King, W)}, {"f3", pc(PieceKind::Rook, W)}, {"e1", pc(PieceKind::Rook, W)}, {"h8", pc(PieceKind::King, B)},
                                 {"g7", pc(PieceKind::Pawn, B)}, {"h7", pc(PieceKind::Pawn, B)}, {"a8", pc(PieceKind::Bishop, B)}})
                     : board_of({{"h1", pc(PieceKind::King, W)}, {"f3", pc(PieceKind::Rook, W)}, {"h8", pc(PieceKind::King, B)}, {"g7", pc(PieceKind::Pawn, B)},
                                 {"h7", pc(PieceKind::Pawn, B)}, {"a8", pc(PieceKind::Bishop, B)}});
  };
  return fractal_test::single_line(2, {board()});
}

// The move of `s` that write_turn writes as `name`.
Move named_move(const GameState& s, const std::string& name) {
  t5d::MoveList moves;
  t5d::generate_moves(s, moves);
  for (const Move& m : moves) {
    if (text(m) == name) return m;
  }
  throw std::runtime_error("no move " + name);
}

// The search with the check on is the search with it off, node for node (seams, if any, given to both).
void check_same_search(const std::string& where, const fractal::Net& net, const GameState& s, int depth, SearchOptions o, const SearchSeams& seams = {}) {
  o.root_mate_check = true;
  const Run on = run_search(net, s, depth, o, seams);
  o.root_mate_check = false;
  const Run off = run_search(net, s, depth, o, seams);
  if (on.out.mate_check.end == RootMateEnd::Mate || on.out.mate_check.end == RootMateEnd::NotRun) fail(where + ": the check did not run to no mate");
  if (off.out.mate_check != RootMateReport{}) fail(where + ": a check that is off has a report");
  if (!same(on.out, off.out)) fail(where + ": the outcome is not the one with the check off");
  if (on.nodes.size() != off.nodes.size()) {
    fail(where + ": " + std::to_string(on.nodes.size()) + " nodes reported, " + std::to_string(off.nodes.size()) + " with the check off");
    return;
  }
  for (std::size_t i = 0; i < on.nodes.size(); ++i) {
    const NodeReport& a = on.nodes[i].rep;
    const NodeReport& b = off.nodes[i].rep;
    if (!(on.nodes[i].state == off.nodes[i].state) || a.ply != b.ply || a.depth != b.depth || a.alpha != b.alpha || a.beta != b.beta || !(a.result == b.result) ||
        a.end != b.end || a.yielded != b.yielded || a.searched != b.searched || a.turns != b.turns) {
      fail(where + ": node " + std::to_string(i) + " differs");
      return;
    }
  }
}

// ---- the cases --------------------------------------------------------------------------------------------------

TEST(mate_check_the_switch_its_numbers_and_the_tag) {
  const SearchOptions d;
  CHECK(d.root_mate_check);
  CHECK_EQ(d.root_mate_nodes, std::uint64_t{10000});
  CHECK_EQ(d.root_mate_stored, std::size_t{100000});
  CHECK_EQ(d.root_mate_total, std::uint64_t{100000});
  CHECK(!SearchOptions::plain().root_mate_check);
  SearchOptions o;
  o.set_heuristics(false);
  CHECK(!o.root_mate_check);
  o.set_heuristics(true);
  CHECK(o.root_mate_check);
  // Refused at 0, as the generator's budget is: the detector could take no step, the check play no move.
  int refused = 0;
  for (std::uint64_t SearchOptions::*field : {&SearchOptions::root_mate_nodes, &SearchOptions::root_mate_total}) {
    SearchOptions bad = full(true);
    bad.*field = 0;
    try {
      Search s(boot(), bad);
    } catch (const std::invalid_argument&) {
      ++refused;
    }
    bad.*field = 1;
    Search accepted(boot(), bad);
  }
  CHECK_EQ(refused, 2);
  // None of it is in the tag, so searches that differ in it share a table: the engine's main thread and its helpers.
  const auto table = std::make_shared<fractal::TranspositionTable>(1024);
  const Search main(boot(), full(true), {}, table);
  int shared = 0;
  for (int k = 0; k < 4; ++k) {
    SearchOptions other = full(k != 0);
    if (k == 1) other.root_mate_nodes = 7;
    if (k == 2) other.root_mate_stored = 7;
    if (k == 3) other.root_mate_total = 7;
    const Search helper(boot(), other, {}, table);
    CHECK(helper.tag() == main.tag());
    ++shared;
  }
  std::printf("  on by default, 10000 nodes and 100000 positions a move, 100000 in all; off in plain() and with the heuristics; %d values refused; %d searches "
              "that differ in it share a table\n",
              refused, shared);
}

TEST(mate_check_a_mate_on_one_board_is_the_answer) {
  const GameState s = mate_in_one();
  std::vector<fractal::IterationReport> told;
  SearchSeams seams;
  seams.on_iteration = [&told](const fractal::IterationReport& it) { told.push_back(it); };
  for (const int depth : {1, 3}) {
    told.clear();
    const Run run = run_search(boot(), s, depth, full(true), seams);
    check_answer("the mate in one, depth " + std::to_string(depth), s, run);
    CHECK_EQ(text(run.out.turn->front()), std::string("(0T1)b1b7"));
    CHECK(told == run.out.iterations);
  }
  // Without deepening, one search at the depth asked, the check answers all the same.
  SearchOptions flat = full(true);
  flat.deepen = false;
  check_answer("the mate in one, not deepening", s, run_search(boot(), s, 3, flat));
  // Nothing goes into the table.
  Search search(boot(), full(true));
  const SearchOutcome out = search.run(s, 2);
  CHECK(out.turn_from == RootTurn::MateCheck);
  CHECK_EQ(search.table()->occupied(), std::size_t{0});
  // With the check off the search finds the same mate itself, exact, from its nodes.
  const Run off = run_search(boot(), s, 1, full(false));
  CHECK(off.out.result == (SearchResult{fractal::mating_at(1), Bound::Exact, true}));
  CHECK(off.out.turn_from == RootTurn::Best);
  CHECK(off.out.turn == out.turn);
  CHECK(off.out.counters.nodes > 0);
  const RootMateReport& r = out.mate_check;
  std::printf("  (0T1)b1b7, a proven mate, LOWER, one iteration, no node, nothing stored; the check played %llu moves, %llu of them turns, %llu checks, %llu detector "
              "nodes; the search alone: EXACT after %llu nodes\n",
              static_cast<unsigned long long>(r.moves), static_cast<unsigned long long>(r.turns), static_cast<unsigned long long>(r.checks),
              static_cast<unsigned long long>(r.detector_nodes), static_cast<unsigned long long>(off.out.counters.nodes));
}

TEST(mate_check_a_stalemate_is_no_mate) {
  const GameState s = stalemating_move();
  // The rulebook's side: after Bh5-g6 Black has no legal turn and is not in check (C5, C6).
  GameState after = s;
  after.apply(named_move(s, "(0T1)h5g6"));
  after.submit();
  REQUIRE(no_turn(after));
  REQUIRE(!in_check(after));
  const Run run = run_search(boot(), s, 1, full(true));
  CHECK(run.out.mate_check.end == RootMateEnd::NoMate);
  CHECK(run.out.turn_from == RootTurn::Best);
  CHECK(!fractal::proves_win(run.out.result));
  // Every move was played, and each was a turn: one board.
  t5d::MoveList moves;
  t5d::generate_moves(s, moves);
  CHECK_EQ(run.out.mate_check.moves, static_cast<std::uint64_t>(moves.size()));
  CHECK_EQ(run.out.mate_check.looks, static_cast<std::uint64_t>(moves.size()));
  for (const int depth : {1, 2, 3}) check_same_search("a stalemating move, depth " + std::to_string(depth), boot(), s, depth, full(true));
  std::printf("  %zu moves, %llu turns, %llu checks, no mate; the search is the one with the check off at depths 1 to 3\n", moves.size(),
              static_cast<unsigned long long>(run.out.mate_check.turns), static_cast<unsigned long long>(run.out.mate_check.checks));
}

TEST(mate_check_a_quiet_move_on_another_board_answers) {
  const std::string rook = "(-1T1)a1a8";
  // With the knight: the rook's move is a turn and gives check, and every legal answer holds the knight's quiet move on
  // timeline 0, the board between the rook's and the king's.
  const GameState s = across_three_timelines(true);
  GameState after = s;
  after.apply(named_move(s, rook));
  REQUIRE(after.obligations_met());
  after.submit();
  REQUIRE(in_check(after));
  std::vector<std::vector<Move>> answers;
  CHECK(!no_turn(after, &answers));
  for (const std::vector<Move>& t : answers) {
    CHECK(std::any_of(t.begin(), t.end(), [](const Move& m) {
      return m.from_timeline == 0 && !m.jump() && !m.capture() && text(m) == "(0T1)b6a8";
    }));
  }
  const Run run = run_search(boot(), s, 1, full(true));
  CHECK(run.out.mate_check.end == RootMateEnd::NoMate);
  CHECK(run.out.mate_check.checks >= 1);
  CHECK(!fractal::proves_win(run.out.result));
  for (const int depth : {1, 2}) check_same_search("a check answered on another board, depth " + std::to_string(depth), boot(), s, depth, full(true));
  // Without it the same move mates, and the check says so.
  const GameState bare = across_three_timelines(false);
  const Run mate = run_search(boot(), bare, 1, full(true));
  check_answer("the same without the knight", bare, mate);
  if (mate.out.turn) CHECK_EQ(text(mate.out.turn->front()), rook);
  std::printf("  %s gives check on timeline +1 from -1: %zu answers, each with the knight's quiet move on timeline 0, no mate; without the knight, mate\n", rook.c_str(),
              answers.size());
}

TEST(mate_check_a_move_that_is_no_turn_by_itself_is_dropped) {
  // Two boards to play: the queen's move mates on hers, but leaves the other unplayed (T5). The search finds the turn of two
  // moves.
  const GameState two = mate_beside_a_board_to_play();
  GameState half = two;
  half.apply(named_move(two, "(0T1)b1b7"));
  REQUIRE(!half.obligations_met());
  const Run run = run_search(boot(), two, 1, full(true));
  CHECK(run.out.mate_check.end == RootMateEnd::NoMate);
  CHECK(run.out.mate_check.turns < run.out.mate_check.moves);
  CHECK(fractal::proves_win(run.out.result));
  REQUIRE(run.out.turn.has_value());
  CHECK_EQ(run.out.turn->size(), std::size_t{2});
  CHECK(run.out.turn_from == RootTurn::Best);
  check_same_search("two boards to play", boot(), two, 1, full(true));
  // A pinned rook's mate leaves the king to be taken (C4): no turn. A free rook's is one.
  const GameState pinned = pinned_mate(false);
  GameState unsafe = pinned;
  unsafe.apply(named_move(pinned, "(0T1)f3f8"));
  REQUIRE(unsafe.obligations_met());
  REQUIRE(unsafe.submission_status() == t5d::SubmitStatus::Unsafe);
  const Run none = run_search(boot(), pinned, 1, full(true));
  CHECK(none.out.mate_check.end == RootMateEnd::NoMate);
  CHECK(!fractal::proves_win(none.out.result));
  const GameState free_rook = pinned_mate(true);
  const Run mate = run_search(boot(), free_rook, 1, full(true));
  check_answer("the free rook", free_rook, mate);
  if (mate.out.turn) CHECK_EQ(text(mate.out.turn->front()), std::string("(0T1)e1e8"));
  std::printf("  two boards to play: %llu moves, %llu of them turns, no mate by one, and the search's mate of two moves; a pinned rook's mate dropped, a free one's found\n",
              static_cast<unsigned long long>(run.out.mate_check.moves), static_cast<unsigned long long>(run.out.mate_check.turns));
}

// ---- random games: the check against generators alone ---------------------------------------------------------

// The turn starts of seeded games of fourteen turns on the small boards of kTiny: eighteen games of each, and one of each
// where a sanitiser build takes a sample.
const std::vector<Pos>& random_starts() {
  static const std::vector<Pos> all = [] {
    std::vector<Pos> out;
    for (const char* v : kTiny) {
      for (std::uint64_t seed = 101; seed <= (every_position() ? 118U : 101U); ++seed) add_seeded_game(out, v, seed, 14);
    }
    return out;
  }();
  return all;
}

// The one-move mates of `s`, by generators alone: each turn of one move that a generator of `s` yields, whose successor is
// mated. Nothing when `s` has more than `most` legal turns, or a generator does not run to its end.
std::optional<std::vector<Move>> one_move_mates(const GameState& s, std::size_t most) {
  std::vector<Move> out;
  const Neutral zero;
  TurnGenerator gen(s, zero, TurnUnit::Actions, SearchBudget::nodes(kJudgeNodes));
  std::size_t n = 0;
  while (std::optional<GeneratedTurn> t = gen.next()) {
    if (++n > most) return std::nullopt;
    if (t->moves.size() != 1 || !in_check(t->result)) continue;
    const std::optional<bool> none = judged_no_turn(t->result);
    if (!none) return std::nullopt;
    if (*none) out.push_back(t->moves.front());
  }
  if (!gen.exhausted()) return std::nullopt;
  return out;
}

TEST(mate_check_a_move_onto_an_inactive_timeline_mates) {
  // Every board where it is White's or Black's turn can be landed on, an inactive timeline's too (an inactive timeline is left
  // out of the present and of nothing else). At the last turn start of each of these seeded games that is where every mate by one
  // move lands.
  struct Game {
    const char* variant;
    std::uint64_t seed;
    int turns;
  };
  std::string found;
  for (const Game& g : {Game{"Very Small - Open", 313, 7}, Game{"Very Small", 124, 8}, Game{"Very Small", 191, 10}}) {
    std::vector<Pos> starts;
    add_seeded_game(starts, g.variant, g.seed, g.turns);
    const Pos& p = starts.back();
    REQUIRE(!p.state.inactive_timelines().empty());
    const Run run = run_search(boot(), p.state, 1, check_alone());
    check_answer(p.name, p.state, run);
    REQUIRE(run.out.turn.has_value());
    CHECK(!p.state.active(run.out.turn->front().to_timeline));
    found += (found.empty() ? "" : ", ") + text(run.out.turn->front());
  }
  std::printf("  three positions whose only mates by one move land on an inactive timeline, each found: %s\n", found.c_str());
}

TEST(mate_check_finds_exactly_the_one_move_mates_that_generators_find) {
  std::size_t compared = 0;
  std::size_t with_mate = 0;
  std::size_t both_kinds = 0;
  std::size_t several = 0;
  std::size_t passed_over = 0;
  std::size_t unfinished = 0;
  const SearchOptions o = check_alone();
  for (const Pos& p : random_starts()) {
    const std::optional<std::vector<Move>> want = one_move_mates(p.state, 400);
    if (!want) {
      ++passed_over;
      continue;
    }
    ++compared;
    const Run run = run_search(boot(), p.state, 1, o);
    const RootMateReport& r = run.out.mate_check;
    if (want->empty()) {
      if (r.end == RootMateEnd::Mate) fail(p.name + ": a mate where the generators find none");
      if (r.end == RootMateEnd::Limit || r.undecided > 0) ++unfinished;
      continue;
    }
    if (r.undecided > 0) fail(p.name + ": a detector was stopped at a position with a mate");
    ++with_mate;
    check_answer(p.name, p.state, run);
    // The first of them, travelling moves first, in generate_moves' order.
    t5d::MoveList moves;
    t5d::generate_moves(p.state, moves);
    std::optional<Move> first;
    for (const bool travels : {true, false}) {
      for (const Move& m : moves) {
        if (!first && m.jump() == travels && std::find(want->begin(), want->end(), m) != want->end()) first = m;
      }
    }
    if (!first || !run.out.turn || !(run.out.turn->front() == *first)) {
      fail(p.name + ": the check's mate is " + (run.out.turn ? text(run.out.turn->front()) : std::string("none")) + ", the first is " + (first ? text(*first) : std::string("none")));
    }
    const std::size_t travelling = static_cast<std::size_t>(std::count_if(want->begin(), want->end(), [](const Move& m) { return m.jump(); }));
    if (travelling > 0 && travelling < want->size()) ++both_kinds;
    if (want->size() > 1) ++several;
  }
  std::printf("  %zu turn starts of random games (%zu passed over: over 400 turns, or too much for the judge): %zu with a mate by one move, each found, the first of its order (%zu with several, "
              "%zu with one that travels and one that does not); none claimed at the other %zu, where %zu checks left a move undecided\n",
              compared, passed_over, with_mate, several, both_kinds, compared - with_mate, unfinished);
  CHECK(compared > with_mate);
  CHECK(with_mate > 0);
  if (every_position()) {
    CHECK(with_mate >= 80);
    CHECK(both_kinds >= 5);
  }
}

TEST(mate_check_with_no_mate_proven_the_search_is_the_same) {
  // The engine's search, every device on, at depth 3 and 400 nodes: with the check on where it proves no mate, and with it
  // off. With both nets, and at the starts of random games too.
  std::vector<Pos> list = sampled(positions(), "the same search with the check on");
  for (std::size_t i = 0; i < random_starts().size(); i += 40) list.push_back(random_starts()[i]);
  std::size_t compared = 0;
  std::size_t checks = 0;
  for (const Pos& p : list) {
    for (int net = 0; net < 2; ++net) {
      SearchOptions o = full(true);
      o.node_limit = 400;
      const Run probe = run_search(net_of(net), p.state, 1, check_alone());
      if (probe.out.mate_check.end == RootMateEnd::Mate) continue;
      check_same_search(p.name + ", " + net_name(net), net_of(net), p.state, 3, o);
      ++compared;
      checks += probe.out.mate_check.checks > 0 ? 1 : 0;
    }
  }
  std::printf("  %zu searches equal node for node, %zu of them with a check that the detector answered\n", compared, checks);
  CHECK(compared > 0);
  CHECK(checks > 0);
}

TEST(mate_check_a_search_kept_through_a_game_stays_the_same) {
  // The engine keeps one search from turn to turn, with its table and its history. So two are kept here over the turn starts
  // of whole games, one with the check on and one with it off, and every search of theirs is the same until the check mates:
  // it leaves nothing behind that a later turn could read, and takes nothing away. The history is compared as well, and how
  // many entries the tables hold.
  const auto make = [](bool check) {
    SearchOptions o = full(check);
    o.node_limit = 300;
    return std::make_unique<Search>(boot(), o);
  };
  std::unique_ptr<Search> on;
  std::unique_ptr<Search> off;
  std::size_t games = 0;
  std::size_t searches = 0;
  std::size_t checks = 0;
  std::size_t remembered = 0;
  bool taken = false;
  std::size_t game = 0;
  for (const Pos& p : random_starts()) {
    if (p.name.ends_with(", turn 1")) {
      taken = game++ % (every_position() ? 12 : 3) == 0;
      if (taken) {
        ++games;
        on = make(true);
        off = make(false);
      }
    }
    if (!taken) continue;
    const SearchOutcome a = on->run(p.state, 3);
    const SearchOutcome b = off->run(p.state, 3);
    if (a.mate_check.end == RootMateEnd::Mate) {
      taken = false;  // the game would be over
      continue;
    }
    ++searches;
    checks += a.mate_check.checks;
    bool history = true;
    t5d::MoveList moves;
    t5d::generate_moves(p.state, moves);
    for (const Move& m : moves) {
      const int kept = off->history().value(p.state.to_move(), m);
      history = history && on->history().value(p.state.to_move(), m) == kept;
      remembered += kept != 0 ? 1 : 0;
    }
    const bool table = on->table()->occupied() == off->table()->occupied();
    if (!same(a, b) || !history || !table) {
      fail(p.name + ": the search kept from turn to turn is not the one with the check off" + (history ? "" : ", nor its history") + (table ? "" : ", nor its table"));
      taken = false;
    }
  }
  std::printf("  %zu games, %zu searches with the table and history carried on: equal with the check on and off, %zu checks answered on the way, %zu moves with a history\n", games, searches, checks,
              remembered);
  CHECK(searches > 0);
  CHECK(remembered > 0);
  CHECK(checks > 0);
}

TEST(mate_check_nm15_no_mate_claimed_that_plain_minimax_refutes) {
  // NM15's second half: with the pruning, the reductions, the null move, the candidate limit and the check on, a proven win is
  // a win of plain minimax at least as soon, and a proven loss a loss. Plain minimax takes its verdicts from a generator run to
  // its end, and reads a mate at distance d in a tree of d + 1 turns (at depth 0 a node is evaluated, mated or not). (NM15's
  // first half has all of that off, the check with it: tests/test_search_order.cpp and the heuristics' suite hold it.)
  std::vector<Pos> list = {{"a check answered on another board", across_three_timelines(true)}, {"the same mating", across_three_timelines(false)},
                           {"two boards to play", mate_beside_a_board_to_play()},               {"a pinned mate", pinned_mate(false)},
                           {"a free rook's mate", pinned_mate(true)},                           {"a stalemating move", stalemating_move()}};
  for (const Pos& p : sampled(positions(), "NM15 with the check")) list.push_back(p);
  for (std::size_t i = 0; i < random_starts().size(); i += every_position() ? std::size_t{16} : std::size_t{4}) list.push_back(random_starts()[i]);
  std::size_t searches = 0;
  std::size_t by_check = 0;
  std::size_t by_search = 0;
  std::size_t too_large = 0;
  for (const Pos& p : list) {
    for (const int depth : {1, 3}) {
      SearchOptions o = full(true);
      o.node_limit = 600;
      const Run run = run_search(boot(), p.state, depth, o);
      ++searches;
      const SearchResult& r = run.out.result;
      if (fractal::is_mate_score(r.value) && !r.proven) fail(p.name + ": a mate score not proven");
      if (!fractal::proves_win(r) && !fractal::proves_loss(r)) continue;
      const int d = fractal::mate_distance(r.value);
      if (d > 3 || tree_size(p.state, d + 1, kTreeCap) > kTreeCap) {
        ++too_large;
        continue;
      }
      const int v = reference(0).value(p.state, d + 1, 0);
      if (fractal::proves_win(r) ? v < r.value : v > r.value) {
        fail(p.name + ", depth " + std::to_string(depth) + ": a proven mate at distance " + std::to_string(d) + " that plain minimax puts at " + std::to_string(v));
      }
      ++(run.out.turn_from == RootTurn::MateCheck ? by_check : by_search);
    }
  }
  std::printf("  %zu searches: %zu mates by the check and %zu by the search, each one plain minimax's too; %zu whose tree is too large for it\n", searches, by_check, by_search, too_large);
  CHECK(by_check > 0);
  if (every_position()) CHECK(by_search > 0);
}

// ---- the detector: its budgets, and when it is believed ------------------------------------------------------------

// Every detector call that a case's search made (a seam is a plain function, so its log is a global).
struct DetectorLog {
  std::vector<GameState> asked;
  std::vector<SearchBudget> budgets;
  std::vector<std::uint64_t> spent;
  bool hypercuboid = true;
};
DetectorLog* g_log = nullptr;

MateResult logging_detector(const GameState& s, Detector d, const SearchBudget& b) {
  const MateResult r = t5d::detect_mate(s, d, b);
  g_log->asked.push_back(s);
  g_log->budgets.push_back(b);
  g_log->spent.push_back(r.stats.nodes);
  g_log->hypercuboid = g_log->hypercuboid && d == Detector::Hypercuboid;
  return r;
}

// Spends all it is given and decides nothing.
MateResult spends_all(const GameState&, Detector, const SearchBudget& b) {
  MateResult r;
  r.verdict = Outcome::Unknown;
  r.stats.stopped_by_budget = true;
  r.stats.nodes = b.max_nodes;
  return r;
}

TEST(mate_check_the_budgets_of_a_move_and_of_the_whole) {
  // A position whose mate comes after other checks: found among the random starts by the report alone.
  const Pos* chosen = nullptr;
  Run whole;
  for (const Pos& p : random_starts()) {
    Run run = run_search(boot(), p.state, 1, check_alone());
    if (run.out.mate_check.end == RootMateEnd::Mate && run.out.mate_check.checks >= 3) {
      chosen = &p;
      whole = std::move(run);
      break;
    }
  }
  REQUIRE(chosen != nullptr);
  const GameState& s = chosen->state;
  const std::uint64_t spent = whole.out.mate_check.spent();
  // Each call: the hypercuboid detector, a position in check, the move's budget or what is left of the whole.
  DetectorLog log;
  g_log = &log;
  SearchSeams seams;
  seams.detect_mate = &logging_detector;
  SearchOptions o = full(true);
  o.root_mate_nodes = 777;
  o.root_mate_stored = 54321;
  o.root_mate_total = 900;
  o.node_limit = 1;
  const Run run = run_search(boot(), s, 1, o, seams);
  g_log = nullptr;
  const RootMateReport& r = run.out.mate_check;
  CHECK(log.hypercuboid);
  CHECK(log.asked.size() >= static_cast<std::size_t>(r.checks));
  std::uint64_t nodes = 0;
  bool capped = false;
  for (std::size_t i = 0; i < static_cast<std::size_t>(r.checks); ++i) {
    CHECK(in_check(log.asked[i]));
    CHECK_EQ(log.budgets[i].max_stored, std::size_t{54321});
    CHECK(!log.budgets[i].max_time.has_value());
    // At most the move's budget, and at most the whole less what the calls before it spent and the moves played.
    CHECK(log.budgets[i].max_nodes <= 777);
    CHECK(log.budgets[i].max_nodes <= 900 - nodes);
    capped = capped || log.budgets[i].max_nodes < 777;
    nodes += log.spent[i];
  }
  CHECK_EQ(nodes, r.detector_nodes);
  CHECK_EQ(r.spent(), r.moves + nodes);
  // The whole's limit, to the node: with exactly what the mate took it is found; with one less it is not.
  SearchOptions exact = full(true);
  exact.root_mate_total = spent;
  const Run found = run_search(boot(), s, 1, exact);
  CHECK(found.out.mate_check == whole.out.mate_check);
  CHECK(found.out.turn == whole.out.turn);
  exact.root_mate_total = spent - 1;
  const Run short_of_it = run_search(boot(), s, 1, exact);
  CHECK(short_of_it.out.mate_check.end != RootMateEnd::Mate);
  CHECK(short_of_it.out.mate_check.spent() <= spent);
  check_same_search(chosen->name + ", one node short", boot(), s, 1, exact);
  // A limit of one: one move played, and no more.
  exact.root_mate_total = 1;
  const Run one = run_search(boot(), s, 1, exact);
  CHECK(one.out.mate_check.end == RootMateEnd::Limit);
  CHECK_EQ(one.out.mate_check.moves, std::uint64_t{1});
  CHECK_EQ(one.out.mate_check.detector_nodes, std::uint64_t{0});
  // One node a call: every check is left undecided, and the mate is the search's to find.
  SearchOptions starved = full(true);
  starved.root_mate_nodes = 1;
  const Run undecided = run_search(boot(), s, 1, starved);
  CHECK(undecided.out.mate_check.end == RootMateEnd::NoMate);
  CHECK(undecided.out.mate_check.checks > 0);
  CHECK_EQ(undecided.out.mate_check.undecided, undecided.out.mate_check.checks);
  check_same_search(chosen->name + ", one node a call", boot(), s, 1, starved);
  // What an undecided call spent counts towards the whole as well: four calls of 300 pass a limit of 1,000.
  SearchOptions spending = full(true);
  spending.root_mate_nodes = 300;
  spending.root_mate_total = 1000;
  SearchSeams spender;
  spender.detect_mate = &spends_all;
  const Run limited = run_search(boot(), s, 1, spending, spender);
  CHECK(limited.out.mate_check.end == RootMateEnd::Limit);
  CHECK(limited.out.mate_check.checks >= 3 && limited.out.mate_check.checks <= 4);
  CHECK_EQ(limited.out.mate_check.undecided, limited.out.mate_check.checks);
  CHECK(limited.out.mate_check.spent() <= 1000);
  std::printf("  %s: the mate took %llu (%llu moves, %llu checks): found with that much, not with one less; under 777 a call and 900 in all, %llu calls%s\n", chosen->name.c_str(),
              static_cast<unsigned long long>(spent), static_cast<unsigned long long>(whole.out.mate_check.moves), static_cast<unsigned long long>(whole.out.mate_check.checks),
              static_cast<unsigned long long>(r.checks), capped ? ", one of them given what was left" : "");
}

// Planted detector answers, each for every position it is asked about.
MateResult planted(Outcome verdict, bool exhaustive, bool stopped) {
  MateResult r;
  r.verdict = verdict;
  r.stats.exhaustive = exhaustive;
  r.stats.stopped_by_budget = stopped;
  return r;
}
MateResult says_mate_unfinished(const GameState&, Detector, const SearchBudget&) { return planted(Outcome::Checkmate, false, false); }
MateResult says_mate_stopped(const GameState&, Detector, const SearchBudget&) { return planted(Outcome::Checkmate, true, true); }
MateResult says_unknown(const GameState&, Detector, const SearchBudget&) { return planted(Outcome::Unknown, false, true); }
MateResult says_ongoing(const GameState&, Detector, const SearchBudget&) { return planted(Outcome::Ongoing, false, false); }
MateResult says_stalemate(const GameState&, Detector, const SearchBudget&) { return planted(Outcome::Stalemate, true, false); }
MateResult throws(const GameState&, Detector, const SearchBudget&) { throw std::bad_alloc(); }
bool never_in_check(const GameState&) { return false; }

TEST(mate_check_what_a_detector_must_say_to_be_believed) {
  const GameState s = mate_in_one();
  struct Plant {
    const char* name;
    MateResult (*detect)(const GameState&, Detector, const SearchBudget&);
    bool believed;
    bool undecided;
  };
  // Only a search that ran to its end proves that there is no legal turn; with check status asked of in_check, its own split
  // between checkmate and stalemate is not read (as at a node: search.hpp, "The budget rule").
  // One that throws, out of memory say, proves nothing either, and doesn't cost the search its answer.
  for (const Plant& p : {Plant{"one that throws", &throws, false, true}, Plant{"checkmate, not exhaustive", &says_mate_unfinished, false, false}, Plant{"checkmate, stopped by its budget", &says_mate_stopped, false, false},
                         Plant{"unknown", &says_unknown, false, true}, Plant{"a legal turn", &says_ongoing, false, false}, Plant{"no legal turn, called a stalemate", &says_stalemate, true, false}}) {
    SearchSeams seams;
    seams.detect_mate = p.detect;
    const Run run = run_search(boot(), s, 1, full(true), seams);
    const RootMateReport& r = run.out.mate_check;
    if ((r.end == RootMateEnd::Mate) != p.believed) fail(std::string(p.name) + ": the check's end is " + fractal::root_mate_end_name(r.end));
    if (r.checks == 0) fail(std::string(p.name) + ": the detector was not asked");
    if (r.undecided != (p.undecided ? r.checks : 0)) fail(std::string(p.name) + ": " + std::to_string(r.undecided) + " calls counted undecided");
    if (!p.believed) check_same_search(p.name, boot(), s, 1, full(true), seams);
  }
  // Where in_check says no, the detector is not asked at all.
  SearchSeams seams;
  seams.in_check = &never_in_check;
  const Run none = run_search(boot(), s, 1, full(true), seams);
  CHECK(none.out.mate_check.end == RootMateEnd::NoMate);
  CHECK_EQ(none.out.mate_check.checks, std::uint64_t{0});
  CHECK(none.out.mate_check.turns > 0);
  std::printf("  a throw, an answer of checkmate that is unfinished or stopped, unknown, and a legal turn: no mate, the same search as with the check off; no legal turn in check: "
              "a mate; not in check: not asked\n");
}

// ---- told to stop; the node limit -----------------------------------------------------------------------------------

TEST(mate_check_told_to_stop_between_two_moves) {
  const GameState s = stalemating_move();  // no mate: every move is played when nothing stops it
  const Run all = run_search(boot(), s, 2, full(true));
  const std::uint64_t moves = all.out.mate_check.moves;
  REQUIRE(moves >= 6);
  int stops = 0;
  for (const std::uint64_t at : {std::uint64_t{1}, std::uint64_t{4}, moves}) {
    // Its own seam: the check ends before the move it was asked at, and the search, which nothing stops, is the one with the
    // check off. The stop predicate is not asked by the check: its polls are those of the search with the check off.
    std::uint64_t asked = 0;
    std::uint64_t polls = 0;
    SearchSeams seams;
    seams.told_to_stop = [&asked, at] { return ++asked >= at; };
    seams.should_stop = [&polls] {
      ++polls;
      return false;
    };
    const Run run = run_search(boot(), s, 2, full(true), seams);
    CHECK(run.out.mate_check.end == RootMateEnd::Stopped);
    CHECK_EQ(run.out.mate_check.looks, at);
    CHECK_EQ(run.out.mate_check.moves, at - 1);
    CHECK_EQ(asked, at);
    CHECK_EQ(polls + 1, run.out.counters.nodes);
    const Run off = run_search(boot(), s, 2, full(false));
    CHECK(same(run.out, off.out));
    ++stops;
  }
  // Without it the stop predicate is asked. Told to stop during the check, the search still enters its first root, and has a
  // legal turn.
  for (const std::uint64_t at : {std::uint64_t{1}, std::uint64_t{4}, moves}) {
    std::uint64_t polls = 0;
    SearchSeams seams;
    seams.should_stop = [&polls, at] { return ++polls >= at; };
    const Run run = run_search(boot(), s, 2, full(true), seams);
    CHECK(run.out.mate_check.end == RootMateEnd::Stopped);
    CHECK_EQ(run.out.mate_check.looks, at);
    CHECK(run.out.stopped);
    CHECK_EQ(run.out.counters.nodes, std::uint64_t{1});
    REQUIRE(run.out.turn.has_value());
    CHECK(replayed(s, *run.out.turn).has_value());
    ++stops;
  }
  std::printf("  stopped before the first, the fourth and the last of %llu moves, by each seam (%d stops): the search after it is the one with the check off, or stops with a "
              "legal turn\n",
              static_cast<unsigned long long>(moves), stops);
}

TEST(mate_check_the_node_limit_does_not_bind_it) {
  const GameState s = mate_in_one();
  SearchOptions o = full(true);
  o.node_limit = 1;
  check_answer("a node limit of 1", s, run_search(boot(), s, 3, o));
  o.root_mate_check = false;
  const Run off = run_search(boot(), s, 3, o);
  CHECK(off.out.stopped);
  CHECK(!fractal::proves_win(off.out.result));
  // Deterministic: the same report and the same outcome twice, and at positions with no mate.
  std::size_t twice = 0;
  for (const Pos& p : sampled(positions(), "the check twice")) {
    SearchOptions limited = full(true);
    limited.node_limit = 60;
    const Run a = run_search(boot(), p.state, 3, limited);
    const Run b = run_search(boot(), p.state, 3, limited);
    if (!same(a.out, b.out) || !(a.out.mate_check == b.out.mate_check)) fail(p.name + ": two searches differ");
    ++twice;
  }
  std::printf("  under a limit of one node the mate is proven, where the search alone is stopped without it; %zu searches made twice are equal\n", twice);
}

}  // namespace

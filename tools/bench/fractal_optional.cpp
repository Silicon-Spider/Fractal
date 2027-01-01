// tools/bench/fractal_optional.cpp - fractal-optional: what the recorded games play on optional
// boards, set against the search's candidate set (docs/SPEC.md 5.3, 5.5; NT3, NT6). New code,
// written for Fractal. It holds no rule of its own: every move, status and verdict is the copied
// rules engine's, and which moves the candidate set leaves out is read from the search's own
// scorer (include/fractal/search.hpp: OptionScorer, BandLayout::read).
//
// THE SET IS SPEC 5.5'S, AS WORDED: every scorer here is made with BRANCHES LAST off. The default search has it on since
// 1 January 2027 (docs/gates/G1c-turn-order.md) and leaves out more: below the root, a capture from an optional board that
// makes a timeline and does not promote is no candidate of its. The figures of docs/MEASUREMENTS.md, entry 23, are of the
// set as worded, and this tool goes on giving them.
//
//   fractal-optional --records DIR [--strict] [--turns CAP] [--as-search] [--examples N]
//
// GAMES: the *.5dpgn records of DIR in file-name order that replay to their end - in parse mode
// (no check ruling: the reading fractal-bench and fractal-legality take), or with --strict under
// the engine's check ruling. A record that cannot be read or does not replay is left out and
// counted. Buckets are by the boards at the turn start: under 50, 50-99, 100-199, 200 and more.
//
// AT EVERY TURN START of those games, for the player to move:
//  - an OPTIONAL BOARD is a playable board of theirs that is not mandatory (T6), as the search has
//    it (OptionScorer::optional_board). A move is FROM the board it leaves, and QUIET unless it
//    captures or promotes;
//  - the turn the game played is OUTSIDE THE CANDIDATE SET when it holds a quiet move from an
//    optional board (5.5: below the root the search takes only turns that leave each optional
//    board, or capture or promote on it). The count is taken from the moves by the search's own
//    two tests, and is held to the search's reading of the same turn: the sum of the search
//    scorer's option scores (role Below, no hint; the bootstrap net's ordering values, which
//    place a move within a band and never choose its band), read by BandLayout::read. That
//    holds the band arithmetic to the definition over every recorded turn; it is not a second
//    definition. A difference is counted, and the tool exits 1.
//
// PRINTED, for each bucket with a turn start and for all of them:
//  1. Turn starts, those in check (R1) and those with an optional board; and the turns played
//     with a move from or onto an optional board (the count Temporal-5D's log gives, which spec
//     5.2 quotes), with a move from one, and outside the candidate set, in check and not.
//  2. The moves played from optional boards, by class: a capture or promotion; a quiet move
//     within the board, by a pawn or brawn or by another piece; a quiet jump that does not
//     branch, onto a board that was mandatory or optional at the turn start; a quiet branching
//     jump. With each: how many were played in check, how many would alone have met the turn's
//     obligations (the move applied by itself to the turn start: T5), and how many left a board
//     on an inactive timeline.
//  3. The turns outside the candidate set, by the class of their first quiet move from an
//     optional board: those played in check; those that are that one move and nothing else; the
//     turn WITHOUT its quiet moves from optional boards (the other moves, in order: unplayable -
//     one does not apply, or the obligations are unmet; unsafe - a royal is left capturable, C4;
//     check lost - legal, but the game's turn gives check and this one does not; no check lost -
//     legal otherwise, whatever check either gives); and whether any legal turn lay INSIDE the
//     candidate set, from a generator under the search's scorer, whose first turn sums below
//     zero exactly when none does (2,000,000 generator nodes; undecided if they run out); and,
//     of the turns played in check with a legal turn inside the set, how many were that one move.
//  4. The OPTIONS of turn starts with an optional board: the pseudo-legal moves that
//     t5d::generate_moves lists from each optional board, quiet and capturing or promoting; how
//     many of those boards are on an inactive timeline, and so are never mandatory unless the
//     timeline is activated (T6, T11); the quiet ones a turn start; and the size of the option
//     space with the optional band over its size without it, as a power of ten (the sum over
//     optional boards of log10((1 + c + q) / (1 + c)), c and q the board's capturing and quiet
//     options). That is a ratio of two option spaces. It is not the ratio of legal turns, and no
//     bound on that ratio follows from it. The generator's axes hold two kinds of option that this
//     count leaves out of both spaces: arrivals, and J6's branching twin of every jump between
//     two playable boards (t5d/turngen.hpp). Then the quiet options by class, at turn starts in
//     check and not.
//  5. The LEGAL TURNS of turn starts with an optional board, unless --turns 0: a generator under
//     the search's scorer is pulled for up to CAP turns (10,000 by default; 2,000,000 generator
//     nodes). The turns that sum at least zero are the candidate set, and they come first. A
//     turn start is EXACT when the generator was exhausted, CAPPED when the candidates were all
//     counted and the turns after them reached the cap, and UNCOUNTED when the candidates alone
//     reached the cap or the budget ran out. The candidates are also given in check and not.
//     With --as-search the generator has the budget Search gives a node's own (SearchOptions'
//     defaults, as Search::node builds it: generator_nodes on top of the position's move
//     count, and generator_stored positions held; 5.4) in place of the 2,000,000 nodes, so
//     that sections 5, 7 and 8 say what a node of the search could pull.
//  6. ONE-MOVE TURNS from an optional board: the quiet moves from an optional board that, applied
//     alone to the turn start, are a legal turn (submission_status Safe) - a branch that moves
//     the present back (T8), a timeline reactivated behind it (T12), or a jump onto the last
//     mandatory board (T6). For turn starts in check and not: how many have one, how many such
//     turns there are, and how often the game's turn was one; and the same class by class, with
//     how many of a class's turn starts also have a legal turn inside the candidate set (the
//     test of section 3) and how often the game's turn was one there.
//  7. THE GAME'S TURN IN THE SEARCH'S ORDER, unless --turns 0: where the game's turn lies outside
//     the candidate set, its place among the turns the pull of section 5 yields from outside the
//     set (the game's turn is known by the position after it, t5d::same_position), and whether
//     it sums as the first of them does: turns of one sum come in the generator's fixed order.
//     By whether the mover is in check and whether a legal turn lies inside the set. A node of
//     the search pulls from the full set while it has searched no turn or its best is a mated
//     score (6.3), so where no legal turn lies inside the set the search as built searches the
//     first turn of this order and goes on only while every turn it has searched is mated. Not
//     reached: the pull ended before the game's turn, at its cap or its budget. After each row,
//     the same for those of its turns that are one quiet branching move and nothing else; and
//     with each row the median number of one-move turns (section 6) at its turn starts.
//  8. THE TURNS WITH ONE QUIET MOVE FROM AN OPTIONAL BOARD, unless --turns 0: the legal turns that
//     hold exactly one, which by the scorer's bands come first outside the set; how many a turn
//     start has, in how many of them that move branches, and how many are that move and nothing
//     else. Counted where the pull passed them all: it met a turn with two such moves, or the
//     generator was exhausted.
// HELD TOGETHER, where the pull went far enough: the generator yields the game's turn; its
// one-move turns outside the set are as many as the quiet moves that alone pass the submission
// test (section 6); and no turn with one quiet move from an optional board follows a turn with
// two. A difference is counted, and the tool exits 1.
// Percentiles are nearest rank. --examples N prints the first N turns outside the candidate set
// that are not a single branching move, their quiet moves from optional boards in brackets.
// Exit: 0; 1 when the search's reading differs anywhere, when a count held together differs, or
// when no turn start was read; 2 on an error.

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "fractal/net.hpp"
#include "fractal/search.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/pgn.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"

namespace {

struct Settings {
  std::filesystem::path records;
  bool strict = false;        // --strict: the engine's check ruling in place of parse mode
  bool as_search = false;     // --as-search: the pull under the budget Search gives a node's generator
  std::size_t turns = 10000;  // --turns CAP: the most turns pulled a turn start (0: section 5 is left out)
  std::size_t examples = 0;   // --examples N
};

// The tool's own budget for a generator, in generator nodes.
constexpr std::uint64_t kPullNodes = 2'000'000;

constexpr const char* kUsage =
    "usage: fractal-optional --records DIR [--strict] [--turns CAP] [--as-search] [--examples N]\n"
    "  --records DIR   the *.5dpgn records (required)\n"
    "  --strict        replay under the engine's check ruling (default: parse mode)\n"
    "  --turns CAP     the most legal turns pulled a turn start with an optional board\n"
    "                  (default 10000; 0 leaves the count of legal turns out)\n"
    "  --as-search     pull under the budget the search gives a node's generator, in place\n"
    "                  of 2,000,000 generator nodes\n"
    "  --examples N    print the first N turns outside the candidate set that are not a\n"
    "                  single branching move\n"
    "Exit: 0; 1 when the search's reading or a count held to the generator differs, or no turn\n"
    "start was read; 2 on an error.\n";

std::size_t read_count(std::string_view flag, std::string_view value) {
  std::size_t n = 0;
  const auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), n);
  if (ec != std::errc{} || end != value.data() + value.size()) {
    throw std::invalid_argument(std::string(flag) + ": a count is wanted, not '" + std::string(value) + "'");
  }
  return n;
}

Settings read_settings(int argc, char** argv) {
  Settings st;
  for (int i = 1; i < argc; ++i) {
    const std::string_view flag = argv[i];
    if (flag == "--strict") {
      st.strict = true;
      continue;
    }
    if (flag == "--as-search") {
      st.as_search = true;
      continue;
    }
    if (flag != "--records" && flag != "--turns" && flag != "--examples") {
      throw std::invalid_argument("unknown argument '" + std::string(flag) + "'");
    }
    if (i + 1 >= argc) throw std::invalid_argument(std::string(flag) + " needs a value");
    const std::string_view value = argv[++i];
    if (flag == "--records") {
      st.records = std::filesystem::path(std::string(value));
    } else if (flag == "--turns") {
      st.turns = read_count(flag, value);
    } else {
      st.examples = read_count(flag, value);
    }
  }
  if (st.records.empty()) throw std::invalid_argument("--records DIR is required");
  return st;
}

std::string read_whole_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path.string());
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

// ---- the classes ---------------------------------------------------------------------

enum MoveClass : std::size_t { kCapture = 0, kPawn, kPiece, kJumpMandatory, kJumpOptional, kBranch, kClasses };
constexpr std::array<const char*, kClasses> kClassName = {
    "capture or promotion",          "quiet, in the board, pawn",      "quiet, in the board, piece",
    "quiet jump, onto mandatory",    "quiet jump, onto optional",      "quiet branching jump"};

enum Without : std::size_t { kUnplayable = 0, kUnsafe, kCheckLost, kNoCheckLost, kWithouts };
enum Inside : std::size_t { kYes = 0, kNo, kUndecided, kInsides };

// A place in the search's order (section 7), and the turn starts it is given for.
enum Place : std::size_t { kFirst = 0, kTo10, kTo100, kTo1000, kLater, kNotReached, kPlaces };
constexpr std::size_t kGroups = 3;
constexpr std::array<const char*, kGroups> kGroupName = {"in check, no legal turn inside the set",
                                                         "in check, a legal turn inside the set", "not in check"};
// Section 7's rows: each group, and after it those of its turns that are one quiet branching
// move and nothing else.
constexpr std::size_t kRows = 2 * kGroups;

Place place_of(std::size_t place) {
  return place == 0 ? kNotReached : place == 1 ? kFirst : place <= 10 ? kTo10 : place <= 100 ? kTo100 : place <= 1000 ? kTo1000 : kLater;
}

constexpr std::size_t kBuckets = 5;  // under 50, 50-99, 100-199, 200 and more, all
constexpr std::array<const char*, kBuckets> kBucketName = {"under 50 boards", "50-99 boards", "100-199 boards",
                                                           "200 boards and more", "every turn start"};

std::size_t bucket_of(std::size_t boards) { return boards < 50 ? 0 : boards < 100 ? 1 : boards < 200 ? 2 : 3; }

// The search's test of a board (OptionScorer::optional_board), on the turn start.
bool optional_board(const t5d::GameState& start, int timeline) {
  return start.playable_by_mover(timeline) && !start.mandatory(timeline);
}

bool quiet(const t5d::Move& m) { return !(m.capture() || m.promotes()); }

// The class of a move from an optional board of `start`; nullopt for a move from another board.
std::optional<MoveClass> class_of(const t5d::GameState& start, const t5d::Move& m) {
  if (!optional_board(start, m.from_timeline)) return std::nullopt;
  if (!quiet(m)) return kCapture;
  if (m.physical()) {
    const t5d::PieceKind kind = m.piece.kind();
    return (kind == t5d::PieceKind::Pawn || kind == t5d::PieceKind::Brawn) ? kPawn : kPiece;
  }
  if (m.branching()) return kBranch;
  return start.mandatory(m.to_timeline) ? kJumpMandatory : kJumpOptional;
}

// `m` applied by itself to the turn start: the status of the turn that is that one move, or
// nullopt when it does not apply.
std::optional<t5d::SubmitStatus> alone(const t5d::GameState& start, const t5d::Move& m) {
  t5d::GameState a = start;
  try {
    a.apply(m);
  } catch (const std::exception&) {
    return std::nullopt;
  }
  return a.submission_status();
}

// ---- the tallies ---------------------------------------------------------------------

using Counts = std::array<std::size_t, kClasses>;

struct Tally {
  // 1. turn starts and the turns played
  std::size_t turns = 0, moves = 0, checked = 0;
  std::size_t with_optional = 0, optional_boards = 0;
  std::array<std::size_t, 2> split_with_optional{};  // [in check, not]: turn starts with an optional board
  std::size_t on_optional = 0;                       // a move from or onto an optional board
  std::size_t from_optional = 0;                     // a move from one
  std::size_t outside = 0;                           // a quiet move from one
  std::size_t onto_optional_moves = 0;               // jumps from a mandatory board onto an optional one
  std::array<std::size_t, 2> split_outside{}, split_capture_only{};
  // 2. moves played from optional boards, by class
  Counts n{}, n_checked{}, n_alone{}, n_inactive{};
  // 3. turns outside the candidate set, by the class of their first quiet move from an optional board
  Counts o_turns{}, o_checked{}, o_single{}, o_checked_inside{}, o_checked_inside_single{};
  std::array<std::array<std::size_t, kWithouts>, kClasses> o_without{};
  std::array<std::array<std::size_t, kInsides>, kClasses> o_inside{};
  // 4. options of turn starts with an optional board
  std::size_t option_boards = 0, inactive_boards = 0, inactive_starts = 0, quiet_options = 0, capture_options = 0;
  std::array<Counts, 2> option_class{};  // the quiet options by class, [in check, not]
  std::vector<std::size_t> quiet_a_start;
  std::vector<double> space_ratio_log10;
  // 5. legal turns of turn starts with an optional board
  std::size_t exact = 0, capped = 0, uncounted = 0;
  std::vector<std::size_t> candidates;  // exact and capped turn starts
  std::array<std::vector<std::size_t>, 2> candidates_split;  // the same, [in check, not]
  std::vector<double> full_over_candidates;  // the same turn starts; a lower bound for a capped one
  std::array<std::size_t, 3> ratio_at_least{};  // 2, 10, 100
  std::size_t no_candidate_starts = 0;          // exact or capped, with no legal turn inside the set
  // 6. one-move turns from an optional board, [in check, not]
  std::array<std::size_t, 2> lone_starts{}, lone_total{}, lone_unsafe{}, lone_played{}, single_played{};
  std::array<std::vector<std::size_t>, 2> lone_a_start;  // turn starts that have one
  std::array<Counts, 2> lone_class{};                    // such moves, by class
  std::array<Counts, 2> lone_class_starts{};             // turn starts that have one of the class
  std::array<Counts, 2> lone_class_played{};             // the game's turn was one of the class
  std::array<Counts, 2> lone_class_inside{};             // turn starts that have one and a legal turn inside the set
  std::array<Counts, 2> lone_class_inside_played{};      // the game's turn was one of the class there
  std::array<std::size_t, 2> lone_undecided{};           // turn starts that have one, the set's test undecided
  // 7. the game's turn among the turns outside the candidate set, by row (kRows)
  std::array<std::size_t, kRows> placed{}, sums_as_first{};
  std::array<std::array<std::size_t, kPlaces>, kRows> turn_place{};
  std::array<std::vector<std::size_t>, kRows> lone_where_placed;  // the one-move turns of those turn starts
  // 8. legal turns with exactly one quiet move from an optional board, [in check, not]
  std::array<std::vector<std::size_t>, 2> one_quiet, one_quiet_branching;  // turn starts the pull passed them at
  std::array<std::size_t, 2> one_quiet_open{}, one_quiet_alone{};
  // the search's reading, and the generator held to the game and to the submission test
  std::size_t read = 0, differs = 0, unfit = 0;
  std::size_t unmet = 0, alone_differs = 0, order_breaks = 0;
};

struct Example {
  std::string file;
  int turn = 0;
  char colour = 'w';
  std::size_t boards = 0;
  bool checked = false;
  std::string text;
  const char* cls = "";
  const char* without = "";
};

constexpr std::array<const char*, kWithouts> kWithoutName = {"unplayable", "unsafe", "check lost", "no check lost"};

template <typename T>
T nearest_rank(std::vector<T> v, double percent) {
  if (v.empty()) return T{};
  std::sort(v.begin(), v.end());
  const double rank = std::ceil(percent / 100.0 * static_cast<double>(v.size()));
  const std::size_t index = rank < 1.0 ? 0 : static_cast<std::size_t>(rank) - 1;
  return v[std::min(index, v.size() - 1)];
}

double mean_of(const std::vector<std::size_t>& v) {
  if (v.empty()) return 0.0;
  double sum = 0.0;
  for (const std::size_t x : v) sum += static_cast<double>(x);
  return sum / static_cast<double>(v.size());
}

double share(std::size_t part, std::size_t whole) {
  return whole == 0 ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(whole);
}

// One for a count that goes up when `yes` holds.
constexpr std::size_t one(bool yes) noexcept { return yes ? std::size_t{1} : std::size_t{0}; }

// ---- one turn start ------------------------------------------------------------------

struct Options {
  int timeline = 0;
  std::size_t quiet = 0, capture = 0;
};

// What the generator finds at a turn start with an optional board (sections 5, 7 and 8).
struct LegalTurns {
  enum class State { Exact, Capped, Uncounted } state = State::Uncounted;
  std::size_t candidates = 0, all = 0;
  // The game's turn, known by the position after it (section 7): whether the pull yielded it,
  // its place among the turns from outside the candidate set (1 for the first; 0 when it was
  // not yielded there), and whether it sums as the first of those turns does.
  bool met = false;
  std::size_t place = 0;
  bool sums_as_first = false;
  // The turns with exactly one quiet move from an optional board (section 8). They are the
  // first turns outside the set, and `passed` says the pull saw the last of them.
  bool passed = false;
  std::size_t one_quiet = 0, one_quiet_branching = 0, one_quiet_alone = 0;
  std::size_t order_breaks = 0;  // such a turn after a turn with two: none, by the scorer's proof
};

// `game_after` is the position after the turn the game played at `start`.
LegalTurns count_legal_turns(const t5d::GameState& start, const fractal::OptionScorer& scorer, std::size_t cap,
                             const t5d::SearchBudget& budget, const t5d::GameState& game_after) {
  LegalTurns out;
  try {
    t5d::TurnGenerator gen(start, scorer, t5d::TurnUnit::Successors, budget);
    const std::uint64_t game_key = game_after.zobrist();
    bool past_candidates = false;
    std::size_t outside = 0;
    std::int64_t first_outside = 0;
    while (out.all < cap) {
      const std::optional<t5d::GeneratedTurn> t = gen.next();
      if (!t) {
        if (gen.exhausted()) {
          out.state = LegalTurns::State::Exact;
          out.passed = true;
        }
        return out;  // stopped by its budget: uncounted
      }
      ++out.all;
      const std::int64_t sum = std::llround(t->score);  // an exact integer (5.3)
      if (!past_candidates) {
        if (sum >= 0) {
          ++out.candidates;
        } else {
          past_candidates = true;
          first_outside = sum;
        }
      }
      if (past_candidates) {
        ++outside;
        const int quiet_from_optional = scorer.layout().read(sum).optional_quiet;
        if (quiet_from_optional >= 2) {
          out.passed = true;
        } else if (quiet_from_optional == 1) {
          out.order_breaks += one(out.passed);
          ++out.one_quiet;
          out.one_quiet_alone += one(t->moves.size() == 1);
          for (const t5d::Move& m : t->moves) {
            const std::optional<MoveClass> c = class_of(start, m);
            out.one_quiet_branching += one(c && *c == kBranch);
          }
        }
      }
      if (!out.met && t->result.zobrist() == game_key && t5d::same_position(t->result, game_after)) {
        out.met = true;
        if (past_candidates) {
          out.place = outside;
          out.sums_as_first = sum == first_outside;
        }
      }
    }
    // The cap was reached: the candidates are all counted only if a turn after them was seen.
    if (past_candidates) out.state = LegalTurns::State::Capped;
  } catch (const std::exception&) {
    out.state = LegalTurns::State::Uncounted;
    out.passed = false;  // a generator that threw proves nothing
  }
  return out;
}

// Whether a legal turn lies inside the candidate set (section 3).
Inside candidate_legal(const t5d::GameState& start, const fractal::OptionScorer& scorer) {
  try {
    t5d::TurnGenerator gen(start, scorer, t5d::TurnUnit::Successors, t5d::SearchBudget::nodes(kPullNodes));
    const std::optional<t5d::GeneratedTurn> first = gen.next();
    if (!first) return kUndecided;  // stopped, or exhausted where the game played a turn
    return first->score >= 0.0 ? kYes : kNo;
  } catch (const std::exception&) {
    return kUndecided;
  }
}

int run(int argc, char** argv) {
  const Settings st = read_settings(argc, argv);

  std::vector<std::filesystem::path> files;
  for (const std::filesystem::directory_entry& e : std::filesystem::directory_iterator(st.records)) {
    if (e.is_regular_file() && e.path().extension() == ".5dpgn") files.push_back(e.path());
  }
  std::sort(files.begin(), files.end(), [](const std::filesystem::path& a, const std::filesystem::path& b) {
    return a.filename().string() < b.filename().string();
  });

  const fractal::Net net = fractal::bootstrap_net();
  const fractal::OrderingValues ordering = fractal::ordering_values(net);

  std::array<Tally, kBuckets> tally;
  std::vector<Example> examples;
  std::size_t games = 0, left_out = 0, moves_unapplied = 0;
  t5d::MoveList all, scratch;
  const fractal::SearchOptions search_options{};  // the search's defaults: --as-search pulls under its budget

  for (const std::filesystem::path& path : files) {
    t5d::PgnRecord record = t5d::read_pgn(read_whole_file(path));
    if (record.unreadable || record.headers_unreadable) {
      ++left_out;
      continue;
    }
    // The record must replay to its end, as the tool will read it.
    try {
      t5d::PgnReplay probe(record);
      if (!st.strict) probe.set_check_ruling(t5d::CheckRuling::none());
      while (!probe.finished()) probe.play_next();
    } catch (const std::exception&) {
      ++left_out;
      continue;
    }
    ++games;
    t5d::PgnReplay replay(std::move(record));
    if (!st.strict) replay.set_check_ruling(t5d::CheckRuling::none());

    while (!replay.finished()) {
      const t5d::GameState start = replay.state();
      const t5d::PgnAction& action = replay.record().actions[replay.actions_played()];
      const std::size_t boards = start.multiverse().board_count();
      const bool mover_checked = t5d::in_check(start);
      const std::size_t split = mover_checked ? std::size_t{0} : std::size_t{1};

      // The game's turn, move by move.
      std::vector<t5d::Move> moves;
      std::vector<std::optional<MoveClass>> cls;
      {
        t5d::GameState s = start;
        for (const t5d::PgnMove& written : action.moves) {
          const t5d::Move m = replay.resolve(s, written);
          moves.push_back(m);
          cls.push_back(class_of(start, m));
          s.apply(m);
        }
      }
      replay.play_next();
      const bool gives_check = t5d::in_check(replay.state());

      std::size_t quiet_from_optional = 0, onto_optional = 0;
      bool from_optional = false, captures = false;
      std::optional<MoveClass> first_quiet;
      for (std::size_t i = 0; i < moves.size(); ++i) {
        const t5d::Move& m = moves[i];
        captures = captures || !quiet(m);
        if (cls[i]) {
          from_optional = true;
          if (*cls[i] != kCapture) {
            ++quiet_from_optional;
            if (!first_quiet) first_quiet = cls[i];
          }
        } else if (m.jump() && !m.branching() && optional_board(start, m.to_timeline)) {
          ++onto_optional;
        }
      }
      const bool outside = quiet_from_optional > 0;

      // The search's reading of the same turn.
      const fractal::OptionScorer scorer(start, ordering, fractal::ScoreRole::Below);
      bool read = false, differs = false;
      if (scorer.fits()) {
        std::int64_t sum = 0;
        for (const t5d::Move& m : moves) sum += scorer.move_score(m, m.from_timeline);
        const fractal::SumReading reading = scorer.layout().read(sum);
        read = true;
        differs = reading.hinted != 0 || reading.capture != captures ||
                  reading.optional_quiet < 0 || static_cast<std::size_t>(reading.optional_quiet) != quiet_from_optional;
      }

      // The optional boards and their options.
      std::vector<Options> optional;
      for (const int p : start.playable_timelines()) {
        if (optional_board(start, p)) optional.push_back(Options{p, 0, 0});
      }
      std::vector<std::pair<t5d::Move, MoveClass>> lone;  // legal one-move turns from an optional board
      std::size_t lone_unsafe = 0;
      Counts option_class{};  // the quiet options from optional boards, by class
      double space = 0.0;
      if (!optional.empty()) {
        t5d::generate_moves(start, all);
        for (const t5d::Move& m : all) {
          const auto it = std::find_if(optional.begin(), optional.end(),
                                       [&](const Options& o) { return o.timeline == m.from_timeline; });
          if (it == optional.end()) continue;
          if (!quiet(m)) {
            ++it->capture;
            continue;
          }
          ++it->quiet;
          const MoveClass c = *class_of(start, m);  // engaged: the board passed optional_board above
          ++option_class[c];
          const std::optional<t5d::SubmitStatus> status = alone(start, m);
          if (!status) {
            ++moves_unapplied;
          } else if (*status == t5d::SubmitStatus::Safe) {
            lone.emplace_back(m, c);
          } else if (*status == t5d::SubmitStatus::Unsafe) {
            ++lone_unsafe;
          }
        }
        for (const Options& o : optional) {
          space += std::log10(static_cast<double>(1 + o.capture + o.quiet) / static_cast<double>(1 + o.capture));
        }
      }
      std::size_t inactive_optional = 0;
      for (const Options& o : optional) inactive_optional += one(!start.active(o.timeline));
      std::array<bool, kClasses> lone_has{};
      for (const auto& l : lone) lone_has[l.second] = true;

      // The turn without its quiet moves from optional boards, and the candidate set.
      Without without = kUnplayable;
      Inside inside = kUndecided;
      if (outside) {
        t5d::GameState a = start;
        bool applied = true;
        try {
          for (std::size_t i = 0; i < moves.size(); ++i) {
            if (cls[i] && *cls[i] != kCapture) continue;
            a.apply(moves[i]);
          }
        } catch (const std::exception&) {
          applied = false;
        }
        if (applied) {
          const t5d::SubmitStatus status = a.submission_status();
          if (status == t5d::SubmitStatus::Unsafe) {
            without = kUnsafe;
          } else if (status != t5d::SubmitStatus::ObligationsUnmet) {
            a.submit();
            without = (gives_check && !t5d::in_check(a)) ? kCheckLost : kNoCheckLost;
          }
        }
      }
      // Whether a legal turn lies inside the set: asked where the game's turn lies outside it
      // (section 3) and where the turn start has a one-move turn (section 6).
      if ((outside || !lone.empty()) && scorer.fits()) inside = candidate_legal(start, scorer);

      LegalTurns legal;
      const bool count_legal = !optional.empty() && st.turns > 0 && scorer.fits();
      if (count_legal) {
        // The pull's budget: the tool's own, or with --as-search the one Search gives a node's
        // generator (5.4; Search::node builds it so): its nodes on top of the position's move
        // count, and its positions held.
        t5d::SearchBudget pull = t5d::SearchBudget::nodes(kPullNodes);
        if (st.as_search) {
          pull = t5d::SearchBudget::nodes(search_options.generator_nodes +
                                          static_cast<std::uint64_t>(t5d::count_moves(start, scratch)));
          pull.max_stored = search_options.generator_stored;
        }
        legal = count_legal_turns(start, scorer, st.turns, pull, replay.state());
      }

      const bool single = moves.size() == 1;
      const bool one_branch = single && outside && *first_quiet == kBranch;
      const bool played_lone =
          single && std::any_of(lone.begin(), lone.end(), [&](const auto& l) { return l.first == moves[0]; });

      // Held together, where the pull went far enough: the generator yields the game's turn (a
      // candidate lies among the candidates, which a capped pull also counted), and its one-move
      // turns outside the set are as many as the moves that alone pass the submission test.
      const bool unmet = count_legal && !legal.met &&
                         (legal.state == LegalTurns::State::Exact || (legal.state == LegalTurns::State::Capped && !outside));
      const bool alone_differs = count_legal && legal.passed && legal.one_quiet_alone != lone.size();
      // The game's turn in the search's order (section 7), where it lies outside the set.
      const bool placed = count_legal && outside && inside != kUndecided;
      const std::size_t group = !mover_checked ? std::size_t{2} : inside == kNo ? std::size_t{0} : std::size_t{1};

      for (const std::size_t k : {bucket_of(boards), kBuckets - 1}) {
        Tally& t = tally[k];
        ++t.turns;
        t.moves += moves.size();
        t.checked += one(mover_checked);
        t.read += one(read);
        t.differs += one(differs);
        t.unfit += one(!scorer.fits());
        t.unmet += one(unmet);
        t.alone_differs += one(alone_differs);
        t.order_breaks += legal.order_breaks;
        t.on_optional += one(from_optional || onto_optional > 0);
        t.from_optional += one(from_optional);
        t.outside += one(outside);
        t.onto_optional_moves += onto_optional;
        for (std::size_t i = 0; i < moves.size(); ++i) {
          if (!cls[i]) continue;
          const std::size_t c = *cls[i];
          ++t.n[c];
          t.n_checked[c] += one(mover_checked);
          t.n_inactive[c] += one(!start.active(moves[i].from_timeline));
          const std::optional<t5d::SubmitStatus> status = alone(start, moves[i]);
          t.n_alone[c] += one(status && *status != t5d::SubmitStatus::ObligationsUnmet);
        }
        if (outside) {
          const std::size_t c = *first_quiet;
          ++t.o_turns[c];
          t.o_checked[c] += one(mover_checked);
          t.o_single[c] += one(single);
          ++t.o_without[c][without];
          ++t.o_inside[c][inside];
          t.o_checked_inside[c] += one(mover_checked && inside == kYes);
          t.o_checked_inside_single[c] += one(mover_checked && inside == kYes && single);
        }
        if (optional.empty()) continue;
        ++t.with_optional;
        t.optional_boards += optional.size();
        ++t.split_with_optional[split];
        if (outside) {
          ++t.split_outside[split];
        } else if (from_optional) {
          ++t.split_capture_only[split];
        }
        t.option_boards += optional.size();
        t.inactive_boards += inactive_optional;
        t.inactive_starts += one(inactive_optional > 0);
        std::size_t quiet_here = 0;
        for (const Options& o : optional) {
          t.quiet_options += o.quiet;
          t.capture_options += o.capture;
          quiet_here += o.quiet;
        }
        for (std::size_t c = 0; c < kClasses; ++c) t.option_class[split][c] += option_class[c];
        t.quiet_a_start.push_back(quiet_here);
        t.space_ratio_log10.push_back(space);
        if (count_legal) {
          if (legal.state == LegalTurns::State::Uncounted) {
            ++t.uncounted;
          } else {
            ++(legal.state == LegalTurns::State::Exact ? t.exact : t.capped);
            t.candidates.push_back(legal.candidates);
            t.candidates_split[split].push_back(legal.candidates);
            if (legal.candidates == 0) {
              ++t.no_candidate_starts;
            } else {
              const double ratio = static_cast<double>(legal.all) / static_cast<double>(legal.candidates);
              t.full_over_candidates.push_back(ratio);
              t.ratio_at_least[0] += one(ratio >= 2.0);
              t.ratio_at_least[1] += one(ratio >= 10.0);
              t.ratio_at_least[2] += one(ratio >= 100.0);
            }
          }
          if (legal.passed) {
            t.one_quiet[split].push_back(legal.one_quiet);
            t.one_quiet_branching[split].push_back(legal.one_quiet_branching);
            t.one_quiet_alone[split] += legal.one_quiet_alone;
          } else {
            ++t.one_quiet_open[split];
          }
        }
        if (placed) {
          for (const std::size_t r : {2 * group, 2 * group + 1}) {
            if (r % 2 == 1 && !one_branch) continue;
            ++t.placed[r];
            ++t.turn_place[r][place_of(legal.place)];
            t.sums_as_first[r] += one(legal.sums_as_first);
            t.lone_where_placed[r].push_back(lone.size());
          }
        }
        if (!lone.empty()) {
          ++t.lone_starts[split];
          t.lone_a_start[split].push_back(lone.size());
        }
        t.lone_total[split] += lone.size();
        t.lone_unsafe[split] += lone_unsafe;
        for (const auto& l : lone) ++t.lone_class[split][l.second];
        for (std::size_t c = 0; c < kClasses; ++c) {
          t.lone_class_starts[split][c] += one(lone_has[c]);
          t.lone_class_inside[split][c] += one(lone_has[c] && inside == kYes);
        }
        t.lone_undecided[split] += one(!lone.empty() && inside == kUndecided);
        t.lone_played[split] += one(played_lone);
        if (played_lone) ++t.lone_class_played[split][*cls[0]];
        if (played_lone && inside == kYes) ++t.lone_class_inside_played[split][*cls[0]];
        t.single_played[split] += one(single && outside);
      }

      if (outside && !(single && *first_quiet == kBranch) && examples.size() < st.examples) {
        std::string text;
        for (std::size_t i = 0; i < action.moves.size(); ++i) {
          const bool mark = cls[i] && *cls[i] != kCapture;
          if (i > 0) text += ' ';
          if (mark) text += '[';
          text += action.moves[i].text;
          if (mark) text += ']';
        }
        examples.push_back(Example{path.filename().string(), action.turn_number,
                                   action.colour == t5d::Colour::White ? 'w' : 'b', boards, mover_checked, std::move(text),
                                   kClassName[*first_quiet], kWithoutName[without]});
      }
    }
  }

  const Tally& whole = tally[kBuckets - 1];
  std::printf("fractal-optional: records %s, %s\n", st.records.string().c_str(),
              st.strict ? "under the engine's check ruling" : "parse mode");
  std::printf("records          %zu files: %zu replayed to the end, %zu left out\n", files.size(), games, left_out);
  std::printf("the search's reading  %zu turns read, %zu differ from the classes below; %zu turn starts with no layout\n",
              whole.read, whole.differs, whole.unfit);
  if (st.turns > 0) {
    if (st.as_search) {
      std::printf("the pull              the search's budget for a node's generator: %llu nodes on top of the position's move "
                  "count, %zu positions held\n",
                  static_cast<unsigned long long>(search_options.generator_nodes), search_options.generator_stored);
    } else {
      std::printf("the pull              %llu generator nodes a turn start\n", static_cast<unsigned long long>(kPullNodes));
    }
    std::printf("the generator         %zu turn starts where it did not yield the game's turn; %zu where its one-move turns are "
                "not as many as the moves that pass alone; %zu turns with one quiet move from an optional board after a turn "
                "with two\n",
                whole.unmet, whole.alone_differs, whole.order_breaks);
  }
  if (moves_unapplied > 0) std::printf("moves that did not apply alone: %zu\n", moves_unapplied);

  for (std::size_t k = 0; k < kBuckets; ++k) {
    const Tally& t = tally[k];
    if (t.turns == 0) continue;
    std::printf("\n== %s: %zu turn starts, %zu moves played; the mover in check at %zu\n", kBucketName[k], t.turns, t.moves,
                t.checked);
    std::printf("1. turn starts with an optional board   %zu (%.1f%%), %.2f optional boards a turn start; in check %zu, not %zu\n",
                t.with_optional, share(t.with_optional, t.turns),
                static_cast<double>(t.optional_boards) / static_cast<double>(t.turns), t.split_with_optional[0],
                t.split_with_optional[1]);
    std::printf("   played: a move from or onto one      %zu (%.2f%%)\n", t.on_optional, share(t.on_optional, t.turns));
    std::printf("   played: a move from one              %zu (%.2f%%); jumps from a mandatory board onto one: %zu moves\n",
                t.from_optional, share(t.from_optional, t.turns), t.onto_optional_moves);
    std::printf("   played: outside the candidate set    %zu (%.2f%%)  (spec 5.5's set, BRANCHES LAST off)\n", t.outside, share(t.outside, t.turns));
    std::printf("   in check, with an optional board     %zu turn starts: outside the set %zu, a capture or promotion from one "
                "and no quiet move %zu\n",
                t.split_with_optional[0], t.split_outside[0], t.split_capture_only[0]);
    std::printf("   not in check, with an optional board %zu turn starts: outside the set %zu, a capture or promotion from one "
                "and no quiet move %zu\n",
                t.split_with_optional[1], t.split_outside[1], t.split_capture_only[1]);

    std::printf("2. moves played from an optional board\n");
    std::printf("   %-28s %7s %9s %16s %18s\n", "class", "moves", "in check", "alone a turn", "inactive timeline");
    for (std::size_t c = 0; c < kClasses; ++c) {
      std::printf("   %-28s %7zu %9zu %16zu %18zu\n", kClassName[c], t.n[c], t.n_checked[c], t.n_alone[c], t.n_inactive[c]);
    }

    std::printf("3. turns outside the candidate set, by their first quiet move from an optional board\n");
    std::printf("   %-28s %6s %9s %9s | %10s %7s %11s %14s | %7s %5s %10s | %16s %9s\n", "class", "turns", "in check",
                "one move", "unplayable", "unsafe", "check lost", "no check lost", "inside", "none", "undecided",
                "in check, inside", "one move");
    Counts sum{};
    std::array<std::size_t, kWithouts> sum_without{};
    std::array<std::size_t, kInsides> sum_inside{};
    for (std::size_t c = kPawn; c < kClasses; ++c) {
      std::printf("   %-28s %6zu %9zu %9zu | %10zu %7zu %11zu %14zu | %7zu %5zu %10zu | %16zu %9zu\n", kClassName[c],
                  t.o_turns[c], t.o_checked[c], t.o_single[c], t.o_without[c][kUnplayable], t.o_without[c][kUnsafe],
                  t.o_without[c][kCheckLost], t.o_without[c][kNoCheckLost], t.o_inside[c][kYes], t.o_inside[c][kNo],
                  t.o_inside[c][kUndecided], t.o_checked_inside[c], t.o_checked_inside_single[c]);
      sum[0] += t.o_turns[c];
      sum[1] += t.o_checked[c];
      sum[2] += t.o_single[c];
      sum[3] += t.o_checked_inside[c];
      sum[4] += t.o_checked_inside_single[c];
      for (std::size_t w = 0; w < kWithouts; ++w) sum_without[w] += t.o_without[c][w];
      for (std::size_t w = 0; w < kInsides; ++w) sum_inside[w] += t.o_inside[c][w];
    }
    std::printf("   %-28s %6zu %9zu %9zu | %10zu %7zu %11zu %14zu | %7zu %5zu %10zu | %16zu %9zu\n", "all", sum[0], sum[1],
                sum[2], sum_without[kUnplayable], sum_without[kUnsafe], sum_without[kCheckLost], sum_without[kNoCheckLost],
                sum_inside[kYes], sum_inside[kNo], sum_inside[kUndecided], sum[3], sum[4]);

    if (t.with_optional == 0) continue;
    std::printf("4. options of the %zu turn starts with an optional board (pseudo-legal)\n", t.with_optional);
    std::printf("   an optional board: %.1f quiet moves and %.2f captures or promotions, over %zu boards\n",
                static_cast<double>(t.quiet_options) / static_cast<double>(t.option_boards),
                static_cast<double>(t.capture_options) / static_cast<double>(t.option_boards), t.option_boards);
    std::printf("   on an inactive timeline: %zu of those boards, at %zu turn starts\n", t.inactive_boards, t.inactive_starts);
    std::printf("   quiet moves from optional boards a turn start: mean %.1f, median %zu, 90th percentile %zu, most %zu\n",
                mean_of(t.quiet_a_start), nearest_rank(t.quiet_a_start, 50.0), nearest_rank(t.quiet_a_start, 90.0),
                nearest_rank(t.quiet_a_start, 100.0));
    std::printf("   the option space with the optional band over without it, as a power of ten: median %.2f, 90th percentile "
                "%.2f, most %.2f\n",
                nearest_rank(t.space_ratio_log10, 50.0), nearest_rank(t.space_ratio_log10, 90.0),
                nearest_rank(t.space_ratio_log10, 100.0));
    std::printf("   %-46s %10s %14s\n", "the quiet moves, by class", "in check", "not in check");
    for (std::size_t c = kPawn; c < kClasses; ++c) {
      std::printf("   ... %-42s %10zu %14zu\n", kClassName[c], t.option_class[0][c], t.option_class[1][c]);
    }

    if (st.turns > 0) {
      std::printf("5. legal turns of the same turn starts, up to %zu pulled: exact %zu, capped %zu, uncounted %zu\n", st.turns,
                  t.exact, t.capped, t.uncounted);
      std::printf("   inside the candidate set: median %zu, 90th percentile %zu, most %zu; none at %zu turn starts\n",
                  nearest_rank(t.candidates, 50.0), nearest_rank(t.candidates, 90.0), nearest_rank(t.candidates, 100.0),
                  t.no_candidate_starts);
      std::printf("   ... in check: median %zu, 90th percentile %zu, over %zu turn starts; not in check: median %zu, 90th "
                  "percentile %zu, over %zu\n",
                  nearest_rank(t.candidates_split[0], 50.0), nearest_rank(t.candidates_split[0], 90.0),
                  t.candidates_split[0].size(), nearest_rank(t.candidates_split[1], 50.0),
                  nearest_rank(t.candidates_split[1], 90.0), t.candidates_split[1].size());
      std::printf("   every legal turn over those inside (at least, where capped; %zu turn starts with one inside): median "
                  "%.1f, 90th percentile %.1f; at least 2 at %zu, 10 at %zu, 100 at %zu\n",
                  t.full_over_candidates.size(), nearest_rank(t.full_over_candidates, 50.0),
                  nearest_rank(t.full_over_candidates, 90.0), t.ratio_at_least[0], t.ratio_at_least[1], t.ratio_at_least[2]);
    }

    std::printf("6. one-move turns from an optional board (a quiet move that alone is a legal turn)\n");
    std::printf("   %-46s %10s %14s\n", "", "in check", "not in check");
    std::printf("   %-46s %10zu %14zu\n", "turn starts with an optional board", t.split_with_optional[0],
                t.split_with_optional[1]);
    std::printf("   %-46s %10zu %14zu\n", "... that have such a turn", t.lone_starts[0], t.lone_starts[1]);
    std::printf("   %-46s %10zu %14zu\n", "such turns, in all", t.lone_total[0], t.lone_total[1]);
    std::printf("   %-46s %10.1f %14.1f\n", "... a turn start that has one, mean", mean_of(t.lone_a_start[0]),
                mean_of(t.lone_a_start[1]));
    std::printf("   %-46s %10zu %14zu\n", "... median", nearest_rank(t.lone_a_start[0], 50.0),
                nearest_rank(t.lone_a_start[1], 50.0));
    std::printf("   %-46s %10zu %14zu\n", "... 90th percentile", nearest_rank(t.lone_a_start[0], 90.0),
                nearest_rank(t.lone_a_start[1], 90.0));
    std::printf("   %-46s %10zu %14zu\n", "... most", nearest_rank(t.lone_a_start[0], 100.0),
                nearest_rank(t.lone_a_start[1], 100.0));
    for (std::size_t c = kPawn; c < kClasses; ++c) {
      if (t.lone_class[0][c] + t.lone_class[1][c] == 0) continue;
      std::printf("   ... %-42s %10zu %14zu\n", kClassName[c], t.lone_class[0][c], t.lone_class[1][c]);
      std::printf("   ...... %-39s %10zu %14zu\n", "turn starts that have one", t.lone_class_starts[0][c],
                  t.lone_class_starts[1][c]);
      std::printf("   ...... %-39s %10zu %14zu\n", "the game's turn was one", t.lone_class_played[0][c],
                  t.lone_class_played[1][c]);
      std::printf("   ...... %-39s %10zu %14zu\n", "with a legal turn inside the set", t.lone_class_inside[0][c],
                  t.lone_class_inside[1][c]);
      std::printf("   ...... %-39s %10zu %14zu\n", "the game's turn was one, there", t.lone_class_inside_played[0][c],
                  t.lone_class_inside_played[1][c]);
    }
    if (t.lone_undecided[0] + t.lone_undecided[1] > 0) {
      std::printf("   %-46s %10zu %14zu\n", "turn starts that have one, the set undecided", t.lone_undecided[0],
                  t.lone_undecided[1]);
    }
    std::printf("   %-46s %10zu %14zu\n", "the same moves, a royal left capturable", t.lone_unsafe[0], t.lone_unsafe[1]);
    std::printf("   %-46s %10zu %14zu\n", "the game's turn was one of them", t.lone_played[0], t.lone_played[1]);
    std::printf("   %-46s %10zu %14zu\n", "the game's turn was one quiet move from one", t.single_played[0],
                t.single_played[1]);

    if (st.turns > 0) {
      std::printf("7. the game's turn where it lies outside the candidate set: its place among the turns pulled from outside "
                  "the set\n");
      std::printf("   %-40s %6s %6s %6s %7s %9s %6s %12s | %17s | %22s\n", "turn starts", "turns", "first", "2-10", "11-100",
                  "101-1000", "later", "not reached", "sums as the first", "one-move turns, median");
      for (std::size_t r = 0; r < kRows; ++r) {
        const char* name = r % 2 == 0 ? kGroupName[r / 2] : "... the game's turn one branching move";
        std::printf("   %-40s %6zu %6zu %6zu %7zu %9zu %6zu %12zu | %17zu | %22zu\n", name, t.placed[r],
                    t.turn_place[r][kFirst], t.turn_place[r][kTo10], t.turn_place[r][kTo100], t.turn_place[r][kTo1000],
                    t.turn_place[r][kLater], t.turn_place[r][kNotReached], t.sums_as_first[r],
                    nearest_rank(t.lone_where_placed[r], 50.0));
      }
      std::printf("8. legal turns with exactly one quiet move from an optional board (the first turns outside the set)\n");
      std::printf("   %-46s %10s %14s\n", "", "in check", "not in check");
      std::printf("   %-46s %10zu %14zu\n", "turn starts where the pull passed them all", t.one_quiet[0].size(),
                  t.one_quiet[1].size());
      std::printf("   %-46s %10zu %14zu\n", "... where it did not", t.one_quiet_open[0], t.one_quiet_open[1]);
      std::printf("   %-46s %10.1f %14.1f\n", "such turns a turn start, mean", mean_of(t.one_quiet[0]), mean_of(t.one_quiet[1]));
      std::printf("   %-46s %10zu %14zu\n", "... median", nearest_rank(t.one_quiet[0], 50.0), nearest_rank(t.one_quiet[1], 50.0));
      std::printf("   %-46s %10zu %14zu\n", "... 90th percentile", nearest_rank(t.one_quiet[0], 90.0),
                  nearest_rank(t.one_quiet[1], 90.0));
      std::printf("   %-46s %10zu %14zu\n", "... most", nearest_rank(t.one_quiet[0], 100.0), nearest_rank(t.one_quiet[1], 100.0));
      std::printf("   %-46s %10.1f %14.1f\n", "that move a branching one, mean", mean_of(t.one_quiet_branching[0]),
                  mean_of(t.one_quiet_branching[1]));
      std::printf("   %-46s %10zu %14zu\n", "... median", nearest_rank(t.one_quiet_branching[0], 50.0),
                  nearest_rank(t.one_quiet_branching[1], 50.0));
      std::printf("   %-46s %10zu %14zu\n", "... 90th percentile", nearest_rank(t.one_quiet_branching[0], 90.0),
                  nearest_rank(t.one_quiet_branching[1], 90.0));
      std::printf("   %-46s %10zu %14zu\n", "... most", nearest_rank(t.one_quiet_branching[0], 100.0),
                  nearest_rank(t.one_quiet_branching[1], 100.0));
      std::printf("   %-46s %10zu %14zu\n", "that move and nothing else, in all", t.one_quiet_alone[0], t.one_quiet_alone[1]);
    }
  }

  if (!examples.empty()) {
    std::printf("\nexamples: turns outside the candidate set that are not a single branching move\n");
    for (const Example& e : examples) {
      std::printf("  %s %d%c (%zu boards%s) %s | %s | without: %s\n", e.file.c_str(), e.turn, e.colour, e.boards,
                  e.checked ? ", in check" : "", e.text.c_str(), e.cls, e.without);
    }
  }

  if (whole.turns == 0) {
    std::fprintf(stderr, "fractal-optional: no turn start was read (an empty or wrong DIR?)\n");
    return 1;
  }
  if (whole.differs > 0) {
    std::fprintf(stderr, "fractal-optional: the search's reading differs from the classes at %zu turns\n", whole.differs);
    return 1;
  }
  if (whole.unmet + whole.alone_differs + whole.order_breaks > 0) {
    std::fprintf(stderr, "fractal-optional: a count held to the generator differs (the line 'the generator' above)\n");
    return 1;
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fractal-optional: %s\n%s", e.what(), kUsage);
    return 2;
  }
}

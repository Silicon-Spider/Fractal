// tests/test_selfplay.cpp - the tests of NM16's self-play tool (tools/bench/selfplay.hpp; docs/SPEC.md
// 12.1, NM16; 9.2, ND13; 9.4; 11, NE4) and of what it asks of the engine object.
//
// New code, written for Fractal from the spec's text, the fifth delegate's decisions of 5 December
// 2026 and the session's design brief. It reads the copied engine through its public headers; it
// implements no rule, and takes no position or test from any other implementation or engine. The
// games are played by the tool's own library, one engine at a time on one thread (but for the cases of
// --jobs), at node limits of tens (20 by default); the engine's searches run on threads of their own, so
// this suite STARTS THREADS. Every check is made on the test's own thread. One record of a t0database-like
// game is written here by hand (a short game of standard openings, in 5dpgn's text) for the
// loading case; the repository's split of t0database and its set-up table are read from the
// source tree (FRACTAL_SOURCE_DIR).
//
// The cases, each isolated, each printing one line of what it compared and ending with a check
// that it exercised what it guards:
//  1. The generator's first values from seed 0, against numbers worked out by hand from the
//     definition, and a game's seed against the formula.
//  2. A draw's range, and a draw is next() % n exactly (no standard-library distribution).
//  3. A game's stream is independent of every other game's: the 1,000 seeds are distinct, and 32
//     games' starts drawn in one order equal the same drawn in the other order.
//  4. Game g alone equals game g in a run: three games in two orders and each alone in a fresh
//     engine give the same records (whatever the engine keeps between games is cleared); and again
//     with history and killers on through the engine's search-options seam (G1c-heuristics), the
//     records differing from the same games with every switch off.
//  5. The cap's two arms and its order: with small caps as settings, a game ends at T or at B
//     before the engine is asked again (as many searches as engine turns), turns first when both
//     hold; B counted over every board of every timeline.
//  6. T counts a t0database start's own turns.
//  7. A start past the cap is refused and the next draw of the game's stream taken; more than 64
//     refusals stop the run; a set-up start refused is an error.
//  8. A start whose first answer is a verdict: cross-checked; confirmed or undecided, refused and
//     redrawn (mated and stalemated alike); contradicted (a turn, or the other verdict), a FAULT
//     kept as the game, never redrawn. --combine's budgets for game 23 with one start refused and
//     with two, against the sets counted here from its stream's raw values.
//  9. An illegal turn (made so by a seam) is a FAULT and the exit status nonzero: a move that is
//     not one of the state's, and a turn that leaves a royal piece capturable. So is an answer of the
//     engine's that its search failed, said on one line.
// 10. A verdict the cross-check contradicts (a seam) is a FAULT; agreeing, the game ends in it.
// 11. An undecided end (the engine's search-options seam, budgets of one node, retries 0) is
//     counted apart, kept as the game, exits nonzero, its cause checked, and a wrong cause a FAULT;
//     its recheck made under the recheck's budget, not the cross-check's.
// 12. No held-out game is ever drawn: loaded from a directory holding a record for every game of
//     the split, the record games are the usable start games less variants.tsv's (counted by the
//     test from the split's rows), in the order of their numbers, and the starts of games 800 to
//     999 are all start games.
// 13. The checksum: by hand on two records; unchanged by the seconds and by the recheck; changed
//     by any turn.
// 14. The slice: exactly the games with g mod 25 == 0, each set-up twice and eight t0database
//     starts; its checksum printed only when all forty were played.
// 15. Ranges combined equal the whole: games played by separate engines and put back in game
//     order from their lines of data give the whole's checksum and tables; a line of data reads
//     back exactly.
// 16. Nothing reads a clock: the engine's clock seam throws if read, and games are played.
// 17. `fractal`'s output unchanged by the tool's setting: 5DUCI lists no such option and
//     `setoption` knows no such name (the bench's pin is held by tools/check_bench.py).
// 18. The opening: each turn is among the first 32 a generator yields, on a set-up where it
//     yields more than 32; and the stacks of spec 8.
// The cases added when the two reviews of 5 December 2026 were closed:
// 19. Each kind of start recomputed here from the stream's raw values: a plain start takes no
//     draw; an opening start's r, k and turn indices; a record start's game, turn start and r,
//     its state the replay of the record's first turns; the jitter rounded down (20 nodes, r = 1
//     gives 17); a record's final position never offered.
// 20. The cap at a value reached exactly: at a start (T, and B, equal to the cap: refused) and in
//     a game (the boards some turn first reaches, and that turn's T: the game ends there).
// 21. Table 4's counts for one game, counted here from its record: the stack at each turn's start
//     and whether the turn created a timeline; an Unchecked submission (made so by the tool's seam)
//     counted; the timelines at the end every timeline, an inactive one too.
// 22. A line of data with every field set reads back exactly; the end kinds' printed names.
// 23. The tables' cells for four games made here, against values written by hand (the cap's two
//     columns holding different counts).
// 24. play()'s own guard: a record game held out, or in no set, is never played.
// 25. The net's hash: the bootstrap's worked out here from its gen-1 file; a file of the same net
//     equal; another net not.
// 26. The program (run_program): the exit status in every combination (a clean range 0, an
//     undecided end 1, a fault 1, errors of the run 2), --games A..B with B included, --hash's
//     range, --help.
// 27. The program: --slice plays exactly the games with g mod 25 == 0 and prints their checksum;
//     the records are loaded whenever any game of the range needs them, and none otherwise; the
//     records setting's hash worked out here; a slice's output combined alone is its 40 games, and
//     refused with its slice checksum altered; 799..800's refused with its records setting "none".
// 28. The program's --combine: settings that differ are named and refused; a game twice, a file
//     missing, a run that did not finish, a game missing, lines after the end, a file with no
//     game, a setting missing, a record that disagrees with its line's game, nodes or end, a checksum
//     line that is not its lines of data's or given twice, game 800 with records "none", "none " or
//     other text or with its records setting not exactly as a run writes it (a leading zero, a
//     letter changed), a records setting of no form, a record with no end marker or two, and (the
//     checksum lines recomputed by edited_run) a set-up game counting a start refused, a game's
//     nodes not the budget its file's settings give it (game_budgets), a splice from a 21-node run
//     and a game with a start refused among them: errors; each of the 18 settings differed in turn
//     and named; table 3 by the files' retries; the whole run exits 0, a part of it 1, an
//     undecided end 1, a run of another seed alone 1; the records compared only between runs that
//     loaded them.
// The cases added when the tool was made to say what happened in a game and to check it apart. In
// each, what a check finds leaves the game's end and its record as they are without the check:
// 29. The search's own counters: each of the four failures, at a turn and at a start then refused,
//     is a fault text naming the turn and the counter, the end and record unmoved, NM16's line
//     counting the game as a fault once; layouts_unfit is none; the memory ceiling's stops counted
//     over the searches and the checks; the texts of six faults in one game.
// 30. What stopped an undecided root, against the end record the engine delivered; the generator's
//     stop read from counters made here, each way.
// 31. Forced turns, with generators of one node: exactly those where a generator built here at the same
//     position yields nothing, each the detector's witness; none at the defaults; the turn finder's
//     turns, asked before the detector and after it; a root it proved has no turn, asked before and after.
// 32. The second check: the naive detector itself, under its two budgets (its nodes and positions
//     held equal to a call made here); agreed, undecided and off; contradicted twice over, a fault
//     text at a verdict and at a start, the mate standing; both checks contradicting.
// 33. The recheck, as a function of a position: the finder's turn, the finder's proof, the
//     detector's turn, proof and stop, each with who answered and the nodes, against calls made
//     here; an end that neither answers; an illegal turn from either is said and is a fault text; whatever throws is in the text
//     and the game loses nothing.
// 34. An exception that leaves play() names the game, once.
// 35. The output: every byte of a game's two lines has reached the stream's buffer's sync before the
//     next game's first search; a buffer that fails at the settings, at a game's lines, at the last
//     lines or at the sync alone is an error of the run, exit 2 with a message, in a run, in --combine
//     and in --help; a closed standard stream's place is held against the files opened later.
// 36. NM16's lines: an undecided game with an earlier game's text says so; what stopped its root and
//     its recheck's answer on its line; an undecided game with a fault text a fault and not
//     undecided.
// 37. The replay: the games of every kind of start, played here, replay from their records alone to
//     the state the engine reached, their fields as the engine's turns give them; each field of a
//     line altered in turn, each named; the caps' rules by hand; a record that names another start,
//     holds an illegal turn, or is written another way.
// 38. --combine's replay: a file refused for each altered field, for a kind or a set-up its game's
//     number does not give, for an illegal turn, each with its checksum lines recomputed; a
//     t0database start replayed with --records, counted as not replayed without it, and refused when
//     the records are others; every end's own rule.
// 39. A file written before the new fields and settings: read, its lines written back exactly, its
//     tables' new cells "-", and combined with a new one with the settings some file lacks named.
// 40. The search's settings: the flags reach the engine, the defaults leave a record as it was, a
//     game undecided without the finder is played on with it; every option of the search named once
//     in its setting, each of them moving the text.
// The cases added when the tool was made to run the 1,000 games by itself. What each run prints is held
// to the bytes of a plain run's, the tool's clock standing still:
// 41. Lists of games: read, written back by their stretches, fourteen refused; a run of a list that
//     leaves a game out combined with a run of that game; its range line altered eight ways, each
//     refused; every flag --help names refused when it is given twice; the flags that would do nothing
//     with --combine and --recheck refused; a commit or a machine of two lines refused.
// 42. --jobs: six games on three threads print the bytes of one thread's run; every seam, both streams
//     and the journal used by one thread at a time; three threads do play; the order games are given
//     out in, with a journal and without.
// 43. What throws on two threads: exit 2, the game named, the games given out before it played and
//     written, the other thread stopped at its next game; two that throw both named; what is no
//     exception of the library; an output that fails.
// 44. --journal: each game's line on the disk before the next game's first search and before the
//     output has it; a journal cut at eleven places, each gone on with to the same bytes with only the
//     games it lacks played, on three threads too; a run stopped by an error gone on with; two runs at
//     once on one, no line written over; a journal that cannot be written; twenty-four that are not the
//     run's refused, the file left as it was.
// 45. --progress: the output the same bytes with and without; every line of two games against what
//     their records replay to; each flushed; a recheck, a refused start and a check that is off.
// 46. --recheck from files: game 7's answer that of play() itself, from an output and from a journal;
//     the detector under --recheck-nodes; three files with a t0database start and a game that repeats
//     another's, on one thread and on three; --games; the exit status; a journal's games in another
//     order; six files refused before any recheck.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <fstream>
#include <new>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <streambuf>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if defined(__linux__)
#include <csignal>
#include <sys/resource.h>
#endif
#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#endif

#include "engine_helpers.hpp"
#include "eval_positions.hpp"
#include "fractal/engine.hpp"
#include "fractal/net.hpp"
#include "fractal/net_file.hpp"
#include "fractal/notation.hpp"
#include "fractal/protocol.hpp"
#include "fractal/search.hpp"
#include "fractal/turn_finder.hpp"
#include "own_dir.hpp"
#include "selfplay.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/timeline.hpp"
#include "test_framework.hpp"

namespace sp = fractal::selfplay;
using fractal_engine_test::Watchdog;
using fractal_test::OwnDir;

namespace {

const sp::Sources& setups() {
  static const sp::Sources s = sp::setup_sources();
  return s;
}

sp::Settings small_settings() {
  sp::Settings s;
  s.nodes = 20;
  s.recheck = false;
  return s;
}

std::string source_dir() { return FRACTAL_SOURCE_DIR; }

// A record game built here: Standard - Turn Zero's start and `turns` turns, each the first turn
// the generator yields (legal because a generator yielded it), numbered `number`.
sp::RecordGame made_record(int number, int turns) {
  const fractal::Net net = fractal::bootstrap_net();
  sp::RecordGame rg{number, "t0db-made", setups().setups[1].turn_start, {}};
  t5d::GameState s = rg.start;
  for (int i = 0; i < turns; ++i) {
    const std::vector<std::vector<t5d::Move>> first = sp::first_turns(s, net, fractal::SearchOptions{}, 1);
    if (first.empty()) throw std::runtime_error("made_record: no turn");
    bool unchecked = false;
    if (auto e = sp::play_checked(s, first.front(), unchecked)) throw std::runtime_error("made_record: " + *e);
    rg.turns.push_back(first.front());
  }
  return rg;
}

// The set-ups and one made record game, numbered as a start game of the split (game 1).
sp::Sources with_record(int turns) {
  sp::Sources s = setups();
  s.records.push_back(made_record(1, turns));
  s.start_set.insert(1);
  return s;
}

// The start game g's stream gives at its k-th draw (0: the first).
sp::StartDraw nth_start(std::uint64_t game, int k, const sp::Sources& sources, const sp::Settings& settings) {
  sp::Draws d(sp::game_seed(settings.seed, game));
  const fractal::Net net = fractal::bootstrap_net();
  for (int i = 0; i < k; ++i) (void)sp::draw_start(game, d, sources, settings, net, fractal::SearchOptions{});
  return sp::draw_start(game, d, sources, settings, net, fractal::SearchOptions{});
}

std::string source_of(const sp::GameSummary& g) {
  const std::size_t s = g.record.find("| source ");
  const std::size_t e = g.record.find(" | opening");
  return g.record.substr(s + 9, e - s - 9);
}

// A records directory holding a record for EVERY game of the split, start and held-out alike,
// each the same short game of standard openings written here (six turns, in 5dpgn's text). Made
// once for the suite and removed at its end.
const std::string& made_records() {
  static const OwnDir dir("fractal-test-selfplay-records");
  static const std::string path = []() {
    const std::string text = "[Board \"Standard - Turn Zero\"]\n[Mode \"5D\"]\n1. e4 / e5\n2. Nf3 / Nc6\n3. Bc4 / Bc5\n";
    for (int n = 1; n <= 771; ++n) {
      char name[32];
      std::snprintf(name, sizeof name, "t0db-%04d.5dpgn", n);
      std::ofstream(dir.path() / name) << text;
    }
    return dir.path().string();
  }();
  return path;
}

std::string split_file() { return source_dir() + "/data/splits/t0database-nd8.tsv"; }
std::string variants_file() { return source_dir() + "/data/t0database/variants.tsv"; }

// The engine's turns of a game, read back from its record (the turns after the opening).
std::vector<std::vector<t5d::Move>> engine_turns_of(const sp::GameSummary& g, const fractal::GamePosition& start,
                                                    const std::vector<std::vector<t5d::Move>>& opening) {
  const std::string& rec = g.record;
  const std::size_t from = rec.find("| turns ") + 8;
  const std::string text = rec.substr(from, rec.find(" | end") - from);
  const fractal::ReadResult<fractal::GamePosition> read =
      fractal::parse_position(fractal::write_position(start.start, opening) + (text.empty() ? std::string() : " moves " + text));
  if (!read.ok()) throw std::runtime_error("engine_turns_of: " + read.error);
  const std::vector<std::vector<t5d::Move>>& all = read.value->turns;
  return std::vector<std::vector<t5d::Move>>(all.begin() + static_cast<std::ptrdiff_t>(opening.size()), all.end());
}

// The program run with `args` (tools/bench/selfplay_run.cpp): its exit status and its text.
struct Ran {
  int status = -1;
  std::string out;
  std::string err;
};

Ran program(const std::vector<std::string>& args, const sp::Seams& seams = {}) {
  std::ostringstream o;
  std::ostringstream e;
  Ran r;
  r.status = sp::run_program(args, o, e, seams);
  r.out = o.str();
  r.err = e.str();
  return r;
}

// The game numbers of an output's lines of data, in order.
std::vector<std::uint64_t> games_of(const std::string& out) {
  std::vector<std::uint64_t> g;
  std::istringstream in(out);
  std::string line;
  while (std::getline(in, line)) {
    if (std::optional<sp::GameSummary> s = sp::parse_data(line)) g.push_back(s->game);
  }
  return g;
}

bool has_line(const std::string& out, const std::string& start) {
  std::istringstream in(out);
  std::string line;
  while (std::getline(in, line)) {
    if (line.starts_with(start)) return true;
  }
  return false;
}

// `text` with its one occurrence of `from` replaced by `to`; throws when `from` is not there once.
std::string replaced_once(const std::string& text, const std::string& from, const std::string& to) {
  const std::size_t at = text.find(from);
  if (at == std::string::npos || text.find(from, at + 1) != std::string::npos) {
    throw std::runtime_error("replaced_once: not there exactly once: " + from);
  }
  return text.substr(0, at) + to + text.substr(at + from.size());
}

// `out`, a run's output, with its games changed by `edit` and written again: each line of data
// from its changed game, and its checksum lines recomputed from the changed games. So the file
// agrees with itself everywhere but in what `edit` changed (nothing in a file is secret).
std::string edited_run(const std::string& out, const std::function<void(std::vector<sp::GameSummary>&)>& edit) {
  std::vector<sp::GameSummary> games;
  std::vector<std::string> lines;
  {
    std::istringstream in(out);
    std::string line;
    while (std::getline(in, line)) {
      lines.push_back(line);
      if (std::optional<sp::GameSummary> g = sp::parse_data(line)) games.push_back(*g);
    }
  }
  std::vector<sp::GameSummary> changed = games;
  edit(changed);
  if (changed.size() != games.size()) throw std::runtime_error("edited_run: the edit changed the number of games");
  std::vector<std::string> sums;
  {
    std::istringstream in(sp::checksum_lines(changed));
    std::string line;
    while (std::getline(in, line)) sums.push_back(line);
  }
  std::string text;
  std::size_t at = 0;
  for (const std::string& line : lines) {
    if (line.starts_with("data ")) {
      text += sp::data_line(changed[at++]) + "\n";
    } else if (line.starts_with("checksum ")) {
      text += sums.at(0) + "\n";
    } else if (line.starts_with("slice checksum ")) {
      text += sums.at(1) + "\n";
    } else {
      text += line + "\n";
    }
  }
  return text;
}

// The line of `text` that starts with `start` (the first), or throws.
std::string line_of(const std::string& text, const std::string& start) {
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (line.starts_with(start)) return line;
  }
  throw std::runtime_error("line_of: no line starts with " + start);
}

bool throws_with(const std::function<void()>& f, const std::string& text) {
  try {
    f();
  } catch (const std::exception& e) {
    return std::string(e.what()).find(text) != std::string::npos;
  }
  return false;
}

}  // namespace

TEST(selfplay_generator_by_hand) {
  // splitmix64 from state 0, worked out from the definition (selfplay.hpp): the state becomes
  // 0x9E3779B97F4A7C15, 2 x that, 3 x that, each mixed by the two multiplications and shifts.
  sp::Draws d(0);
  const std::uint64_t want[4] = {0xE220A8397B1DCDAFull, 0x6E789E6AA1B965F4ull, 0x06C45D188009454Full, 0xF88BB8A8724C81ECull};
  int equal = 0;
  for (const std::uint64_t w : want) {
    const std::uint64_t got = d.next();
    CHECK_EQ(got, w);
    if (got == w) ++equal;
  }
  CHECK_EQ(d.state(), 4 * sp::kGolden);
  // A game's stream: seed XOR (0xD1B54A32D192ED03 x (g + 1)), wrapping.
  CHECK_EQ(sp::game_seed(20261205, 0), std::uint64_t{15111065706821043286ull});
  CHECK_EQ(sp::game_seed(20261205, 999), std::uint64_t{3182310468313742061ull});
  CHECK_EQ(sp::game_seed(0, 0), sp::kGameSeedFactor);
  CHECK_EQ(equal, 4);
  std::printf("  splitmix64 from 0: %d of 4 values as worked out by hand; game seeds of games 0 and 999 as the formula gives\n", equal);
}

TEST(selfplay_draw_range) {
  // below(n) is next() % n of the same generator, so its values are exactly the definition's.
  int draws = 0;
  for (const std::uint64_t n : {std::uint64_t{1}, std::uint64_t{2}, std::uint64_t{8}, std::uint64_t{31}, std::uint64_t{32},
                                std::uint64_t{507}, std::uint64_t{1000}}) {
    sp::Draws a(12345 + n);
    sp::Draws b(12345 + n);
    std::vector<int> seen(static_cast<std::size_t>(std::min<std::uint64_t>(n, 1000)), 0);
    for (int i = 0; i < 4000; ++i) {
      const std::uint64_t v = a.below(n);
      CHECK(v < n);
      CHECK_EQ(v, b.next() % n);
      if (v < n) seen[static_cast<std::size_t>(v)] = 1;
      ++draws;
    }
    if (n <= 32) CHECK_EQ(std::count(seen.begin(), seen.end(), 1), static_cast<std::ptrdiff_t>(n));
  }
  sp::Draws z(1);
  CHECK(throws_with([&z]() { (void)z.below(0); }, "no values"));
  CHECK_EQ(draws, 7 * 4000);
  std::printf("  %d draws over seven ranges: each in range and equal to next() %% n; every value of the small ranges seen; a "
              "range of none refused\n",
              draws);
}

TEST(selfplay_game_streams_independent) {
  std::set<std::uint64_t> seeds;
  for (std::uint64_t g = 0; g < sp::kGames; ++g) seeds.insert(sp::game_seed(20261205, g));
  CHECK_EQ(seeds.size(), static_cast<std::size_t>(sp::kGames));
  // Starts drawn alone, then after every other game's start in 16 .. 47 was drawn first.
  const sp::Settings st = small_settings();
  const fractal::Net net = fractal::bootstrap_net();
  std::vector<std::string> alone;
  for (std::uint64_t g = 16; g < 48; ++g) {
    sp::Draws d(sp::game_seed(st.seed, g));
    const sp::StartDraw s = sp::draw_start(g, d, setups(), st, net, fractal::SearchOptions{});
    alone.push_back(s.source + " " + std::to_string(s.nodes) + " " + fractal::write_line(s.opening));
  }
  // Drawn again in the other order, once each: every start after all those above it and before all
  // those below it (once, not once a pair: the case's cost under the thread sanitiser).
  int equal = 0;
  for (std::uint64_t g = 47; g >= 16; --g) {
    sp::Draws d(sp::game_seed(st.seed, g));
    const sp::StartDraw s = sp::draw_start(g, d, setups(), st, net, fractal::SearchOptions{});
    const std::string text = s.source + " " + std::to_string(s.nodes) + " " + fractal::write_line(s.opening);
    CHECK_EQ(text, alone[static_cast<std::size_t>(g - 16)]);
    if (text == alone[static_cast<std::size_t>(g - 16)]) ++equal;
    if (g == 16) break;
  }
  // Different games' starts do differ (the streams are not one stream).
  std::set<std::string> distinct(alone.begin(), alone.end());
  CHECK(distinct.size() > 24);
  CHECK_EQ(equal, 32);
  std::printf("  1,000 distinct game seeds; 32 starts (games 16 to 47) drawn in one order equal the same drawn in the other, "
              "%zu of them distinct\n",
              distinct.size());
}

TEST(selfplay_game_alone_equals_game_in_run) {
  const Watchdog dog("selfplay_game_alone_equals_game_in_run");
  // Three games of one set-up (Very Small: games 7, 23, 39), so that each meets the positions
  // of the one before it: in two orders, and each alone in a fresh engine.
  const std::vector<std::uint64_t> games = {7, 23, 39};
  std::vector<std::string> alone;
  for (const std::uint64_t g : games) {
    sp::Player p(small_settings(), setups());
    alone.push_back(p.play(g).record);
  }
  sp::Player forward(small_settings(), setups());
  sp::Player backward(small_settings(), setups());
  int equal = 0;
  for (std::size_t i = 0; i < games.size(); ++i) {
    const std::string r = forward.play(games[i]).record;
    CHECK_EQ(r, alone[i]);
    if (r == alone[i]) ++equal;
  }
  for (std::size_t i = games.size(); i-- > 0;) {
    const std::string r = backward.play(games[i]).record;
    CHECK_EQ(r, alone[i]);
    if (r == alone[i]) ++equal;
  }
  // And one game twice in a row in one engine: its table and caches were cleared between.
  const std::string again = forward.play(7).record;
  CHECK_EQ(again, alone[0]);
  if (again == alone[0]) ++equal;
  CHECK_EQ(equal, 7);
  std::printf("  games 7, 23, 39 (Very Small, 20 nodes) alone, forward, backward and game 7 again after them: %d of 7 records "
              "equal to the game alone\n",
              equal);
}

TEST(selfplay_game_alone_equals_game_in_run_with_history_and_killers_on) {
  const Watchdog dog("selfplay_game_alone_equals_game_in_run_with_history_and_killers_on");
  // Case 4 again with history and killers ON, set through the tool's seams (the engine's search-options
  // seam: both arms set both switches, so that neither rests on the defaults, every switch on since
  // the heuristics piece's last commit), so that what a game leaves in a Search's history and
  // killers is what the engine's new game must clear (G1c-heuristics; the fifth delegate's
  // condition 7). Games 7 and 23 of Very Small and 8 of Small at 400 nodes (game 8 took game 39's place when moves that
  // make a timeline were put last, search.hpp's BRANCHES LAST: at 400 nodes the records of 7, 23 and 39 then no longer
  // differed from the same game with both switches off, and at 40 no quiet cut-off is made), each alone in a new
  // engine, in two orders through one engine, and game 7 again after them. A game is compared by its
  // record AND by every search's end record (its result, depth, line and every counter, through the
  // tool's end-record seam): a history carried into the next game changes the searches' counters even
  // where it leaves the turns chosen as they were.
  struct Watch {
    std::string* into = nullptr;
    std::uint64_t quiet_cutoffs = 0;
  };
  const auto seams_of = [](Watch& w, bool heuristics) {
    sp::Seams seams;
    // Both arms set both switches through the seam, on or off: the "off" arm's hold rests on no default (the heuristics
    // piece's amendment 1, B.4; its last reviews).
    seams.engine.search_options = [heuristics](fractal::SearchOptions& o) {
      o.history = heuristics;
      o.killers = heuristics;
    };
    seams.end_record = [&w](std::uint64_t, fractal::EndRecord& end) {
      if (w.into == nullptr) return;
      std::string text = std::to_string(end.result.value) + " " + fractal::bound_name(end.result.bound) + " " + std::to_string(end.depth) + " " +
                         std::to_string(end.nodes) + " " + std::to_string(end.line.size());
      for (const auto& [name, value] : fractal::named_counters(end.counters)) text += " " + std::to_string(value);
      *w.into += text + ";";
      w.quiet_cutoffs += end.counters.quiet_cutoffs;
    };
    return seams;
  };
  // Game g played by `p`, which `w` watches: its record, then a line "searches:" and its searches' end records.
  const auto trace = [](sp::Player& p, Watch& w, std::uint64_t g) {
    std::string searches;
    w.into = &searches;
    const std::string record = p.play(g).record;
    w.into = nullptr;
    return record + "\nsearches: " + searches;
  };
  sp::Settings st = small_settings();
  st.nodes = 400;
  const std::vector<std::uint64_t> games = {7, 23, 8};
  std::vector<std::string> alone;
  std::vector<std::string> alone_records;
  std::vector<std::string> off_records;
  Watch w_alone;
  Watch w_off;
  for (const std::uint64_t g : games) {
    sp::Player p(st, setups(), seams_of(w_alone, true));
    alone.push_back(trace(p, w_alone, g));
    alone_records.push_back(alone.back().substr(0, alone.back().find("\nsearches: ")));
    sp::Player q(st, setups(), seams_of(w_off, false));
    const std::string off = trace(q, w_off, g);
    off_records.push_back(off.substr(0, off.find("\nsearches: ")));
  }
  Watch w_forward;
  Watch w_backward;
  sp::Player forward(st, setups(), seams_of(w_forward, true));
  sp::Player backward(st, setups(), seams_of(w_backward, true));
  CHECK(forward.engine().search_options().history);
  CHECK(forward.engine().search_options().killers);
  int equal = 0;
  for (std::size_t i = 0; i < games.size(); ++i) {
    const std::string r = trace(forward, w_forward, games[i]);
    CHECK_EQ(r, alone[i]);
    if (r == alone[i]) ++equal;
  }
  for (std::size_t i = games.size(); i-- > 0;) {
    const std::string r = trace(backward, w_backward, games[i]);
    CHECK_EQ(r, alone[i]);
    if (r == alone[i]) ++equal;
  }
  const std::string again = trace(forward, w_forward, 7);
  CHECK_EQ(again, alone[0]);
  if (again == alone[0]) ++equal;
  CHECK_EQ(equal, 7);
  // Not vacuous: history and killers changed the games (a record differs from the same game played with
  // both off), and history was updated (quiet cut-offs counted by the searches); with both off it never is.
  int differ = 0;
  for (std::size_t i = 0; i < games.size(); ++i) {
    if (alone_records[i] != off_records[i]) ++differ;
  }
  CHECK(differ > 0);
  CHECK(w_alone.quiet_cutoffs > 0);
  CHECK_EQ(w_off.quiet_cutoffs, std::uint64_t{0});
  std::printf("  games 7, 23 (Very Small) and 8 (Small), %llu nodes, with history and killers on, alone, forward, backward and game 7 again after "
              "them: %d of 7 records and every search's end record equal to the game alone (%llu quiet cut-offs alone); %d of 3 games' "
              "records differ from the same game with history and killers off\n",
              static_cast<unsigned long long>(st.nodes), equal, static_cast<unsigned long long>(w_alone.quiet_cutoffs), differ);
}

TEST(selfplay_cap_arms_and_order) {
  const Watchdog dog("selfplay_cap_arms_and_order");
  // Game 2 (Standard - Two Timelines, no opening): T and B both grow from the start.
  int arms = 0;
  {
    sp::Settings st = small_settings();
    st.cap_turns = 3;
    std::uint64_t asked = 0;
    sp::Seams seams;
    seams.end_record = [&asked](std::uint64_t, fractal::EndRecord&) { ++asked; };
    sp::Player p(st, setups(), seams);
    const sp::GameSummary g = p.play(2);
    CHECK(g.end == sp::EndKind::CapTurns);
    CHECK_EQ(g.turns, 3);
    CHECK_EQ(g.engine_turns, std::uint64_t{3});
    // Before the engine is asked: three searches for three turns, none at the capped start.
    CHECK_EQ(g.searches, std::uint64_t{3});
    CHECK_EQ(asked, std::uint64_t{3});
    if (g.end == sp::EndKind::CapTurns && asked == 3) ++arms;
  }
  int boards_at_end = 0;
  {
    sp::Settings st = small_settings();
    st.cap_boards = 9;  // the start has 2 boards
    std::uint64_t asked = 0;
    sp::Seams seams;
    seams.end_record = [&asked](std::uint64_t, fractal::EndRecord&) { ++asked; };
    sp::Player p(st, setups(), seams);
    const sp::GameSummary g = p.play(2);
    CHECK(g.end == sp::EndKind::CapBoards);
    CHECK(g.boards >= 9);
    CHECK_EQ(g.searches, g.engine_turns);
    CHECK_EQ(asked, g.engine_turns);
    boards_at_end = g.boards;
    // Replayed here, the boards of every timeline, counted by the test itself; and one turn fewer
    // is below the cap.
    t5d::GameState s = setups().setups[2].turn_start;
    const std::string rec = g.record;
    const std::string turns_text = rec.substr(rec.find("| turns ") + 8, rec.find(" | end") - rec.find("| turns ") - 8);
    const fractal::ReadResult<fractal::GamePosition> read =
        fractal::parse_position(fractal::write_position(setups().setups[2].start, {}) + " moves " + turns_text);
    REQUIRE(read.ok());
    const auto every_board = [](const t5d::GameState& state) {
      int n = 0;
      for (int tl = state.multiverse().min_timeline(); tl <= state.multiverse().max_timeline(); ++tl) {
        if (state.multiverse().has_timeline(tl)) n += state.multiverse().timeline(tl)->length();
      }
      return n;
    };
    CHECK_EQ(every_board(read.value->turn_start), g.boards);
    CHECK_EQ(sp::count_boards(read.value->turn_start), every_board(read.value->turn_start));
    std::vector<std::vector<t5d::Move>> fewer = read.value->turns;
    REQUIRE(!fewer.empty());
    fewer.pop_back();
    const fractal::ReadResult<fractal::GamePosition> before =
        fractal::parse_position(fractal::write_position(setups().setups[2].start, fewer));
    REQUIRE(before.ok());
    CHECK(every_board(before.value->turn_start) < 9);
    // More boards than the present's: the cap counts the whole multiverse.
    CHECK(g.boards > g.timelines);
    if (g.end == sp::EndKind::CapBoards && asked == g.engine_turns) ++arms;
  }
  {
    // Both arms at once, after the first turn (the start's 2 boards are below 3): turns first.
    sp::Settings st = small_settings();
    st.cap_turns = 1;
    st.cap_boards = 3;
    sp::Player p(st, setups());
    const sp::GameSummary h = p.play(2);
    CHECK_EQ(h.engine_turns, std::uint64_t{1});
    CHECK_EQ(h.turns, 1);
    CHECK(h.boards >= 3);
    CHECK(h.end == sp::EndKind::CapTurns);
    if (h.end == sp::EndKind::CapTurns && h.boards >= 3) ++arms;
  }
  CHECK_EQ(arms, 3);
  std::printf("  game 2 at caps of 3 turns, 9 boards and both: %d of 3 arms as defined, each before the engine was asked (searches "
              "= engine turns); %d boards at the end, counted over every timeline\n",
              arms, boards_at_end);
}

TEST(selfplay_t_counts_record_turns) {
  const Watchdog dog("selfplay_t_counts_record_turns");
  const sp::Sources sources = with_record(6);
  const sp::Settings base = small_settings();
  // A game whose first start is at the record's turn 2 or later.
  std::uint64_t game = 0;
  int t0 = 0;
  for (std::uint64_t g = sp::kSetUpGames; g < sp::kGames; ++g) {
    const sp::StartDraw s = nth_start(g, 0, sources, base);
    if (s.start_turns >= 2) {
      game = g;
      t0 = s.start_turns;
      break;
    }
  }
  REQUIRE(game != 0);
  sp::Settings st = base;
  st.cap_turns = t0 + 2;
  sp::Player p(st, sources);
  const sp::GameSummary g = p.play(game);
  CHECK_EQ(g.start_turns, t0);
  CHECK(g.end == sp::EndKind::CapTurns);
  CHECK_EQ(g.turns, t0 + 2);
  CHECK_EQ(g.engine_turns, std::uint64_t{2});
  CHECK_EQ(source_of(g), "t0db-made turn " + std::to_string(t0));
  CHECK(g.engine_turns == 2 && g.turns == t0 + 2);
  std::printf("  game %llu from the record's turn %d, cap %d turns: ended at T = %d after %llu engine turns (T counts the "
              "record's own turns)\n",
              static_cast<unsigned long long>(game), t0, st.cap_turns, g.turns, static_cast<unsigned long long>(g.engine_turns));
}

TEST(selfplay_start_past_cap_refused) {
  const Watchdog dog("selfplay_start_past_cap_refused");
  const sp::Sources sources = with_record(6);
  sp::Settings st = small_settings();
  st.cap_turns = 3;
  // A game whose first start is at the cap (turn 3 or later) and whose second is not.
  std::uint64_t game = 0;
  std::string second;
  for (std::uint64_t g = sp::kSetUpGames; g < sp::kGames && game == 0; ++g) {
    const sp::StartDraw a = nth_start(g, 0, sources, st);
    const sp::StartDraw b = nth_start(g, 1, sources, st);
    if (a.start_turns >= 3 && b.start_turns < 3) {
      game = g;
      second = b.source;
    }
  }
  REQUIRE(game != 0);
  sp::Player p(st, sources);
  const sp::GameSummary g = p.play(game);
  CHECK_EQ(g.refused[sp::kRefusedAtCap], std::uint64_t{1});
  CHECK_EQ(source_of(g), second);
  CHECK(g.start_turns < 3);
  // --combine's budget for it (a record start: three draws a start, so one value) is the one played.
  CHECK(sp::game_budgets(st.seed, st.nodes, game, 1) == std::vector<std::uint64_t>{g.nodes});
  // Every start refused: the run stops after 64 redraws; a set-up start refused is an error.
  st.cap_boards = 1;
  sp::Player q(st, sources);
  CHECK(throws_with([&q, game]() { (void)q.play(game); }, "65 starts refused"));
  CHECK(throws_with([&q]() { (void)q.play(7); }, "is refused: at the cap"));
  CHECK(g.refused[sp::kRefusedAtCap] == 1 && source_of(g) == second);
  std::printf("  game %llu, cap 3 turns: its first start refused at the cap, the second draw of its stream played (%s); every "
              "start refused stops the run at the 65th; a set-up start refused is an error\n",
              static_cast<unsigned long long>(game), second.c_str());
}

TEST(selfplay_start_verdicts_cross_checked) {
  const Watchdog dog("selfplay_start_verdicts_cross_checked");
  // Game 23 (Very Small, an opening): the engine's first answer at its first start made a verdict
  // by a seam, and the cross-check's answer there made what the case needs by another (each seam
  // acts on the first call only). A verdict the cross-check confirms, or leaves undecided, refuses
  // the start; one it contradicts is a FAULT, kept as game 23 and never drawn again.
  const sp::Settings st = small_settings();
  struct Way {
    fractal::EndKind said;
    std::optional<t5d::Outcome> checked;  // nothing: the detector's own answer
    bool fault;
    std::size_t reason;
    const char* text;
  };
  const std::vector<Way> ways = {
      {fractal::EndKind::Mated, std::nullopt, true, 0, "the engine said mated, and the detector found a legal turn"},
      {fractal::EndKind::Stalemated, std::nullopt, true, 0, "the engine said stalemated, and the detector found a legal turn"},
      {fractal::EndKind::Mated, t5d::Outcome::Stalemate, true, 0, "the engine said mated, and the detector proved stalemate"},
      {fractal::EndKind::Stalemated, t5d::Outcome::Checkmate, true, 0, "the engine said stalemated, and the detector proved checkmate"},
      {fractal::EndKind::Mated, t5d::Outcome::Checkmate, false, sp::kRefusedMated, ""},
      {fractal::EndKind::Stalemated, t5d::Outcome::Stalemate, false, sp::kRefusedStalemated, ""},
      {fractal::EndKind::Mated, t5d::Outcome::Unknown, false, sp::kRefusedMated, ""},
  };
  const sp::StartDraw first = nth_start(23, 0, setups(), st);
  // --combine's budgets for game 23 with one start refused and with two, counted here from its
  // stream's raw values. A refused opening start at value p drew its jitter (value p), its k
  // (value p + 1: 1 + v % 8) and one value for each opening turn it played, 0 to k of them (its
  // line does not say how many), so the next start drew from value p + 2 + j, j from 0 to k. The
  // budgets are the jitters drawn where the start played may begin.
  std::array<std::vector<std::uint64_t>, 3> by_hand;
  {
    sp::Draws d(sp::game_seed(st.seed, 23));
    std::vector<std::uint64_t> v;
    for (int i = 0; i < 21; ++i) v.push_back(d.next());
    const auto k_at = [&v](std::size_t p) { return static_cast<std::size_t>(1 + v[p + 1] % 8); };
    const auto budget_at = [&v, &st](std::size_t p) { return st.nodes * (85 + v[p] % 31) / 100; };
    std::set<std::uint64_t> one;
    std::set<std::uint64_t> two;
    for (std::size_t j = 0; j <= k_at(0); ++j) {
      one.insert(budget_at(2 + j));
      for (std::size_t i = 0; i <= k_at(2 + j); ++i) two.insert(budget_at(2 + j + 2 + i));
    }
    by_hand[1].assign(one.begin(), one.end());
    by_hand[2].assign(two.begin(), two.end());
  }
  // One start refused, directly: the set counted by hand, no more and no fewer.
  CHECK(sp::game_budgets(st.seed, st.nodes, 23, 1) == by_hand[1]);
  int held = 0;
  for (const Way& w : ways) {
    int asked = 0;
    int checked = 0;
    sp::Seams seams;
    seams.end_record = [&asked, &w](std::uint64_t, fractal::EndRecord& r) {
      if (++asked == 1) {
        r.kind = w.said;
        r.turn.reset();
      }
    };
    seams.cross_check = [&checked, &w](std::uint64_t, t5d::MateResult& r) {
      if (++checked == 1 && w.checked) r.verdict = *w.checked;
    };
    sp::Player p(st, setups(), seams);
    const sp::GameSummary g = p.play(23);
    const std::uint64_t refusals = g.refused[sp::kRefusedAtCap] + g.refused[sp::kRefusedMated] + g.refused[sp::kRefusedStalemated];
    CHECK(checked >= 1);
    if (w.fault) {
      // Kept as the game: its first start, no turn played, no start refused, exit status 1.
      CHECK(g.end == sp::EndKind::Fault);
      CHECK(g.fault.find("at its start") != std::string::npos);
      CHECK(g.fault.find(w.text) != std::string::npos);
      CHECK_EQ(refusals, std::uint64_t{0});
      CHECK_EQ(source_of(g), first.source);
      CHECK_EQ(g.engine_turns, std::uint64_t{0});
      CHECK_EQ(g.searches, std::uint64_t{1});
      CHECK(g.record.ends_with("| end fault"));
      CHECK_EQ(sp::exit_status({g}), 1);
      if (g.end == sp::EndKind::Fault && refusals == 0) ++held;
    } else {
      // Refused: counted by its reason, and a later draw of the stream played.
      CHECK(g.refused[w.reason] >= 1);
      CHECK_EQ(g.refused[sp::kRefusedAtCap], std::uint64_t{0});
      CHECK_EQ(static_cast<std::uint64_t>(asked), refusals + g.searches);
      const sp::StartDraw b = nth_start(23, static_cast<int>(refusals), setups(), st);
      CHECK_EQ(source_of(g), b.source);
      CHECK_EQ(g.nodes, b.nodes);
      // --combine's budgets for an opening game with starts refused hold the one played, and are
      // the set counted by hand above, no more and no fewer.
      const std::vector<std::uint64_t> budgets = sp::game_budgets(st.seed, st.nodes, 23, refusals);
      CHECK(std::find(budgets.begin(), budgets.end(), g.nodes) != budgets.end());
      CHECK(refusals == std::uint64_t{1} || refusals == std::uint64_t{2});
      if (refusals == std::uint64_t{1} || refusals == std::uint64_t{2}) {
        CHECK(budgets == by_hand[static_cast<std::size_t>(refusals)]);
      }
      CHECK(g.record.find(fractal::write_line(b.opening)) != std::string::npos);
      CHECK(sp::end_meets_nm16(g.end));
      if (w.checked == t5d::Outcome::Unknown) CHECK(g.cross_check_undecided >= 1);
      if (g.refused[w.reason] >= 1 && source_of(g) == b.source) ++held;
    }
  }
  CHECK_EQ(held, 7);
  std::printf("  game 23's first start answered by a seam: a false mated, a false stalemated and the other verdict twice: FAULTS kept "
              "as the game; a confirmed mated, a confirmed stalemated and an undecided cross-check: refused and redrawn, "
              "--combine's budgets the set counted by hand (%d of 7)\n",
              held);
}

TEST(selfplay_illegal_turn_is_a_fault) {
  const Watchdog dog("selfplay_illegal_turn_is_a_fault");
  int faults = 0;
  {
    // A move that is not one of the state's: the engine's third turn's first move made the
    // opponent's (its source board moved to the other half-turn).
    int n = 0;
    sp::Seams seams;
    seams.engine_turn = [&n](std::uint64_t, std::vector<t5d::Move>& turn) {
      if (++n == 3 && !turn.empty()) turn.front().from_half_turn += 1;
    };
    sp::Player p(small_settings(), setups(), seams);
    const sp::GameSummary g = p.play(7);
    CHECK(g.end == sp::EndKind::Fault);
    CHECK(g.fault.find("is illegal") != std::string::npos);
    CHECK(g.fault.find("is not a move of the state") != std::string::npos);
    CHECK_EQ(g.engine_turns, std::uint64_t{2});
    CHECK_EQ(sp::exit_status({g}), 1);
    if (g.end == sp::EndKind::Fault) ++faults;
  }
  {
    // A turn that leaves a royal piece capturable: the first of the state's single moves whose
    // submission is Unsafe, put in place of the engine's turn wherever one exists.
    int replaced = 0;
    // Found by the test: from Very Small's start, play the game's turns until a state has such a
    // move; that state's turn is the one replaced.
    sp::Player probe(small_settings(), setups());
    const sp::GameSummary whole = probe.play(7);
    const fractal::ReadResult<fractal::GamePosition> read = fractal::parse_position(
        fractal::write_position(setups().setups[7].start, {}) + " moves " +
        whole.record.substr(whole.record.find("| turns ") + 8, whole.record.find(" | end") - whole.record.find("| turns ") - 8));
    REQUIRE(read.ok());
    t5d::GameState s = setups().setups[7].turn_start;
    std::optional<std::size_t> at;
    std::vector<t5d::Move> unsafe;
    for (std::size_t k = 0; k < read.value->turns.size() && !at; ++k) {
      t5d::MoveList list;
      t5d::generate_moves(s, list);
      for (const t5d::Move& m : list) {
        t5d::GameState t = s;
        t.apply(m);
        if (t.obligations_met() && t.submission_status(t5d::standard_check_ruling()) == t5d::SubmitStatus::Unsafe) {
          at = k;
          unsafe = {m};
          break;
        }
      }
      for (const t5d::Move& m : read.value->turns[k]) s.apply(m);
      s.submit(t5d::standard_check_ruling());
    }
    REQUIRE(at.has_value());
    sp::Seams put;
    std::size_t seen = 0;
    put.engine_turn = [&seen, &at, &unsafe, &replaced](std::uint64_t, std::vector<t5d::Move>& turn) {
      if (seen++ == *at) {
        turn = unsafe;
        ++replaced;
      }
    };
    sp::Player p(small_settings(), setups(), put);
    const sp::GameSummary g = p.play(7);
    CHECK_EQ(replaced, 1);
    CHECK(g.end == sp::EndKind::Fault);
    CHECK(g.fault.find("royal piece capturable") != std::string::npos);
    CHECK_EQ(sp::exit_status({g}), 1);
    if (g.end == sp::EndKind::Fault) ++faults;
  }
  CHECK_EQ(faults, 2);
  // The engine answering at the third turn that its search failed or cannot start, for a reason of two
  // lines: a FAULT that says it on one, so that the line of data reads back.
  for (const fractal::EndKind kind : {fractal::EndKind::Failed, fractal::EndKind::MidTurn}) {
    sp::Seams seams;
    seams.end_record = [kind, searches = 0](std::uint64_t, fractal::EndRecord& r) mutable {
      if (++searches != 3) return;
      r = fractal::EndRecord{};
      r.kind = kind;
      r.reason = "it threw\nat a board";
    };
    sp::Player p(small_settings(), setups(), seams);
    const sp::GameSummary g = p.play(7);
    CHECK(g.end == sp::EndKind::Fault);
    CHECK_EQ(g.engine_turns, std::uint64_t{2});
    CHECK_EQ(g.searches, std::uint64_t{2});  // one that did not run is not counted
    CHECK_EQ(g.fault, std::string("game 7 at turn 2: the engine answered ") + fractal::end_kind_name(kind) + ": it threw at a board");
    const std::string line = sp::data_line(g);
    CHECK(line.find('\n') == std::string::npos);
    const std::optional<sp::GameSummary> back = sp::parse_data(line);
    CHECK(back && back->fault == g.fault && sp::data_line(*back) == line);
    if (g.end == sp::EndKind::Fault && back && back->fault == g.fault) ++faults;
  }
  CHECK_EQ(faults, 4);
  std::printf("  game 7 with the engine's turn made illegal by a seam: a move not of the state, and an unsafe turn; and the engine made to "
              "answer that it failed: %d of 4 FAULTS, exit status 1\n",
              faults);
}

TEST(selfplay_contradicted_verdict_is_a_fault) {
  const Watchdog dog("selfplay_contradicted_verdict_is_a_fault");
  // Game 7 ends mated at 20 nodes; the cross-check agrees.
  sp::Player plain(small_settings(), setups());
  const sp::GameSummary agreed = plain.play(7);
  REQUIRE(agreed.end == sp::EndKind::Mate);
  CHECK_EQ(agreed.cross_check_undecided, std::uint64_t{0});
  CHECK_EQ(sp::exit_status({agreed}), 0);
  int faults = 0;
  for (const t5d::Outcome o : {t5d::Outcome::Ongoing, t5d::Outcome::Stalemate}) {
    sp::Seams seams;
    seams.cross_check = [o](std::uint64_t, t5d::MateResult& r) { r.verdict = o; };
    sp::Player p(small_settings(), setups(), seams);
    const sp::GameSummary g = p.play(7);
    CHECK(g.end == sp::EndKind::Fault);
    CHECK(g.fault.find("the engine said mated") != std::string::npos);
    CHECK_EQ(sp::exit_status({g}), 1);
    if (g.end == sp::EndKind::Fault) ++faults;
  }
  // Undecided: counted, and the verdict stands.
  sp::Seams unknown;
  unknown.cross_check = [](std::uint64_t, t5d::MateResult& r) { r.verdict = t5d::Outcome::Unknown; };
  sp::Player u(small_settings(), setups(), unknown);
  const sp::GameSummary g = u.play(7);
  CHECK(g.end == sp::EndKind::Mate);
  CHECK_EQ(g.cross_check_undecided, std::uint64_t{1});
  CHECK_EQ(faults, 2);
  std::printf("  game 7 (mated): the cross-check agreeing; made to find a turn, and stalemate: %d of 2 FAULTS; made undecided: "
              "counted, the mate stands\n",
              faults);
}

TEST(selfplay_undecided_end) {
  const Watchdog dog("selfplay_undecided_end");
  // The engine's search-options seam: the generator and the detector one node each, retries 0, so
  // that the root of Very Small's start finds no turn and proves none absent. The turn finder is off,
  // or it would find one.
  sp::Settings st = small_settings();
  st.retries = 0;
  st.turn_finder = fractal::TurnFinderUse::Off;
  st.recheck = true;
  st.recheck_nodes = 100000;
  // The cross-check's budget too small to answer here, so that a recheck whose detector is asked
  // under it, not under its own, says so instead of "a turn exists" (no verdict is cross-checked in
  // this case's games). The turn finder's answer is taken away for that, below.
  st.cross_check_nodes = 1;
  REQUIRE(t5d::detect_mate(setups().setups[7].turn_start, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(1)).verdict ==
          t5d::Outcome::Unknown);
  sp::Seams seams;
  seams.engine.search_options = [](fractal::SearchOptions& o) {
    o.generator_nodes = 1;
    o.detector_nodes = 1;
  };
  sp::Player p(st, setups(), seams);
  const sp::GameSummary g = p.play(7);
  CHECK(g.end == sp::EndKind::Undecided);
  CHECK(g.fault.empty());
  CHECK_EQ(g.game, std::uint64_t{7});
  CHECK_EQ(g.engine_turns, std::uint64_t{0});
  CHECK_EQ(g.searches, std::uint64_t{1});
  CHECK_EQ(g.refused[sp::kRefusedAtCap] + g.refused[sp::kRefusedMated] + g.refused[sp::kRefusedStalemated], std::uint64_t{0});
  CHECK(!sp::end_meets_nm16(g.end));
  CHECK_EQ(sp::exit_status({g}), 1);
  CHECK(g.recheck.starts_with("a turn exists, found by the turn finder (one move, after "));
  {
    sp::Seams asked = seams;
    asked.recheck_finder = [](std::uint64_t, fractal::FoundTurn& f) { f = fractal::FoundTurn{}; };
    sp::Player pd(st, setups(), asked);
    CHECK(pd.play(7).recheck.starts_with("a turn exists, found by the detector ("));
  }
  CHECK(g.answered_at == std::vector<std::uint64_t>{0});
  // With retries 4 the same root answers at its fifth call (case 20 of test_engine.cpp): counted so.
  {
    sp::Settings four = st;
    four.retries = 4;
    four.cap_turns = 1;
    sp::Player p4(four, setups(), seams);
    const sp::GameSummary a = p4.play(7);
    CHECK(a.end == sp::EndKind::CapTurns);
    CHECK(a.answered_at == std::vector<std::uint64_t>{5});
    CHECK_EQ(a.roots_again, std::uint64_t{1});
  }
  CHECK(g.record.ends_with("| end undecided"));
  // Undecided among games that met NM16: still exit 1.
  sp::Player ok(small_settings(), setups());
  CHECK_EQ(sp::exit_status({ok.play(6), g}), 1);
  // A wrong cause is a FAULT: the search marked stopped; the root's calls not retries + 1; the
  // last root search not asking its detector.
  int faults = 0;
  const std::vector<std::function<void(fractal::EndRecord&)>> wrong = {
      [](fractal::EndRecord& r) { r.stopped = true; },
      [](fractal::EndRecord& r) { r.root_detector.last_calls = 3; },
      [](fractal::EndRecord& r) { r.root_detector.last_asked = false; },
      [](fractal::EndRecord& r) { r.root_detector.last_stop = fractal::BudgetStop::None; },
  };
  for (const auto& change : wrong) {
    sp::Seams s2 = seams;
    s2.end_record = [&change](std::uint64_t, fractal::EndRecord& r) {
      if (r.kind == fractal::EndKind::NoTurn) change(r);
    };
    sp::Player q(st, setups(), s2);
    const sp::GameSummary h = q.play(7);
    CHECK(h.end == sp::EndKind::Fault);
    CHECK(h.fault.find("not because the root's detector was stopped") != std::string::npos);
    if (h.end == sp::EndKind::Fault) ++faults;
  }
  CHECK_EQ(faults, 4);
  // The memory ceiling (ruling 6): a last call it stopped is a cause, at any number of calls; but
  // not when the search was marked stopped or its last root search did not ask. Through the end
  // record's seam, at retries 4 (five calls allowed).
  int memory = 0;
  sp::Settings four = st;
  four.retries = 4;
  struct Cause {
    bool stopped;
    bool asked;
    std::uint64_t calls;
    fractal::BudgetStop stop;
    bool undecided;
  };
  const std::vector<Cause> causes = {
      {false, true, 2, fractal::BudgetStop::Memory, true},   {false, true, 5, fractal::BudgetStop::Memory, true},
      {true, true, 2, fractal::BudgetStop::Memory, false},   {false, false, 2, fractal::BudgetStop::Memory, false},
      {false, true, 2, fractal::BudgetStop::Nodes, false},   {false, true, 5, fractal::BudgetStop::Positions, true},
  };
  for (const Cause& cause : causes) {
    sp::Seams s3;
    s3.end_record = [&cause](std::uint64_t, fractal::EndRecord& r) {
      r.kind = fractal::EndKind::NoTurn;
      r.turn.reset();
      r.stopped = cause.stopped;
      r.root_detector.roots = 1;
      r.root_detector.last_asked = cause.asked;
      r.root_detector.last_calls = cause.calls;
      r.root_detector.last_stop = cause.stop;
    };
    sp::Player q(four, setups(), s3);
    const sp::GameSummary h = q.play(7);
    CHECK_EQ(h.end == sp::EndKind::Undecided, cause.undecided);
    CHECK_EQ(h.end == sp::EndKind::Fault, !cause.undecided);
    if ((h.end == sp::EndKind::Undecided) == cause.undecided) ++memory;
  }
  CHECK_EQ(memory, 6);
  std::printf("  Very Small at budgets of one node, retries 0: undecided, kept as game 7, exit status 1, recheck \"%s\"; four "
              "wrong causes: %d of 4 FAULTS; the memory ceiling and the causes around it: %d of 6 as defined\n",
              g.recheck.c_str(), faults, memory);
}

TEST(selfplay_no_held_out_game) {
  const Watchdog dog("selfplay_no_held_out_game");
  // A directory holding a record for EVERY game of the split, start and held-out alike, each a
  // short game of standard openings written here: only the usable start games less those
  // variants.tsv lists may be loaded.
  const std::string split = split_file();
  const std::string variants = variants_file();
  sp::Sources s = setups();
  sp::load_records(s, made_records(), split, variants);
  std::set<int> other;
  {
    std::ifstream in(variants);
    std::string line;
    while (std::getline(in, line)) {
      if (!line.empty() && line[0] != '#') other.insert(std::stoi(line.substr(0, line.find('\t'))));
    }
  }
  // The split's counts, read here from its rows (game_num, set, cluster, usable), not from what
  // the loader counted: the usable start games, and those of them on another set-up.
  std::size_t usable = 0;
  std::size_t usable_other = 0;
  std::size_t held = 0;
  {
    std::ifstream in(split);
    std::string line;
    bool header = false;
    while (std::getline(in, line)) {
      if (line.empty() || line[0] == '#') continue;
      if (!header) {
        header = true;
        continue;
      }
      std::vector<std::string> f(1);
      for (const char c : line) {
        if (c == '\t') {
          f.emplace_back();
        } else if (c != '\r') {
          f.back().push_back(c);
        }
      }
      if (f.size() != 4) continue;
      if (f[1] == "heldout") ++held;
      if (f[1] == "start" && f[3] == "usable") {
        ++usable;
        if (other.count(std::stoi(f[0])) != 0) ++usable_other;
      }
    }
  }
  CHECK_EQ(s.held_out.size(), held);
  CHECK_EQ(s.held_out.size(), std::size_t{254});
  CHECK_EQ(s.listed_start, std::size_t{507});
  CHECK_EQ(s.listed_usable, usable);
  CHECK_EQ(s.other_setup, usable_other);
  CHECK(!s.records.empty());
  CHECK_EQ(s.records.size(), usable - usable_other);
  // In the order of their numbers.
  bool ascending = true;
  for (std::size_t i = 1; i < s.records.size(); ++i) {
    if (s.records[i].number <= s.records[i - 1].number) ascending = false;
  }
  CHECK(ascending);
  int bad = 0;
  for (const sp::RecordGame& r : s.records) {
    if (s.held_out.count(r.number) != 0 || s.start_set.count(r.number) == 0 || other.count(r.number) != 0) ++bad;
  }
  CHECK_EQ(bad, 0);
  // Every start the 200 games draw is a start game.
  const sp::Settings st = small_settings();
  int drawn = 0;
  for (std::uint64_t g = sp::kSetUpGames; g < sp::kGames; ++g) {
    const sp::StartDraw d = nth_start(g, 0, s, st);
    CHECK(s.held_out.count(d.record_number) == 0);
    CHECK(s.start_set.count(d.record_number) == 1);
    CHECK(other.count(d.record_number) == 0);
    if (s.held_out.count(d.record_number) == 0 && s.start_set.count(d.record_number) == 1) ++drawn;
  }
  CHECK_EQ(drawn, 200);
  std::printf("  records for all 771 games of the split: %zu record games loaded in ascending order (%zu usable start games and "
              "%zu on another set-up, as the split's rows give them), none held out; games 800 to 999 drew %d starts, all start "
              "games\n",
              s.records.size(), usable, usable_other, drawn);
}

TEST(selfplay_checksum_definition) {
  const Watchdog dog("selfplay_checksum_definition");
  // By hand: FNV-1a 64 over "game 0 nodes 300 | end mate\n" then "game 25 nodes 9 | end cap turns\n".
  sp::GameSummary a;
  a.game = 0;
  a.record = "game 0 nodes 300 | end mate";
  sp::GameSummary b;
  b.game = 25;
  b.record = "game 25 nodes 9 | end cap turns";
  CHECK_EQ(sp::checksum({a, b}, false), std::uint64_t{11211825759237286205ull});
  sp::GameSummary x;
  x.record = "x";
  CHECK_EQ(sp::checksum({x}, false), std::uint64_t{644258871406045975ull});
  CHECK_EQ(sp::checksum({}, false), sp::kFnvOffset);
  // Seconds and the recheck stay out; any turn changes it.
  std::int64_t ticks = 0;
  sp::Seams fast;
  fast.clock_ms = [&ticks]() { return ticks += 1; };
  sp::Seams slow;
  slow.clock_ms = [&ticks]() { return ticks += 100000; };
  sp::Player p(small_settings(), setups(), fast);
  sp::Player q(small_settings(), setups(), slow);
  std::vector<sp::GameSummary> one = {p.play(6), p.play(7)};
  std::vector<sp::GameSummary> two = {q.play(6), q.play(7)};
  CHECK(one[0].milliseconds != two[0].milliseconds);
  CHECK_EQ(sp::checksum(one, false), sp::checksum(two, false));
  two[1].recheck = "a turn exists";
  two[0].milliseconds = 123456;
  CHECK_EQ(sp::checksum(one, false), sp::checksum(two, false));
  int changed = 0;
  for (std::size_t at = one[1].record.find("| turns ") + 8; at < one[1].record.size(); at += 7) {
    std::vector<sp::GameSummary> t = one;
    t[1].record[at] = t[1].record[at] == 'a' ? 'b' : 'a';
    if (sp::checksum(t, false) != sp::checksum(one, false)) ++changed;
  }
  CHECK(changed > 10);
  // A recheck on or off leaves the record of an undecided game alone.
  sp::Settings st = small_settings();
  st.retries = 0;
  st.turn_finder = fractal::TurnFinderUse::Off;
  sp::Seams seams;
  seams.engine.search_options = [](fractal::SearchOptions& o) {
    o.generator_nodes = 1;
    o.detector_nodes = 1;
  };
  sp::Player r1(st, setups(), seams);
  st.recheck = true;
  st.recheck_nodes = 100000;
  sp::Player r2(st, setups(), seams);
  const sp::GameSummary u1 = r1.play(7);
  const sp::GameSummary u2 = r2.play(7);
  CHECK(u1.recheck.empty());
  CHECK(!u2.recheck.empty());
  CHECK_EQ(u1.record, u2.record);
  int changed_all = 0;
  for (std::size_t at = one[1].record.find("| turns ") + 8; at < one[1].record.size(); at += 7) ++changed_all;
  CHECK_EQ(changed, changed_all);
  std::printf("  two checksums worked out by hand; games 6 and 7 under two clocks and a recheck: equal checksums; %d of %d single "
              "changes to a turn's text moved it\n",
              changed, changed_all);
}

TEST(selfplay_slice_rule) {
  std::vector<std::uint64_t> slice;
  for (std::uint64_t g = 0; g < sp::kGames; ++g) {
    if (sp::in_slice(g)) slice.push_back(g);
    CHECK_EQ(sp::in_slice(g), g % 25 == 0);
  }
  CHECK_EQ(slice.size(), std::size_t{40});
  std::vector<int> per_setup(16, 0);
  int records = 0;
  for (const std::uint64_t g : slice) {
    if (g < sp::kSetUpGames) {
      ++per_setup[static_cast<std::size_t>(g % 16)];
    } else {
      ++records;
    }
  }
  CHECK_EQ(std::count(per_setup.begin(), per_setup.end(), 2), std::ptrdiff_t{16});
  CHECK_EQ(records, 8);
  // The slice's checksum is over those games only, and printed only when all forty are there.
  std::vector<sp::GameSummary> games;
  for (std::uint64_t g = 0; g < sp::kGames; ++g) {
    sp::GameSummary s;
    s.game = g;
    s.record = "game " + std::to_string(g);
    games.push_back(s);
  }
  std::vector<sp::GameSummary> only;
  for (const sp::GameSummary& s : games) {
    if (s.game % 25 == 0) only.push_back(s);
  }
  CHECK_EQ(sp::checksum(games, true), sp::checksum(only, false));
  CHECK(sp::checksum(games, true) != sp::checksum(games, false));
  CHECK(sp::checksum_lines(games).find("slice checksum " + std::to_string(sp::checksum(only, false)) + " over 40 games") !=
        std::string::npos);
  only.pop_back();
  CHECK(sp::checksum_lines(only).find("slice checksum not printed: 39 of") != std::string::npos);
  CHECK(slice.size() == 40 && records == 8);
  std::printf("  the slice: %zu games (g mod 25 == 0), each set-up twice, %d t0database starts; its checksum over them alone, "
              "printed only with all forty\n",
              slice.size(), records);
}

TEST(selfplay_ranges_combine) {
  const Watchdog dog("selfplay_ranges_combine");
  // Game 39 rather than 38: with quiescence the default search, game 38 at 20 nodes takes seconds
  // and game 39 a hundredth of one; any five games hold what the case holds.
  const std::vector<std::uint64_t> all = {6, 7, 22, 23, 39};
  sp::Player whole(small_settings(), setups());
  std::vector<sp::GameSummary> w;
  for (const std::uint64_t g : all) w.push_back(whole.play(g));
  // Two ranges, two engines, their lines of data read back out of order.
  std::vector<std::string> lines;
  {
    sp::Player a(small_settings(), setups());
    for (const std::uint64_t g : {std::uint64_t{23}, std::uint64_t{39}}) lines.push_back(sp::data_line(a.play(g)));
  }
  {
    sp::Player b(small_settings(), setups());
    for (const std::uint64_t g : {std::uint64_t{6}, std::uint64_t{7}, std::uint64_t{22}}) lines.push_back(sp::data_line(b.play(g)));
  }
  std::vector<sp::GameSummary> parts;
  int exact = 0;
  for (const std::string& l : lines) {
    const std::optional<sp::GameSummary> g = sp::parse_data(l);
    REQUIRE(g.has_value());
    CHECK_EQ(sp::data_line(*g), l);
    if (sp::data_line(*g) == l) ++exact;
    parts.push_back(*g);
  }
  parts = sp::in_game_order(parts);
  CHECK_EQ(sp::checksum(parts, false), sp::checksum(w, false));
  CHECK_EQ(sp::tables(parts, setups().setup_names, 4), sp::tables(w, setups().setup_names, 4));
  CHECK(!sp::parse_data("game 7 | ...").has_value());
  CHECK(throws_with([]() { (void)sp::parse_data("data game=7 nodes=x"); }, "cannot be read"));
  std::vector<sp::GameSummary> twice = {w[0], w[0]};
  CHECK(throws_with([&twice]() { (void)sp::in_game_order(twice); }, "appears twice"));
  CHECK_EQ(exact, 5);
  std::printf("  games 6, 7, 22, 23, 39 by one engine, and in two ranges by two engines read back from %d lines of data (each "
              "exact): the same checksum and tables\n",
              exact);
}

TEST(selfplay_reads_no_clock) {
  const Watchdog dog("selfplay_reads_no_clock");
  std::atomic<int> reads{0};
  sp::Seams seams;
  seams.engine.clock_us = [&reads]() -> std::int64_t {
    reads.fetch_add(1);
    throw std::runtime_error("the clock was read");
  };
  sp::Player p(small_settings(), setups(), seams);
  int ended = 0;
  for (const std::uint64_t g : {std::uint64_t{6}, std::uint64_t{7}, std::uint64_t{22}, std::uint64_t{14}}) {
    const sp::GameSummary s = p.play(g);
    CHECK(sp::end_meets_nm16(s.end));
    if (sp::end_meets_nm16(s.end)) ++ended;
  }
  CHECK_EQ(reads.load(), 0);
  CHECK_EQ(ended, 4);
  std::printf("  four games with the engine's clock seam throwing when read: %d ended in a verdict or the cap, %d reads\n", ended,
              reads.load());
}

TEST(selfplay_fractal_unchanged) {
  const Watchdog dog("selfplay_fractal_unchanged");
  std::istringstream in("5duci\nsetoption name RootDetectorRetries value 4\nsetoption name root_detector_retries value 4\nquit\n");
  std::ostringstream out;
  const std::vector<std::string_view> args;
  CHECK_EQ(fractal::run_main(args, in, out), 0);
  const std::string text = out.str();
  int options = 0;
  int unknown = 0;
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.starts_with("option name")) {
      ++options;
      CHECK(line.find("etries") == std::string::npos);
      CHECK(line.find("etector") == std::string::npos);
    }
    if (line.find("no option named 'RootDetectorRetries'") != std::string::npos ||
        line.find("no option named 'root_detector_retries'") != std::string::npos) {
      ++unknown;
    }
  }
  CHECK_EQ(options, 5);
  CHECK_EQ(unknown, 2);
  // An engine as `fractal` builds it searches with the default.
  const fractal::Engine e;
  CHECK_EQ(e.root_detector_retries(), fractal::kMaxRootDetectorRetries);
  CHECK_EQ(e.search_options().root_detector_retries, fractal::kMaxRootDetectorRetries);
  std::printf("  5duci lists %d options, none of the retries; setoption knows neither spelling (%d of 2 refused); an engine's "
              "default is %d\n",
              options, unknown, fractal::kMaxRootDetectorRetries);
}

TEST(selfplay_opening_and_stacks) {
  const Watchdog dog("selfplay_opening_and_stacks");
  // Standard - Two Timelines (set-up 2: games 18, 34, 50, ...) yields more than 32 turns at its
  // start, so the first 32 are a choice.
  const fractal::Net net = fractal::bootstrap_net();
  const fractal::SearchOptions options;
  CHECK(sp::first_turns(setups().setups[2].turn_start, net, options, 1000).size() > 32);
  const sp::Settings st = small_settings();
  int turns = 0;
  int inside = 0;
  for (std::uint64_t g = 18; g < sp::kSetUpGames; g += 16) {
    const sp::StartDraw d = nth_start(g, 0, setups(), st);
    CHECK(d.fault.empty());
    CHECK(d.opening_wanted >= 1 && d.opening_wanted <= 8);
    CHECK(d.nodes >= 20 * 85 / 100 && d.nodes <= 20 * 115 / 100);
    t5d::GameState s = setups().setups[2].turn_start;
    for (const std::vector<t5d::Move>& turn : d.opening) {
      const std::vector<std::vector<t5d::Move>> first = sp::first_turns(s, net, options, sp::kOpeningPool);
      ++turns;
      if (std::find(first.begin(), first.end(), turn) != first.end()) ++inside;
      bool unchecked = false;
      CHECK(!sp::play_checked(s, turn, unchecked).has_value());
    }
    CHECK_EQ(d.start_turns, static_cast<int>(d.opening.size()));
    if (g > 18 + 16 * 6) break;
  }
  CHECK_EQ(inside, turns);
  // The stacks of spec 8.
  const int active[] = {1, 2, 3, 4, 5, 8, 9, 100};
  const std::size_t want[] = {0, 1, 2, 2, 3, 3, 4, 4};
  int stacks = 0;
  for (std::size_t i = 0; i < 8; ++i) {
    CHECK_EQ(sp::stack_of(active[i]), want[i]);
    if (sp::stack_of(active[i]) == want[i]) ++stacks;
  }
  CHECK(turns > 20);
  CHECK_EQ(stacks, 8);
  std::printf("  set-up 2's games 18 to 130: %d opening turns, %d among the first 32 the generator yields, each legal; the stacks "
              "of spec 8 (%d of 8)\n",
              turns, inside, stacks);
}

// ==== The cases added when the two reviews were closed ===================================

namespace {

// Three record games made here, numbered 1 to 3, of 4, 6 and 5 turns, all start games.
sp::Sources with_three_records() {
  sp::Sources s = setups();
  const int lengths[3] = {4, 6, 5};
  for (int i = 0; i < 3; ++i) {
    s.records.push_back(made_record(i + 1, lengths[i]));
    s.start_set.insert(i + 1);
  }
  return s;
}

// The cells of the row named `name` in table `n` of tables()'s text, split at spaces.
std::vector<std::string> table_row(const std::string& text, int n, const std::string& name) {
  const std::size_t at = text.find("table " + std::to_string(n) + ":");
  if (at == std::string::npos) return {};
  std::istringstream in(text.substr(at));
  std::string line;
  std::getline(in, line);
  while (std::getline(in, line)) {
    if (line.starts_with("table ")) break;
    if (line.starts_with(name + " ")) {
      std::vector<std::string> cells;
      std::istringstream words(line.substr(name.size()));
      std::string w;
      while (words >> w) cells.push_back(w);
      return cells;
    }
  }
  return {};
}

// A game summary of the tests' own, of set-up 1, with the record's text from "source" on given.
sp::GameSummary made_summary(std::uint64_t game, sp::EndKind end, const std::string& tail) {
  sp::GameSummary g;
  g.game = game;
  g.kind = sp::source_kind(game);
  g.setup = game < sp::kSetUpGames ? static_cast<int>(game % 16) : -1;
  g.nodes = 20;
  g.end = end;
  g.record = "game " + std::to_string(game) + " nodes 20 | source " + tail + " | end " + sp::end_name(end);
  return g;
}

// A game of set-up starts ended at its start, no turn played, every field what its record replays
// to; for a game of 800 or more, a record no record game gives.
sp::GameSummary made_at_start(std::uint64_t game, sp::EndKind end) {
  if (game >= sp::kSetUpGames) return made_summary(game, end, "x | opening  | turns ");
  const auto setup = static_cast<std::size_t>(game % 16);
  sp::GameSummary g = made_summary(game, end, "set-up " + setups().setup_names[setup] + " | opening  | turns ");
  g.boards = sp::count_boards(setups().setups[setup].turn_start);
  g.timelines = sp::count_timelines(setups().setups[setup].turn_start);
  return g;
}

// `g` searched at the budget a run of the default seed at 20 nodes gives its game when no start
// was refused (--combine holds a game's nodes to it): its nodes field and its record's.
sp::GameSummary at_budget(sp::GameSummary g) {
  const std::uint64_t n = sp::game_budgets(sp::Settings{}.seed, 20, g.game, 0).front();
  const std::string head = "game " + std::to_string(g.game) + " nodes ";
  g.record = replaced_once(g.record, head + std::to_string(g.nodes) + " | ", head + std::to_string(n) + " | ");
  g.nodes = n;
  return g;
}

// A whole run's output of the tests' own: `settings` lines, the range, a line of data for each of
// `games`, their checksum lines and the closing line.
std::string made_output(const std::vector<std::string>& settings, std::uint64_t first, std::uint64_t last,
                        const std::vector<sp::GameSummary>& games) {
  std::string s = "fractal-selfplay: made by the test\n";
  for (const std::string& l : settings) s += l + "\n";
  s += sp::range_line(first, last, false) + "\n";
  for (const sp::GameSummary& g : games) s += sp::data_line(g) + "\n";
  s += sp::checksum_lines(games) + "nm16: made\n" + sp::closing_line(games.size()) + "\n";
  return s;
}

std::vector<std::string> setting_lines_of(const std::string& out) {
  std::vector<std::string> lines;
  std::istringstream in(out);
  std::string line;
  while (std::getline(in, line)) {
    if (line.starts_with("setting ")) lines.push_back(line);
  }
  return lines;
}

void write_file(const std::filesystem::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }

// The numbers of the record games a load of made_records() gives, worked out here from the
// split's rows (game_num, set, cluster, usable) and variants.tsv, not from the loader: the usable
// start games that are not on another set-up, ascending (made_records() holds a record for each,
// and each replays).
std::vector<int> record_numbers_by_hand() {
  std::set<int> other;
  {
    std::ifstream in(variants_file());
    std::string line;
    while (std::getline(in, line)) {
      if (!line.empty() && line[0] != '#') other.insert(std::stoi(line.substr(0, line.find('\t'))));
    }
  }
  std::vector<int> out;
  std::ifstream in(split_file());
  std::string line;
  bool header = false;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (!header) {
      header = true;
      continue;
    }
    std::vector<std::string> f(1);
    for (const char c : line) {
      if (c == '\t') {
        f.emplace_back();
      } else if (c != '\r') {
        f.back().push_back(c);
      }
    }
    if (f.size() == 4 && f[1] == "start" && f[3] == "usable" && other.count(std::stoi(f[0])) == 0) out.push_back(std::stoi(f[0]));
  }
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace

TEST(selfplay_starts_by_hand) {
  const Watchdog dog("selfplay_starts_by_hand");
  // Each kind of start recomputed here from the stream's raw values (next() % n), in the order
  // the header comment gives, and compared with draw_start's; the jitter where rounding shows.
  const sp::Settings st = small_settings();  // 20 nodes
  const fractal::Net net = fractal::bootstrap_net();
  const fractal::SearchOptions options;
  int held = 0;
  // The jitter, rounded down: 20 x 86 / 100 = 17.2 gives 17.
  CHECK_EQ(sp::jittered_nodes(20, 1), std::uint64_t{17});
  CHECK_EQ(sp::jittered_nodes(20, 2), std::uint64_t{17});
  CHECK_EQ(sp::jittered_nodes(20, 0), std::uint64_t{17});
  CHECK_EQ(sp::jittered_nodes(20, 15), std::uint64_t{20});
  CHECK_EQ(sp::jittered_nodes(20, 30), std::uint64_t{23});
  CHECK_EQ(sp::jittered_nodes(300, 0), std::uint64_t{255});
  CHECK_EQ(sp::jittered_nodes(300, 30), std::uint64_t{345});
  if (sp::jittered_nodes(20, 1) == 17) ++held;
  // A plain start (game 7): no draw taken, exactly the setting's nodes, the set-up's start.
  {
    sp::Draws d(sp::game_seed(st.seed, 7));
    const std::uint64_t before = d.state();
    const sp::StartDraw s = sp::draw_start(7, d, setups(), st, net, options);
    CHECK_EQ(d.state(), before);
    CHECK_EQ(s.nodes, std::uint64_t{20});
    CHECK(s.opening.empty());
    CHECK_EQ(s.start_turns, 0);
    CHECK(s.state == setups().setups[7].turn_start);
    CHECK_EQ(s.source, "set-up " + setups().setup_names[7]);
    if (d.state() == before && s.nodes == 20) ++held;
  }
  // Opening starts (games 18, 34, 50: set-up 2, which yields more than 32 turns): r, then k, then
  // each turn's index among the first 32 the generator yields.
  int openings = 0;
  for (const std::uint64_t game : {std::uint64_t{18}, std::uint64_t{34}, std::uint64_t{50}}) {
    sp::Draws d(sp::game_seed(st.seed, game));
    const sp::StartDraw s = sp::draw_start(game, d, setups(), st, net, options);
    sp::Draws h(sp::game_seed(st.seed, game));
    const std::uint64_t r = h.next() % 31;
    const std::uint64_t k = 1 + h.next() % 8;
    t5d::GameState state = setups().setups[2].turn_start;
    std::vector<std::vector<t5d::Move>> opening;
    for (std::uint64_t i = 0; i < k; ++i) {
      const std::vector<std::vector<t5d::Move>> first = sp::first_turns(state, net, options, 32);
      if (first.empty()) break;
      const std::vector<t5d::Move>& turn = first[static_cast<std::size_t>(h.next() % first.size())];
      bool unchecked = false;
      REQUIRE(!sp::play_checked(state, turn, unchecked).has_value());
      opening.push_back(turn);
    }
    CHECK_EQ(s.nodes, 20 * (85 + r) / 100);
    CHECK_EQ(s.opening_wanted, k);
    CHECK(s.opening == opening);
    CHECK(s.state == state);
    CHECK_EQ(s.start_turns, static_cast<int>(opening.size()));
    CHECK_EQ(d.state(), h.state());
    if (s.opening == opening && s.state == state && s.nodes == 20 * (85 + r) / 100) ++openings;
  }
  CHECK_EQ(openings, 3);
  if (openings == 3) ++held;
  // Record starts (games 800 to 819, three record games): the record game, then its turn start
  // (the final position excluded), then r; the state the replay of its first turns.
  const sp::Sources three = with_three_records();
  int records = 0;
  for (std::uint64_t game = sp::kSetUpGames; game < sp::kSetUpGames + 20; ++game) {
    sp::Draws d(sp::game_seed(st.seed, game));
    const sp::StartDraw s = sp::draw_start(game, d, three, st, net, options);
    sp::Draws h(sp::game_seed(st.seed, game));
    const std::size_t index = static_cast<std::size_t>(h.next() % three.records.size());
    const sp::RecordGame& rg = three.records[index];
    const std::uint64_t at = h.next() % rg.turns.size();
    const std::uint64_t r = h.next() % 31;
    t5d::GameState state = rg.start;
    for (std::uint64_t k = 0; k < at; ++k) {
      bool unchecked = false;
      REQUIRE(!sp::play_checked(state, rg.turns[static_cast<std::size_t>(k)], unchecked).has_value());
    }
    const bool same = s.record == index && s.record_number == rg.number && s.start_turns == static_cast<int>(at) &&
                      s.state == state && s.nodes == 20 * (85 + r) / 100 && s.source == rg.name + " turn " + std::to_string(at) &&
                      d.state() == h.state();
    CHECK(same);
    if (same) ++records;
  }
  CHECK_EQ(records, 20);
  if (records == 20) ++held;
  // A record's final position is never offered: over the first draws of games 800 to 999 and
  // their next 4, a six-turn record's turn starts are 0 to 5, every one of them drawn.
  const sp::Sources one = with_record(6);
  std::set<int> starts;
  for (std::uint64_t game = sp::kSetUpGames; game < sp::kGames; ++game) {
    sp::Draws d(sp::game_seed(st.seed, game));
    for (int k = 0; k < 5; ++k) starts.insert(sp::draw_start(game, d, one, st, net, options).start_turns);
  }
  CHECK_EQ(starts.size(), std::size_t{6});
  CHECK_EQ(*starts.rbegin(), 5);
  if (starts.size() == 6 && *starts.rbegin() == 5) ++held;
  CHECK_EQ(held, 5);
  std::printf("  the jitter rounded down (20 nodes, r = 1: %llu); a plain start with no draw; 3 opening starts and %d record starts "
              "equal to their recomputation; a six-turn record's starts 0 to %d, its final position never: %d of 5\n",
              static_cast<unsigned long long>(sp::jittered_nodes(20, 1)), records, *starts.rbegin(), held);
}

TEST(selfplay_cap_exact) {
  const Watchdog dog("selfplay_cap_exact");
  // The cap at a value reached exactly, both arms, at a start (refused) and in a game (ended).
  const sp::Settings base = small_settings();
  const sp::Sources sources = with_record(6);
  int held = 0;
  // At a start: a game whose first start has more turns (and so more boards) than its second.
  std::uint64_t game = 0;
  sp::StartDraw a = nth_start(sp::kSetUpGames, 0, sources, base);
  sp::StartDraw b = nth_start(sp::kSetUpGames, 1, sources, base);
  for (std::uint64_t g = sp::kSetUpGames; g < sp::kGames; ++g) {
    a = nth_start(g, 0, sources, base);
    b = nth_start(g, 1, sources, base);
    if (a.start_turns > b.start_turns && sp::count_boards(a.state) > sp::count_boards(b.state)) {
      game = g;
      break;
    }
  }
  REQUIRE(game != 0);
  {
    sp::Settings st = base;
    st.cap_turns = a.start_turns;  // T == cap at the first start
    sp::Player p(st, sources);
    const sp::GameSummary g = p.play(game);
    CHECK_EQ(g.refused[sp::kRefusedAtCap], std::uint64_t{1});
    CHECK_EQ(source_of(g), b.source);
    if (g.refused[sp::kRefusedAtCap] == 1) ++held;
  }
  {
    sp::Settings st = base;
    st.cap_boards = sp::count_boards(a.state);  // B == cap at the first start
    sp::Player p(st, sources);
    const sp::GameSummary g = p.play(game);
    CHECK_EQ(g.refused[sp::kRefusedAtCap], std::uint64_t{1});
    CHECK_EQ(source_of(g), b.source);
    if (g.refused[sp::kRefusedAtCap] == 1) ++held;
  }
  // In a game (game 2, Standard - Two Timelines): the boards after each engine turn, counted here
  // by replaying its record; a cap equal to the boards some turn first reaches ends the game at
  // that turn, before the engine is asked again.
  int reached = 0;
  std::size_t at_turn = 0;
  {
    sp::Settings st = base;
    st.cap_turns = 8;
    sp::Player p(st, setups());
    const sp::GameSummary whole = p.play(2);
    const std::vector<std::vector<t5d::Move>> turns = engine_turns_of(whole, setups().setups[2], {});
    REQUIRE(turns.size() == 8);
    t5d::GameState s = setups().setups[2].turn_start;
    std::vector<int> boards = {sp::count_boards(s)};
    for (const std::vector<t5d::Move>& turn : turns) {
      bool unchecked = false;
      REQUIRE(!sp::play_checked(s, turn, unchecked).has_value());
      boards.push_back(sp::count_boards(s));
    }
    for (std::size_t j = 1; j < boards.size(); ++j) {
      if (boards[j] > boards[j - 1] && boards[j - 1] > boards[0]) {
        at_turn = j;
        break;
      }
    }
    REQUIRE(at_turn != 0);
    reached = boards[at_turn];
    sp::Settings capped = base;
    capped.cap_boards = reached;
    sp::Player q(capped, setups());
    const sp::GameSummary g = q.play(2);
    CHECK(g.end == sp::EndKind::CapBoards);
    CHECK_EQ(g.engine_turns, static_cast<std::uint64_t>(at_turn));
    CHECK_EQ(g.boards, reached);
    CHECK_EQ(g.searches, static_cast<std::uint64_t>(at_turn));
    if (g.end == sp::EndKind::CapBoards && g.engine_turns == at_turn) ++held;
    // And the turns arm at exactly that turn.
    sp::Settings by_turns = base;
    by_turns.cap_turns = static_cast<int>(at_turn);
    sp::Player r(by_turns, setups());
    const sp::GameSummary t = r.play(2);
    CHECK(t.end == sp::EndKind::CapTurns);
    CHECK_EQ(t.turns, static_cast<int>(at_turn));
    if (t.end == sp::EndKind::CapTurns && t.turns == static_cast<int>(at_turn)) ++held;
  }
  CHECK_EQ(held, 4);
  std::printf("  game %llu's first start at T = %d and at B = %d exactly: refused at the cap; game 2 at a cap of %d boards, first "
              "reached at its turn %zu, and at a cap of %zu turns: ended there (%d of 4)\n",
              static_cast<unsigned long long>(game), a.start_turns, sp::count_boards(a.state), reached, at_turn, at_turn, held);
}

TEST(selfplay_stacks_counted_by_hand) {
  const Watchdog dog("selfplay_stacks_counted_by_hand");
  // Table 4's counts for one game, counted here: each engine turn's stack is read from the active
  // timelines at the turn's START, and it creates a timeline when the turn leaves more timelines
  // than it found.
  // Every second engine turn's submission marked Unchecked by the tool's seam (the engine's check
  // ruling never answers Unknown, so no real one is): each is counted (ruling 13f).
  sp::Settings st = small_settings();
  st.cap_turns = 12;
  std::uint64_t seen = 0;
  std::uint64_t marked = 0;
  std::uint64_t real_unchecked = 0;
  sp::Seams marks;
  marks.submission = [&seen, &marked, &real_unchecked](std::uint64_t, bool& unchecked) {
    if (unchecked) ++real_unchecked;
    if (seen++ % 2 == 1) {
      unchecked = true;
      ++marked;
    }
  };
  sp::Player p(st, setups(), marks);
  // Game 10: with moves that make a timeline last (search.hpp, BRANCHES LAST) game 2, which this case played before, makes none.
  constexpr std::size_t kGame = 10;
  const sp::GameSummary g = p.play(kGame);
  CHECK_EQ(real_unchecked, std::uint64_t{0});
  CHECK(marked > 0);
  CHECK_EQ(g.unchecked_submissions, marked);
  const std::vector<std::vector<t5d::Move>> turns = engine_turns_of(g, setups().setups[kGame], {});
  std::array<std::uint64_t, sp::kStacks> want_turns{};
  std::array<std::uint64_t, sp::kStacks> want_created{};
  t5d::GameState s = setups().setups[kGame].turn_start;
  for (const std::vector<t5d::Move>& turn : turns) {
    const int timelines = s.multiverse().timeline_count();
    const int active = timelines - static_cast<int>(s.inactive_timelines().size());
    const std::size_t stack = active <= 1 ? 0 : active == 2 ? 1 : active <= 4 ? 2 : active <= 8 ? 3 : 4;
    bool unchecked = false;
    REQUIRE(!sp::play_checked(s, turn, unchecked).has_value());
    ++want_turns[stack];
    if (s.multiverse().timeline_count() > timelines) ++want_created[stack];
  }
  std::uint64_t made = 0;
  std::uint64_t all = 0;
  std::size_t stacks_used = 0;
  for (std::size_t k = 0; k < sp::kStacks; ++k) {
    made += want_created[k];
    all += want_turns[k];
    if (want_turns[k] != 0) ++stacks_used;
  }
  CHECK(g.stack_turns == want_turns);
  CHECK(g.stack_created == want_created);
  // The game holds both kinds of turn, and turns of more than one stack.
  CHECK(made > 0);
  CHECK(made < all);
  CHECK(stacks_used >= 2);
  CHECK_EQ(all, g.engine_turns);
  // The timelines at the end are every timeline, an inactive one too: game 7's set-up replaced by
  // a start whose +2 is inactive (White branched twice, Black never), one engine turn.
  std::size_t inactive = 0;
  {
    sp::Sources src = setups();
    src.setups[7] = fractal_engine_test::position_of_state(fractal_test::with_inactive());
    sp::Settings one = small_settings();
    one.cap_turns = 1;
    std::vector<std::vector<t5d::Move>> played;
    sp::Seams keep;
    keep.engine_turn = [&played](std::uint64_t, std::vector<t5d::Move>& turn) { played.push_back(turn); };
    sp::Player q(one, src, keep);
    const sp::GameSummary h = q.play(7);
    CHECK(h.end == sp::EndKind::CapTurns);
    REQUIRE_EQ(played.size(), std::size_t{1});
    t5d::GameState end = src.setups[7].turn_start;
    bool unchecked = false;
    REQUIRE(!sp::play_checked(end, played.front(), unchecked).has_value());
    inactive = end.inactive_timelines().size();
    CHECK(inactive >= 1);  // the guard: active and all differ at the end
    CHECK_EQ(h.timelines, end.multiverse().timeline_count());
  }
  std::printf("  game 10 (12 turns): %llu engine turns over %zu stacks, %llu creating a timeline: the counts as counted by hand; %llu "
              "of them marked Unchecked by the seam, each counted; a game ending with %zu inactive timeline(s): every timeline "
              "counted\n",
              static_cast<unsigned long long>(all), stacks_used, static_cast<unsigned long long>(made),
              static_cast<unsigned long long>(marked), inactive);
}

TEST(selfplay_data_line_every_field) {
  // A game summary with every field away from its default, through its line of data and back;
  // and each end kind's printed name.
  sp::GameSummary g;
  g.game = 977;
  g.kind = sp::SourceKind::Opening;
  g.setup = 5;
  g.nodes = 301;
  g.opening_wanted = 7;
  g.opening_played = 3;
  g.opening_short = true;
  g.engine_turns = 41;
  g.start_turns = 3;
  g.turns = 44;
  g.boards = 123;
  g.timelines = 17;
  g.end = sp::EndKind::Stalemate;
  g.depths = {1, 2, 0, 3};
  g.searches = 4;
  g.roots_asked = 2;
  g.roots_again = 1;
  g.answered_at = {0, 5};
  g.refused = {1, 2, 3};
  g.stack_turns = {1, 2, 3, 4, 5};
  g.stack_created = {0, 1, 2, 3, 4};
  g.cross_check_undecided = 2;
  g.unchecked_submissions = 1;
  g.recheck = "none, proven, in check";
  g.fault = "a fault: with words, and = signs";
  g.milliseconds = 12345;
  g.forced = 6;
  g.finder = 7;
  g.root_stop = sp::RootStop{fractal::BudgetStop::Positions, 5, sp::GeneratorStop::Memory};
  g.second_check = sp::SecondCheck{8, 9};
  g.memory_stops = sp::MemoryStops{10, 11, 12};
  g.record = "game 977 nodes 301 | source set-up X | opening a | turns b | end stalemate";
  const std::string line = sp::data_line(g);
  const std::optional<sp::GameSummary> r = sp::parse_data(line);
  REQUIRE(r.has_value());
  int fields = 0;
  const auto same = [&fields](bool b) {
    CHECK(b);
    if (b) ++fields;
  };
  same(r->game == g.game);
  same(r->kind == g.kind);
  same(r->setup == g.setup);
  same(r->nodes == g.nodes);
  same(r->opening_wanted == g.opening_wanted);
  same(r->opening_played == g.opening_played);
  same(r->opening_short == g.opening_short);
  same(r->engine_turns == g.engine_turns);
  same(r->start_turns == g.start_turns);
  same(r->turns == g.turns);
  same(r->boards == g.boards);
  same(r->timelines == g.timelines);
  same(r->end == g.end);
  same(r->depths == g.depths);
  same(r->searches == g.searches);
  same(r->roots_asked == g.roots_asked);
  same(r->roots_again == g.roots_again);
  same(r->answered_at == g.answered_at);
  same(r->refused == g.refused);
  same(r->stack_turns == g.stack_turns);
  same(r->stack_created == g.stack_created);
  same(r->cross_check_undecided == g.cross_check_undecided);
  same(r->unchecked_submissions == g.unchecked_submissions);
  same(r->recheck == g.recheck);
  same(r->fault == g.fault);
  same(r->milliseconds == g.milliseconds);
  same(r->record == g.record);
  same(r->forced == g.forced);
  same(r->finder == g.finder);
  same(r->root_stop == g.root_stop);
  same(r->second_check == g.second_check);
  same(r->memory_stops == g.memory_stops);
  CHECK_EQ(sp::data_line(*r), line);
  CHECK_EQ(fields, 32);
  // The end kinds' names, as the record and the tables print them.
  const std::vector<std::pair<sp::EndKind, std::string>> names = {
      {sp::EndKind::CapTurns, "cap turns"}, {sp::EndKind::CapBoards, "cap boards"}, {sp::EndKind::Mate, "mate"},
      {sp::EndKind::Stalemate, "stalemate"}, {sp::EndKind::Undecided, "undecided"}, {sp::EndKind::Fault, "fault"}};
  int named = 0;
  for (const auto& [kind, name] : names) {
    CHECK_EQ(std::string(sp::end_name(kind)), name);
    if (sp::end_name(kind) == name) ++named;
  }
  CHECK_EQ(named, 6);
  std::printf("  a summary with every field set: %d of 32 fields back from its line of data; the six end kinds' names (%d of 6)\n",
              fields, named);
}

TEST(selfplay_tables_by_hand) {
  // Four games of set-up 1 made here, and the tables' cells for them written out by hand: the
  // lower median of an even count, the cap's two columns, the distinct count (two games equal from
  // "source" on), table 3's call columns sized by the retries and an answer past them, and
  // table 4's shares.
  std::vector<sp::GameSummary> games;
  {
    sp::GameSummary g = made_summary(1, sp::EndKind::Mate, "set-up S | opening  | turns a");
    g.turns = 10;
    g.boards = 20;
    g.timelines = 2;
    g.depths = {1, 3};
    g.searches = 2;
    g.roots_asked = 1;
    g.roots_again = 1;
    g.answered_at = {2};
    g.stack_turns = {2, 0, 0, 0, 0};
    g.stack_created = {1, 0, 0, 0, 0};
    games.push_back(g);
  }
  {
    sp::GameSummary g = made_summary(17, sp::EndKind::CapBoards, "set-up S | opening b | turns c");
    g.turns = 40;
    g.boards = 31;
    g.timelines = 5;
    g.depths = {2};
    g.searches = 1;
    g.refused = {1, 0, 0};
    g.stack_turns = {0, 3, 1, 0, 0};
    g.stack_created = {0, 1, 1, 0, 0};
    g.cross_check_undecided = 1;
    games.push_back(g);
  }
  {
    sp::GameSummary g = made_summary(33, sp::EndKind::CapBoards, "set-up S | opening b | turns d");
    g.turns = 30;
    g.boards = 400;
    g.timelines = 9;
    g.depths = {0, 0, 4};
    g.searches = 3;
    g.roots_asked = 2;
    g.roots_again = 1;
    g.answered_at = {1, 0};
    g.refused = {0, 2, 1};
    g.stack_turns = {0, 0, 0, 2, 4};
    g.stack_created = {0, 0, 0, 1, 3};
    games.push_back(g);
  }
  {
    sp::GameSummary g = made_summary(49, sp::EndKind::Mate, "set-up S | opening  | turns a");
    g.turns = 20;
    g.boards = 25;
    g.timelines = 3;
    g.depths = {5, 6};
    g.searches = 2;
    g.roots_asked = 1;
    g.answered_at = {7};
    g.stack_turns = {1, 0, 0, 0, 0};
    games.push_back(g);
  }
  const std::string text = sp::tables(games, setups().setup_names, 4);
  int rows = 0;
  const auto row_is = [&rows, &text](int table, const std::vector<std::string>& want) {
    const std::vector<std::string> got = table_row(text, table, "all");
    CHECK(got == want);
    if (got == want) ++rows;
  };
  // games, mate, stalemate, cap-turns, cap-boards, undecided, fault, ref-cap, ref-mated, ref-stale, distinct
  // (no game at the turns cap and two at the boards cap, so the two columns cannot be mistaken)
  row_is(1, {"4", "2", "0", "0", "2", "0", "0", "1", "2", "1", "3"});
  // T med (10 20 30 40), most; B med (20 25 31 400), most; timelines med (2 3 5 9), most; searches;
  // depth med (0 0 1 2 3 4 5 6)
  row_is(2, {"20", "40", "25", "400", "3", "9", "8", "2"});
  // searches, asked, again, call-1 .. call-5, never, x-undecided, the answer past the retries
  row_is(3, {"8", "4", "2", "1", "1", "0", "0", "0", "1", "1", "(1", "past", "the", "retries)"});
  // created/turns by stack: 1 of 3, 1 of 3, 1 of 1, 1 of 2, 3 of 4
  row_is(4, {"1/3", "33%", "1/3", "33%", "1/1", "100%", "1/2", "50%", "3/4", "75%"});
  // The set-up's own row is the same games.
  CHECK(table_row(text, 1, setups().setup_names[1]) == table_row(text, 1, "all"));
  // Table 3's columns follow the retries given.
  CHECK(text.find("call-5") != std::string::npos);
  CHECK(text.find("call-6") == std::string::npos);
  const std::string two = sp::tables(games, setups().setup_names, 2);
  CHECK(two.find("call-3") != std::string::npos);
  CHECK(two.find("call-4") == std::string::npos);
  // Table 5: none of the four says, so no figure is given for them.
  row_is(5, {"0", "-", "-", "-", "-", "-", "-", "-", "-", "-", "-"});
  // Then two of them say: said, forced of their own engine turns, the finder's roots, the undecided
  // roots by nodes, positions and memory, the second check's agreed and undecided, the ceiling's stops.
  games[0].engine_turns = 9;
  games[0].forced = 3;
  games[0].finder = 1;
  games[0].second_check = sp::SecondCheck{1, 2};
  games[0].memory_stops = sp::MemoryStops{4, 5, 6};
  games[1].engine_turns = 100;  // its line does not say: not among the turns
  games[2].engine_turns = 4;
  games[2].forced = 2;
  games[2].finder = 0;
  games[2].root_stop = sp::RootStop{fractal::BudgetStop::Positions, 5, sp::GeneratorStop::Nodes};
  games[2].memory_stops = sp::MemoryStops{10, 20, 30};
  const std::string said = sp::tables(games, setups().setup_names, 4);
  {
    const std::vector<std::string> got = table_row(said, 5, "all");
    CHECK(got == (std::vector<std::string>{"2", "5/13", "38%", "1", "0", "1", "0", "1", "2", "14", "25", "36"}));
    if (got.size() == 12) ++rows;
  }
  CHECK_EQ(rows, 6);
  CHECK_EQ(sp::check_lines(games),
           std::string("second check: 1 verdicts agreed by the naive detector, 2 left undecided (the lines of 1 of 4 games say)\n"
                       "memory ceiling: 14 generators, 25 detector calls and 36 checks of a verdict stopped by it (the lines of 2 of 4 games "
                       "say)\n"));
  std::printf("  four games made here: %d of 6 rows of the five tables as written by hand (lower median, cap columns, 3 distinct of 4, "
              "the call columns, the shares, table 5 with no game that says and with two), and the checks' two lines\n",
              rows);
}

TEST(selfplay_held_out_guard_in_play) {
  const Watchdog dog("selfplay_held_out_guard_in_play");
  // The guard in play() is checked at every draw, whatever loaded the records: a record game that
  // is held out, or not a start game, is never played (spec 9.4).
  int refused = 0;
  for (const bool also_start : {false, true}) {
    sp::Sources s = setups();
    s.records.push_back(made_record(7, 4));
    s.held_out.insert(7);
    if (also_start) s.start_set.insert(7);
    sp::Player p(small_settings(), s);
    const bool threw = throws_with([&p]() { (void)p.play(800); }, "which is not a start game");
    CHECK(threw);
    if (threw) ++refused;
  }
  {
    sp::Sources s = setups();
    s.records.push_back(made_record(9, 4));  // in neither set
    sp::Player p(small_settings(), s);
    const bool threw = throws_with([&p]() { (void)p.play(801); }, "which is not a start game");
    CHECK(threw);
    if (threw) ++refused;
  }
  CHECK_EQ(refused, 3);
  std::printf("  a record game held out (twice) or in no set: %d of 3 games refused by play()'s own guard\n", refused);
}

TEST(selfplay_net_hash) {
  const Watchdog dog("selfplay_net_hash");
  // The bootstrap's hash is FNV-1a 64 of the net file `fractal-net bootstrap` writes (gen 1, the
  // bootstrap's provenance), worked out here; a file of the same net has the same hash, and
  // another net another.
  const fractal::Net boot = fractal::bootstrap_net();
  const std::vector<std::uint8_t> bytes = fractal::write_net_file(boot, fractal::kGen1KindsMask, fractal::bootstrap_provenance());
  std::uint64_t h = 0xCBF29CE484222325ull;
  for (const std::uint8_t b : bytes) h = (h ^ b) * 0x100000001B3ull;
  CHECK_EQ(sp::bootstrap_net_hash(boot), h);
  sp::Player p(small_settings(), setups());
  CHECK_EQ(p.net_hash(), h);
  CHECK(p.net_identity().find(std::to_string(h)) != std::string::npos);
  const OwnDir dir("fractal-test-selfplay-net");
  const std::filesystem::path same = dir.path() / "bootstrap.fnet";
  fractal::save_net_file(same, boot, fractal::kGen1KindsMask, fractal::bootstrap_provenance());
  sp::Settings fs = small_settings();
  fs.eval_file = same.string();
  sp::Player q(fs, setups());
  CHECK_EQ(q.net_hash(), h);
  const std::filesystem::path other = dir.path() / "test.fnet";
  fractal::save_net_file(other, fractal::test_net(1), fractal::kAllKindsMask, "test net 1");
  sp::Settings os = small_settings();
  os.eval_file = other.string();
  sp::Player r(os, setups());
  CHECK(r.net_hash() != h);
  // The run's setting holds the hash.
  const std::vector<sp::Setting> settings = sp::run_settings(p, small_settings(), "c", setups(), false);
  bool named = false;
  for (const sp::Setting& s : settings) named = named || (s.key == "net" && s.value == "FNV-1a 64 " + std::to_string(h));
  CHECK(named);
  CHECK(p.net_hash() == h && q.net_hash() == h && r.net_hash() != h);
  std::printf("  the bootstrap's hash %llu, worked out here from its gen-1 file; the same net from a file: equal; test net 1: "
              "%llu\n",
              static_cast<unsigned long long>(h), static_cast<unsigned long long>(r.net_hash()));
}

TEST(selfplay_program_exit_status) {
  const Watchdog dog("selfplay_program_exit_status");
  // The program (run_program: arguments in, text out, the exit status back), its exit status in
  // every combination: a clean range 0; an undecided end 1; a fault 1; an error of the run 2.
  const std::vector<std::string> small = {"--nodes", "20", "--no-recheck"};
  const auto with = [&small](std::vector<std::string> a) {
    a.insert(a.end(), small.begin(), small.end());
    return a;
  };
  int held = 0;
  // A clean range, B included.
  const Ran clean = program(with({"--games", "6..7"}));
  CHECK_EQ(clean.status, 0);
  CHECK(games_of(clean.out) == (std::vector<std::uint64_t>{6, 7}));
  CHECK(has_line(clean.out, "complete 2 games"));
  CHECK(has_line(clean.out, "nm16: 2 of 1000 games"));
  CHECK(has_line(clean.out, "range 6 7 all"));
  CHECK(clean.err.empty());
  if (clean.status == 0) ++held;
  // Two games of Very Small's set-ups with openings (game 24, Small, runs to the board cap and is
  // the slowest by far under the thread sanitiser).
  const Ran two = program(with({"--games", "22..23"}));
  CHECK_EQ(two.status, 0);
  CHECK(games_of(two.out) == (std::vector<std::uint64_t>{22, 23}));
  if (games_of(two.out).size() == 2) ++held;
  // An undecided end: exit 1, whatever else.
  {
    sp::Seams seams;
    seams.engine.search_options = [](fractal::SearchOptions& o) {
      o.generator_nodes = 1;
      o.detector_nodes = 1;
    };
    const Ran u = program(with({"--games", "6..7", "--retries", "0", "--turn-finder", "off"}), seams);
    CHECK_EQ(u.status, 1);
    CHECK(has_line(u.out, "undecided: game 7"));
    CHECK(has_line(u.out, "complete 2 games"));
    if (u.status == 1) ++held;
  }
  // A fault: exit 1.
  {
    sp::Seams seams;
    seams.engine_turn = [](std::uint64_t, std::vector<t5d::Move>& turn) {
      if (!turn.empty()) turn.front().from_half_turn += 1;
    };
    const Ran f = program(with({"--games", "7..7"}), seams);
    CHECK_EQ(f.status, 1);
    CHECK(has_line(f.out, "fault: game 7"));
    if (f.status == 1) ++held;
  }
  // Errors of the run: exit 2, with the reason on the error stream and no closing line.
  int errors = 0;
  const std::vector<std::pair<std::vector<std::string>, std::string>> bad = {
      {{"--bogus", "1"}, "not an option"},
      {{"--hash", "63"}, "--hash wants a whole number from 64 to 65536"},
      {{"--hash", "65537"}, "--hash wants a whole number from 64 to 65536"},
      {{"--games", "5..3"}, "A must not be above B"},
      {{"--games", "0..1000"}, "--games wants a whole number"},
      {{"--slice", "--games", "0..999"}, "exclude each other"},
      {{"--games", "799..800"}, "need --records"},
      {{"--combine"}, "at least one file"},
      {{"--games", "0..5", "--combine", "x"}, "--games does not go with --combine"},
      {{"--slice", "--combine", "x"}, "--slice does not go with --combine"},
  };
  for (const auto& [args, why] : bad) {
    const Ran e = program(args);
    CHECK_EQ(e.status, 2);
    CHECK(e.err.find(why) != std::string::npos);
    CHECK(!has_line(e.out, "complete "));
    if (e.status == 2 && e.err.find(why) != std::string::npos) ++errors;
  }
  {
    // A set-up start refused (its first answer a confirmed verdict, by seams): an error.
    sp::Seams seams;
    seams.end_record = [](std::uint64_t, fractal::EndRecord& r) {
      r.kind = fractal::EndKind::Mated;
      r.turn.reset();
    };
    seams.cross_check = [](std::uint64_t, t5d::MateResult& r) { r.verdict = t5d::Outcome::Checkmate; };
    const Ran e = program(with({"--games", "7..7"}), seams);
    CHECK_EQ(e.status, 2);
    CHECK(e.err.find("is refused: mated at the start") != std::string::npos);
    CHECK(!has_line(e.out, "complete "));
    if (e.status == 2) ++errors;
  }
  CHECK_EQ(errors, 11);
  if (errors == 11) ++held;
  const Ran help = program({"--help"});
  CHECK_EQ(help.status, 0);
  CHECK(help.out.find("--combine FILE") != std::string::npos);
  if (help.status == 0) ++held;
  CHECK_EQ(held, 6);
  std::printf("  the program: games 6..7 and 22..23 clean (exit 0, B included); an undecided end and a fault exit 1; %d errors of the "
              "run exit 2; --help 0 (%d of 6)\n",
              errors, held);
}

TEST(selfplay_program_slice_and_records) {
  const Watchdog dog("selfplay_program_slice_and_records");
  // --slice plays exactly the games with g mod 25 == 0 and prints the slice's checksum; the
  // records are loaded whenever any game of the range needs them (at 20 nodes, the made records,
  // a cap of 9 turns, above the longest opening (8), and of 60 boards: game 700, Misc - Timeline
  // Battleground, reaches 161 boards by its ninth turn, and took three quarters of the case's
  // time under the thread sanitiser).
  const std::vector<std::string> common = {"--nodes",   "20", "--cap-turns",  "9",          "--cap-boards", "60",
                                           "--no-recheck", "--records", made_records(), "--split", split_file(),
                                           "--variants",   variants_file()};
  const auto with = [&common](std::vector<std::string> a) {
    a.insert(a.end(), common.begin(), common.end());
    return a;
  };
  int held = 0;
  const Ran slice = program(with({"--slice"}));
  CHECK_EQ(slice.status, 0);
  std::vector<std::uint64_t> want;
  for (std::uint64_t g = 0; g < sp::kGames; g += 25) want.push_back(g);
  const std::vector<std::uint64_t> got = games_of(slice.out);
  CHECK(got == want);
  std::vector<sp::GameSummary> parsed;
  {
    std::istringstream in(slice.out);
    std::string line;
    while (std::getline(in, line)) {
      if (std::optional<sp::GameSummary> s = sp::parse_data(line)) parsed.push_back(*s);
    }
  }
  CHECK(has_line(slice.out, "slice checksum " + std::to_string(sp::checksum(parsed, true)) + " over 40 games"));
  CHECK(has_line(slice.out, "range 0 999 slice"));
  // The records setting: the count and FNV-1a 64 of the numbers, each in decimal and closed by a
  // newline, worked out here.
  const std::vector<int> numbers = record_numbers_by_hand();
  std::uint64_t h = 0xCBF29CE484222325ull;
  for (const int n : numbers) {
    for (const char ch : std::to_string(n) + "\n") h = (h ^ static_cast<unsigned char>(ch)) * 0x100000001B3ull;
  }
  CHECK_EQ(numbers.size(), std::size_t{464});
  CHECK_EQ(line_of(slice.out, "setting records "),
           "setting records " + std::to_string(numbers.size()) + " record games, FNV-1a 64 " + std::to_string(h) + " of their numbers");
  CHECK(has_line(slice.out, "nm16: 40 of 1000 games"));
  // The slice's output combined alone: read as the 40 games of its range, not as 0..999.
  {
    const OwnDir dir("fractal-test-selfplay-slice");
    const std::string file = (dir.path() / "slice.txt").string();
    write_file(file, slice.out);
    const Ran c = program({"--combine", file});
    CHECK_EQ(c.status, 1);
    CHECK(has_line(c.out, "file " + file + ": 40 games, every 25th of 0..999"));
    CHECK(has_line(c.out, "nm16: 40 of 1000 games"));
    CHECK(c.out.find("not the whole run") != std::string::npos);
    // Its slice checksum altered: refused, both lines named (a slice run's checksum lines are
    // recomputed from its lines of data, the slice's as well as the first).
    const std::string sum = line_of(slice.out, "slice checksum ");
    const std::string number = sum.substr(15, sum.find(' ', 15) - 15);
    const std::string altered = "slice checksum " + std::to_string(std::stoull(number) + 1) + sum.substr(15 + number.size());
    const std::string bad = (dir.path() / "slice-sum.txt").string();
    write_file(bad, replaced_once(slice.out, sum, altered));
    const Ran s = program({"--combine", bad});
    CHECK_EQ(s.status, 2);
    CHECK(s.err.find("its checksum line is '" + altered + "', its lines of data give '" + sum + "'") != std::string::npos);
    if (c.status == 1 && s.status == 2) ++held;
  }
  if (got == want) ++held;
  // A range whose LAST game needs the records loads them.
  const Ran edge = program(with({"--games", "799..800"}));
  CHECK_EQ(edge.status, 0);
  CHECK(games_of(edge.out) == (std::vector<std::uint64_t>{799, 800}));
  CHECK(has_line(edge.out, "records          " + made_records()));
  // Its records setting edited to none: refused for the range's last game, 800 (its first, 799,
  // needs no records).
  {
    const OwnDir dir("fractal-test-selfplay-edge");
    const std::string file = (dir.path() / "edge-none.txt").string();
    write_file(file, replaced_once(edge.out, line_of(edge.out, "setting records "), "setting records none"));
    const Ran c = program({"--combine", file});
    CHECK_EQ(c.status, 2);
    CHECK(c.err.find("its range holds game 800, a t0database start, but its setting records is 'none'") != std::string::npos);
    if (c.status == 2) ++held;
  }
  if (edge.status == 0) ++held;
  // A range that needs none loads none.
  const Ran none = program({"--games", "0..1", "--nodes", "20", "--no-recheck", "--cap-turns", "9", "--cap-boards", "60"});
  CHECK_EQ(none.status, 0);
  CHECK(has_line(none.out, "setting records none"));
  if (none.status == 0) ++held;
  CHECK_EQ(held, 5);
  std::printf("  --slice played games 0, 25, ..., 975 (%zu) and printed their checksum; its records setting's hash as worked out "
              "here; combined alone, 40 of 1000 games, exit 1, and with its slice checksum altered, exit 2; 799..800 loaded the "
              "records, and with its records setting edited to none, exit 2; 0..1 loaded none (%d of 5)\n",
              got.size(), held);
}

TEST(selfplay_program_combine) {
  const Watchdog dog("selfplay_program_combine");
  // --combine's rules (selfplay.hpp, "Combined runs"), through the program on files written here.
  const OwnDir dir("fractal-test-selfplay-combine");
  const auto file = [&dir](const std::string& name, const std::string& text) {
    const std::filesystem::path p = dir.path() / name;
    write_file(p, text);
    return p.string();
  };
  const std::vector<std::string> small = {"--nodes", "20", "--no-recheck"};
  // The defaults, but for a flag the case gives itself (no flag may be given twice).
  const auto run = [&small](const std::vector<std::string>& a) {
    std::vector<std::string> all = a;
    if (std::find(a.begin(), a.end(), small[0]) == a.end()) all.insert(all.end(), {small[0], small[1]});
    all.push_back(small[2]);
    return program(all);
  };
  const Ran ra = run({"--games", "6..7"});
  const Ran rb = run({"--games", "22..23"});
  REQUIRE(ra.status == 0 && rb.status == 0);
  const std::string a = file("a.txt", ra.out);
  const std::string b = file("b.txt", rb.out);
  int held = 0;
  // Two clean ranges: not the whole run, so exit 1; the common settings printed; the checksum of
  // the four games.
  {
    const Ran c = program({"--combine", b, a});
    CHECK_EQ(c.status, 1);
    CHECK(has_line(c.out, "nm16: 4 of 1000 games: 4 verdicts"));
    CHECK(c.out.find("not the whole run") != std::string::npos);
    CHECK(has_line(c.out, "setting nodes 20"));
    CHECK(has_line(c.out, "setting retries 4"));
    std::vector<sp::GameSummary> four;
    for (const std::string* text : {&ra.out, &rb.out}) {
      std::istringstream in(*text);
      std::string line;
      while (std::getline(in, line)) {
        if (std::optional<sp::GameSummary> s = sp::parse_data(line)) four.push_back(*s);
      }
    }
    CHECK(has_line(c.out, "checksum " + std::to_string(sp::checksum(four, false)) + " over 4 games"));
    if (c.status == 1) ++held;
  }
  // Errors (exit 2): settings that differ, named; a game twice; a file missing; a run that did not
  // finish; a game missing from its range; lines after the closing line; a file with no game.
  int errors = 0;
  const auto error_is = [&errors](const Ran& r, const std::string& why) {
    CHECK_EQ(r.status, 2);
    CHECK(r.err.find(why) != std::string::npos);
    if (r.status == 2 && r.err.find(why) != std::string::npos) ++errors;
  };
  // The runs that differ one setting are of game 22 (Very Small - Open, a game no file they are
  // combined with holds), which ends in a few turns under every setting here, test net 1 included;
  // only the seed's run is of game 38, whose seed-7 stream refuses an opening start (below).
  // (With quiescence the default search, game 38 at 20 nodes takes seconds, and game 23 under test net 1
  // eight, where game 22 takes a hundredth of one.)
  const Ran rc = run({"--games", "22..22", "--nodes", "21"});
  const std::string c = file("c.txt", rc.out);
  error_is(program({"--combine", a, c}), "nodes is '20' in " + a + " and '21' in " + c);
  const Ran rd = run({"--games", "22..22", "--retries", "2"});
  const std::string d = file("d.txt", rd.out);
  error_is(program({"--combine", a, d}), "retries is '4' in " + a + " and '2' in " + d);
  const Ran re = run({"--games", "38..38", "--seed", "7"});
  const std::string e = file("e.txt", re.out);
  error_is(program({"--combine", a, e}), "seed is '20261205'");
  error_is(program({"--combine", a, a}), "appears twice");
  error_is(program({"--combine", a, (dir.path() / "none.txt").string()}), "cannot open");
  const std::string cut = ra.out.substr(0, ra.out.find("\ncomplete ") + 1);
  error_is(program({"--combine", file("cut.txt", cut)}), "no closing line");
  {
    std::string less;
    std::istringstream in(ra.out);
    std::string line;
    bool dropped = false;
    while (std::getline(in, line)) {
      if (!dropped && line.starts_with("data game=7 ")) {
        dropped = true;
        continue;
      }
      less += line + "\n";
    }
    error_is(program({"--combine", file("less.txt", less)}), "its range names 2 games");
  }
  error_is(program({"--combine", file("after.txt", ra.out + "more\n")}), "lines after the closing line");
  // A file whose closing line agrees with its games, but whose range names a game it lacks.
  error_is(program({"--combine", file("part.txt", made_output(setting_lines_of(ra.out), 6, 7, {made_summary(6, sp::EndKind::Mate, "x")}))}),
           "its range names 2 games, its closing line 1");
  const std::vector<std::string> settings = setting_lines_of(ra.out);
  REQUIRE(settings.size() == sp::setting_keys().size());
  error_is(program({"--combine", file("empty.txt", made_output(settings, 6, 7, {}))}), "no game");
  {
    // The last setting left out, the records: one that every file must hold.
    std::vector<std::string> short_settings = settings;
    short_settings.pop_back();
    error_is(program({"--combine", file("short.txt", made_output(short_settings, 6, 6, {made_summary(6, sp::EndKind::Mate, "x")}))}),
             "no setting 'records'");
  }
  // A line of data whose record disagrees with its own fields, made from the real run's output:
  // game 7's record ending "| end undecided" while its end field says otherwise, its record
  // naming game 8, its record naming 21 nodes (game 7 is played at exactly 20), and a word more
  // after its nodes. Each refused, the game and both values named.
  {
    const std::string line = line_of(ra.out, "data game=7 ");
    const std::string was = line.substr(line.rfind("| end ") + 6);
    REQUIRE(was != "undecided");
    const std::string ended = replaced_once(ra.out, line, line.substr(0, line.rfind("| end ")) + "| end undecided");
    error_is(program({"--combine", file("ended.txt", ended)}),
             "game 7: its record disagrees with its line of data: end 'undecided' in the record, '" + was + "' in the field");
    const std::string named = replaced_once(ra.out, " record=game 7 nodes ", " record=game 8 nodes ");
    error_is(program({"--combine", file("named.txt", named)}),
             "game 7: its record disagrees with its line of data: game '8' in the record, '7' in the field");
    const std::string noded = replaced_once(ra.out, " record=game 7 nodes 20 ", " record=game 7 nodes 21 ");
    error_is(program({"--combine", file("noded.txt", noded)}),
             "game 7: its record disagrees with its line of data: nodes '21' in the record, '20' in the field");
    const std::string worded = replaced_once(ra.out, " record=game 7 nodes 20 | ", " record=game 7 nodes 20 more | ");
    error_is(program({"--combine", file("worded.txt", worded)}),
             "game 7: its record disagrees with its line of data: its start 'game 7 nodes 20 more' in the record, 'game 7 nodes 20 | ' "
             "in the field");
  }
  // A checksum line that is not its lines of data's.
  {
    const std::string line = line_of(ra.out, "checksum ");
    const std::string number = line.substr(9, line.find(' ', 9) - 9);
    const std::string other = std::to_string(std::stoull(number) + 1);
    const std::string altered = line.substr(0, 9) + other + line.substr(9 + number.size());
    error_is(program({"--combine", file("sum.txt", replaced_once(ra.out, line, altered))}),
             "its checksum line is '" + altered + "', its lines of data give '" + line + "'");
  }
  // A file holding game 800 whose records setting says none: a real run of game 800, its setting
  // line edited.
  const std::vector<std::string> records = {"--records", made_records(), "--split", split_file(), "--variants", variants_file()};
  std::vector<std::string> at800 = {"--games", "800..800", "--cap-turns", "3"};
  at800.insert(at800.end(), records.begin(), records.end());
  const Ran r800 = run(at800);
  REQUIRE_EQ(r800.status, 0);
  const std::string loaded800 = line_of(r800.out, "setting records ");
  REQUIRE(loaded800 != "setting records none");
  error_is(program({"--combine", file("none800.txt", replaced_once(r800.out, loaded800, "setting records none"))}),
           "its range holds game 800, a t0database start, but its setting records is 'none'");
  // The records setting must have a load's form for game 800: "none " (a space after) and other
  // text are refused too; a file without such a game may say "none" or a load's form, no other text.
  error_is(program({"--combine", file("none800b.txt", replaced_once(r800.out, loaded800, "setting records none "))}),
           "its range holds game 800, a t0database start, but its setting records is 'none '");
  error_is(program({"--combine", file("text800.txt", replaced_once(r800.out, loaded800, "setting records nonsense"))}),
           "its range holds game 800, a t0database start, but its setting records is 'nonsense'");
  error_is(program({"--combine", file("text6.txt", replaced_once(ra.out, "setting records none", "setting records nonsense"))}),
           "its setting records is 'nonsense', neither 'none' nor");
  // A file's checksum lines given twice: one too many.
  {
    const std::string sums = line_of(ra.out, "checksum ") + "\n" + line_of(ra.out, "slice checksum ") + "\n";
    error_is(program({"--combine", file("twice.txt", replaced_once(ra.out, sums, sums + sums))}), "a checksum line too many");
  }
  // Records edited with the file's checksum lines recomputed (edited_run): game 7's record with no
  // end marker, and with two; game 22's (a jittered game) naming other nodes than its field.
  {
    const std::string was = sp::end_name(sp::parse_data(line_of(ra.out, "data game=7 "))->end);
    error_is(program({"--combine", file("unended.txt", edited_run(ra.out, [&was](std::vector<sp::GameSummary>& g) {
                                          g.at(1).record = replaced_once(g.at(1).record, " | end " + was, "");
                                        }))}),
             "game 7: its record holds 0 end markers");
    error_is(program({"--combine", file("ended2.txt", edited_run(ra.out, [&was](std::vector<sp::GameSummary>& g) {
                                          g.at(1).record = replaced_once(g.at(1).record, "| end " + was, "| end undecided | end " + was);
                                        }))}),
             "game 7: its record holds 2 end markers");
  }
  // The budget a run's settings give a game: game 22's worked out here from its stream's first
  // value (an opening game with no start refused: its jitter is the first draw), and its line's.
  const sp::GameSummary g22 = *sp::parse_data(line_of(rb.out, "data game=22 "));
  {
    std::uint64_t refusals = 0;
    for (const std::uint64_t n : g22.refused) refusals += n;
    REQUIRE_EQ(refusals, std::uint64_t{0});
  }
  const std::uint64_t budget22 = 20 * (85 + sp::Draws(sp::game_seed(20261205, 22)).next() % 31) / 100;
  CHECK_EQ(g22.nodes, budget22);
  const std::string n22 = std::to_string(budget22);
  const std::string m22 = std::to_string(budget22 + 1);
  error_is(program({"--combine", file("noded22.txt", edited_run(rb.out, [&n22, &m22](std::vector<sp::GameSummary>& g) {
                                        g.at(0).record = replaced_once(g.at(0).record, "game 22 nodes " + n22 + " | ", "game 22 nodes " + m22 + " | ");
                                      }))}),
           "game 22: its record disagrees with its line of data: nodes '" + m22 + "' in the record, '" + n22 + "' in the field");
  // A game's nodes held to its run's settings: game 7 of a run at 21 nodes spliced into this
  // 20-node file; game 7's field and record both saying 21; game 22's both saying one more than its
  // budget. Each with the checksum lines recomputed, so only the budget can refuse it.
  {
    const Ran r21 = run({"--games", "7..7", "--nodes", "21"});
    REQUIRE_EQ(r21.status, 0);
    const sp::GameSummary g7at21 = *sp::parse_data(line_of(r21.out, "data game=7 "));
    REQUIRE_EQ(g7at21.nodes, std::uint64_t{21});
    const std::string budget7 = "but its run's settings (seed 20261205, nodes 20) give it 20";
    error_is(program({"--combine", file("spliced.txt", edited_run(ra.out, [&g7at21](std::vector<sp::GameSummary>& g) { g.at(1) = g7at21; }))}),
             "game 7 was searched at 21 nodes, " + budget7);
    error_is(program({"--combine", file("both21.txt", edited_run(ra.out, [](std::vector<sp::GameSummary>& g) {
                                          g.at(1).nodes = 21;
                                          g.at(1).record = replaced_once(g.at(1).record, "game 7 nodes 20 | ", "game 7 nodes 21 | ");
                                        }))}),
             "game 7 was searched at 21 nodes, " + budget7);
    error_is(program({"--combine", file("both22.txt", edited_run(rb.out, [&n22, &m22, budget22](std::vector<sp::GameSummary>& g) {
                                          g.at(0).nodes = budget22 + 1;
                                          g.at(0).record = replaced_once(g.at(0).record, "game 22 nodes " + n22 + " | ", "game 22 nodes " + m22 + " | ");
                                        }))}),
             "game 22 was searched at " + m22 + " nodes, but its run's settings (seed 20261205, nodes 20) give it " + n22);
  }
  // Game 800's records setting exactly in the form a run writes: with a leading zero on its count,
  // and with its last letter changed.
  {
    const std::string body = loaded800.substr(16);  // after "setting records "
    error_is(program({"--combine", file("zero800.txt", replaced_once(r800.out, loaded800, "setting records 0" + body))}),
             "its range holds game 800, a t0database start, but its setting records is '0" + body + "'");
    const std::string tail = body.substr(0, body.size() - 1) + "z";
    error_is(program({"--combine", file("tail800.txt", replaced_once(r800.out, loaded800, "setting records " + tail))}),
             "its range holds game 800, a t0database start, but its setting records is '" + tail + "'");
  }
  // A set-up game whose line counts a start refused (a run never refuses one): game 7, the
  // checksum lines recomputed.
  error_is(program({"--combine", file("refused7.txt", edited_run(ra.out, [](std::vector<sp::GameSummary>& g) {
                                        g.at(1).refused[sp::kRefusedAtCap] = 1;
                                      }))}),
           "game 7 is a set-up game, whose start a run never refuses, but its line counts 1 refused");
  // A game with a start refused is held to its budgets too: game 38 of the seed-7 run, one opening
  // start refused, its field and record set to a budget the default seed gives it with one refusal
  // and seed 7 does not (so budgets drawn from any seed but the file's would let it through), the
  // checksum lines recomputed.
  {
    const sp::GameSummary g38 = *sp::parse_data(line_of(re.out, "data game=38 "));
    std::uint64_t refusals = 0;
    for (const std::uint64_t n : g38.refused) refusals += n;
    REQUIRE_EQ(refusals, std::uint64_t{1});
    const std::vector<std::uint64_t> at7 = sp::game_budgets(7, 20, 38, 1);
    const std::vector<std::uint64_t> at_default = sp::game_budgets(20261205, 20, 38, 1);
    REQUIRE(std::find(at7.begin(), at7.end(), g38.nodes) != at7.end());
    std::uint64_t other = 0;
    for (const std::uint64_t n : at_default) {
      if (other == 0 && std::find(at7.begin(), at7.end(), n) == at7.end()) other = n;
    }
    REQUIRE(other != 0);
    std::string allowed;
    for (const std::uint64_t n : at7) allowed += (allowed.empty() ? "" : " or ") + std::to_string(n);
    const std::string was = "game 38 nodes " + std::to_string(g38.nodes) + " | ";
    const std::string now = "game 38 nodes " + std::to_string(other) + " | ";
    error_is(program({"--combine", file("refused38.txt", edited_run(re.out, [other, &was, &now](std::vector<sp::GameSummary>& g) {
                                          g.at(0).nodes = other;
                                          g.at(0).record = replaced_once(g.at(0).record, was, now);
                                        }))}),
             "game 38 was searched at " + std::to_string(other) + " nodes, but its run's settings (seed 7, nodes 20) give it " + allowed);
  }
  CHECK_EQ(errors, 31);
  if (errors == 31) ++held;
  // A genuine run of another seed, combined alone, is read as any run is (exit 1, a part of the
  // run): game 22 at seed 7, played at a budget the default seed does not give it.
  {
    const Ran r7 = run({"--games", "22..22", "--seed", "7"});
    REQUIRE_EQ(r7.status, 0);
    const sp::GameSummary g = *sp::parse_data(line_of(r7.out, "data game=22 "));
    std::uint64_t refusals = 0;
    for (const std::uint64_t n : g.refused) refusals += n;
    const std::vector<std::uint64_t> at7 = sp::game_budgets(7, 20, 22, refusals);
    const std::vector<std::uint64_t> at_default = sp::game_budgets(20261205, 20, 22, refusals);
    CHECK(at7 != at_default);
    CHECK(std::find(at_default.begin(), at_default.end(), g.nodes) == at_default.end());
    const Ran alone = program({"--combine", file("seed7.txt", r7.out)});
    CHECK_EQ(alone.status, 1);
    CHECK(alone.out.find("not the whole run") != std::string::npos);
    if (alone.status == 1 && std::find(at_default.begin(), at_default.end(), g.nodes) == at_default.end()) ++held;
  }
  // Every one of the 18 settings, differed in turn from the first run's (games 6..7): through the
  // program's flag where there is one (game 22 run with it; the nodes, retries and seed runs are
  // those above), by editing the setting line of that run's output where there is none; each
  // refused with the key and both values named.
  {
    const std::filesystem::path net = dir.path() / "test-net-1.fnet";
    fractal::save_net_file(net, fractal::test_net(1), fractal::kAllKindsMask, "test net 1");
    struct Differ {
      std::string key;
      std::string out;  // the output of a run whose flag differs it
    };
    const auto at22 = [&run](const std::vector<std::string>& flag) {
      std::vector<std::string> args = {"--games", "22..22"};
      args.insert(args.end(), flag.begin(), flag.end());
      const Ran v = run(args);
      CHECK_EQ(v.status, 0);
      return v.out;
    };
    const std::vector<Differ> by_flag = {
        {"commit", at22({"--commit", "x"})},
        {"net", at22({"--evalfile", net.string()})},
        {"seed", re.out},
        {"cap_turns", at22({"--cap-turns", "199"})},
        {"cap_boards", at22({"--cap-boards", "399"})},
        {"nodes", rc.out},
        {"retries", rd.out},
        {"hash", at22({"--hash", "65"})},
        {"cross_check_nodes", at22({"--cross-check-nodes", "999"})},
        {"recheck", program({"--games", "22..22", "--nodes", "20"}).out},  // the recheck on: no --no-recheck
        {"second_check", at22({"--second-check-nodes", "999"})},
        {"search", at22({"--quiescence-generator-nodes", "50000"})},
    };
    std::set<std::string> refused;
    const auto refuses = [&refused, &file](const std::string& key, const std::string& first, const std::string& a_text,
                                          const std::string& b_text) {
      const std::string second = file("key-" + key + ".txt", b_text);
      const std::string va = line_of(a_text, "setting " + key + " ").substr(9 + key.size());
      const std::string vb = line_of(b_text, "setting " + key + " ").substr(9 + key.size());
      const Ran r = program({"--combine", first, second});
      const std::string why =
          "the runs' settings differ: " + key + " is '" + va + "' in " + first + " and '" + vb + "' in " + second;
      CHECK_EQ(r.status, 2);
      CHECK(va != vb);
      CHECK(r.err.find(why) != std::string::npos);
      if (r.status == 2 && va != vb && r.err.find(why) != std::string::npos) refused.insert(key);
    };
    for (const Differ& by : by_flag) refuses(by.key, a, ra.out, by.out);
    // No flag: the setting line of the first run's output edited.
    for (const std::string key : {"jitter", "openings", "generator_budget", "detector_budget", "threads"}) {
      const std::string line = line_of(ra.out, "setting " + key + " ");
      refuses(key, a, ra.out, replaced_once(ra.out, line, line + " edited"));
    }
    // The records: compared only between runs that loaded records, so game 800's run against
    // itself with its records line edited to another loaded value.
    refuses("records", file("key-records-a.txt", r800.out), r800.out,
            replaced_once(r800.out, loaded800, "setting records 1 record games, FNV-1a 64 1 of their numbers"));
    CHECK_EQ(refused.size(), sp::setting_keys().size());
    for (const std::string& k : sp::setting_keys()) CHECK(refused.count(k) == 1);
    if (refused.size() == 18) ++held;
  }
  // Table 3's columns are the files' retries, never a flag's.
  {
    const Ran t = program({"--retries", "7", "--combine", d});
    CHECK_EQ(t.status, 1);
    CHECK(t.out.find("call-3") != std::string::npos);
    CHECK(t.out.find("call-4") == std::string::npos);
    if (t.out.find("call-4") == std::string::npos && t.out.find("call-3") != std::string::npos) ++held;
  }
  // The whole run, made here in two halves: exit 0; one game undecided: 1; one half alone: 1, not
  // the whole run. The records setting is compared only between runs that loaded records.
  {
    // Each set-up game stalemated at its set-up's start, which its record replays to (no start of the
    // sixteen is in check); each t0database start's record names none, and is not replayed.
    std::vector<sp::GameSummary> first_half;
    std::vector<sp::GameSummary> second_half;
    for (std::uint64_t g = 0; g < sp::kGames; ++g) {
      (g < 500 ? first_half : second_half).push_back(at_budget(made_at_start(g, sp::EndKind::Stalemate)));
    }
    std::vector<std::string> loaded = settings;
    loaded.back() = "setting records 464 record games, FNV-1a 64 1 of their numbers";
    const std::string h1 = file("h1.txt", made_output(settings, 0, 499, first_half));
    const std::string h2 = file("h2.txt", made_output(loaded, 500, 999, second_half));
    const Ran whole = program({"--combine", h1, h2});
    CHECK_EQ(whole.status, 0);
    CHECK(has_line(whole.out, "nm16: 1000 of 1000 games: 1000 verdicts"));
    CHECK(has_line(whole.out, "replayed 800 of 1000 games from their records"));
    CHECK(whole.out.find("the whole run; every game played ended in a verdict or at the cap") != std::string::npos);
    CHECK(has_line(whole.out, "setting records 464 record games"));
    CHECK(has_line(whole.out, "slice checksum "));
    const Ran half = program({"--combine", h1});
    CHECK_EQ(half.status, 1);
    CHECK(half.out.find("not the whole run") != std::string::npos);
    std::vector<sp::GameSummary> undecided = second_half;
    undecided.back() = at_budget(made_at_start(999, sp::EndKind::Undecided));
    const Ran u = program({"--combine", h1, file("h2u.txt", made_output(loaded, 500, 999, undecided))});
    CHECK_EQ(u.status, 1);
    CHECK(u.out.find("the whole run; NOT MET") != std::string::npos);
    std::vector<std::string> other = loaded;
    other.back() = "setting records 463 record games, FNV-1a 64 2 of their numbers";
    const std::string h3 = file("h3.txt", made_output(other, 0, 499, first_half));
    const Ran differ = program({"--combine", h3, h2});
    CHECK_EQ(differ.status, 2);
    CHECK(differ.err.find("records is '463") != std::string::npos);
    // The two that differ are named, not the file before them that loaded none.
    const Ran named = program({"--combine", h1, h2, h3});
    CHECK_EQ(named.status, 2);
    CHECK(named.err.find("numbers' in " + h2 + " and '463 record games") != std::string::npos);
    if (whole.status == 0 && half.status == 1 && u.status == 1 && differ.status == 2 && named.status == 2) ++held;
  }
  CHECK_EQ(held, 6);
  std::printf("  two ranges combined: exit 1, not the whole run; %d errors exit 2 (settings named, a game twice, a file missing, a "
              "run unfinished, a game missing twice, lines after the end, no game, a setting missing, a record against its fields "
              "seven times, a checksum line altered and given twice, game 800 with no records three ways and its records setting "
              "two ways not as a run writes it, a records setting of no form, a set-up game counting a start refused, a game's "
              "nodes not its budget four ways, one with a start refused); each of the 18 settings differed and named; table 3 by "
              "the files' retries; the whole run 0, half 1, an undecided end 1; a run of seed 7 alone 1 (%d of 6)\n",
              errors, held);
}

// ==== The cases added when the tool was made to say what happened, and to check it apart ======

namespace {

sp::GameSummary played(std::uint64_t game, const sp::Settings& st, const sp::Seams& seams = {}) {
  sp::Player p(st, setups(), seams);
  return p.play(game);
}

// The engine's searches made to find nothing: its generators and its root's detector one node each,
// the root asking once (case 11).
sp::Seams one_node_searches() {
  sp::Seams seams;
  seams.engine.search_options = [](fractal::SearchOptions& o) {
    o.generator_nodes = 1;
    o.detector_nodes = 1;
  };
  return seams;
}

sp::Settings no_retries() {
  sp::Settings st = small_settings();
  st.retries = 0;
  st.turn_finder = fractal::TurnFinderUse::Off;  // or it would find the turn that these searches are kept from
  return st;
}

// `turn` made one that is no move of the state: its first move's board of the other half-turn.
std::vector<t5d::Move> made_illegal(std::vector<t5d::Move> turn) {
  if (turn.empty()) throw std::runtime_error("made_illegal: no move");
  turn.front().from_half_turn += 1;
  return turn;
}

// A game that ended as `was` did, whatever a check outside the record said of it.
bool same_game(const sp::GameSummary& g, const sp::GameSummary& was) { return g.end == was.end && g.record == was.record; }

// `out` with every line that starts with one of `starts` left out.
std::string without_lines(const std::string& out, const std::vector<std::string>& starts) {
  std::string kept;
  std::istringstream in(out);
  for (std::string line; std::getline(in, line);) {
    if (std::none_of(starts.begin(), starts.end(), [&line](const std::string& s) { return line.starts_with(s); })) kept += line + "\n";
  }
  return kept;
}

// A run's output as a build before case 29's fields and settings wrote it.
std::string as_written_before(const std::string& out) {
  const std::string text = edited_run(out, [](std::vector<sp::GameSummary>& games) {
    for (sp::GameSummary& g : games) {
      g.forced.reset();
      g.finder.reset();
      g.root_stop.reset();
      g.second_check.reset();
      g.memory_stops.reset();
    }
  });
  return without_lines(text, {"setting second_check ", "setting search ", "second check", "memory ceiling", "search options"});
}

// A stream buffer that keeps what it is given, and how much of it had come when it was last synced.
// It takes `room` bytes and no more, and its sync number `bad_sync` (from 1) fails.
class WatchedBuffer final : public std::streambuf {
 public:
  std::string written;
  std::size_t synced = 0;
  int syncs = 0;
  std::optional<std::size_t> room;
  int bad_sync = 0;

 protected:
  int_type overflow(int_type c) override {
    if (traits_type::eq_int_type(c, traits_type::eof())) return traits_type::not_eof(c);
    if (room && written.size() >= *room) return traits_type::eof();
    written.push_back(traits_type::to_char_type(c));
    return c;
  }
  std::streamsize xsputn(const char* s, std::streamsize n) override {
    std::streamsize took = 0;
    while (took < n && !traits_type::eq_int_type(overflow(traits_type::to_int_type(s[took])), traits_type::eof())) ++took;
    return took;
  }
  int sync() override {
    if (++syncs == bad_sync) return -1;
    synced = written.size();
    return 0;
  }
};

}  // namespace

TEST(selfplay_search_counters_are_faults) {
  const Watchdog dog("selfplay_search_counters_are_faults");
  const sp::GameSummary was = played(7, small_settings());
  REQUIRE(was.end == sp::EndKind::Mate && was.fault.empty() && was.engine_turns > 6);
  struct Counter {
    std::string name;
    std::uint64_t fractal::SearchCounters::*at;
    bool fault;
  };
  using C = fractal::SearchCounters;
  const std::vector<Counter> counters = {{"generators_failed", &C::generators_failed, true},
                                         {"witnesses_rejected", &C::witnesses_rejected, true},
                                         {"hints_unmatched", &C::hints_unmatched, true},
                                         {"finder_failed", &C::finder_failed, true},
                                         {"layouts_unfit", &C::layouts_unfit, false}};
  int held = 0;
  for (const Counter& c : counters) {
    int searches = 0;
    sp::Seams seams;
    seams.end_record = [&searches, &c](std::uint64_t, fractal::EndRecord& r) {
      if (++searches == 3) r.counters.*c.at = 7;
    };
    const sp::GameSummary g = played(7, small_settings(), seams);
    const std::string want = c.fault ? "game 7 at turn 2: the search counted a failure of its own: " + c.name + " 7" : std::string();
    CHECK(same_game(g, was));
    CHECK_EQ(g.fault, want);
    CHECK_EQ(sp::exit_status({g}), c.fault ? 1 : 0);
    const std::string lines = sp::nm16_lines({g}, false);
    CHECK_EQ(lines, c.fault ? "nm16: 1 of 1000 games: 0 verdicts, 0 at the cap, 0 undecided, 1 faults: NOT MET\nfault: game 7: " + want +
                                  "; its end stands: mate\n"
                            : std::string("nm16: 1 of 1000 games: 1 verdicts, 0 at the cap, 0 undecided, 0 faults: every game played ended in "
                                          "a verdict or at the cap\n"));
    if (same_game(g, was) && g.fault == want) ++held;
  }
  CHECK_EQ(held, 5);
  // At a start that is then refused (game 23's first, a mate both checks are made to confirm).
  {
    int searches = 0;
    sp::Seams seams;
    seams.end_record = [&searches](std::uint64_t, fractal::EndRecord& r) {
      if (++searches != 1) return;
      r.kind = fractal::EndKind::Mated;
      r.turn.reset();
      r.counters.generators_failed = 1;
      r.counters.finder_failed = 2;
    };
    int checked = 0;
    seams.cross_check = [&checked](std::uint64_t, t5d::MateResult& r) {
      if (++checked != 1) return;
      r.verdict = t5d::Outcome::Checkmate;
      r.stats.stopped_by_memory = true;
    };
    int second = 0;
    seams.second_check = [&second](std::uint64_t, t5d::MateResult& r) {
      if (++second != 1) return;
      r.verdict = t5d::Outcome::Checkmate;
      r.stats.stopped_by_memory = true;
    };
    const sp::GameSummary g = played(23, small_settings(), seams);
    CHECK(g.refused[sp::kRefusedMated] >= std::uint64_t{1});
    CHECK(g.memory_stops == (sp::MemoryStops{0, 0, 2}));  // the refused start's two checks'
    CHECK(sp::end_meets_nm16(g.end));
    const int start = nth_start(23, 0, setups(), small_settings()).start_turns;
    CHECK_EQ(g.fault, "game 23 at turn " + std::to_string(start) +
                          ", its start (set-up Very Small): the search counted a failure of its own: generators_failed 1, finder_failed 2");
  }
  // Six in one game: the first three, how many more, and the last; and a fault that ends the game last.
  {
    int searches = 0;
    sp::Seams seams;
    seams.end_record = [&searches](std::uint64_t, fractal::EndRecord& r) {
      if (++searches <= 6) r.counters.hints_unmatched = static_cast<std::uint64_t>(searches);
    };
    const auto one = [](int turn) {
      return "game 7 at turn " + std::to_string(turn) + (turn == 0 ? ", its start (set-up Very Small)" : "") +
             ": the search counted a failure of its own: hints_unmatched " + std::to_string(turn + 1);
    };
    CHECK_EQ(played(7, small_settings(), seams).fault, one(0) + "; " + one(1) + "; " + one(2) + "; (2 more); " + one(5));
    searches = 0;
    int turns = 0;
    seams.engine_turn = [&turns](std::uint64_t, std::vector<t5d::Move>& turn) {
      if (++turns == 3) turn = made_illegal(turn);
    };
    const sp::GameSummary g = played(7, small_settings(), seams);
    CHECK(g.end == sp::EndKind::Fault);
    CHECK(g.fault.starts_with(one(0) + "; " + one(1) + "; " + one(2) + "; game 7 at turn 2: the engine's turn ("));
  }
  // The memory ceiling's stops: summed over the searches and the two checks, and no fault.
  {
    sp::Seams seams;
    seams.end_record = [](std::uint64_t, fractal::EndRecord& r) {
      r.counters.generators_stopped_by_memory = 1;
      r.counters.finder_stopped_by_memory = 3;
      r.counters.detector_stopped_by_memory = 2;
    };
    const auto stopped = [](std::uint64_t, t5d::MateResult& r) {
      r.verdict = t5d::Outcome::Unknown;
      r.stats.stopped_by_memory = true;
    };
    seams.cross_check = stopped;
    seams.second_check = stopped;
    const sp::GameSummary g = played(7, small_settings(), seams);
    CHECK(same_game(g, was));
    CHECK(g.fault.empty());
    CHECK(g.memory_stops == (sp::MemoryStops{4 * g.searches, 2 * g.searches, 2}));
    CHECK(was.memory_stops == sp::MemoryStops{});
    CHECK(sp::check_lines({g, was}).ends_with("memory ceiling: " + std::to_string(4 * g.searches) + " generators, " + std::to_string(2 * g.searches) +
                                              " detector calls and 2 checks of a verdict stopped by it (the lines of 2 of 2 games say)\n"));
  }
  std::printf("  game 7 with each of five counters set at its third search: %d of 5 as defined (four fault texts, layouts_unfit none), its "
              "end and record unmoved; a refused start's two; six in one game; the memory ceiling's stops counted\n",
              held);
}

TEST(selfplay_undecided_root_said) {
  const Watchdog dog("selfplay_undecided_root_said");
  int held = 0;
  // The root of Very Small's start with one-node budgets asks its detector `retries` + 1 times: at
  // retries 0 and 2 it ends undecided, the last call stopped by nodes, as its generator was.
  for (const int retries : {0, 2}) {
    sp::Settings st = small_settings();
    st.retries = retries;
    st.turn_finder = fractal::TurnFinderUse::Off;
    fractal::EndRecord last;
    sp::Seams seams = one_node_searches();
    seams.end_record = [&last](std::uint64_t, fractal::EndRecord& r) { last = r; };
    const sp::GameSummary g = played(7, st, seams);
    REQUIRE(g.end == sp::EndKind::Undecided);
    REQUIRE(g.root_stop.has_value());
    CHECK_EQ(last.counters.nodes, std::uint64_t{1});
    CHECK_EQ(last.counters.generators_stopped_by_nodes, std::uint64_t{1});
    CHECK(*g.root_stop == (sp::RootStop{fractal::BudgetStop::Nodes, static_cast<std::uint64_t>(retries) + 1, sp::GeneratorStop::Nodes}));
    if (g.root_stop->calls == last.root_detector.last_calls) ++held;
  }
  // The detector stopped by another budget (made so by the seam), and a search of more nodes than
  // its root, whose counters no longer say what stopped the root's generator.
  {
    sp::Seams seams = one_node_searches();
    seams.end_record = [](std::uint64_t, fractal::EndRecord& r) {
      r.root_detector.last_stop = fractal::BudgetStop::Memory;
      r.root_detector.last_calls = 4;
      r.counters.nodes = 2;
    };
    const sp::GameSummary g = played(7, no_retries(), seams);
    CHECK(g.root_stop == (sp::RootStop{fractal::BudgetStop::Memory, 4, sp::GeneratorStop::Unknown}));
    if (g.root_stop && g.root_stop->detector == fractal::BudgetStop::Memory) ++held;
  }
  // Any other end says nothing of it.
  CHECK(!played(7, small_settings()).root_stop.has_value());
  // The generator's stop, from counters made here.
  using C = fractal::SearchCounters;
  const std::vector<std::pair<std::uint64_t C::*, sp::GeneratorStop>> ways = {{&C::generators_stopped_by_nodes, sp::GeneratorStop::Nodes},
                                                                             {&C::generators_stopped_by_positions, sp::GeneratorStop::Positions},
                                                                             {&C::generators_stopped_by_memory, sp::GeneratorStop::Memory},
                                                                             {&C::generators_failed, sp::GeneratorStop::Failed},
                                                                             {&C::layouts_unfit, sp::GeneratorStop::Unfit}};
  int read = 0;
  for (const auto& [at, want] : ways) {
    C c;
    c.nodes = 1;
    c.*at = 1;
    CHECK(sp::root_generator_stop(c) == want);
    c.nodes = 2;
    CHECK(sp::root_generator_stop(c) == sp::GeneratorStop::Unknown);
    c.nodes = 1;
    c.*at = 0;
    CHECK(sp::root_generator_stop(c) == sp::GeneratorStop::Unknown);
    // Its word in a line of data, there and back.
    sp::GameSummary g = made_summary(8, sp::EndKind::Undecided, "x");
    g.root_stop = sp::RootStop{fractal::BudgetStop::Nodes, 5, want};
    const std::string line = sp::data_line(g);
    CHECK(line.find(std::string(" root_stop=nodes,5,") + sp::generator_stop_name(want) + " ") != std::string::npos);
    const std::optional<sp::GameSummary> back = sp::parse_data(line);
    CHECK(back && back->root_stop == g.root_stop);
    if (back && back->root_stop == g.root_stop) ++read;
  }
  CHECK_EQ(read, 5);
  const std::string line = sp::data_line(made_summary(8, sp::EndKind::Undecided, "x"));
  for (const std::string bad : {"nodes,5", "nodes,5,nodes,1", "node,5,nodes", "nodes,x,nodes", "nodes,5,node"}) {
    CHECK(throws_with([&]() { (void)sp::parse_data(replaced_once(line, " record=", " root_stop=" + bad + " record=")); }, "cannot be read"));
  }
  CHECK_EQ(held, 3);
  std::printf("  undecided roots at retries 0 and 2 and one made to stop by the memory ceiling: %d of 3 said as their end records do; "
              "%d of 5 stops of a generator read from counters and back from a line of data\n",
              held, read);
}

TEST(selfplay_forced_turns_counted) {
  const Watchdog dog("selfplay_forced_turns_counted");
  // Ten turns of game 7 with generators of one node (and the position's moves), and with no table
  // turn replayed first and no history, so that a root's generator is the one built here at the same
  // position: where it yields nothing, the root asked for one turn and had no other.
  sp::Settings st = small_settings();
  st.cap_turns = 10;
  st.retries = 0;
  const auto starve = [](fractal::SearchOptions& o) {
    o.generator_nodes = 1;
    o.hint_replay = false;
    o.history = false;
    o.killers = false;
    o.root_mate_check = false;  // a turn that it proves mates is asked of no generator
  };
  fractal::SearchOptions here;
  starve(here);
  const fractal::Net net = fractal::bootstrap_net();
  // What a game's engine turns were at such roots: how many, and how many of them the detector's
  // witness there.
  struct Starved {
    sp::GameSummary g;
    std::uint64_t none = 0;
    std::uint64_t witnesses = 0;
  };
  const auto play = [&](const sp::Settings& with, std::uint64_t detector_nodes) {
    Starved out;
    sp::Seams seams;
    seams.engine.search_options = [&starve, detector_nodes](fractal::SearchOptions& o) {
      starve(o);
      o.detector_nodes = detector_nodes;
    };
    t5d::GameState at = setups().setups[7].turn_start;
    seams.engine_turn = [&](std::uint64_t, std::vector<t5d::Move>& turn) {
      if (sp::first_turns(at, net, here, 1).empty()) {
        ++out.none;
        const t5d::MateResult mr = t5d::detect_mate(at, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(100000));
        if (mr.verdict == t5d::Outcome::Ongoing && mr.witness == turn) ++out.witnesses;
      }
      bool unchecked = false;
      if (auto e = sp::play_checked(at, turn, unchecked)) throw std::runtime_error(*e);
    };
    out.g = played(7, with, seams);
    return out;
  };
  const Starved forced = play(st, 100000);
  CHECK_EQ(forced.g.engine_turns, std::uint64_t{10});
  CHECK(forced.none > 1 && forced.none < 10);
  CHECK_EQ(forced.witnesses, forced.none);
  CHECK(forced.g.forced == forced.none);
  CHECK(forced.g.finder == std::uint64_t{0});
  CHECK_EQ(forced.g.answered_at.size(), static_cast<std::size_t>(forced.none));
  const sp::GameSummary free = played(7, st);
  CHECK_EQ(free.engine_turns, std::uint64_t{10});
  CHECK(free.forced == std::uint64_t{0});
  // The turn finder's, over the first four turns (all at such roots): asked first, the detector never
  // is; asked once the detector (one node) has stopped, the detector was asked at each root and
  // answered at none.
  int ways = 0;
  for (const fractal::TurnFinderUse use : {fractal::TurnFinderUse::BeforeDetector, fractal::TurnFinderUse::AfterDetector}) {
    sp::Settings with = st;
    with.turn_finder = use;
    with.cap_turns = 4;
    const Starved s = play(with, 1);
    const bool after = use == fractal::TurnFinderUse::AfterDetector;
    CHECK_EQ(s.g.engine_turns, std::uint64_t{4});
    CHECK_EQ(s.none, std::uint64_t{4});
    CHECK(s.g.forced == s.none);
    CHECK(s.g.finder == s.none);
    CHECK_EQ(s.g.roots_asked, after ? s.none : std::uint64_t{0});
    CHECK(s.g.answered_at.empty());
    if (s.g.forced == s.none && s.g.finder == s.none && s.g.answered_at.empty()) ++ways;
  }
  // A root the finder proved has no turn (its end record made by the seam from game 7's mate), after a
  // detector that stopped, and asked first, the detector never: the finder's, and no call of the
  // detector answered it. The same root with its detector's own answer is the detector's.
  for (const auto& [finder, detector] : std::vector<std::pair<bool, bool>>{{true, true}, {true, false}, {false, true}}) {
    sp::Seams made;
    made.end_record = [f = finder, d = detector](std::uint64_t, fractal::EndRecord& r) {
      if (r.kind != fractal::EndKind::Mated) return;
      if (f) r.counters.finder_proofs = 1;
      if (d) r.root_detector = fractal::RootDetectorRecord{1, 0, 1, true, 1, f ? fractal::BudgetStop::Nodes : fractal::BudgetStop::None};
    };
    const sp::GameSummary g = played(7, small_settings(), made);
    CHECK(g.end == sp::EndKind::Mate);
    CHECK_EQ(g.roots_asked, detector ? std::uint64_t{1} : std::uint64_t{0});
    CHECK(g.finder == (finder ? std::uint64_t{1} : std::uint64_t{0}));
    CHECK(g.answered_at == (finder ? std::vector<std::uint64_t>{} : std::vector<std::uint64_t>{1}));
    CHECK(g.forced == std::uint64_t{0});  // a verdict is no turn
    if (g.finder == (finder ? std::uint64_t{1} : std::uint64_t{0})) ++ways;
  }
  // A proof below the root is none of the root's.
  {
    sp::Seams made;
    made.end_record = [](std::uint64_t, fractal::EndRecord& r) {
      if (r.kind == fractal::EndKind::Turn) r.counters.finder_proofs = 3;
    };
    CHECK(played(7, small_settings(), made).finder == std::uint64_t{0});
  }
  CHECK_EQ(ways, 5);
  std::printf("  ten turns of game 7 with generators of one node: %llu forced, each where a generator here yields none and each the "
              "detector's witness; at the defaults %llu; the finder before and after the detector, and its proof each way: %d of 5 "
              "counted as defined\n",
              static_cast<unsigned long long>(forced.g.forced.value_or(99)), static_cast<unsigned long long>(free.forced.value_or(99)), ways);
}

TEST(selfplay_second_check) {
  const Watchdog dog("selfplay_second_check");
  // Game 7's mate and a wider one: the naive detector's own answers, equal to a call made here under the two
  // budgets; the wider one's stopped by the positions held, which 10,000 would let past. Which game ends in such a
  // mate moves with the search, so the first that does is looked for.
  std::uint64_t wide = 0;
  for (std::uint64_t game = 23; game < 800 && wide == 0; game += 8) {
    const sp::GameSummary g = played(game, small_settings());
    if (g.end != sp::EndKind::Mate || !g.second_check || g.second_check->undecided == 0) continue;
    t5d::SearchBudget more = t5d::SearchBudget::nodes(sp::Settings{}.second_check_nodes);
    more.max_stored = 10000;
    if (t5d::detect_mate(sp::replay_record(g, setups()).last, t5d::Detector::Naive, more).stats.stored > sp::kSecondCheckStored + 1) wide = game;
  }
  REQUIRE(wide != 0);
  int asked = 0;
  std::optional<sp::GameSummary> mate7;
  for (const std::uint64_t game : {std::uint64_t{7}, wide}) {
    t5d::MateResult first;
    t5d::MateResult second;
    sp::Seams seams;
    seams.cross_check = [&first](std::uint64_t, t5d::MateResult& r) { first = r; };
    seams.second_check = [&second](std::uint64_t, t5d::MateResult& r) { second = r; };
    const sp::GameSummary g = played(game, small_settings(), seams);
    REQUIRE(g.end == sp::EndKind::Mate);
    REQUIRE(g.second_check.has_value());
    CHECK(g.fault.empty());
    const t5d::GameState last = sp::replay_record(g, setups()).last;
    t5d::SearchBudget budget = t5d::SearchBudget::nodes(sp::Settings{}.second_check_nodes);
    budget.max_stored = sp::kSecondCheckStored;
    const t5d::MateResult here = t5d::detect_mate(last, t5d::Detector::Naive, budget);
    CHECK(second.verdict == here.verdict);
    CHECK_EQ(second.stats.nodes, here.stats.nodes);
    CHECK_EQ(second.stats.stored, here.stats.stored);
    // The cross-check's was the other detector's.
    const t5d::MateResult other = t5d::detect_mate(last, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(sp::Settings{}.cross_check_nodes));
    CHECK_EQ(first.stats.nodes, other.stats.nodes);
    CHECK(first.stats.nodes != second.stats.nodes);
    CHECK_EQ(g.second_check->agreed, game == 7 ? std::uint64_t{1} : std::uint64_t{0});
    if (game == wide) {
      CHECK(g.second_check->undecided >= std::uint64_t{1});
      CHECK_EQ(second.stats.stored, sp::kSecondCheckStored + 1);
      budget.max_stored = 10000;
      CHECK(t5d::detect_mate(last, t5d::Detector::Naive, budget).stats.stored > sp::kSecondCheckStored + 1);
    } else {
      CHECK_EQ(g.second_check->undecided, std::uint64_t{0});
      mate7 = g;
    }
    if (second.stats.nodes == here.stats.nodes && second.stats.stored == here.stats.stored) ++asked;
  }
  CHECK_EQ(asked, 2);
  REQUIRE(mate7.has_value());
  const std::string at_end = "game 7 at turn " + std::to_string(mate7->turns) + ": the engine said mated, and ";
  // Its node budget, and none.
  {
    sp::Settings st = small_settings();
    st.second_check_nodes = 3;
    std::uint64_t nodes = 99;
    sp::Seams seams;
    seams.second_check = [&nodes](std::uint64_t, t5d::MateResult& r) { nodes = r.stats.nodes; };
    const sp::GameSummary g = played(7, st, seams);
    CHECK(nodes <= 3);
    CHECK(same_game(g, *mate7));
    CHECK(g.second_check == (sp::SecondCheck{0, 1}));
    st.second_check_nodes = 0;
    nodes = 99;
    const sp::GameSummary off = played(7, st, seams);
    CHECK_EQ(nodes, std::uint64_t{99});  // not asked
    CHECK(same_game(off, *mate7));
    CHECK(!off.second_check.has_value());
  }
  // A contradiction: a fault text, the mate standing.
  int faults = 0;
  for (const auto& [verdict, text] : std::vector<std::pair<t5d::Outcome, std::string>>{
           {t5d::Outcome::Ongoing, "the naive detector found a legal turn ("}, {t5d::Outcome::Stalemate, "the naive detector proved stalemate"}}) {
    sp::Seams seams;
    seams.second_check = [v = verdict](std::uint64_t, t5d::MateResult& r) { r.verdict = v; };
    const sp::GameSummary g = played(7, small_settings(), seams);
    CHECK(same_game(g, *mate7));
    CHECK(g.fault.starts_with(at_end + text));
    CHECK(g.second_check == sp::SecondCheck{});
    CHECK_EQ(g.cross_check_undecided, std::uint64_t{0});
    CHECK_EQ(sp::exit_status({g}), 1);
    if (same_game(g, *mate7) && g.fault.starts_with(at_end + text)) ++faults;
    // The cross-check contradicting too: that one ends the game, and is told last.
    seams.cross_check = [](std::uint64_t, t5d::MateResult& r) { r.verdict = t5d::Outcome::Stalemate; };
    const sp::GameSummary both = played(7, small_settings(), seams);
    CHECK(both.end == sp::EndKind::Fault);
    CHECK(both.fault.starts_with(at_end + text));
    CHECK(both.fault.ends_with("; " + at_end + "the detector proved stalemate"));
  }
  CHECK_EQ(faults, 2);
  // At a start: game 23's first answer made a mate that the cross-check is made to confirm. The
  // naive detector, left alone, finds a legal turn: a fault text; the start is refused all the same.
  {
    const auto with = [](std::uint64_t nodes) {
      sp::Settings st = small_settings();
      st.second_check_nodes = nodes;
      sp::Seams seams;
      seams.end_record = [searches = 0](std::uint64_t, fractal::EndRecord& r) mutable {
        if (++searches != 1) return;
        r.kind = fractal::EndKind::Mated;
        r.turn.reset();
      };
      seams.cross_check = [checked = 0](std::uint64_t, t5d::MateResult& r) mutable {
        if (++checked == 1) r.verdict = t5d::Outcome::Checkmate;
      };
      return played(23, st, seams);
    };
    const sp::GameSummary g = with(1000000);
    CHECK(g.fault.starts_with("game 23 at its start (set-up Very Small): the engine said mated, and the naive detector found a legal turn ("));
    CHECK(g.refused[sp::kRefusedMated] >= std::uint64_t{1});
    CHECK(same_game(g, with(0)));
    CHECK_EQ(sp::exit_status({g}), 1);
  }
  std::printf("  the mates of games 7 and %llu put to the naive detector: %d of 2 answers as a call made here gives (one agreed, one stopped "
              "at %zu held); its node budget, and off; contradicting: %d of 2 fault texts, the mate standing; at a start then refused\n",
              static_cast<unsigned long long>(wide), asked, sp::kSecondCheckStored, faults);
}

TEST(selfplay_recheck_of_a_position) {
  const Watchdog dog("selfplay_recheck_of_a_position");
  const t5d::GameState& start = setups().setups[7].turn_start;
  const auto held_none = [](fractal::FoundTurn& f) { f = fractal::FoundTurn{}; };
  sp::RecheckSeams no_finder;
  no_finder.finder = held_none;
  const std::string finder_none = "; the turn finder (its four steps, 0 nodes and 0 dead ends after 0 single moves) found none";
  t5d::MoveList scratch;
  const auto found_here = [&scratch](const t5d::GameState& s) {
    t5d::SearchBudget b = t5d::SearchBudget::nodes(sp::kRecheckFinderNodes + t5d::count_moves(s, scratch));
    b.max_stored = sp::kRecheckFinderStored;
    return fractal::find_turn(s, nullptr, b, scratch);
  };
  const auto counts = [](const fractal::FoundTurn& f) {
    const std::string moves = std::to_string(f.tried) + " single moves";
    const std::string dead_ends = std::to_string(f.conflicts + f.played) + " dead ends";
    if (f.step == fractal::FinderStep::OneMove) return "after " + moves + ")";
    if (f.step == fractal::FinderStep::Clauses) return dead_ends + " after " + moves + ")";
    if (f.step == fractal::FinderStep::Timelines) return std::to_string(f.nodes) + " nodes and " + dead_ends + " after " + moves + ")";
    return std::to_string(f.nodes) + " nodes after " + moves + " and " + dead_ends + ")";
  };
  int held = 0;
  const auto is = [&held](const sp::Recheck& r, sp::RecheckAnswer answer, const std::string& text, bool fault = false) {
    CHECK(r.answer == answer);
    CHECK_EQ(r.text, text);
    CHECK_EQ(!r.fault.empty(), fault);
    if (r.answer == answer && r.text == text && !r.fault.empty() == fault) ++held;
  };
  // 1. The finder's turn, of one move; 2. the detector's, when the finder is made to find none.
  const fractal::FoundTurn one = found_here(start);
  REQUIRE(one.turn && one.step == fractal::FinderStep::OneMove);
  is(sp::recheck_position(start, 100000), sp::RecheckAnswer::TurnExists,
     "a turn exists, found by the turn finder (one move, " + counts(one) + ": " + fractal::write_turn(*one.turn));
  const t5d::MateResult mr = t5d::detect_mate(start, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(100000));
  REQUIRE(mr.verdict == t5d::Outcome::Ongoing);
  is(sp::recheck_position(start, 100000, no_finder), sp::RecheckAnswer::TurnExists,
     "a turn exists, found by the detector (" + std::to_string(mr.stats.nodes) + " nodes): " + fractal::write_turn(mr.witness) + finder_none);
  // 3 to 6. No turn: game 7's mate and game 73's stalemate, proven by the finder's generator, and by
  // the detector when the finder is made to find none.
  for (const auto& [game, check] : std::vector<std::pair<std::uint64_t, std::string>>{{7, "in check"}, {73, "not in check"}}) {
    const sp::GameSummary g = played(game, small_settings());
    REQUIRE(g.end == (game == 7 ? sp::EndKind::Mate : sp::EndKind::Stalemate));
    const t5d::GameState last = sp::replay_record(g, setups()).last;
    const fractal::FoundTurn none = found_here(last);
    REQUIRE(none.none);
    is(sp::recheck_position(last, 1000000), sp::RecheckAnswer::None,
       "none, proven, " + check + ", by the turn finder (its generator, " + counts(none));
    const t5d::MateResult proof = t5d::detect_mate(last, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(1000000));
    is(sp::recheck_position(last, 1000000, no_finder), sp::RecheckAnswer::None,
       "none, proven, " + check + ", by the detector (" + std::to_string(proof.stats.nodes) + " nodes)" + finder_none);
  }
  // 7. The detector stopped by its budget; 8. by the memory ceiling (its answer made so); the
  // finder's generator having thrown (9).
  is(sp::recheck_position(start, 1, no_finder), sp::RecheckAnswer::Stopped,
     "stopped too, by its budget of nodes: the detector (1 nodes)" + finder_none);
  {
    sp::RecheckSeams memory = no_finder;
    memory.detector = [](t5d::MateResult& r) {
      r = t5d::MateResult{};
      r.stats.stopped_by_budget = true;
      r.stats.stopped_by_memory = true;
    };
    is(sp::recheck_position(start, 100000, memory), sp::RecheckAnswer::Stopped,
       "stopped too, by the memory ceiling: the detector (0 nodes)" + finder_none);
    memory.finder = [](fractal::FoundTurn& f) {
      f = fractal::FoundTurn{};
      f.failed = true;
    };
    is(sp::recheck_position(start, 100000, memory), sp::RecheckAnswer::Stopped,
       "stopped too, by the memory ceiling: the detector (0 nodes); the turn finder (its four steps, 0 nodes and 0 dead ends after 0 single moves) threw");
  }
  // 10, 11. An illegal turn from either; 12, 13. either throwing.
  const auto refused = [](const std::vector<t5d::Move>& turn) {
    return " is illegal (move 1 (" + fractal::write_move(turn.front()) + ") is not a move of the state as it stands): " + fractal::write_turn(turn);
  };
  {
    sp::RecheckSeams bad;
    bad.finder = [](fractal::FoundTurn& f) { f.turn = made_illegal(*f.turn); };
    is(sp::recheck_position(start, 100000, bad), sp::RecheckAnswer::Failed,
       "failed: the turn found by the turn finder (one move, " + counts(one) + refused(made_illegal(*one.turn)), true);
    bad = no_finder;
    bad.detector = [](t5d::MateResult& r) { r.witness = made_illegal(r.witness); };
    is(sp::recheck_position(start, 100000, bad), sp::RecheckAnswer::Failed,
       "failed: the turn found by the detector (" + std::to_string(mr.stats.nodes) + " nodes)" + refused(made_illegal(mr.witness)) + finder_none,
       true);
    bad.detector = [](t5d::MateResult&) { throw std::bad_alloc(); };
    is(sp::recheck_position(start, 100000, bad), sp::RecheckAnswer::Failed, std::string("failed: ") + std::bad_alloc().what());
    bad.finder = [](fractal::FoundTurn&) { throw std::runtime_error("the finder threw"); };
    is(sp::recheck_position(start, 100000, bad), sp::RecheckAnswer::Failed, "failed: the finder threw");
  }
  // 14. A turn said to be its clause search's: the step and what it cost, dead ends and turns played together.
  {
    sp::RecheckSeams clauses;
    fractal::FoundTurn told;
    clauses.finder = [&told](fractal::FoundTurn& f) {
      f.step = fractal::FinderStep::Clauses;
      f.conflicts = 5;
      f.played = 2;
      told = f;
    };
    const sp::Recheck r = sp::recheck_position(start, 100000, clauses);
    is(r, sp::RecheckAnswer::TurnExists,
       "a turn exists, found by the turn finder (its clause search, 7 dead ends after " + std::to_string(told.tried) +
           " single moves): " + fractal::write_turn(*one.turn));
    CHECK(r.text.find(counts(told)) != std::string::npos);
  }
  // 15. A turn said to be of its new timelines, one after another: that step, the generator's nodes before it and the dead
  // ends of both steps that meet them.
  {
    sp::RecheckSeams timelines;
    fractal::FoundTurn told;
    timelines.finder = [&told](fractal::FoundTurn& f) {
      f.step = fractal::FinderStep::Timelines;
      f.stopped = true;
      f.nodes = 11;
      f.conflicts = 3;
      f.played = 4;
      told = f;
    };
    const sp::Recheck r = sp::recheck_position(start, 100000, timelines);
    is(r, sp::RecheckAnswer::TurnExists,
       "a turn exists, found by the turn finder (new timelines one after another, 11 nodes and 7 dead ends after " +
           std::to_string(told.tried) + " single moves): " + fractal::write_turn(*one.turn));
    CHECK(r.text.find(counts(told)) != std::string::npos);
  }
  // 16. Neither answers: a game played on the finder's turns alone (every other search of one node) to where it finds
  // none. Which games end so moves with the search's order, so the first that does is looked for. The finder's generator
  // stops past its own budget and within the position's moves on top of it, and the text names the four steps, since the
  // generator's was not the last of them.
  {
    sp::Settings st = no_retries();
    st.turn_finder = fractal::TurnFinderUse::BeforeDetector;
    sp::Seams starved;
    starved.engine.search_options = [](fractal::SearchOptions& o) {
      o.generator_nodes = 1;
      o.detector_nodes = 1;
      o.hint_replay = false;
      o.history = false;
      o.killers = false;
    };
    std::optional<t5d::GameState> end;
    fractal::FoundTurn f;
    for (std::uint64_t game = 16; game < 800 && !end; game += 4) {
      const sp::GameSummary g = played(game, st, starved);
      if (g.end != sp::EndKind::Undecided || g.engine_turns == 0) continue;
      const t5d::GameState at = sp::replay_record(g, setups()).last;
      f = found_here(at);
      if (!f.turn && !f.none && f.conflicts + f.played > 0 && f.asked > 0) {
        std::printf("  the recheck where neither answers: the end of game %llu\n", static_cast<unsigned long long>(game));
        end.emplace(at);
      }
    }
    REQUIRE(end.has_value());
    const t5d::GameState& last = *end;
    const std::uint64_t moves = t5d::count_moves(last, scratch);
    CHECK(f.nodes > sp::kRecheckFinderNodes && f.nodes <= sp::kRecheckFinderNodes + moves);
    is(sp::recheck_position(last, 1), sp::RecheckAnswer::Stopped,
       "stopped too, by its budget of nodes: the detector (1 nodes); the turn finder (its four steps, " +
           std::to_string(f.nodes) + " nodes and " + std::to_string(f.conflicts + f.played) +
           " dead ends after " + std::to_string(moves) + " single moves) found none");
  }
  CHECK_EQ(held, 16);
  // In a game: an illegal turn is a fault text and the end stands; whatever throws loses nothing.
  int games = 0;
  {
    const sp::GameSummary was = played(7, no_retries(), one_node_searches());
    REQUIRE(was.end == sp::EndKind::Undecided && was.recheck.empty());
    sp::Settings st = no_retries();
    st.recheck = true;
    st.recheck_nodes = 100000;
    sp::Seams seams = one_node_searches();
    std::uint64_t told = 0;
    seams.recheck_finder = [&told](std::uint64_t game, fractal::FoundTurn& f) {
      told = game;
      f.turn = made_illegal(*f.turn);
    };
    const sp::GameSummary bad = played(7, st, seams);
    CHECK_EQ(told, std::uint64_t{7});
    CHECK(same_game(bad, was));
    CHECK(bad.fault.starts_with("game 7 at turn 0: the recheck's turn ("));
    CHECK(bad.recheck.starts_with("failed: the turn found by the turn finder"));
    CHECK_EQ(sp::exit_status({bad}), 1);
    if (same_game(bad, was) && !bad.fault.empty()) ++games;
    seams.recheck_finder = [](std::uint64_t, fractal::FoundTurn& f) { f = fractal::FoundTurn{}; };
    seams.recheck_detector = [](std::uint64_t, t5d::MateResult&) { throw std::bad_alloc(); };
    const sp::GameSummary threw = played(7, st, seams);
    CHECK(same_game(threw, was));
    CHECK(threw.fault.empty());
    CHECK_EQ(threw.recheck, std::string("failed: ") + std::bad_alloc().what());
    if (same_game(threw, was) && threw.fault.empty()) ++games;
  }
  CHECK_EQ(games, 2);
  std::printf("  the recheck of a start, a mate and a stalemate: %d of 16 answers, each saying who answered and the nodes (the finder's and "
              "the detector's turns and proofs, two stops, a finder that threw, two illegal turns, two that threw, one that neither answers); in a game, %d of 2 left "
              "its end and record alone\n",
              held, games);
}

TEST(selfplay_exception_names_the_game) {
  const Watchdog dog("selfplay_exception_names_the_game");
  const auto thrown = [](const sp::Settings& st, const sp::Seams& seams) {
    try {
      (void)played(7, st, seams);
    } catch (const std::exception& e) {
      return std::string(e.what());
    }
    return std::string("(nothing)");
  };
  // The cross-check short of memory; an error that names another game's number; one that names this
  // game already, left as it is.
  sp::Seams memory;
  memory.cross_check = [](std::uint64_t game, t5d::MateResult&) {
    if (game == 7) throw std::bad_alloc();
  };
  int held = 0;
  const auto is = [&held](const std::string& got, const std::string& want) {
    CHECK_EQ(got, want);
    if (got == want) ++held;
  };
  is(thrown(small_settings(), memory), std::string("selfplay: game 7: ") + std::bad_alloc().what());
  sp::Seams other;
  other.cross_check = [](std::uint64_t, t5d::MateResult&) { throw std::runtime_error("something of game 71"); };
  is(thrown(small_settings(), other), "selfplay: game 7: something of game 71");
  sp::Settings full = small_settings();
  full.cap_boards = 1;
  is(thrown(full, {}), "selfplay: game 7 (set-up Very Small) is refused: at the cap");
  // The program: game 6's lines are out, the error names game 7, exit 2, no closing line.
  const Ran r = program({"--games", "6..7", "--nodes", "20", "--no-recheck"}, memory);
  CHECK_EQ(r.status, 2);
  CHECK(games_of(r.out) == std::vector<std::uint64_t>{6});
  CHECK(!has_line(r.out, "complete "));
  is(r.err, std::string("fractal-selfplay: selfplay: game 7: ") + std::bad_alloc().what() + "\n");
  CHECK_EQ(held, 4);
  std::printf("  what threw while game 7 was played: %d of 4 texts name it once; the program exits 2 with game 6's lines written\n", held);
}

TEST(selfplay_output_flushed_and_failed_writes) {
  const Watchdog dog("selfplay_output_flushed_and_failed_writes");
  // Three games, the tool's clock standing still so that every run prints the same bytes.
  const std::vector<std::string> args = {"--games", "22..24", "--nodes", "20", "--no-recheck", "--cap-boards", "20"};
  WatchedBuffer whole;
  std::ostringstream err;
  int complete = 0;
  std::uint64_t last_game = 0;
  sp::Seams seams;
  seams.clock_ms = []() { return std::int64_t{0}; };
  std::uint64_t searched = 0;  // the last game a search was made of
  seams.end_record = [&](std::uint64_t game, fractal::EndRecord&) {
    searched = game;
    if (game == last_game) return;
    last_game = game;
    // The first search of `game`: all that was written is synced, and it ends in the game before's
    // line of data, whole (before the first game: in the range line).
    CHECK_EQ(whole.synced, whole.written.size());
    const std::string out = whole.written.substr(0, whole.synced);
    REQUIRE(out.ends_with("\n"));
    const std::string line = out.substr(out.rfind('\n', out.size() - 2) + 1, out.size() - 1 - (out.rfind('\n', out.size() - 2) + 1));
    if (game == 22) {
      CHECK_EQ(line, std::string("range 22 24 all"));
      if (line == "range 22 24 all") ++complete;
    } else {
      const std::optional<sp::GameSummary> g = sp::parse_data(line);
      CHECK(g && g->game == game - 1);
      if (g && g->game == game - 1) ++complete;
    }
  };
  {
    std::ostream out(&whole);
    CHECK_EQ(sp::run_program(args, out, err, seams), 0);
  }
  CHECK_EQ(complete, 3);
  CHECK_EQ(whole.synced, whole.written.size());
  CHECK(has_line(whole.written, "complete 3 games"));
  CHECK(err.str().empty());
  // The same with a buffer that fails: full in the settings, in game 23's lines, in the tables and at
  // the last byte; or whose second sync (game 22's) or last one fails though every byte was taken. The
  // run is an error, said, and no later game is played.
  sp::Seams counting;
  counting.clock_ms = seams.clock_ms;
  counting.end_record = [&searched](std::uint64_t game, fractal::EndRecord&) { searched = game; };
  struct Way {
    std::optional<std::size_t> room;
    int bad_sync;
    std::uint64_t last;  // the last game searched
  };
  const std::string& text = whole.written;
  const std::vector<Way> ways = {{100, 0, 0},
                                 {text.find("\ngame  23") + 20, 0, 23},
                                 {text.find("\ntable 3"), 0, 24},
                                 {text.size() - 1, 0, 24},
                                 {std::nullopt, 2, 22},
                                 {std::nullopt, whole.syncs, 24}};
  int failed = 0;
  for (const Way& w : ways) {
    WatchedBuffer b;
    b.room = w.room;
    b.bad_sync = w.bad_sync;
    std::ostream out(&b);
    std::ostringstream why;
    searched = 0;
    const int status = sp::run_program(args, out, why, counting);
    CHECK_EQ(status, 2);
    CHECK_EQ(why.str(), std::string("fractal-selfplay: cannot write the output\n"));
    CHECK_EQ(searched, w.last);
    if (status == 2 && why.str() == "fractal-selfplay: cannot write the output\n" && searched == w.last) ++failed;
  }
  CHECK_EQ(failed, 6);
  // --combine and --help, the same.
  int others = 0;
  {
    const OwnDir dir("fractal-test-selfplay-output");
    const std::string file = (dir.path() / "run.txt").string();
    write_file(file, text);
    for (const std::vector<std::string>& a : {std::vector<std::string>{"--combine", file}, std::vector<std::string>{"--help"}}) {
      WatchedBuffer good;
      std::ostream out(&good);
      std::ostringstream why;
      CHECK(sp::run_program(a, out, why) != 2);
      CHECK_EQ(good.synced, good.written.size());
      WatchedBuffer full;
      full.room = good.written.size() - 1;
      std::ostream lost(&full);
      CHECK_EQ(sp::run_program(a, lost, why), 2);
      CHECK_EQ(why.str(), std::string("fractal-selfplay: cannot write the output\n"));
      if (why.str() == "fractal-selfplay: cannot write the output\n") ++others;
    }
  }
  CHECK_EQ(others, 2);
#if !defined(_WIN32)
  // Standard output or the error stream closed: its place is held, so that no file opened later has it,
  // and what is written there is lost, as an error.
  std::fflush(stdout);
  for (const int fd : {STDOUT_FILENO, STDERR_FILENO}) {
    const int kept = ::dup(fd);
    REQUIRE(kept > STDERR_FILENO);
    ::close(fd);
    sp::hold_standard_streams();
    const int next = ::open("/dev/null", O_WRONLY);
    const bool lost = ::write(fd, "x", 1) < 0;
    ::close(next);
    ::dup2(kept, fd);
    ::close(kept);
    CHECK(next > STDERR_FILENO);
    CHECK(lost);
  }
#endif
  std::printf("  games 22 to 24: %d of 3 first searches made with all before them synced; a buffer failing in six places: %d of 6 runs exit "
              "2 with a message and play no game more; --combine and --help %d of 2; a closed standard stream's place is held\n",
              complete, failed, others);
}

TEST(selfplay_nm16_lines_of_undecided_ends) {
  // Undecided ends made here, NM16's lines written by hand.
  const std::string text = "set-up Small | opening a | turns b";
  sp::GameSummary first = made_summary(536, sp::EndKind::Undecided, text);
  first.root_stop = sp::RootStop{fractal::BudgetStop::Nodes, 5, sp::GeneratorStop::Nodes};
  first.recheck = "a turn exists, found by x";
  const sp::GameSummary repeat = made_summary(632, sp::EndKind::Undecided, text);
  const sp::GameSummary other = made_summary(8, sp::EndKind::Undecided, "set-up Small | opening a | turns c");
  sp::GameSummary bad = made_summary(648, sp::EndKind::Undecided, text);
  bad.fault = "the recheck's turn (z) is illegal";
  bad.recheck = "failed: y";
  const sp::GameSummary mate = made_summary(24, sp::EndKind::Mate, "set-up Small | opening d | turns e");
  const std::string got = sp::nm16_lines({other, mate, first, repeat, bad}, false);
  const std::string want =
      "nm16: 5 of 1000 games: 1 verdicts, 0 at the cap, 3 undecided, 1 faults: NOT MET\n"
      "undecided: game 8 (game 8 nodes 20 | source set-up Small)\n"
      "undecided: game 536 (game 536 nodes 20 | source set-up Small); the root's detector stopped by nodes after 5 calls, its generator by "
      "nodes; recheck: a turn exists, found by x\n"
      "undecided: game 632 (game 632 nodes 20 | source set-up Small); the same game as 536\n"
      "fault: game 648: the recheck's turn (z) is illegal; it ended undecided (game 648 nodes 20 | source set-up Small); recheck: failed: y; "
      "the same game as 536\n";
  CHECK_EQ(got, want);
  // Three lines say undecided, as the first line counts: a game with a fault text is not among them.
  int undecided = 0;
  std::istringstream in(got);
  for (std::string line; std::getline(in, line);) {
    if (line.starts_with("undecided: game ")) ++undecided;
  }
  CHECK_EQ(undecided, 3);
  std::printf("  five games made here, two of them the same game as 536: NM16's lines as written by hand, %d undecided\n", undecided);
}

TEST(selfplay_replay_from_the_record) {
  const Watchdog dog("selfplay_replay_from_the_record");
  // One game of each kind of start (and one with an opening of several turns), its turns taken as
  // the engine gives them; its record alone must give them back.
  const sp::Sources sources = with_record(6);
  sp::Settings st = small_settings();
  st.cap_turns = 12;
  std::uint64_t record_game = 0;
  for (std::uint64_t g = sp::kSetUpGames; record_game == 0 && g < sp::kGames; ++g) {
    if (nth_start(g, 0, sources, st).start_turns == 3) record_game = g;
  }
  REQUIRE(record_game != 0);
  int same = 0;
  std::optional<sp::GameSummary> opening;
  for (const std::uint64_t game : {std::uint64_t{7}, std::uint64_t{23}, std::uint64_t{39}, record_game}) {
    std::vector<std::vector<t5d::Move>> turns;
    sp::Seams seams;
    seams.engine_turn = [&turns](std::uint64_t, std::vector<t5d::Move>& turn) { turns.push_back(turn); };
    sp::Player p(st, sources, seams);
    const sp::GameSummary g = p.play(game);
    std::uint64_t refusals = 0;
    for (const std::uint64_t n : g.refused) refusals += n;
    const sp::StartDraw start = nth_start(game, static_cast<int>(refusals), sources, st);
    t5d::GameState s = start.state;
    std::vector<int> boards = {sp::count_boards(s)};
    for (const std::vector<t5d::Move>& turn : turns) {
      for (const t5d::Move& m : turn) s.apply(m);
      s.submit(t5d::standard_check_ruling());
      boards.push_back(sp::count_boards(s));
    }
    REQUIRE(sp::can_replay(g, sources));
    const sp::Replay r = sp::replay_record(g, sources);
    CHECK(r.last == s);
    CHECK(r.turns == turns);
    CHECK(r.opening == start.opening);
    CHECK(r.boards == boards);
    CHECK_EQ(r.start_turns, start.start_turns);
    const std::optional<std::string> wrong = sp::hold_replay(g, r, st.cap_turns, st.cap_boards);
    CHECK_EQ(wrong.value_or(""), std::string());
    if (r.last == s && r.turns == turns && !wrong) ++same;
    if (game == 23) opening = g;
  }
  CHECK_EQ(same, 4);
  REQUIRE(opening.has_value());
  const sp::GameSummary& g = *opening;
  REQUIRE(g.end == sp::EndKind::Mate && g.opening_played > 0);
  const sp::Replay r = sp::replay_record(g, sources);
  // Each field of its line altered, and its end.
  using G = sp::GameSummary;
  const std::vector<std::pair<std::string, std::function<void(G&)>>> altered = {
      {"opening turns played", [](G& x) { ++x.opening_played; }},
      {"T at its start", [](G& x) { ++x.start_turns; }},
      {"engine turns 999", [](G& x) { x.engine_turns = 999; }},
      {"T at its end", [](G& x) { --x.turns; }},
      {"boards 5000", [](G& x) { x.boards = 5000; }},
      {"timelines", [](G& x) { ++x.timelines; }},
      {"turns by stack", [](G& x) { ++x.stack_turns[4]; }},
      {"turns creating a timeline by stack", [](G& x) { ++x.stack_created[0]; }},
      {"engine turns were forced", [](G& x) { x.forced = x.engine_turns + 1; }},
      {"in check", [](G& x) { x.end = sp::EndKind::Stalemate; }},
      {"its end is 'cap turns'", [](G& x) { x.end = sp::EndKind::CapTurns; }},
      {"its end is 'cap boards'", [](G& x) { x.end = sp::EndKind::CapBoards; }},
  };
  std::size_t named = 0;
  for (const auto& [what, edit] : altered) {
    G x = g;
    edit(x);
    const std::optional<std::string> wrong = sp::hold_replay(x, r, st.cap_turns, st.cap_boards);
    CHECK(wrong && wrong->find(what) != std::string::npos);
    if (wrong && wrong->find(what) != std::string::npos) ++named;
  }
  CHECK_EQ(named, altered.size());
  // The caps, on that game: T and B at its end T1 and B1. At caps just above them it holds; at T1 or
  // B1 its mate stands where the cap would have ended it; below, it goes on past a cap.
  const auto held = [&r](const G& x, int turns, int boards) { return sp::hold_replay(x, r, turns, boards).value_or(""); };
  const int t1 = g.turns;
  const int b1 = g.boards;
  G by_turns = g;
  by_turns.end = sp::EndKind::CapTurns;
  G by_boards = g;
  by_boards.end = sp::EndKind::CapBoards;
  G fault = g;
  fault.end = sp::EndKind::Fault;
  int caps = 0;
  const auto cap_is = [&caps](const std::string& got, const std::string& want) {
    CHECK(want.empty() ? got.empty() : got.find(want) != std::string::npos);
    if (want.empty() ? got.empty() : got.find(want) != std::string::npos) ++caps;
  };
  cap_is(held(g, t1 + 1, b1 + 1), "");
  cap_is(held(g, t1, b1 + 1), "it goes on past a turn start at the cap");
  cap_is(held(g, t1 + 1, b1), "it goes on past a turn start at the cap");
  cap_is(held(by_turns, t1, b1 + 1), "");
  cap_is(held(by_turns, t1, b1), "");  // both: turns first
  cap_is(held(by_boards, t1, b1), "its end is 'cap boards'");
  cap_is(held(by_boards, t1 + 1, b1), "");
  cap_is(held(by_turns, t1 - 1, b1 + 1), "it goes on past a turn start at the cap");
  cap_is(held(by_boards, t1 + 1, b1 - 1), r.boards[r.boards.size() - 2] >= b1 - 1 ? "it goes on past" : "");
  cap_is(held(fault, t1, b1), "");  // where a fault ended it, no cap was due
  {
    G at_start = made_at_start(7, sp::EndKind::CapTurns);
    cap_is(sp::hold_replay(at_start, sp::replay_record(at_start, sources), 0, 400).value_or(""), "at the cap at its start");
  }
  CHECK_EQ(caps, 11);
  // Records that are no record of the game.
  int refused = 0;
  const auto refuses = [&refused, &sources](const G& x, const std::string& why) {
    const bool so = throws_with([&]() { (void)sp::replay_record(x, sources); }, why);
    CHECK(so);
    if (so) ++refused;
  };
  const auto record = [](G x, const std::string& from, const std::string& to) {
    x.record = replaced_once(x.record, from, to);
    return x;
  };
  refuses(record(g, "set-up Very Small", "set-up Small"), "its source is 'set-up Small', and its number gives it 'set-up Very Small'");
  refuses(record(g, " | turns ", " | turn "), "its record holds no ' | turns '");
  refuses(record(g, " submit | end ", " | end "), "is not submitted");
  refuses(record(g, " | turns ", " | turns submit "), "engine turn 1 () is illegal: the turn has no move");
  refuses(record(g, " | turns ", " | turns  "), "its record is not written as a run writes");
  refuses(record(g, "game 23 nodes ", "game 23 nodes 0"), "its record is not written as a run writes");
  // Its first engine turn left out, so that the next is another side's.
  {
    const std::string first = fractal::write_turn(r.turns.front()) + " submit ";
    refuses(record(g, " | turns " + first, " | turns "), "engine turn 1: ");
  }
  // A turn of legal moves that leaves a royal piece capturable: the first such single move on the
  // way, in place of the turn the game played there and all after it.
  {
    t5d::GameState s = sp::replay_record(made_at_start(23, sp::EndKind::Undecided), sources).last;
    bool unchecked = false;
    for (const std::vector<t5d::Move>& turn : r.opening) REQUIRE(!sp::play_checked(s, turn, unchecked));
    std::optional<t5d::Move> unsafe;
    std::size_t k = 0;
    for (; k < r.turns.size() && !unsafe; ++k) {
      t5d::MoveList list;
      t5d::generate_moves(s, list);
      for (const t5d::Move& m : list) {
        t5d::GameState t = s;
        t.apply(m);
        if (!unsafe && t.obligations_met() && t.submission_status(t5d::standard_check_ruling()) == t5d::SubmitStatus::Unsafe) unsafe = m;
      }
      if (!unsafe) REQUIRE(!sp::play_checked(s, r.turns[k], unchecked));
    }
    REQUIRE(unsafe.has_value());
    std::vector<std::vector<t5d::Move>> turns(r.turns.begin(), r.turns.begin() + static_cast<std::ptrdiff_t>(k - 1));
    turns.push_back({*unsafe});
    G x = g;
    x.record = sp::record_text(23, g.nodes, "set-up Very Small", r.opening, turns, g.end);
    refuses(x, "engine turn " + std::to_string(k) + " (" + fractal::write_move(*unsafe) + ") is illegal: the turn leaves a royal piece capturable");
  }
  // A record start: its turn past the last start, another record's name, and no records loaded.
  {
    sp::Player p(st, sources);
    const G from = p.play(record_game);
    refuses(record(from, "turn 3 |", "turn 6 |"), "no turn start of the record games loaded");
    refuses(record(from, "t0db-made", "t0db-0001"), "no turn start of the record games loaded");
    CHECK(!sp::can_replay(from, setups()));
    CHECK(sp::can_replay(g, setups()));
    CHECK(throws_with([&from]() { (void)sp::replay_record(from, setups()); }, "none is loaded"));
  }
  CHECK_EQ(refused, 10);
  std::printf("  games 7, 23, 39 and %llu (a t0database start) replayed from their records: %d of 4 to the state and turns the engine "
              "played; %zu of %zu altered fields named; the caps' rules %d of 11; %d of 10 records of no such game refused\n",
              static_cast<unsigned long long>(record_game), same, named, altered.size(), caps, refused);
}

TEST(selfplay_program_combine_replays) {
  const Watchdog dog("selfplay_program_combine_replays");
  const OwnDir dir("fractal-test-selfplay-replays");
  const auto file = [&dir](const std::string& name, const std::string& text) {
    const std::filesystem::path p = dir.path() / name;
    write_file(p, text);
    return p.string();
  };
  const Ran ra = program({"--games", "6..7", "--nodes", "20", "--no-recheck"});
  REQUIRE_EQ(ra.status, 0);
  {
    const Ran c = program({"--combine", file("a.txt", ra.out)});
    CHECK_EQ(c.status, 1);
    CHECK_EQ(line_of(c.out, "replayed "), std::string("replayed 2 of 2 games from their records, every turn legal and every field a replay shows "
                                                      "as written"));
  }
  // Game 7's line altered, the file's checksum lines recomputed: each refused by name.
  int refused = 0;
  int number = 0;
  const auto refuses = [&](const std::string& out, const std::function<void(sp::GameSummary&)>& edit, const std::string& why) {
    const Ran r = program({"--combine", file("bad" + std::to_string(++number) + ".txt", edited_run(out, [&edit](std::vector<sp::GameSummary>& g) {
                                               edit(g.back());
                                             }))});
    CHECK_EQ(r.status, 2);
    CHECK(r.err.find(why) != std::string::npos);
    CHECK(r.out.empty());
    if (r.status == 2 && r.err.find(why) != std::string::npos) ++refused;
  };
  using G = sp::GameSummary;
  refuses(ra.out, [](G& g) { g.engine_turns = 999; }, "game 7: its line of data says engine turns 999, and its record replays to ");
  refuses(ra.out, [](G& g) { g.turns = 777; }, "game 7: its line of data says T at its end 777");
  refuses(ra.out, [](G& g) { g.boards = 5000; }, "game 7: its line of data says boards 5000");
  refuses(ra.out, [](G& g) { g.timelines = 900; }, "game 7: its line of data says timelines 900");
  refuses(ra.out, [](G& g) { g.stack_created[0] += 50; }, "game 7: its line of data says turns creating a timeline by stack");
  const std::string is7 = ", and its number makes it set-up start and set-up 7";
  refuses(ra.out, [](G& g) { g.kind = sp::SourceKind::Record; }, "game 7 is given as t0database and set-up 7" + is7);
  refuses(ra.out, [](G& g) { g.setup = 3; }, "game 7 is given as set-up start and set-up 3" + is7);
  refuses(ra.out, [](G& g) { g.record = replaced_once(g.record, " submit | end ", " submit submit | end "); }, "is illegal: the turn has no move");
  refuses(ra.out,
          [](G& g) {
            g.end = sp::EndKind::CapTurns;
            g.record = replaced_once(g.record, "| end mate", "| end cap turns");
          },
          "game 7: its end is 'cap turns', and its record ends at T ");
  // A run at a cap, and its setting's line altered: the caps are the file's own.
  const Ran capped = program({"--games", "7..7", "--nodes", "20", "--no-recheck", "--cap-turns", "4"});
  REQUIRE_EQ(capped.status, 0);
  CHECK_EQ(program({"--combine", file("capped.txt", capped.out)}).status, 1);
  for (const auto& [cap, why] :
       std::vector<std::pair<std::string, std::string>>{{"5", "game 7: its end is 'cap turns'"}, {"3", "game 7: it goes on past"}}) {
    const Ran r = program({"--combine", file("cap" + cap + ".txt", replaced_once(capped.out, "setting cap_turns 4", "setting cap_turns " + cap))});
    CHECK_EQ(r.status, 2);
    CHECK(r.err.find(why) != std::string::npos);
    if (r.status == 2 && r.err.find(why) != std::string::npos) ++refused;
  }
  // t0database starts: counted apart without --records, replayed with them (and then held), and
  // refused when the records given are others than the run's.
  const std::vector<std::string> records = {"--records", made_records(), "--split", split_file(), "--variants", variants_file()};
  std::vector<std::string> args = {"--games", "799..801", "--nodes", "20", "--no-recheck", "--cap-turns", "9", "--cap-boards", "60"};
  args.insert(args.end(), records.begin(), records.end());
  const Ran rt = program(args);
  REQUIRE_EQ(rt.status, 0);
  const std::string t = file("t.txt", rt.out);
  const Ran without = program({"--combine", t});
  CHECK_EQ(without.status, 1);
  CHECK(line_of(without.out, "replayed ").starts_with("replayed 1 of 3 games from their records"));
  CHECK(line_of(without.out, "replayed ").ends_with("; 2 not replayed: t0database starts, which need --records DIR before --combine"));
  const auto with_records = [&records](const std::string& f, const std::string& where) {
    std::vector<std::string> a = records;
    a[1] = where;
    a.insert(a.end(), {"--combine", f});
    return program(a);
  };
  const Ran with = with_records(t, made_records());
  CHECK_EQ(with.status, 1);
  CHECK(line_of(with.out, "replayed ").starts_with("replayed 3 of 3 games from their records, every turn legal"));
  {
    const std::string bad = file("t801.txt", edited_run(rt.out, [](std::vector<sp::GameSummary>& g) { ++g.back().timelines; }));
    CHECK_EQ(program({"--combine", bad}).status, 1);  // not replayed: the file's own account
    const Ran r = with_records(bad, made_records());
    CHECK_EQ(r.status, 2);
    CHECK(r.err.find("game 801: its line of data says timelines ") != std::string::npos);
    if (r.status == 2) ++refused;
    // Ten of the records alone: another load.
    const OwnDir few("fractal-test-selfplay-few");
    const std::vector<int> numbers = record_numbers_by_hand();
    for (std::size_t i = 0; i < 10; ++i) {
      char name[32];
      std::snprintf(name, sizeof name, "t0db-%04d.5dpgn", numbers.at(i));
      std::filesystem::copy_file(std::filesystem::path(made_records()) / name, few.path() / name);
    }
    const Ran o = with_records(t, few.path().string());
    CHECK_EQ(o.status, 2);
    CHECK(o.err.find("and --records gives '10 record games, FNV-1a 64 ") != std::string::npos);
    if (o.status == 2) ++refused;
  }
  CHECK_EQ(refused, 13);
  std::printf("  --combine replays its files' records: 2 of 2 as written; %d of 13 altered files refused by the game and what differs (nine "
              "fields and texts, two caps, a t0database start's, other records); 1 of 3 replayed without --records, 3 of 3 with\n",
              refused);
}

TEST(selfplay_older_files_read) {
  const Watchdog dog("selfplay_older_files_read");
  // Game 6's line as a build before the new fields wrote it (60 nodes): read, nothing said of what
  // it does not hold, written back exactly, and its record replays to its fields.
  const std::string line =
      "data game=6 kind=0 setup=6 nodes=60 opening=0,0,0 engine_turns=7 turns=0,7 boards=9 timelines=2 end=2 depths=2,2,1,1,1,2,1,1 "
      "searches=8 roots=0,0 answered=- refused=0,0,0 stack_turns=7,0,0,0,0 stack_created=1,0,0,0,0 cross_check_undecided=0 unchecked=0 ms=42 "
      "recheck=#0: fault=#0: record=game 6 nodes 60 | source set-up Very Small - Open | opening  | turns (0T1)b1b4 submit (0T1)c4b4 submit "
      "(0T2)c1a3 submit (0T2)b4b2 submit (0T3)a3b2 submit (0T3)a4b2 submit (0T4)d1(0T2)d2 submit | end mate";
  const std::optional<sp::GameSummary> old = sp::parse_data(line);
  REQUIRE(old.has_value());
  CHECK(!old->forced && !old->finder && !old->root_stop && !old->second_check && !old->memory_stops);
  CHECK_EQ(sp::data_line(*old), line);
  CHECK_EQ(sp::hold_replay(*old, sp::replay_record(*old, setups()), 200, 400).value_or(""), std::string());
  // One of the 23 fields left out is still an error, whatever new ones are there.
  CHECK(throws_with([&line]() { (void)sp::parse_data(replaced_once(replaced_once(line, " unchecked=0", ""), " record=", " forced=0 record=")); },
                    "fields missing"));
  // A file of such lines and without the two settings: combined alone, and with a new one.
  const OwnDir dir("fractal-test-selfplay-older");
  const auto file = [&dir](const std::string& name, const std::string& text) {
    const std::filesystem::path p = dir.path() / name;
    write_file(p, text);
    return p.string();
  };
  const Ran ra = program({"--games", "6..7", "--nodes", "20", "--no-recheck"});
  const Ran rb = program({"--games", "22..23", "--nodes", "20", "--no-recheck"});
  REQUIRE(ra.status == 0 && rb.status == 0);
  const std::string before = as_written_before(ra.out);
  CHECK(before.find("forced=") == std::string::npos && before.find("setting search") == std::string::npos);
  const std::string a = file("a.txt", before);
  const std::string b = file("b.txt", rb.out);
  int held = 0;
  {
    const Ran c = program({"--combine", a});
    CHECK_EQ(c.status, 1);
    CHECK(has_line(c.out, "nm16: 2 of 1000 games: 2 verdicts"));
    CHECK(has_line(c.out, "replayed 2 of 2 games"));
    CHECK(table_row(c.out, 5, "all") == (std::vector<std::string>{"0", "-", "-", "-", "-", "-", "-", "-", "-", "-", "-"}));
    CHECK_EQ(line_of(c.out, "settings not compared"), std::string("settings not compared between every file: second_check (held by 0 of 1), search "
                                                                  "(held by 0 of 1), as a file written before a setting was does not hold it"));
    CHECK(!has_line(c.out, "setting search"));
    if (c.status == 1) ++held;
  }
  for (const std::vector<std::string>& order : {std::vector<std::string>{a, b}, std::vector<std::string>{b, a}}) {
    const Ran c = program({"--combine", order[0], order[1]});
    CHECK_EQ(c.status, 1);
    CHECK_EQ(line_of(c.out, "settings not compared"), std::string("settings not compared between every file: second_check (held by 1 of 2), search "
                                                                  "(held by 1 of 2), as a file written before a setting was does not hold it"));
    CHECK_EQ(line_of(c.out, "setting search "), line_of(rb.out, "setting search "));  // the one that holds it
    CHECK(has_line(c.out, "second check: 2 verdicts agreed by the naive detector, 0 left undecided (the lines of 2 of 4 games say)"));
    if (c.status == 1) ++held;
  }
  // Two files that hold them: the settings compared, and no line about it.
  {
    const Ran c = program({"--combine", file("c.txt", ra.out), b});
    CHECK_EQ(c.status, 1);
    CHECK(!has_line(c.out, "settings not compared"));
    if (c.status == 1) ++held;
  }
  // A new file between two old ones does not hide that it differs from another new one.
  {
    const Ran other = program({"--games", "39..39", "--nodes", "20", "--no-recheck", "--turn-finder", "before"});
    REQUIRE_EQ(other.status, 0);
    const std::string d = file("d.txt", other.out);
    const Ran c = program({"--combine", b, a, d});
    CHECK_EQ(c.status, 2);
    CHECK(c.err.find("the runs' settings differ: search is '") != std::string::npos);
    CHECK(c.err.find("' in " + b + " and '") != std::string::npos);
    if (c.status == 2) ++held;
  }
  CHECK_EQ(held, 5);
  std::printf("  a line of 23 fields read, written back exactly and replayed; a file without the new settings combined alone, before and after "
              "a new one, and two new ones held to each other past it (%d of 5)\n",
              held);
}

TEST(selfplay_search_settings) {
  const Watchdog dog("selfplay_search_settings");
  using Use = fractal::TurnFinderUse;
  // The settings reach the engine; the defaults are the engine's own.
  {
    fractal::Engine e;
    REQUIRE(!e.set_option("Hash", "64"));
    sp::Settings st = small_settings();
    st.retries = e.root_detector_retries();
    const sp::Player plain(st, setups());
    CHECK_EQ(sp::search_options_text(plain.engine().search_options()), sp::search_options_text(e.search_options()));
    st.turn_finder = Use::AfterDetector;
    st.quiescence_generator_nodes = 4321;
    const sp::Player set(st, setups());
    CHECK(set.engine().search_options().turn_finder == Use::AfterDetector);
    CHECK_EQ(set.engine().search_options().quiescence_generator_nodes, std::uint64_t{4321});
  }
  // Game 7 undecided at its first root: played on once the finder may be asked.
  int rescued = 0;
  for (const Use use : {Use::Off, Use::AfterDetector, Use::BeforeDetector}) {
    sp::Settings st = no_retries();
    st.cap_turns = 2;
    st.turn_finder = use;
    const sp::GameSummary g = played(7, st, one_node_searches());
    CHECK(g.end == (use == Use::Off ? sp::EndKind::Undecided : sp::EndKind::CapTurns));
    CHECK(g.fault.empty());
    if (g.end == sp::EndKind::CapTurns) ++rescued;
  }
  CHECK_EQ(rescued, 2);
  // The flags: the setting's line and the header's; the defaults given leave every line as it was.
  const std::vector<std::string> small = {"--games", "7..7", "--nodes", "20", "--no-recheck"};
  const auto with = [&small](std::vector<std::string> more) {
    more.insert(more.begin(), small.begin(), small.end());
    sp::Seams still;
    still.clock_ms = []() { return std::int64_t{0}; };
    return program(more, still);
  };
  const Ran plain = with({});
  REQUIRE_EQ(plain.status, 0);
  CHECK_EQ(with({"--turn-finder", "after", "--quiescence-generator-nodes", "0", "--second-check-nodes", "1000000"}).out, plain.out);
  CHECK(line_of(plain.out, "setting search ").find(" turn_finder=after turn_finder_nodes=10000 turn_finder_conflicts=2000 quiescence_generator_nodes=0 ") != std::string::npos);
  CHECK_EQ(line_of(plain.out, "setting second_check "), std::string("setting second_check 1000000 nodes and 5000 positions"));
  const Ran set = with({"--turn-finder", "before", "--quiescence-generator-nodes", "77", "--second-check-nodes", "0"});
  CHECK_EQ(set.status, 0);
  CHECK(line_of(set.out, "setting search ").find(" turn_finder=before turn_finder_nodes=10000 turn_finder_conflicts=2000 quiescence_generator_nodes=77 ") != std::string::npos);
  CHECK(has_line(set.out, "search options   turn finder before, quiescence generator nodes 77"));
  CHECK_EQ(line_of(set.out, "setting second_check "), std::string("setting second_check off"));
  CHECK(has_line(set.out, "second check     none"));
  const Ran bad = with({"--turn-finder", "both"});
  CHECK_EQ(bad.status, 2);
  CHECK(bad.err.find("--turn-finder wants off, after or before, not 'both'") != std::string::npos);
  // The setting's text: `name=value` words, each name once; each option changed moves its own word
  // and no other; what shapes no play moves nothing.
  using O = fractal::SearchOptions;
  const auto words = [](const O& o) {
    std::vector<std::string> out;
    std::istringstream in(sp::search_options_text(o));
    for (std::string w; in >> w;) out.push_back(w);
    return out;
  };
  const std::vector<std::string> base = words(O{});
  std::set<std::string> names;
  for (const std::string& w : base) {
    CHECK(w.find('=') != std::string::npos);
    names.insert(w.substr(0, w.find('=')));
  }
  CHECK_EQ(names.size(), base.size());
  const std::vector<std::pair<std::string, std::function<void(O&)>>> options = {
      {"generator_nodes", [](O& o) { ++o.generator_nodes; }},
      {"generator_stored", [](O& o) { ++o.generator_stored; }},
      {"detector_nodes", [](O& o) { ++o.detector_nodes; }},
      {"detector_stored", [](O& o) { ++o.detector_stored; }},
      {"root_detector_retries", [](O& o) { --o.root_detector_retries; }},
      {"turn_finder", [](O& o) { o.turn_finder = Use::BeforeDetector; }},
      {"turn_finder_nodes", [](O& o) { ++o.turn_finder_nodes; }},
      {"turn_finder_conflicts", [](O& o) { ++o.turn_finder_conflicts; }},
      {"quiescence_generator_nodes", [](O& o) { ++o.quiescence_generator_nodes; }},
      {"candidate_limit", [](O& o) { o.candidate_limit = false; }},
      {"relation_scope", [](O& o) { o.evaluator.scope = fractal::RelationScope::AttacksAlone; }},
      {"table_entries", [](O& o) { ++o.table_entries; }},
      {"hint_replay", [](O& o) { o.hint_replay = false; }},
      {"aspiration_delta", [](O& o) { ++o.aspiration_delta; }},
      {"aspiration_depth", [](O& o) { ++o.aspiration_depth; }},
      {"aspiration_widenings", [](O& o) { ++o.aspiration_widenings; }},
      {"deepen", [](O& o) { o.deepen = false; }},
      {"pvs", [](O& o) { o.pvs = false; }},
      {"quiescence_turns", [](O& o) { ++o.quiescence_turns; }},
      {"quiescence_captures", [](O& o) { ++o.quiescence_captures; }},
      {"quiescence_evasions", [](O& o) { ++o.quiescence_evasions; }},
      {"exchange_test", [](O& o) { o.exchange_test = false; }},
      {"branches_last_root", [](O& o) { o.branches_last_root = false; }},
      {"branches_last_below", [](O& o) { o.branches_last_below = false; }},
      {"neutral_landing", [](O& o) { o.neutral_landing = false; }},
      {"neutral_optional", [](O& o) { o.neutral_optional = false; }},
      {"root_mate_check", [](O& o) { o.root_mate_check = false; }},
      {"root_mate_nodes", [](O& o) { ++o.root_mate_nodes; }},
      {"root_mate_stored", [](O& o) { ++o.root_mate_stored; }},
      {"root_mate_total", [](O& o) { ++o.root_mate_total; }},
      {"history", [](O& o) { o.history = false; }},
      {"killers", [](O& o) { o.killers = false; }},
      {"reverse_futility", [](O& o) { o.reverse_futility = false; }},
      {"null_move", [](O& o) { o.null_move = false; }},
      {"iir", [](O& o) { o.iir = false; }},
      {"late_move_caps", [](O& o) { o.late_move_caps = false; }},
      {"lmr", [](O& o) { o.lmr = false; }},
      {"rank_pruning", [](O& o) { o.rank_pruning = false; }},
      {"history_max", [](O& o) { ++o.history_max; }},
      {"killer_moves", [](O& o) { ++o.killer_moves; }},
      {"rfp_depth", [](O& o) { ++o.rfp_depth; }},
      {"rfp_margin", [](O& o) { ++o.rfp_margin; }},
      {"null_min_depth", [](O& o) { ++o.null_min_depth; }},
      {"null_base", [](O& o) { ++o.null_base; }},
      {"null_divisor", [](O& o) { ++o.null_divisor; }},
      {"null_min_pieces", [](O& o) { ++o.null_min_pieces; }},
      {"iir_min_depth", [](O& o) { ++o.iir_min_depth; }},
      {"late_move_cap", [](O& o) { ++o.late_move_cap[3]; }},
      {"late_move_cap_pv_factor", [](O& o) { ++o.late_move_cap_pv_factor; }},
      {"rank_after", [](O& o) { ++o.rank_after; }},
      {"rank_base", [](O& o) { ++o.rank_base; }},
      {"rank_min_moves", [](O& o) { ++o.rank_min_moves; }},
      {"lmr_min_depth", [](O& o) { ++o.lmr_min_depth; }},
      {"lmr_after", [](O& o) { ++o.lmr_after; }},
      {"lmr_deep_depth", [](O& o) { ++o.lmr_deep_depth; }},
      {"lmr_deep_after", [](O& o) { ++o.lmr_deep_after; }},
      {"lmr_r", [](O& o) { ++o.lmr_r; }},
      {"lmr_deep_r", [](O& o) { ++o.lmr_deep_r; }},
      {"lmr_pv_less", [](O& o) { ++o.lmr_pv_less; }},
  };
  std::size_t moved = 0;
  for (const auto& [name, change] : options) {
    O o;
    change(o);
    const std::vector<std::string> now = words(o);
    REQUIRE_EQ(now.size(), base.size());
    std::vector<std::string> differ;
    for (std::size_t i = 0; i < base.size(); ++i) {
      if (now[i] != base[i]) differ.push_back(now[i].substr(0, now[i].find('=')));
    }
    CHECK(differ == std::vector<std::string>{name});
    if (differ == std::vector<std::string>{name}) ++moved;
  }
  CHECK_EQ(moved, options.size());
  CHECK_EQ(options.size(), base.size());
  {
    O o;
    o.eval_cache = 1;
    o.node_limit = 5;
    o.new_generation = false;
    o.evaluator.counting = !o.evaluator.counting;
    CHECK(words(o) == base);
  }
  std::printf("  the finder and the quiescence budget reach the engine; game 7, undecided at its start, played on with the finder after and "
              "before the detector (%d of 2); the flags and their settings; %zu of %zu options of the search each move their own word\n",
              rescued, moved, options.size());
}

// ==== The cases added when the tool was made to run the 1,000 games by itself ==================

namespace {

// The tool's clock standing still, so that every run prints the same bytes.
sp::Seams still() {
  sp::Seams seams;
  seams.clock_ms = []() { return std::int64_t{0}; };
  return seams;
}

std::vector<std::string> lines_in(const std::string& text) {
  std::vector<std::string> lines;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) lines.push_back(line);
  return lines;
}

std::string read_file(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::ostringstream s;
  s << f.rdbuf();
  return s.str();
}

std::vector<std::string> plus(std::vector<std::string> a, const std::vector<std::string>& b) {
  a.insert(a.end(), b.begin(), b.end());
  return a;
}

// Ten of made_records() alone, which load in a moment, as the program's arguments; copied into `dir`.
std::vector<std::string> few_records(const std::filesystem::path& dir) {
  const std::vector<int> numbers = record_numbers_by_hand();
  for (std::size_t i = 0; i < 10; ++i) {
    char name[32];
    std::snprintf(name, sizeof name, "t0db-%04d.5dpgn", numbers.at(i));
    std::filesystem::copy_file(std::filesystem::path(made_records()) / name, dir / name);
  }
  return {"--records", dir.string(), "--split", split_file(), "--variants", variants_file()};
}

// What several threads may only do one at a time: how often one was let in while another was inside.
class Alone {
 public:
  std::atomic<int> overlaps{0};
  std::atomic<int> entered{0};
  void visit() {
    if (inside_.fetch_add(1) != 0) overlaps.fetch_add(1);
    entered.fetch_add(1);
    std::this_thread::yield();
    inside_.fetch_sub(1);
  }

 private:
  std::atomic<int> inside_{0};
};

// A stream's buffer whose every use is a visit.
class VisitedBuffer final : public std::stringbuf {
 public:
  explicit VisitedBuffer(Alone& alone) : alone_(alone) {}

 protected:
  int_type overflow(int_type c) override {
    alone_.visit();
    return std::stringbuf::overflow(c);
  }
  std::streamsize xsputn(const char* s, std::streamsize n) override {
    alone_.visit();
    return std::stringbuf::xsputn(s, n);
  }
  int sync() override {
    alone_.visit();
    return 0;
  }

 private:
  Alone& alone_;
};

}  // namespace

TEST(selfplay_lists_of_games) {
  const Watchdog dog("selfplay_lists_of_games");
  // A list's games, its words and its range line: written back by its stretches of consecutive games.
  struct Given {
    std::string text;
    std::vector<std::uint64_t> games;
    std::string words;
    std::string line;
  };
  int read = 0;
  for (const Given& g : std::vector<Given>{{"6..7,22..23,40", {6, 7, 22, 23, 40}, "6..7,22..23,40", "range list 6..7,22..23,40"},
                                           {"40", {40}, "40..40", "range 40 40 all"},
                                           {"3..5", {3, 4, 5}, "3..5", "range 3 5 all"},
                                           {"3,4..5", {3, 4, 5}, "3..5", "range 3 5 all"},
                                           {"0,1,3..3,5,6", {0, 1, 3, 5, 6}, "0..1,3,5..6", "range list 0..1,3,5..6"},
                                           {"998,999", {998, 999}, "998..999", "range 998 999 all"}}) {
    const sp::GameRange r = sp::game_list(g.text);
    CHECK(r.games == g.games);
    CHECK_EQ(r.words, g.words);
    CHECK_EQ(r.line, g.line);
    if (r.games == g.games && r.words == g.words && r.line == g.line) ++read;
  }
  CHECK_EQ(read, 6);
  int refused = 0;
  // Arrays of literals, here and below: a vector of pairs of strings built in the loop's head is refused by
  // g++ 16.2 on Windows (a false free-nonheap-object under -Werror).
  struct Refused {
    const char* text;
    const char* why;
  };
  const Refused lists[] = {
      {"", "a whole number from 0 to 999, not ''"},
      {"6,", "not ''"},
      {",6", "not ''"},
      {"6,,7", "not ''"},
      {"6..", "not ''"},
      {"6...8", "not '.8'"},
      {"6 ,7", "not '6 '"},
      {"999..1000", "not '1000'"},
      {"1000", "not '1000'"},
      {"5..3", "A must not be above B in A..B, as in '5..3'"},
      {"7,6", "'6' after game 7: the games must be in ascending order, "
               "each once"},
      {"6..8,8", "'8' after game 8"},
      {"6..8,7..9", "'7..9' after game 8"},
      {"6,6", "'6' after game 6"}};
  for (const auto& [text, why] : lists) {
    const std::string list = text;
    const bool so = throws_with([&list]() { (void)sp::game_list(list); }, why);
    CHECK(so);
    CHECK_EQ(program({"--games", text}).status, 2);
    if (so) ++refused;
  }
  CHECK_EQ(refused, 14);
  // A run of a list: its games alone, its range line, and its output combined, with the games it
  // leaves out from another run.
  const std::vector<std::string> small = {"--nodes", "20", "--no-recheck"};
  const Ran list = program(plus({"--games", "6,22..23"}, small), still());
  CHECK_EQ(list.status, 0);
  CHECK(games_of(list.out) == (std::vector<std::uint64_t>{6, 22, 23}));
  CHECK(has_line(list.out, "range list 6,22..23"));
  CHECK(has_line(list.out, "games            6,22..23 (3 games)"));
  CHECK(has_line(list.out, "complete 3 games"));
  const OwnDir dir("fractal-test-selfplay-lists");
  const auto file = [&dir](const std::string& name, const std::string& text) {
    write_file(dir.path() / name, text);
    return (dir.path() / name).string();
  };
  const std::string a = file("list.txt", list.out);
  int combined = 0;
  {
    const Ran seven = program(plus({"--games", "7"}, small), still());
    CHECK(has_line(seven.out, "range 7 7 all"));
    const Ran c = program({"--combine", file("seven.txt", seven.out), a});
    CHECK_EQ(c.status, 1);
    CHECK(has_line(c.out, "file " + a + ": 3 games, 6,22..23"));
    CHECK(has_line(c.out, "nm16: 4 of 1000 games: 4 verdicts"));
    if (has_line(c.out, "nm16: 4 of 1000 games: 4 verdicts")) ++combined;
  }
  // Its range line altered: another list, one that cannot be read, one a run does not write.
  const Refused lines[] = {
      {"range list 6,22..24", "its range names 4 games, its closing line 3"},
      {"range list 6,22,24", "game 23 where its range has game 24"},
      {"range list 6,22..", "a range line that cannot be read: 'range list 6,22..'"},
      {"range list 6,22,23", "a range line not written as a run writes it: 'range list 6,22,23', for 'range list 6,22..23'"},
      {"range list 6..23", "a range line not written as a run writes it: 'range list 6..23', for 'range 6 23 all'"},
      {"range list 6,22..23\nrange list 6,22..23", "two range lines"},
      {"range list 6,22..23\nrange 6 23 all", "two range lines"},
      {"range 6 23 all\nrange list 6,22..23", "two range lines"},
  };
  for (const auto& [line, why] : lines) {
    const Ran c = program({"--combine", file("altered.txt", replaced_once(list.out, "range list 6,22..23", line))});
    CHECK_EQ(c.status, 2);
    CHECK(c.err.find(why) != std::string::npos);
    if (c.status == 2 && c.err.find(why) != std::string::npos) ++combined;
  }
  CHECK_EQ(combined, 9);
  // A flag given twice is refused, every one that --help names; the files after --combine and
  // --recheck hold no flag.
  const std::vector<std::vector<std::string>> flags = {{"--games", "6"},
                                                       {"--slice"},
                                                       {"--jobs", "1"},
                                                       {"--journal", (dir.path() / "never").string()},
                                                       {"--progress"},
                                                       {"--records", "x"},
                                                       {"--split", "x"},
                                                       {"--variants", "x"},
                                                       {"--seed", "1"},
                                                       {"--nodes", "20"},
                                                       {"--cap-turns", "9"},
                                                       {"--cap-boards", "9"},
                                                       {"--retries", "0"},
                                                       {"--hash", "64"},
                                                       {"--evalfile", "x"},
                                                       {"--cross-check-nodes", "9"},
                                                       {"--recheck-nodes", "9"},
                                                       {"--no-recheck"},
                                                       {"--second-check-nodes", "9"},
                                                       {"--turn-finder", "off"},
                                                       {"--quiescence-generator-nodes", "9"},
                                                       {"--commit", "x"},
                                                       {"--machine", "x"}};
  std::set<std::string> named;
  for (const std::string& line : lines_in(program({"--help"}).out)) {
    if (line.starts_with("  --")) named.insert(line.substr(2, line.find(' ', 2) - 2));
  }
  for (const std::vector<std::string>& flag : flags) {
    const Ran twice = program(plus(plus(flag, {"--machine", "x"}), flag));
    const std::string why = "fractal-selfplay: " + flag[0] + " is given twice\n";
    CHECK_EQ(twice.status, 2);
    CHECK_EQ(twice.err, why);
    CHECK(twice.out.empty());
    if (twice.err == why) named.erase(flag[0]);
  }
  CHECK(!std::filesystem::exists(dir.path() / "never"));
  CHECK(named == (std::set<std::string>{"--combine", "--recheck"}));
  for (const std::string mode : {"--combine", "--recheck"}) {
    const Ran r = program({mode, a, "--games", "6"});
    CHECK_EQ(r.err, "fractal-selfplay: " + mode + ": every argument after it is a file; put --games before it\n");
    if (r.status == 2) named.erase(mode);
  }
  // A flag that would do nothing there is refused with --combine and --recheck.
  for (const std::string flag : {"--jobs", "--journal", "--progress"}) {
    const std::vector<std::string> with = flag == "--progress" ? std::vector<std::string>{flag} : std::vector<std::string>{flag, "1"};
    const Ran r = program(plus(with, {"--combine", a}));
    CHECK_EQ(r.err, "fractal-selfplay: " + flag + " does not go with --combine, which plays nothing\n");
  }
  for (const std::string flag : {"--nodes", "--seed", "--journal", "--cap-boards"}) {
    const Ran r = program({flag, "64", "--recheck", a});
    CHECK_EQ(r.err, "fractal-selfplay: " + flag + " does not go with --recheck, whose files say what was played\n");
  }
  CHECK(named.empty());
  // A text of two lines, which would be read back as other lines, is no commit and no machine.
  for (const std::string flag : {"--commit", "--machine"}) {
    for (const std::string text : {"58fb3b7\nsetting nodes 5", "58fb3b7\r"}) {
      const Ran r = program({"--games", "6", flag, text});
      CHECK_EQ(r.status, 2);
      CHECK_EQ(r.err, "fractal-selfplay: " + flag + " wants one line of text\n");
    }
  }
  std::printf("  %d lists read and written back, %d refused; a run of 6,22..23 combined with one of 7, and its range line altered 8 ways (%d "
              "of 9); each of %zu flags given twice refused\n",
              read, refused, combined, flags.size());
}

TEST(selfplay_jobs) {
  const Watchdog dog("selfplay_jobs");
  // Games of three set-ups and a t0database start, on one thread and on three: the same bytes; every
  // use of the seams, the streams and the journal alone; three threads at play.
  const OwnDir records("fractal-test-selfplay-jobs-records");
  const std::vector<std::string> args =
      plus({"--games", "6..7,22..23,39,800", "--nodes", "20", "--no-recheck", "--cap-turns", "24"}, few_records(records.path()));
  const Ran one = program(args, still());
  REQUIRE_EQ(one.status, 0);
  CHECK(one.err.empty());
  CHECK(games_of(one.out) == (std::vector<std::uint64_t>{6, 7, 22, 23, 39, 800}));
  CHECK_EQ(program(plus(args, {"--jobs", "1"}), still()).out, one.out);
  const OwnDir dir("fractal-test-selfplay-jobs");
  int same = 0;
  std::size_t threads = 0;
  int entered = 0;
  // Three threads take the first three games unless one of them is held up while the others play
  // everything, so it is tried again until they do.
  for (int i = 0; i < 50 && (i < 2 || threads < 3); ++i) {
    Alone alone;
    std::set<std::thread::id> ids;  // guarded by the run's lock
    sp::Seams seams;
    const auto visit = [&alone]() { alone.visit(); };
    seams.clock_ms = [visit]() {
      visit();
      return std::int64_t{0};
    };
    seams.engine.on_thread = [visit](int) { visit(); };
    seams.engine.on_thread_end = [visit](int) { visit(); };
    seams.engine.search_options = [visit](fractal::SearchOptions&) { visit(); };
    seams.engine_turn = [visit](std::uint64_t, std::vector<t5d::Move>&) { visit(); };
    seams.submission = [visit](std::uint64_t, bool&) { visit(); };
    seams.cross_check = [visit](std::uint64_t, t5d::MateResult&) { visit(); };
    seams.second_check = [visit](std::uint64_t, t5d::MateResult&) { visit(); };
    seams.journal = [visit](std::uint64_t, std::ostream&) { visit(); };
    seams.end_record = [visit, &ids](std::uint64_t, fractal::EndRecord&) {
      visit();
      ids.insert(std::this_thread::get_id());
    };
    VisitedBuffer to_out(alone);
    VisitedBuffer to_err(alone);
    std::ostream out(&to_out);
    std::ostream err(&to_err);
    const std::string journal = (dir.path() / ("j" + std::to_string(i))).string();
    const int status = sp::run_program(plus(args, {"--jobs", "3", "--progress", "--journal", journal}), out, err, seams);
    CHECK_EQ(status, 0);
    CHECK_EQ(to_out.str(), one.out);
    CHECK_EQ(alone.overlaps.load(), 0);
    CHECK(ids.size() <= 3);
    if (status == 0 && to_out.str() == one.out && alone.overlaps.load() == 0) ++same;
    threads = std::max(threads, ids.size());
    entered = alone.entered.load();
  }
  CHECK(same >= 2);
  CHECK_EQ(threads, std::size_t{3});
  // More threads than games.
  CHECK_EQ(program(plus({"--games", "22", "--nodes", "20", "--no-recheck"}, {"--jobs", "8"}), still()).out,
           program({"--games", "22", "--nodes", "20", "--no-recheck"}, still()).out);
  for (const std::string bad : {"0", "257", "x"}) {
    const Ran r = program({"--jobs", bad});
    CHECK_EQ(r.err, "fractal-selfplay: --jobs wants a whole number from 1 to 256, not '" + bad + "'\n");
  }
  // The order the games are given out in, by the lines of progress: of four games on two threads the
  // third and the fourth start after one and after two have ended. Without a journal in game order; with
  // one, the set-ups of more pieces first (Small, Very Small twice, Very Small - Open).
  const auto ends_before = [](const std::string& err, const std::string& start) {
    int ends = 0;
    for (const std::string& line : lines_in(err)) {
      if (line.starts_with("progress: " + start)) return ends;
      if (line.find(" ends: ") != std::string::npos) ++ends;
    }
    return -1;
  };
  const std::vector<std::string> four = {"--games",      "6..8,23", "--nodes", "20", "--no-recheck",
                                         "--cap-boards", "20",      "--jobs",  "2",  "--progress"};
  const Ran in_order = program(four, still());
  REQUIRE_EQ(in_order.status, 0);
  CHECK(ends_before(in_order.err, "game 8 starts") >= 1);
  CHECK(ends_before(in_order.err, "game 23 starts") >= 2);
  const Ran large_first = program(plus(four, {"--journal", (dir.path() / "order").string()}), still());
  REQUIRE_EQ(large_first.status, 0);
  CHECK_EQ(large_first.out, in_order.out);
  CHECK(ends_before(large_first.err, "game 23 starts") >= 1);
  CHECK(ends_before(large_first.err, "game 6 starts") >= 2);
  std::printf("  games 6, 7, 22, 23, 39 and 800 on three threads, %d runs: the bytes of the run on one; %d uses of the seams and streams in the "
              "last, never two at once; %zu threads played; the third and fourth of four games given out as defined\n",
              same, entered, threads);
}

TEST(selfplay_jobs_and_what_throws) {
  const Watchdog dog("selfplay_jobs_and_what_throws");
  const std::vector<std::string> args = {"--games",      "6..7,22..23,38..39,54..55", "--nodes", "20", "--no-recheck",
                                         "--cap-boards", "20",                        "--jobs",  "2"};
  const Ran whole = program(args, still());
  REQUIRE_EQ(whole.status, 0);
  // Game 22's check throws: exit 2 with it named, games 6 and 7 (given out before it) played to their
  // ends and written, no closing line.
  int stopped = 0;
  bool few = false;
  for (int i = 0; i < 50 && (i < 2 || !few); ++i) {
    std::set<std::uint64_t> searched;
    sp::Seams seams = still();
    seams.end_record = [&searched](std::uint64_t game, fractal::EndRecord&) {
      searched.insert(game);
      if (game == 22) throw std::runtime_error("made to fail");
    };
    const Ran r = program(args, seams);
    CHECK_EQ(r.status, 2);
    CHECK_EQ(r.err, std::string("fractal-selfplay: selfplay: game 22: made to fail\n"));
    CHECK(games_of(r.out) == (std::vector<std::uint64_t>{6, 7}));
    CHECK(whole.out.starts_with(r.out));
    CHECK(!has_line(r.out, "complete "));
    if (r.status == 2 && games_of(r.out).size() == 2) ++stopped;
    // The other thread stops at its next game (a thread held up between the throw and its being noted
    // may let one more go out, so once is enough).
    few = searched.size() <= 4;
  }
  CHECK(stopped >= 2);
  CHECK(few);
  // With a journal: every game begun but game 22 is played to its end and kept there.
  const OwnDir dir("fractal-test-selfplay-throws");
  {
    std::set<std::uint64_t> searched;
    sp::Seams seams = still();
    seams.end_record = [&searched](std::uint64_t game, fractal::EndRecord&) {
      if (game == 22) throw std::runtime_error("made to fail");
      searched.insert(game);
    };
    const std::string journal = (dir.path() / "kept").string();
    CHECK_EQ(program(plus(args, {"--journal", journal}), seams).status, 2);
    const std::vector<std::uint64_t> kept = games_of(read_file(journal));
    CHECK(!kept.empty() && std::set<std::uint64_t>(kept.begin(), kept.end()) == searched && kept.size() == searched.size());
  }
  // Two that throw, both named, in the order they did; the same reason twice said once.
  int both = 0;
  for (int i = 0; i < 50 && both == 0; ++i) {
    sp::Seams seams = still();
    seams.end_record = [](std::uint64_t game, fractal::EndRecord&) {
      if (game < 8) throw std::runtime_error("made to fail");
    };
    const Ran r = program(args, seams);
    CHECK_EQ(r.status, 2);
    CHECK(games_of(r.out).empty());
    const std::string six = "selfplay: game 6: made to fail";
    const std::string seven = "selfplay: game 7: made to fail";
    if (r.err == "fractal-selfplay: " + six + "; and " + seven + "\n" || r.err == "fractal-selfplay: " + seven + "; and " + six + "\n") {
      ++both;
    } else {
      CHECK(r.err == "fractal-selfplay: " + six + "\n" || r.err == "fractal-selfplay: " + seven + "\n");
    }
  }
  CHECK_EQ(both, 1);
  // What is no std::exception, and an output that fails, on two threads as on one.
  {
    sp::Seams seams = still();
    seams.end_record = [](std::uint64_t, fractal::EndRecord&) { throw 7; };
    const std::string no_exception = "something that is no exception of the standard library was thrown\n";
    CHECK_EQ(program({"--games", "22", "--nodes", "20", "--no-recheck"}, seams).err, "fractal-selfplay: selfplay: game 22: " + no_exception);
    sp::Seams outside = still();  // of the game, where the thread alone can catch it
    outside.journal = [](std::uint64_t, std::ostream&) { throw 7; };
    const Ran r = program(plus(args, {"--journal", (dir.path() / "outside").string()}), outside);
    CHECK_EQ(r.status, 2);
    CHECK(r.err.ends_with("\nfractal-selfplay: " + no_exception));
    WatchedBuffer b;
    b.room = whole.out.find("\ngame   7") + 20;
    std::ostream out(&b);
    std::ostringstream err;
    CHECK_EQ(sp::run_program(args, out, err, still()), 2);
    CHECK_EQ(err.str(), std::string("fractal-selfplay: cannot write the output\n"));
  }
  std::printf("  game 22 of eight throws on two threads: %d runs exit 2, name it, and write games 6 and 7 alone; two games that throw are both "
              "named; an output that fails is said once\n",
              stopped);
}

TEST(selfplay_journal) {
  const Watchdog dog("selfplay_journal");
  const OwnDir dir("fractal-test-selfplay-journal");
  const std::string path = (dir.path() / "run.journal").string();
  const std::vector<std::string> args = {"--games", "6,22..23", "--nodes", "20", "--no-recheck"};
  const std::vector<std::string> with = plus(args, {"--journal", path});
  const Ran plain = program(args, still());
  REQUIRE_EQ(plain.status, 0);
  // A run that is not stopped: the journal is its settings, then its lines of data; each on the disk
  // before the next game's first search and before the output has it.
  std::string journal;
  int on_disk = 0;
  {
    WatchedBuffer output;
    std::set<std::uint64_t> searched;
    sp::Seams seams = still();
    std::string want;
    for (const std::string& line : setting_lines_of(plain.out)) want += line + "\n";
    seams.end_record = [&](std::uint64_t game, fractal::EndRecord&) {
      if (!searched.insert(game).second) return;
      if (game != 6) want += line_of(plain.out, "data game=" + std::to_string(game == 22 ? 6 : 22) + " ") + "\n";
      if (read_file(path) == want) ++on_disk;
    };
    int first = 0;
    seams.journal = [&](std::uint64_t game, std::ostream&) {
      if (output.written.find("data game=" + std::to_string(game) + " ") == std::string::npos) ++first;
    };
    std::ostream out(&output);
    std::ostringstream err;
    CHECK_EQ(sp::run_program(with, out, err, seams), 0);
    CHECK_EQ(output.written, plain.out);
    CHECK_EQ(err.str(), "fractal-selfplay: the journal " + path + " holds 0 of the run's 3 games\n");
    CHECK_EQ(first, 3);
    CHECK_EQ(on_disk, 3);
    journal = read_file(path);
    CHECK_EQ(journal, want + line_of(plain.out, "data game=23 ") + "\n");
  }
  // Cut at every kind of place, and gone on with: the same bytes, only the games it lacks played, and
  // the journal at the end what it was.
  const std::size_t games_at = journal.find("data game=6 ");
  const std::size_t second = journal.find("data game=22 ");
  const std::size_t third = journal.find("data game=23 ");
  const std::size_t settings = sp::setting_keys().size();
  REQUIRE(games_at != std::string::npos && second != std::string::npos && third != std::string::npos && settings > 0);
  struct Cut {
    std::size_t at;
    int held;  // the games left in it
    bool torn;  // a line of data cut
  };
  const std::vector<Cut> cuts = {{0, 0, false},                                    // before the first line
                                 {journal.find("setting nodes ") + 14, 0, false},  // in a setting
                                 {journal.find("setting nodes "), 0, false},       // after one
                                 {games_at - 1, 0, false},                         // the last setting whole but for its newline
                                 {games_at, 0, false},                             // before the first game
                                 {games_at + 3, 0, true},                          // in its line
                                 {second - 1, 0, true},                            // its line whole but for the newline
                                 {second, 1, false},                               // after it
                                 {third - 30, 1, true},                            // in the second game's
                                 {journal.size() - 1, 2, true},
                                 {journal.size(), 3, false}};
  std::size_t resumed = 0;
  const auto resumes = [&](const std::string& text, int held, std::size_t torn, const std::vector<std::string>& more) {
    write_file(path, text);
    std::set<std::uint64_t> searched;
    sp::Seams seams = still();
    seams.end_record = [&searched](std::uint64_t game, fractal::EndRecord&) { searched.insert(game); };
    const Ran r = program(plus(with, more), seams);
    CHECK_EQ(r.status, 0);
    CHECK_EQ(r.out, plain.out);
    CHECK_EQ(searched.size() + static_cast<std::size_t>(held), std::size_t{3});
    std::string said = "fractal-selfplay: the journal " + path + " holds " + std::to_string(held) + " of the run's 3 games";
    if (torn > 0) said += "; its last line, cut after " + std::to_string(torn) + " bytes, is dropped";
    CHECK_EQ(r.err, said + "\n");
    return r.status == 0 && r.out == plain.out && r.err == said + "\n" && searched.size() + static_cast<std::size_t>(held) == 3;
  };
  for (const Cut& c : cuts) {
    const std::string text = journal.substr(0, c.at);
    const std::size_t torn = c.torn ? c.at - (text.rfind('\n') + 1) : 0;
    const bool so = resumes(text, c.held, torn, {});
    CHECK_EQ(read_file(path), journal);
    if (so && read_file(path) == journal) ++resumed;
  }
  CHECK_EQ(resumed, cuts.size());
  // On three threads, the games of the journal in any order: the last game alone in it.
  CHECK(resumes(journal.substr(0, games_at) + journal.substr(third), 1, 0, {"--jobs", "3"}));
  {
    std::vector<std::string> was = lines_in(journal);
    std::vector<std::string> now = lines_in(read_file(path));
    std::sort(was.begin(), was.end());
    std::sort(now.begin(), now.end());
    CHECK(was == now);
  }
  // Stopped by an error in game 22: games 6 and 23's lines are kept, whichever was first, and the run
  // goes on from there.
  std::filesystem::remove(path);
  {
    sp::Seams seams = still();
    seams.end_record = [](std::uint64_t game, fractal::EndRecord&) {
      if (game == 22) throw std::runtime_error("made to fail");
    };
    const Ran r = program(with, seams);
    CHECK_EQ(r.status, 2);
    CHECK_EQ(read_file(path), journal.substr(0, second));
    CHECK(resumes(read_file(path), 1, 0, {}));
  }
  // Two runs at once on one journal, the second begun and ended while the first plays game 6: neither
  // writes over the other's lines, and what they leave is refused, each game being there twice.
  std::filesystem::remove(path);
  {
    std::string left;
    sp::Seams seams = still();
    seams.end_record = [&](std::uint64_t, fractal::EndRecord&) {
      if (!left.empty()) return;
      CHECK_EQ(program(with, still()).out, plain.out);
      left = read_file(path);
    };
    CHECK_EQ(program(with, seams).out, plain.out);
    CHECK_EQ(left, journal);
    CHECK_EQ(read_file(path), journal + journal.substr(games_at));
    const Ran r = program(with, still());
    CHECK_EQ(r.status, 2);
    CHECK(r.err.find("not a run's journal: game 6 appears twice") != std::string::npos);
  }
  // A journal that cannot be written: at the start, and at game 22's line, which the output then does
  // not have either.
  int unwritten = 0;
  {
    const std::string nowhere = (dir.path() / "none" / "run.journal").string();
    const Ran r = program(plus(args, {"--journal", nowhere}), still());
    CHECK_EQ(r.status, 2);
    CHECK_EQ(r.err, "fractal-selfplay: cannot write the journal " + nowhere + "\n");
    CHECK(r.out.empty());
    if (r.status == 2) ++unwritten;
    const Ran d = program(plus(args, {"--journal", dir.path().string()}), still());
    CHECK_EQ(d.err, "fractal-selfplay: the journal " + dir.path().string() + " is not a file\n");
    if (d.status == 2) ++unwritten;
    std::filesystem::remove(path);
    sp::Seams seams = still();
    seams.journal = [](std::uint64_t game, std::ostream& s) {
      if (game == 22) s.setstate(std::ios::badbit);
    };
    const Ran f = program(with, seams);
    CHECK_EQ(f.status, 2);
    CHECK(f.err.ends_with("fractal-selfplay: cannot write the journal " + path + "\n"));
    CHECK(games_of(f.out) == std::vector<std::uint64_t>{6});
    if (f.status == 2 && games_of(f.out).size() == 1) ++unwritten;
  }
  // A buffer in place of a file's own that takes 100 bytes and then fails.
  struct ShortOf : std::streambuf {
    std::streambuf* file = nullptr;
    std::streamsize room = 100;
    std::streamsize xsputn(const char* s, std::streamsize n) override {
      const std::streamsize put = file->sputn(s, std::min(n, room));
      room -= put;
      return put;
    }
    int_type overflow(int_type) override { return traits_type::eof(); }
    int sync() override { return file->pubsync(); }
  };
  // A line of which only the start could be written is taken back out, and the games other threads are
  // still playing go in: here the first to end. Given again, the run plays what
  // the journal lacks. (The line is offered to ShortOf; and on Linux to the file under a limit on its size, as a disk that
  // is full for a while.)
  const auto cut_short = [&](const std::function<void(std::ostream&, bool)>& fail, const std::function<void()>& after) {
    std::size_t kept = 0;
    // The first game to end fails, and no game is given out after it. All three are given out unless one ends
    // before the last thread has begun, so this is tried until the others were still being played.
    for (int attempt = 0; attempt < 20 && kept == 0; ++attempt) {
      std::filesystem::remove(path);
      std::set<std::uint64_t> played;
      sp::Seams seams = still();
      seams.end_record = [&played](std::uint64_t game, fractal::EndRecord&) { played.insert(game); };
      bool failed = false;
      seams.journal = [&](std::uint64_t, std::ostream& s) {
        fail(s, !failed);
        failed = true;
      };
      const Ran f = program(plus({"--jobs", "3"}, with), seams);
      after();
      CHECK_EQ(f.status, 2);
      CHECK(f.err.ends_with("fractal-selfplay: cannot write the journal " + path + "\n"));
      const std::string left = read_file(path);
      CHECK(left.starts_with(journal.substr(0, games_at)));
      CHECK(left.ends_with("\n"));
      kept = games_of(left).size();
      CHECK_EQ(kept + 1, played.size());
      CHECK_EQ(program(with, still()).out, plain.out);
    }
    CHECK(kept > 0);
    if (kept > 0) ++unwritten;
  };
  {
    ShortOf short_of;
    cut_short(
        [&short_of](std::ostream& s, bool now) {
          if (now) {
            short_of.room = 100;
            short_of.file = s.rdbuf(&short_of);
          } else if (s.rdbuf() == &short_of) {
            s.rdbuf(short_of.file);
          }
        },
        [] {});
  }
#if defined(__linux__)
  {
    // The limit and the signal's handler are put back whatever is thrown.
    struct Limit {
      rlimit was{};
      bool read = getrlimit(RLIMIT_FSIZE, &was) == 0;
      void (*handler)(int) = std::signal(SIGXFSZ, SIG_IGN);
      Limit() = default;
      Limit(const Limit&) = delete;
      Limit& operator=(const Limit&) = delete;
      ~Limit() {
        lift();
        std::signal(SIGXFSZ, handler);
      }
      bool lift() const { return !read || setrlimit(RLIMIT_FSIZE, &was) == 0; }
    } limit;
    REQUIRE(limit.read);
    cut_short(
        [&](std::ostream&, bool now) {
          if (!now) {
            CHECK(limit.lift());
            return;
          }
          rlimit r = limit.was;
          r.rlim_cur = static_cast<rlim_t>(std::filesystem::file_size(path) + 100);
          CHECK(setrlimit(RLIMIT_FSIZE, &r) == 0);
        },
        [&] { CHECK(limit.lift()); });
  }
  {
    // Where it cannot be taken back (here the journal was moved away and a directory stands in its place),
    // no later game's line joins it.
    const std::string moved = path + ".moved";
    std::size_t games = 0;
    for (int attempt = 0; attempt < 20 && games < 2; ++attempt) {
      std::filesystem::remove(path);
      ShortOf short_of;
      std::set<std::uint64_t> played;
      sp::Seams seams = still();
      seams.end_record = [&played](std::uint64_t game, fractal::EndRecord&) { played.insert(game); };
      bool failed = false;
      seams.journal = [&](std::uint64_t, std::ostream& s) {
        if (!failed) {
          std::filesystem::rename(path, moved);
          std::filesystem::create_directory(path);
          short_of.file = s.rdbuf(&short_of);
          failed = true;
        } else if (s.rdbuf() == &short_of) {
          s.rdbuf(short_of.file);
        }
      };
      CHECK_EQ(program(plus({"--jobs", "3"}, with), seams).status, 2);
      games = played.size();
      CHECK_EQ(read_file(moved).size(), games_at + 100);
      std::filesystem::remove(path);
      std::filesystem::rename(moved, path);
      CHECK_EQ(program(with, still()).out, plain.out);
    }
    CHECK(games >= 2);
    if (games >= 2) ++unwritten;
  }
  CHECK_EQ(unwritten, 6);
#else
  CHECK_EQ(unwritten, 4);
#endif
  // One of which less, or more, was read than its size (here a file of Linux's own, whose size is said
  // to be 0): an error, for what was not read would be cut off.
  if (std::filesystem::exists("/proc/version")) {
    const Ran r = program(plus(args, {"--journal", "/proc/version"}), still());
    CHECK_EQ(r.status, 2);
    CHECK_EQ(r.err, std::string("fractal-selfplay: cannot read the whole of the journal /proc/version\n"));
  }
  // Refused, the file left as it was and nothing played or printed.
  const std::string line6 = line_of(journal, "data game=6 ") + "\n";
  const std::string line22 = line_of(journal, "data game=22 ") + "\n";
  const std::string line23 = line_of(journal, "data game=23 ") + "\n";
  const std::string head = journal.substr(0, games_at);
  struct Bad {
    std::string text;
    std::vector<std::string> args;
    std::string why;
  };
  const auto other = [&](const std::string& flag, const std::string& value) {
    std::vector<std::string> a = {"--games", "6,22..23", "--no-recheck", "--journal", path, flag, value};
    if (flag != "--nodes") a = plus(a, {"--nodes", "20"});
    return a;
  };
  const std::string seven = line_of(program({"--games", "7", "--nodes", "20", "--no-recheck"}, still()).out, "data game=7 ") + "\n";
  const std::vector<Bad> bad = {
      {journal, other("--nodes", "21"), "a journal of other settings: nodes is '20' there and '21' in this run"},
      {journal, other("--commit", "x"), "a journal of other settings: commit is '(not given)' there and 'x' in this run"},
      {head, other("--cap-turns", "9"), "a journal of other settings: cap_turns is '200' there and '9' in this run"},
      {journal.substr(0, 100), other("--commit", "x"), "a journal of other settings: commit is '(not given)' there and 'x' in this run"},
      {journal + line6, with, "not a run's journal: game 6 appears twice"},
      {head + seven, with, "a journal with game 7, which is not among this run's games, 6,22..23"},
      {head + line6 + "nonsense\n" + line22, with, "a line that is neither a setting nor a game's line of data: 'nonsense'"},
      {head + line6 + "nonsense\n", with, "a line that is neither a setting nor a game's line of data: 'nonsense'"},
      {head + line6.substr(0, 60) + "\n" + line22, with, "a line of data cannot be read: data game=6 "},
      {head + line6 + "\n" + line22, with, "a line that is neither a setting nor a game's line of data: ''"},
      {head + line6 + head, with, "a setting after a game: 'setting commit"},
      {head + "setting nodes 20\n" + line6, with, "the setting 'nodes' twice"},
      {head + "setting pace 20\n" + line6, with, "an unknown setting 'pace'"},
      {replaced_once(head, "setting seed 20261205\n", "") + line6, with, "no setting 'seed'"},
      {replaced_once(head, line_of(head, "setting search ") + "\n", "") + line6, with, "a journal with no setting 'search', which this run has"},
      {head + replaced_once(line6, " boards=", " boards=1"), with, "game 6: its line of data says boards 1"},
      {head + replaced_once(line6, " setup=6", " setup=5"), with, "game 6 is given as set-up start and set-up 5"},
      {head + replaced_once(replaced_once(line6, " nodes=20", " nodes=21"), "record=game 6 nodes 20", "record=game 6 nodes 21"), with,
       "game 6 was searched at 21 nodes"},
      {head + replaced_once(line6, " ms=", " ms=0"), with, "game 6's line is not written as a run writes it"},
      {head + replaced_once(line6, "| end mate", "| end undecided"), with, "its record disagrees with its line of data"},
      {"my notes", with, "not a run's journal: it ends in 'my notes'"},
      {"my notes\n", with, "a line that is neither a setting nor a game's line of data: 'my notes'"},
      {journal.substr(0, journal.find("setting seed ")) + "my notes", with, "not a run's journal: it ends in 'my notes'"},
      {plain.out, with, "a line that is neither a setting nor a game's line of data: 'fractal-selfplay: NM16's"},
  };
  std::size_t refused = 0;
  for (const Bad& b : bad) {
    write_file(path, b.text);
    bool searched = false;
    sp::Seams seams = still();
    seams.end_record = [&searched](std::uint64_t, fractal::EndRecord&) { searched = true; };
    const Ran r = program(b.args, seams);
    CHECK_EQ(r.status, 2);
    CHECK(r.err.starts_with("fractal-selfplay: " + path + ": "));
    CHECK(r.err.find(b.why) != std::string::npos);
    CHECK(r.out.empty() && !searched);
    CHECK_EQ(read_file(path), b.text);
    if (r.status == 2 && r.err.find(b.why) != std::string::npos && !searched && read_file(path) == b.text) ++refused;
  }
  CHECK_EQ(refused, bad.size());
  std::printf("  a journal of games 6, 22 and 23: on the disk as each game ends (%d of 3), cut at %zu places and gone on with to the same bytes "
              "(%zu), from one game on three threads too; %d that cannot be written, a line's start taken back out among them; %zu of %zu that are not the run's refused, the file "
              "left alone\n",
              on_disk, cuts.size(), resumed, unwritten, refused, bad.size());
}

TEST(selfplay_progress) {
  const Watchdog dog("selfplay_progress");
  // The lines of progress of game 7 (from the start) and of game 23 (after its opening) against the
  // games' own lines of data, the clock at 1.5 s after the first read of each game.
  const std::vector<std::string> args = {"--games", "7,23", "--nodes", "20", "--no-recheck"};
  const Ran without = program(args, still());
  REQUIRE_EQ(without.status, 0);
  CHECK(without.err.empty());
  const Ran with = program(plus(args, {"--progress"}), still());
  CHECK_EQ(with.status, 0);
  CHECK_EQ(with.out, without.out);
  const auto lines_of_game = [](const std::string& err, std::uint64_t game) {
    std::vector<std::string> mine;
    for (const std::string& line : lines_in(err)) {
      const std::string name = "progress: game " + std::to_string(game);
      if (line.starts_with(name) && (line[name.size()] == ' ' || line[name.size()] == ':' || line[name.size()] == '\'')) mine.push_back(line);
    }
    return mine;
  };
  int games = 0;
  std::size_t all = 0;
  for (const std::uint64_t game : {std::uint64_t{7}, std::uint64_t{23}}) {
    const sp::GameSummary g = *sp::parse_data(line_of(without.out, "data game=" + std::to_string(game) + " "));
    REQUIRE(g.end == sp::EndKind::Mate);
    const std::string name = "progress: game " + std::to_string(game);
    const sp::Replay r = sp::replay_record(g, setups());
    // Each turn's timelines, from the record's turns played again here.
    t5d::GameState s = sp::replay_record(made_at_start(game, sp::EndKind::Undecided), setups()).last;
    const auto play = [&s](const std::vector<t5d::Move>& turn) {
      for (const t5d::Move& m : turn) s.apply(m);
      s.submit(t5d::standard_check_ruling());
    };
    for (const std::vector<t5d::Move>& turn : r.opening) play(turn);
    const auto where = [&s](int turns) {
      return "T " + std::to_string(turns) + ", boards " + std::to_string(sp::count_boards(s)) + ", timelines " +
             std::to_string(sp::count_timelines(s));
    };
    std::vector<std::string> want = {name + " starts: set-up Very Small, N " + std::to_string(g.nodes) + ", " + where(g.start_turns) + ", 0.000 s"};
    int turns = g.start_turns;
    for (const std::vector<t5d::Move>& turn : r.turns) {
      play(turn);
      want.push_back(name + ": " + where(++turns) + ", 0.000 s");
    }
    want.push_back(name + " at T " + std::to_string(turns) + ": the cross-check begins, 0.000 s");
    want.push_back(name + " at T " + std::to_string(turns) + ": the second check begins, 0.000 s");
    want.push_back(name + " ends: mate, 0.000 s");
    CHECK(lines_of_game(with.err, game) == want);
    if (lines_of_game(with.err, game) == want) ++games;
    all += want.size();
  }
  CHECK_EQ(games, 2);
  CHECK_EQ(lines_in(with.err).size(), all);
  // Flushed line by line, the seconds since the start was drawn: a clock that moves on 1,500 ms at each
  // read, on an error stream that says what had reached it at each search.
  {
    WatchedBuffer b;
    std::ostream err(&b);
    std::ostringstream out;
    sp::Seams seams;
    std::int64_t now = 1000000;
    seams.clock_ms = [&now]() { return now += 1500; };
    int whole = 0;
    int searches = 0;
    seams.end_record = [&](std::uint64_t, fractal::EndRecord&) {
      ++searches;
      if (b.synced == b.written.size() && b.written.ends_with(" s\n")) ++whole;
    };
    CHECK_EQ(sp::run_program(plus(args, {"--progress"}), out, err, seams), 0);
    CHECK_EQ(whole, searches);
    CHECK_EQ(b.synced, b.written.size());
    const std::vector<std::string> seven = lines_of_game(b.written, 7);
    REQUIRE(seven.size() > 2);
    CHECK(seven[0].ends_with(", 1.500 s"));
    CHECK(seven[1].ends_with(", 3.000 s"));
  }
  // Without --progress no clock is read for it: twice a game and twice a run.
  {
    int reads = 0;
    sp::Seams seams;
    seams.clock_ms = [&reads]() {
      ++reads;
      return std::int64_t{0};
    };
    CHECK_EQ(program(args, seams).out, without.out);
    CHECK_EQ(reads, 6);
  }
  // An undecided end's recheck, and none without it; a start refused, and the one drawn after it; no
  // second check when it is off.
  int others = 0;
  {
    sp::Seams seams = one_node_searches();
    seams.clock_ms = []() { return std::int64_t{0}; };
    const std::vector<std::string> seventh = {"--games", "7", "--nodes", "20", "--retries", "0", "--turn-finder", "off", "--progress"};
    const Ran u = program(plus(seventh, {"--recheck-nodes", "1000"}), seams);
    CHECK_EQ(u.err, std::string("progress: game 7 starts: set-up Very Small, N 20, T 0, boards 1, timelines 1, 0.000 s\n"
                                "progress: game 7 at T 0: the recheck begins, 0.000 s\n"
                                "progress: game 7 ends: undecided, 0.000 s\n"));
    if (u.err.find("the recheck begins") != std::string::npos) ++others;
    CHECK(program(plus(seventh, {"--no-recheck"}), seams).err.find("recheck") == std::string::npos);
    // Game 23's first start made mated: refused, and drawn again.
    sp::Seams refused = still();
    int searches = 0;
    refused.end_record = [&searches](std::uint64_t, fractal::EndRecord& e) {
      if (++searches > 1) return;
      e.kind = fractal::EndKind::Mated;
      e.turn.reset();
    };
    refused.cross_check = [&searches](std::uint64_t, t5d::MateResult& m) {
      if (searches == 1) m.verdict = t5d::Outcome::Unknown;
    };
    const Ran again = program({"--games", "23", "--nodes", "20", "--no-recheck", "--second-check-nodes", "0", "--cap-turns", "12", "--progress"},
                              refused);
    const std::vector<std::string> said = lines_of_game(again.err, 23);
    REQUIRE(said.size() > 4);
    CHECK(said[0].starts_with("progress: game 23 starts: set-up Very Small, N "));
    CHECK_EQ(said[1], std::string("progress: game 23 at its start: the cross-check begins, 0.000 s"));
    CHECK_EQ(said[2], std::string("progress: game 23's start is refused: mated at the start, 0.000 s"));
    CHECK(said[3].starts_with("progress: game 23 starts: set-up Very Small, N "));
    CHECK(again.err.find("second check") == std::string::npos);
    if (said[2].find("is refused") != std::string::npos) ++others;
  }
  CHECK_EQ(others, 2);
  std::printf("  games 7 and 23: the output is the same bytes with --progress, and its %zu lines are the start, each turn, the two checks and the "
              "end as the records give them (%d of 2); an undecided end's recheck and a refused start are said (%d of 2)\n",
              all, games, others);
}

TEST(selfplay_recheck_from_files) {
  const Watchdog dog("selfplay_recheck_from_files");
  // Games 7 and 23 at one-node budgets are undecided at Very Small's start (23's opening finds no turn,
  // so it is game 7 again), game 6 is played to its end, game 800 is undecided at a record's turn.
  sp::Seams seams = one_node_searches();
  seams.clock_ms = []() { return std::int64_t{0}; };
  const OwnDir dir("fractal-test-selfplay-recheck");
  const auto file = [&dir](const std::string& name, const std::string& text) {
    write_file(dir.path() / name, text);
    return (dir.path() / name).string();
  };
  const std::vector<std::string> small = {"--nodes", "20", "--retries", "0", "--turn-finder", "off"};
  const OwnDir ten("fractal-test-selfplay-recheck-records");
  const std::vector<std::string> records = few_records(ten.path());
  const std::string journal = (dir.path() / "seven.journal").string();
  // play()'s own recheck, and the same run without one, its output and its journal.
  const Ran own = program(plus({"--games", "7", "--recheck-nodes", "100000"}, small), seams);
  const Ran seven = program(plus({"--games", "7", "--no-recheck", "--journal", journal}, small), seams);
  const Ran more = program(plus(plus({"--games", "23,800", "--no-recheck"}, small), records), seams);
  const Ran ended = program({"--games", "6", "--nodes", "20", "--no-recheck"}, still());
  REQUIRE(own.status == 1 && seven.status == 1 && more.status == 1 && ended.status == 0);
  const std::string answer = sp::parse_data(line_of(own.out, "data game=7 "))->recheck;
  REQUIRE(answer.starts_with("a turn exists, found by the turn finder ("));
  const std::string f7 = file("seven.txt", seven.out);
  const std::string f7own = file("own.txt", own.out);
  const std::string rest = file("rest.txt", more.out);
  const std::string f6 = file("six.txt", ended.out);
  int held = 0;
  const auto is = [&held](const Ran& r, int status, const std::string& line, const std::string& last) {
    const std::vector<std::string> lines = lines_in(r.out);
    CHECK_EQ(r.status, status);
    REQUIRE(!lines.empty());
    CHECK_EQ(line_of(r.out, "recheck: "), line);
    CHECK_EQ(lines.back(), last);
    if (r.status == status && line_of(r.out, "recheck: ") == line && lines.back() == last) ++held;
  };
  const std::string where7 = " (game 7 nodes 20 | source set-up Very Small), T 0, boards 1, timelines 1: ";
  const std::string stop7 = "; 0.000 s; the root's detector stopped by nodes after 1 calls, its generator by nodes";
  const std::string one = "rechecked 1 games: 1 have a turn, 0 proven to have none, 0 stopped too, 0 failed";
  is(program({"--recheck", f7}, still()), 0, "recheck: game 7 of " + f7 + where7 + answer + stop7, one);
  is(program({"--recheck", journal}, still()), 0, "recheck: game 7 of " + journal + where7 + answer + stop7, one);
  is(program({"--recheck", f7own}, still()), 0, "recheck: game 7 of " + f7own + where7 + answer + stop7 + "; the file's own recheck: " + answer, one);
  // A game undecided after some turns (its sixth search made to end so): its last position, not its start.
  {
    sp::Seams late = still();
    int searches = 0;
    late.end_record = [&searches](std::uint64_t, fractal::EndRecord& e) {
      if (++searches < 6) return;
      e.kind = fractal::EndKind::NoTurn;
      e.turn.reset();
      e.stopped = false;
      e.root_detector.roots = 1;
      e.root_detector.last_asked = true;
      e.root_detector.last_calls = 1;
      e.root_detector.last_stop = fractal::BudgetStop::Nodes;
    };
    const Ran played = program(plus({"--games", "7"}, small), late);
    const sp::GameSummary g = *sp::parse_data(line_of(played.out, "data game=7 "));
    REQUIRE(g.end == sp::EndKind::Undecided && g.engine_turns == 5);
    CHECK(g.recheck != answer);
    const std::string f = file("late.txt", played.out);
    const std::string line = line_of(program({"--recheck", f}, still()).out, "recheck: ");
    const std::string want = "recheck: game 7 of " + f + " (game 7 nodes 20 | source set-up Very Small), T 5, boards " + std::to_string(g.boards) +
                             ", timelines " + std::to_string(g.timelines) + ": " + g.recheck + "; 0.000 s";
    CHECK(line.starts_with(want));
    if (line.starts_with(want) && g.recheck != answer) ++held;
  }
  // A journal of games 7 and 800 whose lines are in the order the games ended, 800 first: the lines in
  // game order.
  {
    const std::string path = (dir.path() / "both.journal").string();
    REQUIRE_EQ(program(plus(plus({"--games", "7,800", "--no-recheck", "--journal", path}, small), records), seams).status, 1);
    const std::string both = read_file(path);
    const std::string at7 = line_of(both, "data game=7 ") + "\n";
    const std::string turned = file("turned.journal", replaced_once(both, at7, "") + at7);
    std::vector<std::string> games;
    for (const std::string& line : lines_in(program(plus(records, {"--recheck", turned}), still()).out)) {
      if (line.starts_with("recheck: ")) games.push_back(line.substr(0, line.find(" of ")));
    }
    CHECK(games == (std::vector<std::string>{"recheck: game 7", "recheck: game 800"}));
    if (games.size() == 2 && games.front() == "recheck: game 7") ++held;
  }
  // The journal cut in a line of data: what it holds whole.
  CHECK_EQ(program({"--recheck", file("cut.journal", read_file(journal) + "data game=23 kind=1")}, still()).status, 0);
  // The detector, under --recheck-nodes: the finder's answer taken away, against the function's own.
  {
    sp::Seams asked = still();
    asked.recheck_finder = [](std::uint64_t game, fractal::FoundTurn& f) {
      if (game == 7) f = fractal::FoundTurn{};
    };
    sp::RecheckSeams steps;
    steps.finder = [](fractal::FoundTurn& f) { f = fractal::FoundTurn{}; };
    const t5d::GameState& start = setups().setups[7].turn_start;
    const sp::Recheck found = sp::recheck_position(start, 100000, steps);
    const sp::Recheck stopped = sp::recheck_position(start, 1, steps);
    REQUIRE(found.answer == sp::RecheckAnswer::TurnExists && stopped.answer == sp::RecheckAnswer::Stopped);
    const Ran a = program({"--recheck-nodes", "100000", "--recheck", f7}, asked);
    is(a, 0, "recheck: game 7 of " + f7 + where7 + found.text + stop7, one);
    CHECK(has_line(a.out, "rechecks         by the turn finder, then by the detector under 100000 nodes"));
    is(program({"--recheck-nodes", "1", "--recheck", f7}, asked), 1, "recheck: game 7 of " + f7 + where7 + stopped.text + stop7,
       "rechecked 1 games: 0 have a turn, 0 proven to have none, 1 stopped too, 0 failed");
    sp::Seams failing = asked;
    failing.recheck_detector = [](std::uint64_t, t5d::MateResult&) { throw std::runtime_error("made\nto fail"); };  // on one line, below
    is(program({"--recheck", f7}, failing), 1, "recheck: game 7 of " + f7 + where7 + "failed: made to fail" + stop7,
       "rechecked 1 games: 0 have a turn, 0 proven to have none, 0 stopped too, 1 failed");
  }
  CHECK_EQ(held, 8);
  // Several files, a t0database start among them, on one thread and on three: a line a game in the
  // files' order, game 23 given game 7's answer, asked once. Then --games.
  int several = 0;
  std::string first;
  for (const std::string jobs : {"1", "3"}) {
    std::vector<std::uint64_t> asked;
    int elsewhere = 0;  // asked on another thread than the test's
    sp::Seams counting = still();
    counting.recheck_finder = [&asked, &elsewhere, here = std::this_thread::get_id()](std::uint64_t game, fractal::FoundTurn&) {
      asked.push_back(game);
      if (std::this_thread::get_id() != here) ++elsewhere;
    };
    const Ran r = program(plus(plus(records, {"--jobs", jobs, "--progress"}), {"--recheck", f6, f7, rest}), counting);
    CHECK_EQ(r.status, 0);
    std::sort(asked.begin(), asked.end());
    CHECK(asked == (std::vector<std::uint64_t>{7, 800}));
    CHECK_EQ(elsewhere, jobs == "1" ? 0 : 2);
    if (first.empty()) first = r.out;
    CHECK_EQ(r.out, first);
    const std::vector<std::string> lines = lines_in(r.out);
    REQUIRE_EQ(lines.size(), std::size_t{9});
    CHECK_EQ(lines[0], std::string("fractal-selfplay --recheck: 3 files, 4 games, 3 undecided, 3 to recheck"));
    CHECK_EQ(lines[1], "file " + f6 + ": 1 games, 6..6, 0 undecided");
    CHECK_EQ(lines[3], "file " + rest + ": 2 games, 23,800, 2 undecided");
    CHECK(lines[5].starts_with("recheck: game 7 of " + f7 + where7 + answer));
    CHECK(lines[6].starts_with("recheck: game 23 of " + rest + " (game 23 nodes "));
    CHECK(lines[6].find(answer + "; the answer of game 7 of " + f7 + ", the same game; the root's") != std::string::npos);
    CHECK(lines[7].starts_with("recheck: game 800 of " + rest + " (game 800 nodes "));
    CHECK_EQ(lines[8], std::string("rechecked 3 games: 3 have a turn, 0 proven to have none, 0 stopped too, 0 failed"));
    CHECK(has_line(r.err, "progress: game 7 of " + f7 + ": the recheck begins"));
    CHECK(has_line(r.err, "progress: game 7 of " + f7 + ": the recheck ends: " + answer + ", 0.000 s"));
    CHECK(has_line(r.err, "progress: game 800 of " + rest + ": the recheck ends: a turn exists, found by "));
    CHECK_EQ(lines_in(r.err).size(), std::size_t{4});
    // Game 800's position is the record's at that turn: the answer of the function there.
    const sp::GameSummary g800 = *sp::parse_data(line_of(more.out, "data game=800 "));
    sp::Sources sources = setups();
    sp::load_records(sources, ten.path().string(), split_file(), variants_file());
    const sp::Recheck there = sp::recheck_position(sp::replay_record(g800, sources).last, 100000);
    CHECK(lines[7].find(": " + there.text + "; 0.000 s") != std::string::npos);
    if (r.status == 0 && lines[7].find(there.text) != std::string::npos) ++several;
  }
  CHECK_EQ(several, 2);
  {
    // Without --records: refused for game 800, and not when --games leaves it out.
    const Ran no = program({"--recheck", rest}, still());
    CHECK_EQ(no.status, 2);
    CHECK_EQ(no.err, "fractal-selfplay: " + rest + ": game 800 starts from a t0database record: --records DIR is needed, before --recheck\n");
    const Ran only = program({"--games", "0..799", "--recheck", f7, rest}, still());
    CHECK_EQ(only.status, 0);
    CHECK(has_line(only.out, "fractal-selfplay --recheck: 2 files, 3 games, 3 undecided, 2 to recheck (of 0..799)"));
    const Ran none = program({"--games", "6", "--recheck", f7}, still());
    CHECK_EQ(none.status, 0);
    CHECK(none.out.ends_with("\nrechecked 0 games: 0 have a turn, 0 proven to have none, 0 stopped too, 0 failed\n"));
    CHECK(!has_line(none.out, "recheck: "));
    if (no.status == 2 && only.status == 0 && none.status == 0) ++several;
  }
  CHECK_EQ(several, 3);
  // A file refused, before any recheck: a field its record contradicts, a run that did not finish, a
  // journal's line altered, records other than the run's, a file that is not there.
  int refused = 0;
  const auto refuses = [&refused](const std::vector<std::string>& args, const std::string& why) {
    bool asked = false;
    sp::Seams s = still();
    s.recheck_finder = [&asked](std::uint64_t, fractal::FoundTurn&) { asked = true; };
    const Ran r = program(args, s);
    CHECK_EQ(r.status, 2);
    CHECK(r.err.find(why) != std::string::npos);
    CHECK(r.out.empty() && !asked);
    if (r.status == 2 && r.err.find(why) != std::string::npos && r.out.empty() && !asked) ++refused;
  };
  const std::string altered = file("altered.txt", edited_run(more.out, [](std::vector<sp::GameSummary>& g) { g.at(0).boards = 2; }));
  refuses({"--games", "23", "--recheck", f7, altered}, altered + ": game 23: its line of data says boards 2, and its record replays to 1");
  const std::string unfinished = file("unfinished.txt", seven.out.substr(0, seven.out.find("\ncomplete ") + 1));
  refuses({"--recheck", unfinished}, unfinished + ": not one whole run's output: no closing line");
  const std::string damaged = file("damaged.journal", replaced_once(read_file(journal), " timelines=1 ", " timelines=2 "));
  refuses({"--recheck", damaged}, damaged + ": game 7: its line of data says timelines 2");
  const std::string one_record = "setting records 1 record games, FNV-1a 64 1 of their numbers";
  const std::string other = file("other.txt", replaced_once(more.out, line_of(more.out, "setting records "), one_record));
  refuses(plus(records, {"--recheck", other}), other + ": its records are '1 record games");
  refuses({"--recheck", (dir.path() / "none.txt").string()}, "cannot open");
  // A journal that holds a t0database start and says no records were loaded: whose they were is not known.
  {
    const std::string path = (dir.path() / "eight.journal").string();
    REQUIRE_EQ(program(plus(plus({"--games", "800", "--no-recheck", "--journal", path}, small), records), seams).status, 1);
    const std::string text = read_file(path);
    const std::string none = file("eight-none.journal", replaced_once(text, line_of(text, "setting records "), "setting records none"));
    refuses(plus(records, {"--recheck", none}),
            none + ": not a run's journal: its range holds game 800, a t0database start, but its setting records is 'none'");
  }
  CHECK_EQ(refused, 6);
  std::printf("  game 7's recheck from its run's output, its journal and a run with its own: play()'s answer; the detector's answer, stop and "
              "failure under --recheck-nodes, a game's of five turns, and a journal's lines in game order (%d of 8); "
              "three files on one thread and on three, a t0database start and a repeated game among "
              "them, and --games (%d of 3); %d of 6 files refused before any recheck\n",
              held, several, refused);
}

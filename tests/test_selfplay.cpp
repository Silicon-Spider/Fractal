// tests/test_selfplay.cpp - the tests of NM16's self-play tool (tools/bench/selfplay.hpp; docs/SPEC.md
// 12.1, NM16; 9.2, ND13; 9.4; 11, NE4) and of what it asks of the engine object.
//
// New code, written for Fractal from the spec's text, the fifth delegate's decisions of 5 December
// 2026 and the session's design brief. It reads the copied engine through its public headers; it
// implements no rule, and takes no position or test from any other implementation or engine. The
// games are played by the tool's own library, one engine at a time on one thread, at node limits
// of tens (20 by default); the engine's searches run on threads of their own, so this suite
// STARTS THREADS. Every check is made on the test's own thread. One record of a t0database-like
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
//     not one of the state's, and a turn that leaves a royal piece capturable.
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
//     and a game with a start refused among them: errors; each of the 16 settings differed in turn
//     and named; table 3 by the files' retries; the whole run exits 0, a part of it 1, an
//     undecided end 1, a run of another seed alone 1; the records compared only between runs that
//     loaded them.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "engine_helpers.hpp"
#include "eval_positions.hpp"
#include "fractal/engine.hpp"
#include "fractal/net.hpp"
#include "fractal/net_file.hpp"
#include "fractal/notation.hpp"
#include "fractal/protocol.hpp"
#include "fractal/search.hpp"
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
  std::printf("  game 7 with the engine's turn made illegal by a seam: a move not of the state, and an unsafe turn: %d of 2 "
              "FAULTS, exit status 1\n",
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
  // that the root of Very Small's start finds no turn and proves none absent.
  sp::Settings st = small_settings();
  st.retries = 0;
  st.recheck = true;
  st.recheck_nodes = 100000;
  // The cross-check's budget too small to answer here, so that a recheck made under it, not under
  // its own, says so instead of "a turn exists" (no verdict is cross-checked in this case's games).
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
  CHECK_EQ(g.recheck, std::string("a turn exists"));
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
  CHECK_EQ(sp::data_line(*r), line);
  CHECK_EQ(fields, 27);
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
  std::printf("  a summary with every field set: %d of 27 fields back from its line of data; the six end kinds' names (%d of 6)\n",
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
  CHECK_EQ(rows, 4);
  std::printf("  four games made here: %d of 4 tables' cells as written by hand (lower median, cap columns, 3 distinct of 4, the "
              "call columns, the shares)\n",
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
    const Ran u = program(with({"--games", "6..7", "--retries", "0"}), seams);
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
  CHECK_EQ(errors, 9);
  if (errors == 9) ++held;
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
  // The defaults first, so that a flag of the case's comes later and holds.
  const auto run = [&small](const std::vector<std::string>& a) {
    std::vector<std::string> all = small;
    all.insert(all.end(), a.begin(), a.end());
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
  // Every one of the 16 settings, differed in turn from the first run's (games 6..7): through the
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
    if (refused.size() == 16) ++held;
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
    std::vector<sp::GameSummary> first_half;
    std::vector<sp::GameSummary> second_half;
    for (std::uint64_t g = 0; g < sp::kGames; ++g) {
      (g < 500 ? first_half : second_half).push_back(at_budget(made_summary(g, sp::EndKind::Mate, "x | opening  | turns ")));
    }
    std::vector<std::string> loaded = settings;
    loaded.back() = "setting records 464 record games, FNV-1a 64 1 of their numbers";
    const std::string h1 = file("h1.txt", made_output(settings, 0, 499, first_half));
    const std::string h2 = file("h2.txt", made_output(loaded, 500, 999, second_half));
    const Ran whole = program({"--combine", h1, h2});
    CHECK_EQ(whole.status, 0);
    CHECK(has_line(whole.out, "nm16: 1000 of 1000 games: 1000 verdicts"));
    CHECK(whole.out.find("the whole run; every game played ended in a verdict or at the cap") != std::string::npos);
    CHECK(has_line(whole.out, "setting records 464 record games"));
    CHECK(has_line(whole.out, "slice checksum "));
    const Ran half = program({"--combine", h1});
    CHECK_EQ(half.status, 1);
    CHECK(half.out.find("not the whole run") != std::string::npos);
    std::vector<sp::GameSummary> undecided = second_half;
    undecided.back() = at_budget(made_summary(999, sp::EndKind::Undecided, "x | opening  | turns "));
    const Ran u = program({"--combine", h1, file("h2u.txt", made_output(loaded, 500, 999, undecided))});
    CHECK_EQ(u.status, 1);
    CHECK(u.out.find("the whole run; NOT MET") != std::string::npos);
    std::vector<std::string> other = loaded;
    other.back() = "setting records 463 record games, FNV-1a 64 2 of their numbers";
    const std::string h3 = file("h3.txt", made_output(other, 0, 499, first_half));
    const Ran differ = program({"--combine", h3, h2});
    CHECK_EQ(differ.status, 2);
    CHECK(differ.err.find("records is '463") != std::string::npos);
    if (whole.status == 0 && half.status == 1 && u.status == 1 && differ.status == 2) ++held;
  }
  CHECK_EQ(held, 6);
  std::printf("  two ranges combined: exit 1, not the whole run; %d errors exit 2 (settings named, a game twice, a file missing, a "
              "run unfinished, a game missing twice, lines after the end, no game, a setting missing, a record against its fields "
              "seven times, a checksum line altered and given twice, game 800 with no records three ways and its records setting "
              "two ways not as a run writes it, a records setting of no form, a set-up game counting a start refused, a game's "
              "nodes not its budget four ways, one with a start refused); each of the 16 settings differed and named; table 3 by "
              "the files' retries; the whole run 0, half 1, an undecided end 1; a run of seed 7 alone 1 (%d of 6)\n",
              errors, held);
}

// Fractal - tools/bench/selfplay_run.cpp
//
// The program `fractal-selfplay` as a function of the library (tools/bench/selfplay.hpp, its
// header comment's "A run's output" and "Combined runs"), so that Fractal's suite runs it with
// arguments in, text out and the exit status back (tests/test_selfplay.cpp); and the reading and
// combining of runs' output. tools/bench/fractal_selfplay.cpp is its `main`. New code written for
// Fractal, from the spec's text, the delegate's decisions and the session's design brief. It
// implements no rule and reads no clock in any decision: the seconds it prints are for scale.
//
//   fractal-selfplay [--games A..B | --slice] [--records DIR] [--split FILE] [--variants FILE]
//                    [--seed S] [--nodes N] [--cap-turns T] [--cap-boards B] [--retries R]
//                    [--hash MIB] [--evalfile PATH] [--cross-check-nodes N] [--recheck-nodes N]
//                    [--no-recheck] [--commit TEXT] [--machine TEXT]
//   fractal-selfplay --combine FILE [FILE ...]
//
// GAMES: 0 to 999 by default; --games A..B a range, B included (each game is the same in any
// range, so ranges run as separate processes and are combined); --slice the 40 games with
// g mod 25 == 0 (CI's run, the delegate's condition 12). Games 800 to 999 need --records, the
// directory of the t0database records (build/t0db, written by data/t0database/to_5dpgn.py),
// loaded whenever any game of the range is one of them; --split and --variants default to
// data/splits/t0database-nd8.tsv and data/t0database/variants.tsv, relative to the directory the
// tool runs in. --hash is range-checked against what the engine accepts (Hash's range).

#include <algorithm>
#include <chrono>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <map>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "fractal/engine.hpp"
#include "fractal/search.hpp"
#include "selfplay.hpp"

namespace fractal::selfplay {

namespace {

const char* const kUsage =
    "fractal-selfplay: NM16's self-play games (tools/bench/selfplay.hpp).\n"
    "  --games A..B          the games A to B, B included (default 0..999)\n"
    "  --slice               the 40 games with g mod 25 == 0 (CI's run)\n"
    "  --records DIR         the t0database records, for games 800 to 999\n"
    "  --split FILE          default data/splits/t0database-nd8.tsv\n"
    "  --variants FILE       default data/t0database/variants.tsv\n"
    "  --seed S              the run's seed (default 20261205)\n"
    "  --nodes N             nodes a turn before the draw (default 300)\n"
    "  --cap-turns T         default 200\n"
    "  --cap-boards B        default 400\n"
    "  --retries R           the root's detector retries, 0 to 40 (default 4)\n"
    "  --hash MIB            64 to 65536 (default 64)\n"
    "  --evalfile PATH       a net file (default: the bootstrap net)\n"
    "  --cross-check-nodes N the detector's budget at a verdict (default 1000000)\n"
    "  --recheck-nodes N     the detector's budget at an undecided end (default 102400000)\n"
    "  --no-recheck          no recheck at an undecided end\n"
    "  --commit TEXT         the commit, printed in the header\n"
    "  --machine TEXT        the machine and CPU, printed in the header\n"
    "  --combine FILE ...    runs' whole output, combined: the tables, the checksums and NM16's lines\n"
    "Exit status: 0 when every game ended in a verdict or at the cap with no fault (and, combined,\n"
    "the games are the whole run); 1 otherwise; 2 on an error of the run.\n";

std::string u(std::uint64_t v) { return std::to_string(v); }

std::uint64_t number(std::string_view flag, std::string_view text, std::uint64_t least, std::uint64_t most) {
  std::uint64_t v = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (ec != std::errc{} || end != text.data() + text.size() || v < least || v > most) {
    throw std::invalid_argument(std::string(flag) + " wants a whole number from " + u(least) + " to " + u(most) + ", not '" +
                                std::string(text) + "'");
  }
  return v;
}

struct Options {
  Settings settings;
  std::uint64_t first = 0;
  std::uint64_t last = kGames - 1;
  bool slice = false;
  bool help = false;
  std::string records;
  std::string split = "data/splits/t0database-nd8.tsv";
  std::string variants = "data/t0database/variants.tsv";
  std::string commit = "(not given)";
  std::string machine = "(not given)";
  std::vector<std::string> combine;
};

Options read_options(const std::vector<std::string>& args) {
  Options o;
  bool games_given = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view flag = args[i];
    if (flag == "--help" || flag == "-h") {
      o.help = true;
      return o;
    }
    if (flag == "--slice") {
      o.slice = true;
      continue;
    }
    if (flag == "--no-recheck") {
      o.settings.recheck = false;
      continue;
    }
    if (flag == "--combine") {
      for (++i; i < args.size(); ++i) o.combine.push_back(args[i]);
      if (o.combine.empty()) throw std::invalid_argument("--combine: at least one file must follow");
      break;
    }
    if (i + 1 >= args.size()) throw std::invalid_argument(std::string(flag) + ": a value must follow (--help lists the options)");
    const std::string_view value = args[++i];
    if (flag == "--games") {
      const std::size_t dots = value.find("..");
      if (dots == std::string_view::npos) throw std::invalid_argument("--games wants A..B");
      o.first = number(flag, value.substr(0, dots), 0, kGames - 1);
      o.last = number(flag, value.substr(dots + 2), 0, kGames - 1);
      if (o.first > o.last) throw std::invalid_argument("--games: A must not be above B");
      games_given = true;
    } else if (flag == "--records") {
      o.records = value;
    } else if (flag == "--split") {
      o.split = value;
    } else if (flag == "--variants") {
      o.variants = value;
    } else if (flag == "--seed") {
      o.settings.seed = number(flag, value, 0, UINT64_MAX);
    } else if (flag == "--nodes") {
      o.settings.nodes = number(flag, value, 1, std::uint64_t{1} << 40);
    } else if (flag == "--cap-turns") {
      o.settings.cap_turns = static_cast<int>(number(flag, value, 1, 100000));
    } else if (flag == "--cap-boards") {
      o.settings.cap_boards = static_cast<int>(number(flag, value, 1, 1000000));
    } else if (flag == "--retries") {
      o.settings.retries = static_cast<int>(number(flag, value, 0, static_cast<std::uint64_t>(kMaxRootDetectorRetries)));
    } else if (flag == "--hash") {
      o.settings.hash_mib =
          static_cast<std::int64_t>(number(flag, value, static_cast<std::uint64_t>(kHashMinMiB), static_cast<std::uint64_t>(kHashMaxMiB)));
    } else if (flag == "--evalfile") {
      o.settings.eval_file = value;
    } else if (flag == "--cross-check-nodes") {
      o.settings.cross_check_nodes = number(flag, value, 1, std::uint64_t{1} << 50);
    } else if (flag == "--recheck-nodes") {
      o.settings.recheck_nodes = number(flag, value, 1, std::uint64_t{1} << 50);
    } else if (flag == "--commit") {
      o.commit = value;
    } else if (flag == "--machine") {
      o.machine = value;
    } else {
      throw std::invalid_argument(std::string(flag) + ": not an option (--help lists them)");
    }
  }
  if (o.slice && games_given) throw std::invalid_argument("--slice and --games exclude each other");
  return o;
}

// Milliseconds for the seconds printed (for scale; in no decision): the seam's clock, or the
// steady clock.
std::int64_t now_ms(const Seams& seams) {
  if (seams.clock_ms) return seams.clock_ms();
  const std::chrono::steady_clock::duration since = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
}

std::string seconds_text(std::int64_t ms) {
  std::string frac = std::to_string(ms % 1000);
  while (frac.size() < 3) frac.insert(frac.begin(), '0');
  return std::to_string(ms / 1000) + "." + frac;
}

std::string file_text(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open " + path);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int combine(const Options& o, std::ostream& out) {
  std::vector<RunOutput> runs;
  for (const std::string& file : o.combine) runs.push_back(read_run_output(file, file_text(file)));
  const Combined c = combine_runs(runs);
  const Sources sources = setup_sources();
  out << "fractal-selfplay --combine: " << runs.size() << " files, " << c.games.size() << " games\n";
  for (const RunOutput& r : runs) {
    out << "file " << r.name << ": " << r.games.size() << " games, " << (r.slice ? "every 25th of " : "") << r.first << ".." << r.last
        << "\n";
  }
  for (const Setting& s : c.settings) out << setting_line(s) << "\n";
  out << tables(c.games, sources.setup_names, c.retries) << checksum_lines(c.games) << nm16_lines(c.games, true);
  out.flush();
  return combined_exit_status(c.games);
}

int run(const Options& o, std::ostream& out, const Seams& seams) {
  const std::vector<std::uint64_t> wanted = range_games(o.first, o.last, o.slice);
  Sources sources = setup_sources();
  // Any game of the range a t0database start: the games are in order, so the last is the test.
  const bool needs_records = !wanted.empty() && wanted.back() >= kSetUpGames;
  if (needs_records) {
    if (o.records.empty()) throw std::invalid_argument("games 800 to 999 need --records DIR");
    load_records(sources, o.records, o.split, o.variants);
    if (sources.records.empty()) throw std::runtime_error("no record game was loaded from " + o.records);
  }
  Player player(o.settings, sources, seams);
  const SearchOptions so = player.engine().search_options();
  const Settings& s = o.settings;
  std::string h;
  h += "fractal-selfplay: NM16's self-play games (tools/bench/selfplay.hpp)\n";
  h += "commit           " + o.commit + "\n";
  h += "machine          " + o.machine + " (not in any checksum)\n";
  h += "net              " + player.net_identity() + "\n";
  h += "seed             " + u(s.seed) + "\n";
  h += "games            " + std::string(o.slice ? "every 25th of " : "") + u(o.first) + ".." + u(o.last) + " (" + u(wanted.size()) +
       " games)\n";
  h += "cap              " + std::to_string(s.cap_turns) + " turns or " + std::to_string(s.cap_boards) +
       " boards, whichever first (T >= or B >=), tested before the engine is asked\n";
  h += "nodes            " + u(s.nodes) + " a turn for games 0-15; N = " + u(s.nodes) + " x (" + u(kJitterBase) + " + r) / 100, r drawn in 0.." +
       u(kJitterDraws - 1) + ", for the rest\n";
  h += "openings         k in " + u(kOpeningLeast) + ".." + u(kOpeningMost) + " turns, each among the first " + u(kOpeningPool) +
       " a generator yields (games 16-799)\n";
  h += "retries          " + std::to_string(player.engine().root_detector_retries()) + " (the root asks its detector at most " +
       std::to_string(s.retries + 1) + " times)\n";
  h += "budgets          generator " + u(so.generator_nodes) + " nodes (plus the position's moves) and " + u(so.generator_stored) +
       " positions; detector " + u(so.detector_nodes) + " nodes and " + u(so.detector_stored) + " positions\n";
  h += "engine           Threads " + std::to_string(player.engine().threads()) + ", Hash " + std::to_string(player.engine().hash_mib()) +
       " MiB, `go nodes N`, no clock\n";
  h += "verdicts         cross-checked by the detector under " + u(s.cross_check_nodes) + " nodes, at a start as in a game\n";
  h += "undecided ends   " + (s.recheck ? "rechecked by the detector under " + u(s.recheck_nodes) + " nodes" : std::string("not rechecked (--no-recheck)")) +
       "\n";
  if (needs_records) {
    h += "records          " + o.records + ": " + u(sources.listed_start) + " start games listed, " + u(sources.listed_usable) + " usable, " +
         u(sources.other_setup) + " on another set-up, " + u(sources.absent) + " absent, " + u(sources.not_replayed) +
         " do not replay; " + u(sources.records.size()) + " record games (" + u(sources.held_out.size()) + " held-out games never drawn)\n";
  }
  for (const Setting& st : run_settings(player, s, o.commit, sources, needs_records)) h += setting_line(st) + "\n";
  h += range_line(o.first, o.last, o.slice) + "\n";
  out << h;
  out.flush();
  std::vector<GameSummary> games;
  const std::int64_t began = now_ms(seams);
  for (const std::uint64_t g : wanted) {
    games.push_back(player.play(g));
    out << game_line(games.back(), sources.setup_names) << "\n" << data_line(games.back()) << "\n";
    out.flush();
  }
  out << tables(games, sources.setup_names, player.engine().root_detector_retries()) << checksum_lines(games);
  out << "seconds          " << seconds_text(now_ms(seams) - began) << " (for scale only)\n";
  out << nm16_lines(games, false) << closing_line(games.size()) << "\n";
  out.flush();
  return exit_status(games);
}

// The output's lines, read by the stream's getline, each without a carriage return at its end.
std::vector<std::string> lines_of(std::string_view text) {
  std::istringstream in{std::string(text)};
  std::vector<std::string> lines;
  for (std::string one; std::getline(in, one);) {
    if (one.ends_with('\r')) one.pop_back();
    lines.push_back(std::move(one));
  }
  return lines;
}

std::uint64_t whole_number(std::string_view text, const std::string& what) {
  std::uint64_t v = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (text.empty() || ec != std::errc{} || end != text.data() + text.size()) throw std::runtime_error(what);
  return v;
}

// A whole number written as u() writes it: digits only, no leading zero.
bool written_whole(std::string_view text) {
  std::uint64_t v = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  return !text.empty() && ec == std::errc{} && end == text.data() + text.size() && u(v) == text;
}

// The records setting of a run that loaded records, exactly as run_settings writes it.
bool loaded_records_form(std::string_view v) {
  constexpr std::string_view middle = " record games, FNV-1a 64 ";
  constexpr std::string_view tail = " of their numbers";
  const std::size_t m = v.find(middle);
  if (m == std::string_view::npos || !v.ends_with(tail) || m + middle.size() > v.size() - tail.size()) return false;
  return written_whole(v.substr(0, m)) && written_whole(v.substr(m + middle.size(), v.size() - tail.size() - m - middle.size()));
}

}  // namespace

const std::vector<std::string>& setting_keys() {
  static const std::vector<std::string> keys = {"commit",   "net",          "seed",       "cap_turns",        "cap_boards",
                                                "nodes",    "jitter",       "openings",   "retries",          "generator_budget",
                                                "detector_budget", "threads", "hash",     "cross_check_nodes", "recheck",
                                                "records"};
  return keys;
}

std::vector<Setting> run_settings(const Player& player, const Settings& settings, const std::string& commit, const Sources& sources,
                                  bool records_loaded) {
  const SearchOptions so = player.engine().search_options();
  std::string records = "none";
  if (records_loaded) {
    std::string numbers;
    for (const RecordGame& r : sources.records) numbers += std::to_string(r.number) + "\n";
    records = u(sources.records.size()) + " record games, FNV-1a 64 " + u(fnv1a(numbers)) + " of their numbers";
  }
  return {
      {"commit", commit},
      {"net", "FNV-1a 64 " + u(player.net_hash())},
      {"seed", u(settings.seed)},
      {"cap_turns", std::to_string(settings.cap_turns)},
      {"cap_boards", std::to_string(settings.cap_boards)},
      {"nodes", u(settings.nodes)},
      {"jitter", "N = nodes x (" + u(kJitterBase) + " + r) / 100, r in 0.." + u(kJitterDraws - 1) + "; games 0-15 exactly nodes"},
      {"openings", "k in " + u(kOpeningLeast) + ".." + u(kOpeningMost) + ", each turn among the first " + u(kOpeningPool) +
                       " a generator yields; games 16-799"},
      {"retries", std::to_string(player.engine().root_detector_retries())},
      {"generator_budget", u(so.generator_nodes) + " nodes and the position's moves, " + u(so.generator_stored) + " positions"},
      {"detector_budget", u(so.detector_nodes) + " nodes, " + u(so.detector_stored) + " positions"},
      {"threads", std::to_string(player.engine().threads())},
      {"hash", std::to_string(player.engine().hash_mib())},
      {"cross_check_nodes", u(settings.cross_check_nodes)},
      {"recheck", settings.recheck ? u(settings.recheck_nodes) : std::string("off")},
      {"records", records},
  };
}

std::string setting_line(const Setting& s) { return "setting " + s.key + " " + s.value; }

std::string range_line(std::uint64_t first, std::uint64_t last, bool slice) {
  return "range " + u(first) + " " + u(last) + (slice ? " slice" : " all");
}

std::string closing_line(std::size_t games) { return "complete " + u(games) + " games"; }

std::vector<std::uint64_t> range_games(std::uint64_t first, std::uint64_t last, bool slice) {
  std::vector<std::uint64_t> out;
  for (std::uint64_t g = first; g <= last && g < kGames; ++g) {
    if (!slice || in_slice(g)) out.push_back(g);
  }
  return out;
}

RunOutput read_run_output(const std::string& name, std::string_view text) {
  RunOutput r;
  r.name = name;
  const auto bad = [&name](const std::string& why) { return std::runtime_error(name + ": not one whole run's output: " + why); };
  std::map<std::string, std::string> seen;
  bool ranged = false;
  std::optional<std::uint64_t> complete;
  bool after_complete = false;
  std::vector<std::string> sums;  // its checksum lines, as printed
  for (const std::string_view line : lines_of(text)) {
    if (complete && !line.empty()) after_complete = true;
    if (line.starts_with("checksum ") || line.starts_with("slice checksum ")) {
      sums.emplace_back(line);
    } else if (line.starts_with("setting ")) {
      const std::string_view rest = line.substr(8);
      const std::size_t space = rest.find(' ');
      if (space == std::string_view::npos) throw bad("a setting line with no value: '" + std::string(line) + "'");
      const std::string key(rest.substr(0, space));
      bool known = false;
      for (const std::string& k : setting_keys()) known = known || k == key;
      if (!known) throw bad("an unknown setting '" + key + "'");
      if (!seen.emplace(key, std::string(rest.substr(space + 1))).second) throw bad("the setting '" + key + "' twice");
    } else if (line.starts_with("range ")) {
      if (ranged) throw bad("two range lines");
      ranged = true;
      std::istringstream in{std::string(line.substr(6))};
      std::string a;
      std::string b;
      std::string kind;
      std::string extra;
      in >> a >> b >> kind;
      if (!in || (in >> extra) || (kind != "all" && kind != "slice")) throw bad("a range line that cannot be read: '" + std::string(line) + "'");
      r.first = whole_number(a, name + ": a range line that cannot be read");
      r.last = whole_number(b, name + ": a range line that cannot be read");
      r.slice = kind == "slice";
      if (r.first > r.last || r.last >= kGames) throw bad("a range past the games: '" + std::string(line) + "'");
    } else if (line.starts_with("complete ")) {
      if (complete) throw bad("two closing lines");
      std::string_view n = line.substr(9);
      if (!n.ends_with(" games")) throw bad("a closing line that cannot be read: '" + std::string(line) + "'");
      n.remove_suffix(6);
      complete = whole_number(n, name + ": a closing line that cannot be read");
    } else if (std::optional<GameSummary> g = parse_data(line)) {
      r.games.push_back(std::move(*g));
    }
  }
  for (const std::string& k : setting_keys()) {
    const auto it = seen.find(k);
    if (it == seen.end()) throw bad("no setting '" + k + "'");
    r.settings.push_back({k, it->second});
  }
  if (!ranged) throw bad("no range line");
  // A game of 800 or more is a t0database start: the run that played it loaded the records, and
  // its records setting has the load's form. Any other file's is that form or "none".
  const std::vector<std::uint64_t> want = range_games(r.first, r.last, r.slice);
  const std::string& records = seen["records"];
  if (!want.empty() && want.back() >= kSetUpGames && !loaded_records_form(records)) {
    throw bad("its range holds game " + u(want.back()) + ", a t0database start, but its setting records is '" + records +
              "', not a load's 'N record games, FNV-1a 64 H of their numbers'");
  }
  if (records != "none" && !loaded_records_form(records)) {
    throw bad("its setting records is '" + records + "', neither 'none' nor a load's 'N record games, FNV-1a 64 H of their numbers'");
  }
  if (!complete) throw bad("no closing line: the run did not finish cleanly");
  if (after_complete) throw bad("lines after the closing line");
  if (r.games.empty()) throw bad("no game");
  if (*complete != r.games.size() || want.size() != r.games.size()) {
    throw bad("its range names " + u(want.size()) + " games, its closing line " + u(*complete) + ", and it holds " + u(r.games.size()));
  }
  for (std::size_t i = 0; i < want.size(); ++i) {
    if (r.games[i].game != want[i]) throw bad("game " + u(r.games[i].game) + " where its range has game " + u(want[i]));
  }
  // Its checksum lines, recomputed from its own lines of data.
  const std::vector<std::string> given = lines_of(checksum_lines(r.games));
  for (std::size_t i = 0; i < given.size(); ++i) {
    const std::string printed = i < sums.size() ? sums[i] : std::string("(none)");
    if (printed != given[i]) throw bad("its checksum line is '" + printed + "', its lines of data give '" + given[i] + "'");
  }
  if (sums.size() > given.size()) throw bad("a checksum line too many: '" + sums[given.size()] + "'");
  // Each game's nodes, a budget its run's settings give it (game_budgets): the setting itself for
  // games 0 to 15, the jitter its seed draws for the others.
  const std::uint64_t seed = whole_number(seen["seed"], name + ": not one whole run's output: its setting seed cannot be read");
  const std::uint64_t nodes = whole_number(seen["nodes"], name + ": not one whole run's output: its setting nodes cannot be read");
  for (const GameSummary& g : r.games) {
    std::uint64_t refused = 0;
    for (const std::uint64_t n : g.refused) {
      if (n > static_cast<std::uint64_t>(kMostRefusals)) throw bad("game " + u(g.game) + " counts more starts refused than a run allows");
      refused += n;
    }
    if (refused > static_cast<std::uint64_t>(kMostRefusals)) throw bad("game " + u(g.game) + " counts more starts refused than a run allows");
    // A set-up start refused is an error of the run, so a game of 0 to 15 never counts one.
    if (g.game < kPlainGames && refused > 0) {
      throw bad("game " + u(g.game) + " is a set-up game, whose start a run never refuses, but its line counts " + u(refused) + " refused");
    }
    const std::vector<std::uint64_t> budgets = game_budgets(seed, nodes, g.game, refused);
    if (std::find(budgets.begin(), budgets.end(), g.nodes) == budgets.end()) {
      std::string allowed;
      for (const std::uint64_t one : budgets) allowed += (allowed.empty() ? "" : " or ") + u(one);
      throw bad("game " + u(g.game) + " was searched at " + u(g.nodes) + " nodes, but its run's settings (seed " + u(seed) + ", nodes " +
                u(nodes) + ") give it " + allowed);
    }
  }
  return r;
}

Combined combine_runs(const std::vector<RunOutput>& runs) {
  if (runs.empty()) throw std::runtime_error("no run to combine");
  Combined c;
  c.settings = runs.front().settings;
  for (std::size_t i = 1; i < runs.size(); ++i) {
    for (std::size_t k = 0; k < c.settings.size(); ++k) {
      const Setting& mine = runs[i].settings[k];
      Setting& common = c.settings[k];
      if (mine.key != common.key) throw std::runtime_error("the settings of " + runs[i].name + " are not in the order of a run's");
      if (mine.value == common.value) continue;
      if (mine.key == "records" && (mine.value == "none" || common.value == "none")) {
        if (common.value == "none") common.value = mine.value;
        continue;
      }
      // The first file whose value is the common one, for the message.
      std::string other = runs.front().name;
      for (std::size_t j = 0; j < i; ++j) {
        if (runs[j].settings[k].value == common.value) {
          other = runs[j].name;
          break;
        }
      }
      throw std::runtime_error("the runs' settings differ: " + mine.key + " is '" + common.value + "' in " + other + " and '" + mine.value +
                               "' in " + runs[i].name);
    }
  }
  for (const RunOutput& r : runs) c.games.insert(c.games.end(), r.games.begin(), r.games.end());
  c.games = in_game_order(std::move(c.games));
  for (const Setting& s : c.settings) {
    if (s.key != "retries") continue;
    const std::uint64_t v = whole_number(s.value, "the setting retries cannot be read: '" + s.value + "'");
    if (v > static_cast<std::uint64_t>(kMaxRootDetectorRetries)) throw std::runtime_error("the setting retries is out of range: " + s.value);
    c.retries = static_cast<int>(v);
  }
  return c;
}

bool whole_run(const std::vector<GameSummary>& games) noexcept {
  if (games.size() != kGames) return false;
  for (std::size_t i = 0; i < games.size(); ++i) {
    if (games[i].game != static_cast<std::uint64_t>(i)) return false;
  }
  return true;
}

std::string nm16_lines(const std::vector<GameSummary>& games, bool combined) {
  std::uint64_t verdicts = 0;
  std::uint64_t caps = 0;
  std::uint64_t undecided = 0;
  std::uint64_t faults = 0;
  for (const GameSummary& g : games) {
    if (g.end == EndKind::Mate || g.end == EndKind::Stalemate) ++verdicts;
    if (g.end == EndKind::CapTurns || g.end == EndKind::CapBoards) ++caps;
    if (g.end == EndKind::Undecided) ++undecided;
    if (g.end == EndKind::Fault) ++faults;
  }
  const bool met = exit_status(games) == 0;
  std::string out = "nm16: " + u(games.size()) + " of " + u(kGames) + " games: " + u(verdicts) + " verdicts, " + u(caps) + " at the cap, " +
                    u(undecided) + " undecided, " + u(faults) + " faults: ";
  if (combined) out += whole_run(games) ? "the whole run; " : "not the whole run; ";
  out += met ? "every game played ended in a verdict or at the cap" : "NOT MET";
  out += "\n";
  for (const GameSummary& g : games) {
    if (!g.fault.empty()) out += "fault: game " + u(g.game) + ": " + g.fault + "\n";
    if (g.end == EndKind::Undecided) out += "undecided: game " + u(g.game) + " (" + g.record.substr(0, g.record.find(" | opening")) + ")\n";
  }
  return out;
}

int combined_exit_status(const std::vector<GameSummary>& games) noexcept {
  if (!whole_run(games)) return 1;
  return exit_status(games);
}

int run_program(const std::vector<std::string>& args, std::ostream& out, std::ostream& err, const Seams& seams) {
  try {
    const Options o = read_options(args);
    if (o.help) {
      out << kUsage;
      return 0;
    }
    if (!o.combine.empty()) return combine(o, out);
    return run(o, out, seams);
  } catch (const std::exception& e) {
    out.flush();
    err << "fractal-selfplay: " << e.what() << "\n";
    err.flush();
    return 2;
  }
}

}  // namespace fractal::selfplay

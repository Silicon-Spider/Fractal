// Fractal - tools/bench/selfplay_run.cpp
//
// The program `fractal-selfplay` as a function of the library (tools/bench/selfplay.hpp, its
// header comment's "A run's output", "Jobs", "The journal", "Rechecks from files" and "Combined
// runs"), so that Fractal's suite runs it with arguments in, text out and the exit status back
// (tests/test_selfplay.cpp); and the reading and combining of runs' output.
// tools/bench/fractal_selfplay.cpp is its `main`. New code written for Fractal, from the spec's text,
// the delegate's decisions and the session's design brief. It implements no rule and reads no clock in
// any decision: the seconds it prints are for scale.
//
//   fractal-selfplay [--games LIST | --slice] [--jobs J] [--journal FILE] [--progress]
//                    [--records DIR] [--split FILE] [--variants FILE]
//                    [--seed S] [--nodes N] [--cap-turns T] [--cap-boards B] [--retries R]
//                    [--hash MIB] [--evalfile PATH] [--cross-check-nodes N] [--recheck-nodes N]
//                    [--no-recheck] [--second-check-nodes N] [--turn-finder off|after|before]
//                    [--quiescence-generator-nodes N] [--commit TEXT] [--machine TEXT]
//   fractal-selfplay [--records DIR [--split FILE] [--variants FILE]] --combine FILE [FILE ...]
//   fractal-selfplay [--games LIST] [--recheck-nodes N] [--jobs J] [--progress]
//                    [--records DIR [--split FILE] [--variants FILE]] --recheck FILE [FILE ...]
//
// THE WHOLE RUN by one command, which may be stopped and given again as often as need be:
//   fractal-selfplay --records build/t0db --no-recheck --jobs 4 --journal run.journal --progress
//                    --commit "$(git rev-parse --short HEAD)" > run.txt
//   fractal-selfplay --records build/t0db --jobs 4 --recheck run.txt
//
// GAMES: 0 to 999 by default; --games A..B a range, B included, or a list of ranges and single games
// (6..7,22..23,40; each game is the same in any run, so a run may also be cut into several and
// combined); --slice the 40 games with
// g mod 25 == 0 (CI's run, the delegate's condition 12). Games 800 to 999 need --records, the
// directory of the t0database records (build/t0db, written by data/t0database/to_5dpgn.py),
// loaded whenever any game of the run is one of them; --split and --variants default to
// data/splits/t0database-nd8.tsv and data/t0database/variants.tsv, relative to the directory the
// tool runs in. --hash is range-checked against what the engine accepts (Hash's range), and each of
// --jobs' threads has a table of that size. --commit and --machine are one line of text each. No flag
// may be given twice. Every argument after --combine is a file, so --records comes before it: with it
// the games that start from a t0database record are replayed too, without it they are counted as not
// replayed. Every argument after --recheck is a file too.

#include <algorithm>
#include <array>
#include <chrono>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#endif

#include "fractal/engine.hpp"
#include "fractal/relations.hpp"
#include "fractal/search.hpp"
#include "selfplay.hpp"

namespace fractal::selfplay {

namespace {

const char* const kUsage =
    "fractal-selfplay: NM16's self-play games (tools/bench/selfplay.hpp).\n"
    "  --games LIST          ranges A..B, B included, and single games, in order: 6..7,22..23,40\n"
    "                        (default 0..999)\n"
    "  --slice               the 40 games with g mod 25 == 0 (CI's run)\n"
    "  --jobs J              threads that play, 1 to 256, each with its own engine and table (default 1);\n"
    "                        the output is the same for every J but for the seconds\n"
    "  --journal FILE        each game's line is added to FILE as the game ends; if FILE is there the run\n"
    "                        goes on from it: its settings must be the same, and only the games it lacks\n"
    "                        are played\n"
    "  --progress            what each game is doing, on the error stream\n"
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
    "  --second-check-nodes N  the naive detector's budget at a verdict (default 1000000; 0: no second check)\n"
    "  --turn-finder WHEN    the search's turn finder: off, after (default: the detector stopped) or before (it)\n"
    "  --quiescence-generator-nodes N  a quiescence node's generator budget (default 0: the generator's)\n"
    "  --commit TEXT         the commit, printed in the header\n"
    "  --machine TEXT        the machine and CPU, printed in the header\n"
    "  --combine FILE ...    runs' whole output, combined: the records replayed (t0database starts with\n"
    "                        --records before it), the tables, the checksums and NM16's lines; no\n"
    "                        game is played, and a run's settings given beside it are not read\n"
    "  --recheck FILE ...    runs' whole output or journals: each undecided game's last position, rebuilt\n"
    "                        from its record, rechecked under --recheck-nodes; --games, --jobs, --progress\n"
    "                        and, for t0database starts, --records apply, given before it; a game\n"
    "                        --games names that no file holds is passed over\n"
    "No flag may be given twice.\n"
    "Exit status: 0 when every game ended in a verdict or at the cap with no fault (and, combined,\n"
    "the games are the whole run); for --recheck, when each recheck had an answer; 1 otherwise; 2 on an\n"
    "error of the run.\n";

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

// The turn finder's use, by its name (turn_finder_use_name).
TurnFinderUse finder_use(std::string_view text) {
  for (const TurnFinderUse use : {TurnFinderUse::Off, TurnFinderUse::AfterDetector, TurnFinderUse::BeforeDetector}) {
    if (text == turn_finder_use_name(use)) return use;
  }
  throw std::invalid_argument("--turn-finder wants off, after or before, not '" + std::string(text) + "'");
}

constexpr std::uint64_t kMostJobs = 256;

struct Options {
  Settings settings;
  GameRange range = game_range(0, kGames - 1, false);
  bool games_given = false;  // --games
  std::size_t jobs = 1;
  std::string journal;
  bool progress = false;
  bool help = false;
  std::string records;
  std::string split = "data/splits/t0database-nd8.tsv";
  std::string variants = "data/t0database/variants.tsv";
  std::string commit = "(not given)";
  std::string machine = "(not given)";
  std::vector<std::string> combine;
  std::vector<std::string> recheck;
};

Options read_options(const std::vector<std::string>& args) {
  Options o;
  std::set<std::string_view> given;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view flag = args[i];
    if (flag == "--help" || flag == "-h") {
      o.help = true;
      return o;
    }
    // The second of two would silently win.
    if (!given.insert(flag).second) throw std::invalid_argument(std::string(flag) + " is given twice");
    if (flag == "--slice") {
      o.range = game_range(0, kGames - 1, true);
      continue;
    }
    if (flag == "--no-recheck") {
      o.settings.recheck = false;
      continue;
    }
    if (flag == "--progress") {
      o.progress = true;
      continue;
    }
    if (flag == "--combine" || flag == "--recheck") {
      std::vector<std::string>& files = flag == "--combine" ? o.combine : o.recheck;
      for (++i; i < args.size(); ++i) {
        if (args[i].starts_with("--")) {
          throw std::invalid_argument(std::string(flag) + ": every argument after it is a file; put " + args[i] + " before it");
        }
        files.push_back(args[i]);
      }
      if (files.empty()) throw std::invalid_argument(std::string(flag) + ": at least one file must follow");
      break;
    }
    if (i + 1 >= args.size()) throw std::invalid_argument(std::string(flag) + ": a value must follow (--help lists the options)");
    const std::string_view value = args[++i];
    if (flag == "--games") {
      o.range = game_list(value);
      o.games_given = true;
    } else if (flag == "--jobs") {
      o.jobs = static_cast<std::size_t>(number(flag, value, 1, kMostJobs));
    } else if (flag == "--journal") {
      if (value.empty()) throw std::invalid_argument("--journal wants a file");
      o.journal = value;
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
    } else if (flag == "--second-check-nodes") {
      o.settings.second_check_nodes = number(flag, value, 0, std::uint64_t{1} << 50);
    } else if (flag == "--turn-finder") {
      o.settings.turn_finder = finder_use(value);
    } else if (flag == "--quiescence-generator-nodes") {
      o.settings.quiescence_generator_nodes = number(flag, value, 0, std::uint64_t{1} << 50);
    } else if (flag == "--commit" || flag == "--machine") {
      // Each is printed on a line of its own, which --combine and the journal read back.
      if (value.find_first_of("\r\n") != std::string_view::npos) throw std::invalid_argument(std::string(flag) + " wants one line of text");
      (flag == "--commit" ? o.commit : o.machine) = value;
    } else {
      throw std::invalid_argument(std::string(flag) + ": not an option (--help lists them)");
    }
  }
  if (given.contains("--slice") && o.games_given) throw std::invalid_argument("--slice and --games exclude each other");
  // A flag that would do nothing is refused, not ignored (but for the settings beside --combine, which has
  // always ignored them; --help says so).
  const std::set<std::string_view> with_recheck = {"--recheck", "--games", "--recheck-nodes", "--jobs",
                                                   "--progress", "--records", "--split", "--variants"};
  for (const std::string_view flag : given) {
    if (!o.recheck.empty() && !with_recheck.contains(flag)) {
      throw std::invalid_argument(std::string(flag) + " does not go with --recheck, whose files say what was played");
    }
    if (!o.combine.empty() &&
        (flag == "--games" || flag == "--slice" || flag == "--jobs" || flag == "--journal" || flag == "--progress")) {
      throw std::invalid_argument(std::string(flag) + " does not go with --combine, which plays nothing");
    }
  }
  return o;
}

// The second check's two budgets.
std::string second_check_text(const Settings& s) { return u(s.second_check_nodes) + " nodes and " + u(kSecondCheckStored) + " positions"; }

// Milliseconds for the seconds printed (for scale; in no decision): the seam's clock, or the
// steady clock.
std::int64_t now_ms(const Seams& seams) {
  if (seams.clock_ms) return seams.clock_ms();
  const std::chrono::steady_clock::duration since = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
}

std::string file_text(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open " + path);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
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

// Writes out what is held, and throws when anything written did not reach the output: a run whose
// lines are lost is an error of the run, never a success.
void flush_output(std::ostream& out) {
  out.flush();
  if (!out) throw std::runtime_error("cannot write the output");
}

// The records setting of a run that loaded the record games of `sources`.
std::string records_setting(const Sources& sources) {
  std::string numbers;
  for (const RecordGame& r : sources.records) numbers += std::to_string(r.number) + "\n";
  return u(sources.records.size()) + " record games, FNV-1a 64 " + u(fnv1a(numbers)) + " of their numbers";
}

// Loads the record games the options name; an error when none is there.
void load_record_games(Sources& sources, const Options& o) {
  load_records(sources, o.records, o.split, o.variants);
  if (sources.records.empty()) throw std::runtime_error("no record game was loaded from " + o.records);
}

const std::string& setting_value(const RunOutput& r, std::string_view key) {
  for (const Setting& s : r.settings) {
    if (s.key == key) return s.value;
  }
  throw std::runtime_error(r.name + ": no setting '" + std::string(key) + "'");
}

// The record games a t0database start is rebuilt from must be the run's own, or it is another start.
void hold_sources(const RunOutput& r, const Sources& sources) {
  const std::string& records = setting_value(r, "records");
  if (!sources.records.empty() && records != "none" && records != records_setting(sources)) {
    throw std::runtime_error(r.name + ": its records are '" + records + "', and --records gives '" + records_setting(sources) + "'");
  }
}

// Replays g, a game of r, and holds it to its line of data (selfplay.hpp, "Each record is replayed").
Replay replay_game(const RunOutput& r, const GameSummary& g, const Sources& sources) {
  const auto cap = [&r](std::string_view key) {
    const std::string& text = setting_value(r, key);
    const std::uint64_t v = whole_number(text, r.name + ": its setting " + std::string(key) + " cannot be read: '" + text + "'");
    return static_cast<int>(std::min<std::uint64_t>(v, INT32_MAX));
  };
  const int cap_turns = cap("cap_turns");
  const int cap_boards = cap("cap_boards");
  const std::string where = r.name + ": game " + u(g.game) + ": ";
  std::optional<Replay> replay;
  std::optional<std::string> wrong;
  try {
    replay.emplace(replay_record(g, sources));
    wrong = hold_replay(g, *replay, cap_turns, cap_boards);
  } catch (const std::exception& e) {
    throw std::runtime_error(where + e.what());
  }
  if (wrong) throw std::runtime_error(where + *wrong);
  return std::move(*replay);
}

// Replays the games of one run's output that can be; returns how many.
std::size_t replay_run(const RunOutput& r, const Sources& sources) {
  hold_sources(r, sources);
  std::size_t replayed = 0;
  for (const GameSummary& g : r.games) {
    if (!can_replay(g, sources)) continue;
    (void)replay_game(r, g, sources);
    ++replayed;
  }
  return replayed;
}

int combine(const Options& o, std::ostream& out) {
  std::vector<RunOutput> runs;
  for (const std::string& file : o.combine) runs.push_back(read_run_output(file, file_text(file)));
  const Combined c = combine_runs(runs);
  Sources sources = setup_sources();
  if (!o.records.empty()) load_record_games(sources, o);
  std::size_t replayed = 0;
  for (const RunOutput& r : runs) replayed += replay_run(r, sources);
  out << "fractal-selfplay --combine: " << runs.size() << " files, " << c.games.size() << " games\n";
  for (const RunOutput& r : runs) {
    out << "file " << r.name << ": " << r.games.size() << " games, " << r.range.words << "\n";
  }
  out << "replayed " << replayed << " of " << c.games.size()
      << " games from their records, every turn legal and every field a replay shows as written";
  if (replayed != c.games.size()) {
    out << "; " << c.games.size() - replayed << " not replayed: t0database starts, which need --records DIR before --combine";
  }
  out << "\n";
  for (const Setting& s : c.settings) out << setting_line(s) << "\n";
  if (!c.partly_held.empty()) {
    out << "settings not compared between every file: ";
    for (const auto& [key, held] : c.partly_held) out << key << " (held by " << held << " of " << runs.size() << "), ";
    out << "as a file written before a setting was does not hold it\n";
  }
  out << tables(c.games, sources.setup_names, c.retries) << checksum_lines(c.games) << check_lines(c.games) << nm16_lines(c.games, true);
  flush_output(out);
  return combined_exit_status(c.games);
}

// The header for people, then the settings and the range: what a run prints before its games.
std::string run_header(const Options& o, const Player& player, const Sources& sources, bool records_loaded) {
  const SearchOptions so = player.engine().search_options();
  const Settings& s = o.settings;
  std::string h;
  h += "fractal-selfplay: NM16's self-play games (tools/bench/selfplay.hpp)\n";
  h += "commit           " + o.commit + "\n";
  h += "machine          " + o.machine + " (not in any checksum)\n";
  h += "net              " + player.net_identity() + "\n";
  h += "seed             " + u(s.seed) + "\n";
  h += "games            " + o.range.words + " (" + u(o.range.games.size()) + " games)\n";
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
  h += "search options   turn finder " + std::string(turn_finder_use_name(so.turn_finder)) + ", quiescence generator nodes " +
       u(so.quiescence_generator_nodes) + " (0: the generator's); every option in the line `setting search`\n";
  h += "verdicts         cross-checked by the detector under " + u(s.cross_check_nodes) + " nodes, at a start as in a game\n";
  h += "second check     " +
       (s.second_check_nodes > 0
            ? "each verdict by the naive detector too, under " + second_check_text(s) + " held; its counts are after the checksums"
            : std::string("none (--second-check-nodes 0)")) +
       "\n";
  h += "undecided ends   " +
       (s.recheck ? "rechecked by the turn finder, then by the detector under " + u(s.recheck_nodes) + " nodes"
                  : std::string("not rechecked (--no-recheck)")) +
       "\n";
  if (records_loaded) {
    h += "records          " + o.records + ": " + u(sources.listed_start) + " start games listed, " + u(sources.listed_usable) + " usable, " +
         u(sources.other_setup) + " on another set-up, " + u(sources.absent) + " absent, " + u(sources.not_replayed) +
         " do not replay; " + u(sources.records.size()) + " record games (" + u(sources.held_out.size()) + " held-out games never drawn)\n";
  }
  for (const Setting& st : run_settings(player, s, o.commit, sources, records_loaded)) h += setting_line(st) + "\n";
  return h + o.range.line + "\n";
}

// ---- A run's text read, a whole output or a journal: its settings and its lines of data, each held
// as it is read. `what` is what the text must be, for the errors.
struct RunReader {
  std::string name;
  std::string what;
  std::map<std::string, std::string> seen;

  std::runtime_error bad(const std::string& why) const { return std::runtime_error(name + ": " + what + ": " + why); }

  void setting(std::string_view line) {
    const std::string_view rest = line.substr(8);
    const std::size_t space = rest.find(' ');
    if (space == std::string_view::npos) throw bad("a setting line with no value: '" + std::string(line) + "'");
    const std::string key(rest.substr(0, space));
    const std::vector<std::string>& keys = setting_keys();
    if (std::find(keys.begin(), keys.end(), key) == keys.end()) throw bad("an unknown setting '" + key + "'");
    if (!seen.emplace(key, std::string(rest.substr(space + 1))).second) throw bad("the setting '" + key + "' twice");
  }

  // The settings read, in setting_keys' order; with `all`, an error when one that every run holds is not there.
  std::vector<Setting> settings(bool all) const {
    std::vector<Setting> out;
    for (const std::string& k : setting_keys()) {
      const auto it = seen.find(k);
      if (it != seen.end()) {
        out.push_back({k, it->second});
      } else if (all && !setting_optional(k)) {
        throw bad("no setting '" + k + "'");
      }
    }
    return out;
  }

  // The game of a line of data; nothing for a line that is not one.
  std::optional<GameSummary> game(std::string_view line) const {
    try {
      return parse_data(line);
    } catch (const std::exception& e) {
      throw bad(e.what());
    }
  }

  // The records setting, for a text whose last game is `last`: a game of 800 or more is a t0database
  // start, so the run that played it loaded the records, and its setting has the load's form. Any
  // other text's is that form or "none".
  void hold_records(std::uint64_t last) const {
    const std::string& records = seen.at("records");
    if (last >= kSetUpGames && !loaded_records_form(records)) {
      throw bad("its range holds game " + u(last) + ", a t0database start, but its setting records is '" + records +
                "', not a load's 'N record games, FNV-1a 64 H of their numbers'");
    }
    if (records != "none" && !loaded_records_form(records)) {
      throw bad("its setting records is '" + records + "', neither 'none' nor a load's 'N record games, FNV-1a 64 H of their numbers'");
    }
  }

  // Holds a game to what its number and the run's settings give it: its kind and set-up, its starts
  // refused, and its nodes, a budget of game_budgets: the setting itself for games 0 to 15, the jitter
  // its seed draws for the others.
  void hold_game(const GameSummary& g) const {
    const std::string game = "game " + u(g.game);
    const std::uint64_t seed = whole_number(seen.at("seed"), name + ": " + what + ": its setting seed cannot be read");
    const std::uint64_t nodes = whole_number(seen.at("nodes"), name + ": " + what + ": its setting nodes cannot be read");
    const SourceKind kind = source_kind(g.game);
    const int setup = kind == SourceKind::Record ? -1 : static_cast<int>(g.game % static_cast<std::uint64_t>(kSetUps));
    if (g.kind != kind || g.setup != setup) {
      const auto one = [](SourceKind k, int at) { return std::string(source_kind_name(k)) + " and set-up " + std::to_string(at); };
      throw bad(game + " is given as " + one(g.kind, g.setup) + ", and its number makes it " + one(kind, setup));
    }
    std::uint64_t refused = 0;
    for (const std::uint64_t n : g.refused) {
      if (n > static_cast<std::uint64_t>(kMostRefusals)) throw bad(game + " counts more starts refused than a run allows");
      refused += n;
    }
    if (refused > static_cast<std::uint64_t>(kMostRefusals)) throw bad(game + " counts more starts refused than a run allows");
    // A set-up start refused is an error of the run, so a game of 0 to 15 never counts one.
    if (g.game < kPlainGames && refused > 0) {
      throw bad(game + " is a set-up game, whose start a run never refuses, but its line counts " + u(refused) + " refused");
    }
    const std::vector<std::uint64_t> budgets = game_budgets(seed, nodes, g.game, refused);
    if (std::find(budgets.begin(), budgets.end(), g.nodes) == budgets.end()) {
      std::string allowed;
      for (const std::uint64_t one : budgets) allowed += (allowed.empty() ? "" : " or ") + u(one);
      throw bad(game + " was searched at " + u(g.nodes) + " nodes, but its run's settings (seed " + u(seed) + ", nodes " + u(nodes) +
                ") give it " + allowed);
    }
  }
};

// ---- The journal (selfplay.hpp, "The journal").

// A journal's text, read: its settings and games as a run's output holds them, the games in the order
// they ended; the bytes of its whole lines; and what follows its last newline.
struct JournalText {
  RunOutput run;
  std::size_t whole = 0;
  std::string cut;
};

JournalText read_journal(const std::string& name, std::string_view text) {
  JournalText j;
  j.run.name = name;
  j.run.range.words = "a journal";
  RunReader reader{name, "not a run's journal", {}};
  const std::size_t last = text.rfind('\n');
  j.whole = last == std::string_view::npos ? 0 : last + 1;
  j.cut = std::string(text.substr(j.whole));
  std::set<std::uint64_t> games;
  for (const std::string& line : lines_of(text.substr(0, j.whole))) {
    if (line.starts_with("setting ")) {
      if (!games.empty()) throw reader.bad("a setting after a game: '" + line + "'");
      reader.setting(line);
      continue;
    }
    std::optional<GameSummary> g = reader.game(line);
    if (!g) throw reader.bad("a line that is neither a setting nor a game's line of data: '" + line + "'");
    if (games.empty()) (void)reader.settings(true);  // they come first, all of them
    if (data_line(*g) != line) throw reader.bad("game " + u(g->game) + "'s line is not written as a run writes it: '" + line + "'");
    reader.hold_game(*g);
    if (!games.insert(g->game).second) throw reader.bad("game " + u(g->game) + " appears twice");
    j.run.games.push_back(std::move(*g));
  }
  if (!games.empty()) reader.hold_records(*games.rbegin());
  j.run.settings = reader.settings(false);
  return j;
}

// A run's journal: what an earlier part of the run left in it, and the lines added as games end.
class Journal {
 public:
  // Reads `path`, if it is there, and holds its games to a run over `range`. Throws when it is not such
  // a run's; the file is as it was until open().
  Journal(const std::string& path, const GameRange& range, const Sources& sources) : path_(path) {
    std::string text;
    if (std::filesystem::exists(std::filesystem::path(path))) {
      if (!std::filesystem::is_regular_file(std::filesystem::path(path))) throw std::runtime_error("the journal " + path + " is not a file");
      text = file_text(path);
      // A read that fell short would look like a line cut by a stop, and what it missed be cut off.
      if (text.size() != std::filesystem::file_size(path)) throw std::runtime_error("cannot read the whole of the journal " + path);
    }
    was_ = read_journal(path, text);
    for (const GameSummary& g : was_.run.games) {
      if (!std::binary_search(range.games.begin(), range.games.end(), g.game)) {
        throw std::runtime_error(path + ": a journal with game " + u(g.game) + ", which is not among this run's games, " + range.words);
      }
    }
    if (!was_.run.games.empty()) (void)replay_run(was_.run, sources);
  }

  // Holds its settings to this run's, and opens it to be added to, a cut last line dropped. Throws, the
  // file as it was, when they differ.
  void open(const std::vector<Setting>& settings) {
    const std::vector<Setting>& theirs = was_.run.settings;
    std::size_t same = 0;
    for (const Setting& mine : settings) {
      const auto at = std::find_if(theirs.begin(), theirs.end(), [&mine](const Setting& s) { return s.key == mine.key; });
      if (at == theirs.end()) {
        if (!was_.run.games.empty()) throw std::runtime_error(path_ + ": a journal with no setting '" + mine.key + "', which this run has");
        continue;
      }
      if (at->value != mine.value) {
        throw std::runtime_error(path_ + ": a journal of other settings: " + mine.key + " is '" + at->value + "' there and '" + mine.value +
                                 "' in this run");
      }
      ++same;
    }
    const std::filesystem::path file(path_);
    // No buffer: a line cut short by a full disk would stay in one, and be written again, whole, when the
    // stream ends.
    file_.rdbuf()->pubsetbuf(nullptr, 0);
    if (same < settings.size()) {
      // Cut in its settings, or new: begun again. The cut line is a setting's start, or this is some
      // other file, whose text is not ours to drop.
      if (!setting_line(settings[same]).starts_with(was_.cut)) {
        throw std::runtime_error(path_ + ": not a run's journal: it ends in '" + was_.cut + "'");
      }
      file_.open(file, std::ios::binary | std::ios::trunc);
      for (const Setting& s : settings) file_ << setting_line(s) << "\n";
      flush();
      file_.close();
      file_.rdbuf()->pubsetbuf(nullptr, 0);
    } else if (!was_.cut.empty()) {
      std::filesystem::resize_file(file, was_.whole);
      dropped_ = was_.cut.size();
    }
    // Each line goes to the file's end, wherever another process may have put it: never over a game's.
    file_.open(file, std::ios::binary | std::ios::app);
    flush();
  }

  // The games it held when it was read.
  const std::vector<GameSummary>& held() const noexcept { return was_.run.games; }
  // The bytes of the last line that were dropped, cut by a stop.
  std::size_t dropped() const noexcept { return dropped_; }

  // Called under the run's lock, which `seams` are called under too.
  void add(const GameSummary& g, const Seams& seams) {
    if (seams.journal) seams.journal(g.game, file_);
    std::error_code unknown;
    const std::uintmax_t before = std::filesystem::file_size(path_, unknown);
    file_ << data_line(g) + "\n";
    file_.flush();
    if (file_) return;
    // What was written of the line is taken back, for the next one would join it; and the stream is made
    // fit for the games other threads are still playing.
    file_.clear();
    std::error_code left;
    if (!unknown) std::filesystem::resize_file(path_, before, left);
    // No later line may join a cut one: a journal that ends in one is gone on with, the cut line dropped.
    if (unknown || left) file_.close();
    throw_unwritten();
  }

 private:
  void flush() {
    file_.flush();
    if (!file_) throw_unwritten();
  }
  [[noreturn]] void throw_unwritten() const { throw std::runtime_error("cannot write the journal " + path_); }

  std::string path_;
  JournalText was_;
  std::ofstream file_;
  std::size_t dropped_ = 0;
};

// ---- The threads of a run (selfplay.hpp, "Jobs").

// `f` called under `lock`; an empty `f` stays empty.
template <class R, class... A>
void put_under(std::mutex& lock, std::function<R(A...)>& f) {
  if (!f) return;
  f = [&lock, inner = std::move(f)](A... a) -> R {
    const std::lock_guard<std::mutex> held(lock);
    return inner(std::forward<A>(a)...);
  };
}

// The seams, each called under `lock`. Every member by name, so that a seam added does not compile
// here until it is put under it too (the journal's is called where the lock is held already).
Seams under_lock(Seams seams, std::mutex& lock) {
  auto& [engine, engine_turn, submission, cross_check, second_check, recheck_finder, recheck_detector, journal, end_record,
         clock_ms] = seams;
  auto& [clock_us, on_thread, on_thread_end, search_options] = engine;
  put_under(lock, clock_us);
  put_under(lock, on_thread);
  put_under(lock, on_thread_end);
  put_under(lock, search_options);
  put_under(lock, engine_turn);
  put_under(lock, submission);
  put_under(lock, cross_check);
  put_under(lock, second_check);
  put_under(lock, recheck_finder);
  put_under(lock, recheck_detector);
  put_under(lock, end_record);
  put_under(lock, clock_ms);
  (void)journal;
  return seams;
}

// The items 0 .. done.size() - 1 of a run, those not `done` worked on by `jobs` threads that take them
// in the order `order`, and every item's text written to `out` in the items' own order, flushed item by
// item: each as soon as it and all before it are done. `work(thread, item)` is called outside the lock,
// `text(item)` under it. What throws stops the giving out; the items being worked on are finished, and
// then all that threw is thrown as one error.
void share_out(std::ostream& out, std::mutex& lock, std::vector<bool> done, const std::vector<std::size_t>& order, std::size_t jobs,
               const std::function<void(std::size_t thread, std::size_t item)>& work, const std::function<std::string(std::size_t item)>& text) {
  std::size_t given = 0;
  std::size_t written = 0;
  std::vector<std::string> failures;
  const auto write_done = [&]() {
    for (; written < done.size() && done[written]; ++written) {
      out << text(written);
      flush_output(out);
    }
  };
  const auto fail = [&](const std::string& why) {
    const std::lock_guard<std::mutex> held(lock);
    if (std::find(failures.begin(), failures.end(), why) == failures.end()) failures.push_back(why);
  };
  const auto thread = [&](std::size_t mine) {
    while (true) {
      std::size_t item = 0;
      {
        const std::lock_guard<std::mutex> held(lock);
        if (!failures.empty() || given == order.size()) return;
        item = order[given++];
      }
      try {
        work(mine, item);
        const std::lock_guard<std::mutex> held(lock);
        done[item] = true;
        write_done();
      } catch (const std::exception& e) {
        fail(e.what());
      } catch (...) {
        fail("something that is no exception of the standard library was thrown");
      }
    }
  };
  write_done();
  if (jobs <= 1) {
    thread(0);
  } else {
    std::vector<std::thread> threads;
    try {
      for (std::size_t i = 0; i < jobs; ++i) threads.emplace_back(thread, i);
    } catch (const std::exception& e) {
      fail(std::string("cannot start a thread: ") + e.what());
    }
    for (std::thread& t : threads) t.join();
  }
  if (failures.empty()) return;
  std::string all;
  for (const std::string& f : failures) all += (all.empty() ? "" : "; and ") + f;
  throw std::runtime_error(all);
}

// How many threads `items` pieces of work want of the `jobs` asked for.
std::size_t threads_for(std::size_t jobs, std::size_t items) { return std::max<std::size_t>(1, std::min(jobs, items)); }

// The pieces on the boards a game's set-up starts with; for a t0database start, on the first record
// game's.
std::size_t start_pieces(std::uint64_t game, const Sources& sources) {
  if (source_kind(game) == SourceKind::Record) return sources.records.at(0).start.multiverse().piece_count();
  return sources.setups.at(static_cast<std::size_t>(game % static_cast<std::uint64_t>(kSetUps))).turn_start.multiverse().piece_count();
}

// The lines of progress, on the error stream; empty when they are not asked for.
Progress progress_to(std::ostream& err, std::mutex& lock, bool wanted) {
  if (!wanted) return {};
  return [&err, &lock](const std::string& line) {
    const std::lock_guard<std::mutex> held(lock);
    err << "progress: " + line + "\n";
    err.flush();
  };
}

int run(const Options& o, std::ostream& out, std::ostream& err, const Seams& given_seams) {
  const std::vector<std::uint64_t>& wanted = o.range.games;
  Sources sources = setup_sources();
  // Any game of the range a t0database start: the games are in order, so the last is the test.
  const bool needs_records = !wanted.empty() && wanted.back() >= kSetUpGames;
  if (needs_records) {
    if (o.records.empty()) throw std::invalid_argument("games 800 to 999 need --records DIR");
    load_record_games(sources, o);
  }
  std::optional<Journal> journal;
  if (!o.journal.empty()) journal.emplace(o.journal, o.range, sources);
  // The one lock: of the output, the journal, the progress and the seams.
  std::mutex lock;
  const Seams seams = under_lock(given_seams, lock);
  const Progress progress = progress_to(err, lock, o.progress);
  std::vector<std::unique_ptr<Player>> players;
  players.push_back(std::make_unique<Player>(o.settings, sources, seams, progress));

  // What the journal holds is done already.
  std::vector<GameSummary> games(wanted.size());
  std::vector<bool> done(wanted.size(), false);
  if (journal) {
    journal->open(run_settings(*players.front(), o.settings, o.commit, sources, needs_records));
    for (const GameSummary& g : journal->held()) {
      const auto at = static_cast<std::size_t>(std::lower_bound(wanted.begin(), wanted.end(), g.game) - wanted.begin());
      games[at] = g;
      done[at] = true;
    }
    err << "fractal-selfplay: the journal " << o.journal << " holds " << journal->held().size() << " of the run's " << wanted.size() << " games";
    if (journal->dropped() > 0) err << "; its last line, cut after " << journal->dropped() << " bytes, is dropped";
    err << "\n";
    err.flush();
  }
  out << run_header(o, *players.front(), sources, needs_records);
  flush_output(out);

  std::vector<std::size_t> order;
  for (std::size_t i = 0; i < wanted.size(); ++i) {
    if (!done[i]) order.push_back(i);
  }
  if (o.jobs > 1 && journal) {
    std::stable_sort(order.begin(), order.end(), [&wanted, &sources](std::size_t a, std::size_t b) {
      return start_pieces(wanted[a], sources) > start_pieces(wanted[b], sources);
    });
  }
  const std::size_t jobs = threads_for(o.jobs, order.size());
  while (players.size() < jobs) players.push_back(std::make_unique<Player>(o.settings, sources, seams, progress));
  const std::int64_t began = now_ms(seams);
  share_out(
      out, lock, std::move(done), order, jobs,
      [&](std::size_t thread, std::size_t i) {
        GameSummary g = players[thread]->play(wanted[i]);
        const std::lock_guard<std::mutex> held(lock);
        if (journal) journal->add(g, given_seams);
        games[i] = std::move(g);
      },
      [&](std::size_t i) { return game_line(games[i], sources.setup_names) + "\n" + data_line(games[i]) + "\n"; });
  out << tables(games, sources.setup_names, players.front()->engine().root_detector_retries()) << checksum_lines(games) << check_lines(games);
  out << "seconds          " << seconds_text(now_ms(seams) - began) << " (for scale only)\n";
  out << nm16_lines(games, false) << closing_line(games.size()) << "\n";
  flush_output(out);
  return exit_status(games);
}

// ---- Rechecks from files (selfplay.hpp, "Rechecks from files").

// What had stopped an undecided root, for its line; nothing when its line of data does not say.
std::string root_stop_text(const GameSummary& g) {
  if (!g.root_stop) return {};
  return "; the root's detector stopped by " + std::string(budget_stop_name(g.root_stop->detector)) + " after " + u(g.root_stop->calls) +
         " calls, its generator by " + generator_stop_name(g.root_stop->generator);
}

// One undecided game to recheck: its file, its line, its last position, and the first game to recheck
// whose turns are the same (itself when no earlier one's are).
struct Undecided {
  const RunOutput* file;
  const GameSummary* game;
  t5d::GameState last;
  std::size_t same;
  Recheck found;
  std::int64_t milliseconds = 0;
};

int recheck_files(const Options& o, std::ostream& out, std::ostream& err, const Seams& given_seams) {
  std::vector<RunOutput> runs;
  for (const std::string& file : o.recheck) {
    const std::string text = file_text(file);
    runs.push_back(text.starts_with("setting ") ? read_journal(file, text).run : read_run_output(file, text));
    runs.back().games = in_game_order(std::move(runs.back().games));
  }
  Sources sources = setup_sources();
  if (!o.records.empty()) load_record_games(sources, o);
  // Every last position, before the first recheck: a file that is refused costs nothing.
  std::vector<Undecided> all;
  std::map<std::string_view, std::size_t> first;
  std::size_t games = 0;
  std::size_t undecided = 0;
  std::string files;
  for (const RunOutput& r : runs) {
    std::size_t here = 0;
    for (const GameSummary& g : r.games) {
      if (g.end != EndKind::Undecided) continue;
      ++here;
      if (o.games_given && !std::binary_search(o.range.games.begin(), o.range.games.end(), g.game)) continue;
      if (!can_replay(g, sources)) {
        throw std::invalid_argument(r.name + ": game " + u(g.game) + " starts from a t0database record: --records DIR is needed, before --recheck");
      }
      hold_sources(r, sources);
      const std::size_t same = first.try_emplace(game_text(g.record), all.size()).first->second;
      all.push_back({&r, &g, replay_game(r, g, sources).last, same, {}, 0});
    }
    files += "file " + r.name + ": " + u(r.games.size()) + " games, " + r.range.words + ", " + u(here) + " undecided\n";
    games += r.games.size();
    undecided += here;
  }
  out << "fractal-selfplay --recheck: " << runs.size() << " files, " << games << " games, " << undecided << " undecided, " << all.size()
      << " to recheck" << (o.games_given ? " (of " + o.range.words + ")" : std::string()) << "\n"
      << files << "rechecks         by the turn finder, then by the detector under " << o.settings.recheck_nodes << " nodes\n";
  flush_output(out);

  std::mutex lock;
  const Seams seams = under_lock(given_seams, lock);
  const Progress progress = progress_to(err, lock, o.progress);
  std::vector<bool> done(all.size(), false);
  std::vector<std::size_t> order;
  for (std::size_t i = 0; i < all.size(); ++i) {
    done[i] = all[i].same != i;
    if (!done[i]) order.push_back(i);
  }
  const auto name = [](const Undecided& p) { return "game " + u(p.game->game) + " of " + p.file->name; };
  share_out(
      out, lock, std::move(done), order, threads_for(o.jobs, order.size()),
      [&](std::size_t, std::size_t i) {
        Undecided& p = all[i];
        const std::uint64_t game = p.game->game;
        if (progress) progress(name(p) + ": the recheck begins");
        const std::int64_t began = now_ms(seams);
        RecheckSeams steps;
        if (seams.recheck_finder) steps.finder = [&seams, game](FoundTurn& f) { seams.recheck_finder(game, f); };
        if (seams.recheck_detector) steps.detector = [&seams, game](t5d::MateResult& m) { seams.recheck_detector(game, m); };
        p.found = recheck_position(p.last, o.settings.recheck_nodes, steps);
        p.milliseconds = now_ms(seams) - began;
        if (progress) progress(name(p) + ": the recheck ends: " + p.found.text + ", " + seconds_text(p.milliseconds) + " s");
      },
      [&](std::size_t i) {
        const Undecided& p = all[i];
        const Undecided& asked = all[p.same];
        const GameSummary& g = *p.game;
        std::string line = "recheck: " + name(p) + " (" + g.record.substr(0, g.record.find(" | opening")) + "), T " + std::to_string(g.turns) +
                           ", boards " + std::to_string(g.boards) + ", timelines " + std::to_string(g.timelines) + ": " + asked.found.text + "; ";
        line += p.same == i ? seconds_text(p.milliseconds) + " s" : "the answer of " + name(asked) + ", the same game";
        line += root_stop_text(g);
        if (!g.recheck.empty()) line += "; the file's own recheck: " + g.recheck;
        return line + "\n";
      });
  std::array<std::uint64_t, 4> answers{};
  for (const Undecided& p : all) ++answers[static_cast<std::size_t>(all[p.same].found.answer)];
  const auto count = [&answers](RecheckAnswer a) { return u(answers[static_cast<std::size_t>(a)]); };
  out << "rechecked " << all.size() << " games: " << count(RecheckAnswer::TurnExists) << " have a turn, " << count(RecheckAnswer::None)
      << " proven to have none, " << count(RecheckAnswer::Stopped) << " stopped too, " << count(RecheckAnswer::Failed) << " failed\n";
  flush_output(out);
  return answers[static_cast<std::size_t>(RecheckAnswer::Stopped)] + answers[static_cast<std::size_t>(RecheckAnswer::Failed)] == 0 ? 0 : 1;
}

}  // namespace

const std::vector<std::string>& setting_keys() {
  static const std::vector<std::string> keys = {"commit",   "net",          "seed",       "cap_turns",        "cap_boards",
                                                "nodes",    "jitter",       "openings",   "retries",          "generator_budget",
                                                "detector_budget", "threads", "hash",     "cross_check_nodes", "recheck",
                                                "second_check", "search", "records"};
  return keys;
}

bool setting_optional(std::string_view key) noexcept { return key == "second_check" || key == "search"; }

std::string search_options_text(const SearchOptions& options) {
  // Every member by name, so that an option added to SearchOptions does not compile here until it
  // is written below or named among those left out: two searches that differ must not read the same.
  const auto& [generator_nodes, generator_stored, detector_nodes, detector_stored, root_detector_retries, turn_finder, turn_finder_conflicts,
               turn_finder_nodes, quiescence_generator_nodes, candidate_limit, node_limit, eval_cache, evaluator, table_entries,
               hint_replay, aspiration_delta, aspiration_depth, aspiration_widenings, new_generation, deepen, pvs, quiescence_turns, quiescence_captures,
               quiescence_evasions, exchange_test, branches_last_root, branches_last_below, neutral_landing, neutral_optional, root_mate_check,
               root_mate_nodes, root_mate_stored, root_mate_total, history, killers,
               reverse_futility, null_move, iir, late_move_caps, lmr, rank_pruning,
               history_max, killer_moves, rfp_depth, rfp_margin, null_min_depth, null_base, null_divisor, null_min_pieces, iir_min_depth,
               late_move_cap, late_move_cap_pv_factor, rank_after, rank_base, rank_min_moves, lmr_min_depth, lmr_after, lmr_deep_depth,
               lmr_deep_after, lmr_r, lmr_deep_r, lmr_pv_less] = options;
  // Left out (selfplay.hpp): the evaluator's cache, its path and its counting, the node limit and
  // the table's generation.
  (void)eval_cache;
  (void)node_limit;
  (void)new_generation;
  std::string scope = scope_name(evaluator.scope);
  std::replace(scope.begin(), scope.end(), ' ', '-');
  std::ostringstream s;
  s << std::boolalpha << "generator_nodes=" << generator_nodes << " generator_stored=" << generator_stored << " detector_nodes=" << detector_nodes
    << " detector_stored=" << detector_stored << " root_detector_retries=" << root_detector_retries
    << " turn_finder=" << turn_finder_use_name(turn_finder) << " turn_finder_nodes=" << turn_finder_nodes
    << " turn_finder_conflicts=" << turn_finder_conflicts << " quiescence_generator_nodes=" << quiescence_generator_nodes
    << " candidate_limit=" << candidate_limit << " relation_scope=" << scope
    << " table_entries=" << table_entries << " hint_replay=" << hint_replay << " aspiration_delta=" << aspiration_delta
    << " aspiration_depth=" << aspiration_depth << " aspiration_widenings=" << aspiration_widenings << " deepen=" << deepen << " pvs=" << pvs
    << " quiescence_turns=" << quiescence_turns << " quiescence_captures=" << quiescence_captures << " quiescence_evasions=" << quiescence_evasions
    << " exchange_test=" << exchange_test << " branches_last_root=" << branches_last_root << " branches_last_below=" << branches_last_below
    << " neutral_landing=" << neutral_landing << " neutral_optional=" << neutral_optional
    << " root_mate_check=" << root_mate_check << " root_mate_nodes=" << root_mate_nodes << " root_mate_stored=" << root_mate_stored
    << " root_mate_total=" << root_mate_total
    << " history=" << history << " killers=" << killers << " reverse_futility=" << reverse_futility
    << " null_move=" << null_move << " iir=" << iir << " late_move_caps=" << late_move_caps << " lmr=" << lmr << " rank_pruning=" << rank_pruning
    << " history_max=" << history_max << " killer_moves=" << killer_moves << " rfp_depth=" << rfp_depth << " rfp_margin=" << rfp_margin
    << " null_min_depth=" << null_min_depth << " null_base=" << null_base << " null_divisor=" << null_divisor
    << " null_min_pieces=" << null_min_pieces << " iir_min_depth=" << iir_min_depth << " late_move_cap=" << late_move_cap[0] << "/"
    << late_move_cap[1] << "/" << late_move_cap[2] << "/" << late_move_cap[3] << " late_move_cap_pv_factor=" << late_move_cap_pv_factor
    << " rank_after=" << rank_after << " rank_base=" << rank_base << " rank_min_moves=" << rank_min_moves << " lmr_min_depth=" << lmr_min_depth
    << " lmr_after=" << lmr_after << " lmr_deep_depth=" << lmr_deep_depth << " lmr_deep_after=" << lmr_deep_after << " lmr_r=" << lmr_r
    << " lmr_deep_r=" << lmr_deep_r << " lmr_pv_less=" << lmr_pv_less;
  return s.str();
}

std::vector<Setting> run_settings(const Player& player, const Settings& settings, const std::string& commit, const Sources& sources,
                                  bool records_loaded) {
  const SearchOptions so = player.engine().search_options();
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
      {"second_check", settings.second_check_nodes > 0 ? second_check_text(settings) : std::string("off")},
      {"search", search_options_text(so)},
      {"records", records_loaded ? records_setting(sources) : std::string("none")},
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

GameRange game_range(std::uint64_t first, std::uint64_t last, bool slice) {
  return {range_games(first, last, slice), (slice ? "every 25th of " : "") + u(first) + ".." + u(last), range_line(first, last, slice)};
}

GameRange game_list(std::string_view text) {
  const std::string_view flag = "--games";
  std::vector<std::uint64_t> games;
  for (std::size_t at = 0; at <= text.size();) {
    const std::size_t comma = std::min(text.find(',', at), text.size());
    const std::string_view item = text.substr(at, comma - at);
    at = comma + 1;
    const std::size_t dots = item.find("..");
    const std::uint64_t first = number(flag, item.substr(0, dots), 0, kGames - 1);
    const std::uint64_t last = dots == std::string_view::npos ? first : number(flag, item.substr(dots + 2), 0, kGames - 1);
    if (first > last) throw std::invalid_argument("--games: A must not be above B in A..B, as in '" + std::string(item) + "'");
    if (!games.empty() && first <= games.back()) {
      throw std::invalid_argument("--games: '" + std::string(item) + "' after game " + u(games.back()) +
                                  ": the games must be in ascending order, each once");
    }
    for (std::uint64_t g = first; g <= last; ++g) games.push_back(g);
  }
  // Written back by its stretches of consecutive games.
  std::string words;
  std::size_t stretches = 0;
  for (std::size_t i = 0; i < games.size(); ++stretches) {
    std::size_t end = i + 1;
    while (end < games.size() && games[end] == games[end - 1] + 1) ++end;
    words += (words.empty() ? "" : ",") + u(games[i]) + (end - i > 1 ? ".." + u(games[end - 1]) : "");
    i = end;
  }
  if (stretches == 1) return game_range(games.front(), games.back(), false);
  std::string line = "range list " + words;
  return {std::move(games), std::move(words), std::move(line)};
}

RunOutput read_run_output(const std::string& name, std::string_view text) {
  RunOutput r;
  r.name = name;
  RunReader reader{name, "not one whole run's output", {}};
  const auto bad = [&reader](const std::string& why) { return reader.bad(why); };
  bool ranged = false;
  std::optional<std::uint64_t> complete;
  bool after_complete = false;
  std::vector<std::string> sums;  // its checksum lines, as printed
  for (const std::string& line : lines_of(text)) {
    if (complete && !line.empty()) after_complete = true;
    if (line.starts_with("checksum ") || line.starts_with("slice checksum ")) {
      sums.push_back(line);
    } else if (line.starts_with("setting ")) {
      reader.setting(line);
    } else if (line.starts_with("range list ")) {
      if (ranged) throw bad("two range lines");
      ranged = true;
      try {
        r.range = game_list(std::string_view(line).substr(11));
      } catch (const std::exception& e) {
        throw bad("a range line that cannot be read: '" + line + "': " + e.what());
      }
      // One way to write a list, so one stretch of games is never written as a list.
      if (r.range.line != line) throw bad("a range line not written as a run writes it: '" + line + "', for '" + r.range.line + "'");
    } else if (line.starts_with("range ")) {
      if (ranged) throw bad("two range lines");
      ranged = true;
      std::istringstream in{line.substr(6)};
      std::string a;
      std::string b;
      std::string kind;
      std::string extra;
      in >> a >> b >> kind;
      if (!in || (in >> extra) || (kind != "all" && kind != "slice")) throw bad("a range line that cannot be read: '" + line + "'");
      const std::uint64_t first = whole_number(a, name + ": a range line that cannot be read");
      const std::uint64_t last = whole_number(b, name + ": a range line that cannot be read");
      if (first > last || last >= kGames) throw bad("a range past the games: '" + line + "'");
      r.range = game_range(first, last, kind == "slice");
    } else if (line.starts_with("complete ")) {
      if (complete) throw bad("two closing lines");
      std::string_view n = std::string_view(line).substr(9);
      if (!n.ends_with(" games")) throw bad("a closing line that cannot be read: '" + line + "'");
      n.remove_suffix(6);
      complete = whole_number(n, name + ": a closing line that cannot be read");
    } else if (std::optional<GameSummary> g = reader.game(line)) {
      r.games.push_back(std::move(*g));
    }
  }
  r.settings = reader.settings(true);
  if (!ranged) throw bad("no range line");
  const std::vector<std::uint64_t>& want = r.range.games;
  reader.hold_records(want.empty() ? 0 : want.back());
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
  for (const GameSummary& g : r.games) reader.hold_game(g);
  return r;
}

Combined combine_runs(const std::vector<RunOutput>& runs) {
  if (runs.empty()) throw std::runtime_error("no run to combine");
  Combined c;
  // The common value of each setting, and the first file that holds it.
  std::map<std::string, std::pair<std::string, std::string>> common;
  std::map<std::string, std::size_t> held;
  for (const RunOutput& r : runs) {
    for (const Setting& mine : r.settings) {
      ++held[mine.key];
      const auto [at, fresh] = common.try_emplace(mine.key, mine.value, r.name);
      auto& [value, file] = at->second;
      if (fresh || mine.value == value) continue;
      if (mine.key == "records" && (mine.value == "none" || value == "none")) {
        if (value == "none") at->second = {mine.value, r.name};
        continue;
      }
      throw std::runtime_error("the runs' settings differ: " + mine.key + " is '" + value + "' in " + file + " and '" + mine.value + "' in " +
                               r.name);
    }
  }
  for (const std::string& key : setting_keys()) {
    const std::size_t n = held[key];
    if (n > 0) c.settings.push_back({key, common[key].first});
    if (n < runs.size() && setting_optional(key)) c.partly_held.emplace_back(key, n);
    if (n < runs.size() && !setting_optional(key)) throw std::runtime_error("no setting '" + key + "' in some run");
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
    // A game that holds a fault text is a fault, whatever its end; every other counts by its end.
    if (!g.fault.empty() || g.end == EndKind::Fault) {
      ++faults;
    } else if (g.end == EndKind::Mate || g.end == EndKind::Stalemate) {
      ++verdicts;
    } else if (g.end == EndKind::CapTurns || g.end == EndKind::CapBoards) {
      ++caps;
    } else {
      ++undecided;
    }
  }
  const bool met = exit_status(games) == 0;
  std::string out = "nm16: " + u(games.size()) + " of " + u(kGames) + " games: " + u(verdicts) + " verdicts, " + u(caps) + " at the cap, " +
                    u(undecided) + " undecided, " + u(faults) + " faults: ";
  if (combined) out += whole_run(games) ? "the whole run; " : "not the whole run; ";
  out += met ? "every game played ended in a verdict or at the cap" : "NOT MET";
  out += "\n";
  // The first game of each text from "source" on: a later one with the same text is the same game.
  std::map<std::string_view, std::uint64_t> first;
  for (const GameSummary& g : games) {
    const std::uint64_t same = first.try_emplace(game_text(g.record), g.game).first->second;
    if (g.end == EndKind::Undecided) {
      std::string why = root_stop_text(g);
      if (!g.recheck.empty()) why += "; recheck: " + g.recheck;
      if (same != g.game) why += "; the same game as " + u(same);
      out += (g.fault.empty() ? "undecided: game " + u(g.game) : "fault: game " + u(g.game) + ": " + g.fault + "; it ended undecided") + " (" +
             g.record.substr(0, g.record.find(" | opening")) + ")" + why + "\n";
    } else if (!g.fault.empty()) {
      out += "fault: game " + u(g.game) + ": " + g.fault;
      if (g.end != EndKind::Fault) out += "; its end stands: " + std::string(end_name(g.end));
      out += "\n";
    }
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
      flush_output(out);
      return 0;
    }
    if (!o.combine.empty()) return combine(o, out);
    if (!o.recheck.empty()) return recheck_files(o, out, err, seams);
    return run(o, out, err, seams);
  } catch (const std::exception& e) {
    out.flush();
    err << "fractal-selfplay: " << e.what() << "\n";
    err.flush();
    return 2;
  }
}

void hold_standard_streams() {
#if !defined(_WIN32)
  // What is opened has the lowest number free: 0, 1 and 2 are taken until none of them is.
  int fd = 0;
  while (fd >= 0 && fd <= STDERR_FILENO) fd = ::open("/dev/null", O_RDONLY);
  if (fd >= 0) ::close(fd);
#endif
}

}  // namespace fractal::selfplay

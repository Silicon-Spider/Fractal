// tools/bench/fractal_notation.cpp - fractal-notation: every recorded game written as the arguments
// of 5DUCI's `position` and read back (docs/SPEC.md 11, NE1; include/fractal/notation.hpp). New
// code, written for Fractal. It replays each record with the copied engine's 5dpgn reader, writes
// the game with Fractal's writer, reads the text with Fractal's reader, and holds the two to each
// other. It holds no rule of its own.
//
//   fractal-notation --records DIR [--stride S] [--games N]
//
// GAMES: the *.5dpgn records of DIR in file-name order, every S-th of them (S = 1 by default),
// each replayed to its end under the engine's check ruling (t5d::PgnReplay as it comes); a
// record that cannot be read, or does not replay to its end, is left out and counted.
//
// FOR EACH GAME: its start (the replay's state before the first action, written as an initial
// set-up: `startpos` for Standard - Turn Zero, a fen start otherwise) and its turns (each move
// as the replay resolves it) are written by write_position, and the text is read by
// parse_position under the same check ruling. Then, as differences:
//  1. the text is refused;
//  2. the start read is not the replay's start (the same state, rules included) or not the
//     named set-up the record names;
//  3. a turn read differs from the replay's in any move, field for field;
//  4. at some turn start, the reader's moves replayed from the start read give a state that is
//     not the replay's (t5d::same_position and the key), or the reader's own turn start and
//     state at the end are not the replay's last;
//  5. the text written again from what was read differs from the text.
// The same is done once more with the last turn left open after its first move (a turn left
// unsubmitted), when the game has a turn.
// It exits 1 on any difference (each printed, the first 30 in full), 2 on an error, 0
// otherwise. It also exits 1 when it checked nothing: no game written and read back (an empty
// or wrong DIR) is an error of the run, not a pass, and the message says so. With --games N it
// exits 1 unless exactly N games were written and read back, printing both counts: CI passes
// 733, the number of t0database records that replay at stride 1.
//
// PRINTED: records read and left out; games, turns and moves written and read back; the
// commands with a turn left open; the longest command in bytes; and one checksum, FNV-1a over
// the bytes of every command written, in order, each followed by a zero byte - the same number
// on every machine, compiler and target.

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fractal/notation.hpp"
#include "t5d/move.hpp"
#include "t5d/pgn.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"

namespace {

using t5d::GameState;
using t5d::Move;

struct Settings {
  std::string records;
  std::size_t stride = 1;
  std::optional<std::size_t> games;  // --games N: exactly this many games written and read back
};

const char* const kUsage =
    "fractal-notation: every recorded game written as 5DUCI's position and read back.\n"
    "  --records DIR   the *.5dpgn records (required)\n"
    "  --stride S      every S-th record, in file-name order (default 1)\n"
    "  --games N       exit 1 unless exactly N games were written and read back (CI passes 733)\n"
    "Exit status: 0 when every game read back unchanged and at least one was checked; 1 on a\n"
    "difference, on no game checked, or on a count other than --games; 2 on an error.\n";

std::size_t whole_number(std::string_view flag, std::string_view text, std::size_t least, std::size_t most) {
  std::size_t v = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (ec != std::errc{} || end != text.data() + text.size() || v < least || v > most) {
    throw std::invalid_argument(std::string(flag) + " wants a whole number from " + std::to_string(least) + " to " +
                                std::to_string(most) + ", not '" + std::string(text) + "'");
  }
  return v;
}

Settings read_settings(int argc, char** argv) {
  Settings st;
  for (int i = 1; i < argc; ++i) {
    const std::string_view flag = argv[i];
    if (flag == "--help" || flag == "-h") {
      std::fputs(kUsage, stdout);
      std::exit(0);
    }
    if (i + 1 >= argc) throw std::invalid_argument(std::string(flag) + ": a value must follow (--help lists the options)");
    const std::string_view value = argv[++i];
    if (flag == "--records") {
      st.records = value;
    } else if (flag == "--stride") {
      st.stride = whole_number(flag, value, 1, std::size_t{1} << 30);
    } else if (flag == "--games") {
      st.games = whole_number(flag, value, 1, std::size_t{1} << 30);
    } else {
      throw std::invalid_argument(std::string(flag) + ": not an option (--help lists them)");
    }
  }
  if (st.records.empty()) throw std::invalid_argument("--records DIR is required");
  return st;
}

std::string file_text(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open " + p.string());
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

// A record replayed: its start, its turns' moves, and the state before each turn and at the end.
struct Replayed {
  std::string name;
  std::string game;  // the set-up the record names, or "custom"
  GameState start;
  std::vector<std::vector<Move>> turns;
  std::vector<GameState> turn_starts;  // one more than turns
};

std::optional<Replayed> replay(const std::filesystem::path& file, std::size_t& unreadable, std::size_t& refused) {
  t5d::PgnRecord rec = t5d::read_pgn(file_text(file));
  if (rec.unreadable || rec.headers_unreadable) {
    ++unreadable;
    return std::nullopt;
  }
  try {
    t5d::PgnReplay game(std::move(rec));
    Replayed r{file.filename().string(), game.game(), game.state(), {}, {game.state()}};
    while (!game.finished()) {
      GameState s = game.state();
      std::vector<Move> moves;
      for (const t5d::PgnMove& written : game.record().actions[game.actions_played()].moves) {
        const Move m = game.resolve(s, written);
        s.apply(m);
        moves.push_back(m);
      }
      game.play_next();
      r.turns.push_back(std::move(moves));
      r.turn_starts.push_back(game.state());
    }
    return r;
  } catch (const std::exception&) {
    ++refused;
    return std::nullopt;
  }
}

bool same_state(const GameState& a, const GameState& b) { return t5d::same_position(a, b) && a.zobrist() == b.zobrist(); }

struct Tally {
  std::size_t games = 0;
  std::size_t turns = 0;
  std::size_t moves = 0;
  std::size_t open = 0;
  std::size_t longest = 0;
  std::string longest_game;
  std::uint64_t checksum = 0xCBF29CE484222325ull;
  std::vector<std::string> differences;

  void feed(const std::string& text) {
    for (const char c : text) checksum = (checksum ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
    checksum = (checksum ^ 0u) * 0x100000001B3ull;
  }
};

// Writes the game (its turns, then `open` moves of one more left unsubmitted), reads it back and
// holds the two to each other. `turns` turns of the replay are submitted.
void check(const Replayed& r, std::size_t turns, const std::vector<Move>& open, Tally& t) {
  const std::string where = r.name + (open.empty() ? "" : " (a turn left open)") + ": ";
  const std::vector<std::vector<Move>> closed(r.turns.begin(), r.turns.begin() + static_cast<std::ptrdiff_t>(turns));
  const fractal::PositionStart start = fractal::start_of(r.start.multiverse());
  const std::string text = fractal::write_position(start, closed, open);
  t.feed(text);
  if (text.size() > t.longest) {
    t.longest = text.size();
    t.longest_game = r.name;
  }
  auto differ = [&](const std::string& what) { t.differences.push_back(where + what); };
  if (r.game != "custom" && (start.variant == nullptr || start.variant->name != r.game)) {
    differ("the start is not written as the set-up the record names, " + r.game);
  }
  const fractal::ReadResult<fractal::GamePosition> read = fractal::parse_position(text);
  if (!read.ok()) {
    differ("refused: " + read.error);
    return;
  }
  const fractal::GamePosition& p = *read.value;
  if (!(p.initial == r.start)) differ("the start read is not the record's");
  if (p.turns != closed) differ("the turns read are not the record's");
  if (p.partial != open) differ("the open turn read is not the record's");
  GameState s = p.initial;
  for (std::size_t k = 0; k < p.turns.size() && k < turns; ++k) {
    if (!same_state(s, r.turn_starts[k])) {
      differ("turn start " + std::to_string(k) + " differs");
      return;
    }
    try {
      for (const Move& m : p.turns[k]) s.apply(m);
      s.submit();
    } catch (const std::exception& e) {
      differ("turn " + std::to_string(k) + " read does not replay: " + e.what());
      return;
    }
  }
  if (!same_state(s, r.turn_starts[turns]) || !same_state(p.turn_start, r.turn_starts[turns])) {
    differ("the last turn start differs");
  }
  GameState now = r.turn_starts[turns];
  for (const Move& m : open) now.apply(m);
  if (!same_state(p.state, now)) differ("the state as it stands differs");
  const std::string again = fractal::write_position(p);
  if (again != text) differ("written again, the text differs");
}

int run(int argc, char** argv) {
  const Settings st = read_settings(argc, argv);
  std::vector<std::filesystem::path> names;
  for (const std::filesystem::directory_entry& e : std::filesystem::directory_iterator(st.records)) {
    if (e.is_regular_file() && e.path().extension() == ".5dpgn") names.push_back(e.path());
  }
  std::sort(names.begin(), names.end(), [](const std::filesystem::path& a, const std::filesystem::path& b) {
    return a.filename().string() < b.filename().string();
  });
  std::size_t taken = 0;
  std::size_t unreadable = 0;
  std::size_t refused = 0;
  Tally t;
  for (std::size_t i = 0; i < names.size(); i += st.stride) {
    ++taken;
    const std::optional<Replayed> r = replay(names[i], unreadable, refused);
    if (!r) continue;
    ++t.games;
    t.turns += r->turns.size();
    for (const std::vector<Move>& turn : r->turns) t.moves += turn.size();
    check(*r, r->turns.size(), {}, t);
    if (!r->turns.empty() && !r->turns.back().empty()) {
      check(*r, r->turns.size() - 1, {r->turns.back().front()}, t);
      ++t.open;
    }
  }
  std::printf("fractal-notation: records %s, stride %zu\n", st.records.c_str(), st.stride);
  std::printf("records          %zu of %zu files: %zu written and read back, %zu unreadable, %zu do not replay\n", taken,
              names.size(), t.games, unreadable, refused);
  std::printf("games            %zu, turns %zu, moves %zu; %zu written again with the last turn left open\n", t.games, t.turns,
              t.moves, t.open);
  std::printf("longest command  %zu bytes (%s)\n", t.longest, t.longest_game.c_str());
  std::printf("checksum         %llu\n", static_cast<unsigned long long>(t.checksum));
  std::printf("differences: %zu\n", t.differences.size());
  for (std::size_t k = 0; k < t.differences.size() && k < 30; ++k) std::printf("  %s\n", t.differences[k].c_str());
  int status = t.differences.empty() ? 0 : 1;
  if (t.games == 0) {
    std::fprintf(stderr, "fractal-notation: no game was written and read back: is %s the directory of the *.5dpgn records?\n",
                 st.records.c_str());
    status = 1;
  } else if (st.games && *st.games != t.games) {
    std::fprintf(stderr, "fractal-notation: --games %zu wanted, %zu written and read back\n", *st.games, t.games);
    status = 1;
  }
  return status;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fractal-notation: %s\n", e.what());
    return 2;
  }
}

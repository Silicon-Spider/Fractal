// tools/bench/fractal_searchcheck.cpp - fractal-searchcheck: the search held to the rules engine
// on every turn start of real games (docs/SPEC.md 5.4, 6, 6.3; NA1, NA2, NA6, NA9; NM16's "no
// illegal turn"). New code, written for Fractal. It runs Fractal's own search
// (include/fractal/search.hpp) and asks the copied engine's public headers - the depth-first
// detector under a large budget, movegen's pseudo-legality test, the state machine's submission
// test - whether what the search returned is so. It holds no rule of its own and calls neither
// per-move exact legality nor the unbudgeted verdict functions.
//
//   fractal-searchcheck --records DIR [--depth D] [--nodes N] [--stride S] [--net NAME]
//                       [--limit on|off] [--path NAME] [--repeat K] [--json FILE]
//                       [--driver full|plain] [--table ENTRIES] [--fresh on|off]
//                       [--quiescence N] [--heuristics on|off] [--switches NAMES]
//                       [--expect CHECKSUM]
//
// --driver full (the default) is the search with its table, hint, PVS and deepening to --depth;
// --driver plain is SearchOptions::plain(), the first piece's search node for node, whose
// checksums are the ones recorded before the driver existed. --table sets the table's entries
// (default the search's own). --fresh on (the default) clears the table before each position, so
// that every position's search is independent of the others and the checksum can be compared;
// off, the table persists from position to position, and check 5 is not made. --quiescence N
// sets SearchOptions::quiescence_turns (default: the search's own, 2; plain() has 0, and
// --driver plain with --quiescence N sets N on it): --quiescence 0 is the driver as it was
// before quiescence, node for node. --heuristics off sets every switch of the heuristics off
// (SearchOptions::set_heuristics(false): history, killers, reverse futility, the null move,
// internal iterative reduction, late-move caps, late-move reductions and board-rank pruning, and
// the order's four switches: branches last at the root and below it, neutral landing and neutral optional;
// and the root's mate check), so
// that a line that held the quiescence piece's search keeps its checksum as switches go on; on (the
// default) keeps the search's own switches (plain() has every one off, whatever this says).
// --switches NAMES sets the named switches of the heuristics ON, after --heuristics and after
// --driver plain: NAMES is a comma-separated list of history, killers, reverse_futility,
// null_move, iir, late_move_caps, lmr, rank_pruning, branches_last_root, branches_last_below,
// neutral_landing, neutral_optional and root_mate_check (SearchOptions' field names), each at most
// once; an unknown or repeated name, or an empty one, is refused (exit 2). It leaves every other
// switch as --heuristics and --driver left it, so that a device can be checked with the devices
// before it on (with --heuristics off; every switch is on by default).
// --depth may not pass the search's greatest depth
// (Search::max_depth(): kMaxPly less the quiescence turns): a deeper one is refused (exit 2).
// --expect CHECKSUM holds the run to a recorded checksum: when the run's differs, both numbers
// are printed and the tool exits 1 (findings still decide the status too); a value that is not a
// whole number from 0 to 2^64 - 1 is refused (exit 2). The reading of a number, the exit status
// and check 6's three reasons are tools/bench/searchcheck_rules.hpp's, which the tests hold.
//
// POSITIONS: the *.5dpgn records of DIR in file-name order, each replayed in parse mode (the
// check ruling off, as fractal-evalcost and fractal-legality read them) to its end, and every
// turn start met, kept the first time it is met (the same position, compared in full, again is
// the same position). A turn start the record's game WENT ON FROM is one after which a turn was
// played, wherever it was met. --stride S keeps every S-th kept position, in that order.
//
// FOR EACH POSITION: one Search::run to --depth turns under a node limit of --nodes (never the
// wall clock), one search object carried through them all (its evaluator's cache warm), and
// then, as findings:
//  0. The packing is injective on the position's moves: no two of the moves the move generator
//     produces at the turn start share a packed word (include/fractal/tt.hpp).
//  1. A turn returned exactly when a legal turn exists: the detector, under 10,000,000 nodes,
//     says Ongoing, Checkmate or Stalemate (Unknown: the position is not decided, and counted).
//     A turn returned where it proves none; none returned where it finds one; a game that went
//     on from a position where it proves none; none returned and the detector does not prove
//     none; none returned and the result is not that verdict's value, exact and proven.
//  2. The root's turn replays whole: each move pseudo-legal, applied, and the turn submitted
//     under the engine's check ruling.
//  3. No proven mate is false, as far as one replay shows: a proven loss at distance 0 is a
//     checkmate by the detector; a proven win or loss at distance d > 0 has a line of d turns
//     that replays whole, turn by turn, to a position the detector calls checkmate.
//  4. No result carries a mate score unproven; an outcome taken from a search the node limit
//     cut short (an interrupted iteration, or the fallback) has no upper or exact bound. The
//     outcome's depth and interrupted flag agree with whether the node limit stopped it, and a
//     replayed hint was always met again among its generator's turns (hints_unmatched 0).
//  5. Every --repeat K-th position is searched again by a new search object: the same result,
//     turn, line, depth, interrupted flag, source of the turn, iteration reports (their lines
//     included) and every counter. (The generators' bytes by their own estimate are not a
//     counter: they count tables the engine lends from earlier searches on the thread, so they
//     are printed, never compared - SearchEstimates in include/fractal/search.hpp.)
//  6. With quiescence on (docs/SPEC.md 6.2; search.hpp, "The horizon"), at every position, read
//     apart from the search: whether the mover has a capture by the facts (relation_facts under
//     the search's scope: an attack of the mover's, read on the real multiverse) and by the move
//     list (t5d::generate_moves: a move that captures), a table of the four cells, and every
//     position where the two differ is a finding; and where the facts show a capture, whether
//     the quiescence generator, made as a q-node makes it, yields a capture turn first (a sum
//     of C or more) - the positions where it yields none are counted, not findings, and split
//     three ways: those where the generator made with the exchange test off as well yields a
//     capture turn first (every capture refused by the exchange test); of the rest, those where
//     no capture is a legal single move (t5d::legal_moves: a move that begins a legal action);
//     and those where some capture is legal and still no turn holds one. The last count is an
//     UPPER BOUND on what the designated quiet move costs where it cannot be played
//     (search.hpp, "What it costs"): a legal capture whose every action needs another board's
//     move that is not designated is counted there too.
// It exits 1 on any finding (each printed, the first 30 in full) or a checksum other than
// --expect's, 2 on an error, 0 otherwise.
//
// PRINTED: positions and nodes, with the wall time and nodes a second by board count (under
// 50, 50-99, 100-199, 200 and over) - a timing, not a check; every search counter summed (the
// "_most" ones the largest); the generators' stops by what stopped them, the detector calls,
// witnesses, unproven evaluations, candidate stops and widenings; per generator, the nodes it
// spent (the q-nodes' counters among them), the most positions it held and its bytes by its own estimate, as percentiles and the
// most (what spec 5.4's budgets are to be sized from), and the same of the detector's run of
// check 1 on every position; the root turns by where they came from; the table's deeper cuts
// (with --fresh on, expected to be 0: the first position where one occurred is printed);
// the proven mates by kind; and one checksum, FNV-1a over each position's value, bound, proven
// bit and node count in order, to compare two targets by.
//
// --mates start|all is a MODE of its own, NM16's first clause (every mate in one in the start games
// found at depth one): tools/bench/mates_in_one.hpp defines it and reads its own options
// (`--mates start --help`); the reading of set `all` is this file's read_corpus.

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include "fractal/kernels.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "fractal/search.hpp"
#include "fractal/tt.hpp"
#include "t5d/movegen.hpp"
#include "t5d/pgn.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "mates_in_one.hpp"
#include "searchcheck_rules.hpp"

namespace {

using SteadyClock = std::chrono::steady_clock;
using fractal::Bound;
using fractal::SearchOutcome;
using t5d::GameState;
using t5d::Move;

constexpr std::uint64_t kTruthNodes = 10'000'000;  // the detector's budget for the facts
constexpr std::size_t kFindingsShown = 30;

// ---- options ------------------------------------------------------------------------------------

struct Settings {
  std::string records;
  std::string json;
  int depth = 2;
  std::uint64_t nodes = 2000;
  std::size_t stride = 1;
  bool bootstrap = false;
  std::uint64_t seed = 1;
  bool limit = true;
  std::optional<fractal::Path> path;
  std::size_t repeat = 10;
  bool plain = false;
  std::optional<std::size_t> table;
  bool fresh = true;
  std::optional<int> quiescence;
  bool heuristics = true;
  std::vector<std::string> switches;  // --switches: the switches set on, in the order named
  std::optional<std::uint64_t> expect;
};

const char* const kUsage =
    "fractal-searchcheck: the search held to the rules engine on every turn start of the records.\n"
    "  --mates start|all  NM16's mates in one at depth one, a mode with its own options (--mates start --help)\n"
    "  --records DIR   the *.5dpgn records (required)\n"
    "  --depth D       the search's depth in turns (default 2)\n"
    "  --nodes N       the node limit of every search (default 2000)\n"
    "  --stride S      keep every S-th position, in record order (default 1)\n"
    "  --net NAME      bootstrap, or test:SEED (default test:1)\n"
    "  --limit on|off  the candidate limit (default on)\n"
    "  --path NAME     the evaluator's kernel path (default: the widest this machine runs)\n"
    "  --repeat K      search every K-th position twice and compare (default 10)\n"
    "  --json FILE     write the figures as JSON\n"
    "  --driver full|plain  the full driver, or SearchOptions::plain() (default full)\n"
    "  --table ENTRIES the table's entries (default the search's; 0: none)\n"
    "  --fresh on|off  clear the table before each position (default on)\n"
    "  --quiescence N  the q-nodes' turns, 0 to 8 (default the search's; 0: off)\n"
    "  --heuristics on|off  off: every switch of the heuristics off; on: the search's own (default on)\n"
    "  --switches NAMES  set these switches of the heuristics on (comma-separated: history, killers,\n"
    "                  reverse_futility, null_move, iir, late_move_caps, lmr, rank_pruning,\n"
    "                  branches_last_root, branches_last_below, neutral_landing, neutral_optional,\n"
    "                  root_mate_check)\n"
    "  --expect C      exit 1 unless the checksum is C (both printed when they differ)\n";

using fractal_searchcheck::whole_number;  // tools/bench/searchcheck_rules.hpp

// The switch of the heuristics called `name` in `o` (SearchOptions' field names), or null.
bool* switch_named(fractal::SearchOptions& o, std::string_view name) {
  if (name == "history") return &o.history;
  if (name == "killers") return &o.killers;
  if (name == "reverse_futility") return &o.reverse_futility;
  if (name == "null_move") return &o.null_move;
  if (name == "iir") return &o.iir;
  if (name == "late_move_caps") return &o.late_move_caps;
  if (name == "lmr") return &o.lmr;
  if (name == "rank_pruning") return &o.rank_pruning;
  if (name == "branches_last_root") return &o.branches_last_root;
  if (name == "branches_last_below") return &o.branches_last_below;
  if (name == "neutral_landing") return &o.neutral_landing;
  if (name == "neutral_optional") return &o.neutral_optional;
  if (name == "root_mate_check") return &o.root_mate_check;
  return nullptr;
}

// --switches' list: comma-separated names of switches, each known and named once.
std::vector<std::string> switch_list(std::string_view value) {
  std::vector<std::string> names;
  fractal::SearchOptions probe;
  std::size_t from = 0;
  while (true) {
    const std::size_t comma = value.find(',', from);
    const std::string_view name = value.substr(from, comma == std::string_view::npos ? std::string_view::npos : comma - from);
    if (name.empty()) throw std::invalid_argument("--switches: an empty name (comma-separated switch names)");
    if (switch_named(probe, name) == nullptr) throw std::invalid_argument("--switches: no switch of the heuristics is called " + std::string(name));
    if (std::find(names.begin(), names.end(), name) != names.end()) throw std::invalid_argument("--switches: " + std::string(name) + " named twice");
    names.emplace_back(name);
    if (comma == std::string_view::npos) break;
    from = comma + 1;
  }
  return names;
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
    } else if (flag == "--json") {
      st.json = value;
    } else if (flag == "--depth") {
      st.depth = whole_number<int>(flag, value, 1, fractal::kMaxPly);
    } else if (flag == "--nodes") {
      st.nodes = whole_number<std::uint64_t>(flag, value, 1, std::uint64_t{1} << 40);
    } else if (flag == "--stride") {
      st.stride = whole_number<std::size_t>(flag, value, 1, std::size_t{1} << 30);
    } else if (flag == "--repeat") {
      st.repeat = whole_number<std::size_t>(flag, value, 1, std::size_t{1} << 30);
    } else if (flag == "--limit") {
      if (value != "on" && value != "off") throw std::invalid_argument("--limit: on or off");
      st.limit = value == "on";
    } else if (flag == "--driver") {
      if (value != "full" && value != "plain") throw std::invalid_argument("--driver: full or plain");
      st.plain = value == "plain";
    } else if (flag == "--table") {
      st.table = whole_number<std::size_t>(flag, value, 0, std::size_t{1} << 32);
    } else if (flag == "--quiescence") {
      st.quiescence = whole_number<int>(flag, value, 0, fractal::kMaxQuiescence);
    } else if (flag == "--heuristics") {
      if (value != "on" && value != "off") throw std::invalid_argument("--heuristics: on or off");
      st.heuristics = value == "on";
    } else if (flag == "--switches") {
      st.switches = switch_list(value);
    } else if (flag == "--expect") {
      st.expect = fractal_searchcheck::read_expect(value);
    } else if (flag == "--fresh") {
      if (value != "on" && value != "off") throw std::invalid_argument("--fresh: on or off");
      st.fresh = value == "on";
    } else if (flag == "--net") {
      if (value == "bootstrap") {
        st.bootstrap = true;
      } else if (value.starts_with("test:")) {
        st.bootstrap = false;
        st.seed = whole_number<std::uint64_t>(flag, value.substr(5), 0, ~std::uint64_t{0});
      } else {
        throw std::invalid_argument("--net: bootstrap or test:SEED");
      }
    } else if (flag == "--path") {
      fractal::Path p = fractal::Path::Scalar;
      if (!fractal::path_named(std::string(value).c_str(), p)) throw std::invalid_argument("--path: no kernel path is called that");
      if (!fractal::supported(p)) throw std::invalid_argument("--path: this machine does not run that path");
      st.path = p;
    } else {
      throw std::invalid_argument(std::string(flag) + ": not an option (--help lists them)");
    }
  }
  if (st.records.empty()) throw std::invalid_argument("--records DIR is required");
  return st;
}

// ---- the positions --------------------------------------------------------------------------------

struct Start {
  GameState state;
  bool went_on = false;  // a turn was played from it in some record
};

struct Corpus {
  std::vector<Start> starts;  // after the stride
  std::size_t files = 0;
  std::size_t replayed = 0;
  std::size_t distinct = 0;  // before the stride
};

std::string file_text(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open " + p.string());
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

Corpus read_corpus(const std::string& dir, std::size_t stride) {
  std::vector<std::filesystem::path> names;
  for (const std::filesystem::directory_entry& e : std::filesystem::directory_iterator(dir)) {
    if (e.is_regular_file() && e.path().extension() == ".5dpgn") names.push_back(e.path());
  }
  std::sort(names.begin(), names.end(), [](const std::filesystem::path& a, const std::filesystem::path& b) {
    return a.filename().string() < b.filename().string();
  });
  Corpus c;
  c.files = names.size();
  std::vector<Start> all;
  std::unordered_map<std::uint64_t, std::vector<std::size_t>> by_key;  // position key -> indices into all
  for (const std::filesystem::path& name : names) {
    t5d::PgnRecord rec = t5d::read_pgn(file_text(name));
    if (rec.unreadable) continue;
    std::vector<std::pair<GameState, bool>> met;  // each turn start, and whether play went on
    try {
      t5d::PgnReplay game(std::move(rec));
      game.set_check_ruling(t5d::CheckRuling::none());
      while (true) {
        const bool last = game.finished();
        met.emplace_back(game.state(), !last);
        if (last) break;
        game.play_next();
      }
    } catch (const std::exception&) {
      continue;  // a record that does not replay to its end is left out, as the other tools do
    }
    ++c.replayed;
    for (auto& [s, on] : met) {
      std::vector<std::size_t>& same_key = by_key[s.zobrist()];
      std::optional<std::size_t> found;
      for (const std::size_t i : same_key) {
        if (all[i].state == s) found = i;
      }
      if (found) {
        all[*found].went_on = all[*found].went_on || on;
        continue;
      }
      same_key.push_back(all.size());
      all.push_back({std::move(s), on});
    }
  }
  c.distinct = all.size();
  for (std::size_t i = 0; i < all.size(); i += stride) c.starts.push_back(std::move(all[i]));
  return c;
}

// ---- the figures --------------------------------------------------------------------------------

constexpr const char* kBucketNames[4] = {"<50", "50-99", "100-199", "200+"};

int bucket_of(std::size_t boards) { return boards < 50 ? 0 : boards < 100 ? 1 : boards < 200 ? 2 : 3; }

struct Bucket {
  std::size_t positions = 0;
  std::uint64_t nodes = 0;
  double seconds = 0;
};

struct Tally {
  Bucket buckets[4];
  std::vector<std::pair<std::string, std::uint64_t>> counters;  // summed, or the largest for "_most"
  std::vector<std::uint64_t> gen_nodes;   // per generator read
  std::vector<std::uint64_t> gen_stored;
  std::vector<std::uint64_t> gen_bytes;
  std::vector<std::uint64_t> facts_nodes;   // the detector's own run on each position (check 1)
  std::vector<std::uint64_t> facts_stored;
  std::map<std::string, std::size_t> counts;  // everything else counted, by name
  std::vector<std::string> findings;
  std::uint64_t checksum = 0xCBF29CE484222325ull;
  std::optional<std::size_t> first_deeper;  // the first position with a deeper table cut
  std::uint64_t moves_packed = 0;            // moves of the turn starts packed (check 0)
  std::uint64_t moves_unpacked = 0;          // moves that did not fit the word
};

void mix_in(std::uint64_t& h, std::uint64_t v) {
  for (int k = 0; k < 8; ++k) {
    h ^= (v >> (8 * k)) & 0xFFu;
    h *= 0x100000001B3ull;
  }
}

void add_counters(Tally& t, const fractal::SearchCounters& c) {
  const auto named = fractal::named_counters(c);
  if (t.counters.empty()) {
    for (const auto& [name, v] : named) t.counters.emplace_back(name, 0);
  }
  for (std::size_t i = 0; i < named.size(); ++i) {
    const std::string_view name = named[i].first;
    std::uint64_t& into = t.counters[i].second;
    into = name.ends_with("_most") ? std::max(into, named[i].second) : into + named[i].second;
  }
}

// The p-th percentile by nearest rank (p in thousandths), of a sorted list.
std::uint64_t percentile(const std::vector<std::uint64_t>& sorted, int per_mille) {
  if (sorted.empty()) return 0;
  const std::size_t n = sorted.size();
  std::size_t rank = (n * static_cast<std::size_t>(per_mille) + 999) / 1000;
  rank = std::clamp<std::size_t>(rank, 1, n);
  return sorted[rank - 1];
}

std::string spread(std::vector<std::uint64_t> v) {
  std::sort(v.begin(), v.end());
  std::ostringstream s;
  s << v.size() << ": median " << percentile(v, 500) << ", 90% " << percentile(v, 900) << ", 99% " << percentile(v, 990) << ", 99.9% "
    << percentile(v, 999) << ", most " << (v.empty() ? 0 : v.back());
  return s.str();
}

// ---- the checks ---------------------------------------------------------------------------------

// The turn's moves replayed whole on `s`: each pseudo-legal, applied, then the turn submitted
// under the engine's check ruling. The successor, or nullopt.
std::optional<GameState> play_whole(const GameState& s, const std::vector<Move>& moves) {
  if (moves.empty()) return std::nullopt;
  GameState g = s;
  try {
    for (const Move& m : moves) {
      if (!t5d::is_pseudo_legal(g, m)) return std::nullopt;
      g.apply(m);
    }
    g.submit();
  } catch (const std::exception&) {
    return std::nullopt;
  }
  return g;
}

t5d::MateResult facts_of(const GameState& s) { return t5d::detect_mate(s, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(kTruthNodes)); }

// What differs between two outcomes of one search, or "".
std::string outcome_difference(const SearchOutcome& a, const SearchOutcome& b) {
  if (!(a.result == b.result)) return "the result";
  if (a.turn != b.turn) return "the turn";
  if (a.line != b.line) return "the line";
  if (a.stopped != b.stopped) return "whether the node limit stopped it";
  if (a.depth != b.depth) return "the depth";
  if (a.interrupted != b.interrupted) return "whether it is an interrupted iteration's";
  if (a.turn_from != b.turn_from) return "where the turn came from";
  if (a.iterations != b.iterations) return "the iteration reports";
  const auto x = fractal::named_counters(a.counters);
  const auto y = fractal::named_counters(b.counters);
  for (std::size_t i = 0; i < x.size(); ++i) {
    if (x[i].second != y[i].second) {
      return std::string("the counter ") + x[i].first + " (" + std::to_string(x[i].second) + " then " + std::to_string(y[i].second) + ")";
    }
  }
  return "";
}

struct Checker {
  const Settings& settings;
  const fractal::Net& net;
  fractal::SearchOptions options;
  Tally tally;

  void finding(std::size_t index, const std::string& what) {
    tally.findings.push_back("position " + std::to_string(index) + ": " + what);
  }

  // 6. Quiescence's facts, read apart from the search (header comment).
  void quiescence_facts(std::size_t index, const GameState& s, const fractal::OrderingValues& ordering) {
    const fractal::RelationScope scope = options.evaluator.scope;
    if (scope == fractal::RelationScope::None) {
      tally.counts["quiescence: no facts under the scope none (the move list decides)"] += 1;
      return;
    }
    std::vector<fractal::RelationFact> facts;
    fractal::RelationScratch scratch;
    fractal::relation_facts(s, facts, scratch, scope);
    const t5d::Colour mover = s.to_move();
    const bool by_facts = std::any_of(facts.begin(), facts.end(), [&](const fractal::RelationFact& f) {
      return f.attacker.colour() == mover && !f.defence() && !f.passed;
    });
    t5d::MoveList moves;
    t5d::generate_moves(s, moves);
    const bool by_moves = std::any_of(moves.begin(), moves.end(), [](const Move& m) { return m.capture(); });
    tally.counts[std::string("quiescence: the facts show ") + (by_facts ? "a capture" : "no capture") + ", the move list " +
                 (by_moves ? "a capture" : "no capture")] += 1;
    if (by_facts != by_moves) finding(index, "the facts and the move list differ on whether the mover has a capture");
    if (!by_facts) return;
    const t5d::Colour opponent = mover == t5d::Colour::White ? t5d::Colour::Black : t5d::Colour::White;
    const fractal::OptionScorer scorer(s, ordering, std::span<const Move>(moves), fractal::defended_squares(facts, opponent, scope),
                                       options.exchange_test);
    if (!scorer.fits()) {
      tally.counts["quiescence: a capture in the facts, the layout unfit"] += 1;
      return;
    }
    t5d::SearchBudget b = t5d::SearchBudget::nodes(options.generator_nodes + moves.size());
    b.max_stored = options.generator_stored;
    t5d::TurnGenerator gen(s, scorer, t5d::TurnUnit::Successors, b);
    const std::optional<t5d::GeneratedTurn> t = gen.next();
    const char* what = "quiescence: a capture in the facts, a capture turn yielded first";
    if (!t) {
      what = gen.exhausted() ? "quiescence: a capture in the facts, no legal turn at all"
                             : "quiescence: a capture in the facts, the generator stopped before a turn";
    } else {
      const std::optional<std::int64_t> sum = fractal::exact_integer(t->score);
      if (!sum) {
        finding(index, "a quiescence turn's score is not an exact integer");
      } else if (*sum < scorer.layout().capture) {
        what = fractal_searchcheck::no_capture_turn_why(s, ordering, moves, facts, opponent, scope, b);  // searchcheck_rules.hpp
      }
    }
    tally.counts[what] += 1;
  }

  void check(std::size_t index, const Start& start, fractal::Search& search) {
    const GameState& s = start.state;
    // 0. The packing is injective on the turn start's moves.
    {
      t5d::MoveList moves;
      t5d::generate_moves(s, moves);
      std::vector<std::pair<std::uint64_t, std::size_t>> words;
      for (std::size_t k = 0; k < moves.size(); ++k) {
        if (const std::optional<fractal::PackedMove> p = fractal::pack(moves[k])) {
          words.emplace_back(p->word, k);
          ++tally.moves_packed;
        } else {
          ++tally.moves_unpacked;
        }
      }
      std::sort(words.begin(), words.end());
      for (std::size_t k = 1; k < words.size(); ++k) {
        if (words[k].first == words[k - 1].first && !(moves[words[k].second] == moves[words[k - 1].second])) {
          finding(index, "two moves of the turn start pack to one word");
          break;
        }
      }
    }
    if (settings.fresh) search.clear();
    const int b = bucket_of(s.multiverse().board_count());
    const SteadyClock::time_point t0 = SteadyClock::now();
    const SearchOutcome out = search.run(s, settings.depth);
    const double took = std::chrono::duration<double>(SteadyClock::now() - t0).count();
    tally.buckets[b].positions += 1;
    tally.buckets[b].nodes += out.counters.nodes;
    tally.buckets[b].seconds += took;
    add_counters(tally, out.counters);
    mix_in(tally.checksum, static_cast<std::uint64_t>(static_cast<std::int64_t>(out.result.value)));
    mix_in(tally.checksum, static_cast<std::uint64_t>(out.result.bound));
    mix_in(tally.checksum, out.result.proven ? 1 : 0);
    mix_in(tally.checksum, out.counters.nodes);
    tally.counts[std::string("root turn: ") +
                 (out.turn_from == fractal::RootTurn::Best          ? "the best searched"
                  : out.turn_from == fractal::RootTurn::FirstPulled ? "the first pulled (node limit)"
                  : out.turn_from == fractal::RootTurn::Witness     ? "the detector's witness"
                  : out.turn_from == fractal::RootTurn::Hint        ? "the replayed hint (node limit)"
                  : out.turn_from == fractal::RootTurn::MateCheck   ? "the root's mate check"
                                                                    : "none")] += 1;
    if (out.interrupted) tally.counts["outcomes from an interrupted iteration"] += 1;
    if (out.counters.table_cuts_deeper > 0 && !tally.first_deeper) tally.first_deeper = index;
    if (out.stopped) tally.counts["searches the node limit stopped"] += 1;
    if (start.went_on) tally.counts["positions the game went on from"] += 1;

    // 1. A turn exactly when one exists.
    const t5d::MateResult facts = facts_of(s);
    tally.facts_nodes.push_back(facts.stats.nodes);
    tally.facts_stored.push_back(facts.stats.stored);
    const bool none = facts.verdict == t5d::Outcome::Checkmate || facts.verdict == t5d::Outcome::Stalemate;
    tally.counts[std::string("detector: ") + (facts.verdict == t5d::Outcome::Ongoing     ? "a legal turn"
                                              : facts.verdict == t5d::Outcome::Checkmate ? "checkmate"
                                              : facts.verdict == t5d::Outcome::Stalemate ? "stalemate"
                                                                                         : "undecided within its budget")] += 1;
    if (out.turn && none) finding(index, "a turn returned where the detector proves there is none");
    if (!out.turn && facts.verdict == t5d::Outcome::Ongoing) finding(index, "no turn returned where the detector finds one");
    if (start.went_on && none) finding(index, "the game went on from a position where the detector proves no legal turn");
    if (!out.turn) {
      if (!none) {
        finding(index, "no turn returned and the detector does not prove that there is none");
      } else {
        const fractal::Value want = facts.verdict == t5d::Outcome::Checkmate ? fractal::mated_at(0) : 0;
        if (!(out.result == fractal::SearchResult{want, Bound::Exact, true})) {
          finding(index, "no turn, and the result is not the verdict's value, exact and proven");
        }
      }
    }
    // 2. The turn replays whole.
    if (out.turn && !play_whole(s, *out.turn)) finding(index, "the root's turn does not replay whole");
    // 3. Proven mates.
    const bool win = fractal::proves_win(out.result);
    const bool loss = fractal::proves_loss(out.result);
    if (win || loss) {
      const int d = fractal::mate_distance(out.result.value);
      const std::string kind = std::string(win ? "proven win" : "proven loss") + (d == 0 ? " at distance 0" : d == 1 ? " at distance 1" : " further off");
      tally.counts[kind] += 1;
      if (d == 0) {
        if (facts.verdict != t5d::Outcome::Checkmate) finding(index, "a proven loss at distance 0 that is not a checkmate");
      } else if (out.line.size() != static_cast<std::size_t>(d)) {
        finding(index, "a proven mate at distance " + std::to_string(d) + " with a line of " + std::to_string(out.line.size()) + " turns");
      } else {
        GameState g = s;
        bool whole = true;
        for (const std::vector<Move>& turn : out.line) {
          const std::optional<GameState> next = play_whole(g, turn);
          if (!next) {
            whole = false;
            break;
          }
          g = *next;
        }
        if (!whole) {
          finding(index, "a proven mate whose line does not replay whole");
        } else if (facts_of(g).verdict != t5d::Outcome::Checkmate) {
          finding(index, "a proven mate whose line does not end in checkmate");
        }
      }
    }
    // 4. The result's own rules.
    if (fractal::is_mate_score(out.result.value) && !out.result.proven) finding(index, "a mate score not proven");
    const bool cut_short = out.stopped && (out.interrupted || out.depth == 0);
    if (cut_short && (out.result.bound == Bound::Upper || out.result.bound == Bound::Exact)) {
      finding(index, "an outcome from a search the node limit cut short gives an upper or exact bound");
    }
    if (out.interrupted && !out.stopped) finding(index, "an interrupted outcome from a search the node limit did not stop");
    if (!out.stopped && (out.depth < 1 || out.iterations.empty() || out.iterations.back().depth != out.depth)) {
      finding(index, "a search the node limit did not stop whose outcome is not its last iteration's");
    }
    if (out.depth > settings.depth) finding(index, "an outcome deeper than asked");
    if (!out.stopped && out.turn && !fractal::proves_win(out.result) && !fractal::proves_loss(out.result) && out.depth != settings.depth) {
      finding(index, "a search that ended early without a proof");
    }
    if (out.counters.hints_unmatched != 0) finding(index, "a replayed hint not met again among its generator's turns");
    // 6. Quiescence's facts.
    if (options.quiescence_turns > 0) quiescence_facts(index, s, search.ordering());
    // 5. The same again, by a new search object.
    if (settings.fresh && index % settings.repeat == 0) {
      tally.counts["searched twice"] += 1;
      fractal::Search again(net, options);
      const std::string differs = outcome_difference(out, again.run(s, settings.depth));
      if (!differs.empty()) finding(index, "the same search twice differs in " + differs);
    }
  }
};

// ---- printing -----------------------------------------------------------------------------------

void print(const Settings& st, const Corpus& c, const Tally& t, double total_seconds, fractal::Path path, std::size_t table_entries,
           const fractal::SearchOptions& options, const fractal_searchcheck::Closing& closing) {
  const std::string net = st.bootstrap ? std::string("bootstrap") : "test:" + std::to_string(st.seed);
  std::printf("fractal-searchcheck: %s, depth %d, node limit %llu, candidate limit %s, net %s, path %s, stride %zu, searched twice every %zu\n",
              st.records.c_str(), st.depth, static_cast<unsigned long long>(st.nodes), st.limit ? "on" : "off", net.c_str(),
              fractal::path_name(path), st.stride, st.repeat);
  std::printf("driver %s, table %zu entries, fresh %s%s\n", st.plain ? "plain" : "full", table_entries, st.fresh ? "on" : "off",
              st.fresh ? "" : " (the table persists from position to position; nothing is searched twice)");
  std::printf("quiescence %d turns, capture cap %d, evasion cap %d, exchange test %s\n", options.quiescence_turns, options.quiescence_captures,
              options.quiescence_evasions, options.exchange_test ? "on" : "off");
  const auto on = [](bool b) { return b ? "on" : "off"; };
  std::string set_on;
  for (const std::string& name : st.switches) set_on += (set_on.empty() ? "" : ",") + name;
  std::printf("heuristics %s%s%s: history %s, killers %s, reverse futility %s, null move %s, iir %s, late-move caps %s, lmr %s, rank pruning %s, branches last at the root %s, below it %s, neutral landing %s, neutral optional %s, the root's mate check %s\n",
              st.heuristics ? "the search's own" : "off", set_on.empty() ? "" : ", on by --switches ", set_on.c_str(), on(options.history), on(options.killers), on(options.reverse_futility),
              on(options.null_move), on(options.iir), on(options.late_move_caps), on(options.lmr), on(options.rank_pruning),
              on(options.branches_last_root), on(options.branches_last_below), on(options.neutral_landing), on(options.neutral_optional), on(options.root_mate_check));
  std::printf("records: %zu files, %zu replay to the end in parse mode, %zu distinct turn starts, %zu taken\n", c.files, c.replayed, c.distinct,
              c.starts.size());
  std::printf("timing (not a check): positions, nodes, search seconds, nodes a second, by boards on the position\n");
  Bucket all;
  for (int b = 0; b < 4; ++b) {
    const Bucket& k = t.buckets[b];
    all.positions += k.positions;
    all.nodes += k.nodes;
    all.seconds += k.seconds;
    std::printf("  %-8s %7zu positions %11llu nodes %9.1f s %10.0f nodes/s\n", kBucketNames[b], k.positions, static_cast<unsigned long long>(k.nodes),
                k.seconds, k.seconds > 0 ? static_cast<double>(k.nodes) / k.seconds : 0.0);
  }
  std::printf("  %-8s %7zu positions %11llu nodes %9.1f s %10.0f nodes/s; the whole run %.1f s\n", "all", all.positions,
              static_cast<unsigned long long>(all.nodes), all.seconds, all.seconds > 0 ? static_cast<double>(all.nodes) / all.seconds : 0.0,
              total_seconds);
  std::printf("counters, summed over the searches (the _most ones the largest):\n");
  for (const auto& [name, v] : t.counters) std::printf("  %-32s %llu\n", name.c_str(), static_cast<unsigned long long>(v));
  std::printf("per generator, nodes spent:      %s\n", spread(t.gen_nodes).c_str());
  std::printf("per generator, most positions held: %s\n", spread(t.gen_stored).c_str());
  std::printf("per generator, bytes by its own estimate (not deterministic: it counts tables lent from earlier searches): %s\n",
              spread(t.gen_bytes).c_str());
  // What a position held costs, by that estimate, among the generators that held many: what
  // a budget in positions held is worth in bytes, set against the 2 GiB ceiling.
  std::vector<std::uint64_t> per_position;
  for (std::size_t i = 0; i < t.gen_stored.size(); ++i) {
    if (t.gen_stored[i] >= 100) per_position.push_back(t.gen_bytes[i] / t.gen_stored[i]);
  }
  std::printf("bytes per position held, generators holding 100 or more (an estimate): %s\n", spread(per_position).c_str());
  // The detector the search falls back on, run by this tool once on every position for the
  // facts of check 1 (a terminated run there; the search asks it under its own budget).
  std::printf("the detector on every position (this tool's own run), nodes spent: %s\n", spread(t.facts_nodes).c_str());
  std::printf("the detector on every position (this tool's own run), most positions held: %s\n", spread(t.facts_stored).c_str());
  std::printf("moves of the turn starts packed: %llu; too wide to pack: %llu\n", static_cast<unsigned long long>(t.moves_packed),
              static_cast<unsigned long long>(t.moves_unpacked));
  if (t.first_deeper) {
    std::printf("deeper table cuts: the first at position %zu%s\n", *t.first_deeper, st.fresh ? " (with --fresh on none was expected)" : "");
  } else {
    std::printf("deeper table cuts: none\n");
  }
  std::printf("counted:\n");
  for (const auto& [name, n] : t.counts) std::printf("  %-48s %zu\n", name.c_str(), n);
  std::printf("checksum over (value, bound, proven, nodes) of every position in order: %llu\n", static_cast<unsigned long long>(t.checksum));
  std::printf("%s\n", closing.findings_line.c_str());
  for (std::size_t i = 0; i < t.findings.size() && i < kFindingsShown; ++i) std::printf("  %s\n", t.findings[i].c_str());
}

std::string quoted(const std::string& s) {
  std::string q = "\"";
  for (const char ch : s) {
    if (ch == '"' || ch == '\\') q += '\\';
    q += ch;
  }
  return q + "\"";
}

void write_json(const std::string& file, const Settings& st, const Corpus& c, const Tally& t, double total_seconds, int quiescence) {
  std::ofstream f(file);
  if (!f) throw std::runtime_error("cannot write " + file);
  f << "{\n  \"tool\": \"fractal-searchcheck\",\n  \"depth\": " << st.depth << ",\n  \"node_limit\": " << st.nodes << ",\n  \"candidate_limit\": "
    << (st.limit ? "true" : "false") << ",\n  \"net\": " << quoted(st.bootstrap ? "bootstrap" : "test:" + std::to_string(st.seed)) << ",\n  \"stride\": "
    << st.stride << ",\n  \"driver\": " << quoted(st.plain ? "plain" : "full") << ",\n  \"fresh\": " << (st.fresh ? "true" : "false")
    << ",\n  \"quiescence\": " << quiescence << ",\n  \"heuristics\": " << quoted(st.heuristics ? "on" : "off") << ",\n  \"switches\": [";
  for (std::size_t i = 0; i < st.switches.size(); ++i) f << (i ? ", " : "") << quoted(st.switches[i]);
  f << "]"
    << ",\n  \"distinct_turn_starts\": " << c.distinct << ",\n  \"positions\": " << c.starts.size() << ",\n  \"seconds\": " << total_seconds
    << ",\n  \"checksum\": " << t.checksum << ",\n  \"counters\": {";
  for (std::size_t i = 0; i < t.counters.size(); ++i) f << (i ? ", " : "") << quoted(t.counters[i].first) << ": " << t.counters[i].second;
  f << "},\n  \"counted\": {";
  bool first = true;
  for (const auto& [name, n] : t.counts) {
    f << (first ? "" : ", ") << quoted(name) << ": " << n;
    first = false;
  }
  f << "},\n  \"findings\": [";
  for (std::size_t i = 0; i < t.findings.size(); ++i) f << (i ? ", " : "") << quoted(t.findings[i]);
  f << "]\n}\n";
}

int run(int argc, char** argv) {
  // --mates: NM16's mates in one, a mode with its own options (tools/bench/mates_in_one.hpp).
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) != "--mates") continue;
    return fractal_mates::run_program(std::vector<std::string>(argv + 1, argv + argc), [](const std::string& dir) {
      Corpus all = read_corpus(dir, 1);
      std::vector<GameState> states;
      for (Start& st : all.starts) states.push_back(std::move(st.state));
      return states;
    });
  }
  const SteadyClock::time_point t0 = SteadyClock::now();
  const Settings st = read_settings(argc, argv);
  if (!std::filesystem::is_directory(st.records)) throw std::invalid_argument("--records: not a directory: " + st.records);
  const fractal::Net net = st.bootstrap ? fractal::bootstrap_net() : fractal::test_net(st.seed);
  const Corpus corpus = read_corpus(st.records, st.stride);
  std::fprintf(stderr, "fractal-searchcheck: %zu positions taken of %zu distinct turn starts\n", corpus.starts.size(), corpus.distinct);

  Checker checker{st, net, st.plain ? fractal::SearchOptions::plain() : fractal::SearchOptions{}, {}};
  if (st.table) checker.options.table_entries = *st.table;
  checker.options.candidate_limit = st.limit;
  if (st.quiescence) checker.options.quiescence_turns = *st.quiescence;
  if (!st.heuristics) checker.options.set_heuristics(false);
  for (const std::string& name : st.switches) *switch_named(checker.options, name) = true;
  checker.options.node_limit = st.nodes;
  checker.options.eval_cache = 16384;
  checker.options.evaluator.path = st.path;
  // Every generator's spending, from the node reports.
  fractal::SearchSeams seams;
  Tally* tally = &checker.tally;
  seams.on_node = [tally](const fractal::NodeReport& r) {
    if (r.generator_bytes == 0) return;  // no generator was read at this node
    tally->gen_nodes.push_back(r.generator_nodes);
    tally->gen_stored.push_back(r.generator_stored);
    tally->gen_bytes.push_back(r.generator_bytes);
  };
  fractal::Search search(net, checker.options, seams);
  if (st.depth > search.max_depth()) {
    throw std::invalid_argument("--depth: the search's greatest depth is " + std::to_string(search.max_depth()) +
                                " turns (kMaxPly less the quiescence turns), not " + std::to_string(st.depth));
  }
  for (std::size_t i = 0; i < corpus.starts.size(); ++i) {
    checker.check(i, corpus.starts[i], search);
    if ((i + 1) % 1000 == 0) std::fprintf(stderr, "fractal-searchcheck: %zu positions\n", i + 1);
  }
  const double total = std::chrono::duration<double>(SteadyClock::now() - t0).count();
  // The findings' count is read once, here: the line printed and the exit status come from it alone.
  const fractal_searchcheck::Closing closing = fractal_searchcheck::closing(checker.tally.findings.size(), st.expect, checker.tally.checksum);
  print(st, corpus, checker.tally, total, search.evaluator().path(), checker.options.table_entries, checker.options, closing);
  if (!st.json.empty()) write_json(st.json, st, corpus, checker.tally, total, checker.options.quiescence_turns);
  if (!closing.expect_line.empty()) std::printf("%s\n", closing.expect_line.c_str());
  return closing.status;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fractal-searchcheck: %s\n", e.what());
    return 2;
  }
}
